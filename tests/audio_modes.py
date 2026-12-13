"""Exercise both WASAPI modes and a second independent shared client in the packaged player."""
import contextlib
import ctypes as c
from ctypes import wintypes as w
import re
import subprocess
import sys
import time
import winreg
import imageio_ffmpeg
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent / "chickenshield"))
from status_ui import commands, until, send, post, find, bind, child

exe = Path(sys.argv[1]).resolve()
track = exe.parent / "mode-test.flac"
subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(), "-nostdin", "-loglevel", "error", "-y",
                "-f", "lavfi", "-i", "sine=frequency=1000:sample_rate=48000:duration=45",
                "-ac", "2", str(track)], check=True)
ids = commands()
title = "MANTRA   /   Local listening preview " + re.search(r'MANTRA_BUILD L"([\d.]+)"', Path("src/main.c").read_text(encoding="utf-8"))[1]
get_pid = bind("GetWindowThreadProcessId", w.DWORD, w.HWND, c.POINTER(w.DWORD))
callback_type = c.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
enum_children = bind("EnumChildWindows",w.BOOL,w.HWND,callback_type,w.LPARAM)
get_item = bind("GetDlgItem",w.HWND,w.HWND,c.c_int)
@contextlib.contextmanager
def player():
    p = subprocess.Popen([exe])
    window = None
    def owned():
        handle = 0
        while handle := child(0,handle,None,title):
            pid = w.DWORD()
            get_pid(handle,c.byref(pid))
            if pid.value == p.pid:
                return handle
    try:
        window = until(owned)
        yield window
    finally:
        if window:
            post(window,16,0,0)
        try:
            p.wait(6)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()

def verify(window, mode, enabled):
    texts=[]
    @callback_type
    def collect(handle, _):
        size = send(handle,14,0,0)
        if 0 < size < 2000:
            buf = c.create_unicode_buffer(size+1)
            send(handle,13,size+1,c.addressof(buf))
            texts.append(buf.value)
        return True
    def current():
        texts.clear()
        enum_children(window,collect,0)
        return any("WASAPI "+mode in t and ("EQ on" in t)==enabled and "Signal Path" in t for t in texts)
    try:
        until(current)
    except RuntimeError as err:
        raise AssertionError((mode,enabled,texts)) from err

def play(window):
    post(window,273,ids["PLAYLIST"] | (2<<16),0)

def spectrum_visible(window):
    # The 1 kHz fixture is in band 10 at the preview feed's 44.1 kHz rate.
    # Sample its bottom row, away from glyphs, and compare with the LCD margin.
    face = child(window, 0, "Static", "MANTRA")
    assert face
    rect = w.RECT()
    assert bind("GetClientRect", w.BOOL, w.HWND, c.POINTER(w.RECT))(face, c.byref(rect))
    assert rect.bottom >= 70
    gdi = c.WinDLL("gdi32")
    def function(name, result, *args):
        fn = getattr(gdi, name)
        fn.restype, fn.argtypes = result, args
        return fn
    screen = bind("GetDC", w.HDC, w.HWND)(face)
    assert screen
    dc = function("CreateCompatibleDC", w.HDC, w.HDC)(screen)
    bitmap = function("CreateCompatibleBitmap", w.HANDLE, w.HDC, c.c_int, c.c_int)(screen, rect.right, rect.bottom)
    select = function("SelectObject", w.HANDLE, w.HDC, w.HANDLE)
    previous = select(dc, bitmap)
    try:
        assert previous and bind("PrintWindow", w.BOOL, w.HWND, w.HDC, w.UINT)(face, dc, 1)
        pixel = function("GetPixel", w.DWORD, w.HDC, c.c_int, c.c_int)
        width = rect.right - 17 - 64
        x = 64 + 21 * width // 48
        y = rect.bottom - 7
        bar, background = pixel(dc, x, y), pixel(dc, 63, y)
        assert 0xffffffff not in (bar, background)
        return bar != background
    finally:
        select(dc, previous)
        function("DeleteObject", w.BOOL, w.HANDLE)(bitmap)
        function("DeleteDC", w.BOOL, w.HDC)(dc)
        bind("ReleaseDC", c.c_int, w.HWND, w.HDC)(face, screen)

def change_eq(window, save=False):
    post(window,273,ids["OPEN_EQ"],0)
    dlg = until(lambda: find("#32770","MANTRA Equalizer"))
    combo = get_item(dlg,4902)
    send(combo,0x14e,1,0) # Bass lift
    send(dlg,273,4902|(1<<16),combo)
    send(get_item(dlg,4901),0xf5,0,0)
    if save:
        assert send(combo,0x146,0,0) >= 26
        for _ in range(2):
            send(dlg,273,4950,0)
        slider = get_item(dlg,4911)
        send(slider,0x203,0,0)  # double-click the 31 Hz control
        assert send(slider,0x400,0,0) == 0
        marker = c.create_unicode_buffer(80)
        send(get_item(dlg,4951),13,len(marker),c.addressof(marker))
        assert "Modified" in marker.value
        preset = c.create_unicode_buffer("Evening")
        send(combo,12,0,c.addressof(preset))
        send(dlg,273,4903,0)
        send(dlg,273,4904,0)
        row = send(combo,0x158,-1,c.addressof(preset))
        assert row >= 4
        send(combo,0x14e,row,0)
        send(dlg,273,4902|(1<<16),combo)
        assert c.c_int(send(get_item(dlg,4910),0x400,0,0)).value == -5
    send(dlg,273,1,0)

with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Phase1") as key:
    winreg.SetValueEx(key,"Playlist",0,winreg.REG_MULTI_SZ,[str(track)])
    winreg.SetValueEx(key,"ShowSignalPath",0,winreg.REG_DWORD,1)
with player() as first:
    play(first)
    verify(first,"Exclusive",False)
    until(lambda: spectrum_visible(first))
    send(first,273,ids["PLAY"],0)
    until(lambda: not spectrum_visible(first))
    send(first,273,ids["PLAY"],0)
    until(lambda: spectrum_visible(first))
    change_eq(first,save=True)
    verify(first,"Exclusive",True)
    post(first,273,ids["MODE_SHARED"],0)
    play(first)
    verify(first,"Shared",True)
    until(lambda: spectrum_visible(first))
    send(first,273,ids["AMBIENT_OFF"],0)
    until(lambda: not spectrum_visible(first))
    send(first,273,ids["AMBIENT_VIVID"],0)
    until(lambda: spectrum_visible(first))
    change_eq(first)
    verify(first,"Shared",False)
    with player() as second:
        play(second)
        verify(second,"Shared",False)
        time.sleep(2)
        verify(first,"Shared",False)
        verify(second,"Shared",False)
print("PASS packaged Exclusive and Shared, EQ on/off, restart and simultaneous shared streams")
