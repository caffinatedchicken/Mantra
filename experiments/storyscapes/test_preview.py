# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic cues and a real AAC decoder. Recognizer output is injected."""
import io
from pathlib import Path
import shutil
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
import wave
import preview as p


class TestPreview(unittest.TestCase):
    def test_context(self):
        story = [
            (1.3, "We entered the supermarket."),
            (4.7, "I remember when we entered the tavern."),
            (7, "If we entered the crypt we would die."),
            (10, "He said they stood in the forest."),
            (12, "We stood in the supermarket."),
            (14, "The crypt was black."),
            (16, "We walked into the forest or the crypt."),
            (18.2, "They stepped into the ancient forest."),
            (22, "She entered the tavern."),
            (26.8, "Then we entered the crypt."),
            (29, "We sailed on the open sea."),
        ]
        self.assertEqual(p.direct(story), [[2,"Supermarket"], [19,"Forest"], [22,"Tavern"],
                                           [27,"Crypt"], [29,"Ocean"]])
        self.assertEqual(p.direct([(12,"He walked into the forest.")],"Forest"), [])
        with self.assertRaises(ValueError):
            p.parse_output(b"[00:00:20.000 --> 00:00:02.000] test", 30)
        for name in ("https://example.invalid/a.m4b", "//server/share/a", r"\\server\a"):
            with self.assertRaises(ValueError):
                p.local(name)

    def test_window(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tool = Path(shutil.which("ffmpeg")).resolve()
            book = root/"private.m4b"
            subprocess.run([tool, "-v","error","-f","lavfi","-i","sine=frequency=340:duration=183",
                            "-c:a","aac","-f","mp4",book], check=True)
            folder=root/"cache"
            folder.mkdir()
            args = SimpleNamespace(book=book, ffmpeg=tool, model=book, whisper=tool,
                                   at=0, minutes=2, cache=folder, threads=2, gpu=False)
            def injected(_, data, duration):
                with wave.open(io.BytesIO(data)) as w:
                    self.assertEqual((w.getframerate(), w.getnchannels(), w.getsampwidth()), (16000,1,2))
                return p.parse_output(b"[00:00:00.000 --> 00:00:01.300] We entered the secret tavern.", duration)
            cues, stats = p.preview(args, injected)
            self.assertEqual(cues, [[2,"Tavern"]])
            self.assertEqual(stats["decoded_s"],120)
            self.assertEqual(len(list(folder.iterdir())),4)
            args.at=60
            self.assertEqual(p.preview(args,injected)[1]["hits"],2)
            args.at=0
            self.assertEqual(p.preview(args,None)[1]["hits"],4)
            for path in folder.iterdir():
                self.assertNotIn("secret",path.read_text())
                self.assertNotIn("private",path.read_text())
            target=folder/(p.edition(args)+"-0.json")
            target.write_text('{"length":30,"cues":[[12,"Invalid"]]}')
            with self.assertRaises(ValueError):
                p.preview(args, None)
            print("Synthetic window, recognizer stub only", stats)


if __name__=="__main__":
    unittest.main()
