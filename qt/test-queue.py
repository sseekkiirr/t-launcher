"""Native worker regression tests. Uses only a disposable local profile."""
import filecmp
import json
from pathlib import Path
import subprocess
import sys
import tempfile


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

    def until(self, predicate):
        for line in self.proc.stdout:
            msg = json.loads(line)
            data = msg.get('data', {})
            assert 'error' not in msg and msg.get('event') != 'error', msg
            assert data.get('phase') not in ('failed', 'interrupted'), msg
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


with tempfile.TemporaryDirectory() as tmp:
    try:
        check(Path(tmp).resolve())
    except Exception as exc:
        print('::error::Queue ' + repr(exc)[:600])
        raise
print('Native queue passed')
