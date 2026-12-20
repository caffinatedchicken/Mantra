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
from status_ui import commands, until, send, post, find, bind, is_window, child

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
        cached_track=cache/f"{digest}-{digest}.flac"
        cached_track.write_bytes(audio)
        if song=="one":first=cached_track
        playlist.append(f"nav://{source}/{song.encode().hex()}\\{song}.flac")
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Phase1") as key:
        winreg.SetValueEx(key,"Playlist",0,winreg.REG_MULTI_SZ,playlist)
    return first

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

def check_archive(artist,album):
    # Force the protected local-path picker with a nonexistent adapter on the
    # disposable runner. No server, working VPN or unlocked vault is needed.
    root=vault.parent/"MetadataForge"
    music=exe.parent/"Metadata fixture"
    def snapshot():
        return {p.relative_to(music):(p.stat().st_mtime_ns,hashlib.sha256(p.read_bytes()).digest())
                for p in music.rglob("*") if p.is_file()}
    before=snapshot()
    biography=exe.parent/"fixture.txt"
    biography.write_text("Test biography ÆØÅ",encoding="utf-8")
    picture=exe.parent/"fixture.jpg"
    subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-nostdin","-loglevel","error","-y",
        "-f","lavfi","-i","color=blue:size=64x64","-frames:v","1",str(picture)],check=True)
    def import_file(h,path,jpg=False,replace=False):
        button=5423 if jpg else 5422
        until(lambda:enabled(get_item(h,button)))
        action(h,button)
        box=until(lambda:find("#32770","Import local JPEG" if jpg else "Import local UTF-8 text"))
        edit=until(lambda:get_item(box,2881))
        value=c.create_unicode_buffer(str(path))
        assert send(edit,12,0,c.addressof(value))
        action(box,1)
        until(lambda:not is_window(box))
        if replace:
            confirm_box=until(lambda:find("#32770","The Archive"))
            action(confirm_box,6)
            until(lambda:not is_window(confirm_box))
        until(lambda:enabled(get_item(h,button)))
    def lookup(h,credit,title=None):
        until(lambda:enabled(get_item(h,5430)))
        action(h,5430)
        box=until(lambda:find("#32770","MANTRA · Fetch Metadata"))
        until(lambda:get_item(box,5442) and "optional" in text_of(get_item(box,5442)))
        assert text_of(get_item(box,5432))==credit
        assert text_of(get_item(box,5433))==(title or "")
        assert not any(enabled(get_item(box,i)) for i in (5439,5440,5441))
        value=c.create_unicode_buffer(r"D:\Private\not-public")
        assert send(get_item(box,5432),12,0,c.addressof(value))
        action(box,5434)
        until(lambda:"public names" in text_of(get_item(box,5442)))
        value=c.create_unicode_buffer(credit)
        assert send(get_item(box,5432),12,0,c.addressof(value))
        action(box,5434 if title else 5435)
        until(lambda:"Could not reach" in text_of(get_item(box,5442)))
        assert not any(enabled(get_item(box,i)) for i in (5439,5440,5441))
        post(box,16,0,0)
        until(lambda:not is_window(box))
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\ChickenShield",0,winreg.KEY_READ|winreg.KEY_WRITE) as key:
        try:old=winreg.QueryValueEx(key,"Adapter")
        except FileNotFoundError:old=None
        winreg.SetValueEx(key,"Adapter",0,winreg.REG_BINARY,bytes(range(16)))
        try:
            import_file(artist,biography)
            assert text_of(get_item(artist,5421))=="Test biography ÆØÅ"
            import_file(album,picture,True)
            assert text_of(get_item(album,5425))=="Saved offline"
            assert not text_of(get_item(album,5421))
            bad=exe.parent/"invalid.jpg"
            bad.write_bytes(b"not an image")
            import_file(album,bad,True,True)
            assert "valid local JPEG" in text_of(get_item(album,5425))
            lookup(artist,"Fixture artist")
            lookup(album,"Various","Record 1")
            assert text_of(get_item(artist,5421))=="Test biography ÆØÅ"
            print("PASS opt-in search, private input rejection, failed adapter, pinned album artist and preserved copies")
        finally:
            if old:winreg.SetValueEx(key,"Adapter",0,old[1],old[0])
            else:winreg.DeleteValue(key,"Adapter")
    assert [p.read_bytes() for p in root.glob("Artists/*/biography.txt")]==[biography.read_bytes()]
    assert [p.read_bytes() for p in root.glob("Albums/*/cover.jpg")]==[picture.read_bytes()]
    assert snapshot()==before and not list(root.rglob("*.tmp"))
    print("PASS offline archive text, JPEG, protected import, rejected replacement and unchanged library")

