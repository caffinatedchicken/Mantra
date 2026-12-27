# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the real packaged helper, independently of the transcriber/UI fixture."""
import array
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import wave


def run(exe, cwd, *args):
    subprocess.run([exe, *args], cwd=cwd, check=True, timeout=30)


def main(helper, generator):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        # Only synthetic PCM/AAC. The independent encoder writes the input;
        # the shipped, deliberately restricted FFmpeg must decode it itself.
        run(generator, folder, "-nostdin", "-v", "error", "-f", "lavfi",
            "-i", "sine=frequency=440:sample_rate=44100:duration=3.2",
            "-ac", "2", "-c:a", "aac", "-f", "mp4", "source0.media")
        # Match story_hearing.cpp: a first chunk and a later chunk with
        # one-second preroll, followed by mono 16 kHz signed 16-bit WAV.
        for seek, preroll, duration, frames in (
            ("0.000", "0.000", "1.250", 20000),
            ("0.500", "1.000", "0.750", 12000),
        ):
            run(helper, folder, "-nostdin", "-v", "error", "-xerror", "-n",
                "-protocol_whitelist", "file", "-f", "mov", "-ss", seek,
                "-i", "source0.media", "-ss", preroll, "-t", duration,
                "-map", "0:a:0", "-vn", "-sn", "-dn", "-map_metadata", "-1",
                "-map_metadata:s:a", "-1", "-map_chapters", "-1",
                "-ac", "1", "-ar", "16000", "-c:a", "pcm_s16le", "speech.wav")
            output = folder / "speech.wav"
            with wave.open(str(output), "rb") as wav:
                assert (wav.getnchannels(), wav.getframerate(), wav.getsampwidth(),
                        wav.getcomptype()) == (1, 16000, 2, "NONE"), wav.getparams()
                assert wav.getnframes() == frames, wav.getparams()
                samples = array.array("h", wav.readframes(frames))
                if sys.byteorder != "little":
                    samples.byteswap()
                assert len(samples) == frames and max(map(abs, samples)) > 100
            output.unlink()
        print("PASS Story Engine FFmpeg AAC/M4B to 16 kHz mono PCM WAV, including preroll")


if __name__ == "__main__":
    if len(sys.argv) > 2:
        fixture = os.path.abspath(sys.argv[2])
    else:
        import imageio_ffmpeg
        fixture = imageio_ffmpeg.get_ffmpeg_exe()
    main(os.path.abspath(sys.argv[1]), fixture)
