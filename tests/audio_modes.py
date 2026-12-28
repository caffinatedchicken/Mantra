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
                "-f", "lavfi", "-i", "aevalsrc=0.125*sin(2*PI*1000*t)+0.065*sin(2*PI*65*t):s=48000:d=45",
                "-ac", "2", "-sample_fmt", "s16", "-metadata", "artist=Fixture artist", "-metadata", "album=Fixture album", str(track)], check=True)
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

def temple_child(window):
    return child(window,0,"MantraGoldenTemple",None)

def temple_preference(name):
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Appearance") as key:
        return winreg.QueryValueEx(key,name)[0]

def check_golden_temple(window):
    # A primary view in the same main HWND, not an owned popup or second app.
    send(window,273,ids["GOLDEN_TEMPLE"],0)
    temple=until(lambda:temple_child(window))
    assert bind("GetParent",w.HWND,w.HWND)(temple)==window
    assert not find("MantraGoldenTemple",None)
    assert temple_preference("GoldenTempleMain")==1
    volume=child(window,0,"msctls_trackbar32","Player volume")
    assert volume
    saved=send(volume,0x400,0,0)
    get_style=bind("GetWindowLongW",c.c_long,w.HWND,c.c_int)
    assert get_style(temple,-16)&0x40000000 # WS_CHILD
    # Compare visible dial pixels and invariant pieces of the static backdrop.
    gdi=c.WinDLL("gdi32")
    pixel=gdi.GetPixel;pixel.restype=w.DWORD;pixel.argtypes=[w.HDC,c.c_int,c.c_int]
    get_client=bind("GetClientRect",w.BOOL,w.HWND,c.POINTER(w.RECT))
    redraw=bind("RedrawWindow",w.BOOL,w.HWND,c.c_void_p,w.HANDLE,w.UINT)
    def sample(points,force=True):
        rect=w.RECT()
        assert get_client(temple,c.byref(rect))
        scale=min(rect.right/1280,rect.bottom/720)
        dx=(rect.right-1280*scale)/2;dy=(rect.bottom-720*scale)/2
        if force:
            assert redraw(temple,None,None,0x101)
        dc=bind("GetDC",w.HDC,w.HWND)(temple)
        assert dc
        try:
            colors=tuple(pixel(dc,int(dx+x*scale),int(dy+y*scale)) for x,y in points)
            assert 0xffffffff not in colors
            return colors
        finally:
            bind("ReleaseDC",c.c_int,w.HWND,w.HDC)(temple,dc)
    dial=[(x,y) for x in range(333,592,7) for y in range(465,561,5)]
    # Central artwork and static speaker surround: these pixels must not
    # change while meters, player updates, and sibling repaints are active.
    fixed=[(x,y) for x in range(420,861,53) for y in (105,155,205,290,380)]
    cones=[(x,y) for x in range(208,239,2) for y in range(336,363,3)]
    leds=[(x,y) for x in range(586,597,2) for y in range(468,478,2)]
    tubes=[(x,y) for x in range(346,375,4) for y in range(343,390,5)]
    try:
        # Keep the music playing and settle the RMS needle.
        time.sleep(.8);active=sample(dial)
        assert len(set(active))>8,"Golden Temple dial did not paint"
        active_cones=sample(cones);active_leds=sample(leds);active_tubes=sample(tubes)
        still=sample(fixed)
        assert len(set(still))>8,"Golden Temple background did not paint"
        for i in range(18):
            if i%6==0:
                assert redraw(window,None,None,0x185) # erase, all children, update now
            assert sample(fixed,False)==still,"Static artwork changed during animation/repaint"
            time.sleep(.035)
        send(temple,0x100,0x20,0) # space pauses through main transport
        until(lambda:child(window,0,"Button","Play"))
        time.sleep(1.6);paused=sample(dial)
        assert active!=paused,"Golden Temple appeared static during play/pause"
        assert sample(cones)!=active_cones,"Bass cone did not move at normal level"
        assert sample(leds)!=active_leds,"Peak signal LED did not respond"
        assert sample(tubes)!=active_tubes,"Tube glow did not respond"
        send(temple,0x100,0x20,0)
        until(lambda:child(window,0,"Button","Pause"))
        send(temple,0x100,ord("M"),0)
        assert temple_preference("GoldenTempleMotion")==0
        frozen=sample(dial+cones+leds+tubes)
        time.sleep(.4)
        assert sample(dial+cones+leds+tubes)==frozen,"Motion off must stop all sound-reactive layers"
        send(temple,0x100,ord("M"),0)
        assert temple_preference("GoldenTempleMotion")==1
        send(temple,0x100,0x28,0) # down changes the existing volume control
        assert send(volume,0x400,0,0)==max(0,saved-5)
        send(volume,0x405,1,saved);send(window,0x114,0,volume)
        assert send(volume,0x400,0,0)==saved
        style=get_style(window,-16)
        send(temple,0x100,0x7a,0)
        assert get_style(window,-16)&0x80000000
        assert temple_child(window)==temple
        send(temple,0x100,0x1b,0)
        assert get_style(window,-16)&0x00cf0000==style&0x00cf0000
        # The visible Discovery action opens the original Album Roulette,
        # without sending the user back to the classic library.
        rect=w.RECT();assert get_client(temple,c.byref(rect))
        scale=min(rect.right/1280,rect.bottom/720)
        dx=(rect.right-1280*scale)/2;dy=(rect.bottom-720*scale)/2
        x,y=(1280+dx/scale/2,197) if dx/scale>=156 else (854.5,43.5)
        pt=int(dx+x*scale)|(int(dy+y*scale)<<16)
        post(temple,0x201,1,pt)
        roulette=until(lambda:find("#32770","Album Roulette"))
        send(roulette,0x10,0,0)
        until(lambda:not find("#32770","Album Roulette"))
        assert temple_child(window)==temple
        until(lambda:child(window,0,"Button","Pause"))
        # Switching themes keeps the same child, playback and motion preference.
        seen_art=[sample(fixed)]
        for idx,(key,name) in enumerate((("TEMPLE_GROVE","Emerald Grove"),
                                         ("TEMPLE_CRYPT","Crimson Crypt"),
                                         ("TEMPLE_ASTRAL","Astral Roost")),1):
            send(window,273,ids[key],0)
            assert child(window,0,"MantraGoldenTemple","MANTRA · "+name)==temple
            assert temple_preference("GoldenTempleSkin")==idx
            assert temple_preference("GoldenTempleMotion")==1
            art=sample(fixed)
            assert art not in seen_art,"Skin did not replace artwork"
            seen_art.append(art)
            assert child(window,0,"Button","Pause")
        send(temple,0x100,ord("S"),0)
        assert child(window,0,"MantraGoldenTemple","MANTRA · Golden Temple")==temple
        assert temple_preference("GoldenTempleSkin")==0
        assert sample(fixed)==seen_art[0]
        print("PASS live skin changes, distinct artwork, no transport reset and cycle wrap")
    finally:
        send(volume,0x405,1,saved);send(window,0x114,0,volume)
        send(window,273,ids["GOLDEN_TEMPLE_CLASSIC"],0)
    until(lambda:not temple_child(window))
    assert temple_preference("GoldenTempleMain")==0
    until(lambda:child(window,0,"Button","Pause"))
    until(lambda:spectrum_visible(window))
    print("PASS Golden Temple main view, stable artwork, visible cone/LED/tube response, motion off, Roulette, transport, volume, fullscreen and return to library")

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

