import json
from pathlib import Path
import subprocess
import sys
import tempfile


def files(action, folder, src='', name='', replace=False):
    if action == 'copy':
        return transfer('receive', str(folder), name, replace, str(src))
    data = json.dumps([action, str(folder), str(src), name, replace])
    return json.loads(subprocess.check_output(
        [sys.executable, 'files.py'], input=data.encode()))


def transfer(*args, data=b'', ok=True, choices=None, flags=None):
    if args[0] == 'send':
        if flags is None:
            path = Path(args[1])
            flags = '1' * (sum(p.is_file() for p in path.rglob('*')) if path.is_dir() else 1)
        for i in range(0, len(flags), 8192):
            data += json.dumps(['select', flags[i:i+8192]]).encode() + b'\n'
        data += b'["start"]\n'

    if args[0] == 'receive':
        _, folder, name, replace, *source = args
        args = ['receive', folder, name, 'token', *source]
        if choices is None:
            choices = [('replace', True)] if replace else []
        prefix, mark, payload = data.partition(b'["manifest"]\n')
        data = prefix + mark
        for decision, remember in choices:
            data += json.dumps(['token', decision, remember]).encode() + b'\n'

        data += payload
    result = subprocess.run([sys.executable, 'transfer.py', json.dumps(args)],
                            input=data, capture_output=True)
    assert (result.returncode == 0) == ok, result.stderr
    if args[0] == 'receive':
        messages = result.stdout.splitlines(keepends=True)
        return b''.join(m for m in messages if json.loads(m)[0] == 'conflict')
    return result.stdout


