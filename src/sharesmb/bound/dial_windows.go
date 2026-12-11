// SPDX-License-Identifier: GPL-3.0-or-later
package bound

import (
    "context"
    "math/bits"
    "net"
    "net/netip"
    "syscall"
)

// Dial takes a numeric endpoint. Every socket must accept the requested
// unicast interface before connect is allowed to proceed.
func Dial(ctx context.Context,index int,ip netip.Addr,port string)(net.Conn,error){
    if index<1 || !ip.IsValid(){return nil,syscall.EINVAL}
    network,level,value:="tcp6",syscall.IPPROTO_IPV6,index
    if ip.Is4(){
        network,level,value="tcp4",syscall.IPPROTO_IP,int(bits.ReverseBytes32(uint32(index)))
    }
    dialer:=net.Dialer{Control:func(_, _ string,raw syscall.RawConn)error{
        var optionError error
        err:=raw.Control(func(fd uintptr){
            const unicastInterface=31
            handle:=syscall.Handle(fd)
            if optionError=syscall.SetsockoptInt(handle,level,unicastInterface,value); optionError!=nil{return}
            var accepted int
            accepted,optionError=syscall.GetsockoptInt(handle,level,unicastInterface)
            if optionError==nil && accepted!=index{optionError=syscall.EACCES}
        })
        if err!=nil{return err}
        return optionError
    }}
    return dialer.DialContext(ctx,network,net.JoinHostPort(ip.String(),port))
}
