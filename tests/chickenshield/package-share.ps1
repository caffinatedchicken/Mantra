# SPDX-License-Identifier: GPL-3.0-or-later
# The .79 peer forwards to the independent loopback SMB test server through WireGuard.
param($Player,$Adapter,$Service,$Root,$PrimaryConfig,$ManagerPath,$TestPeer)
$ErrorActionPreference='Stop'
$user="MnShare$PID"
$account="TESTNAS\$user"
$share="MnMusic$PID"
$unc="\\192.0.2.79\$share"
$named="\\mantra-nas.invalid\$share"
$dir=Join-Path $Root 'package-audio'
$setup=Join-Path $env:RUNNER_TEMP "mantra-provision-$PID.dll"
& cl.exe /nologo /LD "$PSScriptRoot/share-account.c" "/Fe:$setup" mpr.lib advapi32.lib
if ($LASTEXITCODE) { throw 'Share account fixture build failed' }
if (Test-Path Y:\) { throw 'Test drive Y is already assigned' }
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class ShareFixture {
    [DllImport(@"$setup", CharSet=CharSet.Unicode, ExactSpelling=true)]
    public static extern uint ConfigureShare(string operation,string unc,string account,IntPtr password);
}
"@
$password='Mn!'+[guid]::NewGuid().ToString('N')
$secret=ConvertTo-SecureString $password -AsPlainText -Force
$nas=$null
function Provision([string]$operation,[string]$target=$unc) {
    $ptr=[Runtime.InteropServices.Marshal]::SecureStringToGlobalAllocUnicode($secret)
    try {
        $code=[ShareFixture]::ConfigureShare($operation,$target,$account,$ptr)
        if ($code) {
            throw "Share $operation failed (Win32 $code)"
        }
    } finally { [Runtime.InteropServices.Marshal]::ZeroFreeGlobalAllocUnicode($ptr) }
}
function Read-Track($folder,[int]$expected,[string]$mode='') {
    $arguments=@('--verify-share',$folder,'track.flac')
    if ($mode) { $arguments+=$mode }
    $proc=Start-Process $Player -ArgumentList $arguments -PassThru
    try {
        if (!$proc.WaitForExit(30000)) { $proc.Kill(); throw 'Packaged read timed out' }
        if ($proc.ExitCode -ne $expected) { throw "Packaged read of $folder returned $($proc.ExitCode), expected $expected" }
    } finally { $proc.Dispose() }
}
function Check-Https([string]$name,[int]$expected) {
    $start=[Diagnostics.ProcessStartInfo]::new($Player,"--verify-https $name")
    $start.UseShellExecute=$false
    $start.RedirectStandardError=$true
    $p=[Diagnostics.Process]::Start($start)
    try {
        $errors=$p.StandardError.ReadToEndAsync()
        if (!$p.WaitForExit(30000)) { $p.Kill(); throw 'Protected HTTPS timed out' }
        $code=$p.ExitCode
        if ($code -ne $expected) {
            # No request data, file paths or stack dumps in CI logs.
            $category=[regex]::Match($errors.Result,'(?m)^(panic:|fatal error:|runtime:)')
            if ($category.Success) { Write-Host ("Go runtime failure: "+$category.Value) }
            throw "Unexpected HTTPS result for $name ($code), expected $expected"
        }
    } finally { $p.Dispose() }
}
. "$PSScriptRoot/underlay.ps1"
. "$PSScriptRoot/alternate-ipv6.ps1"
$capture=$null
$captureComplete=$false
$cert=$null
try {
    New-Item -ItemType Directory $dir | Out-Null
    Copy-Item tests/mix-silence.flac (Join-Path $dir 'track.flac')
    $bin=Join-Path $Root 'testnas'
    dotnet build "$PSScriptRoot/testnas/TestNas.csproj" -c Release -o $bin
    if ($LASTEXITCODE) { throw 'Independent SMB fixture build failed' }
    $start=[Diagnostics.ProcessStartInfo]::new((Join-Path $bin 'TestNas.exe'),("`"{0}`" {1} {2}" -f $dir,$share,$user))
    $start.UseShellExecute=$false
    $start.RedirectStandardInput=$true
    $start.RedirectStandardOutput=$true
    $nas=[Diagnostics.Process]::Start($start)
    $nas.StandardInput.WriteLine($password)
    $line=$nas.StandardOutput.ReadLineAsync()
    if (!$line.Wait(15000) -or $line.Result -ne 'ready') { throw 'Independent SMB fixture startup failed' }
    Provision 'map'
    $key=[Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\MANTRA\ChickenShield')
    try { $key.SetValue('Adapter',([guid]$Adapter.InterfaceGuid).ToByteArray(),[Microsoft.Win32.RegistryValueKind]::Binary) } finally { $key.Close() }
    # Windows already has a working authenticated mapping. The player
    # must still refuse it until a share-scoped credential is available.
    if (!(Test-Path 'Y:\track.flac')) { throw 'Windows mapping negative control is unavailable' }
    Read-Track 'Y:\' 1
    Read-Track 'Y:\' 1 'drop'
    $password | python "$PSScriptRoot/prompt-ui.py" $Player
    $password=$null
    if ($LASTEXITCODE) { throw 'Packaged share credential dialog check failed' }
    Provision 'save' $named
    Set-DnsClientServerAddress -InterfaceIndex $Adapter.ifIndex -ServerAddresses '192.0.2.78'
    $encoderProbe=Join-Path $Root 'encoder-network.exe'
    & cl.exe /nologo /std:c++17 /EHsc /MT /O2 /Gy /D_WIN32_WINNT=0x0A00 /DUNICODE /D_UNICODE "$PSScriptRoot/encoder-network.cpp" "/Fe:$encoderProbe" ws2_32.lib userenv.lib ole32.lib advapi32.lib
    if ($LASTEXITCODE) { throw 'Could not build encoder isolation fixture' }
    & $encoderProbe
    if ($LASTEXITCODE) { throw 'Isolated encoder or its independent connectivity control failed' }
    $capture=Start-UnderlayCapture $Root
    Send-CaptureControl $capture 'before'
    Check-Https 'mantra-nas.invalid' 1
    $cert=Import-Certificate -FilePath (Join-Path $Root 'test-tls.cer') -CertStoreLocation 'Cert:\LocalMachine\Root'
    Check-Https 'mantra-nas.invalid' 0
    Check-Https 'fd37:97c3::78' 0
    Check-Https '192.0.2.79' 1
    Read-Track $named 0
    $secret.Dispose()
    Read-Track 'Y:\' 0
    Read-Track $unc 0
    Read-Track $unc 0 'drop'
    Read-Track 'Y:\' 0 'drop'
    $si=[Diagnostics.ProcessStartInfo]::new($Player,'--verify-share Y:\ track.flac hold')
    $si.UseShellExecute=$false
    $si.RedirectStandardInput=$true
    $si.RedirectStandardOutput=$true
    $proc=[Diagnostics.Process]::Start($si)
    try {
        $buf=New-Object char[] 1
        $ready=$proc.StandardOutput.ReadAsync($buf,0,1)
        if (!$ready.Wait(30000) -or $ready.Result -ne 1 -or $buf[0] -ne 'R') { throw 'Packaged decoder did not read the initial PCM frame' }
        Stop-Service -Name $Service
        Send-CaptureControl $capture 'down'
        if (!(Get-NetAdapter | Where-Object { $_.Status -eq 'Up' -and $_.ifIndex -ne $Adapter.ifIndex })) { throw 'Missing live alternate network' }
        $proc.StandardInput.Write('R');$proc.StandardInput.Flush()
        if (!$proc.WaitForExit(20000) -or $proc.ExitCode -ne 1) { throw 'Open decoder did not stop after VPN loss' }
    } finally { if (!$proc.HasExited) { $proc.Kill() }; $proc.Dispose() }
    Read-Track $unc 1
    Read-Track $unc 1 'drop'
    Read-Track $named 1
    Check-Https 'mantra-nas.invalid' 1
    Check-Https 'fd37:97c3::78' 1
    $localTrack=Join-Path $dir 'track.flac'
    $localPlayer=Start-Process $Player -ArgumentList ('--verify-local-flac "'+$localTrack+'"') -PassThru
    try {
        if (!$localPlayer.WaitForExit(15000)) { $localPlayer.Kill(); throw 'Offline local FLAC timed out' }
        if ($localPlayer.ExitCode -ne 0) { throw 'Packaged player failed to decode the full local FLAC during tunnel loss' }
        Write-Output 'Packaged player decoded every frame of the local FLAC while the selected tunnel was down.'
    } finally { $localPlayer.Dispose() }
    Test-AlternateIPv6 $PrimaryConfig $ManagerPath $TestPeer $Adapter.InterfaceGuid
    Start-Service -Name $Service
    $restored=Adapter
    Set-DnsClientServerAddress -InterfaceIndex $restored.ifIndex -ServerAddresses '192.0.2.78'
    Check-Https 'mantra-nas.invalid' 0
    Check-Https 'fd37:97c3::78' 0
    foreach ($restart in 1,2) { Read-Track 'Y:\' 0; Read-Track $unc 0; Read-Track $named 0 }
    Read-Track 'Y:\' 0 'drop'
    Send-CaptureControl $capture 'after'
    Start-Sleep -Milliseconds 300
    $captureComplete=$true
    Write-Output 'Packaged MANTRA browsed and decoded mapped and UNC FLAC with the alternate account, stopped on tunnel loss and reopened after reconnect and application restart.'
} finally {
    try { if ($capture) { Stop-UnderlayCapture $capture $captureComplete } } finally {
        if ($cert) { Remove-Item ("Cert:\LocalMachine\Root\"+$cert.Thumbprint) }
        $null=[ShareFixture]::ConfigureShare('cleanup',$named,$account,[IntPtr]::Zero)
        $null=[ShareFixture]::ConfigureShare('cleanup',$unc,$account,[IntPtr]::Zero)
        if ($nas) {
            $nas.StandardInput.Close()
            if (!$nas.WaitForExit(3000)) { $nas.Kill() }
            $nas.Dispose()
        }
    }
}