def check_front_cover(album,artist):
    # Exercise the actual Windows HTTPS client, image decoder and Save JPG.
    from brainz_package import local_service, Service, urlsplit, parse_qs
    release="01234567-4321-4321-abcd-123456789abc"
    missing="98765432-4321-4321-abcd-123456789abc"
    file=f"mbid-{release}/mbid-{release}-23456_thumb500.jpg"
    mb,caa,archive,node="musicbrainz.org","coverartarchive.org","archive.org","dn710007.ca.archive.org"
    wiki,commons,upload="en.wikipedia.org","commons.wikimedia.org","upload.wikimedia.org"
    thumb="/wikipedia/commons/thumb/a/a1/Test_Band.jpg/500px-Test_Band.jpg"
    tags="?utm_source=commons.wikimedia.org&utm_campaign=imageinfo"
    data,images="www.wikidata.org","thumb.wikimedia.org"
    band="12345678-4321-4321-abcd-123456789abc"
    photo="Test Band - Live 2024 11.jpg"
    slug=photo.replace(" ","_")
    live=f"/wikipedia/commons/thumb/2/2f/{slug}/500px-{slug}"
    jpg=(exe.parent/"fixture.jpg").read_bytes()
    seen=[]
    class Artwork(Service):
        def do_GET(self):
            host=self.headers["Host"].split(":")[0]
            target=urlsplit(self.path)
            seen.append(host)
            if host==wiki and target.path=="/w/api.php":
                assert parse_qs(target.query)["pilicense"]==["free"]
                return self.json({"query":{"pages":[{"title":"Test","lastrevid":10,"extract":"Introduction.",
                                                       "pageimage":"Test_Band.jpg"}]}})
            if host==mb and target.path=="/ws/2/artist/":
                return self.json({"artists":[{"name":"Fixture artist","id":band}]})
            if host==mb and target.path=="/ws/2/artist/"+band:
                assert parse_qs(target.query)["inc"]==["url-rels"]
                return self.json({"relations":[{"type":"wikidata","url":{"resource":"https://www.wikidata.org/wiki/Q123"}}]})
            if host==data and target.path=="/w/api.php":
                assert parse_qs(target.query)["entity"]==["Q123"]
                snak={"datatype":"commonsMedia","datavalue":{"value":photo}}
                return self.json({"claims":{"P18":[{"rank":"normal","mainsnak":snak}]}})
            if host==commons and target.path=="/w/api.php":
                titles=parse_qs(target.query)["titles"]
                assert titles in (["File:Test_Band.jpg"],["File:"+photo])
                meta={"Artist":{"value":"<b>Fixture photographer</b>"},"LicenseShortName":{"value":"CC BY 4.0"},
                      "LicenseUrl":{"value":"https://creativecommons.org/licenses/by/4.0/"}}
                info={"mime":"image/jpeg","thumburl":"https://"+upload+thumb+tags,"extmetadata":meta}
                if titles==["File:"+photo]:
                    info["thumburl"]="https://"+images+live+tags+"&utm_content=thumbnail"
                    meta["LicenseShortName"]["value"]="CC BY-SA 4.0"
                    meta["LicenseUrl"]["value"]="https://creativecommons.org/licenses/by-sa/4.0"
                return self.json({"query":{"pages":[{"imageinfo":[info]}]}})
            if host==mb and target.path=="/ws/2/release/":
                assert parse_qs(target.query)["query"]==['release:"Fixture record" AND artist:"Fixture artist"']
                return self.json({"releases":[{"id":missing,"title":"Missing"},{"id":release,"title":"Full"}]})
            if host==caa and target.path==f"/release/{missing}/front-500":
                return self.send_error(404)
            if host==caa and target.path==f"/release/{release}/front-500":
                self.send_response(307)
                self.send_header("Location",f"https://{archive}/download/{file}")
            elif host==archive and target.path=="/download/"+file:
                self.send_response(302)
                self.send_header("Location",f"https://{node}/0/items/{file}")
            elif (host==node and target.path=="/0/items/"+file) or (host==upload and self.path==thumb) or (host==images and self.path==live):
                self.send_response(200)
                self.send_header("Content-Type","image/jpeg")
                self.send_header("Content-Length",str(len(jpg)))
                self.end_headers()
                self.wfile.write(jpg)
                return
            else:
                return self.send_error(400)
            self.send_header("Content-Length","0")
            self.end_headers()
    with local_service((mb,caa,archive,node,wiki,commons,upload,data,images),Artwork):
        action(album,5430)
        box=until(lambda:find("#32770","MANTRA · Fetch Metadata"))
        def message():
            return text_of(get_item(box,5442))
        until(lambda:"optional" in message())
        assert not text_of(get_item(box,5433)) # no folder names in external requests
        value=c.create_unicode_buffer("Fixture record")
        assert send(get_item(box,5433),12,0,c.addressof(value))
        action(box,5434)
        rows=get_item(box,5436)
        until(lambda:send(rows,0x18b,0,0)==2)
        assert not enabled(get_item(box,5440)) and seen==[mb]
        toggle=get_item(box,5443)
        assert not send(toggle,0xf0,0,0)
        for i in (0,1):
            if i:
                send(toggle,0xf1,1,0) # next selection should fetch automatically
            assert send(rows,0x186,i,0)==i
            send(box,273,5436|(1<<16),rows)
            if not i:
                assert not enabled(get_item(box,5441)) and seen==[mb]
                assert enabled(get_item(box,5440))
                send(box,273,5440,0)
            until(lambda:enabled(get_item(box,5440)))
            if not i:
                assert "404" in message() and not enabled(get_item(box,5441)),message()
        assert seen==[mb,caa,caa,archive,node],(seen,message())
        assert enabled(get_item(box,5441)),message()
        action(box,5441)
        confirm_box=until(lambda:find("#32770","Save cover"))
        action(confirm_box,6)
        until(lambda:"Saved in The Archive" in message())
        post(box,16,0,0)
        until(lambda:not is_window(box))
        until(lambda:text_of(get_item(album,5425))=="Saved offline")
        assert [p.read_bytes() for p in (vault.parent/"MetadataForge").glob("Albums/*/cover.jpg")]==[jpg,jpg]
        print("PASS front cover lookup, missing edition, HTTPS handoffs, JPEG preview and archived bytes")

        action(artist,5430)
        box=until(lambda:find("#32770","MANTRA · Fetch Metadata"))
        until(lambda:"optional" in message())
        toggle=get_item(box,5443)
        assert not send(toggle,0xf0,0,0)
        action(box,5435)
        rows=get_item(box,5436)
        until(lambda:send(rows,0x18b,0,0)==1)
        assert send(rows,0x186,0,0)==0
        send(box,273,5436|(1<<16),rows)
        assert seen[-1]==wiki and enabled(get_item(box,5440))
        send(toggle,0xf1,1,0)
        send(box,273,5443,toggle)
        until(lambda:enabled(get_item(box,5440)))
        assert enabled(get_item(box,5441)),message()
        assert seen[-3:]==[wiki,commons,upload]
        assert "Fixture photographer" in text_of(get_item(box,5437))
        assert not list((vault.parent/"MetadataForge").rglob("artist.jpg"))
        # Select a MusicBrainz artist manually after the Wikipedia preview.
        send(toggle,0xf1,0,0)
        send(box,273,5434,0)
        until(lambda:enabled(get_item(box,5434)))
        assert seen[-1]==mb and not enabled(get_item(box,5441))
        assert send(rows,0x186,0,0)==0
        send(box,273,5436|(1<<16),rows)
        assert enabled(get_item(box,5440)) and not enabled(get_item(box,5441))
        send(box,273,5440,0)
        until(lambda:enabled(get_item(box,5440)))
        assert enabled(get_item(box,5441)),message()
        assert seen[-5:]==[mb,mb,data,commons,images],seen
        assert "CC BY-SA 4.0" in text_of(get_item(box,5437))
        print("PASS manual MusicBrainz artist photo via Wikidata and thumb.wikimedia.org without tracking parameters")
        action(box,5441)
        confirm_box=until(lambda:find("#32770","Save photo"))
        action(confirm_box,6)
        until(lambda:"Saved in The Archive" in message())
        post(box,16,0,0)
        until(lambda:not is_window(box))
        until(lambda:"Fixture photographer" in text_of(get_item(artist,5421)))
        print("PASS opt-in selected preview, Commons artist photo, saved attribution and separate biography")

