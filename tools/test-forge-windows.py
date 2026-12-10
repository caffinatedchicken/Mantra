"""Exercise the actual player UI, using local FLAC and two disposable HTTPS server accounts."""
import ctypes as C
from ctypes import wintypes as W
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import hashlib, os, shutil, ssl, subprocess, sys, tempfile, threading, time, urllib.parse, winreg
import imageio_ffmpeg
from mutagen import File
from mutagen.flac import FLAC
from mutagen.mp3 import MP3

def wait(fn, seconds=30):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        result=fn()
        if result:return result
        time.sleep(.10)
    raise RuntimeError(f"Timed out: {fn}")

ui=C.windll.user32
ui.FindWindowW.argtypes=[W.LPCWSTR,W.LPCWSTR];ui.FindWindowW.restype=W.HWND
ui.GetDlgItem.argtypes=[W.HWND,C.c_int];ui.GetDlgItem.restype=W.HWND
ui.SendMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM]
ui.PostMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM]
def click(h,id):ui.PostMessageW(h,273,id,0)
def ctl(h,id):return ui.GetDlgItem(h,id)
def field(h,id,text):
    buf=C.create_unicode_buffer(str(text));ui.SendMessageW(ctl(h,id),12,0,C.addressof(buf))
def read(h,id):
    buf=C.create_unicode_buffer(2048);ui.SendMessageW(ctl(h,id),13,len(buf),C.addressof(buf));return buf.value
def select(h,id,index):
    ui.SendMessageW(ctl(h,id),334,index,0);click(h,id+65536)
def enabled(h,id):return ui.IsWindowEnabled(ctl(h,id))
def exercise_folder_picker(forge):
    click(forge,2833)
    picker=wait(lambda:ui.FindWindowW('#32770','MANTRA · Choose destination'))
    click(picker,2858)
    desktop=Path(read(picker,2851))
    name='MANTRA picker '+str(os.getpid())
    created=desktop/name
    assert not created.exists()
    try:
        # Open the list's context menu. Invoke its first item through the active menu loop.
        listing=ctl(picker,2852)
        ui.PostMessageW(listing,0x007b,listing,-1)
        menu=wait(lambda:ui.FindWindowW('#32768',None))
        for key in (0x28,0x0d):
            ui.PostMessageW(picker,0x0100,key,1)
            ui.PostMessageW(picker,0x0101,key,1)
        prompt=wait(lambda:ui.FindWindowW('#32770','MANTRA · New folder'))
        field(prompt,2857,name);click(prompt,1)
        wait(lambda:created.is_dir() and Path(read(picker,2851))==created)
        click(picker,1)
        wait(lambda:Path(read(forge,2832))==created)
        click(forge,2833)
        picker=wait(lambda:ui.FindWindowW('#32770','MANTRA · Choose destination'))
        click(picker,2853);click(picker,2)
        wait(lambda:not ui.FindWindowW('#32770','MANTRA · Choose destination'))
        assert Path(read(forge,2832))==created
        print('Desktop context menu created and selected a new folder; cancel preserved destination.',flush=True)
    finally:
        if created.is_dir():created.rmdir()

class Credential(C.Structure):
    _fields_=[('Flags',W.DWORD),('Type',W.DWORD),('TargetName',W.LPWSTR),('Comment',W.LPWSTR),
              ('LastWritten',W.FILETIME),('CredentialBlobSize',W.DWORD),('CredentialBlob',C.c_void_p),
              ('Persist',W.DWORD),('AttributeCount',W.DWORD),('Attributes',C.c_void_p),('TargetAlias',W.LPWSTR),('UserName',W.LPWSTR)]

