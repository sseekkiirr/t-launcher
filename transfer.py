"""Stream one tree in depth-first order, with bounded file buffers and explicit completion."""
import hashlib
import uuid
import fcntl
from contextlib import contextmanager
import json
import os
import shutil
import time
import select
import stat
import sys
import tempfile

BLOCK_FLAGS = 8192
BLOCK = 256 * 1024


def check_name(name):
    if not isinstance(name, str) or name in ('', '.', '..') or '/' in name or '\0' in name:
        raise ValueError('Недопустимое имя')


def header(*fields):
    sys.stdout.buffer.write(json.dumps(fields).encode('ascii') + b'\n')


def read_header():
    line = sys.stdin.buffer.readline(16384)
    if not line.endswith(b'\n'):
        raise IOError('Передача прервана')
    return json.loads(line)


def check_cancelled():
    # Closing stdin cancels local work. RuntimeError also stops shutil.copytree
    # immediately instead of accumulating an OSError for every remaining file.
    if select.select([sys.stdin], [], [], 0)[0]:
        raise RuntimeError('Копирование отменено')


def identity(info):
    return [info.st_dev, info.st_ino, info.st_ctime_ns, info.st_mtime_ns, info.st_size]


def cache_dir(folder, job):
    if str(uuid.UUID(job)) != job:
        raise ValueError('Некорректный идентификатор передачи')
    return os.path.join(os.path.realpath(folder), '.t-launcher-' + job)


