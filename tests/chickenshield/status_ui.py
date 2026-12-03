"""Verify the extracted Windows player displays and remembers a real adapter."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import subprocess
import sys
import time
import winreg

api = c.WinDLL("user32")
def bind(name, result, *args):
    fn = getattr(api, name)
    fn.restype = result
    fn.argtypes = args
    return fn

find = bind("FindWindowW", w.HWND, w.LPCWSTR, w.LPCWSTR)
child = bind("FindWindowExW", w.HWND, w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR)
post = bind("PostMessageW", w.BOOL, w.HWND, w.UINT, w.WPARAM, w.LPARAM)
send = bind("SendMessageW", c.c_ssize_t, w.HWND, w.UINT, w.WPARAM, w.LPARAM)
submenu = bind("GetSubMenu", w.HMENU, w.HMENU, c.c_int)
count = bind("GetMenuItemCount", c.c_int, w.HMENU)
command = bind("GetMenuItemID", w.UINT, w.HMENU, c.c_int)
state = bind("GetMenuState", w.UINT, w.HMENU, w.UINT, w.UINT)
menutext = bind("GetMenuStringW", c.c_int, w.HMENU, w.UINT, w.LPWSTR, c.c_int, w.UINT)
control_id = bind("GetDlgCtrlID", c.c_int, w.HWND)
def until(fn):
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        value = fn()
        if value:
            return value
        time.sleep(0.05)
    raise RuntimeError(f"Timed out waiting for {fn}")

def labels(menu):
    result = []
    for pos in range(count(menu)):
        buf = c.create_unicode_buffer(640)
        menutext(menu, pos, buf, len(buf), 0x400)
        result.append(buf.value)
    return result

def main():
    key = r"Software\MANTRA\ChickenShield"
    version = Path("releases/portable-version").read_text().strip()
    for attempt in range(2):
        app = subprocess.Popen([str(Path(sys.argv[1]).resolve())])
        try:
            window = until(lambda: find(None, "MANTRA   /   Local listening preview " + version))
            button = until(lambda: child(window, None, "BUTTON", "Status"))
            post(window, 273, control_id(button), 0)
            popup = until(lambda: find("#32768", None))
            menu = until(lambda: send(popup, 0x1e1, 0, 0))
            assert labels(menu) == ["ChickenShield / Network","Music servers","Metadata APIs","Audio engine"]
            net = submenu(menu, 0)
            assert "Disabled" in labels(net)[0]
            adapters = submenu(net, 1)
            rows = labels(adapters)
            pos = next(i for i, label in enumerate(rows) if label.endswith("(up)"))
            cmd = command(adapters, pos)
            if attempt:
                assert rows[pos] == original and state(adapters, pos, 0x400) & 8, rows
            else:
                original = rows[pos]
            post(window, 0x1f, 0, 0)  # WM_CANCELMODE ends the menu loop.
            until(lambda: not find("#32768", None))
            if not attempt:
                send(window, 273, cmd, 0)
                with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as handle:
                    guid, typ = winreg.QueryValueEx(handle, "Adapter")
                    assert typ == winreg.REG_BINARY and len(guid) == 16
            post(window, 16, 0, 0)
            assert app.wait(10) == 0
        finally:
            if app.poll() is None:
                app.kill()
                app.wait()
    print("Selected adapter persisted across packaged player restart; protection stayed disabled.")

if __name__ == "__main__":
    main()
