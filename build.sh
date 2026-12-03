#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
python3 tools/visual_assets.py
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -Ibuild -Isrc -c src/visual.cpp -o build/visual.o
cp third_party/webview2/WebView2Loader.dll build/
for part in playlist_tools navidrome lyrics; do
    "${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -Ibuild -Isrc -c "src/$part.cpp" -o "build/$part.o"
done
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -c src/pitch.cpp -o build/pitch.o
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -c src/roulette.cpp -o build/roulette.o
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -c src/cover.cpp -o build/cover.o
"${ZIG:-zig}" cc -target x86_64-windows-gnu -Os -s -DUNICODE -D_UNICODE -municode -Wl,--subsystem,windows -DOUTSIDE_SPEEX -DRANDOM_PREFIX=mantra -DFLOATING_POINT build/visual.o build/lyrics.o build/navidrome.o build/playlist_tools.o build/pitch.o build/roulette.o build/cover.o -lws2_32 -lbcrypt -liphlpapi -lcrypt32 -lwinhttp -lxmllite -lshlwapi -lgdiplus -lc++ src/main.c src/audio.c third_party/speex/resample.c mantra.rc -lole32 -luuid -lcomctl32 -lcomdlg32 -lshell32 -ladvapi32 -lgdi32 -ldwmapi -luser32 -o build/MANTRA.exe
