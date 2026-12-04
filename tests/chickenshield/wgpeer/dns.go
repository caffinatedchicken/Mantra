// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
    "encoding/binary"
    "io"
    "net"
    "strings"
    "time"
    "golang.org/x/net/dns/dnsmessage"
)

// Only the tunnel peer can answer this name; system and public DNS cannot.
func serveDNS(c net.Conn){
    defer c.Close()
    c.SetDeadline(time.Now().Add(4*time.Second))
    var size [2]byte
    if _,err:=io.ReadFull(c,size[:]);err!=nil{return}
    data:=make([]byte,binary.BigEndian.Uint16(size[:]))
    if _,err:=io.ReadFull(c,data);err!=nil{return}
    var m dnsmessage.Message
    if m.Unpack(data)!=nil || len(m.Questions)!=1{return}
    q:=m.Questions[0]
    m.Response=true
    if strings.EqualFold(q.Name.String(),"mantra-nas.invalid.") && q.Type==dnsmessage.TypeA{
        m.Answers=[]dnsmessage.Resource{{Header:dnsmessage.ResourceHeader{Name:q.Name,Class:q.Class},Body:&dnsmessage.AResource{A:[4]byte{192,0,2,79}}}}
    }else{m.RCode=dnsmessage.RCodeNameError}
    data,err:=m.Pack();if err!=nil{return}
    binary.BigEndian.PutUint16(size[:],uint16(len(data)))
    c.Write(append(size[:],data...))
}
