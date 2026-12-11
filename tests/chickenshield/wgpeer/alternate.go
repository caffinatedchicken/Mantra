// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
    "bytes"
    "encoding/binary"
    "net/netip"
    "sync/atomic"

    "golang.zx2c4.com/wireguard/tun"
)

// Inspect decrypted packets inside the controlled peer, before its TCP stack
// can accept or reject them. Never retain addresses, headers or payloads.
type alternateMonitor struct {
    tun.Device
    attempts atomic.Uint64
}

func (m *alternateMonitor) Write(packets [][]byte, offset int) (int,error) {
    source:=netip.MustParseAddr("fd37:97c3::89").As16()
    target:=netip.MustParseAddr("fd37:97c3::78").As16()
    for _,packet:=range packets{
        if len(packet)<offset+60 {continue}
        ip:=packet[offset:]
        if ip[0]>>4==6 && ip[6]==6 && bytes.Equal(ip[8:24],source[:]) &&
            bytes.Equal(ip[24:40],target[:]) && binary.BigEndian.Uint16(ip[42:44])==8443 && ip[53]&0x12==0x02 {
            m.attempts.Add(1)
        }
    }
    return m.Device.Write(packets,offset)
}
