// SPDX-License-Identifier: GPL-3.0-or-later
package main
/*
#cgo windows LDFLAGS: -lcrypt32
#include <winsock2.h>
#include "auth_windows.h"
#include "tls_windows.h"
#include <stdint.h>
*/
import "C"

import (
    "bytes"
    "context"
    "crypto/tls"
    "encoding/binary"
    "errors"
    "io"
    "net"
    "net/http"
    "net/url"
    "runtime/cgo"
    "strconv"
    "strings"
    "sync"
    "time"
    "unsafe"

    "golang.org/x/sys/windows"
    "golang.org/x/sys/windows/registry"
    "mantra/sharesmb/bound"
)

// The transport can close a request asynchronously after RoundTrip returns.
// It owns this copy until Close, including on early server responses.
type formBody struct {
    mu sync.Mutex
    data []byte
    offset int
}
func (b *formBody) Read(out []byte)(int,error){
    b.mu.Lock();defer b.mu.Unlock()
    if b.offset>=len(b.data){return 0,io.EOF}
    n:=copy(out,b.data[b.offset:]);b.offset+=n
    return n,nil
}
func (b *formBody) Close()error{
    b.mu.Lock();defer b.mu.Unlock()
    clear(b.data);b.data=nil
    return nil
}

type shieldResponse struct {
    body io.ReadCloser
    conn net.Conn
    cancel context.CancelFunc
    live func()bool
    coverLocation string
}

func currentAdapter(guid *C.GUID,index int)bool{
    k,err:=registry.OpenKey(registry.CURRENT_USER,`Software\MANTRA\ChickenShield`,registry.QUERY_VALUE)
    if err!=nil{return false}
    defer k.Close()
    value,_,err:=k.GetBinaryValue("Adapter")
    return err==nil && bytes.Equal(value,unsafe.Slice((*byte)(unsafe.Pointer(guid)),16)) && int(C.selected_share_index(guid))==index
}

func cachedTrust(host string,s tls.ConnectionState)error{
    if len(s.PeerCertificates)==0{return errors.New("missing server certificate")}
    if err:=s.PeerCertificates[0].VerifyHostname(host);err!=nil{return err}
    var chain []byte
    for _,cert:=range s.PeerCertificates{
        chain=binary.BigEndian.AppendUint32(chain,uint32(len(cert.Raw)))
        chain=append(chain,cert.Raw...)
    }
    name,err:=windows.UTF16FromString(host);if err!=nil{return err}
    if C.verify_server((*C.WCHAR)(unsafe.Pointer(&name[0])),(*C.BYTE)(unsafe.Pointer(&chain[0])),C.DWORD(len(chain)))==0{
        return errors.New("Windows rejected server certificate")
    }
    return nil
}

//export ShieldHTTPRequest
func ShieldHTTPRequest(guid *C.GUID,hostPtr,pathPtr *C.WCHAR,port C.ushort,bodyPtr unsafe.Pointer,bodySize C.uint32_t,
    handle *C.uintptr_t,status *C.uint32_t,length *C.longlong,retry *C.WCHAR,retryCap C.int) C.int {
    return shieldRequest(guid,hostPtr,pathPtr,port,bodyPtr,bodySize,handle,status,length,retry,retryCap,nil,nil)
}

//export ShieldShelfRequest
func ShieldShelfRequest(guid *C.GUID,hostPtr,pathPtr *C.WCHAR,port C.ushort,bodyPtr unsafe.Pointer,bodySize C.uint32_t,
    handle *C.uintptr_t,status *C.uint32_t,length *C.longlong,verb,token *C.WCHAR) C.int {
    if verb==nil || token==nil || bodySize>65536{return 0}
    return shieldRequest(guid,hostPtr,pathPtr,port,bodyPtr,bodySize,handle,status,length,nil,0,verb,token)
}