def main(binary, guard=None):
    # A disposable hosted runner can trust the temporary test certificate in
    # its machine store without opening Windows' interactive user-root prompt.
    root=Path(tempfile.mkdtemp());app=None;server=None
    exe=binary
    assert (exe.parent/'ffmpeg.exe').is_file(), 'Missing bundled FFmpeg'
    ff=imageio_ffmpeg.get_ffmpeg_exe()  # Independent fixture generator and audio hash checker.
    def media(*args):return subprocess.check_output([ff,'-v','error','-nostdin',*args])
    src=root/'original.flac';src2=root/'remote.mp3';cover=root/'cover.png'
    media('-f','lavfi','-i','sine=duration=2:sample_rate=48000','-metadata','artist=Fixture Artist','-metadata','title=Quiet','-c:a','flac',src)
    media('-i',src,'-metadata','title=Pulse','-c:a','libmp3lame','-b:a','192k',src2)
    media('-f','lavfi','-i','color=blue:s=32x32','-frames:v','1',cover)
    before=[hashlib.sha256(p.read_bytes()).digest() for p in (src,src2)]
    ids=['{ace00000-0000-0000-0000-000000000001}','{ace00000-0000-0000-0000-000000000002}']
    cert=root/'cert.pem';key=root/'key.pem'
    subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-keyout',key,'-out',cert,'-days','1','-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost'],check=True)
    subprocess.run(['certutil','-f','-addstore','Root',cert],check=True,timeout=20)
    requests_seen=[]
    failures=set()
    class Server(BaseHTTPRequestHandler):
        def do_POST(self):
            requests_seen.append(self.path)
            data=urllib.parse.parse_qs(self.rfile.read(int(self.headers['Content-Length'])).decode())
            assert data['u']==['tester'] and data['t'][0]==hashlib.md5(('fixture'+data['s'][0]).encode()).hexdigest()
            if self.path.endswith('/getSong.view'):
                title='Pulse' if self.path.startswith('/ampache') else 'Quiet'
                body=f'<subsonic-response status="ok"><song id="1" artist="Fixture Artist" title="{title}" duration="2" size="20000"/></subsonic-response>'.encode()
            else:
                assert self.path.endswith('/stream.view') and data['format']==['raw']
                if self.path.startswith('/ampache') and 'amp' in failures:
                    self.send_error(503);return
                body=(src2 if self.path.startswith('/ampache') else src).read_bytes()
            self.send_response(200);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
        def log_message(self,*args):pass
    server=ThreadingHTTPServer(('127.0.0.1',0),Server);ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(cert,key)
    server.socket=ctx.wrap_socket(server.socket,server_side=True);threading.Thread(target=server.serve_forever,daemon=True).start()
    try:
        for id,base in zip(ids,['navidrome','ampache']):
            pw=C.create_unicode_buffer('fixture');cred=Credential(Type=1,TargetName='MANTRA/Navidrome/'+id,Comment=f'https://localhost:{server.server_port}/{base}',CredentialBlobSize=14,CredentialBlob=C.addressof(pw),Persist=2,UserName='tester')
            assert C.windll.advapi32.CredWriteW(C.byref(cred),0)
        queue=[str(src),f'nav://{ids[1]}/31\\Pulse.mp3',f'nav://{ids[0]}/31\\Quiet.flac']
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r'Software\MANTRA\Phase1') as k:winreg.SetValueEx(k,'Playlist',0,winreg.REG_MULTI_SZ,queue)
        app=subprocess.Popen([exe],cwd=exe.parent)
        mainwin=wait(lambda:ui.FindWindowW(None,'MANTRA   /   Local listening preview '+Path('releases/portable-version').read_text().strip()))
        code=Path('src/main.c').read_text(encoding='utf8').split('ID_OPEN_FLAC=100,')[1].split('}')[0].strip().split(',')
        if guard:
            # Exercise the extracted executable, including its DNS/WinHTTP callers.
            # Only direct requests reaching the local HTTPS fixture are observed.
            def if_index(command):
                return subprocess.check_output(['powershell','-NoProfile','-Command',command],text=True).strip()
            other=if_index("(Get-NetAdapter | Where-Object Status -eq 'Up' | Select-Object -First 1).ifIndex")
            loop=if_index("(Get-NetIPAddress -IPAddress '127.0.0.1').InterfaceIndex")
            assert other.isdecimal() and loop.isdecimal() and other!=loop
            configure=lambda idx:subprocess.run([guard,exe,idx],check=True)
            configure(other)
            try:
                click(mainwin,101+[v.strip() for v in code].index('EXPORT_PLAYLIST'))
                h=wait(lambda:ui.FindWindowW('#32770','MANTRA · Album Forge'))
                wait(lambda:enabled(h,2842))
                field(h,2831,'Shield check');field(h,2832,root);select(h,2834,0)
                offset=len(requests_seen)
                click(h,2842);wait(lambda:enabled(h,2843))
                assert len(requests_seen)==offset, 'An off-adapter HTTPS request reached the server'
                assert not (root/'Shield check').exists()
                configure(loop)
                click(h,2843);wait(lambda:read(h,2840).startswith('Saved to'),45)
                paths=requests_seen[offset:]
                assert all(any(p.startswith('/'+base+'/') and p.endswith('/stream.view') for p in paths)
                           for base in ('navidrome','ampache')), paths
                click(h,2);wait(lambda:not ui.FindWindowW('#32770','MANTRA · Album Forge'))
                print('Packaged MANTRA blocked both remote sources and completed export after restoring the route.',flush=True)
            finally:
                subprocess.run([guard,'remove'],check=True)
        for mode in [0,1,2,3,4,5,6]:
            print('Starting export mode',mode,flush=True)
            click(mainwin,101+[v.strip() for v in code].index('EXPORT_PLAYLIST'))
            h=wait(lambda:ui.FindWindowW('#32770','MANTRA · Album Forge'));wait(lambda:enabled(h,2842))
            if mode==0:exercise_folder_picker(h)
            name=f'Fitness Vol. {mode+1}';field(h,2831,name);field(h,2832,root);field(h,2844,cover);select(h,2834,min(mode,5))
            if mode==5:select(h,2835,1);select(h,2837,1);select(h,2838,1)
            if mode in (0,6):failures.add('amp')
            click(h,2842)
            if mode in (0,6):
                wait(lambda:enabled(h,2843));assert not (root/name).exists()
                if mode==6:
                    click(h,2);wait(lambda:'Cancelled' in read(h,2840));assert not (root/name).exists();click(h,2);break
                failures.clear();click(h,2843)
            wait(lambda:read(h,2840).startswith('Saved to'),45)
            tracks=(root/name/(name+'.m3u8')).read_text(encoding='utf8').splitlines()[1:]
            assert len(tracks)==3 and all(not Path(n).is_absolute() for n in tracks)
            for i,n in enumerate(tracks,1):
                p=root/name/n;assert n.startswith(f'{i:02} - ')
                f=File(p,easy=True);assert f['album']==[name] and f['artist']==['Fixture Artist'] and f['albumartist']==['Various Artists']
                assert f['title']==[['Quiet','Pulse','Quiet'][i-1]] and f['tracknumber'][0].split('/')[0]==str(i)
                raw=File(p);assert raw.pictures if isinstance(raw,FLAC) else raw.tags.getall('APIC')
                if mode==0:
                    orig=src2 if i==2 else src
                    def audio_hash(path):return media('-i',path,'-map','0:a:0','-c:a','copy','-f','hash','-')
                    assert audio_hash(p)==audio_hash(orig)
                elif mode<=3:assert isinstance(raw,MP3) and abs(raw.info.bitrate-[0,320000,192000,128000][mode])<1000
                else:assert isinstance(raw,FLAC) and raw.info.sample_rate==(44100 if mode==4 else 48000) and raw.info.bits_per_sample==(16 if mode==4 else 24)
            print('Verified export mode',mode,tracks,flush=True)
            click(h,2);wait(lambda:not ui.FindWindowW('#32770','MANTRA · Album Forge'))
        assert before==[hashlib.sha256(p.read_bytes()).digest() for p in (src,src2)]
        ui.PostMessageW(mainwin,16,0,0);assert app.wait(10)==0
        # The local encoder must work offline even with an unavailable adapter.
        import uuid
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r'Software\MANTRA\ChickenShield') as k:
            winreg.SetValueEx(k,'Adapter',0,winreg.REG_BINARY,uuid.uuid4().bytes_le)
        try:
            with winreg.CreateKey(winreg.HKEY_CURRENT_USER,r'Software\MANTRA\Phase1') as k:
                winreg.SetValueEx(k,'Playlist',0,winreg.REG_MULTI_SZ,[str(src)])
            app=subprocess.Popen([exe],cwd=exe.parent)
            mainwin=wait(lambda:ui.FindWindowW(None,'MANTRA   /   Local listening preview '+Path('releases/portable-version').read_text().strip()))
            click(mainwin,101+[v.strip() for v in code].index('EXPORT_PLAYLIST'))
            h=wait(lambda:ui.FindWindowW('#32770','MANTRA · Album Forge'))
            wait(lambda:enabled(h,2842))
            field(h,2831,'Offline sandbox');field(h,2832,root);field(h,2844,cover);select(h,2834,1)
            click(h,2842)
            def sandbox_saved():
                status=read(h,2840)
                if enabled(h,2843) or enabled(h,2842) and status.startswith(('Choose','Enter','That folder')) or read(h,2)=='Close' and not status.startswith('Saved to'):
                    row=C.create_unicode_buffer(4096)
                    length=ui.SendMessageW(ctl(h,2841),0x018a,0,0)  # LB_GETTEXTLEN
                    if 0<=length<len(row):
                        ui.SendMessageW(ctl(h,2841),0x0189,0,C.addressof(row))
                    raise AssertionError(f'Protected export: {status} ({row.value})')
                return status.startswith('Saved to')
            wait(sandbox_saved,60)
            tracks=list((root/'Offline sandbox').glob('*.mp3'))
            assert len(tracks)==1 and abs(MP3(tracks[0]).info.bitrate-320000)<1000
            click(h,2)
            ui.PostMessageW(mainwin,16,0,0);assert app.wait(10)==0
        finally:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER,r'Software\MANTRA\ChickenShield',0,winreg.KEY_SET_VALUE) as k:
                winreg.DeleteValue(k,'Adapter')
    finally:
        if app and app.poll() is None:app.kill();app.wait()
        server.shutdown();server.server_close()
        for id in ids:C.windll.advapi32.CredDeleteW('MANTRA/Navidrome/'+id,1,0)
        thumb=hashlib.sha1(ssl.PEM_cert_to_DER_cert(cert.read_text())).hexdigest()
        subprocess.run(['certutil','-delstore','Root',thumb],check=True,timeout=20)
        shutil.rmtree(root,ignore_errors=True)
if __name__=='__main__':main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve() if len(sys.argv)>2 else None)
