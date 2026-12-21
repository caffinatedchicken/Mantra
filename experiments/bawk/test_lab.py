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
from unittest.mock import patch
import wave
from engine import completion,provider_error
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

    def test_completion(self):
        for raw in (b"2\r\n",b"\xef\xbb\xbf2 [end of text]\r\n",b"\x1b[0m2\x1b[0m<|im_end|>",
                    b"2<|endoftext|>"):
            self.assertEqual(completion(raw),"2")
        for raw in (b"",b"2\n3",b"Selected 2",b"2 [end of text] 3",b"\x1b[2J2",b"1\x002",b"22"):
            with self.assertRaises(ValueError):
                script(self.t,Options(),Fake(completion(raw)),self.cancel)

    def test_command(self):
        with tempfile.TemporaryDirectory() as d:
            exe=Path(d)/("llama-completion.exe" if os.name=="nt" else "llama-completion")
            exe.touch()
            model=Path(d)/"test.gguf"
            model.write_bytes(b"GGUF")
            with patch("engine.run",return_value=b"2\r\n") as stub:
                result=script(self.t,Options(),Llama(exe,model),self.cancel)
                args=stub.call_args.args[0]
                self.assertEqual(args[args.index("-n")+1],"1")
                self.assertEqual(args[args.index("--grammar")+1],"root ::= [1-3]")
                self.assertIn("--offline",args)
                self.assertIn("kaffe",result)
            with patch("engine.run") as stub:
                script(self.t,Options(humour=0),Llama(exe,model),self.cancel)
                stub.assert_not_called()

    def test_diagnostics(self):
        for msg,hint in ((b"No module named piper_tts","Piper missing"),(b"DLL load failed","DLL"),
                         (b"Invalid_Protobuf","ONNX"),(b"unknown error","code 1")):
            result=provider_error("Piper",1,b"C:\\private\\secret "+msg)
            self.assertIn(hint,result)
            self.assertNotIn("private",result)
        with self.assertRaisesRegex(ValueError,"Piper missing"):
            run([sys.executable,"-c","import sys;sys.exit('No module named piper_tts')"],
                self.cancel,5,name="Piper")
        # Windows pipes must deliver UTF-8 once across repeated communicate timeouts.
        data="Hønen læser højt.\n".encode()
        self.assertEqual(run([sys.executable,"-c",
            "import sys,time;time.sleep(.25);sys.stdout.buffer.write(sys.stdin.buffer.read())"],
            self.cancel,5,data),data)

    def test_voice_files(self):
        with tempfile.TemporaryDirectory() as d:
            model=Path(d)/"voice.onnx"
            voice=Piper(model)
            model.write_bytes(b"version https://git-lfs.github.com/spec/v1")
            with self.assertRaisesRegex(ValueError,"onnx.json"):
                voice.render("Hej",Options(),self.cancel)
            config=Path(str(model)+".json")
            config.write_text('{"language":{"code":"da_DK"},"phoneme_type":"espeak"}')
            with self.assertRaisesRegex(ValueError,"actual ONNX"):
                voice.render("Hej",Options(),self.cancel)
            model.write_bytes(b"fixture")
            with self.assertRaisesRegex(ValueError,"matching Danish"):
                voice.render("Hi",Options(lang="en"),self.cancel)
            data=io.BytesIO()
            with wave.open(data,"wb") as w:
                w.setparams((1,2,16000,0,"NONE",""))
                w.writeframes(bytes(32000))
            with patch("engine.run",return_value=data.getvalue()) as stub:
                self.assertEqual(voice.render("Hønen",Options(),self.cancel),data.getvalue())
                args=stub.call_args.args
                self.assertEqual(args[0][:6],[sys.executable,"-I","-X","utf8","-m","piper_tts"])
                self.assertEqual(args[3],"Hønen\n".encode())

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
