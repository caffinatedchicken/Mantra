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
                "-ac", "2", "-metadata", "artist=Fixture artist", "-metadata", "album=Fixture album", str(track)], check=True)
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
    # Read the actual client surface after a synchronous repaint. Hosted
    # Windows desktops do not consistently implement PrintWindow for children.
    dc = bind("GetDC", w.HDC, w.HWND)(face)
    assert dc
    try:
        assert bind("RedrawWindow", w.BOOL, w.HWND, c.c_void_p, w.HANDLE, w.UINT)(
            face, None, None, 0x101)  # RDW_INVALIDATE | RDW_UPDATENOW
        pixel = function("GetPixel", w.DWORD, w.HDC, c.c_int, c.c_int)
        width = rect.right - 17 - 64
        x = 64 + 21 * width // 48
        y = rect.bottom - 7
        bar, background = pixel(dc, x, y), pixel(dc, 63, y)
        assert 0xffffffff not in (bar, background), (rect.right, rect.bottom, bar, background)
        return bar != background
    finally:
        bind("ReleaseDC", c.c_int, w.HWND, w.HDC)(face, dc)

def check_quick_menus(window):
    from status_ui import count, command, is_window
    face = child(window, 0, "Static", "MANTRA")
    to_screen = bind("ClientToScreen", w.BOOL, w.HWND, c.POINTER(w.POINT))
    for y, expected in [(87, [1, 2, 3, 5]), (40, [6, 7, 11]), (64, [8, 10, 12])]:
        pt = w.POINT(140, y)
        assert to_screen(face, c.byref(pt))
        assert post(face, 0x7b, face, (pt.x & 0xffff) | ((pt.y & 0xffff) << 16))
        popup = until(lambda: find("#32768", None))
        try:
            menu = until(lambda: send(popup, 0x1e1, 0, 0))  # MN_GETHMENU
            assert [command(menu, i) for i in range(count(menu))] == expected
        finally:
            post(face, 0x1f, 0, 0)  # WM_CANCELMODE
        until(lambda: not is_window(popup))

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

def scene_text(h,control):
    buf=c.create_unicode_buffer(256)
    send(get_item(h,control),13,len(buf),c.addressof(buf))
    return buf.value

def open_scene(owner):
    post(owner,273,ids["SOUNDSCAPES"],0)
    h=until(lambda:find("#32770","MANTRA · Soundscapes"))
    until(lambda:scene_text(h,5702)=="At Anchor")
    return h

def start_scene(h):
    post(h,273,5701,0)
    def playing():
        label=scene_text(h,5705)
        if "unavailable" in label:raise AssertionError(label)
        return "Playing locally" in label
    until(playing)
    assert scene_text(h,5701)=="Stop"

def close_scene(h):
    post(h,16,0,0)
    until(lambda:not find("#32770","MANTRA · Soundscapes"))

def choose_mix(h,index):
    assert send(get_item(h,5702),0x14e,index,0)==index # CB_SETCURSEL
    send(h,273,5702|(1<<16),get_item(h,5702))

def check_scene(owner):
    h=open_scene(owner)
    assert scene_text(h,5734)=="200 Hz" and scene_text(h,5735)=="6.00 Hz"
    start_scene(h)
    slider=get_item(h,5715)
    send(slider,0x405,1,783)
    send(h,0x114,0,slider)
    assert scene_text(h,5735)=="7.83 Hz"
    name=c.create_unicode_buffer("Night sea")
    send(get_item(h,5702),12,0,c.addressof(name))
    send(h,273,5703,0)
    choose_mix(h,1)
    assert scene_text(h,5739)=="65%" and scene_text(h,5733)=="0%"
    send(h,273,5701,0)
    assert scene_text(h,5701)=="Start"
    close_scene(h)
    h=open_scene(owner)
    choose_mix(h,2)
    assert scene_text(h,5741)=="27%" and scene_text(h,5743)=="37%"
    timeline=get_item(h,5706)
    assert send(timeline,0x147,0,0)==1
    assert send(timeline,0x14e,2,0)==2
    send(h,273,5706|(1<<16),timeline)
    start_scene(h)
    until(lambda:"01:30" in scene_text(h,5705))
    until(lambda:"00:01" in scene_text(h,5705))
    send(h,273,5701,0)
    choose_mix(h,3)
    assert send(timeline,0x147,0,0)==0
    assert scene_text(h,5735)=="7.83 Hz"
    start_scene(h)
    verify(owner,"Shared",False)
    send(owner,273,ids["STOP"],0)
    assert "Playing locally" in scene_text(h,5705)
    play(owner)
    verify(owner,"Shared",False)
    close_scene(h)
    verify(owner,"Shared",False)
    print("PASS Soundscapes local preset, frequency edit, independent play, stop and close")

with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Phase1") as key:
    winreg.SetValueEx(key,"Playlist",0,winreg.REG_MULTI_SZ,[str(track)])
    winreg.SetValueEx(key,"ShowSignalPath",0,winreg.REG_DWORD,1)
with player() as first:
    scene=open_scene(first)
    start_scene(scene)
    close_scene(scene)
    play(first)
    verify(first,"Exclusive",False)
    until(lambda: spectrum_visible(first))
    send(first,273,ids["PLAY"],0)
    until(lambda: not spectrum_visible(first))
    send(first,273,ids["PLAY"],0)
    until(lambda: spectrum_visible(first))
    scene=open_scene(first)
    send(scene,273,5701,0)
    assert "Exclusive" in scene_text(scene,5705)
    close_scene(scene)
    check_quick_menus(first)
    verify(first,"Exclusive",False)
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
    check_scene(first)
    with player() as second:
        play(second)
        verify(second,"Shared",False)
        time.sleep(2)
        verify(first,"Shared",False)
        verify(second,"Shared",False)
    start_scene(open_scene(first)) # exit while both streams are active
print("PASS packaged Exclusive and Shared, EQ on/off, restart and simultaneous shared streams")
