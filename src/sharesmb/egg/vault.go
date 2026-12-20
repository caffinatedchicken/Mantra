// SPDX-License-Identifier: GPL-3.0-or-later
// Package egg holds only MANTRA service credentials. The unlocked session
// keeps a key and authenticated ciphertext. Individual operations own and
// wipe their temporary plaintext.
package egg

import (
	"bytes"
	"crypto/aes"
	"crypto/cipher"
	"crypto/rand"
	"crypto/subtle"
	"encoding/json"
	"errors"
	"io"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"

	"golang.org/x/crypto/argon2"
)

const (
	Nav   = 1
	Amp   = 2
	Last  = 3
	Share = 4
	Shelf = 5
	// Version 1 fixes the KDF parameters and the byte encoding of secrets.
	magic    = "MANTREG1"
	saltSize = 16
	header   = len(magic) + saltSize
	MaxBytes = 4 << 20
)

var (
	Denied  = errors.New("vault access denied")
	Missing = errors.New("unmanaged account")
)

type Identity struct {
	Service                  int
	ID, Account, Destination string
}

func (id Identity) valid() bool {
	if id.ID == "" || id.Account == "" || id.Destination == "" || len(id.ID) > 4096 || len(id.Account) > 1024 || len(id.Destination) > 4096 ||
		strings.ContainsAny(id.ID+id.Account+id.Destination, "\x00\r\n") {
		return false
	}
	switch id.Service {
	case Shelf:
		u, err := url.Parse(id.Destination)
		return err == nil && u.Scheme == "https" && u.Hostname() != "" && u.User == nil &&
			!strings.ContainsAny(id.Destination, "?#\\%") && strings.HasPrefix(id.ID, "shelf/") && len(id.ID) == 44
	case Nav, Amp:
		u, err := url.Parse(id.Destination)
		return err == nil && u.Scheme == "https" && u.Hostname() != "" && u.User == nil && !strings.ContainsAny(id.Destination, "?#\\") && strings.HasPrefix(id.ID, "server/") && len(id.ID) == 45
	case Last:
		return id.ID == "last.fm" && id.Account == "Discovery" && id.Destination == "https://ws.audioscrobbler.com/2.0/"
	case Share:
		parts := strings.Split(strings.TrimPrefix(id.Destination, "\\\\"), "\\")
		return strings.HasPrefix(id.Destination, "\\\\") && len(parts) == 2 && parts[0] != "" && parts[1] != "" && !strings.ContainsAny(id.Destination, "/:?") && id.ID == "smb/"+strings.ToLower(id.Destination)
	}
	return false
}

type Metadata struct {
	Identity
	Revealable  bool
	LastSuccess int64
}
type record struct {
	Metadata
	Secret  []byte
	Deleted bool
}

const legacyLockMinutes = 10

type contents struct {
	Minutes, HideSeconds int
	AutoLock             *bool `json:",omitempty"`
	Entries              []record
}

// Keep Minutes valid for older v1 readers. Before 0.55 the default
// and a manually entered ten minutes were indistinguishable.
func (c *contents) lockMinutes() int {
	if c.AutoLock == nil {
		if c.Minutes == legacyLockMinutes {
			return 0
		}
	} else if !*c.AutoLock {
		return 0
	}
	return c.Minutes
}

func (c *contents) setTimers(minutes, seconds int) {
	enabled := minutes != 0
	if !enabled {
		minutes = legacyLockMinutes
	}
	c.AutoLock = &enabled
	c.Minutes, c.HideSeconds = minutes, seconds
}

