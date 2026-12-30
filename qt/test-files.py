"""Exercise the native helper over real SFTP inside a GitHub runner."""
import asyncio
import asyncssh
import json
import os
from pathlib import Path
import runpy
import tempfile

if os.environ.get('GITHUB_ACTIONS') != 'true':
    raise SystemExit('Only on runners')


class Test:
    disconnected = False
    resume_offset = None

    def sftp(self, chan, **kwargs):
        test = self

        class InterruptOnce(asyncssh.SFTPServer):
            first = True

            def write(self, file_obj, offset, data):
                if not test.disconnected and offset >= 524288:
                    test.disconnected = True
                    chan.get_connection().abort()
                    raise asyncssh.SFTPFailure('Test disconnect')
                if self.first and test.disconnected and test.resume_offset is None:
                    test.resume_offset = offset
                self.first = False
                return super().write(file_obj, offset, data)

        return InterruptOnce(chan, **kwargs)

    async def session(self, proc):
        proc.exit(1)

    async def measure(self, root, port):
        client = await asyncio.create_subprocess_exec(
            'build/tl-files', str(root),
            env=dict(os.environ, TL_TEST_PORT=str(port), TL_TEST_CONFIG=str(root/'config')),
            stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE)
        seq = conflicts = 0

        def send(method, *args):
            nonlocal seq
            seq += 1
            msg = dict(id=seq, method=method, args=args)
            client.stdin.write((json.dumps(msg)+'\n').encode())
            return seq

        async def call(method, *args):
            nonlocal conflicts
            resumed = False
            key = send(method, *args)
            while True:
                raw = await asyncio.wait_for(client.stdout.readline(), 20)
                if not raw:
                    status = await client.wait()
                    errors = (await client.stderr.read()).decode(errors='replace')
                    raise RuntimeError(f'{method} #{key}, exit {status}: {errors[-350:]}')
                msg = json.loads(raw)
                if 'error' in msg:
                    raise RuntimeError(msg['error'])
                data = msg.get('data', {})
                if data.get('phase') == 'interrupted' and self.disconnected and not resumed:
                    resumed = True
                    send('resumeTransfer', data['job'])
                    continue
                if data.get('phase') in ('failed', 'interrupted'):
                    raise RuntimeError(str(data))
                if msg.get('event') == 'conflict':
                    conflicts += 1
                    send('answer', data['key'], dict(response=0, checkboxChecked=True))
                if msg.get('id') == key:
                    return msg.get('result')

        try:
            send('projects', dict(id='p', name='local test', host='runner@127.0.0.1',
                                  port=str(port), key=str(root/'identity')))
            await call('files', 'p', 'mkdir', '/', '', 'new folder')
            await call('files', 'p', 'rename', '/', 'new folder', 'renamed')
            assert (await call('files', 'p', 'list', '/renamed'))['items'] == []
            await call('files', 'p', 'delete', '/', '', 'renamed')
            folder = root/'test folder'
            folder.mkdir()
            (folder/'empty').mkdir()
            for name in ['one', 'two']:
                (folder/name).write_bytes(os.urandom(1100001))
            for _ in range(2):
                await call('transfer', 'p', True, str(folder), '/', folder.name, False, True)
            assert self.resume_offset == 524288, self.resume_offset
            assert conflicts == 1, 'Expected exactly one apply-to-all decision'
            listing = await call('files', 'p', 'list', '/test folder')
            assert len(listing['items']) == 3
            by_name = {item['name']: item for item in listing['items']}
            assert by_name['empty']['dir']
            assert by_name['one']['size'] == 1100001
            assert by_name['one']['modified'] > 0
            assert by_name['one']['created'] == -1
            target = root/'downloads'
            target.mkdir()
            await call('transfer', 'p', False, '/test folder', str(target), folder.name, True, True)
            assert (target/folder.name/'empty').is_dir()
            for name in ['one', 'two']:
                assert (target/folder.name/name).read_bytes() == (folder/name).read_bytes()
            await call('files', 'p', 'delete', '/', '', folder.name)
            assert not (root/'sftp'/folder.name).exists()
            print('Qt worker SFTP round trip, merge, skip-all and deletion passed')
        finally:
            if client.returncode is None:
                send('stop')
                try:
                    await asyncio.wait_for(client.wait(), 8)
                except asyncio.TimeoutError:
                    client.kill()
                    await client.wait()


with tempfile.TemporaryDirectory(dir=os.environ['GITHUB_WORKSPACE']) as tmp:
    try:
        asyncio.run(runpy.run_path('packaging/loopback.py')['run'](Path(tmp), Test()))
    except Exception as exc:
        print('::error::' + repr(exc)[:600])
        raise
