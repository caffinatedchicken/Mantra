// SPDX-License-Identifier: GPL-3.0-or-later
package bound

import (
    "context"
    "net"
    "net/netip"
    "strconv"
    "strings"
    "unsafe"

    "golang.org/x/net/dns/dnsmessage"
    "golang.org/x/sys/windows"
)

func adapterServers(index int)([]netip.Addr,error){
    size:=uint32(15000)
    for size>0 && size<=4<<20{
        buf:=make([]byte,size)
        first:=(*windows.IpAdapterAddresses)(unsafe.Pointer(&buf[0]))
        err:=windows.GetAdaptersAddresses(windows.AF_UNSPEC,0,0,first,&size)
        if err==windows.ERROR_BUFFER_OVERFLOW{continue}
        if err!=nil{return nil,err}
        for a:=first;a!=nil;a=a.Next{
            if int(a.IfIndex)!=index || a.OperStatus!=1{continue}
            var servers []netip.Addr
            for s:=a.FirstDnsServerAddress;s!=nil;s=s.Next{
                ip,ok:=netip.AddrFromSlice(s.Address.IP())
                if !ok{continue}
                ip=ip.Unmap()
                // Loopback resolvers are separate processes whose upstream route is unknown.
                if ip.IsLoopback() || ip.IsUnspecified() || ip.IsMulticast(){continue}
                if ip.Is6() && ip.IsLinkLocalUnicast(){ip=ip.WithZone(strconv.Itoa(index))}
                servers=append(servers,ip)
            }
            return servers,nil
        }
        break
    }
    return nil,errResolution
}

// DialHost never gives a hostname to a system dialer. Recheck adapter identity
// before every DNS connection and every attempt to connect to the target.
func DialHost(ctx context.Context,index int,current func()bool,host,port string)(net.Conn,error){
    if !current(){return nil,errResolution}
    if ip,err:=netip.ParseAddr(strings.Trim(host,"[]"));err==nil{
        ip=ip.Unmap()
        if ip.IsLoopback() || ip.IsMulticast() || ip.IsUnspecified(){return nil,errResolution}
        if zone:=ip.Zone();zone!="" && zone!=strconv.Itoa(index){return nil,errResolution}
        if ip.Is6() && ip.IsLinkLocalUnicast(){ip=ip.WithZone(strconv.Itoa(index))}
        return Dial(ctx,index,ip,port)
    }
    servers,err:=adapterServers(index)
    if err!=nil{return nil,err}
    for _,server:=range servers{
        for _,typ:=range []dnsmessage.Type{dnsmessage.TypeA,dnsmessage.TypeAAAA}{
            target:=strings.TrimSuffix(host,".")+"."
            visited:=map[string]bool{}
            for len(visited)<8 && !visited[strings.ToLower(target)]{
                visited[strings.ToLower(target)]=true
                if !current() || ctx.Err()!=nil{return nil,errResolution}
                name,err:=dnsmessage.NewName(target);if err!=nil{return nil,err}
                conn,err:=Dial(ctx,index,server,"53");if err!=nil{break}
                ips,alias,err:=query(ctx,conn,name,typ);if err!=nil{break}
                for _,ip:=range ips{
                    if !current() || ctx.Err()!=nil{return nil,errResolution}
                    if ip.IsLoopback() || ip.IsMulticast() || ip.IsUnspecified(){continue}
                    if conn,err:=Dial(ctx,index,ip,port);err==nil{return conn,nil}
                }
                if alias==""{break};target=alias
            }
        }
    }
    return nil,errResolution
}
