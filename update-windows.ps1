$ErrorActionPreference = 'Stop'
$current = $env:TL_CURRENT
$next = $env:TL_NEW
$backup = $env:TL_BACKUP
$old = Get-Process -Id $env:TL_PID -ErrorAction SilentlyContinue
if ($old -and !$old.WaitForExit(60000)) { exit 1 }
try {
    for ($i=0; $i -lt 20; $i++) {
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
        Start-Process -FilePath (Join-Path $current 't-launcher.exe') -WorkingDirectory $current
    } catch {
        if (Test-Path -LiteralPath $current) { [IO.Directory]::Move($current, $next) }
        [IO.Directory]::Move($backup, $current)
        throw
    }
    [IO.Directory]::Delete((Split-Path -Parent $next))
} catch {
    Add-Type -AssemblyName System.Windows.Forms
    [System.Windows.Forms.MessageBox]::Show($_.Exception.Message, 't-launcher update failed')
}
