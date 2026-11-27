#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
"${ZIG:-zig}" cc -target x86_64-windows-gnu -Os -s -DUNICODE -D_UNICODE -municode -Wl,--subsystem,windows src/main.c src/audio.c mantra.rc -lole32 -luuid -lcomdlg32 -lshell32 -ladvapi32 -lgdi32 -luser32 -o build/MANTRA.exe