def protected_browse(d,source,edit):
    # Point the saved entry at the parent so this works on localized desktops.
    parent=source.parent.parent
    (source.parent/"unrelated.txt").write_text("filtered out")
    junction=parent/"link"
    subprocess.run(["cmd.exe","/d","/c","mklink","/J",str(junction),str(source.parent)],check=True)
    def row(box,id,name):
        text=c.create_unicode_buffer(name)
        return send(get_item(box,id),0x1a2,-1,c.addressof(text)) # LB_FINDSTRINGEXACT
    def open_row(box,id,name):
        index=row(box,id,name)
        assert index>=0,name
        listing=get_item(box,id)
        assert send(listing,0x186,index,0)==index # LB_SETCURSEL
        send(box,273,id|(2<<16),listing) # LBN_DBLCLK
    def browse():
        post(d,273,5762,0)
        box=until(lambda:find("#32770","Choose local audio or video"))
        until(lambda:get_item(box,5788))
        return box
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\ChickenShield",0,winreg.KEY_READ|winreg.KEY_WRITE) as key:
        try:old=winreg.QueryValueEx(key,"Adapter")
        except FileNotFoundError:old=None
        try:
            for kind,value in [(winreg.REG_SZ,"CLUCKIFY-v1"),(winreg.REG_BINARY,bytes(range(16)))]:
                winreg.SetValueEx(key,"Adapter",0,kind,value)
                saved=parent/"prior.wav"
                edit(d,5761,saved)
                box=browse()
                assert Path(scene_text(box,5787))==parent
                assert row(box,5788,"link")==-1
                for invalid in [r"\\fixture.invalid\share\sound.wav",junction/source.name]:
                    edit(box,2881,invalid)
                    send(box,273,1,0)
                    assert "blocked" in scene_text(box,2882)
                open_row(box,5788,source.parent.name)
                assert Path(scene_text(box,5787))==source.parent
                assert row(box,5789,"unrelated.txt")==-1
                send(box,273,5783,0)
                assert Path(scene_text(box,5787))==parent
                send(box,273,5782,0)
                assert Path(scene_text(box,5787))==source.parent
                send(box,273,2,0)
                until(lambda:not find("#32770","Choose local audio or video"))
                assert Path(scene_text(d,5761))==saved
                box=browse()
                open_row(box,5788,source.parent.name)
                open_row(box,5789,source.name)
                until(lambda:Path(scene_text(d,5761))==source)
        finally:
            if old is None:winreg.DeleteValue(key,"Adapter")
            else:winreg.SetValueEx(key,"Adapter",0,old[1],old[0])
            junction.rmdir()
    print("PASS local clip browser, CLUCKIFY and adapter, file filter, cancel, Up, Back, blocked UNC and junction")

