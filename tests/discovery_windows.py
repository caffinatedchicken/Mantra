"""Exercise discovery controls across restarts in a disposable Windows test profile."""
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import subprocess
import sys
import winreg

sys.path.insert(0,str(Path(__file__).parent / "chickenshield"))
from status_ui import bind, commands, find, is_window, post, send, until

exe=Path(sys.argv[1]).resolve()
fixture=exe.parent / "Discovery fixture"
fixture.mkdir(exist_ok=True)
(fixture / "track.flac").write_bytes(Path("tests/mix-silence.flac").read_bytes())
with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Phase1\Albums") as roots:
    winreg.SetValueEx(roots,str(fixture),0,winreg.REG_SZ,str(fixture))
item=bind("GetDlgItem",w.HWND,w.HWND,c.c_int)
enabled=bind("IsWindowEnabled",w.BOOL,w.HWND)
title="MANTRA   /   Local listening preview "+Path("releases/portable-version").read_text().strip()
def label(hwnd):
    out=c.create_unicode_buffer(512)
    send(hwnd,13,len(out),c.addressof(out))
    return out.value
for restart in (False,True):
    app=subprocess.Popen([exe])
    try:
        main=until(lambda:find(None,title))
        post(main,273,commands()["ROULETTE"],0)
        roulette=until(lambda:find("#32770","Album Roulette"))
        until(lambda:enabled(item(roulette,2002)))
        assert enabled(item(roulette,2008))
        assert post(roulette,273,2008,0)
        discovery=until(lambda:find("#32770","Roulette discovery"))
        modes=item(discovery,5101)
        assert send(modes,0x146,0,0)==10
        assert send(modes,0x147,0,0)==(1 if restart else 0)
        if not restart:
            send(modes,0x14e,1,0)
            send(item(discovery,5130),0xf5,0,0)
        assert send(item(discovery,5130),0xf0,0,0)==1
        post(discovery,273,1,0)
        until(lambda:not is_window(discovery))
        until(lambda:"Never Played" in label(item(roulette,2010)))
        assert enabled(item(roulette,2005))
        send(roulette,273,2009,0)
        assert label(item(roulette,2009))==("Favourite" if restart else "Unfavourite")
        post(roulette,16,0,0);until(lambda:not is_window(roulette))
        post(main,16,0,0);assert app.wait(10)==0
    finally:
        if app.poll() is None:app.kill();app.wait()
print("PASS packaged discovery settings, history opt-in and favourite across restart")
