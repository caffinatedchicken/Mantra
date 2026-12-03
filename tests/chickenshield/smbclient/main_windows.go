// SPDX-License-Identifier: GPL-3.0-or-later
// Private SMB transport integration fixture. No Windows network drive I/O.
package main

import (
    "bytes"
    "context"
    "crypto/sha256"
    "fmt"
    "io"
    "net"
    "net/netip"
    "os"
    "strconv"
    "syscall"
    "time"

    "github.com/hirochachacha/go-smb2"
)

func check() error {
    if len(os.Args) != 5 { return fmt.Errorf("expected interface index, numeric server address, port and share") }
    index, err := strconv.Atoi(os.Args[1])
    if err != nil || index < 1 { return fmt.Errorf("invalid interface") }
    ip, err := netip.ParseAddr(os.Args[2])
    if err != nil { return fmt.Errorf("numeric fixture address required") }
    network := "tcp6"
    level, value := syscall.IPPROTO_IPV6, index
    if ip.Is4() {
        network = "tcp4"
        level = syscall.IPPROTO_IP
        // Windows expects network byte order for IPv4 and host order for IPv6.
        u := uint32(index)
        value = int((u>>24) | ((u>>8)&0xff00) | ((u<<8)&0xff0000) | (u<<24))
    }
    dialer := net.Dialer{Control: func(_, _ string, raw syscall.RawConn) error {
        var sockErr error
        err := raw.Control(func(fd uintptr) {
            const unicastInterface = 31
            sockErr = syscall.SetsockoptInt(syscall.Handle(fd),level,unicastInterface,value)
        })
        if err != nil { return err }; return sockErr
    }}
    ctx,cancel := context.WithTimeout(context.Background(),8*time.Second)
    defer cancel()
    conn, err := dialer.DialContext(ctx,network,net.JoinHostPort(ip.String(),os.Args[3]))
    if err != nil { return fmt.Errorf("bound TCP connection failed: %w",err) }
    defer conn.Close()
    deadline,_ := ctx.Deadline()
    if err=conn.SetDeadline(deadline); err!=nil {return err}
    password,err:=io.ReadAll(io.LimitReader(os.Stdin,512))
    if err!=nil{return err}
    client := smb2.Dialer{Negotiator:smb2.Negotiator{SpecifiedDialect:0x0202},Initiator:&smb2.NTLMInitiator{
        Domain:"", User:"MANTRAfixture",Password:string(bytes.TrimPrefix(bytes.TrimSpace(password),[]byte{0xef,0xbb,0xbf})),
    }}
    session,err := client.DialContext(ctx,conn)
    if err!=nil {return fmt.Errorf("SMB session: %w",err)}
    defer session.Logoff()
    share,err:=session.WithContext(ctx).Mount(os.Args[4])
    if err!=nil{return fmt.Errorf("share mount: %w",err)}
    defer share.Umount()
    file,err:=share.Open("track.flac");if err!=nil{return err};defer file.Close()
    info,err:=file.Stat()
    if err!=nil{return err}
    if info.Size()<=0 || info.Size()>65536{return fmt.Errorf("unexpected track fixture size")}
    content:=make([]byte,info.Size())
    if _,err=io.ReadFull(file,content);err!=nil{return err}
    if fmt.Sprintf("%x",sha256.Sum256(content))!=os.Getenv("MANTRA_TEST_TRACK_HASH"){return fmt.Errorf("incorrect FLAC contents")}
    return nil
}
func main(){if err:=check();err!=nil{fmt.Fprintln(os.Stderr,err);os.Exit(1)}}