def check_import(h):
    import os
    import hashlib
    import uuid
    import tempfile
    name="Test "+uuid.uuid4().hex[:12]
    dest=Path(os.environ["LOCALAPPDATA"])/"MANTRA"/"Soundscapes"/"Clips"/("clip-"+name+".flac")
    def dialog():
        post(h,273,5751,0)
        return until(lambda:find("#32770","MANTRA · ASMR Forge"))
    def edit(d,id,value):
        text=c.create_unicode_buffer(str(value))
        send(get_item(d,id),12,0,c.addressof(text))
    def expect(d,prefix):
        deadline=time.monotonic()+35
        while time.monotonic()<deadline:
            label=scene_text(d,5768)
            if label.startswith(prefix):return
            time.sleep(.05)
        raise AssertionError((prefix,label))
    with tempfile.TemporaryDirectory() as folder:
        source=Path(folder)/"Fugle og regn ÆØÅ"/"test clip.mp4"
        source.parent.mkdir()
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-nostdin","-v","error",
                        "-f","lavfi","-i","color=size=128x72:rate=5",
                        "-f","lavfi","-i","aevalsrc=0.1*sin(440*2*PI*t)|0.1*sin(660*2*PI*t):s=44100",
                        "-t","8","-c:v","mpeg4","-c:a","aac","-metadata","title=Do not copy",str(source)],check=True)
        original=hashlib.sha256(source.read_bytes()).digest()
        d=dialog()
        edit(d,5765,name)
        edit(d,5761,"https://fixture.invalid/sample.mp4")
        post(d,273,5766,0)
        expect(d,"Choose a local file")
        protected_browse(d,source,edit)
        edit(d,5763,"00:00:02")
        edit(d,5764,"00:00:01")
        post(d,273,5767,0)
        expect(d,"Choose 1")
        edit(d,5764,"00:00:04")
        post(d,273,5766,0)
        expect(d,"Preview complete")
        assert not dest.exists()
        edit(d,5764,"00:00:05")
        post(d,273,5767,0)
        until(lambda:not find("#32770","MANTRA · ASMR Forge") or scene_text(d,5768).startswith("Cannot"))
        assert dest.is_file(),scene_text(d,5768)
        until(lambda:scene_text(h,5750)==name)
        first=dest.read_bytes()
        assert first[:4]==b"fLaC" and first[4]&127==0
        # STREAMINFO packs sample rate, channels minus one, bit depth minus one and frame count.
        stream=int.from_bytes(first[18:26],"big")
        assert stream>>44==48000 and (stream>>41)&7==1 and stream&((1<<36)-1)==144000
        assert b"Do not copy" not in first and original==hashlib.sha256(source.read_bytes()).digest()
        d=dialog()
        edit(d,5761,source);edit(d,5765,name);edit(d,5764,"5")
        post(d,273,5767,0)
        expect(d,"Could not save")
        assert first==dest.read_bytes()
        edit(d,5763,"1")
        post(d,273,5766,0)
        post(d,273,2,0)
        until(lambda:not find("#32770","MANTRA · ASMR Forge"))
        assert first==dest.read_bytes()
    print("PASS isolated clip preview, range edits, network rejection, metadata, cancellation and no overwrite")
    return name,dest

def check_export(h):
    import array
    import math
    import tempfile
    title="MANTRA · Export Soundscapes"
    def edit(id,value):
        text=c.create_unicode_buffer(str(value))
        send(get_item(d,id),12,0,c.addressof(text))
    def expect(prefix):
        deadline=time.monotonic()+70
        while time.monotonic()<deadline:
            label=scene_text(d,5807)
            if label.startswith(prefix):return
            time.sleep(.08)
        raise AssertionError((prefix,label))
    def dialog():
        post(h,273,5753,0)
        box=until(lambda:find("#32770",title))
        until(lambda:scene_text(box,5808).startswith("Live mix"))
        return box
    # Leave only the looped 440/660 Hz stereo clip. Music plays 1000 Hz separately.
    for id in (5711,5712,5713):
        slider=get_item(h,id)
        send(slider,0x405,1,0)
        send(h,0x114,0,slider)
    time.sleep(.5)
    with tempfile.TemporaryDirectory() as folder, winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER,
            r"Software\MANTRA\ChickenShield",0,winreg.KEY_READ|winreg.KEY_WRITE) as key:
        try:old=winreg.QueryValueEx(key,"Adapter")
        except FileNotFoundError:old=None
        try:
            winreg.SetValueEx(key,"Adapter",0,winreg.REG_SZ,"CLUCKIFY-v1")
            dest=Path(folder)/"Hav og måne.flac"
            d=dialog()
            edit(5801,1);edit(5802,30);edit(5803,31)
            post(d,273,1,0)
            expect("Choose 1")
            edit(5802,2);edit(5803,3);edit(5804,dest.stem)
            edit(5805,r"\\fixture.invalid\share")
            post(d,273,1,0)
            expect("Choose an existing local")
            edit(5805,folder)
            post(d,273,5806,0)
            browser=until(lambda:find("#32770","MANTRA · Choose destination"))
            until(lambda:scene_text(browser,2851)==folder)
            post(browser,273,1,0)
            until(lambda:not find("#32770","MANTRA · Choose destination"))
            post(d,273,1,0)
            expect("Saved FLAC")
            post(d,273,2,0)
            until(lambda:not find("#32770",title))
            data=dest.read_bytes()
            info=int.from_bytes(data[18:26],"big")
            assert data[:4]==b"fLaC" and info>>44==48000 and (info>>41)&7==1
            assert (info>>36)&31==23 and info&((1<<36)-1)==60*48000
            assert b"Do not copy" not in data and b"Fixture artist" not in data
            audio=array.array("f",subprocess.check_output([imageio_ffmpeg.get_ffmpeg_exe(),"-v","error",
                "-xerror","-i",str(dest),"-f","f32le","-"]))
            assert len(audio)==60*96000 and not any(audio[:2]+audio[-2:])
            assert max(map(abs,audio[:9600]+audio[-9600:]))<.001
            def level(channel,hz):
                x=y=0
                for i,v in enumerate(audio[5*96000+channel:6*96000:2]):
                    phase=math.tau*i*hz/48000
                    x+=v*math.sin(phase);y+=v*math.cos(phase)
                return math.hypot(x,y)/24000
            for channel,hz in enumerate((440,660)):
                assert level(channel,hz)>.01 and level(channel,1000)<.0005
            d=dialog()
            edit(5804,dest.name);edit(5805,folder)
            post(d,273,1,0)
            expect("File already exists")
            edit(5804,"Cancelled");edit(5801,180)
            post(d,273,1,0)
            post(d,273,2,0)
            until(lambda:not find("#32770",title))
            assert list(Path(folder).iterdir())==[dest] and dest.read_bytes()==data
            assert scene_text(h,5701)=="Stop"
        finally:
            if old is None:winreg.DeleteValue(key,"Adapter")
            else:winreg.SetValueEx(key,"Adapter",0,old[1],old[0])
    print("PASS FLAC live snapshot under Proxy Lock, 24-bit stereo, clip, fades, music isolation, cancel and no overwrite")

