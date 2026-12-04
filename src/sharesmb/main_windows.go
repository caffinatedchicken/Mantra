// SPDX-License-Identifier: GPL-3.0-or-later
package main
/*
#cgo windows CFLAGS: -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE
#cgo windows LDFLAGS: -luser32 -lbcrypt -lmpr -lcredui -ladvapi32 -liphlpapi -ldnsapi -lws2_32
#include <winsock2.h>
#include "auth_windows.h"
#include <stdlib.h>
#include <stdint.h>
*/
import "C"

import (
    "context"
    "errors"
    "io"
    "net"
    "net/netip"
    "os"
    "runtime/cgo"
    "strings"
    "time"
    "unsafe"

    "golang.org/x/sys/windows"
    "github.com/hirochachacha/go-smb2"
    "mantra/sharesmb/bound"
)

type access struct{
    conn net.Conn
    session *smb2.Session
    share *smb2.Share
    file *smb2.File
    entries []os.FileInfo
    adapter C.GUID
    index int
}
func wide(p *C.WCHAR)string{return windows.UTF16PtrToString((*uint16)(unsafe.Pointer(p)))}
func(a *access)close(){
    // Drop the transport first. Cleanup must never reconnect.
    a.conn.Close()
    if a.file!=nil{a.file.Close()}
    if a.share!=nil{a.share.Umount()}
    if a.session!=nil{a.session.Logoff()}
}
func(a *access)usable()bool{
    if int(C.selected_share_index(&a.adapter))!=a.index{a.conn.Close();return false}
    return true
}
func rejected(err error)bool{
    var status *smb2.ResponseError
    return errors.As(err,&status) && uint32(status.Code)==0xc000006d
}
//export ShieldOpen
func ShieldOpen(path *C.WCHAR,guid *C.GUID,owner C.HWND,dir C.int,prompt C.int,handle *C.uintptr_t) C.ulong {
    if path==nil || guid==nil || handle==nil{return 87}
    *handle=0
    if C.selected_share_index(guid)==0{return 1231}
    login:=C.share_login_alloc()
    if login==nil{return 8}
    defer C.share_login_free(login)
    defer C.share_finish_login(login,0)
    if rc:=C.share_resolve(login,path);rc!=0{return C.ulong(rc)}
    root:=wide(&login.root[0]);unc:=wide(&login.unc[0])
    parts:=strings.SplitN(root[2:],"\\",2)
    if len(parts)!=2{return 67}
    ip,err:=netip.ParseAddr(strings.Trim(parts[0],"[]"))
    // Name resolution is outside this authentication step. Consume only
    // addresses Windows already has cached; never issue a DNS query here.
    if err!=nil {
        var addr [64]C.WCHAR
        if C.cached_share_ip(&login.server[0],&addr[0],64)==0{return 11001}
        ip,err=netip.ParseAddr(wide(&addr[0]));if err!=nil{return 11001}
    }
    for attempt:=0;attempt<2;attempt++{
        index:=int(C.selected_share_index(guid));if index==0{return 1231}
        var retry C.BOOL
        if attempt>0{retry=1}
        if rc:=C.share_get_login(login,owner,C.BOOL(prompt),retry);rc!=0{return C.ulong(rc)}
        ctx,cancel:=context.WithTimeout(context.Background(),10*time.Second)
        conn,err:=bound.Dial(ctx,index,ip,"445")
        if err!=nil{cancel();return 1231}
        a:=&access{conn:conn,index:index,adapter:*guid}
        if !a.usable() || conn.SetDeadline(time.Now().Add(10*time.Second))!=nil{cancel();a.close();return 1231}
        user:=wide(&login.user[0])
        domain,name,qualified:=strings.Cut(user,"\\")
        if !qualified{domain,name="",user}
        // Hash UTF-16LE directly in the wipeable native buffer. Never create
        // an immutable Go string containing a password.
        hash:=make([]byte,16)
        if C.share_nt_hash(login,(*C.BYTE)(unsafe.Pointer(&hash[0])))==0{
            clear(hash);cancel();a.close();return 5
        }
        init:=&smb2.NTLMInitiator{User:name,Domain:domain,Hash:hash,TargetSPN:"cifs/"+parts[0]}
        dial:=smb2.Dialer{Negotiator:smb2.Negotiator{RequireMessageSigning:true},Initiator:init}
        a.session,err=dial.DialContext(ctx,conn)
        clear(hash);init.Hash=nil
        if err!=nil{
            cancel();a.close();C.share_finish_login(login,0)
            if attempt==0 && prompt!=0 && rejected(err){continue}
            return 1326
        }
        a.share,err=a.session.WithContext(ctx).Mount(root)
        if err!=nil{cancel();a.close();return 5}
        if rc:=C.share_finish_login(login,1);rc!=0{cancel();a.close();return C.ulong(rc)}
        a.share=a.share.WithContext(context.Background())
        relative:=strings.TrimPrefix(unc[len(root):],"\\")
        if dir!=0{
            if relative==""{relative="."}
            a.entries,err=a.share.ReadDir(relative)
        }else{a.file,err=a.share.Open(relative)}
        cancel()
        if err!=nil{a.close();return 5}
        if conn.SetDeadline(time.Time{})!=nil{a.close();return 1231}
        *handle=C.uintptr_t(cgo.NewHandle(a));return 0
    }
    return 1326
}
//export ShieldAlive
func ShieldAlive(id C.uintptr_t) C.int {
    if cgo.Handle(id).Value().(*access).usable(){return 1}
    return 0
}
//export ShieldRead
func ShieldRead(id C.uintptr_t,p unsafe.Pointer,n C.int) C.int{
    a:=cgo.Handle(id).Value().(*access)
    if n<0 || !a.usable(){return -1}
    if a.conn.SetDeadline(time.Now().Add(10*time.Second))!=nil{return -1}
    defer a.conn.SetDeadline(time.Time{})
    got,err:=a.file.Read(unsafe.Slice((*byte)(p),int(n)))
    if got==0 && err!=nil && err!=io.EOF{return -1};return C.int(got)
}
//export ShieldSeek
func ShieldSeek(id C.uintptr_t,off C.longlong,origin C.int) C.longlong{
    a:=cgo.Handle(id).Value().(*access);if !a.usable(){return -1}
    if a.conn.SetDeadline(time.Now().Add(10*time.Second))!=nil{return -1}
    defer a.conn.SetDeadline(time.Time{})
    pos,err:=a.file.Seek(int64(off),int(origin));if err!=nil{return -1};return C.longlong(pos)
}
//export ShieldNext
func ShieldNext(id C.uintptr_t,out *C.WCHAR,capacity C.int,isDir *C.int) C.int{
    a:=cgo.Handle(id).Value().(*access);if !a.usable(){return -1}
    if len(a.entries)==0{return 0}
    e:=a.entries[0];a.entries=a.entries[1:]
    name,err:=windows.UTF16FromString(e.Name())
    if err!=nil || len(name)>int(capacity){return -1}
    copy(unsafe.Slice((*uint16)(unsafe.Pointer(out)),int(capacity)),name)
    *isDir=0;if e.IsDir(){*isDir=1};return 1
}
//export ShieldClose
func ShieldClose(id C.uintptr_t){h:=cgo.Handle(id);h.Value().(*access).close();h.Delete()}
func main(){}