func (c *contents) wipe() {
	for i := range c.Entries {
		clear(c.Entries[i].Secret)
	}
}
func (c *contents) find(id string) *record {
	for i := range c.Entries {
		if c.Entries[i].ID == id {
			return &c.Entries[i]
		}
	}
	return nil
}
func (c *contents) valid() bool {
	if c.Minutes < 1 || c.Minutes > 1440 || c.HideSeconds < 3 || c.HideSeconds > 120 || len(c.Entries) > 512 {
		return false
	}
	ids := map[string]bool{}
	for _, r := range c.Entries {
		if !r.Identity.valid() || ids[r.ID] || len(r.Secret) > 4096 || len(r.Secret)%2 != 0 || (len(r.Secret) == 0) != r.Deleted {
			return false
		}
		ids[r.ID] = true
	}
	return true
}
func derive(password, salt []byte) []byte { return argon2.IDKey(password, salt, 3, 64*1024, 4, 32) }
func aead(key []byte) (cipher.AEAD, error) {
	block, err := aes.NewCipher(key)
	if err != nil {
		return nil, err
	}
	return cipher.NewGCM(block)
}
func encrypt(c *contents, key, salt []byte) ([]byte, error) {
	if !c.valid() || len(salt) != saltSize {
		return nil, Denied
	}
	g, err := aead(key)
	if err != nil {
		return nil, err
	}
	plaintext, err := json.Marshal(c)
	if err != nil {
		return nil, err
	}
	defer clear(plaintext)
	if len(plaintext) > MaxBytes-1024 {
		return nil, Denied
	}
	data := make([]byte, header+g.NonceSize(), header+g.NonceSize()+len(plaintext)+g.Overhead())
	copy(data, magic)
	copy(data[len(magic):], salt)
	if _, err = rand.Read(data[header:]); err != nil {
		return nil, err
	}
	return g.Seal(data, data[header:], plaintext, data[:header]), nil
}
func decrypt(data, key []byte) (contents, error) {
	var c contents
	g, err := aead(key)
	if err != nil || len(data) < header+g.NonceSize()+g.Overhead() || len(data) > MaxBytes || string(data[:len(magic)]) != magic {
		return c, Denied
	}
	pos := header + g.NonceSize()
	plain, err := g.Open(nil, data[header:pos], data[pos:], data[:header])
	if err != nil {
		return c, Denied
	}
	defer clear(plain)
	if json.Unmarshal(plain, &c) != nil || !c.valid() {
		c.wipe()
		return contents{}, Denied
	}
	return c, nil
}
func authenticate(data, pass []byte) ([]byte, error) {
	if len(data) <= header || len(pass) == 0 || len(pass) > 4096 || !bytes.HasPrefix(data, []byte(magic)) {
		return nil, Denied
	}
	k := derive(pass, data[len(magic):header])
	c, err := decrypt(data, k)
	c.wipe()
	if err != nil {
		clear(k)
		return nil, Denied
	}
	return k, nil
}

type Vault struct {
	mu        sync.Mutex
	path      string
	key, data []byte
	deadline  time.Time
	lease     io.Closer
	now       func() time.Time
}

