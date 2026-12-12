param([Parameter(Mandatory)][string]$Package,[Parameter(Mandatory)][string]$Version,[switch]$TestMix,[switch]$Fixture,[switch]$LiveDiscovery)
$ErrorActionPreference = 'Stop'
$archive = (Resolve-Path $Package).Path
$dir = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid())
try {
    Expand-Archive -LiteralPath $archive -DestinationPath $dir
    $app = Start-Process (Join-Path $dir 'MANTRA.exe') -WorkingDirectory $dir -PassThru
    $timeout = [DateTime]::UtcNow.AddSeconds(45)
    do {
        Start-Sleep -Milliseconds 300
        $app.Refresh()
        if ($app.HasExited) { throw "Exited during startup with code $($app.ExitCode)" }
        $ready = $app.MainWindowTitle -like "*Local listening preview $Version" -and $app.Responding
    } until ($ready -or [DateTime]::UtcNow -gt $timeout)
    if (!$ready) { throw "Player window missing or unresponsive. Observed '$($app.MainWindowTitle)'" }
    Write-Output "Opened '$($app.MainWindowTitle)' from SHA256 $((Get-FileHash $archive).Hash)"
    if ($TestMix -or $LiveDiscovery) { & "$PSScriptRoot/test-mix-window.ps1" $app -Fixture:$Fixture -LiveOnly:$LiveDiscovery; $app.Refresh() }
    if (!$app.CloseMainWindow() -or !$app.WaitForExit(10000) -or $app.ExitCode -ne 0) { throw 'Player failed to close cleanly' }
} finally {
    if ($app -and !$app.HasExited) { $app.Kill(); $app.WaitForExit() }
    if (Test-Path $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
}
