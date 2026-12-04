# SPDX-License-Identifier: GPL-3.0-or-later
# The .79 peer forwards to the runner's signed SMB server through WireGuard.
param($Player,$Adapter,$Service,$Root)
$ErrorActionPreference='Stop'
$user="MnShare$PID"
$account="$env:COMPUTERNAME\$user"
$share="MnMusic$PID"
$unc="\\192.0.2.79\$share"
$dir=Join-Path $Root 'package-audio'
$setup=Join-Path $Root 'provision-share.exe'
& cl.exe /nologo "$PSScriptRoot/share-account.c" "/Fe:$setup" mpr.lib advapi32.lib
if ($LASTEXITCODE) { throw 'Share account fixture build failed' }
if (Test-Path Y:\) { throw 'Test drive Y is already assigned' }
$pass='Mn!'+[guid]::NewGuid().ToString('N')
$madeUser=$false
$madeShare=$false
function Provision([string]$operation) {
    $info=[Diagnostics.ProcessStartInfo]::new($setup,"$operation $unc $account")
    $info.UseShellExecute=$false
    $info.RedirectStandardInput=$true
    $process=[Diagnostics.Process]::Start($info)
    $bytes=[Text.Encoding]::Unicode.GetBytes($pass)
    try {
        $stream=$process.StandardInput.BaseStream
        $stream.Write($bytes,0,$bytes.Length)
        $stream.Close()
        if (!$process.WaitForExit(30000)) { $process.Kill(); throw 'Share setup timed out' }
        if ($process.ExitCode) { throw "Share $operation failed ($($process.ExitCode))" }
    } finally { [Array]::Clear($bytes,0,$bytes.Length); $process.Dispose() }
}
function Read-Track($folder,[int]$expected) {
    $proc=Start-Process $Player -ArgumentList @('--verify-share',$folder,'track.flac') -PassThru
    try {
        if (!$proc.WaitForExit(30000)) { $proc.Kill(); throw 'Packaged read timed out' }
        if ($proc.ExitCode -ne $expected) { throw "Packaged read of $folder returned $($proc.ExitCode), expected $expected" }
    } finally { $proc.Dispose() }
}
try {
    New-LocalUser -Name $user -Password (ConvertTo-SecureString $pass -AsPlainText -Force) | Out-Null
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
    $pass=$null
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
    & $setup cleanup $unc 'Y:'
    if ($madeShare) { Remove-SmbShare -Name $share -Force }
    if ($madeUser) { Remove-LocalUser -Name $user }
}