func New(path string) *Vault { return &Vault{path: path, now: time.Now} }
func (v *Vault) lock() {
	clear(v.key)
	v.key = nil
	v.data = nil
	v.deadline = time.Time{}
	if v.lease != nil {
		v.lease.Close()
		v.lease = nil
	}
}
func (v *Vault) Lock() { v.mu.Lock(); defer v.mu.Unlock(); v.lock() }
func (v *Vault) status() int {
	if len(v.key) > 0 {
		if v.deadline.IsZero() || v.now().Before(v.deadline) {
			return 2
		}
		v.lock()
	}
	if _, err := os.Stat(v.path); os.IsNotExist(err) {
		return 0
	}
	return 1
}
func (v *Vault) Status() int { v.mu.Lock(); defer v.mu.Unlock(); return v.status() }
func readLimited(path string) ([]byte, error) {
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	b, err := io.ReadAll(io.LimitReader(f, MaxBytes+1))
	if len(b) > MaxBytes {
		return nil, Denied
	}
	return b, err
}
func (v *Vault) read() ([]byte, error) {
	b, err := readLimited(v.path)
	if err != nil {
		return nil, err
	}
	return unprotect(b)
}
func atomicWrite(path string, b []byte, commit func(string, string) error) error {
	if len(b) == 0 || len(b) > MaxBytes {
		return Denied
	}
	f, err := os.CreateTemp(filepath.Dir(path), ".egg-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(b); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	return commit(f.Name(), path)
}
func (v *Vault) install(blob, key []byte) error {
	c, err := decrypt(blob, key)
	if err != nil {
		return err
	}
	defer c.wipe()
	protected, err := protect(blob)
	if err != nil {
		return err
	}
	if err = atomicWrite(v.path, protected, replace); err != nil {
		return err
	}
	check, err := v.read()
	if err != nil || !bytes.Equal(check, blob) {
		v.lock()
		return Denied
	}
	newKey := bytes.Clone(key)
	clear(v.key)
	v.key = newKey
	v.data = blob
	return nil
}
func (v *Vault) createKey(c *contents, pass []byte) error {
	if len(pass) < 24 || len(pass) > 4096 {
		return Denied
	}
	salt := make([]byte, saltSize)
	if _, err := rand.Read(salt); err != nil {
		return err
	}
	k := derive(pass, salt)
	defer clear(k)
	b, err := encrypt(c, k, salt)
	if err != nil {
		return err
	}
	return v.install(b, k)
}
func (v *Vault) acquire() error {
	if v.lease != nil {
		return Denied
	}
	lease, err := exclusive(v.path + ".lock")
	if err == nil {
		v.lease = lease
	}
	return err
}
func (v *Vault) Open(pass []byte, create bool) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	if v.status() == 2 || v.acquire() != nil {
		return Denied
	}
	defer func() {
		if len(v.key) == 0 {
			v.lock()
		}
	}()
	if create {
		if v.status() != 0 {
			return Denied
		}
		var c contents
		c.setTimers(0, 15)
		if err := v.createKey(&c, pass); err != nil {
			return err
		}
	} else {
		b, err := v.read()
		if err != nil {
			return err
		}
		k, err := authenticate(b, pass)
		if err != nil {
			return err
		}
		v.key = k
		v.data = b
	}
	return v.touch()
}
func (v *Vault) touch() error {
	c, err := decrypt(v.data, v.key)
	if err != nil {
		v.lock()
		return err
	}
	defer c.wipe()
	v.deadline = time.Time{}
	if minutes := c.lockMinutes(); minutes > 0 {
		v.deadline = v.now().Add(time.Duration(minutes) * time.Minute)
	}
	return nil
}
func (v *Vault) verify(pass []byte) bool {
	if len(pass) == 0 || len(v.key) != 32 {
		return false
	}
	k := derive(pass, v.data[len(magic):header])
	defer clear(k)
	return subtle.ConstantTimeCompare(v.key, k) == 1 && v.status() == 2
}
func (v *Vault) update(fn func(*contents) error) error {
	if v.status() != 2 {
		return Denied
	}
	c, err := decrypt(v.data, v.key)
	if err != nil {
		return err
	}
	defer c.wipe()
	if err = fn(&c); err != nil {
		return err
	}
	b, err := encrypt(&c, v.key, v.data[len(magic):header])
	if err != nil {
		return err
	}
	return v.install(b, v.key)
}
func (v *Vault) Summary() ([]Metadata, int, int, error) {
	v.mu.Lock()
	defer v.mu.Unlock()
	if v.status() != 2 {
		return nil, 0, 0, Denied
	}
	c, err := decrypt(v.data, v.key)
	if err != nil {
		return nil, 0, 0, err
	}
	defer c.wipe()
	var out []Metadata
	for _, r := range c.Entries {
		if !r.Deleted {
			out = append(out, r.Metadata)
		}
	}
	return out, c.lockMinutes(), c.HideSeconds, nil
}
func (v *Vault) Settings(minutes, seconds int) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	err := v.update(func(c *contents) error {
		c.setTimers(minutes, seconds)
		return nil
	})
	if err == nil {
		return v.touch()
	}
	return err
}
func (v *Vault) Change(old, next []byte) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	if v.status() != 2 || !v.verify(old) {
		return Denied
	}
	c, err := decrypt(v.data, v.key)
	if err != nil {
		return err
	}
	defer c.wipe()
	if err = v.createKey(&c, next); err != nil {
		return err
	}
	return v.touch()
}

