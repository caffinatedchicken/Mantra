# SPDX-License-Identifier: GPL-3.0-or-later
"""Read only the open, unambiguous BAWK panel. Never send player commands."""
import ctypes as c
from ctypes import wintypes as w
import os
import re
from engine import Track, clean


def read_panel():
    if os.name!="nt":
        return None
    u=c.WinDLL("user32")
    def fn(name,result,*args):
        f=getattr(u,name)
        f.argtypes,f.restype=args,result
        return f
    find=fn("FindWindowExW",w.HWND,w.HWND,w.HWND,w.LPCWSTR,w.LPCWSTR)
    item=fn("GetDlgItem",w.HWND,w.HWND,c.c_int)
    send=fn("SendMessageTimeoutW",c.c_ssize_t,w.HWND,w.UINT,w.WPARAM,w.LPARAM,
            w.UINT,w.UINT,c.POINTER(c.c_size_t))
    name="MANTRA · BAWK FM lab"
    h=find(0,0,"#32770",name)
    if not h or find(0,h,"#32770",name):
        return None
    def text(idx):
        buf=c.create_unicode_buffer(180)
        size=c.c_size_t()
        child=item(h,idx)
        if not child or not send(child,13,len(buf),c.addressof(buf),2,60,c.byref(size)):
            raise ValueError("No panel")
        return buf.value
    try:
        cue=text(6505)
        if not re.fullmatch(r"[0-9]+-[0-9]+",cue):
            return None
        artist,title,album=text(6502),text(6503),text(6504)
        left=text(6506)
        if text(6505)!=cue or not re.fullmatch(r"[0-9]+ s",left):
            return None
        return Track(f"{h}-{cue}",clean(artist),clean(title),clean(album) if album else ""),int(left[:-2])
    except (OSError,ValueError):
        return None
