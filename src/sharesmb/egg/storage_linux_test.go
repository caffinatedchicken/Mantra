// SPDX-License-Identifier: GPL-3.0-or-later
// Linux unit tests exercise the portable ciphertext inside Windows DPAPI.
package egg

import (
	"io"
	"os"
	"syscall"
)

func protect(b []byte) ([]byte, error)   { return b, nil }
func unprotect(b []byte) ([]byte, error) { return b, nil }
func exclusive(path string) (io.Closer, error) {
	f, e := os.OpenFile(path, os.O_CREATE|os.O_RDWR, 0600)
	if e != nil {
		return nil, e
	}
	if e = syscall.Flock(int(f.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); e != nil {
		f.Close()
		return nil, e
	}
	return f, nil
}
func replace(from, to string) error { return os.Rename(from, to) }