def check_mantras(h):
    title="MANTRA · Soundscapes · Mantras"
    choose_mix(h,4)
    assert scene_text(h,5702)=="Chakra Meditation"
    post(h,273,5755,0)
    panel=until(lambda:find("#32770",title))
    until(lambda:scene_text(panel,6030)=="58%")
    def select(id,index):
        combo=get_item(panel,id)
        assert send(combo,0x14e,index,0)==index
        send(panel,273,id|(1<<16),combo)
    def adjust(id,value):
        slider=get_item(panel,id)
        send(slider,0x405,1,value)
        send(panel,0x114,0,slider)
    assert scene_text(panel,6001)=="Seven chakras"
    select(6002,2)
    select(6004,1)
    adjust(6012,3)
    until(lambda:"Root" in scene_text(panel,6040) and "LAM" in scene_text(panel,6040))
    until(lambda:"VAM" in scene_text(panel,6040))
    select(6001,5)
    select(6003,2)
    adjust(6011,96);adjust(6013,58);adjust(6014,67)
    send(get_item(panel,6005),0xf5,0,0) # BM_CLICK
    send(get_item(panel,6006),0xf5,0,0)
    until(lambda:"YAM" in scene_text(panel,6040) and "1 / 9" in scene_text(panel,6040))
    name=c.create_unicode_buffer("Evening mantras")
    send(get_item(h,5702),12,0,c.addressof(name))
    send(h,273,5703,0)
    choose_mix(h,0)
    assert scene_text(panel,6001)=="Off"
    row=send(get_item(h,5702),0x158,-1,c.addressof(name))
    assert row>=5
    choose_mix(h,row)
    assert [scene_text(panel,i) for i in range(6001,6005)]==["YAM","Choir","9","AH"]
    assert [scene_text(panel,i) for i in range(6031,6035)]==["96 Hz","3 s","58%","67%"]
    assert all(send(get_item(panel,i),0xf0,0,0)==0 for i in (6005,6006))
    assert scene_text(h,5701)=="Stop"
    post(panel,16,0,0)
    until(lambda:not find("#32770",title))
    print("PASS Mantras live chakra sequence, individual YAM, controls and saved mix")

def check_music_panel(h,owner):
    title="MANTRA · Soundscapes · Music & EQ"
    choose_mix(h,3)
    assert scene_text(h,5702)=="The Sunken Abbey"
    post(h,273,5754,0)
    panel=until(lambda:find("#32770",title))
    until(lambda:scene_text(panel,5930)=="53%")
    assert scene_text(panel,5931)=="48%" and scene_text(panel,5932)=="50%"
    assert scene_text(panel,5933)=="46%" and scene_text(panel,5934)=="64%"
    assert scene_text(panel,5935)=="18%"
    def adjust(id,v):
        slider=get_item(panel,id)
        send(slider,0x405,1,v)
        send(panel,0x114,0,slider)
    adjust(5921,-3)
    adjust(5914,79)
    send(panel,273,5950,0)
    assert scene_text(panel,5936)=="+4 dB" and scene_text(panel,5937)=="+6 dB"
    assert scene_text(panel,5941)=="-3 dB"
    verify(owner,"Shared",False)
    name=c.create_unicode_buffer("Evening chant")
    send(get_item(h,5702),12,0,c.addressof(name))
    send(h,273,5703,0)
    send(panel,273,5951,0)
    assert all(scene_text(panel,i)=="0 dB" for i in range(5936,5942))
    choose_mix(h,0)
    assert all(scene_text(panel,i)=="0%" for i in range(5930,5936))
    row=send(get_item(h,5702),0x158,-1,c.addressof(name)) # CB_FINDSTRINGEXACT
    assert row>=4
    choose_mix(h,row)
    assert scene_text(panel,5934)=="79%" and scene_text(panel,5941)=="-3 dB"
    assert scene_text(panel,5937)=="+6 dB" and scene_text(h,5701)=="Stop"
    close_scene(h)
    until(lambda:not find("#32770",title))
    print("PASS Abbey mix, separate six-band EQ, live bass boost, flat, effects, preset recall and window lifetime")

