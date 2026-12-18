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
        'MANTRA-AMP-1\n"https://fixture.invalid" "tester" 1\n"album" "Fixture artist — Session" ""\n',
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

def seed_information():
    # A compilation and a second album exercise separate artist credits and
    # track changes. No provider, server or vault login is needed.
    root=exe.parent/"Metadata fixture"
    root.mkdir(exist_ok=True)
    playlist=[]
    for i in (1,2):
        folder=root/("Other - Wrong title (1973) [Japan First Press] [Vinyl 24-96]" if i==1
                     else "Fixture artist - Untagged album")
        folder.mkdir(exist_ok=True)
        track=folder/"song.flac"
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-nostdin","-loglevel","error","-y",
            "-f","lavfi","-i","sine=frequency=440:sample_rate=48000:duration=45","-ac","2",
            "-metadata",f"title=Tune {i}",*(["-metadata","album=Record 1"] if i==1 else []),
            "-metadata","artist=Fixture artist","-metadata","album_artist="+("Various" if i==1 else "Fixture artist"),
            "-metadata","track=1",str(track)],check=True)
        playlist.append(str(track))
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Phase1\Albums") as roots:
        winreg.SetValueEx(roots,str(root),0,winreg.REG_SZ,str(root))
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Phase1") as key:
        winreg.SetValueEx(key,"Playlist",0,winreg.REG_MULTI_SZ,playlist)

def check_information():
    from status_ui import child, count, command
    import struct
    ids=commands()
    face=child(main,0,"Static","MANTRA")
    assert face
    def open_info(y,action_id,title,advance=False):
        pt=w.POINT(140,y)
        assert bind("ClientToScreen",w.BOOL,w.HWND,c.POINTER(w.POINT))(face,c.byref(pt))
        assert post(face,0x7b,face,(pt.x & 0xffff) | ((pt.y & 0xffff)<<16))
        popup=until(lambda:find("#32768",None))
        menu=until(lambda:send(popup,0x1e1,0,0))
        assert command(menu,count(menu)-1)==action_id
        if advance:
            send(main,273,ids["NEXT"],0)
        # Dispatch the selected command to the owner without relying on keyboard
        # focus on the hosted desktop. The same popup snapshot must still be live.
        assert send(face,273,action_id,0)
        until(lambda:not is_window(popup))
        return until(lambda:find("#32770","MANTRA · "+title+" Information"))
    def field(h,i):
        return text_of(get_item(h,i))
    assert post(main,273,ids["PLAYLIST"] | (2<<16),0)
    # A running seek control confirms decoded audio before opening the menu.
    seek=until(lambda:child(main,0,"msctls_trackbar32","Playback position"))
    until(lambda:send(seek,0x400,0,0)>0)
    artist=open_info(40,11,"Artist")
    until(lambda:"edition" in field(artist,5404))
    assert field(artist,5401)=="Fixture artist" and "Tune 1" in field(artist,5402)
    editions=send(get_item(artist,5403),0x18b,0,0)
    assert editions==2,editions # local plus cached Ampache
    album=open_info(64,12,"Album",advance=True)
    until(lambda:"48 kHz" in field(album,5408))
    assert field(album,5401)=="Record 1" and "Various" in field(album,5402)
    assert "Unknown" in field(album,5406) and "Unknown" in field(album,5407)
    hints=field(album,5409)
    assert all(value in hints for value in ("1973","Japan","First press","Vinyl","24-bit / 96 kHz")),hints
    assert "Wrong title" not in hints and "96 kHz" not in field(album,5408)
    assert send(get_item(album,5403),0x18b,0,0)==1
    # Apply a saved custom Skin Forge palette while both windows are open.
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Appearance",0,winreg.KEY_READ|winreg.KEY_WRITE) as key:
        winreg.SetValueEx(key,"FavoriteFace",0,winreg.REG_BINARY,struct.pack("<4I",1,103,170,270))
        send(main,273,908,0) # SKIN_RESTORE
        assert winreg.QueryValueEx(key,"Current")[0]==struct.pack("<3I",103,170,270)
    prop=bind("GetPropW",w.HANDLE,w.HWND,w.LPCWSTR)
    assert all(prop(h,"MantraThemedDialog") for h in (artist,album))
    before=send(seek,0x400,0,0)
    until(lambda:send(seek,0x400,0,0)>before)
    assert "Tune 1" in field(artist,5402) and field(album,5401)=="Record 1"
    # Track 2 has no album tag. Open via its title and check for stale hints.
    assert open_info(87,12,"Album")==album
    until(lambda:field(album,5401)=="Untagged album (folder)")
    assert not field(album,5409) and "Fixture artist" in field(album,5402)
    assert not find("#32770","Egg Vault authentication")
    for h in (artist,album):
        post(h,16,0,0)
        until(lambda:not is_window(h))
    send(main,273,ids["STOP"],0)
    post(main,273,ids["EGG_MENU"],0)
    return until(lambda:find("#32770","MANTRA Egg Vault"))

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
        if restart:seed_information()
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
                panel=check_information()
                status("Locked")
                print("PASS local artist and album windows, locked vault, custom palette and pinned playback")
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
