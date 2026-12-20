#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline, single-window research worker. Never launched by MANTRA.

Explicit local binaries, English narration and an unprotected local book only.
stdout contains World Forge timeline lines, stderr contains aggregate timings.
"""
import argparse
import ctypes
import hashlib
import io
import json
import math
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile
import time
import wave

PLACES = {
    "Forest": r"forest|woods|woodland",
    "Tavern": r"tavern|inn|pub",
    "Supermarket": r"supermarket|grocery store|grocery aisle",
    "Crypt": r"crypt|catacombs|burial chamber",
    "Ocean": r"ocean|open sea|high seas",
}
# Require positive evidence. An uncertain line cannot replace a known location.
EXCLUDE = re.compile(r"""\b(if|might|could|would|should|will|going to|tomorrow|once|used to|ago|yesterday|not|never|dream\w*|recall\w*|remember\w*|imagin\w*|memory|flashback|thought|said|told|asked|whispered|described|mentioned|heard about|left|leaving|outside|towards?)\b|n't\b|["“”]""")
ARRIVAL = re.compile(r"\b(?:entered|arrived (?:in|at)|stepped into|walked into|were in|stood in|found ourselves in|sailed (?:onto|on)|crossed into) (?:the |a |an )?(?:[a-z]+ ){0,2}$")
LINE = re.compile(r"^\[(\d+:\d\d:\d\d[.,]\d{3}) --> (\d+:\d\d:\d\d[.,]\d{3})\]\s*(.+)$")
BLOCK = 30
VERSION = 1


def direct(lines, scene=None):
    """Emit only at the end of the phrase. Keep scene across uncertain lines."""
    cues = []
    for end, line in lines:
        text = line.casefold()
        if EXCLUDE.search(text):
            continue
        places = [(name, match.start()) for name, words in PLACES.items()
                  if (match := re.search(r"\b(?:" + words + r")\b", text))]
        if len(places) != 1:
            continue
        name, start = places[0]
        if scene != name and ARRIVAL.search(text[:start]):
            scene = name
            cues.append([math.ceil(end), name])
    return cues


def seconds(stamp):
    h, m, s = stamp.replace(",", ".").split(":")
    return int(h)*3600 + int(m)*60 + float(s)


def parse_output(output, length):
    lines = []
    for raw in output.decode("utf8", errors="replace").splitlines():
        if not raw.strip():
            continue
        match = LINE.fullmatch(raw.strip())
        if not match:
            raise ValueError("Unexpected recognizer output")
        start, end = map(seconds, match.groups()[:2])
        if not 0 <= start <= end <= length + .5 or (lines and end < lines[-1][0]):
            raise ValueError("Invalid recognizer timestamps")
        lines.append((min(end, length), match[3]))
    return lines


def local(name, folder=False):
    # Reject remote shares, alternate data streams and symbolic/reparse paths
    # before accessing them. The caller must use a genuinely local fixed drive.
    raw = os.fspath(name)
    if raw.startswith(("\\", "//")) or "://" in raw or ".." in Path(raw).parts:
        raise ValueError("Local path required")
    p = Path(os.path.abspath(raw))
    if os.name == "nt":
        if not re.fullmatch(r"[a-zA-Z]:", p.drive) or ":" in str(p)[2:]:
            raise ValueError("Not a drive path")
        if ctypes.windll.kernel32.GetDriveTypeW(str(p.anchor)) != 3:
            raise ValueError("Local fixed drive required")
    for item in [*reversed(p.parents), p]:
        info = item.lstat()
        if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x1400:
            raise ValueError("Offline or linked path")
    if not (p.is_dir() if folder else p.is_file()):
        raise ValueError("Local file or directory required")
    return p


def run(cmd, data=None):
    # No shell, transcript file, network endpoint, or download option.
    return subprocess.run(cmd, input=data, capture_output=True, check=True,
                          timeout=300, cwd=Path(cmd[0]).parent).stdout


def decode(ffmpeg, book, at):
    raw = run([ffmpeg, "-nostdin", "-v", "error", "-protocol_whitelist", "file",
               "-ss", str(at), "-f", "mov", "-i", book, "-map", "0:a:0", "-vn",
               "-sn", "-dn", "-t", str(BLOCK), "-ac", "1", "-ar", "16000",
               "-f", "s16le", "-"])
    if not raw:
        return b"", 0
    if len(raw) > BLOCK*32000 or len(raw) % 2:
        raise ValueError("PCM length")
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as w:
        w.setparams((1, 2, 16000, 0, "NONE", "NONE"))
        w.writeframes(raw)
    return buffer.getvalue(), len(raw)/32000


