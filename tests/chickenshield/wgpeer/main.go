// SPDX-License-Identifier: GPL-3.0-or-later
// CI peer for the Windows WireGuard adapter. Only its authenticated test
// peer can reach the two SMB listeners inside this userspace network.
package main

import (
    "bufio"
    "encoding/base64"
    "fmt"
    "io"
    "log"
    "net"
    "net/netip"
    "os"
    "time"
    "strings"

    "golang.zx2c4.com/wireguard/conn"
    "golang.zx2c4.com/wireguard/device"
    "golang.zx2c4.com/wireguard/tun/netstack"
)

func key(input *bufio.Scanner) []byte {
    if !input.Scan() { log.Fatal("missing test key") }
    data,err:=base64.StdEncoding.DecodeString(strings.TrimPrefix(input.Text(),"\uFEFF"))
    if err!=nil || len(data)!=32 { log.Fatal("malformed test key") }
    return data
}
func bridge(in net.Conn) {
    defer in.Close()
    backend:="127.0.0.1:1445"
    if in.LocalAddr().(*net.TCPAddr).IP.String()=="192.0.2.79"{backend="127.0.0.1:1446"}
    out,err:=net.DialTimeout("tcp4",backend,3*time.Second)
    if err!=nil {return}
    defer out.Close()
    deadline:=time.Now().Add(20*time.Second)
    in.SetDeadline(deadline)
    out.SetDeadline(deadline)
    go func(){ io.Copy(out,in);out.(*net.TCPConn).CloseWrite() }()
    io.Copy(in,out)
}
func main() {
    input:=bufio.NewScanner(os.Stdin)
    private,client:=key(input),key(input)
    addresses:=[]netip.Addr{netip.MustParseAddr("192.0.2.78"),netip.MustParseAddr("fd37:97c3::78"),netip.MustParseAddr("192.0.2.79")}
    tunnel,network,err:=netstack.CreateNetTUN(addresses,nil,1380)
    if err!=nil {log.Fatal(err)}
    monitor:=&alternateMonitor{Device:tunnel}
    peer:=device.NewDevice(monitor,conn.NewDefaultBind(),device.NewLogger(device.LogLevelError,"peer: "))
    defer peer.Close()
    config:=fmt.Sprintf("private_key=%x\nlisten_port=0\npublic_key=%x\nallowed_ip=192.0.2.77/32\nallowed_ip=fd37:97c3::77/128\nallowed_ip=fd37:97c3::89/128\n",private,client)
    if err=peer.IpcSet(config);err!=nil {log.Fatal("invalid tunnel configuration")}
    if err=peer.Up();err!=nil {log.Fatal(err)}
    for _,addr:=range addresses {
        listener,err:=network.ListenTCP(&net.TCPAddr{IP:net.IP(addr.AsSlice()),Port:445})
        if err!=nil {log.Fatal(err)}
        go func(l net.Listener){
            for {stream,err:=l.Accept();if err!=nil{return};go bridge(stream)}
        }(listener)
    }
    dns,err:=network.ListenTCP(&net.TCPAddr{IP:net.IP(addresses[0].AsSlice()),Port:53})
    if err!=nil{log.Fatal(err)}
    go func(){for{c,err:=dns.Accept();if err!=nil{return};go serveDNS(c)}}()
    if certFile:=os.Getenv("MANTRA_FIXTURE_CERT");certFile!=""{
        var endpoints []net.Listener
        for _,addr:=range addresses {
            l,err:=network.ListenTCP(&net.TCPAddr{IP:net.IP(addr.AsSlice()),Port:8443})
            if err!=nil{log.Fatal(err)}
            endpoints=append(endpoints,l)
        }
        if err:=serveHTTPS(endpoints,certFile);err!=nil{log.Fatal(err)}
    }
    state,err:=peer.IpcGet()
    if err!=nil{log.Fatal("test tunnel status unavailable")}
    port:=0
    for _,line:=range strings.Split(state,"\n"){
        if strings.HasPrefix(line,"listen_port="){fmt.Sscanf(line,"listen_port=%d",&port);break}
    }
    if port<1 || port>65535{log.Fatal("missing bound UDP port")}
    fmt.Printf("ready %d\n",port)
    for input.Scan(){
        if input.Text()=="alternate-count"{fmt.Println(monitor.attempts.Load())}
    }
}
