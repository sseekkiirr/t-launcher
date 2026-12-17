"""Native worker regression tests. Uses only a disposable local profile."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


class Client:
    def __init__(self, root):
        self.proc = subprocess.Popen([sys.argv[1], str(root)], text=True, encoding='utf-8',
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.seq = 0
        self.send('projects', dict(id='p', name='test'))

    def send(self, method, *args):
        self.seq += 1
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
        raise RuntimeError('Unexpected EOF')

    def phase(self, name):
        return self.until(lambda m, d: d.get('phase') == name)

    def stop(self):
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
    finally:
        c.stop()


with tempfile.TemporaryDirectory() as tmp:
    check(Path(tmp).resolve())
print('Native queue passed')
