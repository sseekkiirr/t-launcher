$ErrorActionPreference = 'Stop'
$current = $env:TL_CURRENT
$stage = $env:TL_STAGE
$next = Join-Path $stage 't-launcher-qt'
$leaf = Split-Path $current -Leaf
if ($leaf -notin @('t-launcher-qt', 't-launcher')) { throw 'Unexpected application directory' }
$exe = Join-Path $current ($leaf + '.exe')
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw 'Expected a dedicated t-launcher-qt directory'
}
if ($env:TL_ACTION -eq 'prepare') {
    Expand-Archive -LiteralPath (Join-Path $stage 'update.zip') -DestinationPath $stage
    foreach ($name in 't-launcher-qt.exe','tl-files.exe','Qt6Core.dll','platforms\qwindows.dll') {
        if (!(Test-Path -LiteralPath (Join-Path $next $name) -PathType Leaf)) { throw "Missing $name" }
    }
    if ([IO.File]::ReadAllText((Join-Path $next 'qt-version.txt')).Trim() -ne $env:TL_VERSION) {
        throw 'Unexpected application version'
    }
    if ($leaf -eq 't-launcher') {
        Rename-Item -LiteralPath (Join-Path $next 't-launcher-qt.exe') -NewName 't-launcher.exe'
    }
    exit 0
}
if ($env:TL_ACTION -ne 'replace') { throw 'Invalid action' }
$backup = $current + '.backup-' + [guid]::NewGuid().ToString()
try {
    $old = Get-Process -Id ([int]$env:TL_PID) -ErrorAction SilentlyContinue
    if ($old -and !$old.WaitForExit(60000)) { throw 'Application still running' }
    for ($i=0; $i -lt 20; ++$i) {
        try {
            [IO.Directory]::Move($current, $backup)
            break
        } catch {
            if ($i -eq 19) { throw }
            Start-Sleep -Milliseconds 500
        }
    }
    try {
        [IO.Directory]::Move($next, $current)
        if ($env:TL_MODE -eq 'check') {
            $p = Start-Process -FilePath $exe -WorkingDirectory $current -ArgumentList '--ui-check' -PassThru -Wait
            if ($p.ExitCode) { throw "Smoke check failed $($p.ExitCode)" }
        } else {
            Start-Process -FilePath $exe -WorkingDirectory $current
        }
    } catch {
        if (Test-Path -LiteralPath $current) { [IO.Directory]::Move($current, $next) }
        [IO.Directory]::Move($backup, $current)
        throw
    }
    [IO.File]::Delete((Join-Path $stage 'update.zip'))
    [IO.Directory]::Delete($stage)
} catch {
    if ($env:TL_MODE -ne 'check') {
        Add-Type -AssemblyName System.Windows.Forms
        [System.Windows.Forms.MessageBox]::Show($_.Exception.Message, 't-launcher update failed')
    }
    throw
}
