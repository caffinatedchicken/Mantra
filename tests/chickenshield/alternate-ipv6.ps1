# Disposable test network. Reuse the authenticated peer with the primary
# service stopped, a different Windows interface and a distinct IPv6 source.
function Read-AlternateCount($peer) {
    $peer.StandardInput.WriteLine('alternate-count')
    $line=$peer.StandardOutput.ReadLineAsync()
    if (!$line.Wait(5000) -or $line.Result -notmatch '^\d+$') { throw 'No alternate IPv6 observation' }
    return [long]$line.Result
}
function Connect-AlternateControl {
    $c=[Net.Sockets.TcpClient]::new([Net.Sockets.AddressFamily]::InterNetworkV6)
    try {
        $op=$c.ConnectAsync([Net.IPAddress]::Parse('fd37:97c3::78'),8443)
        if (!$op.Wait(8000) -or !$c.Connected -or $c.Client.LocalEndPoint.Address.ToString() -ne 'fd37:97c3::89') {
            throw 'Alternative IPv6 control did not connect through its dedicated interface'
        }
    } finally { $c.Dispose() }
}
# WireGuard can report Up before Windows finishes IPv6 address/route setup
# or before the new tunnel completes its handshake with the reused peer.
# Establish readiness before taking a measurement. Failure remains fatal:
# no retry of the protected request or its measured positive controls.
function Wait-AlternateReady($nic) {
    $limit=[DateTime]::UtcNow.AddSeconds(25)
    $last='IPv6 address or route not ready'
    do {
        $address=Get-NetIPAddress -InterfaceIndex $nic.ifIndex -AddressFamily IPv6 -IPAddress 'fd37:97c3::89' -ErrorAction SilentlyContinue
        $route=Get-NetRoute -InterfaceIndex $nic.ifIndex -AddressFamily IPv6 -DestinationPrefix 'fd37:97c3::78/128' -ErrorAction SilentlyContinue
        if (($address.AddressState -eq 'Preferred') -and $route) {
            try {
                Connect-AlternateControl
                return
            } catch { $last=$_.Exception.Message }
        }
        Start-Sleep -Milliseconds 250
    } while ([DateTime]::UtcNow -lt $limit)
    throw "Alternate IPv6 fixture did not become ready: $last"
}
function Test-AlternateIPv6($primaryConfig,$manager,$peer,$primaryGuid) {
    $backup=Join-Path ([IO.Path]::GetDirectoryName($primaryConfig)) 'mantra-alt6.conf'
    $config=([IO.File]::ReadAllText($primaryConfig)) -replace '(?m)^Address = [^\r\n]+','Address = fd37:97c3::89/128' -replace '(?m)^AllowedIPs = [^\r\n]+','AllowedIPs = fd37:97c3::78/128'
    try {
        [IO.File]::WriteAllText($backup,$config)
        & $manager /installtunnelservice $backup
        if ($LASTEXITCODE) { throw 'Cannot bring up independent IPv6 path' }
        $limit=[DateTime]::UtcNow.AddSeconds(25)
        do {
            $nic=Get-NetAdapter -Name 'mantra-alt6' -ErrorAction SilentlyContinue
            if ($nic.Status -eq 'Up') { break }
            Start-Sleep -Milliseconds 250
        } while ([DateTime]::UtcNow -lt $limit)
        if ($nic.Status -ne 'Up' -or $nic.InterfaceGuid -eq $primaryGuid) { throw 'Alternate adapter identity unavailable' }
        Wait-AlternateReady $nic
        $baseline=Read-AlternateCount $peer
        Connect-AlternateControl
        $start=Read-AlternateCount $peer
        if ($start -le $baseline) { throw 'Missing IPv6 positive control before player request' }
        Check-Https 'fd37:97c3::78' 1
        if ((Read-AlternateCount $peer) -ne $start) { throw 'Packaged player sent a TCP SYN over the alternative IPv6 path' }
        Connect-AlternateControl
        if ((Read-AlternateCount $peer) -le $start) { throw 'Missing IPv6 positive control after player request' }
        Write-Output 'Alternate IPv6 peer observed both controls and no connection attempt from the protected player.'
    } finally {
        if (Get-Service -Name 'WireGuardTunnel$mantra-alt6' -ErrorAction SilentlyContinue) { & $manager /uninstalltunnelservice mantra-alt6 }
        Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
    }
}
