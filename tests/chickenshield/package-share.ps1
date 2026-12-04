# SPDX-License-Identifier: GPL-3.0-or-later
# The .79 peer forwards to the runner's signed SMB server through WireGuard.
param($Player,$Adapter,$Service,$Root)
$ErrorActionPreference='Stop'
$user="MnShare$PID"
$account="$env:COMPUTERNAME\$user"
$share="MnMusic$PID"
$unc="\\192.0.2.79\$share"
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
$secret=ConvertTo-SecureString ('Mn!'+[guid]::NewGuid().ToString('N')) -AsPlainText -Force
$madeUser=$false
$madeShare=$false
function Provision([string]$operation) {
    $ptr=[Runtime.InteropServices.Marshal]::SecureStringToGlobalAllocUnicode($secret)
    try {
        $code=[ShareFixture]::ConfigureShare($operation,$unc,$account,$ptr)
        if ($code) {
            $events=Get-WinEvent -FilterHashtable @{LogName='Security';Id=4625;StartTime=(Get-Date).AddMinutes(-2)} -ErrorAction SilentlyContinue
            foreach ($event in $events) {
                $data=([xml]$event.ToXml()).Event.EventData.Data
                if (($data | Where-Object Name -eq TargetUserName).'#text' -eq $user) {
                    $status=($data | Where-Object Name -eq Status).'#text'
                    $substatus=($data | Where-Object Name -eq SubStatus).'#text'
                    Write-Output "Fixture logon status $status ($substatus)"
                    break
                }
            }
            throw "Share $operation failed (Win32 $code)"
        }
    } finally { [Runtime.InteropServices.Marshal]::ZeroFreeGlobalAllocUnicode($ptr) }
}
function Read-Track($folder,[int]$expected) {
    $proc=Start-Process $Player -ArgumentList @('--verify-share',$folder,'track.flac') -PassThru
    try {
        if (!$proc.WaitForExit(30000)) { $proc.Kill(); throw 'Packaged read timed out' }
        if ($proc.ExitCode -ne $expected) { throw "Packaged read of $folder returned $($proc.ExitCode), expected $expected" }
    } finally { $proc.Dispose() }
}
try {
    New-LocalUser -Name $user -Password $secret | Out-Null
    $madeUser=$true
    New-Item -ItemType Directory $dir | Out-Null
    Copy-Item tests/mix-silence.flac (Join-Path $dir 'track.flac')
    & icacls.exe $dir /grant "${account}:(OI)(CI)RX" | Out-Null
    if ($LASTEXITCODE) { throw 'Fixture ACL setup failed' }
    New-SmbShare -Name $share -Path $dir -ReadAccess $account | Out-Null
    $madeShare=$true
    Provision 'map'
    $key=[Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\MANTRA\ChickenShield')
    try { $key.SetValue('Adapter',([guid]$Adapter.InterfaceGuid).ToByteArray(),[Microsoft.Win32.RegistryValueKind]::Binary) } finally { $key.Close() }
    # Windows already has a working authenticated mapping. The player
    # must still refuse it until a share-scoped credential is available.
    if (!(Test-Path 'Y:\track.flac')) { throw 'Windows mapping negative control is unavailable' }
    Read-Track 'Y:\' 1
    Provision 'save'
    $secret.Dispose()
    Read-Track 'Y:\' 0
    Read-Track $unc 0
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
        if (!(Get-NetAdapter | Where-Object { $_.Status -eq 'Up' -and $_.ifIndex -ne $Adapter.ifIndex })) { throw 'Missing live alternate network' }
        $proc.StandardInput.Write('R');$proc.StandardInput.Flush()
        if (!$proc.WaitForExit(20000) -or $proc.ExitCode -ne 1) { throw 'Open decoder did not stop after VPN loss' }
    } finally { if (!$proc.HasExited) { $proc.Kill() }; $proc.Dispose() }
    Read-Track $unc 1
    Start-Service -Name $Service
    $null=Adapter
    foreach ($restart in 1,2) { Read-Track 'Y:\' 0; Read-Track $unc 0 }
    Write-Output 'Packaged MANTRA browsed and decoded mapped and UNC FLAC with the alternate account, stopped on tunnel loss and reopened after reconnect and application restart.'
} finally {
    $null=[ShareFixture]::ConfigureShare('cleanup',$unc,$account,[IntPtr]::Zero)
    if ($madeShare) { Remove-SmbShare -Name $share -Force }
    if ($madeUser) { Remove-LocalUser -Name $user }
}
