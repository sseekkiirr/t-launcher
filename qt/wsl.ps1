$ErrorActionPreference = 'Stop'
$base = 'https://dl-cdn.alpinelinux.org/alpine/v3.21/releases/x86_64'
$file = 'alpine-minirootfs-3.21.3-x86_64.tar.gz'
Invoke-WebRequest "$base/$file" -OutFile $file
$hash = (Invoke-RestMethod "$base/$file.sha256").Split(' ')[0]
if ((Get-FileHash $file).Hash -ne $hash) { throw 'Invalid rootfs hash' }
wsl.exe --import tl-test "$env:RUNNER_TEMP\tl-test" $file --version 1
if ($LASTEXITCODE) { throw 'WSL import failed' }
wsl.exe -d tl-test --exec apk add --no-cache vim nano htop ncurses-terminfo-base
if ($LASTEXITCODE) { throw 'WSL apk failed' }
