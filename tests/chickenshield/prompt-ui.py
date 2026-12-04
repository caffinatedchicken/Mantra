"""Exercise the native credential dialog on the disposable Windows test desktop."""
import ctypes as c
from ctypes import wintypes as w
import os
import subprocess
import sys
import time

u = c.WinDLL("user32")
enum_callback = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
def api(name, result, *args):
    fn = getattr(u, name)
    fn.argtypes, fn.restype = args, result
    return fn

enum = api("EnumWindows", w.BOOL, enum_callback, w.LPARAM)
children = api("EnumChildWindows", w.BOOL, w.HWND, enum_callback, w.LPARAM)
thread_id = api("GetWindowThreadProcessId", w.DWORD, w.HWND, c.POINTER(w.DWORD))
class_name = api("GetClassNameW", c.c_int, w.HWND, w.LPWSTR, c.c_int)
style = api("GetWindowLongW", w.LONG, w.HWND, c.c_int)
visible = api("IsWindowVisible", w.BOOL, w.HWND)
control_id = api("GetDlgCtrlID", c.c_int, w.HWND)
send = api("SendMessageW", c.c_ssize_t, w.HWND, w.UINT, w.WPARAM, w.LPARAM)
post = api("PostMessageW", w.BOOL, w.HWND, w.UINT, w.WPARAM, w.LPARAM)

def collect(parent=None):
    rows = []
    cb = enum_callback(lambda hwnd, _: rows.append(hwnd) is None)
    if parent:
        children(parent, cb, 0)
    else:
        enum(cb, 0)
    return rows

def controls(pid, diagnostic=False):
    for win in collect():
        owner = w.DWORD()
        thread_id(win, c.byref(owner))
        if owner.value != pid or not visible(win):
            continue
        found = {}
        summary = []
        for child in collect(win):
            if not visible(child):
                continue
            cls = c.create_unicode_buffer(128)
            class_name(child, cls, len(cls))
            bits = style(child, -16)
            summary.append((cls.value, control_id(child), hex(bits & 0xffff)))
            if cls.value.lower() == "edit" and bits & 0x20:
                found["password"] = child
            if cls.value.lower() == "button":
                if bits & 15 in (2, 3):
                    found["save"] = child
                if control_id(child) in (1, 2):
                    found[control_id(child)] = child
        if diagnostic:
            print("Visible test-window controls (class, id, style):", summary)
        if all(key in found for key in ("password", "save", 1, 2)):
            return found
    return None

def main():
    if os.environ.get("GITHUB_ACTIONS") != "true":
        raise RuntimeError("Requires the disposable Windows CI fixture")
    command = [sys.argv[1], "--verify-share", "Y:\\", "track.flac"]
    password = c.create_unicode_buffer(sys.stdin.buffer.readline().decode("utf-8-sig").rstrip("\r\n"))
    try:
        probe = len(sys.argv)>2 and sys.argv[2]=="--cancel-only"
        for save in ((False,) if probe else (False, True)):
            with subprocess.Popen(command + ["prompt"], stdin=subprocess.DEVNULL) as player:
                try:
                    deadline = time.monotonic() + 15
                    while player.poll() is None and time.monotonic() < deadline:
                        found = controls(player.pid)
                        if found:
                            break
                        time.sleep(.1)
                    else:
                        controls(player.pid, diagnostic=True)
                        raise RuntimeError("Could not locate the packaged player's credential dialog")
                    if save:
                        if not send(found["password"], 0x000C, 0, c.addressof(password)):
                            raise RuntimeError("Fixture password field rejected input")
                        if send(found["save"], 0x00F0, 0, 0) != 1:
                            send(found["save"], 0x00F5, 0, 0)
                        if send(found["save"], 0x00F0, 0, 0) != 1:
                            raise RuntimeError("Could not select Save")
                    post(found[1 if save else 2], 0x00F5, 0, 0)
                    expected = 0 if save else 1
                    if player.wait(timeout=20) != expected:
                        raise RuntimeError("Unexpected decoder result after credential prompt")
                finally:
                    if player.poll() is None:
                        player.kill()
            if probe:
                return
            fresh = subprocess.run(command, stdin=subprocess.DEVNULL, timeout=20)
            if fresh.returncode != expected:
                raise RuntimeError("Unexpected saved login state after process restart")
    finally:
        c.memset(c.addressof(password), 0, c.sizeof(password))
    print("Cancel refused access after restart. Save authenticated and a fresh player decoded FLAC without prompting.")

if __name__ == "__main__":
    main()
