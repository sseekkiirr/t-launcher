"""One private SSH/SFTP server per CI job, with no system accounts or shell access."""
import asyncio
import os
from pathlib import Path
import subprocess

import asyncssh


async def run(root, benchmark):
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

    async with asyncssh.listen(
        '127.0.0.1', 0, server_factory=TestServer, server_host_keys=[host_key],
        process_factory=benchmark.session,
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
        return await benchmark.measure(root, port)
