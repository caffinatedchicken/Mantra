# SPDX-License-Identifier: GPL-3.0-or-later
import io
import os
from pathlib import Path
import sqlite3
import sys
import tempfile
import threading
import time
import unittest
import wave
from engine import (History, Llama, Options, Piper, Track, clean, level, local, run, script, Discard)
from lab import Jobs

class Fake:
    def __init__(self,result):
        self.result=result

    def generate(self,*args):
        return self.result

class Tests(unittest.TestCase):
    def setUp(self):
        self.t=Track("a","Paradise Lost","Once Solemn","Draconian Times")
        self.cancel=threading.Event()

    def test_bilingual(self):
        for lang,word in (("en","Here's"),("da","Her er")):
            lines=[script(self.t,Options(lang,host),Fake("1"),self.cancel)
                   for host in ("Brian","The Grumpy Veteran")]
            self.assertNotEqual(*lines)
            for s in lines:
                self.assertIn("1990",s)
                self.assertIn(word,s)
                self.assertTrue(s.endswith("Once Solemn."))
        other=Track("b","Someone else","Once Solemn","Draconian Times")
        self.assertNotIn("1990",script(other,Options(humour=0),None,self.cancel))

    def test_reject(self):
        for raw in ("0","4","1. invented story","1\n2","one"):
            with self.assertRaises(ValueError):
                script(self.t,Options(),Fake(raw),self.cancel)
        for raw in ("a\nb","<|im_start|>","https://example.test","x\u202e",r"\\server\path"):
            with self.assertRaises(ValueError):
                clean(raw)
        for raw in ("She did it in 1990.","too long "*20,"...<speak>"):
            with self.assertRaises(ValueError):
                script(self.t,Options(),Fake(raw),self.cancel,True)

    def test_history(self):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/"h.db"
            for value in ("a","b","b","c"):
                History(path,2).remember(value)
            db=sqlite3.connect(path)
            self.assertEqual(db.execute("PRAGMA user_version").fetchone()[0],1)
            self.assertEqual(list(db.execute("SELECT text FROM scripts ORDER BY id")),[("b",),("c",)])
            db.execute("PRAGMA user_version=9")
            db.close()
            with self.assertRaises(ValueError):
                History(path).remember("bad")

    def test_audio(self):
        data=io.BytesIO()
        with wave.open(data,"wb") as w:
            w.setparams((1,2,16000,0,"NONE",""))
            w.writeframes(b"\x20\x00"*80000)
        with self.assertRaises(ValueError):
            level(data.getvalue(),Options(seconds=4))
        with wave.open(io.BytesIO(level(data.getvalue(),Options(volume=0)))) as w:
            self.assertEqual(w.readframes(1),b"\0\0")

    def test_missing(self):
        with self.assertRaises(ValueError):
            local(r"\\server\file.gguf",".gguf")
        with self.assertRaises(ValueError):
            Llama("","").generate("","",Options(),self.cancel)
        with self.assertRaises(ValueError):
            Piper("").render("Hello",Options(),self.cancel)

    def test_cancel(self):
        timer=threading.Timer(.25,self.cancel.set)
        timer.start()
        start=time.monotonic()
        with self.assertRaises(Discard):
            run([sys.executable,"-c","import time;time.sleep(20)"],self.cancel,10)
        self.assertLess(time.monotonic()-start,5)
        jobs=Jobs()
        started=threading.Event()
        def slow(cancel):
            started.set()
            cancel.wait(2)
            return "stale"
        jobs.submit(slow)
        self.assertTrue(started.wait(1))
        jobs.submit(lambda c:"fresh")
        for _ in range(100):
            msg=jobs.poll()
            if msg:
                break
            time.sleep(.02)
        self.assertEqual(msg[0],"fresh")
        self.assertIsNone(jobs.poll())

if __name__=="__main__":
    unittest.main()