func shieldRequest(guid *C.GUID,hostPtr,pathPtr *C.WCHAR,port C.ushort,bodyPtr unsafe.Pointer,bodySize C.uint32_t,
    handle *C.uintptr_t,status *C.uint32_t,length *C.longlong,retry *C.WCHAR,retryCap C.int,verb,token *C.WCHAR) C.int {
    if guid==nil || hostPtr==nil || pathPtr==nil || port==0 || handle==nil || status==nil || length==nil{return 0}
    *handle=0;*length=-1
    adapter:=*guid
    index:=int(C.selected_share_index(&adapter))
    live:=func()bool{return index>0 && currentAdapter(&adapter,index)}
    if !live(){return 0}
    host:=strings.Trim(wide(hostPtr),"[]");path:=wide(pathPtr)
    u,err:=url.ParseRequestURI(path)
    if err!=nil || !strings.HasPrefix(path,"/") || u.IsAbs() || u.Host!=""{return 0}
    u.Scheme="https";u.Host=net.JoinHostPort(host,strconv.Itoa(int(port)))
    ctx,cancel:=context.WithCancel(context.Background())
    transferred:=false
    defer func(){if !transferred{cancel()}}()
    method:="GET"
    var payload io.Reader
    if bodyPtr!=nil{
        method="POST";payload=&formBody{data:C.GoBytes(bodyPtr,C.int(bodySize))}
    }
    req,err:=http.NewRequestWithContext(ctx,method,u.String(),payload)
    if err!=nil{
        if form,ok:=payload.(*formBody);ok{form.Close()}
        return 0
    }
    if verb!=nil{
        method=wide(verb)
        if (method!="GET" && method!="POST" && method!="PATCH" && method!="DELETE") ||
            ((method=="POST" || method=="PATCH")!=(bodyPtr!=nil)){return 0}
        req.Method=method
        if method=="GET"{req.Header.Set("Cache-Control","no-cache")}
        if auth:=wide(token);auth!=""{req.Header.Set("Authorization","Bearer "+auth)}
    }
    if bodyPtr!=nil{req.ContentLength=int64(bodySize)}
    agent:="MANTRA"
    if host=="musicbrainz.org" || host=="en.wikipedia.org" || host=="coverartarchive.org"{agent="MANTRA-Metadata/1.0"}
    req.Header.Set("User-Agent",agent+" (https://github.com/caffinatedchicken/Mantra)")
    if verb!=nil && bodyPtr!=nil{req.Header.Set("Content-Type","application/json")
    }else if method=="POST"{req.Header.Set("Content-Type","application/x-www-form-urlencoded")}
    var socket net.Conn
    tr:=&http.Transport{DisableKeepAlives:true,DisableCompression:true,ResponseHeaderTimeout:10*time.Second,MaxResponseHeaderBytes:1<<16}
    tr.DialTLSContext=func(parent context.Context,network,addr string)(net.Conn,error){
        if addr!=u.Host{return nil,errors.New("unexpected destination")}
        d,stop:=context.WithTimeout(parent,10*time.Second);defer stop()
        raw,err:=bound.DialHost(d,index,live,host,strconv.Itoa(int(port)));if err!=nil{return nil,err}
        // Go's default Windows chain builder can fetch intermediates outside
        // this socket. VerifyConnection enforces the cache-only Windows policy.
        secure:=tls.Client(raw,&tls.Config{ServerName:host,MinVersion:tls.VersionTLS12,InsecureSkipVerify:true,
            VerifyConnection:func(s tls.ConnectionState)error{return cachedTrust(host,s)}})
        if err=secure.HandshakeContext(d);err!=nil || !live(){raw.Close();return nil,errors.New("TLS verification failed")}
        socket=raw
        return secure,nil
    }
    go func(){
        ticker:=time.NewTicker(250*time.Millisecond);defer ticker.Stop()
        for{select{case <-ctx.Done():return;case <-ticker.C:if !live(){cancel();return}}}
    }()
    resp,err:=tr.RoundTrip(req)
    if err!=nil{return 0}
    if socket==nil || !live(){resp.Body.Close();return 0}
    *status=C.uint32_t(resp.StatusCode);*length=C.longlong(resp.ContentLength)
    if retry!=nil && retryCap>0{
        dst:=unsafe.Slice((*uint16)(unsafe.Pointer(retry)),int(retryCap));dst[0]=0
        text,err:=windows.UTF16FromString(resp.Header.Get("Retry-After"));if err==nil && len(text)<=len(dst){copy(dst,text)}
    }
    var location string
    if method=="GET" && port==443 && (host=="coverartarchive.org" || host=="archive.org") &&
        (resp.StatusCode==302 || resp.StatusCode==307) && len(resp.Header.Values("Location"))==1{
        location=resp.Header.Get("Location")
    }
    *handle=C.uintptr_t(cgo.NewHandle(&shieldResponse{resp.Body,socket,cancel,live,location}))
    transferred=true
    return 1
}

// Report the header for strict validation by the caller. Never follow it here.
//export ShieldCoverLocation
func ShieldCoverLocation(id C.uintptr_t,dst *C.WCHAR,capacity C.uint32_t) C.int {
    r:=cgo.Handle(id).Value().(*shieldResponse)
    if !r.live() || dst==nil || len(r.coverLocation)==0 || len(r.coverLocation)>512{return 0}
    text,err:=windows.UTF16FromString(r.coverLocation)
    if err!=nil || len(text)>int(capacity){return 0}
    copy(unsafe.Slice((*uint16)(unsafe.Pointer(dst)),len(text)),text)
    return 1
}

//export ShieldHTTPRead
func ShieldHTTPRead(id C.uintptr_t,dst unsafe.Pointer,n C.uint32_t,got *C.uint32_t) C.int {
    r:=cgo.Handle(id).Value().(*shieldResponse)
    *got=0
    if !r.live(){return 0}
    if err:=r.conn.SetReadDeadline(time.Now().Add(10*time.Second));err!=nil && !errors.Is(err,net.ErrClosed){return 0}
    count,err:=r.body.Read(unsafe.Slice((*byte)(dst),int(n)))
    if err!=nil && err!=io.EOF || !r.live(){r.cancel();return 0}
    *got=C.uint32_t(count);return 1
}

//export ShieldHTTPClose
func ShieldHTTPClose(id C.uintptr_t){
    h:=cgo.Handle(id);r:=h.Value().(*shieldResponse)
    r.cancel();r.body.Close();h.Delete()
}