with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    dest = root / 'папка'
    dest.mkdir()
    name = "hello 'world'.txt"
    source = root / name
    source.write_bytes(b'\x00test\xff')
    files('copy', dest, source, name)
    assert files('list', dest)['items'][0]['name'] == name
    transfer('receive', str(dest), name, False, str(source), choices=[('skip', False)])
    source.write_bytes(b'new')
    assert (dest / name).read_bytes() != source.read_bytes()
    files('copy', dest, source, name, True)
    assert (dest / name).read_bytes() == source.read_bytes()
    files('delete', dest, '', name)
    assert not (dest / name).exists()
    data = transfer('send', str(source))
    transfer('receive', str(dest), name, False, data=data)
    transfer('receive', str(dest), name, False, data=data, ok=False)
    transfer('receive', str(dest), name, True, data=data[:-1], ok=False)
    assert (dest / name).read_bytes() == source.read_bytes()
    transfer('receive', str(dest), '../bad', False, data=data, ok=False)
    files('copy', root, dest, 'backup')
    assert (root / 'backup' / name).read_bytes() == b'new'
    print('File tests passed')

    dest.joinpath('empty').mkdir()
    nested = dest / 'a b'
    nested.mkdir()
    script = nested / '.hidden'
    script.write_bytes(bytes(range(256)) * 4097)
    script.chmod(0o755)
    tree = transfer('send', str(dest))
    transfer('receive', str(root), 'remote', False, data=tree)
    remote = root / 'remote'
    assert (remote / 'empty').is_dir()
    assert (remote / 'a b' / '.hidden').stat().st_mode & 0o100
    (remote / 'extra').touch()
    transfer('receive', str(root), 'remote', True, data=tree[:-10], ok=False)
    assert (remote / 'extra').exists()
    damaged = tree.replace(b'new', b'bad', 1)
    transfer('receive', str(root), 'remote', True, data=damaged, ok=False)
    assert (remote / 'extra').exists()
    transfer('receive', str(root), 'remote', True, data=tree)
    assert (remote / 'extra').exists()
    transfer('receive', str(root), 'back', False, data=transfer('send', str(remote)))
    assert (root / 'back' / 'a b' / '.hidden').read_bytes() == script.read_bytes()
    transfer('receive', str(root), 'remote', True,
             data=tree.replace(b'"empty"', b'"../bad"'), ok=False)
    (dest / 'link').symlink_to(source)
    transfer('send', str(dest), ok=False)
    print('Directory round trip, rollback and integrity tests passed')

    incoming = root / 'incoming'
    incoming.mkdir()
    (incoming / 'nested').mkdir()
    for rel in ['a', 'b', 'nested/c', 'nested/new']:
        (incoming / rel).write_text('new')

    for local in (True, False):
        for i, (choices, expected) in enumerate([
            ([('skip', True)], ['old'] * 3),
            ([('replace', True)], ['new'] * 3),
            ([('skip', False), ('replace', True)], ['old', 'new', 'new']),
            ([('replace', False), ('skip', False), ('replace', False)], ['new', 'old', 'new']),
        ]):
            out = root / ('out-%s-%s' % (local, i))
            out.mkdir()
            (out / 'nested').mkdir()
            conflicts = [out / rel for rel in ['a', 'b', 'nested/c']]
            for path in conflicts + [out / 'nested/only-here']:
                path.write_text('old')
            flags = ''.join('1' if value == 'new' else '0' for value in expected) + '1'
            payload = transfer('send', str(incoming), flags=flags)
            prompts = transfer('receive', str(root), out.name, False,
                               str(incoming) if local else None,
                               data=b'' if local else payload, choices=choices)
            assert len(prompts.splitlines()) == len(choices)
            assert [path.read_text() for path in conflicts] == expected
            assert (out / 'nested/new').read_text() == 'new'
            assert (out / 'nested/only-here').read_text() == 'old'
    (out / 'b').unlink()
    (out / 'b').mkdir()
    (out / 'b/keep').touch()
    payload = transfer('send', str(incoming), flags='1011')
    prompts = transfer('receive', str(root), out.name, False, data=payload,
                       choices=[('replace', True), ('skip', False)])
    assert len(prompts.splitlines()) == 2 and (out / 'b/keep').exists()
    print('Merge conflict tests passed')

    sample = root / 'large'
    sample.mkdir()
    (sample / 'big.bin').write_bytes(b'x' * (4 * 1024 * 1024))
    (sample / 'small.txt').write_bytes(b'small')
    everything = transfer('send', str(sample), flags='11')
    selected = transfer('send', str(sample), flags='01')
    skipped = transfer('send', str(sample), flags='00')
    assert skipped.partition(b'["manifest"]\n')[2] == b'["done"]\n'
    assert selected.partition(b'["manifest"]\n')[2].startswith(b'small["sha256"')
    assert len(selected) < 512 and len(everything) > 4194304
    print('Stream bytes: all=%d, small only=%d, none=%d' %
          (len(everything), len(selected), len(skipped)))

    # Stop a local directory copy at its first file, before commit.
    local_dest = root / 'local-cancel'
    local_dest.mkdir()
    (local_dest / 'original').touch()
    with subprocess.Popen([sys.executable, 'transfer.py', json.dumps([
            'receive', str(local_dest), 'copy', 'token', str(sample), True])],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
        initial = json.loads(proc.stdout.readline())
        first = json.loads(proc.stdout.readline())
        assert initial == ['progress', 'copy', 0, 4194309]
        assert first[1] == 'copy/big.bin'
        proc.stdin.close()
        assert proc.wait(timeout=5) != 0
        assert list(local_dest.iterdir()) == [local_dest / 'original']
    print('Local directory cancellation passed')

    # Resume a folder, retaining a completed file and a partially saved sibling.
    import uuid
    job = str(uuid.uuid4())
    tree = root / 'snapshot'
    tree.mkdir()
    (tree / 'first').write_bytes(b'first')
    (tree / 'second').write_bytes(b'original')
    args = ['receive', str(root), 'snapshot-copy', 'token', None, False, job]

    def replay(data, success):
        proc = subprocess.run([sys.executable, 'transfer.py', json.dumps(args)],
                              input=data, capture_output=True)
        assert (proc.returncode == 0) == success, proc.stderr
        return [json.loads(line) for line in proc.stdout.splitlines()]

    full = transfer('send', str(tree))
    replay(full[:full.index(b'original') + 4], False)
    partial = transfer('send', str(tree)).partition(b'["manifest"]\n')
    events = replay(partial[0] + partial[1], False)
    assert ['offsets', [[0, 5], [1, 4]]] in events
    (tree / 'second').write_bytes(b'modified')
    changed = transfer('send', str(tree))
    changed = changed.replace(b'\nfirst["sha256"', b'\n["sha256"')
    events = replay(changed, True)
    assert ['offsets', [[0, 5]]] in events
    assert (root / 'snapshot-copy/second').read_bytes() == b'modified'
    assert not (root / ('.t-launcher-' + job)).exists()
    print('Folder offsets and changed source tests passed')