def check_protected_lyrics(advance):
    import threading
    resume=threading.Event()
    from brainz_package import local_service, Service, urlsplit, parse_qs
    from gateway import Proxy, listener, tunnels
    requests=[]
    class LyricsProxy(Proxy):
        target="lrclib.net:443"
    class Lyrics(Service):
        def do_GET(self):
            target=urlsplit(self.path)
            requests.append((self.headers["Host"],target.path,parse_qs(target.query)))
            if any(k in self.headers for k in ("Cookie","Authorization","Proxy-Authorization")):
                return self.send_error(403)
            if len(requests)==2:
                return self.json({"plainLyrics":"\n".join(f"Row {i}" for i in range(45))})
            if len(requests)>2:resume.wait(8)
            self.json({"syncedLyrics":"[00:00.00]First\n[00:05.67]Second"})

    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\ChickenShield",0,winreg.KEY_READ|winreg.KEY_WRITE) as key:
        try:old=winreg.QueryValueEx(key,"Adapter")
        except FileNotFoundError:old=None
        winreg.SetValueEx(key,"Adapter",0,winreg.REG_SZ,"CLUCKIFY-v1")
        try:
            with local_service(["lrclib.net"],Lyrics), listener(3687,LyricsProxy):
                post(main,273,commands()["LYRICS"],0)
                view=until(lambda:find("MantraProtectedLyrics",None))
                until(lambda:enabled(get_item(view,5601)))
                action(view,5602)
                until(lambda:text_of(get_item(view,5602))=="Use album")
                assert not enabled(get_item(view,5603))
                action(view,5602)
                until(lambda:enabled(get_item(view,5603)))
                def confirm(answer):
                    action(view,5601)
                    prompt=until(lambda:find("#32770","Send to LRCLIB?"))
                    until(lambda:get_item(prompt,answer))
                    action(prompt,answer)
                    until(lambda:not is_window(prompt))
                confirm(7)
                assert not tunnels and not requests
                confirm(6)
                until(lambda:" · Synced" in text_of(view))
                assert tunnels==["lrclib.net:443"],tunnels
                assert requests==[("lrclib.net","/api/get",{"artist_name":["Fixture artist"],
                    "track_name":["Tune 1"],"album_name":["Record 1"],"duration":["45"]})],requests
                # A stale protected window must never retry on the system route.
                winreg.DeleteValue(key,"Adapter")
                try:
                    confirm(6)
                    until(lambda:" · Synced" not in text_of(view))
                    assert not find("#32770","Egg Vault authentication")
                    assert len(tunnels)==len(requests)==1
                finally:
                    winreg.SetValueEx(key,"Adapter",0,winreg.REG_SZ,"CLUCKIFY-v1")
                # Plain text advances on the player clock. Adjust it while
                # paused without a second request or a change to playback.
                confirm(6)
                until(lambda:"Estimated " in text_of(view))
                def row():
                    return int(text_of(view).split("Estimated ")[1].split("/")[0])
                first=row()
                until(lambda:row()>first)
                send(main,273,commands()["PLAY"],0)
                try:
                    time.sleep(.35)
                    current=row()
                    send(view,0x100,0x28,0) # VK_DOWN
                    assert row()==current+1
                    time.sleep(1.1)
                    assert row()==current+1
                    send(view,0x100,0x26,0) # VK_UP
                    assert row()==current and len(tunnels)==len(requests)==2
                finally:
                    send(main,273,commands()["PLAY"],0)
                print("PASS protected estimated reading bar, playback clock, pause and correction")
                # Hold the reply while the playlist advances. Its result must
                # never be displayed on the next song or trigger another GET.
                confirm(6)
                until(lambda:len(requests)==3 and "Looking up" in text_of(view))
                try:
                    album=advance()
                    until(lambda:"Looking up" not in text_of(view))
                finally:
                    resume.set()
                until(lambda:enabled(get_item(view,5601)))
                assert "Synced" not in text_of(view) and "Estimated" not in text_of(view)
                assert len(tunnels)==len(requests)==3
                post(view,16,0,0)
                until(lambda:not is_window(view))
                print("PASS protected Lyrics, consent, hostname CONNECT, tag privacy, route and track changes")
                return album
        finally:
            if old:winreg.SetValueEx(key,"Adapter",0,old[1],old[0])
            else:winreg.DeleteValue(key,"Adapter")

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
    album=check_protected_lyrics(lambda:open_info(64,12,"Album",advance=True))
    until(lambda:"48 kHz" in field(album,5408))
    assert field(album,5401)=="Record 1" and "Various" in field(album,5402)
    assert "Unknown" in field(album,5406) and "Unknown" in field(album,5407)
    hints=field(album,5409)
    assert all(value in hints for value in ("1973","Japan","First press","Vinyl","24-bit / 96 kHz")),hints
    assert "Wrong title" not in hints and "96 kHz" not in field(album,5408)
    assert send(get_item(album,5403),0x18b,0,0)==1
    check_archive(artist,album)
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
    until(lambda:field(album,5425)=="Local copies only")
    check_front_cover(album,artist)
    post(artist,16,0,0)
    until(lambda:not is_window(artist))
    artist=open_info(40,11,"Artist")
    until(lambda:"Fixture photographer" in field(artist,5421))
    assert field(artist,5421).startswith("Test biography ÆØÅ") and "CC BY-SA 4.0" in field(artist,5421)
    action(artist,5424)
    clear=until(lambda:find("#32770","Clear offline copies"))
    action(clear,6)
    until(lambda:field(artist,5425)=="Local copies only")
    assert not list((vault.parent/"MetadataForge").rglob("artist.jpg"))
    assert not field(artist,5421) and not list((vault.parent/"MetadataForge").rglob("biography.txt"))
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
    def play_first():
        assert send(queue,0x186,0,0)==0  # LB_SETCURSEL
        post(main,273,commands()["PLAYLIST"] | (2<<16),0)
    def play_cached():
        play_first()
        for index in (1,2):
            until(lambda:send(queue,0x188,0,0)==index)
            assert not find("#32770","Egg Vault authentication")
        send(main,273,commands()["STOP"],0)
    play_cached()
    # No listener on this disposable runner. Replay the same authorised
    # tracks, then remove only our first synthetic cache file and retry.
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\ChickenShield",0,winreg.KEY_READ|winreg.KEY_WRITE) as key:
        try:old=winreg.QueryValueEx(key,"Adapter")
        except FileNotFoundError:old=None
        winreg.SetValueEx(key,"Adapter",0,winreg.REG_SZ,"CLUCKIFY-v1")
        try:
            play_cached()
            first_cached.unlink()
            play_first()
            until(lambda:child(main,None,"Static","Could not stream through CLUCKIFY (127.0.0.1:3687). Direct access is disabled."))
            assert not find("#32770","Egg Vault authentication")
            send(main,273,commands()["STOP"],0)
            print("PASS authorised cache playback and visible fail-closed proxy error on cache miss")
        finally:
            if old:winreg.SetValueEx(key,"Adapter",0,old[1],old[0])
            else:winreg.DeleteValue(key,"Adapter")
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
shelf_secrets=()
first_cached=seed_playback()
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
                post(panel,16,0,0)
                until(lambda:not is_window(panel))
                from shelf_windows import exercise
                shelf_secrets=exercise(main,get_item,text_of,enabled,action)
                post(main,273,commands()["EGG_MENU"],0)
                panel=until(lambda:find("#32770","MANTRA Egg Vault"))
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
            for value in (legacy,master,replacement,server_secret,*shelf_secrets):
                assert value.encode() not in data and value.encode("utf-16le") not in data
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
finally:
    credapi.CredDeleteW(target,1,0)
print("PASS Windows DPAPI vault migration, access policies, timed reveal and clipboard, cached Ampache playback, manual and Windows lock, shutdown, restart and log hygiene")
