"""One private SSH/SFTP server per CI job, with no system accounts or shell access."""
import asyncio
import os
from pathlib import Path
import tempfile
import subprocess

import asyncssh


async def run(root):
    host_key = asyncssh.generate_private_key('ssh-ed25519')
    client_key = asyncssh.generate_private_key('ssh-ed25519')
    client_public = client_key.convert_to_public()
    keyfile = root / 'identity'
    keyfile.write_bytes(client_key.export_private_key('openssh'))
    if os.name == 'nt':
        # Windows OpenSSH checks the ACL rather than POSIX mode bits.
        subprocess.run(['powershell.exe', '-NoProfile', '-Command', """
            $ErrorActionPreference = 'Stop'
            $owner = [Security.Principal.WindowsIdentity]::GetCurrent().User
            $acl = [Security.AccessControl.FileSecurity]::new()
            $acl.SetOwner($owner)
            $acl.SetAccessRuleProtection($true, $false)
            $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
                $owner, 'FullControl', 'Allow'))
            Set-Acl -LiteralPath $env:FIXTURE_KEY -AclObject $acl
            $actual = Get-Acl -LiteralPath $env:FIXTURE_KEY
            if ($actual.Access.Count -ne 1) { throw 'Unexpected test key permissions' }
        """], env={**os.environ, 'FIXTURE_KEY': str(keyfile)}, check=True)
    else:
        keyfile.chmod(0o600)
    jail = root / 'sftp'
    jail.mkdir()

    class TestServer(asyncssh.SSHServer):
        def public_key_auth_supported(self):
            return True

        def validate_public_key(self, username, key):
            return username == 'runner' and key == client_public

    async def probe(process):
        # No client-supplied command is ever passed to a system shell.
        if process.command != 'pwd' or not process.get_terminal_type():
            process.exit(1)
            return
        process.stdout.write('/test-workspace\n')
        process.exit(0)

    async with asyncssh.listen(
        '127.0.0.1', 0, server_factory=TestServer, server_host_keys=[host_key],
        process_factory=probe,
        sftp_factory=lambda chan: asyncssh.SFTPServer(chan, chroot=str(jail)),
    ) as listener:
        port = listener.get_port()
        hosts = root / 'hosts'
        hosts.write_bytes(f'[127.0.0.1]:{port} '.encode() + host_key.export_public_key())
        config = root / 'config'
        config.write_text(
            'Host *\n  BatchMode yes\n  StrictHostKeyChecking yes\n'
            '  IdentitiesOnly yes\n  IdentityAgent none\n  GlobalKnownHostsFile none\n'
            f'  UserKnownHostsFile "{hosts.as_posix()}"\n', encoding='utf-8')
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
    with tempfile.TemporaryDirectory(prefix='launcher-') as tmp:
        asyncio.run(run(Path(tmp)))