// New service logins default to Use Only. Changing an existing policy
// to Revealable requires a fresh secret and master-password verification.
func (v *Vault) Put(id Identity, secret []byte, policy int, pass []byte, migration bool) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	if !id.valid() || len(secret) == 0 || len(secret)%2 != 0 || len(secret) > 4096 || policy < -1 || policy > 1 {
		return Denied
	}
	if policy == 1 && (migration || v.status() != 2 || !v.verify(pass)) {
		return Denied
	}
	return v.update(func(c *contents) error {
		prior := c.find(id.ID)
		if prior == nil {
			c.Entries = append(c.Entries, record{Metadata: Metadata{Identity: id}})
			prior = &c.Entries[len(c.Entries)-1]
		}
		if prior.Identity != id {
			return Denied
		}
		if migration && (prior.Deleted || len(prior.Secret) > 0 && !bytes.Equal(prior.Secret, secret)) {
			return Denied
		}
		if policy == 1 && !prior.Revealable && bytes.Equal(prior.Secret, secret) {
			return Denied
		}
		if policy >= 0 {
			prior.Revealable = policy == 1
		}
		if !bytes.Equal(prior.Secret, secret) {
			prior.LastSuccess = 0
		}
		clear(prior.Secret)
		prior.Secret = bytes.Clone(secret)
		prior.Deleted = false
		return nil
	})
}
func (v *Vault) Delete(id Identity) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	return v.update(func(c *contents) error {
		r := c.find(id.ID)
		if r == nil || r.Identity != id || r.Deleted {
			return Denied
		}
		clear(r.Secret)
		*r = record{Metadata: Metadata{Identity: id}, Deleted: true}
		return nil
	})
}
func (v *Vault) get(id Identity, reveal, checkOnly bool, pass []byte) ([]byte, error) {
	if v.status() == 0 {
		return nil, Missing
	}
	if v.status() != 2 || !id.valid() {
		return nil, Denied
	}
	c, err := decrypt(v.data, v.key)
	if err != nil {
		return nil, Denied
	}
	defer c.wipe()
	r := c.find(id.ID)
	if r == nil {
		return nil, Missing
	}
	if r.Deleted || r.Identity != id || (reveal && (!r.Revealable || !v.verify(pass))) {
		return nil, Denied
	}
	if checkOnly {
		return nil, nil
	}
	return bytes.Clone(r.Secret), nil
}

// Check authorizes a cache lookup without transferring a secret to the player.
func (v *Vault) Check(id Identity) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	_, err := v.get(id, false, true, nil)
	return err
}
func (v *Vault) Use(id Identity) ([]byte, error) {
	v.mu.Lock()
	defer v.mu.Unlock()
	return v.get(id, false, false, nil)
}
func (v *Vault) Reveal(id Identity, pass []byte) ([]byte, error) {
	v.mu.Lock()
	defer v.mu.Unlock()
	return v.get(id, true, false, pass)
}
func (v *Vault) Success(id Identity) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	return v.update(func(c *contents) error {
		r := c.find(id.ID)
		if r == nil || r.Deleted || r.Identity != id {
			return Denied
		}
		r.LastSuccess = v.now().Unix()
		return nil
	})
}
func (v *Vault) Backup(path string, pass []byte) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	if v.status() != 2 || !v.verify(pass) || !v.external(path) {
		return Denied
	}
	return atomicWrite(path, v.data, replace)
}
func (v *Vault) external(path string) bool {
	return filepath.IsAbs(path) && !strings.EqualFold(filepath.Clean(path), filepath.Clean(v.path)) &&
		!strings.EqualFold(filepath.Clean(path), filepath.Clean(v.path+".lock")) && strings.EqualFold(filepath.Ext(path), ".eggbak")
}
func (v *Vault) Restore(path string, current, backup []byte) error {
	v.mu.Lock()
	defer v.mu.Unlock()
	if !v.external(path) {
		return Denied
	}
	if v.status() == 2 {
		if !v.verify(current) {
			return Denied
		}
	} else {
		if v.status() != 0 || v.acquire() != nil {
			return Denied
		}
		defer func() {
			if len(v.key) == 0 {
				v.lock()
			}
		}()
	}
	if len(v.key) == 0 && v.status() != 0 {
		return Denied
	}
	blob, err := readLimited(path)
	if err != nil {
		return err
	}
	k, err := authenticate(blob, backup)
	if err != nil {
		return err
	}
	defer clear(k)
	if len(v.key) > 0 {
		if v.status() != 2 {
			return Denied
		}
		prior, e := decrypt(v.data, v.key)
		if e != nil {
			return e
		}
		defer prior.wipe()
		restored, e := decrypt(blob, k)
		if e != nil {
			return e
		}
		defer restored.wipe()
		for i := range restored.Entries {
			r := &restored.Entries[i]
			if old := prior.find(r.ID); old != nil && !old.Revealable {
				r.Revealable = false
			}
		}
		blob, e = encrypt(&restored, k, blob[len(magic):header])
		if e != nil {
			return e
		}
	}
	if err = v.install(blob, k); err != nil {
		return err
	}
	return v.touch()
}
func (v *Vault) Reset() error {
	v.mu.Lock()
	defer v.mu.Unlock()
	if v.lease == nil && v.acquire() != nil {
		return Denied
	}
	defer v.lock()
	return os.Remove(v.path)
}
