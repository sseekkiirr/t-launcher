$ErrorActionPreference = 'Stop'
wsl.exe --import tl-test "$env:RUNNER_TEMP\tl-test" "$PWD\rootfs.tar" --version 1
if ($LASTEXITCODE) { throw 'WSL import failed' }
wsl.exe -d tl-test --exec /bin/sh -ec 'which vim nano htop stty'
if ($LASTEXITCODE) { throw 'Missing WSL test programs' }
