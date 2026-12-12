// SPDX-License-Identifier: GPL-3.0-or-later
package bound

import (
    "net"
    "sync"
    "syscall"
)

const unicastInterface = 31

type protectedSocket struct {
    *net.TCPConn
    level int
}

var sockets = struct {
    sync.Mutex
    connecting int
    open map[*protectedSocket]struct{}
}{open: make(map[*protectedSocket]struct{})}

func (s *protectedSocket) Close() error {
    sockets.Lock()
    defer sockets.Unlock()
    err := s.TCPConn.Close()
    delete(sockets.open, s)
    return err
}

// Status samples every live native transport in this player. An empty set
// and a connection still being established cannot earn a verified indicator.
func Status(index int) int {
    sockets.Lock()
    defer sockets.Unlock()
    if sockets.connecting != 0 || len(sockets.open) == 0 { return 0 }
    for s := range sockets.open {
        raw, err := s.SyscallConn()
        if err != nil { s.TCPConn.Close(); return -1 }
        verified := false
        err = raw.Control(func(fd uintptr) {
            got, e := syscall.GetsockoptInt(syscall.Handle(fd), s.level, unicastInterface)
            verified = e == nil && got == index
        })
        if err != nil || !verified { s.TCPConn.Close(); return -1 }
    }
    return 1
}