@contextmanager
def checkpoint(folder, job, discard=False, keep=False):
    if not job:
        yield None
        return
    path = cache_dir(folder, job)
    if not discard:
        os.makedirs(path, mode=0o700, exist_ok=True)
    if not os.path.lexists(path):
        yield None
        return
    info = os.lstat(path)
    if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise PermissionError(path)
    with open(os.path.join(path, 'lock'), 'a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield path
        if not keep:
            shutil.rmtree(path)


def partial(cache, relative, stamp, size):
    key = hashlib.sha256(json.dumps([relative, stamp]).encode()).hexdigest()
    path = os.path.join(cache, key)
    if not os.path.lexists(path):
        return path, 0
    info = os.lstat(path)
    if not stat.S_ISREG(info.st_mode) or info.st_size > size:
        raise IOError('Повреждена временная копия')
    return path, info.st_size


def prefix_digest(stream, length):
    digest = hashlib.sha256()
    while length:
        chunk = stream.read(min(length, BLOCK))
        if not chunk:
            raise IOError('Неполная временная копия')
        digest.update(chunk)
        length -= len(chunk)
    return digest


class Progress:
    def __init__(self, total, root, name, local=False, cache=None, done=0):
        self.cache = cache
        self.total = total
        self.root = root
        self.name = name
        self.local = local
        self.first = True
        self.done = done
        self.last = 0
        self.path = name
        self.report(force=True)

    def report(self, count=0, force=False):
        self.done += count
        now = time.monotonic()
        if not force and now - self.last < 0.12:
            return
        self.last = now
        if self.local:
            check_cancelled()
        header('progress', self.path, self.done, self.total)
        sys.stdout.buffer.flush()

    def file(self, path):
        relative = os.path.relpath(path, self.root)
        self.path = self.name if relative == '.' else os.path.join(self.name, relative)
        self.report(force=self.first)
        self.first = False

    def copy(self, src, dst):
        self.file(src)
        check_cancelled()
        before = os.stat(src)
        path, offset = partial(self.cache, os.path.relpath(src, self.root),
                               identity(before), before.st_size) if self.cache else (dst, 0)
        with open(src, 'rb') as inp, open(path, 'a+b') as out:
            if offset:
                out.seek(0)
                if prefix_digest(inp, offset).digest() != prefix_digest(out, offset).digest():
                    os.unlink(path)
                    raise RuntimeError('Временный файл повреждён. Повторите передачу.')

            while True:
                chunk = inp.read(BLOCK)
                if not chunk:
                    break
                out.write(chunk)
                self.report(len(chunk))
        if identity(os.stat(src)) != identity(before):
            raise RuntimeError('Файл изменился: ' + src)
        if self.cache:
            os.link(path, dst)
        shutil.copystat(src, dst)
        return dst


def local_size(path, root, cache, saved):
    check_cancelled()
    if os.path.islink(path):
        return 0
    if os.path.isdir(path):
        with os.scandir(path) as items:
            return sum(local_size(item.path, root, cache, saved) for item in items)
    if not os.path.isfile(path):
        raise ValueError('Необычный тип файла: ' + path)
    info = os.stat(path)
    if cache:
        _, offset = partial(cache, os.path.relpath(path, root), identity(info), info.st_size)
        saved[0] += offset
    return info.st_size


def copy_bytes(src, dst, size, progress=None, digest=None):
    digest = digest or hashlib.sha256()
    while size:
        chunk = src.read(min(size, BLOCK))
        if not chunk:
            raise IOError('Передача прервана')
        dst.write(chunk)
        digest.update(chunk)
        size -= len(chunk)
        if progress:
            progress.report(len(chunk))
    return digest.hexdigest()


def send(source):
    files = []

    def describe(path, name):
        info = os.lstat(path)
        if stat.S_ISDIR(info.st_mode):
            header('dir', name)
            for child in sorted(os.listdir(path)):
                describe(os.path.join(path, child), child)
            header('end')
        elif stat.S_ISREG(info.st_mode):
            files.append((path, info))
            header('file', name, info.st_size, bool(info.st_mode & 0o100), identity(info))
        else:
            raise ValueError('Ссылки и специальные файлы не поддерживаются: ' + path)

    describe(source, 'root')
    header('manifest')
    sys.stdout.buffer.flush()
    # One batch of decisions, in manifest order. Never accept paths from the peer.
    selected = []
    for offset in range(0, len(files), BLOCK_FLAGS):
        event, flags = read_header()
        if (event != 'select' or len(flags) != min(BLOCK_FLAGS, len(files) - offset)
                or not set(flags) <= {'0', '1'}):
            raise IOError('Некорректный список файлов')
        selected.extend(flags)
    offsets = {}
    sequence = []
    request = read_header()
    while request[0] == 'sequence':
        sequence.extend(request[1])
        request = read_header()
    while request[0] == 'offsets':
        for index, count in request[1]:
            if type(index) != int or type(count) != int or not 0 <= index < len(files) or not 0 <= count <= files[index][1].st_size:
                raise ValueError('Некорректное смещение')
            offsets[index] = count
        request = read_header()
    if request != ['start']:
        raise IOError('Передача отменена')
    indices = [i for i, bit in enumerate(selected) if bit == '1']
    if sequence and sorted(sequence) != indices:
        raise ValueError('Некорректный порядок файлов')
    for index in sequence or indices:
        path, info = files[index]
        with open(path, 'rb', opener=lambda p, flags: os.open(p, flags | os.O_NOFOLLOW)) as src:
            current = os.fstat(src.fileno())
            if not os.path.samestat(current, info) or current.st_ctime_ns != info.st_ctime_ns:
                raise IOError('Файл изменился перед передачей: ' + path)
            offset = offsets.get(index, 0)
            digest = copy_bytes(src, sys.stdout.buffer, info.st_size - offset,
                                digest=prefix_digest(src, offset))
            if src.read(1) or os.fstat(src.fileno()).st_mtime_ns != info.st_mtime_ns:
                raise IOError('Файл изменился при передаче: ' + path)
            header('sha256', digest)
    header('done')


def manifest(path, record, files):
    if record[0] == 'dir':
        os.mkdir(path, 0o700)
        while True:
            child = read_header()
            if child == ['end']:
                return
            check_name(child[1])
            manifest(os.path.join(path, child[1]), child, files)
    elif record[0] == 'file':
        _, _, size, executable, stamp = record
        if type(size) is not int or size < 0:
            raise ValueError('Недопустимый размер')
        # Exclusive creation catches name collisions on case-insensitive volumes.
        with open(path, 'xb'):
            pass
        files.append((path, size, executable, stamp))
    else:
        raise ValueError('Неизвестный тип записи')


def inventory(source):
    result = []

    def visit(path):
        for name in sorted(os.listdir(path)):
            child = os.path.join(path, name)
            if os.path.islink(child):
                result.append([os.path.relpath(child, source), 0])
            elif os.path.isdir(child):
                visit(child)
            else:
                result.append([os.path.relpath(child, source), os.lstat(child).st_size])

    if os.path.islink(source):
        raise ValueError('Выберите обычную папку')
    visit(source)
    return result


def local_tree(source, dest, files):
    os.mkdir(dest, 0o700)
    for name in sorted(os.listdir(source)):
        src = os.path.join(source, name)
        dst = os.path.join(dest, name)
        info = os.lstat(src)
        if stat.S_ISDIR(info.st_mode):
            local_tree(src, dst, files)
        elif stat.S_ISREG(info.st_mode) or stat.S_ISLNK(info.st_mode):
            with open(dst, 'xb'):
                pass
            files.append((dst, 0 if os.path.islink(src) else info.st_size, False, identity(info)))
        else:
            raise ValueError('Специальный файл: ' + src)


def filter_files(files, root, order):
    if order is None:
        return
    found = set()
    for path, _, _, _ in files:
        relative = os.path.relpath(path, root)
        if relative not in order:
            os.unlink(path)
        else:
            found.add(relative)
    if len(found) != len(order):
        raise IOError('Исходный файл отсутствует: ' + next(iter(set(order) - found)))


def receive_selected(files, changes, root, name, interactive, cache, order=None, local=None):
    roots = {src for src, _, _ in changes}

    def wanted(path):
        while path not in roots:
            if path == root:
                return '0'
            path = os.path.dirname(path)
        return '1'

    paths = [os.path.relpath(path, root) for path, _, _, _ in files]
    flags = ''.join(wanted(path) if order is None or paths[i] in order else '0'
                    for i, (path, _, _, _) in enumerate(files))
    indices = [i for i, flag in enumerate(flags) if flag == '1']
    if order is not None:
        indices.sort(key=lambda i: order[paths[i]])
        for start in range(0, len(indices), 128):
            header('included', [paths[i] for i in indices[start:start+128]])
    total = sum(item[1] for bit, item in zip(flags, files) if bit == '1')
    parts = {}
    offsets = []
    for index, (path, size, _, stamp) in enumerate(files):
        if flags[index] == '0':
            continue
        part, offset = partial(cache, os.path.relpath(path, root), stamp, size) if cache else (path, 0)
        parts[index] = (part, offset)
        if offset:
            offsets.append((index, offset))
    done = sum(value for _, value in offsets)
    if local is not None:
        progress = Progress(total, local, name, True, cache, done)
        for i in indices:
            src = os.path.join(local, paths[i])
            dst = files[i][0]
            os.unlink(dst)
            if os.path.islink(src):
                os.symlink(os.readlink(src), dst)
            else:
                progress.copy(src, dst)
        return progress
    progress = Progress(total, root, name, done=done) if interactive else None
    for offset in range(0, len(flags), BLOCK_FLAGS):
        header('select', flags[offset:offset + BLOCK_FLAGS])
    if order is not None:
        for i in range(0, len(indices), 512):
            header('sequence', indices[i:i+512])
    for i in range(0, len(offsets), 256):
        header('offsets', offsets[i:i + 256])
    header('start')
    sys.stdout.buffer.flush()
    for index in indices:
        path, size, executable, _ = files[index]
        if progress:
            progress.file(path)
        part, offset = parts[index]
        with open(part, 'a+b') as dst:
            dst.seek(0)
            digest = copy_bytes(sys.stdin.buffer, dst, size - offset, progress,
                                prefix_digest(dst, offset))
            if read_header() != ['sha256', digest]:
                os.unlink(part)
                raise IOError('Ошибка проверки файла')
            os.fchmod(dst.fileno(), 0o700 if executable else 0o600)
        if cache:
            os.unlink(path)
            os.link(part, path)
    if read_header() != ['done']:
        raise IOError('Передача не завершена')
    return progress


def kind(path):
    if os.path.islink(path):
        return 'ссылка'
    return 'папка' if os.path.isdir(path) else 'файл'


def plan_changes(source, target, token):
    # Collect all decisions before touching the destination.
    changes = []
    policy = None

    def plan(src, dst):
        nonlocal policy
        if not os.path.lexists(dst):
            changes.append((src, dst, None))
            return
        incoming, existing = kind(src), kind(dst)
        if incoming == existing == 'папка':
            for name in sorted(os.listdir(src)):
                plan(os.path.join(src, name), os.path.join(dst, name))
            return
        regular = incoming == existing == 'файл'
        before = os.lstat(dst)
        choice = policy if regular else None
        if choice is None:
            header('conflict', dst, incoming, existing, identity(before))
            sys.stdout.buffer.flush()
            key, choice, remember = read_header()
            if key != token or choice not in ('skip', 'replace'):
                raise IOError('Копирование отменено')
            if regular and remember:
                policy = choice
        if choice == 'replace':
            changes.append((src, dst, before))

    plan(source, target)
    return changes


def commit(changes):
    for src, dst, before in changes:
        if before is None:
            if os.path.lexists(dst):
                raise FileExistsError(dst)
            os.rename(src, dst)
        else:
            current = os.lstat(dst)
            if not os.path.samestat(before, current) or before.st_ctime_ns != current.st_ctime_ns:
                raise IOError('Объект изменился при копировании: ' + dst)
            if kind(src) != 'папка' and kind(dst) != 'папка':
                os.replace(src, dst)
            else:
                backup = tempfile.mkdtemp(dir=os.path.dirname(dst), prefix='.t-launcher-')
                old = os.path.join(backup, 'original')
                os.rename(dst, old)
                try:
                    os.rename(src, dst)
                except BaseException:
                    os.rename(old, dst)
                    raise
                finally:
                    if not os.path.lexists(old):
                        os.rmdir(backup)
                shutil.rmtree(backup)


def receive(folder, name, token, source=None, interactive=False, cache=None, order=None):
    check_name(name)
    folder = os.path.realpath(folder)
    target = os.path.join(folder, name)
    if source is not None:
        if not os.path.isabs(source) or os.path.islink(source):
            raise ValueError('Выберите обычный файл или папку')
        source = os.path.realpath(source)
        if os.path.commonpath([source, target]) in (source, target):
            raise ValueError('Пути пересекаются')
        if order is None:
            planned = plan_changes(source, target, token)
    with tempfile.TemporaryDirectory(dir=cache or folder) as tmp:
        if source is None or order is not None:
            dest = os.path.join(tmp, 'new')
            files = []
            if source is not None:
                local_tree(source, dest, files)
            else:
                manifest(dest, read_header(), files)
                if read_header() != ['manifest']:
                    raise IOError('Список файлов неполон')
            filter_files(files, dest, order)
            changes = plan_changes(dest, target, token)
            progress = receive_selected(files, changes, dest, name, interactive, cache, order, source)
        else:
            progress = None
            if interactive:
                saved = [0]
                total = sum(local_size(src, source, cache, saved) for src, _, _ in planned)
                progress = Progress(total, source, name, True, cache, saved[0])
            copy = progress.copy if progress else shutil.copy2
            changes = []
            for index, (src, dst, before) in enumerate(planned):
                staged = os.path.join(tmp, str(index))
                if os.path.islink(src):
                    os.symlink(os.readlink(src), staged)
                elif os.path.isdir(src):
                    shutil.copytree(src, staged, symlinks=True, copy_function=copy)
                else:
                    copy(src, staged)
                changes.append((staged, dst, before))
        if interactive:
            progress.report(force=True)
            header('ready')
            sys.stdout.buffer.flush()
            if read_header() != [token, 'commit']:
                raise InterruptedError('Отменено')
        commit(changes)


action, *args = json.loads(sys.argv[1])
if action == 'send':
    send(*args)
elif action == 'inventory':
    print(json.dumps(inventory(*args)))
elif action in ('receive', 'batch'):
    order = None
    keep = False
    if action == 'batch':
        count, keep = read_header()
        order = {read_header()[0]: i for i in range(count)}
    job = args.pop() if len(args) == 6 else None
    with checkpoint(args[0], job, keep=keep) as cache:
        receive(*args, cache=cache, order=order)
elif action == 'discard':
    with checkpoint(*args, discard=True):
        pass
