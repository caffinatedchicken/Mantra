"""Verify the extracted Windows player displays and remembers a real adapter."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import os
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
is_window = bind("IsWindow", w.BOOL, w.HWND)
visible = bind("IsWindowVisible", w.BOOL, w.HWND)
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

def commands():
    import re
    source = Path("src/main.c").read_text(encoding="utf-8")
    fields = re.search(r"enum \{ ID_OPEN_FLAC=100, (.*?) \};", source).group(1).split(",")
    return {field.strip(): 101 + i for i, field in enumerate(fields)}

def verify_blocked_web(window, pid, offline=True):
    ids = commands()
    modules = c.WinDLL("psapi")
    kernel = c.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.argtypes = [w.DWORD, w.BOOL, w.DWORD]
    kernel.OpenProcess.restype = w.HANDLE
    kernel.CloseHandle.argtypes = [w.HANDLE]
    modules.EnumProcessModules.argtypes = [w.HANDLE, c.POINTER(w.HMODULE), w.DWORD, c.POINTER(w.DWORD)]
    modules.GetModuleBaseNameW.argtypes = [w.HANDLE, w.HMODULE, w.LPWSTR, w.DWORD]
    process = kernel.OpenProcess(0x410, False, pid)
    assert process
    try:
        for feature in ["LYRICS", "VISUALIZER", "GOLDEN_TEMPLE"]:
            post(window, 273, ids[feature], 0)
            if feature == "LYRICS" and offline:
                dialog = until(lambda: find("MantraProtectedLyrics", None))
                fetch = until(lambda: child(dialog, None, "BUTTON", "Fetch LRCLIB…"))
                assert not bind("IsWindowEnabled", w.BOOL, w.HWND)(fetch)
                assert not find("MantraLyrics", None)
                assert not child(dialog, None, "Chrome_WidgetWin_0", None)
            elif feature == "VISUALIZER" and offline:
                # The title is populated only after the first frame arrives.
                prefix = "MANTRA · Psychedelic Mode · Offline · "
                def rendered():
                    failure = find("#32770", "ChickenShield")
                    if failure:
                        note = child(failure, None, "Static", None)
                        while note:
                            buf = c.create_unicode_buffer(512)
                            send(note, 13, len(buf), c.addressof(buf))
                            if buf.value:
                                raise AssertionError(buf.value)
                            note = child(failure, note, "Static", None)
                        raise AssertionError("Could not start sandbox")
                    return find("MantraOfflineVisual", prefix + "Silk Orbit")
                dialog = until(rendered)
                for scene in ("Prism Bloom", "Deep Current", "Silk Orbit"):
                    post(dialog, 0x100, 0x27, 0)  # VK_RIGHT
                    until(lambda: find("MantraOfflineVisual", prefix + scene) == dialog)
                send(dialog, 0x100, 0x7a, 0)  # F11
                send(dialog, 0x100, 0x1b, 0)  # Escape
                assert not find("MantraMilkdrop", None)
                assert not child(dialog, None, None, None)
            elif feature == "GOLDEN_TEMPLE":
                # Native UI Beaking never loads a WebView in either route.
                dialog = until(lambda: child(window, None, "MantraGoldenTemple", "MANTRA · Golden Temple"))
                assert not find("MantraGoldenTemple", None)
                assert bind("GetParent", w.HWND, w.HWND)(dialog) == window
                assert not child(dialog, None, "Chrome_WidgetWin_0", None)
                send(dialog, 0x100, 0x7a, 0)  # F11
                send(dialog, 0x100, 0x1b, 0)  # restore
                assert is_window(dialog)
            else:
                dialog = until(lambda: find("#32770", "ChickenShield"))
                assert child(dialog, None, "Static", "This window is unavailable while ChickenShield protection is enabled or its settings cannot be verified.")
            handles = (w.HMODULE * 1024)()
            size = w.DWORD()
            assert modules.EnumProcessModules(process, handles, c.sizeof(handles), c.byref(size))
            assert 0 < size.value <= c.sizeof(handles)
            names = []
            for h in handles[:size.value // c.sizeof(w.HMODULE)]:
                buf = c.create_unicode_buffer(260)
                assert modules.GetModuleBaseNameW(process, h, buf, len(buf))
                names.append(buf.value.lower())
            assert "webview2loader.dll" not in names, feature
            assert post(dialog, 0x0010, 0, 0)  # WM_CLOSE, equivalent to closing the message box
            until(lambda: not is_window(dialog))
    finally:
        kernel.CloseHandle(process)

def check_protected_entries(version,key):
    for attempt in range(2):
        app = subprocess.Popen([str(Path(sys.argv[1]).resolve())], stderr=sys.stderr)
        try:
            window = until(lambda: find(None, "MANTRA   /   Local listening preview " + version))
            button = until(lambda: child(window, None, "BUTTON", "Status"))
            post(window, 273, control_id(button), 0)
            popup = until(lambda: find("#32768", None))
            menu = until(lambda: send(popup, 0x1e1, 0, 0))
            assert labels(menu) == ["ChickenShield / Network","Music servers","Metadata APIs","Audio engine"]
            net = submenu(menu, 0)
            assert ("unverified" if attempt else "Disabled") in labels(net)[0], labels(net)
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
                assert post(window, 273, cmd, 0)
                def adapter_saved():
                    prompt=find("#32770", "ChickenShield")
                    if prompt:
                        control=child(prompt, None, "Static", None)
                        while control:
                            buf=c.create_unicode_buffer(512)
                            send(control, 13, len(buf), c.addressof(buf))
                            if buf.value:
                                raise AssertionError("Adapter selection refused: "+buf.value)
                            control=child(prompt, control, "Static", None)
                        raise AssertionError("Unexpected policy dialog during adapter selection")
                    try:
                        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as handle:
                            return winreg.QueryValueEx(handle, "Adapter")
                    except FileNotFoundError:
                        return None
                until(adapter_saved)
                with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as handle:
                    guid, typ = winreg.QueryValueEx(handle, "Adapter")
                    assert typ == winreg.REG_BINARY and len(guid) == 16
            verify_blocked_web(window, app.pid)
            post(window, 16, 0, 0)
            assert app.wait(25) == 0
        finally:
            if app.poll() is None:
                app.kill()
                app.wait()
    # Leave the runner in its original, unconfigured state for the next
    # independent test (Album Forge uses an ordinary localhost fixture).
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key, 0, winreg.KEY_SET_VALUE) as handle:
        winreg.DeleteValue(handle, "Adapter")
    print("Protected visualizer rendered offline, switched scenes and closed without WebView2 across a packaged restart.",flush=True)

def check_unavailable_adapter(version, key):
    # A missing adapter and a malformed preference both have to stay blocked.
    for preference in (bytes(16), b"invalid"):
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, key) as handle:
            winreg.SetValueEx(handle, "Adapter", 0, winreg.REG_BINARY, preference)
        app = subprocess.Popen([str(Path(sys.argv[1]).resolve())])
        try:
            window = until(lambda: find(None, "MANTRA   /   Local listening preview " + version))
            button = until(lambda: child(window, None, "BUTTON", "Status"))
            post(window, 273, control_id(button), 0)
            popup = until(lambda: find("#32768", None))
            menu = until(lambda: send(popup, 0x1e1, 0, 0))
            assert labels(submenu(menu, 0))[0] == "Adapter unavailable — protected connections blocked"
            post(window, 0x1f, 0, 0)
            until(lambda: not find("#32768", None))
            verify_blocked_web(window, app.pid, offline=False)
            post(window, 16, 0, 0)
            assert app.wait(25) == 0
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as handle:
                assert winreg.QueryValueEx(handle, "Adapter")[0] == preference
        finally:
            if app.poll() is None:
                app.kill()
                app.wait()
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key, 0, winreg.KEY_SET_VALUE) as handle:
                winreg.DeleteValue(handle, "Adapter")

def request_adapter_and_wait_for_refusal(window):
    button = until(lambda: child(window, None, "BUTTON", "Status"))
    post(window, 273, control_id(button), 0)
    popup = until(lambda: find("#32768", None))
    menu = until(lambda: send(popup, 0x1e1, 0, 0))
    choices = submenu(submenu(menu, 0), 1)
    cmd = command(choices, next(i for i, label in enumerate(labels(choices)) if label.endswith("(up)")))
    post(window, 0x1f, 0, 0)
    until(lambda: not find("#32768", None))
    post(window, 273, cmd, 0)
    dialog = until(lambda: find("#32770", "ChickenShield"))
    return dialog

def main():
    os.environ["MANTRA_TEST_WEB_EVENTS"]="1"
    key = r"Software\MANTRA\ChickenShield"
    version = Path("releases/portable-version").read_text().strip()
    check_protected_entries(version,key)
    check_unavailable_adapter(version,key)
    # Open a real MANTRA WebView first. Attempting to enable the adapter
    # must close it, explain the restart, and leave the preference unapplied.
    app = subprocess.Popen([str(Path(sys.argv[1]).resolve())], stderr=sys.stderr)
    try:
        window = until(lambda: find(None, "MANTRA   /   Local listening preview " + version))
        post(window, 273, commands()["VISUALIZER"], 0)
        visual=until(lambda: find("MantraMilkdrop", None))
        # Creating the native frame precedes asynchronous WebView2 startup.
        # Wait for the actual browser child before exercising a normal close.
        until(lambda: child(visual, None, None, None))
        dialog=request_adapter_and_wait_for_refusal(window)
        assert not visible(visual)
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as handle:
                winreg.QueryValueEx(handle, "Adapter")
        except FileNotFoundError:
            pass
        else:
            raise AssertionError("Adapter applied during an unverified web session")
        assert post(dialog, 0x0010, 0, 0)  # WM_CLOSE, equivalent to closing the message box
        until(lambda: not is_window(dialog))
        until(lambda: not is_window(visual))
        post(window, 16, 0, 0)
        assert app.wait(25) == 0
    finally:
        if app.poll() is None:
            app.kill()
            app.wait()
    # A clean restart after a real browser session must allow the user to
    # select the adapter again. Only the player can retire a runtime ticket.
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key+r"\PendingWebRuntimes") as handle:
            assert winreg.QueryInfoKey(handle)[1] == 0, "WebView2 exit remains unverified after clean shutdown"
    except FileNotFoundError:
        pass
    check_protected_entries(version,key)
    print("Normal shutdown retired the prior WebView2 runtime ticket.",flush=True)

    # Losing the observing process leaves the prior web runtime unverified.
    with subprocess.Popen([str(Path(sys.argv[1]).resolve())], stderr=sys.stderr) as app:
        try:
            window=until(lambda: find(None,"MANTRA   /   Local listening preview "+version))
            post(window,273,commands()["VISUALIZER"],0)
            visual=until(lambda: find("MantraMilkdrop",None))
            until(lambda: child(visual,None,None,None))
        finally:
            app.kill()
            app.wait(10)
    with subprocess.Popen([str(Path(sys.argv[1]).resolve())], stderr=sys.stderr) as app:
        try:
            window=until(lambda: find(None,"MANTRA   /   Local listening preview "+version))
            dialog=request_adapter_and_wait_for_refusal(window)
            assert child(dialog,None,"Static","Windows has not confirmed that MANTRA’s web runtime finished. Close MANTRA and retry. If it was forcibly closed, restart Windows before enabling protection.")
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER,key) as handle:
                try:
                    winreg.QueryValueEx(handle,"Adapter")
                except FileNotFoundError:
                    pass
                else:
                    raise AssertionError("Adapter applied after loss of the runtime observer")
            post(dialog,16,0,0)
            until(lambda: not is_window(dialog))
            post(window,16,0,0)
            assert app.wait(10)==0
        finally:
            if app.poll() is None:app.kill()
    print("Force-closed host left protection unavailable on the next launch.",flush=True)


if __name__ == "__main__":
    main()
