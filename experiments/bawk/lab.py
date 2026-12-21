# SPDX-License-Identifier: GPL-3.0-or-later
"""Manually launched Windows preview. No player injection, server, or installer."""
import io
from importlib.metadata import PackageNotFoundError, version
import os
import queue
import random
import sys
import threading
import time
import tkinter as tk
from tkinter import filedialog, ttk
import wave
from pathlib import Path
from engine import Track, History, Options, Llama, Piper, script, hosts, Discard
from panel import read_panel


class Jobs:
    def __init__(self):
        self.mail=queue.Queue()
        self.token=threading.Event()
        self.lock=threading.Lock()

    def cancel(self):
        self.token.set()
        self.token=threading.Event()

    def submit(self,work):
        self.cancel()
        token=self.token
        def worker():
            start=time.monotonic()
            try:
                with self.lock:
                    if token.is_set():
                        return
                    value=work(token)
                msg=(value,round(time.monotonic()-start,2))
            except Discard:
                msg=(None,"Expired")
            except Exception as exc:
                msg=(None,str(exc) if type(exc) is ValueError else "Unavailable · check providers")
            if not token.is_set():
                self.mail.put((token,msg))
        threading.Thread(target=worker,daemon=False).start()

    def poll(self):
        while True:
            try:
                token,msg=self.mail.get_nowait()
            except queue.Empty:
                return None
            if token is self.token:
                return msg


