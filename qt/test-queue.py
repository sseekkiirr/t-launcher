"""Native worker regression tests. Uses only a disposable local profile."""
import filecmp
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time


class Client:
    def __init__(self, root):
        self.proc = subprocess.Popen([sys.argv[1], str(root)], text=True, encoding='utf-8',
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.seq = 0
        self.send('projects', dict(id='p', name='test'))

    def send(self, method, *args):
        self.seq += 1
        self.last = method
        print(json.dumps(dict(method=method, args=args, id=self.seq)), file=self.proc.stdin, flush=True)
        return self.seq

    def until(self, predicate, expected_error=False):
        for line in self.proc.stdout:
            msg = json.loads(line)
            data = msg.get('data', {})
            assert (expected_error or 'error' not in msg) and msg.get('event') != 'error', msg
            assert expected_error or data.get('phase') not in ('failed', 'interrupted'), msg
            if predicate(msg, data):
                return data
        raise RuntimeError(f'Unexpected EOF after {self.last}, exit {self.proc.wait()}: {self.proc.stderr.read()[-350:]}')

    def phase(self, name):
        return self.until(lambda m, d: d.get('phase') == name)

    def stop(self):
        if self.proc.poll() is not None:
            return
        self.send('stop')
        self.proc.communicate(timeout=10)
        assert self.proc.returncode == 0


def check(root):
    src = root/'folder'
    dest = root/'dest'
    dest.mkdir()
    src.mkdir()
    (src/'empty').mkdir()
    (src/'a').write_bytes(b'one')
    (src/'b').write_bytes(b'two')
    args = ['p', True, str(src), str(dest), src.name, True, True]
    c = Client(root)
    try:
        c.send('configureQueue', 'pause')
        c.send('transfer', *args)
        job = c.phase('queued')['job']
        c.send('folderFiles', job)
        c.until(lambda m, d: len(d.get('children') or []) == 2)
        c.send('editChild', job, 'move', 'b', 'a')
        c.send('editChild', job, 'pause', 'a')
        c.send('configureQueue', 'run')
        assert c.phase('copying')['file'] == 'folder/b'
        c.phase('paused')
        assert (dest/'folder/b').read_bytes() == b'two' and not (dest/'folder/a').exists()
        c.send('editChild', job, 'resume', 'a')
        c.phase('complete')
        assert (dest/'folder/a').read_bytes() == b'one' and (dest/'folder/empty').is_dir()
        (src/'a').write_bytes(b'updated')
        c.send('transfer', *args)
        q = c.until(lambda m, d: m.get('event') == 'conflict')
        c.send('answer', q['key'], dict(response=1, checkboxChecked=True))
        c.phase('complete')
        assert (dest/'folder/a').read_bytes() == b'updated'
        c.send('transfer', *args)
        c.until(lambda m, d: m.get('event') == 'conflict')
        c.stop()
        c = Client(root)
        job = c.phase('paused')['job']
        c.send('resumeTransfer', job)
        c.until(lambda m, d: m.get('event') == 'conflict')
        c.send('cancelTransfer', job)
        c.phase('cancelled')
        assert not list(dest.glob('.t-launcher-*'))

        # Pause a real upload to a second local directory and restart the worker.
        large = root/'large'
        with large.open('wb') as out:
            for n in range(64):
                out.write(bytes([n]) * 1048576)
        c.send('transfer', 'p', True, str(large), str(dest), large.name, True, False)
        job = c.until(lambda m, d: d.get('phase') == 'copying' and d['done'] > 0)['job']
        c.send('pauseTransfer', job)
        c.phase('paused')
        c.stop()
        saved = json.loads((root/'transfers'/(job+'.json')).read_text())
        offset, = saved['offsets'].values()
        assert 0 < offset < large.stat().st_size
        c = Client(root)
        assert c.phase('paused')['job'] == job
        c.send('resumeTransfer', job)
        assert c.phase('copying')['done'] == offset
        c.phase('complete')
        assert filecmp.cmp(large, dest/'large', shallow=False)
        assert not list(dest.glob('.t-launcher-*'))
        print('Resumed at byte', offset)
    finally:
        c.stop()


def check_preferences(root):
    dest = root/'dest'
    dest.mkdir()
    c = Client(root)
    try:
        request = c.send('files', '', 'mkdir', str(dest), '', 'Новая папка')
        c.until(lambda m, d: m.get('id') == request)
        assert (dest/'Новая папка').is_dir()
        (dest/'file').write_bytes(b'ok')
        for action, old in [('mkdir', ''), ('rename', 'file')]:
            request = c.send('files', '', action, str(dest), old, 'Новая папка')
            c.until(lambda m, d: m.get('id') == request and m['error'], expected_error=True)
        for old, new in [('Новая папка', 'Каталог'), ('file', 'renamed')]:
            request = c.send('files', '', 'rename', str(dest), old, new)
            c.until(lambda m, d: m.get('id') == request)
            assert not (dest/old).exists()
        assert (dest/'Каталог').is_dir() and (dest/'renamed').read_bytes() == b'ok'
        c.send('configureQueue', 'historyDays', 7)
        c.send('configureQueue', 'preferences', 128, 3)
        start = time.monotonic()
        for name in ('one', 'two'):
            src = root/name
            src.write_bytes(b'x' * 65536)
            c.send('transfer', 'p', True, str(src), str(dest), name, True, False)
        c.phase('complete')
        c.phase('complete')
        assert time.monotonic() - start >= 0.85
        assert (root/'one').exists() and (root/'two').exists()
        moved = root/'moved'
        moved.mkdir()
        (moved/'file').write_bytes(b'ok')
        c.send('transfer', 'p', True, str(moved), str(dest), moved.name, True, True, True)
        c.phase('complete')
        assert not moved.exists() and (dest/'moved/file').read_bytes() == b'ok'
    finally:
        c.stop()
    c = Client(root)
    try:
        state = c.until(lambda m, d: m.get('event') == 'queue-state')
        assert state['limit'] == 3 and state['days'] == 7 and state['speed'] == 128
        def history():
            request = c.send('history')
            entries = []
            def receive(msg, data):
                if msg.get('id') != request:
                    return False
                entries.extend(msg['result']['entries'])
                return True
            c.until(receive)
            return entries

        entries = history()
        assert len(entries) == 3 and entries[-1]['move']
        assert all(entry['projectId'] == 'p' for entry in entries)
        missing = root/'missing'
        c.send('transfer', 'p', True, str(missing), str(dest), missing.name, True, False)
        error = c.until(lambda m, d: d.get('phase') == 'interrupted', expected_error=True)
        c.send('cancelTransfer', error['job'])
        c.phase('cancelled')
        entries = history()
        assert len(entries) == 4 and entries[-1]['phase'] == 'failed'
        assert entries[-1]['source'] == str(missing) and entries[-1]['reason']
        assert Path(entries[-1]['destination']) == dest/missing.name
        c.send('configureQueue', 'historyDays', 0)
        assert history() == []
    finally:
        c.stop()


with tempfile.TemporaryDirectory() as tmp:
    check_preferences(Path(tmp).resolve())

with tempfile.TemporaryDirectory() as tmp:
    try:
        check(Path(tmp).resolve())
    except Exception as exc:
        print('::error::Queue ' + repr(exc)[:600])
        raise
print('Native queue passed')
