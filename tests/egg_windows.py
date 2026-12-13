"""Packaged Windows vault regression. Run only on a fresh hosted CI worker."""
import ctypes as c
from ctypes import wintypes as w
import hashlib
import imageio_ffmpeg
import winreg
import os
from pathlib import Path
import secrets
import subprocess
import time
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
has_format=bind("IsClipboardFormatAvailable",w.BOOL,w.UINT)
sequence=bind("GetClipboardSequenceNumber",w.DWORD)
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

def seed_playback():
    # A disposable Ampache catalogue and three cache hits. Each nav_stream
    # must pass Egg Vault authorization even when no server is available.
    source="{00000000-0000-0000-0000-000000000055}"
    catalogs=vault.parent/"Navidrome"
    cache=vault.parent/"MANTRA-AudioCache-v1"
    for folder in (catalogs,cache):
        folder.mkdir(parents=True,exist_ok=True)
    (catalogs/(source+".catalog")).write_text(
        'MANTRA-AMP-1\n"https://fixture.invalid" "tester" 1\n"album" "Session" ""\n',
        encoding="utf-8",newline="\n")
    tone=exe.parent/"session.flac"
    subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-nostdin","-loglevel","error",
        "-f","lavfi","-i","sine=frequency=440:sample_rate=48000:duration=2",
        "-ac","2","-y",str(tone)],check=True)
    audio=tone.read_bytes()
    playlist=[]
    for song in ("one","two","three"):
        digest=hashlib.sha256((source+"/"+song).encode()).hexdigest()
        (cache/f"{digest}-{digest}.flac").write_bytes(audio)
        playlist.append(f"nav://{source}/{song.encode().hex()}\\{song}.flac")
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Phase1") as key:
        winreg.SetValueEx(key,"Playlist",0,winreg.REG_MULTI_SZ,playlist)

def check_playback():
    assert send(get_item(panel,5212),0x14e,1,0)==1 # first server after Last.fm
    action(panel,5213)
    enter(server_secret)
    until(lambda:send(get_item(panel,5206),0x18b,0,0)==2) # LB_GETCOUNT
    post(panel,16,0,0)
    until(lambda:not is_window(panel))
    # The default listening layout detaches the playlist into its own host.
    host=find("MantraPanel","MANTRA · Playlist") or main
    queue=get_item(host,commands()["PLAYLIST"])
    assert queue, "Playlist control missing"
    count=send(queue,0x18b,0,0)
    assert count==3, ("Unexpected playlist size",count)
    post(main,273,commands()["PLAYLIST"] | (2<<16),0)
    for index in (1,2):
        until(lambda:send(queue,0x188,0,0)==index) # LB_GETCURSEL after automatic advance
        assert not find("#32770","Egg Vault authentication")
    post(main,273,commands()["STOP"],0)
    post(main,273,commands()["EGG_MENU"],0)
    return until(lambda:find("#32770","MANTRA Egg Vault"))

def check_clipboard():
    seconds=get_item(panel,5216)
    buf=c.create_unicode_buffer("3")
    assert send(seconds,12,0,c.addressof(buf))
    action(panel,5217)
    until(lambda:"Use Only is the default" in text_of(get_item(panel,5221)))
    assert text_of(seconds)=="3"
    # A running session never authorizes a copy on its own.
    before=sequence()
    action(panel,5211)
    enter(secrets.token_hex(18))
    until(lambda:"Reauthentication failed" in text_of(get_item(panel,5221)))
    assert sequence()==before
    status("Unlocked")
    for replace in (False,True):
        before=sequence()
        action(panel,5211)
        enter(master)
        until(lambda:sequence()!=before and "Copied temporarily" in text_of(get_item(panel,5221)))
        assert has_format(13) # CF_UNICODETEXT. Never print clipboard contents.
        if replace:
            previous=sequence()
            send(seconds,0xb1,0,-1) # EM_SETSEL
            send(seconds,0x301,0,0) # WM_COPY unrelated non-secret text
            changed=sequence()
            assert changed!=previous
            time.sleep(4)
            assert sequence()==changed and has_format(13)
        else:
            until(lambda:not has_format(13))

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
seed_playback()
server_secret=secrets.token_hex(16)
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
                until(lambda:text_of(get_item(panel,5215))=="0")
                minutes=get_item(panel,5215)
                for value in ("10","","0"):
                    buf=c.create_unicode_buffer(value)
                    assert send(minutes,12,0,c.addressof(buf))
                    send(panel,273,5217,0)
                    if value:
                        assert text_of(minutes)==value and "Use Only is the default" in text_of(get_item(panel,5221))
                    else:
                        assert "Use 0 for no timer" in text_of(get_item(panel,5221))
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
                check_clipboard()
                action(panel,5210)
                enter(master)
                viewer=until(lambda:find("#32770","Egg Vault - private view"))
                until(lambda:not is_window(viewer))
                action(panel,5210)
                enter(master)
                until(lambda:find("#32770","Egg Vault - private view"))
                post(main,0x02b1,7,0) # WM_WTSSESSION_CHANGE / WTS_SESSION_LOCK
                status("Locked")
                assert not find("#32770","Egg Vault - private view")
                action(panel,5203)
                enter(master)
                status("Unlocked")
                until(lambda:text_of(get_item(panel,5215))=="0")
                panel=check_playback()
                status("Unlocked")
                # Quit with an open session and a clipboard copy still owned.
                action(panel,5211)
                enter(master)
                until(lambda:"Copied temporarily" in text_of(get_item(panel,5221)))
            else:
                action(panel,5203)
                enter(master)
                status("Unlocked")
                until(lambda:enabled(get_item(panel,5211)))
                assert text_of(get_item(panel,5215))=="0" and text_of(get_item(panel,5216))=="3"
                action(panel,5211)
                enter(master)
                until(lambda:"Copied temporarily" in text_of(get_item(panel,5221)))
                action(panel,5204)
                status("Locked")
                assert not has_format(13)
                assert not enabled(get_item(panel,5211))
            post(panel,16,0,0)
            until(lambda:not is_window(panel))
            post(main,16,0,0)
            stdout,stderr=proc.communicate(timeout=10)
            assert proc.returncode==0
            assert not has_format(13)
            data=vault.read_bytes()+stdout+stderr
            for value in (legacy,master,replacement,server_secret):
                assert value.encode() not in data and value.encode("utf-16le") not in data
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
finally:
    credapi.CredDeleteW(target,1,0)
print("PASS Windows DPAPI vault migration, access policies, timed reveal and clipboard, cached Ampache playback, manual and Windows lock, shutdown, restart and log hygiene")