class Lab:
    def __init__(self,root):
        self.root=root
        self.jobs=Jobs()
        self.track=self.clip=self.draft=None
        self.voices={}
        self.playing=self.armed=False
        self.skip=0
        self.values={}
        self.busy=False
        self.left=0
        root.title("EggyAI    /    BAWK FM    ·    Offline lab")
        root.minsize(630,550)
        root.columnconfigure(0,weight=1)
        pane=ttk.Frame(root,padding=16)
        pane.grid(sticky="nsew")
        pane.columnconfigure(1,weight=1)
        def field(parent,row,col,key,label,start,choices=None):
            ttk.Label(parent,text=label).grid(row=row,column=col,sticky="w",padx=4,pady=5)
            v=self.values[key]=tk.StringVar(value=start)
            if choices:
                entry=ttk.Combobox(parent,state="readonly",textvariable=v,values=choices,width=20 if key=="host" else 10)
            else:
                entry=ttk.Entry(parent,textvariable=v)
            entry.grid(row=row,column=col+1,sticky="ew",padx=4,pady=4)
        heading=ttk.Frame(pane)
        heading.grid(row=0,column=0,columnspan=3,sticky="ew")
        ttk.Label(heading,text="BAWK FM    /    Night shift",font=("Segoe UI",16,"bold")).pack(side="left")
        try:
            piper=version("piper-tts")
        except PackageNotFoundError:
            piper="not installed"
        environment="venv" if sys.prefix!=sys.base_prefix else "system"
        runtime=f"Python {sys.version_info.major}.{sys.version_info.minor} ({environment})  ·  Piper {piper}"
        ttk.Label(heading,text=runtime).pack(side="right")
        for i,(key,label,ext) in enumerate([("exe","llama-completion","exe"),("model","Qwen GGUF","gguf"),("voice","Piper voice","onnx")],1):
            field(pane,i,0,key,label,"")
            def pick(k=key,e=ext):
                path=filedialog.askopenfilename(title="Trusted local files only",filetypes=[(e.upper(),"*."+e)])
                if path:
                    self.values[k].set(path)
            ttk.Button(pane,text="Browse…",command=pick).grid(row=i,column=2)
        box=ttk.Frame(pane)
        box.grid(row=4,column=0,columnspan=3,sticky="ew",pady=6)
        for i,(key,label,items) in enumerate([
            ("lang","Language",("da","en")),("host","Presenter",list(hosts())),
            ("mode","Script",("Selected","Draft","Tags only")),
            ("threads","CPU threads",(2,1,4,6,8)),("context","Context",(2048,1024,4096)),
            ("gpu","GPU layers",(0,4,8,16,24,32)),("duration","Max seconds",(18,10,14,24,30)),
            ("volume","Volume %",(65,0,20,35,50,80,100)),("speed","Voice rate",(1.0,.85,1.1,1.2)),
            ("every","Prepare",("Manual","1","2","3","5","Random")),
            ("humour","Humour",("Dry","Off","Extra")),("seed","Seed",(42,11,23,37,57,89))]):
            field(box,i//3,2*(i%3),key,label,str(items[0]),items)
        for col in (1,3,5):
            box.columnconfigure(col,weight=1)
        self.live=tk.BooleanVar()
        ttk.Checkbutton(pane,text="Follow MANTRA lab panel  ·  Shared only  ·  enable server tags in MANTRA",
                        variable=self.live,command=self.change_source).grid(row=5,column=0,columnspan=3,sticky="w")
        self.info=tk.StringVar()
        ttk.Label(pane,textvariable=self.info,wraplength=575).grid(row=6,column=0,columnspan=3,sticky="w",pady=5)
        self.body=tk.Text(pane,height=5,width=65,wrap="word",state="disabled",font=("Segoe UI",11),
                          bg="#241e2e",fg="#f1e7fc",padx=10,pady=8)
        self.body.grid(row=7,column=0,columnspan=3,sticky="ew")
        buttons=ttk.Frame(pane)
        buttons.grid(row=8,column=0,columnspan=3,sticky="w",pady=8)
        self.buttons={}
        for label,action in (("Write",self.write),("Approve + render",self.render),("Listen",self.play),
                             ("Arm for end",self.arm),("Save text",self.save),("Cancel",self.cancel)):
            button=self.buttons[label]=ttk.Button(buttons,text=label,command=action)
            button.pack(side="left",padx=2)
        self.status=tk.StringVar()
        ttk.Label(pane,textvariable=self.status,wraplength=595).grid(row=9,column=0,columnspan=3,sticky="w")
        ttk.Label(pane,text="Review before speech. Listen uses the Windows default device. Music remains unchanged.\n"
                  "Prepare = tracks between drafts. Save text stores up to 25 entries locally. No auto-downloads.",
                  wraplength=605).grid(row=10,column=0,columnspan=3,sticky="w",pady=6)
        self.profile=self.key()
        for k,v in self.values.items():
            v.trace_add("write",self.changed)
        root.protocol("WM_DELETE_WINDOW",self.close)
        self.change_source()
        self.tick()

    def val(self,name):
        return self.values[name].get()

    def key(self):
        return self.val("host"),self.val("lang")

    def changed(self,*args):
        if self.key()!=self.profile:
            self.voices[self.profile]=self.val("voice")
            self.profile=self.key()
            self.values["voice"].set(self.voices.get(self.profile,""))
        self.skip=0
        self.cancel()

    def options(self):
        return Options(self.val("lang"),self.val("host"),int(self.val("threads")),int(self.val("context")),
                       int(self.val("gpu")),int(self.val("duration")),int(self.val("volume")),
                       float(self.val("speed")),0 if self.val("mode")=="Tags only" else
                       {"Dry":1,"Off":0,"Extra":2}[self.val("humour")],int(self.val("seed")))

    def display(self,text):
        self.body.config(state="normal")
        self.body.delete("1.0","end")
        self.body.insert("1.0",text)
        self.body.config(state="disabled")

    def cancel(self):
        self.jobs.cancel()
        if self.playing:
            import winsound
            winsound.PlaySound(None,0)
        self.playing=self.armed=self.busy=False
        self.draft=self.clip=None
        self.display("")
        self.status.set("Ready · press Write. Tags only can test speech without Qwen.")

    def change_source(self):
        self.cancel()
        self.track=None
        self.skip=0

    def current(self):
        if self.live.get():
            return read_panel()
        return Track("sample","Paradise Lost","Once Solemn","Draconian Times"),0

    def valid(self):
        result=self.current()
        if not result or self.track!=result[0]:
            self.cancel()
            return False
        return True

    def write(self):
        if not self.valid():
            return
        self.cancel()
        opt=self.options()
        track=self.track
        model=Llama(self.val("exe"),self.val("model"))
        free=self.val("mode")=="Draft"
        self.busy=True
        self.status.set("Writing locally…")
        self.jobs.submit(lambda cancel:script(track,opt,model,cancel,free))

    def render(self):
        if not self.valid() or not self.draft or self.busy or self.playing:
            return
        opt=self.options()
        voice=Piper(self.val("voice"))
        text=self.draft
        self.clip=None
        self.armed=False
        self.busy=True
        self.status.set("Rendering locally…")
        self.jobs.submit(lambda cancel:voice.render(text,opt,cancel))

    def play(self):
        if not self.valid() or not self.clip or self.playing:
            return
        if os.name!="nt":
            self.status.set("Playback preview requires Windows")
            return
        import winsound
        # WinMM does not support SND_ASYNC with Python's SND_MEMORY.
        # Keep the buffer alive while a cancellable async call uses it.
        import ctypes as c
        from ctypes import wintypes as w
        fn=c.WinDLL("winmm").PlaySoundW
        fn.argtypes=[c.c_void_p,w.HMODULE,w.DWORD]
        fn.restype=w.BOOL
        self.buffer=c.create_string_buffer(self.clip)
        self.armed=False
        if fn(self.buffer,None,winsound.SND_MEMORY|winsound.SND_ASYNC|winsound.SND_NODEFAULT):
            self.playing=True
            self.until=time.monotonic()+duration(self.clip)+.2
            self.status.set("Playing approved clip on the default Windows device")
        else:
            self.status.set("Device unavailable · skipped")

    def arm(self):
        if self.live.get() and self.clip and self.valid() and not self.playing:
            self.armed=True
            self.status.set("Approved · scheduled over the end of the current song")

    def save(self):
        if self.draft and self.valid():
            try:
                base=Path(os.environ["LOCALAPPDATA"])/"MANTRA"/"BawkLab"
                base.mkdir(parents=True,exist_ok=True)
                History(base/"history.sqlite").remember(self.draft)
                self.status.set("Saved to %LOCALAPPDATA% / MANTRA / BawkLab")
            except Exception:
                self.status.set("Could not save locally")

    def tick(self):
        result=self.current()
        track,self.left=result if result else (None,0)
        if self.track!=track:
            self.cancel()
            self.track=track
            every=self.val("every")
            if track and self.live.get() and every!="Manual":
                if self.skip:
                    self.skip-=1
                else:
                    self.skip=(random.randint(2,5) if every=="Random" else int(every))-1
                    self.write()
        self.info.set(("Up next  ·  " if self.live.get() else "Example  ·  ")+track.artist+"  /  "+track.title
                      if track else "Waiting for next tags · check the MANTRA panel or untick Follow for the example")
        if not track:
            self.status.set("Play a queue in Shared with one panel open. For server tracks tick Include cached server tags.")
        msg=self.jobs.poll()
        if msg:
            self.busy=False
            value,t=msg
            if value is None:
                self.status.set(t)
            elif isinstance(value,str):
                self.draft=value
                self.display(value)
                source="Tags only" if not self.options().humour else "Qwen"
                self.status.set(f"{source} · text ready in {t} s · check the script before approval")
            else:
                self.clip=value
                self.status.set(f"Voice ready in {t} s · {duration(value):.1f} s cached in memory")
        if self.playing and time.monotonic()>=self.until:
            import winsound
            winsound.PlaySound(None,0)
            self.playing=False
        if self.armed and self.left<=duration(self.clip)+2:
            if self.left<duration(self.clip):
                self.armed=False
                self.status.set("Too late · skipped")
            else:
                self.play()
        ready=track is not None and not self.busy and not self.playing
        for label,enabled in (("Write",ready),("Approve + render",ready and self.draft),
                              ("Listen",ready and self.clip),("Save text",ready and self.draft),
                              ("Arm for end",ready and self.live.get() and self.clip and not self.armed)):
            self.buttons[label].state(["!disabled" if enabled else "disabled"])
        self.root.after(120,self.tick)

    def close(self):
        self.cancel()
        self.root.destroy()


def duration(clip):
    with wave.open(io.BytesIO(clip)) as w:
        return w.getnframes()/w.getframerate()


if __name__=="__main__":
    root=tk.Tk()
    Lab(root)
    root.mainloop()
