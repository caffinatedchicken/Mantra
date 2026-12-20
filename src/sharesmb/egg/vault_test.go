// SPDX-License-Identifier: GPL-3.0-or-later
package egg

import (
	"bytes"
	"encoding/base64"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func check(t *testing.T, err error) {
	t.Helper()
	if err != nil {
		t.Fatal(err)
	}
}
func reject(t *testing.T, err error) {
	t.Helper()
	if err == nil {
		t.Fatal("unexpected success")
	}
}
func TestLifecycle(t *testing.T) {
	dir := t.TempDir()
	path := filepath.Join(dir, "vault")
	backup := filepath.Join(dir, "test.eggbak")
	pass := bytes.Repeat([]byte{77, 0}, 20)
	wrong := bytes.Repeat([]byte{76, 0}, 20)
	id := Identity{Nav, "server/{00000000-0000-0000-0000-000000000000}", "fixture", "https://fixture.invalid/music"}
	secret := bytes.Repeat([]byte{88, 0}, 32)
	v := New(path)
	defer v.Lock()
	now := time.Unix(1780000000, 0)
	v.now = func() time.Time { return now }
	check(t, v.Open(pass, true))
	second := New(path)
	reject(t, second.Open(pass, false))
	reject(t, second.Reset())
	check(t, v.Put(id, secret, 0, nil, true))
	check(t, v.Put(id, secret, 0, nil, true))
	reject(t, v.Put(id, pass, 0, nil, true))
	check(t, v.Check(id))
	r, err := v.Use(id)
	check(t, err)
	if !bytes.Equal(r, secret) {
		t.Fatal("migration mismatch")
	}
	clear(r)
	_, err = v.Reveal(id, pass)
	reject(t, err)
	reject(t, v.Put(id, secret, 1, pass, false))
	for _, other := range []Identity{{Amp, id.ID, id.Account, id.Destination}, {Nav, id.ID, "other", id.Destination}, {Nav, id.ID, id.Account, "https://other.invalid"}, {Nav, id.ID, id.Account, "https://fixture.invalid/other"}} {
		reject(t, v.Check(other))
		_, err = v.Use(other)
		reject(t, err)
	}
	check(t, v.Success(id))
	rows, _, _, err := v.Summary()
	check(t, err)
	if len(rows) != 1 || rows[0].LastSuccess != now.Unix() {
		t.Fatal("usage")
	}
	check(t, v.Settings(1, 5))
	now = now.Add(time.Minute)
	reject(t, v.Check(id))
	_, err = v.Use(id)
	reject(t, err)
	reject(t, v.Open(wrong, false))
	check(t, v.Open(pass, false))
	other := Identity{Last, "last.fm", "Discovery", "https://ws.audioscrobbler.com/2.0/"}
	check(t, v.Put(other, secret, 1, pass, false))
	_, err = v.Reveal(other, wrong)
	reject(t, err)
	out, err := v.Reveal(other, pass)
	check(t, err)
	if !bytes.Equal(out, secret) {
		t.Fatal("reveal")
	}
	clear(out)
	check(t, v.Backup(backup, pass))
	for _, file := range []string{backup, path} {
		b, err := os.ReadFile(file)
		check(t, err)
		for _, needle := range [][]byte{secret, pass, []byte(id.Account), []byte(base64.StdEncoding.EncodeToString(secret))} {
			if bytes.Contains(b, needle) {
				t.Fatal("plaintext leaked")
			}
		}
	}
	// A damaged backup must not change the live vault or its session.
	damaged := filepath.Join(dir, "bad.eggbak")
	data, err := os.ReadFile(backup)
	check(t, err)
	data[len(data)-1] ^= 0x80
	check(t, os.WriteFile(damaged, data, 0600))
	before, err := os.ReadFile(path)
	check(t, err)
	reject(t, v.Restore(damaged, pass, pass))
	after, err := os.ReadFile(path)
	check(t, err)
	if !bytes.Equal(before, after) {
		t.Fatal("corrupt backup overwrote the current vault")
	}
	check(t, v.Check(id))
	check(t, v.Put(other, secret, 0, nil, false))
	reject(t, v.Change(wrong, pass))
	check(t, v.Change(pass, wrong))
	v.Lock()
	reject(t, v.Open(pass, false))
	check(t, v.Open(wrong, false))
	reject(t, v.Restore(backup, wrong, wrong))
	check(t, v.Restore(backup, wrong, pass))
	_, err = v.Reveal(other, pass)
	reject(t, err) // a formerly Revealable backup cannot relax current Use Only
	_, err = v.Reveal(id, pass)
	reject(t, err)
	check(t, v.Delete(other))
	_, err = v.Use(other)
	if err != Denied {
		t.Fatal("deleted credential fallback")
	}
	v.Lock()
	_, err = v.Use(id)
	reject(t, err)
	check(t, v.Reset())
	if v.Status() != 0 {
		t.Fatal("reset")
	}
	check(t, v.Restore(backup, nil, pass))
	_, err = v.Reveal(id, pass)
	reject(t, err)
	check(t, v.Reset())
}
func TestServiceBoundaries(t *testing.T) {
	v := New(filepath.Join(t.TempDir(), "vault"))
	defer v.Lock()
	pass := bytes.Repeat([]byte{86, 0}, 18)
	check(t, v.Open(pass, true))
	secret := bytes.Repeat([]byte{87, 0}, 32)
	for _, id := range []Identity{
		{Last, "last.fm", "Discovery", "https://ws.audioscrobbler.com/2.0/"},
		{Amp, "server/{00000000-0000-0000-0000-000000000001}", "fixture", "https://ampache.invalid/music"},
		{Share, "smb/\\\\fixture\\music", "fixture", "\\\\fixture\\Music"},
	} {
		check(t, v.Put(id, secret, 0, nil, true))
		check(t, v.Check(id))
		mismatch := id
		mismatch.Account = "different"
		reject(t, v.Check(mismatch))
		mismatch = id
		mismatch.Destination += "2"
		reject(t, v.Check(mismatch))
		reject(t, v.Put(mismatch, secret, 0, nil, true))
		_, err := v.Reveal(id, pass)
		reject(t, err)
		check(t, v.Delete(id))
		reject(t, v.Check(id))
		reject(t, v.Put(id, secret, 0, nil, true))
	}
	for _, dest := range []string{"http://test.invalid", "https://user@test.invalid", "https://test.invalid/#fragment", "https://test.invalid/?q=1"} {
		reject(t, v.Put(Identity{Nav, "server/{00000000-0000-0000-0000-000000000002}", "fixture", dest}, secret, 0, nil, true))
	}
}

func TestAuthentication(t *testing.T) {
	key := bytes.Repeat([]byte{91}, 32)
	salt := bytes.Repeat([]byte{47}, 16)
	c := contents{Minutes: 1, HideSeconds: 10}
	seen := map[string]bool{}
	for i := 0; i < 1000; i++ {
		blob, e := encrypt(&c, key, salt)
		check(t, e)
		nonce := string(blob[header : header+12])
		if seen[nonce] {
			t.Fatal("reused nonce")
		}
		seen[nonce] = true
		for _, j := range []int{0, header - 1, header, header + 13, len(blob) - 1} {
			blob[j] ^= 1
			_, err := decrypt(blob, key)
			reject(t, err)
			blob[j] ^= 1
		}
		_, e = decrypt(blob[:len(blob)-1], key)
		reject(t, e)
	}
}
func TestInterruptedCommit(t *testing.T) {
	dir := t.TempDir()
	path := filepath.Join(dir, "egg")
	check(t, atomicWrite(path, []byte("previous"), replace))
	reject(t, atomicWrite(path, []byte("next"), func(string, string) error { return Denied }))
	b, e := os.ReadFile(path)
	check(t, e)
	files, e := os.ReadDir(dir)
	check(t, e)
	if string(b) != "previous" || len(files) != 1 {
		t.Fatal("interrupted write")
	}
}
func BenchmarkArgon2id(b *testing.B) {
	for i := 0; i < b.N; i++ {
		clear(derive(make([]byte, 32), make([]byte, 16)))
	}
}

func TestPlaybackSession(t *testing.T) {
	path := filepath.Join(t.TempDir(), "vault")
	v := New(path)
	defer v.Lock()
	now := time.Unix(1780000000, 0)
	v.now = func() time.Time { return now }
	pass := bytes.Repeat([]byte{77, 0}, 18)
	accounts := []Identity{
		{Amp, "server/{00000000-0000-0000-0000-000000000001}", "fixture", "https://amp.invalid"},
		{Nav, "server/{00000000-0000-0000-0000-000000000002}", "fixture", "https://nav.invalid"},
	}
	check(t, v.Open(pass, true))
	for i, id := range accounts {
		check(t, v.Put(id, []byte{byte(i + 1), 0}, i, pass, false))
	}
	v.Lock()
	check(t, v.Open(pass, false))
	_, minutes, seconds, err := v.Summary()
	check(t, err)
	if minutes != 0 || seconds != 15 {
		t.Fatal("unexpected session or reveal default")
	}
	// Reproduce cache authorization, authenticated reads and reconnects
	// across sources, beyond the former ten-minute deadline.
	for i := 0; i < 12; i++ {
		now = now.Add(4 * time.Minute)
		id := accounts[i%2]
		check(t, v.Check(id))
		secret, err := v.Use(id)
		check(t, err)
		if !bytes.Equal(secret, []byte{byte(i%2 + 1), 0}) {
			t.Fatal("wrong playback account")
		}
		clear(secret)
		check(t, v.Success(id))
	}
	now = now.Add(48 * time.Hour)
	check(t, v.Check(accounts[0]))
	secret, err := v.Reveal(accounts[1], pass)
	check(t, err)
	clear(secret)
	_, err = v.Reveal(accounts[1], nil)
	reject(t, err)
	_, err = v.Reveal(accounts[0], pass)
	reject(t, err)

	key := v.key
	v.Lock()
	if len(key) != 32 || !bytes.Equal(key, make([]byte, 32)) || v.key != nil || v.data != nil || v.lease != nil || !v.deadline.IsZero() {
		t.Fatal("lock retained session material")
	}
	reject(t, v.Check(accounts[0]))
	_, err = v.Use(accounts[1])
	reject(t, err)
	_, err = v.Reveal(accounts[1], pass)
	reject(t, err)
	restarted := New(path)
	defer restarted.Lock()
	if restarted.Status() != 1 {
		t.Fatal("restart inherited unlocked session")
	}
	check(t, restarted.Open(pass, false))
	check(t, restarted.Check(accounts[0]))
}

func TestSessionTimerCompatibility(t *testing.T) {
	v := New(filepath.Join(t.TempDir(), "vault"))
	defer v.Lock()
	now := time.Unix(1780000000, 0)
	v.now = func() time.Time { return now }
	pass := bytes.Repeat([]byte{82, 0}, 18)
	// Pre-0.55 encrypted files have Minutes but no AutoLock field.
	for _, old := range []int{10, 7} {
		check(t, v.createKey(&contents{Minutes: old, HideSeconds: 9}, pass))
		v.Lock()
		check(t, v.Open(pass, false))
		_, minutes, seconds, err := v.Summary()
		check(t, err)
		if minutes != map[int]int{10: 0, 7: 7}[old] || seconds != 9 {
			t.Fatal("legacy timer migration")
		}
		now = now.Add(time.Hour)
		if (v.Status() == 2) != (old == 10) {
			t.Fatal("legacy lock policy")
		}
		v.Lock()
	}
	check(t, v.Open(pass, false))
	reject(t, v.Settings(-1, 3))
	reject(t, v.Settings(1441, 3))
	reject(t, v.Settings(0, 0))
	check(t, v.Settings(10, 3))
	v.Lock()
	check(t, v.Open(pass, false))
	now = now.Add(10*time.Minute - time.Second)
	if v.Status() != 2 {
		t.Fatal("explicit timer locked early")
	}
	now = now.Add(time.Second)
	if v.Status() != 1 {
		t.Fatal("explicit ten-minute timer lost")
	}
	check(t, v.Open(pass, false))
	check(t, v.Settings(0, 3))
	now = now.Add(time.Hour)
	_, minutes, seconds, err := v.Summary()
	check(t, err)
	if minutes != 0 || seconds != 3 || !v.deadline.IsZero() {
		t.Fatal("disabling auto-lock left a deadline or changed reveal timing")
	}
}

func TestShelfDestination(t *testing.T) {
	v := New(filepath.Join(t.TempDir(), "vault"))
	defer v.Lock()
	check(t, v.Open(bytes.Repeat([]byte{80, 0}, 20), true))
	id := Identity{Shelf, "shelf/{00000000-0000-0000-0000-000000000000}", "test", "https://books.invalid/abs"}
	secret := []byte{88, 0, 89, 0}
	check(t, v.Put(id, secret, -1, nil, false))
	check(t, v.Check(id))
	_, err := v.Reveal(id, nil)
	reject(t, err)
	for _, other := range []Identity{
		{Nav, id.ID, id.Account, id.Destination},
		{Shelf, id.ID, "different", id.Destination},
		{Shelf, id.ID, id.Account, "https://elsewhere.invalid"},
		{Shelf, id.ID, id.Account, "http://books.invalid"},
	} {
		_, err = v.Use(other)
		reject(t, err)
	}
	v.Lock()
	reject(t, v.Check(id))
}