def check_book(owner,scene):
    import tempfile,hashlib
    title="MANTRA · Audiobooks"
    def open_panel(host=owner):
        post(host,273,ids["AUDIOBOOKS"],0)
        panel=until(lambda:find("#32770",title))
        until(lambda:scene_text(panel,6114)=="Original")
        return panel
    def load(name):
        text=c.create_unicode_buffer(str(name))
        send(get_item(panel,6101),12,0,c.addressof(text))
        send(panel,273,6103,0)
    def playing():
        label=scene_text(panel,6120)
        if scene_text(panel,6103)=="Play":raise AssertionError(label)
        return label.startswith("Playing locally")
    def select(id,index):
        assert send(get_item(panel,id),0x14e,index,0)==index
        send(panel,273,id|(1<<16),get_item(panel,id))
    def seek(id,ms):
        slider=get_item(panel,id)
        send(slider,0x405,1,ms)
        send(panel,0x114,4,slider)
    with tempfile.TemporaryDirectory() as folder:
        source=Path(folder)/"Bøger Æ.m4b"
        markers=Path(folder)/"chapters.txt"
        markers.write_text(";FFMETADATA1\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=20000\ntitle=First · The Haunted Forest\n"
                           "[CHAPTER]\nTIMEBASE=1/1000\nSTART=20000\nEND=65000\ntitle=Last · Supermarket\n",encoding="utf-8")
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-nostdin","-v","error","-f","lavfi","-i",
                        "sine=frequency=250:sample_rate=44100:duration=65","-i",str(markers),
                        "-map","0:a","-map_chapters","1","-movflags","+disable_chpl",
                        "-c:a","aac","-f","mp4",str(source)],check=True)
        assert b"chap" in source.read_bytes() and b"chpl" not in source.read_bytes()
        plain=Path(folder)/"plain.m4a"
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-v","error","-i",str(source),"-map","0:a",
                        "-map_chapters","-1","-c:a","copy",str(plain)],check=True)
        digest=hashlib.sha256(source.read_bytes()).digest()
        panel=open_panel()
        for bad in ["https://fixture.invalid/book.m4b",r"\\fixture.invalid\books\file.m4b"]:
            load(bad)
            assert "blocked" in scene_text(panel,6120)
        load(source)
        until(playing)
        until(lambda:"00:00:01 /" in scene_text(panel,6109).replace("  /"," /"))
        assert "First" in scene_text(panel,6108),scene_text(panel,6108)
        assert send(get_item(panel,6121),0x402,0,0)==20000
        select(6114,1)
        assert [scene_text(panel,i) for i in range(6116,6119)]==["-3 dB","+3 dB","+0 dB"]
        slider=get_item(panel,6112)
        send(slider,0x405,1,5)
        send(panel,0x114,0,slider)
        assert scene_text(panel,6114)=="Custom" and scene_text(panel,6117)=="+5 dB"
        verify(owner,"Shared",False)
        send(panel,273,6103,0)
        assert scene_text(panel,6103)=="Resume"
        # Exercise the separate offline library on an already paused book.
        post(panel,273,6136,0)
        story=until(lambda:find("#32770","MANTRA · Story Engine"))
        def story_edit(h,id,value):
            text=c.create_unicode_buffer(str(value))
            send(get_item(h,id),12,0,c.addressof(text))
        post(story,273,6514,0)
        imp=until(lambda:find("#32770","MANTRA · Import soundtrack"))
        until(lambda:scene_text(imp,5763)=="00:00:00")
        story_edit(imp,5761,track)
        story_edit(imp,5764,"5")
        clip="Forest fixture "+str(time.time_ns())
        story_edit(imp,5765,clip)
        post(imp,273,5767,0)
        until(lambda:not find("#32770","MANTRA · Import soundtrack"))
        until(lambda:clip in scene_text(story,6513))
        story_edit(story,6507,"0")
        send(story,273,6518,0)
        assert send(get_item(story,6503),0x18b,0,0)==1,scene_text(story,6525)
        send(get_item(story,6501),0xf1,1,0)
        send(story,273,6501,0)
        def ready_story():
            state=scene_text(panel,6137)
            if state.startswith(("Off","Some clips unavailable","Preparation failed","Library unavailable")):
                print("Story state",state,scene_text(story,6525))
            return state.startswith("Ready") and clip in state
        try:
            until(ready_story)
        except RuntimeError as err:
            raise AssertionError((scene_text(panel,6137),scene_text(story,6525))) from err
        time.sleep(.5)
        assert ready_story(),scene_text(panel,6137)
        story_edit(story,6507,"19")
        send(story,273,6517,0)
        send(story,273,6518,0)
        until(lambda:send(get_item(story,6503),0x18b,0,0)==2)
        send(story,16,0,0)
        post(scene,273,5756,0)
        forge=until(lambda:find("#32770","MANTRA · World Forge"))
        def follow(index):
            assert send(get_item(forge,6301),0x14e,index,0)==index
            send(forge,273,6301|(1<<16),get_item(forge,6301))
        follow(1)
        until(lambda:scene_text(forge,6303)=="Forest  +  Horror")
        seek(6107,24000)
        until(lambda:scene_text(forge,6303)=="Supermarket")
        until(lambda:"Silence" in scene_text(panel,6137))
        assert "Last" in scene_text(panel,6108) and "36%" in scene_text(panel,6109)
        assert send(get_item(panel,6121),0x400,0,0)==4000
        seek(6121,7500)
        assert send(get_item(panel,6107),0x400,0,0)==27500
        assert "00:00:07" in scene_text(panel,6122)
        mark=c.create_unicode_buffer("Dragon bridge")
        send(get_item(panel,6128),12,0,c.addressof(mark))
        send(panel,273,6129,0)
        assert "Dragon bridge" in scene_text(panel,6130)
        send(panel,273,6123,0)
        assert scene_text(panel,6109).startswith("00:00:00") and "First" in scene_text(panel,6108)
        until(lambda:scene_text(forge,6303)=="Forest  +  Horror")
        until(lambda:clip in scene_text(panel,6137))
        follow(2)
        post(forge,273,6302,0)
        editor=until(lambda:find("#32770","MANTRA · Storyscapes"))
        cues=c.create_unicode_buffer("00:00:00=Ocean,77\r\n00:00:19=Silence")
        send(get_item(editor,6402),12,0,c.addressof(cues))
        post(editor,273,1,0)
        until(lambda:scene_text(forge,6303)=="Ocean")
        send(panel,273,6124,0)
        assert "Last" in scene_text(panel,6108)
        until(lambda:scene_text(forge,6303)=="Silence")
        follow(0)
        assert send(get_item(forge,6308),0x18b,0,0)==0
        send(forge,16,0,0)
        print("PASS Smart Chapter blends and rewind, timeline editor, silence, manual restoration")
        select(6125,3)
        assert "00:00:30 left" in scene_text(panel,6109) and "00:00:30 left" in scene_text(panel,6122)
        select(6126,2)
        send(panel,273,6106,0)
        assert scene_text(panel,6109).startswith("00:00:50")
        select(6126,1)
        select(6108,1)
        assert scene_text(panel,6109).startswith("00:00:20")
        send(panel,273,6106,0)
        time.sleep(.4)
        assert scene_text(panel,6109).startswith("00:00:35")
        send(panel,273,6103,0)
        until(playing)
        until(lambda:scene_text(panel,6109).startswith("00:00:36"))
        select(6127,1)
        send(panel,16,0,0)
        until(lambda:not find("#32770",title))
        assert scene_text(scene,5701)=="Stop"
        with player() as fresh:
            panel=open_panel(fresh)
            assert scene_text(panel,6101)==str(source)
            assert scene_text(panel,6103)=="Play" and "continue at 00:00:" in scene_text(panel,6120)
            send(panel,273,6103,0)
            until(playing)
            send(panel,273,6103,0)
            until(lambda:"Silence" in scene_text(panel,6137) and "Ready" in scene_text(panel,6137))
            print("PASS Story Engine import, source cues, seek and fresh-process offline restore")
            assert 26<=int(scene_text(panel,6109)[6:8])<32,scene_text(panel,6109)
            assert "Dragon bridge" in scene_text(panel,6130) and "1.5" in scene_text(panel,6125)
            send(panel,273,6131,0)
            assert send(get_item(panel,6107),0x400,0,0)==27500
            send(panel,273,6132,0)
            assert "No bookmarks" in scene_text(panel,6130)
            select(6125,1)
            select(6127,0)
            send(panel,273,6104,0)
            assert scene_text(panel,6103)=="Play"
            load(plain)
            until(playing)
            assert "No chapter" in scene_text(panel,6108) and "Use book" in scene_text(panel,6122)
            send(panel,273,6103,0)
            seek(6107,41000)
            assert scene_text(panel,6109).startswith("00:00:41")
            send(panel,273,6103,0)
            until(playing)
            until(lambda:scene_text(panel,6109).startswith("00:00:42"))
            # Leave narration running. player() closes MANTRA's main window.
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Audiobooks") as key:
            sealed,kind=winreg.QueryValueEx(key,"LastBook")
            assert kind==winreg.REG_BINARY and str(plain).encode("utf-16le") not in sealed
        with player() as restarted:
            panel=open_panel(restarted)
            assert scene_text(panel,6101)==str(plain) and scene_text(panel,6103)=="Play"
            assert "continue at 00:00:4" in scene_text(panel,6120)
            send(panel,273,6103,0)
            until(playing)
            assert 42<=int(scene_text(panel,6109)[6:8])<48,scene_text(panel,6109)
            send(panel,16,0,0)
            # A different book at the saved path must not inherit the selection.
            plain.rename(plain.with_suffix(".old"))
            plain.write_bytes(source.read_bytes())
            panel=open_panel(restarted)
            assert not scene_text(panel,6101) and scene_text(panel,6103)=="Play"
            send(panel,16,0,0)
        # Whole-book transcript review, using synthetic captions and a long,
        # low-bitrate test book. No transcript path or text should be persisted.
        sensor_book=Path(folder)/"Sensor fixture.m4a"
        transcript=Path(folder)/"Sensor fixture.tsv"
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-nostdin","-v","error","-f","lavfi","-i",
                        "anullsrc=r=16000:cl=mono","-t","260","-c:a","aac","-b:a","24k",str(sensor_book)],check=True)
        transcript.write_text("".join(
            f"{ms}\t{ms+5000}\t{words}\n"
            for start,words in ((1,"market, street, town square, village, vendors, cobblestones"),
                                (180001,"forest, trees, leaves, birds, undergrowth, canopy"))
            for ms in range(start,start+80000,20000)),encoding="utf-8")
        with player() as sensor_host:
            panel=open_panel(sensor_host)
            load(sensor_book)
            until(playing)
            send(panel,273,6103,0)
            def open_sensor():
                post(panel,273,6136,0)
                return until(lambda:find("#32770","MANTRA · Story Engine"))
            def proposals(h,n):
                post(h,273,6536,0)
                picker=until(lambda:find("#32770","Choose local whole-book transcript"))
                until(lambda:get_item(picker,2881))
                story_edit(picker,2881,transcript)
                post(picker,273,1,0)
                until(lambda:not find("#32770","Choose local whole-book transcript"))
                until(lambda:"cues read" in scene_text(h,6542))
                assert send(get_item(h,6537),0x18b,0,0)==n,scene_text(h,6542)
            review=open_sensor()
            proposals(review,2)
            send(review,273,6538,0)
            assert send(get_item(review,6503),0x18b,0,0)==1,scene_text(review,6542)
            assert scene_text(review,6507)=="00:00:00.001"
            send(review,273,6541,0)
            assert send(get_item(review,6537),0x18b,0,0)==0
            send(review,16,0,0)
            send(panel,273,6104,0)
            load(sensor_book)
            until(playing)
            send(panel,273,6103,0)
            review=open_sensor()
            assert send(get_item(review,6503),0x18b,0,0)==1
            proposals(review,0)
            send(review,273,6543,0)
            assert send(get_item(review,6537),0x18b,0,0)==1
            send(review,16,0,0)
            send(panel,16,0,0)
            print("PASS Story Engine transcript import, explicit acceptance, edition persistence and durable discard")
        # M3: the deliberately fake transcriber must run in a zero-capability
        # AppContainer and see an actual FFmpeg-decoded WAV, not a network route.
        import shutil
        worker=exe.parent/"MANTRA-Hearing.exe";real=worker.with_suffix(".real")
        stub=Path("build/hearing-stub.exe").resolve()
        model=Path(folder)/"speech-model.bin";vad=Path(folder)/"vad-model.bin"
        model.write_bytes(b"Model fixture");vad.write_bytes(b"Model fixture")
        worker.rename(real)
        try:
            shutil.copyfile(stub,worker)
            with player() as hearing_host:
                panel=open_panel(hearing_host);load(sensor_book);until(playing)
                send(panel,273,6103,0);review=open_sensor()
                post(review,273,6545,0)
                cfg=until(lambda:find("#32770","MANTRA · Local transcription"))
                for button,path,title_ in ((6552,model,"Choose local speech model"),(6554,vad,"Choose local VAD model")):
                    post(cfg,273,button,0)
                    picker=until(lambda:find("#32770",title_))
                    until(lambda:get_item(picker,2881));story_edit(picker,2881,path);post(picker,273,1,0)
                    until(lambda:not find("#32770",title_))
                post(cfg,273,1,0);until(lambda:not find("#32770","MANTRA · Local transcription"))
                deadline=time.monotonic()+90
                while ("Local transcript ready" not in scene_text(review,6549) or "speech segments" not in scene_text(review,6542)) and time.monotonic()<deadline: time.sleep(.1)
                assert "Local transcript ready" in scene_text(review,6549) and "speech segments" in scene_text(review,6542),scene_text(review,6549)
                assert send(get_item(review,6503),0x18b,0,0)==1
                assert send(get_item(review,6537),0x18b,0,0)==1,scene_text(review,6542)
                send(review,16,0,0);review=open_sensor()
                until(lambda:"speech segments" in scene_text(review,6542))
                assert send(get_item(review,6537),0x18b,0,0)==1
                post(review,273,6548,0)
                confirm=until(lambda:find("#32770","Delete transcript"))
                post(confirm,273,6,0)
                until(lambda:"transcript deleted" in scene_text(review,6542).lower())
                assert send(get_item(review,6503),0x18b,0,0)==1
                send(review,16,0,0);send(panel,16,0,0)
                print("PASS local CPU transcription stub, sandbox capabilities, proposal review, reopen and delete")
            # M3.1: stop after three real decoded chunks, reopen the saved
            # prefix in a new player process, accept a cue, then continue with
            # a different thread profile. Nothing is auto-applied.
            episode_book=Path(folder)/"Episode fixture.m4a"
            subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-nostdin","-v","error","-f","lavfi","-i",
                            "anullsrc=r=16000:cl=mono","-t","1850","-c:a","aac","-b:a","24k",str(episode_book)],check=True)
            with player() as episode_host:
                panel=open_panel(episode_host);load(episode_book);until(playing)
                send(panel,273,6103,0);review=open_sensor()
                send(get_item(review,6563),0x14e,0,0) # 30 min
                post(review,273,6545,0)
                cfg=until(lambda:find("#32770","MANTRA · Local transcription"))
                post(cfg,273,1,0);until(lambda:not find("#32770","MANTRA · Local transcription"))
                deadline=time.monotonic()+120
                while "Episode ready" not in scene_text(review,6549) and time.monotonic()<deadline: time.sleep(.1)
                assert "Episode ready" in scene_text(review,6549),scene_text(review,6549)
                assert "3 of 4 chunks" in scene_text(review,6565),scene_text(review,6565)
                count=send(get_item(review,6537),0x18b,0,0)
                assert count>=2 and send(get_item(review,6503),0x18b,0,0)==0
                send(review,273,6538,0)
                assert send(get_item(review,6503),0x18b,0,0)==1
                send(review,16,0,0);send(panel,16,0,0)
            with player() as episode_host:
                panel=open_panel(episode_host);load(episode_book);until(playing)
                send(panel,273,6103,0);review=open_sensor()
                until(lambda:"3 of 4 chunks" in scene_text(review,6565) and "speech segments" in scene_text(review,6542))
                assert send(get_item(review,6537),0x18b,0,0)==count-1
                assert send(get_item(review,6503),0x18b,0,0)==1
                send(get_item(review,6563),0x14e,2,0) # rest of book
                post(review,273,6545,0)
                cfg=until(lambda:find("#32770","MANTRA · Local transcription"))
                preset=get_item(cfg,6564);send(preset,0x14e,0,0)
                send(cfg,273,6564|(1<<16),preset)
                assert scene_text(cfg,6556)=="6"
                post(cfg,273,1,0);until(lambda:not find("#32770","MANTRA · Local transcription"))
                deadline=time.monotonic()+90
                while "Local transcript ready" not in scene_text(review,6549) and time.monotonic()<deadline: time.sleep(.1)
                assert "4 of 4 chunks" in scene_text(review,6565),scene_text(review,6549)
                assert send(get_item(review,6503),0x18b,0,0)==1
                assert send(get_item(review,6537),0x18b,0,0)>=count-1
                send(review,16,0,0);send(panel,16,0,0)
                print("PASS Story Engine episodes, partial reopen after process restart, accept, different thread resume")
        finally:
            worker.unlink(missing_ok=True);real.rename(worker)

        assert hashlib.sha256(source.read_bytes()).digest()==digest
        verify(owner,"Shared",False)
    print("PASS M4B QuickTime titles, dual seeks, chapter controls, speed, skip, bookmarks, restart, rewind, "
          "unmarked M4A, main-window exit during playback, protected last book, replacement guard, independent Voice EQ, path guard and simultaneous shared streams")