def recognize(args, audio, length):
    cmd = [args.whisper, "-m", args.model, "-l", "en", "-t", str(args.threads), "-np"]
    if not args.gpu:
        cmd.append("-ng")
    return parse_output(run(cmd + ["-f", "-"], audio), length)


def edition(args):
    # Local-only cache key. Do not copy this identifier to a public manifest.
    h = hashlib.sha256(f"MANTRA-local-{VERSION}-{args.gpu}-{args.threads}".encode())
    for item in (args.book, args.model, args.whisper, args.ffmpeg):
        st = item.stat()
        h.update(str((st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns)).encode())
        with item.open("rb") as f:
            h.update(f.read(65536))
            f.seek(max(st.st_size-65536, 0))
            h.update(f.read(65536))
    return h.hexdigest()


def read_block(path, start):
    if not os.path.lexists(path):
        return None
    local(path)
    if path.stat().st_size > 8192:
        raise ValueError("Cache limit")
    data = json.loads(path.read_bytes())
    if not isinstance(data, dict) or set(data) != {"length", "cues"}:
        raise ValueError("Cache fields")
    duration, cues = data["length"], data["cues"]
    if not 0 <= duration <= BLOCK or not isinstance(cues, list) or len(cues)>BLOCK:
        raise ValueError("Cache format")
    previous = start
    for at, name in cues:
        if type(at) is not int or not previous < at <= start + math.ceil(duration) or name not in PLACES:
            raise ValueError("Cache cue")
        previous = at
    return data


def write_block(path, data):
    fd, tmp = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="ascii") as f:
            json.dump(data, f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def preview(args, asr=recognize):
    key = edition(args)
    totals = dict(decoded_s=0, decode_s=0, asr_s=0, analysis_s=0, hits=0)
    # Cache source-time windows independent of speed. Read contiguous cached
    # history only. An unknown gap after a seek breaks continuity.
    start = args.at // BLOCK * BLOCK
    end = args.at + args.minutes*60
    def path(t):
        return args.cache / f"{key}-{t}.json"
    cues = []
    for t in range(start-BLOCK, -1, -BLOCK):
        past = read_block(path(t), t)
        if not past:
            break
        if past["cues"]:
            cues.append(past["cues"][-1])
            break
    for t in range(start, end, BLOCK):
        data = read_block(path(t), t)
        if data is None:
            before = time.perf_counter()
            audio, length = decode(args.ffmpeg, args.book, t)
            decoded = time.perf_counter()
            if not length:
                break
            lines = asr(args, audio, length)
            recognized = time.perf_counter()
            # Cache standalone cues. Do not depend on order of window requests.
            found = {max(1, at)+t: name for at, name in direct(lines)}
            data = dict(length=length, cues=list(map(list, sorted(found.items()))))
            totals["analysis_s"] += time.perf_counter() - recognized
            totals["asr_s"] += recognized - decoded
            totals["decode_s"] += decoded - before
            totals["decoded_s"] += length
            del lines, audio
            write_block(path(t), data)
        else:
            totals["hits"] += 1
        for at, name in data["cues"]:
            if at <= end and (not cues or cues[-1][1] != name):
                cues.append([at, name])
        if data["length"] < BLOCK:
            break
    if edition(args) != key:
        raise ValueError("Source changed")
    return cues, totals


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("book", "ffmpeg", "whisper", "model", "cache"):
        parser.add_argument("--"+name, required=True)
    parser.add_argument("--at", type=int, default=0, help="source seconds")
    parser.add_argument("--minutes", type=int, choices=range(2, 6), default=2)
    parser.add_argument("--threads", type=int, choices=range(1, 9), default=2)
    parser.add_argument("--gpu", action="store_true")
    args = parser.parse_args()
    for key in ("book", "ffmpeg", "whisper", "model", "cache"):
        setattr(args, key, local(getattr(args, key), key=="cache"))
    if args.book.suffix.lower() not in {".m4b", ".m4a"} or not 0<=args.at<604800:
        raise ValueError("Invalid local audiobook or position")
    if os.name=="nt" and any(p.suffix.lower()!=".exe" for p in (args.ffmpeg,args.whisper)):
        raise ValueError("Native tools required")
    cues, stats = preview(args)
    for t, name in cues:
        print(f"{t//3600:02}:{t//60%60:02}:{t%60:02}={name},75")
    print(json.dumps(stats), file=sys.stderr)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError):
        sys.exit("Preview failed. Check native tools, local model, cache, source and timestamps.")
