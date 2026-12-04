// SPDX-License-Identifier: GPL-3.0-or-later
package bound

import (
    "context"
    "crypto/rand"
    "encoding/binary"
    "errors"
    "io"
    "net"
    "net/netip"
    "strings"
    "time"

    "golang.org/x/net/dns/dnsmessage"
)

var errResolution = errors.New("adapter DNS resolution failed")

// query sends one absolute question over an already interface-bound TCP socket.
// TCP avoids retrying truncated UDP responses via a system resolver.
func query(ctx context.Context, conn net.Conn, name dnsmessage.Name, typ dnsmessage.Type) ([]netip.Addr, string, error) {
    defer conn.Close()
    cancel := context.AfterFunc(ctx, func(){conn.Close()})
    defer cancel()
    deadline := time.Now().Add(2*time.Second)
    if d,ok:=ctx.Deadline(); ok && d.Before(deadline){deadline=d}
    if err:=conn.SetDeadline(deadline); err!=nil{return nil,"",err}
    var nonce [2]byte
    if _,err:=rand.Read(nonce[:]); err!=nil{return nil,"",err}
    question:=dnsmessage.Question{Name:name,Type:typ,Class:dnsmessage.ClassINET}
    req:=dnsmessage.Message{Header:dnsmessage.Header{ID:binary.BigEndian.Uint16(nonce[:]),RecursionDesired:true},Questions:[]dnsmessage.Question{question}}
    msg,err:=req.Pack()
    if err!=nil{return nil,"",err}
    frame:=make([]byte,len(msg)+2)
    binary.BigEndian.PutUint16(frame,uint16(len(msg)));copy(frame[2:],msg)
    if n,err:=conn.Write(frame); err!=nil || n!=len(frame){return nil,"",errResolution}
    if _,err=io.ReadFull(conn,frame[:2]);err!=nil{return nil,"",err}
    reply:=make([]byte,int(binary.BigEndian.Uint16(frame[:2])))
    if _,err=io.ReadFull(conn,reply);err!=nil{return nil,"",err}
    var m dnsmessage.Message
    if err=m.Unpack(reply);err!=nil{return nil,"",err}
    if !m.Response || m.ID!=req.ID || m.OpCode!=0 || m.Truncated || m.RCode!=dnsmessage.RCodeSuccess || len(m.Questions)!=1{return nil,"",errResolution}
    q:=m.Questions[0]
    if q.Type!=typ || q.Class!=question.Class || !strings.EqualFold(q.Name.String(),name.String()){return nil,"",errResolution}
    var ips []netip.Addr
    var alias string
    for _,rr:=range m.Answers{
        if rr.Header.Class!=question.Class || !strings.EqualFold(rr.Header.Name.String(),name.String()){continue}
        switch data:=rr.Body.(type){
        case *dnsmessage.AResource:
            if typ==dnsmessage.TypeA{ips=append(ips,netip.AddrFrom4(data.A))}
        case *dnsmessage.AAAAResource:
            if typ==dnsmessage.TypeAAAA{ips=append(ips,netip.AddrFrom16(data.AAAA))}
        case *dnsmessage.CNAMEResource:
            alias=data.CNAME.String()
        }
    }
    return ips,alias,nil
}
