// SPDX-License-Identifier: GPL-3.0-or-later
package main

/*
#include <winsock2.h>
#define EGG_DLL
#include "egg_api.h"
*/
import "C"

import (
	"golang.org/x/sys/windows"
	"mantra/sharesmb/egg"
	"sync/atomic"
	"unsafe"
)

var vault atomic.Pointer[egg.Vault]

func utf16bytes(p *C.WCHAR, capacity int) []byte {
	data := unsafe.Slice((*uint16)(unsafe.Pointer(p)), capacity)
	for n, ch := range data {
		if ch == 0 {
			return unsafe.Slice((*byte)(unsafe.Pointer(p)), n*2)
		}
	}
	return nil
}
func copySecret(dst *C.WCHAR, capacity int, input []byte) bool {
	if len(input) < 2 || len(input)%2 != 0 || len(input) >= capacity*2 {
		return false
	}
	out := unsafe.Slice((*byte)(unsafe.Pointer(dst)), capacity*2)
	clear(out)
	copy(out, input)
	return true
}
func copyLabel(dst *C.WCHAR, capacity int, label string) bool {
	raw, err := windows.UTF16FromString(label)
	if err != nil || len(raw) > capacity {
		return false
	}
	copy(unsafe.Slice((*uint16)(unsafe.Pointer(dst)), capacity), raw)
	return true
}
func eggID(req *C.EggRequest) egg.Identity {
	return egg.Identity{Service: int(req.service), ID: wide(&req.id[0]), Account: wide(&req.account[0]), Destination: wide(&req.destination[0])}
}

//export EggVault
func EggVault(op C.int, req *C.EggRequest) C.int {
	if op == C.EGG_INIT {
		if req == nil || req.path[0] == 0 {
			return -1
		}
		if !vault.CompareAndSwap(nil, egg.New(wide(&req.path[0]))) {
			return -1
		}
		return 1
	}
	v := vault.Load()
	if v == nil {
		return -1
	}
	if op == C.EGG_STATE {
		return C.int(v.Status())
	}
	if op == C.EGG_LOCK {
		v.Lock()
		return 1
	}
	if req == nil {
		return -1
	}
	pass := utf16bytes(&req.pass[0], len(req.pass))
	next := utf16bytes(&req.next[0], len(req.next))
	defer clear(pass)
	defer clear(next)
	id := eggID(req)
	var err error
	switch op {
	case C.EGG_CREATE, C.EGG_UNLOCK:
		err = v.Open(pass, op == C.EGG_CREATE)
	case C.EGG_CHANGE:
		err = v.Change(pass, next)
	case C.EGG_RESET:
		err = v.Reset()
	case C.EGG_BACKUP:
		err = v.Backup(wide(&req.path[0]), pass)
	case C.EGG_RESTORE:
		err = v.Restore(wide(&req.path[0]), pass, next)
	case C.EGG_OPTIONS:
		err = v.Settings(int(req.minutes), int(req.seconds))
	case C.EGG_ROW:
		rows, minutes, seconds, e := v.Summary()
		if e != nil {
			return -1
		}
		req.minutes = C.int(minutes)
		req.seconds = C.int(seconds)
		i := int(req.index)
		if i < 0 || i >= len(rows) {
			return 0
		}
		row := rows[i]
		req.service = C.int(row.Service)
		req.used = C.longlong(row.LastSuccess)
		req.policy = 0
		if row.Revealable {
			req.policy = 1
		}
		if !copyLabel(&req.id[0], len(req.id), row.ID) || !copyLabel(&req.account[0], len(req.account), row.Account) || !copyLabel(&req.destination[0], len(req.destination), row.Destination) {
			return -1
		}
	case C.EGG_DELETE:
		err = v.Delete(id)
	case C.EGG_PUT, C.EGG_IMPORT:
		secret := utf16bytes(&req.secret[0], len(req.secret))
		defer clear(secret)
		err = v.Put(id, secret, int(req.policy), pass, op == C.EGG_IMPORT)
	case C.EGG_REVEAL, C.EGG_SERVER, C.EGG_LASTFM, C.EGG_SHELF_LOGIN:
		var secret []byte
		if op == C.EGG_REVEAL {
			secret, err = v.Reveal(id, pass)
		} else {
			if (op == C.EGG_SERVER && id.Service != egg.Nav && id.Service != egg.Amp) || (op == C.EGG_LASTFM && id.Service != egg.Last) ||
				(op == C.EGG_SHELF_LOGIN && id.Service != egg.Shelf) {
				return -1
			}
			secret, err = v.Use(id)
		}
		defer clear(secret)
		if err == egg.Missing && op != C.EGG_REVEAL {
			return 0
		}
		if err == nil && !copySecret(&req.secret[0], len(req.secret), secret) {
			return -1
		}
	case C.EGG_CHECK_SERVER, C.EGG_CHECK_SHELF:
		if (op == C.EGG_CHECK_SERVER && id.Service != egg.Nav && id.Service != egg.Amp) ||
			(op == C.EGG_CHECK_SHELF && id.Service != egg.Shelf) {
			return -1
		}
		err = v.Check(id)
		if err == egg.Missing {
			return 0
		}
	case C.EGG_SUCCESS:
		err = v.Success(id)
	default:
		return -1
	}
	if err != nil {
		return -1
	}
	return 1
}