def check_scene(owner):
    h=open_scene(owner)
    assert scene_text(h,5734)=="200 Hz" and scene_text(h,5735)=="6.00 Hz"
    post(h,273,5756,0)
    forge=until(lambda:find("#32770","MANTRA · World Forge"))
    def bed():
        return [scene_text(h,i) for i in (5731,5732,5733)]
    assert bed()==["65%","48%","30%"]
    send(forge,273,6305,0)
    assert bed()==["0%"]*3 and scene_text(h,5730)=="55%"
    choose_mix(h,0)
    send(forge,273,6307,0)
    assert bed()==["65%","48%","30%"]
    choose_mix(h,0)
    send(forge,16,0,0)
    print("PASS World Forge clears startup bed only, preserves selected mix")
    start_scene(h)
    slider=get_item(h,5715)
    send(slider,0x405,1,783)
    send(h,0x114,0,slider)
    assert scene_text(h,5735)=="7.83 Hz"
    clip_name,clip_path=check_import(h)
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
    choose_mix(h,5)
    assert scene_text(h,5750)==clip_name
    assert send(timeline,0x147,0,0)==0
    assert scene_text(h,5735)=="7.83 Hz"
    start_scene(h)
    verify(owner,"Shared",False)
    send(owner,273,ids["STOP"],0)
    assert "Playing locally" in scene_text(h,5705)
    play(owner)
    verify(owner,"Shared",False)
    check_book(owner,h)
    check_export(h)
    post(h,273,5756,0)
    forge=until(lambda:find("#32770","MANTRA · World Forge"))
    send(forge,273,6311,0)
    send(forge,273,6307,0)
    send(forge,273,6310,0)
    assert send(get_item(forge,6308),0x18b,0,0)==2
    pan=get_item(forge,6324)
    send(pan,0x405,1,39)
    send(forge,0x114,0,pan)
    assert scene_text(forge,6344)=="+39"
    send(forge,273,6309,0)
    assert send(get_item(forge,6308),0x18b,0,0)==1
    send(forge,273,6305,0)
    assert send(get_item(forge,6308),0x18b,0,0)==3
    name=c.create_unicode_buffer("Twilight woods")
    send(get_item(h,5702),12,0,c.addressof(name))
    send(h,273,5703,0)
    choose_mix(h,0)
    assert send(get_item(forge,6308),0x18b,0,0)==0
    choose_mix(h,send(get_item(h,5702),0x158,-1,c.addressof(name)))
    assert send(get_item(forge,6308),0x18b,0,0)==3
    send(forge,16,0,0)
    print("PASS World Forge add, duplicate, pan, remove, presets and mix recall")
    check_mantras(h)
    check_music_panel(h,owner)
    verify(owner,"Shared",False)
    clip_path.unlink()
    print("PASS Soundscapes local preset, frequency edit, independent play, stop and close")

