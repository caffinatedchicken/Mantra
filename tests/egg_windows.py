"""Packaged Windows vault regression. Run only on a fresh hosted CI worker."""
import ctypes as c
from ctypes import wintypes as w
import os
from pathlib import Path
import secrets
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).parent / "chickenshield"))
from status_ui import commands, until, send, post, find, bind, is_window

if os.environ.get("GITHUB_ACTIONS")!="true" or os.environ.get("RUNNER_ENVIRONMENT")!="github-hosted":
    raise RuntimeError("Requires a disposable GitHub-hosted desktop")

exe=Path(sys.argv[1]).resolve()
vault=Path(os.environ["LOCALAPPDATA"])/"MANTRA"/"egg-v1.dat"
assert not vault.exists()
title="MANTRA   /   Local listening preview "+Path("releases/portable-version").read_text().strip()
get_item=bind("GetDlgItem",w.HWND,w.HWND,c.c_int)
enabled=bind("IsWindowEnabled",w.BOOL,w.HWND)
def text_of(hwnd):
    out=c.create_unicode_buffer(512)
    send(hwnd,13,len(out),c.addressof(out))
    return out.value

def action(hwnd,button):
    assert enabled(get_item(hwnd,button)),button
    assert post(hwnd,273,button,0)

def enter(secret,policy=False):
    box=until(lambda:find("#32770","Egg Vault authentication"))
    edit=until(lambda:get_item(box,5302))
    assert send(edit,0xd2,0,0) # EM_GETPASSWORDCHAR
    buf=c.create_unicode_buffer(secret)
    assert send(edit,12,0,c.addressof(buf))
    if policy:send(get_item(box,5303),0xf5,0,0)
    action(box,1)
    until(lambda:not is_window(box) or find("#32770","Egg Vault authentication")!=box)

def status(word):
    until(lambda:word in text_of(get_item(panel,5201)))

def confirm():
    msg=until(lambda:find("#32770","Confirm Egg Vault action"))
    until(lambda:get_item(msg,6))
    post(msg,273,6,0)
    until(lambda:not is_window(msg))

class Credential(c.Structure):
    _fields_=[("flags",w.DWORD),("kind",w.DWORD),("target",w.LPWSTR),
              ("comment",w.LPWSTR),("written",w.FILETIME),("size",w.DWORD),
              ("blob",c.c_void_p),("persist",w.DWORD),("count",w.DWORD),
              ("attributes",c.c_void_p),("alias",w.LPWSTR),("user",w.LPWSTR)]
credapi=c.WinDLL("advapi32",use_last_error=True)
target="MANTRA/Last.fm/Discovery"
ptr=c.c_void_p()
assert not credapi.CredReadW(target,1,0,c.byref(ptr)) and c.get_last_error()==1168
master=secrets.token_hex(18)
legacy=secrets.token_hex(16)
replacement=secrets.token_hex(16)
blob=c.create_unicode_buffer(legacy)
cred=Credential(kind=1,target=target,size=64,blob=c.addressof(blob),persist=2)
assert credapi.CredWriteW(c.byref(cred),0)
try:
    for restart in (False,True):
        proc=subprocess.Popen([exe],stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        try:
            main=until(lambda:find(None,title))
            post(main,273,commands()["EGG_MENU"],0)
            panel=until(lambda:find("#32770","MANTRA Egg Vault"))
            status("Locked" if restart else "Set up")
            if not restart:
                action(panel,5202)
                enter(master)
                enter(master)
                status("Unlocked")
                action(panel,5214)
                confirm()
                until(lambda:"Verified" in text_of(get_item(panel,5221)))
                assert not enabled(get_item(panel,5210)) and not enabled(get_item(panel,5211))
                assert credapi.CredReadW(target,1,0,c.byref(ptr))
                credapi.CredFree(ptr)
                action(panel,5208)
                enter(replacement,policy=True)
                enter(master)
                until(lambda:enabled(get_item(panel,5210)))
                action(panel,5210)
                enter(master)
                until(lambda:find("#32770","Egg Vault - private view"))
                post(main,0x02b1,7,0) # WM_WTSSESSION_CHANGE / WTS_SESSION_LOCK
                status("Locked")
                assert not find("#32770","Egg Vault - private view")
            else:
                action(panel,5203)
                enter(master)
                status("Unlocked")
                until(lambda:enabled(get_item(panel,5211)))
                action(panel,5204)
                status("Locked")
            post(panel,16,0,0)
            until(lambda:not is_window(panel))
            post(main,16,0,0)
            stdout,stderr=proc.communicate(timeout=10)
            assert proc.returncode==0
            data=vault.read_bytes()+stdout+stderr
            for value in (legacy,master,replacement):
                assert value.encode() not in data and value.encode("utf-16le") not in data
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
finally:
    credapi.CredDeleteW(target,1,0)
print("PASS Windows DPAPI vault migration, access policies, session lock, restart and log hygiene")
