# SPDX-License-Identifier: GPL-3.0-or-later
# Only used on a disposable Windows CI runner. The tunnel has no default route.
param($Guard,$Client,$Root,$Listeners)
$ErrorActionPreference='Stop'
$msi=Join-Path $Root 'wireguard.msi'
Invoke-WebRequest -UseBasicParsing 'https://download.wireguard.com/windows-client/wireguard-amd64-1.1.1.msi' -OutFile $msi
$signature=Get-AuthenticodeSignature $msi
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'WireGuard') { throw 'Unexpected WireGuard signature' }
$install=Start-Process msiexec.exe -ArgumentList "/i `"$msi`" /qn DO_NOT_LAUNCH=1 /norestart" -PassThru -Wait
if ($install.ExitCode -notin 0,3010) { throw "WireGuard installation failed: $($install.ExitCode)" }
$wg=Join-Path $env:ProgramFiles 'WireGuard/wg.exe'
$manager=Join-Path $env:ProgramFiles 'WireGuard/wireguard.exe'
$name='mantra-test'
$conf=Join-Path $Root "$name.conf"
$service='WireGuardTunnel$'+$name
$key=& $wg genkey
if ($LASTEXITCODE) { throw 'Could not generate disposable tunnel key' }
Set-Content -Encoding ascii $conf "[Interface]`nPrivateKey = $key`nAddress = 192.0.2.77/32, fd37:97c3::77/128"
function Adapter {
    $until=[DateTime]::UtcNow.AddSeconds(25)
    do {
        $device=Get-NetAdapter -Name $name -ErrorAction SilentlyContinue
        if ($device.Status -eq 'Up') { return $device }
        Start-Sleep -Milliseconds 250
    } until ([DateTime]::UtcNow -gt $until)
    throw 'Test tunnel did not appear'
}
function Verify-OtherRoutesBlocked {
    foreach ($listener in $Listeners) {
        $ep=$listener.LocalEndpoint
        & $Client $ep.Address.ToString() $ep.Port
        if ($LASTEXITCODE -ne 5) { throw "Off-tunnel connection was not blocked for $ep" }
    }
}
try {
    & $manager /installtunnelservice $conf
    if ($LASTEXITCODE) { throw 'Tunnel service installation failed' }
    $first=Adapter
    & $Guard $Client $first.ifIndex
    if ($LASTEXITCODE) { throw 'Could not install fixture policy' }
    Verify-OtherRoutesBlocked
    Stop-Service -Name $service
    if ((Get-NetAdapter -Name $name -ErrorAction SilentlyContinue).Status -eq 'Up') { throw 'Tunnel still active' }
    Verify-OtherRoutesBlocked
    Start-Service -Name $service
    $second=Adapter
    if ($first.InterfaceGuid -ne $second.InterfaceGuid) { throw 'Unexpected replacement adapter' }
    Verify-OtherRoutesBlocked
    Write-Output 'Persistent rules denied IPv4 and IPv6 off-tunnel clients before, during and after a WireGuard tunnel service restart.'
} finally {
    if (Get-Service -Name $service -ErrorAction SilentlyContinue) { & $manager /uninstalltunnelservice $name }
    Remove-Item $conf -Force -ErrorAction SilentlyContinue
}
