# SPDX-License-Identifier: GPL-3.0-or-later
# Disposable CI runner only. Observe the actual default-route adapter while
# the packaged player loses and regains its WireGuard interface.
function Start-UnderlayCapture($root) {
    $route=Get-NetRoute -AddressFamily IPv4 -DestinationPrefix '0.0.0.0/0' |
        Sort-Object @{Expression={$_.RouteMetric+$_.InterfaceMetric}} | Select-Object -First 1
    if (!$route -or $route.NextHop -eq '0.0.0.0') { throw 'No alternate IPv4 gateway for capture control' }
    $nic=Get-NetAdapter -InterfaceIndex $route.ifIndex
    if ($nic.MacAddress -notmatch '^(?:[0-9A-F]{2}[-:]){5}[0-9A-F]{2}$') { throw 'Alternate adapter has no usable Ethernet address' }
    $capture=@{ Mac=$nic.MacAddress; Gateway=$route.NextHop; Source=(Get-NetIPAddress -InterfaceIndex $nic.ifIndex -AddressFamily IPv4 |
            Where-Object AddressState -eq 'Preferred' | Select-Object -First 1).IPAddress
        Marker=[guid]::NewGuid().ToString('N'); Etl=(Join-Path $root 'underlay.etl'); Pcap=(Join-Path $root 'underlay.pcapng') }
    pktmon start --capture --comp nics --pkt-size 192 --log-mode circular --file-size 64 --file-name $capture.Etl | Out-Null
    if ($LASTEXITCODE) { throw 'Could not start underlay capture' }
    return $capture
}
function Send-CaptureControl($capture,[string]$phase) {
    $local=[Net.IPEndPoint]::new([Net.IPAddress]::Parse($capture.Source),0)
    $s=[Net.Sockets.UdpClient]::new($local)
    try {
        $data=[Text.Encoding]::ASCII.GetBytes($capture.Marker+$phase)
        # A newly started capture or an unresolved gateway neighbor can miss
        # the first datagram. Each phase still needs its own observed marker.
        foreach ($attempt in 1..4) {
            $null=$s.Send($data,$data.Length,$capture.Gateway,9)
            Start-Sleep -Milliseconds 200
        }
    } finally { $s.Dispose() }
}
function Stop-UnderlayCapture($capture,[bool]$verify) {
    try {
        pktmon stop | Out-Null
        if ($LASTEXITCODE) { throw 'Could not stop underlay capture' }
        if ($verify) {
            pktmon etl2pcap $capture.Etl --out $capture.Pcap | Out-Null
            if ($LASTEXITCODE) { throw 'Could not convert underlay capture' }
            python "$PSScriptRoot/underlay.py" $capture.Pcap $capture.Marker $capture.Mac
            if ($LASTEXITCODE) { throw 'Alternate-interface packet check failed' }
        }
    } finally {
        Remove-Item -LiteralPath $capture.Etl,$capture.Pcap -ErrorAction SilentlyContinue
    }
}
