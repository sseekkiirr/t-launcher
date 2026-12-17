$ErrorActionPreference = 'Stop'
$version = (Get-Content -Raw package.json | ConvertFrom-Json).version
$archive = "release/t-launcher-$version-windows-x64.zip"
$work = Join-Path ([System.IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$dataPath = Join-Path $work 'test profile'
$appProcess = $null
try {
    New-Item -ItemType Directory -Path $dataPath -Force | Out-Null
    tar.exe -xf $archive -C $work
    if ($LASTEXITCODE -ne 0) { throw 'ZIP extraction failed' }
    $exe = Join-Path $work 't-launcher/t-launcher.exe'
    if ((Get-Item $exe).VersionInfo.ProductName -ne 't-launcher') { throw 'Invalid EXE metadata' }
    $appProcess = Start-Process -FilePath $exe -ArgumentList "--user-data-dir=`"$dataPath`"" -PassThru
    $filter = "ParentProcessId = $($appProcess.Id) AND Name = 'powershell.exe'"
    $deadline = (Get-Date).AddSeconds(35)
    do {
        Start-Sleep -Milliseconds 500
        $appProcess.Refresh()
        if ($appProcess.HasExited) { throw "Application exited with code $($appProcess.ExitCode)" }
        $terminal = Get-CimInstance -ClassName Win32_Process -Filter $filter
        if ($terminal -and $appProcess.MainWindowHandle -ne 0 -and (Test-Path (Join-Path $dataPath 'queue.json'))) {
            Write-Host "Packaged window and PowerShell started from ZIP"
            return
        }
    } while ((Get-Date) -lt $deadline)
    throw "Timeout: window=$($appProcess.MainWindowHandle), PowerShell=$($terminal.ProcessId), profile=$(Test-Path (Join-Path $dataPath 'queue.json'))"
} finally {
    if ($appProcess -and !$appProcess.HasExited) {
        $null = $appProcess.CloseMainWindow()
        if (!$appProcess.WaitForExit(5000)) { $appProcess.Kill($true); $appProcess.WaitForExit() }
    }
    Remove-Item -LiteralPath $work -Recurse -Force
}