with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\Appearance") as key:
    winreg.SetValueEx(key,"GoldenTempleMain",0,winreg.REG_DWORD,0)
    winreg.SetValueEx(key,"GoldenTempleMotion",0,winreg.REG_DWORD,1)
    winreg.SetValueEx(key,"GoldenTempleSkin",0,winreg.REG_DWORD,0)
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
    check_golden_temple(first)
    scene=open_scene(first)
    send(scene,273,5701,0)
    assert "Exclusive" in scene_text(scene,5705)
    close_scene(scene)
    post(first,273,ids["AUDIOBOOKS"],0)
    panel=until(lambda:find("#32770","MANTRA · Audiobooks"))
    send(panel,273,6103,0)
    assert "Exclusive" in scene_text(panel,6120)
    send(panel,16,0,0)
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

with player() as first:
    send(first,273,ids["TEMPLE_ASTRAL"],0)
    until(lambda:child(first,0,"MantraGoldenTemple","MANTRA · Astral Roost"))
    assert temple_preference("GoldenTempleMain")==1
    assert temple_preference("GoldenTempleSkin")==3
with player() as restarted:
    room=until(lambda:child(restarted,0,"MantraGoldenTemple","MANTRA · Astral Roost"))
    assert temple_preference("GoldenTempleSkin")==3
    assert not find("MantraGoldenTemple",None)
    send(room,0x100,0x1b,0) # Escape returns to classic without quitting
    until(lambda:not temple_child(restarted))
    assert temple_preference("GoldenTempleMain")==0
print("PASS Astral Roost main-view and skin preferences restored on restart, Escape returns to classic")
