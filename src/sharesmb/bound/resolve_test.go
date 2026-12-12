// SPDX-License-Identifier: GPL-3.0-or-later
package bound

import (
    "context"
    "encoding/binary"
    "io"
    "net"
    "testing"

    "golang.org/x/net/dns/dnsmessage"
)

func TestBoundDNSResponse(t *testing.T) {
    host:=dnsmessage.MustNewName("nas.test.")
    other:=dnsmessage.MustNewName("different.test.")
    for _,mode:=range []string{"valid","unrelated","wrong-id","wrong-question","truncated","alias"}{
        t.Run(mode,func(t *testing.T){
            client,server:=net.Pipe()
            go func(){
                defer server.Close()
                var size [2]byte
                if _,err:=io.ReadFull(server,size[:]);err!=nil{return}
                packet:=make([]byte,binary.BigEndian.Uint16(size[:]))
                if _,err:=io.ReadFull(server,packet);err!=nil{return}
                var reply dnsmessage.Message
                if reply.Unpack(packet)!=nil{return}
                reply.Response=true
                rr:=dnsmessage.Resource{Header:dnsmessage.ResourceHeader{Name:host,Class:dnsmessage.ClassINET},Body:&dnsmessage.AResource{A:[4]byte{192,0,2,79}}}
                switch mode{
                case "unrelated":rr.Header.Name=other
                case "wrong-id":reply.ID++
                case "wrong-question":reply.Questions[0].Name=other
                case "truncated":reply.Truncated=true
                case "alias":rr.Body=&dnsmessage.CNAMEResource{CNAME:other}
                }
                reply.Answers=[]dnsmessage.Resource{rr}
                packet,err:=reply.Pack();if err!=nil{return}
                binary.BigEndian.PutUint16(size[:],uint16(len(packet)))
                server.Write(append(size[:],packet...))
            }()
            ips,alias,err:=query(context.Background(),client,host,dnsmessage.TypeA)
            switch mode{
            case "valid":
                if err!=nil || len(ips)!=1 || ips[0].String()!="192.0.2.79"{t.Fatal(ips,err)}
            case "alias":
                if err!=nil || len(ips)!=0 || alias!=other.String(){t.Fatal(alias,err)}
            case "unrelated":
                if len(ips)!=0 || alias!=""{t.Fatal(ips,alias)}
            default:
                if err==nil{t.Fatal("accepted invalid DNS response")}
            }
        })
    }
}
