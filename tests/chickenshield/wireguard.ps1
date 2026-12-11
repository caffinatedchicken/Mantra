# SPDX-License-Identifier: GPL-3.0-or-later
# Only used on a disposable Windows CI runner. The tunnel has no default route.
param($Guard,$Client,$Root,$Listeners,$Bound,$Password,$Share)
$ErrorActionPreference='Stop'
$msi=Join-Path $Root 'wireguard.msi'
Invoke-WebRequest -UseBasicParsing 'https://download.wireguard.com/windows-client/wireguard-amd64-1.1.1.msi' -OutFile $msi
$signature=Get-AuthenticodeSignature $msi
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'WireGuard') { throw 'Unexpected WireGuard signature' }
$install=Start-Process msiexec.exe -ArgumentList "/i `"$msi`" /qn DO_NOT_LAUNCH=1 /norestart" -PassThru -Wait
if ($install.ExitCode -notin 0,3010) { throw "WireGuard installation failed: $($install.ExitCode)" }
$manager=Join-Path $env:ProgramFiles 'WireGuard/wireguard.exe'
$name='mantra-test'
$conf=Join-Path $Root "$name.conf"
$service='WireGuardTunnel$'+$name
$keys=@(python -c "from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey; import base64; keys=[X25519PrivateKey.generate() for _ in range(2)]; print(chr(10).join(base64.b64encode(v).decode() for k in keys for v in (k.private_bytes_raw(),k.public_key().public_bytes_raw())))")
if ($LASTEXITCODE -or $keys.Count -ne 4) { throw 'Could not generate disposable test peer identities' }
$key,$clientPublic,$peerKey,$peerPublic=$keys
$peerExe=Join-Path $Root 'test-peer.exe'
Push-Location "$PSScriptRoot/wgpeer"
try {
    go build -mod=mod -o $peerExe .
    if ($LASTEXITCODE) { throw 'WireGuard test peer build failed' }
} finally { Pop-Location }
$peerStart=[Diagnostics.ProcessStartInfo]::new($peerExe)
$peerStart.UseShellExecute=$false
$peerStart.EnvironmentVariables['MANTRA_FIXTURE_CERT']=(Join-Path $Root 'test-tls.cer')
$peerStart.RedirectStandardInput=$true
$peerStart.RedirectStandardOutput=$true
$peer=$null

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
    $peer=[Diagnostics.Process]::Start($peerStart)
    $peer.StandardInput.WriteLine($peerKey)
    $peer.StandardInput.WriteLine($clientPublic)
    $ready=$peer.StandardOutput.ReadLineAsync()
    if (!$ready.Wait(12000) -or $ready.Result -notmatch '^ready ([0-9]+)$') { throw 'Userspace tunnel peer did not start' }
    $peerPort=[int]$ready.Result.Substring(6)
    Set-Content -Encoding ascii $conf "[Interface]`nPrivateKey = $key`nAddress = 192.0.2.77/32, fd37:97c3::77/128`n[Peer]`nPublicKey = $peerPublic`nEndpoint = 127.0.0.1:$peerPort`nAllowedIPs = 192.0.2.78/32, 192.0.2.79/32, fd37:97c3::78/128"
    & $manager /installtunnelservice $conf
    if ($LASTEXITCODE) { throw 'Tunnel service installation failed' }
    $first=Adapter
    & $Guard $Client $first.ifIndex $Bound
    if ($LASTEXITCODE) { throw 'Could not install fixture policy' }
    Verify-OtherRoutesBlocked
    function Verify-TunnelRead($index,$shouldSucceed) {
        foreach ($ip in '192.0.2.78','fd37:97c3::78') {
            $Password | & $Bound $index $ip 445 $Share
            if (($LASTEXITCODE -eq 0) -ne $shouldSucceed) { throw "Unexpected SMB result for $ip (expected success: $shouldSucceed)" }
        }
    }
    Verify-TunnelRead $first.ifIndex $true
    if ($env:MANTRA_PACKAGE_TEST) {
        & "$PSScriptRoot/package-share.ps1" -Player $env:MANTRA_PACKAGE_TEST -Adapter $first -Service $service -Root $Root -PrimaryConfig $conf -ManagerPath $manager -TestPeer $peer
        # The package test owns its disconnect and reconnect. The independent
        # shield-fixture job below exercises the low-level dual-stack client.
        return
    }
    Stop-Service -Name $service
    if ((Get-NetAdapter -Name $name -ErrorAction SilentlyContinue).Status -eq 'Up') { throw 'Tunnel still active' }
    Verify-OtherRoutesBlocked
    Verify-TunnelRead $first.ifIndex $false
    Start-Service -Name $service
    $second=Adapter
    if ($first.InterfaceGuid -ne $second.InterfaceGuid) { throw 'Unexpected replacement adapter' }
    Verify-OtherRoutesBlocked
    Verify-TunnelRead $second.ifIndex $true
    Write-Output 'Bound SMB reads succeeded over IPv4 and IPv6 inside WireGuard before and after restart, and failed with the adapter down.'
    Write-Output 'Persistent rules denied IPv4 and IPv6 off-tunnel clients before, during and after a WireGuard tunnel service restart.'
} finally {
    if (Get-Service -Name $service -ErrorAction SilentlyContinue) { & $manager /uninstalltunnelservice $name }
    if ($peer) { $peer.StandardInput.Close(); if (!$peer.WaitForExit(3000)) { $peer.Kill() }; $peer.Dispose() }
    Remove-Item $conf -Force -ErrorAction SilentlyContinue
}
