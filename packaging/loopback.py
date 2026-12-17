"""One private SSH/SFTP server per CI job, with no system accounts or shell access."""
import asyncio
import os
from pathlib import Path
import tempfile
import subprocess

import asyncssh


async def run(root, benchmark=None):
    host_key = asyncssh.generate_private_key('ssh-ed25519')
    keyfile = root / 'identity'
    # Let the same OpenSSH installation as the client create its native key ACL.
    subprocess.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-f', str(keyfile)],
                   check=True)
    client_public = asyncssh.read_public_key(str(keyfile) + '.pub')
    if os.name == 'nt':
        sid = subprocess.check_output(
            ['powershell.exe', '-NoProfile', '-Command',
             '[System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value'],
            text=True).strip()
        subprocess.run(['icacls', str(keyfile), '/inheritance:r',
                        '/grant:r', f'*{sid}:(F)'], check=True)
        subprocess.run(['icacls', str(keyfile), '/remove', '*S-1-3-4'], check=True)
    jail = root / 'sftp'
    jail.mkdir()

    class TestServer(asyncssh.SSHServer):
        def public_key_auth_supported(self):
            return True

        def validate_public_key(self, username, key):
            return username == 'runner' and key == client_public

    async def probe(process):
        if benchmark:
            return await benchmark.session(process)
        # No client-supplied command is ever passed to a system shell.
        if process.command != 'pwd' or not process.get_terminal_type():
            process.exit(1)
            return
        process.stdout.write('/test-workspace\n')
        process.exit(0)

    async with asyncssh.listen(
        '127.0.0.1', 0, server_factory=TestServer, server_host_keys=[host_key],
        process_factory=probe,
        sftp_factory=lambda chan: getattr(benchmark, 'sftp', asyncssh.SFTPServer)(chan, chroot=str(jail)),
    ) as listener:
        port = listener.get_port()
        hosts = root / 'hosts'
        hosts.write_bytes(f'[127.0.0.1]:{port} '.encode() + host_key.export_public_key())
        config = root / 'config'
        config.write_text(
            'Host *\n  BatchMode yes\n  StrictHostKeyChecking yes\n'
            '  IdentitiesOnly yes\n  IdentityAgent none\n  GlobalKnownHostsFile none\n'
            f'  UserKnownHostsFile "{hosts.as_posix()}"\n', encoding='utf-8')
        if benchmark:
            return await benchmark.measure(root, port)
        client = await asyncio.create_subprocess_exec(
            'node', 'packaging/loopback.cjs', str(root), str(port))
        try:
            if await asyncio.wait_for(client.wait(), 45):
                raise RuntimeError('SSH/SFTP check failed')
        finally:
            if client.returncode is None:
                client.kill()
                await client.wait()


if __name__ == '__main__':
    if os.getenv('GITHUB_ACTIONS') != 'true':
        raise SystemExit('Only for GitHub Actions runners')
    try:
        with tempfile.TemporaryDirectory(dir=os.environ['GITHUB_WORKSPACE'], prefix='launcher-') as tmp:
            asyncio.run(run(Path(tmp)))
    except Exception as error:
        print('::error title=Loopback fixture::' + str(error).replace('\n', ' ')[:500])
        raise
