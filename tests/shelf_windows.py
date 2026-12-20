"""Synthetic HTTPS peer for the packaged player. Run only from egg_windows.py."""
import ctypes as c
import json
import secrets
import subprocess
import tempfile
import winreg
from contextlib import contextmanager
from pathlib import Path
import imageio_ffmpeg
from brainz_package import local_service, Service
from status_ui import commands, until, send, post, find, is_window


@contextmanager
def locked_proxy(host):
    from gateway import Proxy, listener, tunnels
    class ShelfProxy(Proxy):
        target=host+":443"
    start=len(tunnels)
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER,r"Software\MANTRA\ChickenShield",0,winreg.KEY_READ|winreg.KEY_WRITE) as key:
        try:old=winreg.QueryValueEx(key,"Adapter")
        except FileNotFoundError:old=None
        winreg.SetValueEx(key,"Adapter",0,winreg.REG_SZ,"CLUCKIFY-v1")
        try:
            with listener(3687,ShelfProxy):
                yield
            assert len(tunnels)>start and set(tunnels[start:])=={ShelfProxy.target}
        finally:
            del tunnels[start:]
            if old:winreg.SetValueEx(key,"Adapter",0,old[1],old[0])
            else:winreg.DeleteValue(key,"Adapter")


def exercise(main, get_item, text_of, enabled, action):
    host="shelf.invalid"
    password=secrets.token_hex(18)
    token=secrets.token_hex(32)
    progress=dict(libraryItemId="book",duration=75,currentTime=12,lastUpdate=100,isFinished=False)
    marks={6:"On phone"}
    requested=[]
    state=dict(forbid=True,expire=True,logins=0,offline=False,plays=0,closes=0,downloads=0,seconds=0,errors=0)
    def advance(t,finished=False):
        progress.update(currentTime=t,lastUpdate=progress["lastUpdate"]+1,isFinished=finished)
    class Peer(Service):
        def log_message(self,*args):
            pass
        def fail(self):
            state["errors"]+=1
            self.send_error(400)
        def handle_api(self):
            if state["offline"]:
                self.send_error(503)
                return
            body=json.loads(self.rfile.read(int(self.headers.get("Content-Length",0))) or b"{}")
            auth=self.headers.get("Authorization")
            if self.path=="/abs/login":
                if self.command!="POST" or auth or body!={"username":"reader","password":password}:
                    return self.fail()
                state["logins"]+=1
                return self.json({"user":{"id":"fixture","username":"reader","accessToken":token}})
            if auth!="Bearer "+token:return self.fail()
            if self.path.startswith("/abs/hls/session1/"):
                name=self.path.split("/")[-1]
                requested.append(name)
                if name=="output.m3u8":
                    data=playlist
                elif name in packets:
                    if name=="output-2.ts" and requested.count(name)==1:return self.send_error(404)
                    data=packets[name]
                else:return self.fail()
                self.send_response(200)
                self.send_header("Content-Length",str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return
            if not self.path.startswith("/abs/api/"):
                return self.fail()
            path=self.path[len("/abs/api/"):]
            if path=="me/items-in-progress?limit=200":
                return self.json({"libraryItems":[item]})
            if path=="items/book?expanded=1":return self.json(item)
            if path=="items/book/file/77/download":
                if state["forbid"]:
                    state["forbid"]=False
                    return self.send_error(403)
                state["downloads"]+=1
                self.send_response(200)
                self.send_header("Content-Length",str(len(audio)))
                self.end_headers()
                self.wfile.write(audio[:-1]+bytes([audio[-1]^1]) if state["downloads"]==1 else audio)
                return
            if path=="me/progress/book":
                if state["expire"]:
                    state["expire"]=False
                    return self.send_error(401)
                if self.command=="PATCH":advance(body["currentTime"],body["isFinished"])
                return self.json(progress.copy())
            if path=="me/bookmarks/book":
                return self.json({"bookmarks":[dict(time=t,title=v,libraryItemId="book") for t,v in marks.items()]})
            if path=="me/item/book/bookmark" and self.command in ("POST","PATCH"):
                marks[body["time"]]=body["title"]
                return self.json({})
            if path.startswith("me/item/book/bookmark/") and self.command=="DELETE":
                del marks[int(path.split("/")[-1])]
                return self.json({})
            if path=="items/book/play" and body.get("forceTranscode") and not body.get("forceDirectPlay"):
                state["plays"]+=1
                return self.json({"id":"session1","libraryItemId":"book","audioTracks":[{"contentUrl":"/hls/session1/output.m3u8"}]})
            if path=="items/book/play" and body["forceDirectPlay"]:
                state["plays"]+=1
                return self.json({"id":"session1","libraryItemId":"book"})
            if path=="session/session1/sync":
                state["seconds"]+=body["timeListened"]
                advance(body["currentTime"])
                return self.json({})
            if path=="session/session1/close" and not body:
                state["closes"]+=1
                return self.json({})
            self.fail()
        do_POST=do_GET=do_PATCH=do_DELETE=handle_api
    def field(h,i):
        return text_of(get_item(h,i))
    def put(h,i,value):
        data=c.create_unicode_buffer(str(value))
        assert send(get_item(h,i),12,0,c.addressof(data))
    def seek(ms):
        bar=get_item(h,6107)
        assert enabled(bar)
        send(bar,0x405,1,ms)
        send(h,0x114,4,bar)
    def opening():
        post(main,273,commands()["AUDIOBOOKS"],0)
        return until(lambda:find("#32770","MANTRA · Audiobooks"))
    def listening():
        return field(h,6120).startswith("Playing locally") and "Synced" in field(h,6134)
    def wait(fn):
        try:until(fn)
        except RuntimeError:
            print("Storyteller fixture",field(h,6120),field(h,6134),field(h,6109),state,flush=True)
            raise
    with tempfile.TemporaryDirectory() as work,local_service([host],Peer):
        path=Path(work)/"Story.m4b"
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-v","error","-f","lavfi","-i",
                     "sine=frequency=250:duration=75","-c:a","aac","-f","mp4",str(path)],check=True)
        audio=path.read_bytes()
        item={"id":"book","mediaType":"book","media":{"metadata":{"title":"Night flight","authorName":"Pilot"},
              "audioFiles":[{"ino":"77","duration":75,"metadata":{"size":len(audio),"mtimeMs":100,"ext":".m4b"}}]}}
        previous=Path(work)/"Other book.m4b"
        previous.write_bytes(audio[:-1])
        with locked_proxy(host):
            h=opening()
            put(h,6101,previous)
            action(h,6133)
            box=until(lambda:find("#32770","MANTRA · Audiobookshelf"))
            put(box,6201,"https://"+host+"/abs")
            put(box,6202,"reader")
            assert send(get_item(box,6203),0xd2,0,0)
            put(box,6203,password)
            action(box,6205)
            try:until(lambda:"Night flight" in field(box,6206) and enabled(get_item(box,6208)))
            except RuntimeError:
                print("Shelf login",field(box,6211),state,flush=True)
                raise
            action(box,6208)
            until(lambda:"Different file sizes" in field(box,6211))
            assert field(box,6213)==previous.name and state["forbid"] and not state["downloads"]
            action(box,6214)
            picker=until(lambda:find("#32770","Choose the matching local audiobook"))
            until(lambda:get_item(picker,2881))
            put(picker,2881,path)
            action(picker,1)
            until(lambda:field(box,6213)==path.name)
            action(box,6208)
            until(lambda:"HTTP 403 on download" in field(box,6211))
            assert not state["downloads"] and not state["plays"]
            action(box,6205)
            until(lambda:enabled(get_item(box,6208)) and "Night flight" in field(box,6206))
            action(box,6208)
            until(lambda:"File contents differ" in field(box,6211))
            assert not state["plays"] and path.read_bytes()==audio
            action(box,6208)
            try:until(lambda:not is_window(box))
            except RuntimeError:
                print("Shelf link",field(box,6211),state,flush=True)
                raise
            wait(listening)
            assert 12<=int(field(h,6109)[6:8])<19 and state["logins"]>=4
            wait(lambda:"On phone" in field(h,6130))
            action(h,6103)
            wait(lambda:field(h,6103)=="Resume" and state["seconds"]>0)
            seek(23000)
            wait(lambda:progress["currentTime"]==23)
            put(h,6128,"From PC")
            action(h,6129)
            wait(lambda:marks.get(23)=="From PC")
            action(h,6132)
            wait(lambda:23 not in marks)
            seek(8000)
            wait(lambda:progress["currentTime"]==8)
            state["offline"]=True
            seek(33000)
            wait(lambda:"Offline" in field(h,6134))
            send(h,16,0,0)
            assert progress["currentTime"]==8
            state["offline"]=False
        h=opening()
        wait(lambda:field(h,6101)==str(path))
        action(h,6103)
        wait(listening)
        wait(lambda:33<=progress["currentTime"]<39)
        action(h,6103)
        wait(lambda:field(h,6103)=="Resume")
        state["offline"]=True
        seek(41000)
        wait(lambda:"Offline" in field(h,6134))
        advance(15) # mobile rewind while PC was offline
        state["offline"]=False
        action(h,6135)
        wait(lambda:field(h,6135).startswith("Resolve"))
        assert progress["currentTime"]==15
        action(h,6135)
        prompt=until(lambda:find("#32770","Audiobookshelf conflict"))
        action(prompt,7) # server wins explicitly
        wait(lambda:"Synced" in field(h,6134) and field(h,6109).startswith("00:00:15"))
        seek(74000)
        wait(lambda:progress["currentTime"]==74)
        action(h,6103)
        wait(lambda:field(h,6103)=="Play" and progress["isFinished"])
        send(h,16,0,0)
        assert path.read_bytes()==audio and state["downloads"]==2
        assert state["errors"]==0 and state["plays"]>=2 and state["closes"]>=1 and 0<state["seconds"]<20,state
        # A multi-file server book with a different local file still selected.
        # Only the HLS session may be used, even without download permission.
        advance(13)
        state["forbid"]=True
        media=item["media"]
        media["duration"]=75
        media["chapters"]=[{"start":0,"title":"Arrival"},{"start":42,"title":"Departure"}]
        media["audioFiles"]=[{"ino":"80","duration":42},{"ino":"81","duration":33}]
        subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(),"-v","error","-i",str(path),"-c:a","copy",
                        "-f","hls","-hls_time","6","-hls_list_size","0","-hls_segment_filename","output-%d.ts","test.m3u8"],cwd=work,check=True)
        packets={part.name:part.read_bytes() for part in Path(work).glob("output-*.ts")}
        assert len(packets)==13
        playlist=("#EXTM3U\n#EXT-X-TARGETDURATION:6\n#EXT-X-MEDIA-SEQUENCE:0\n"+
                  "".join(f"#EXTINF:{min(6,75-6*i)},\noutput-{i}.ts\n" for i in range(13))+"#EXT-X-ENDLIST").encode()
        with locked_proxy(host):
            h=opening()
            put(h,6101,previous)
            action(h,6133)
            box=until(lambda:find("#32770","MANTRA · Audiobookshelf"))
            until(lambda:enabled(get_item(box,6205)))
            action(box,6205)
            until(lambda:enabled(get_item(box,6215)) and "Night flight" in field(box,6206))
            action(box,6215)
            until(lambda:not is_window(box))
            wait(lambda:field(h,6120).startswith("Streaming") and "Synced" in field(h,6134))
            assert "Arrival" in field(h,6108) and "Night flight" in field(h,6101)
            assert requested[:3]==["output.m3u8","output-2.ts","output-2.ts"] and len(requested)<10,requested
            seek(49000)
            wait(lambda:"output-8.ts" in requested and "Departure" in field(h,6108) and field(h,6120).startswith("Streaming"))
            action(h,6103)
            wait(lambda:field(h,6103)=="Resume" and 49<=progress["currentTime"]<59)
            send(h,16,0,0)
            assert state["forbid"] and state["downloads"]==2 and not state["errors"],state
            assert previous.read_bytes()==audio[:-1]
    print("PASS Storyteller HLS through CLUCKIFY, multi-file chapters, seek, mobile resume, segment retry, unrelated local file untouched, no download")
    print("PASS Audiobookshelf HTTPS, CLUCKIFY, local Browse, size mismatch, HTTP 403, token renewal, wrong edition rejected, verified local edition, sessions, offline restart, phone conflict, rewind, bookmarks, completion")
    return password,token
