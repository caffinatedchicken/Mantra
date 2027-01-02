#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
out="$PWD/build"
(cd src/sharesmb && CGO_ENABLED=1 GOOS=windows GOARCH=amd64 CC=x86_64-w64-mingw32-gcc go build -mod=mod -trimpath -buildmode=c-shared -ldflags="-s -w -extldflags=-Wl,--out-implib,$out/libmantrashare.a" -o "$out/MantraShare.dll" .)
python3 tools/share-source.py
python3 tools/visual_assets.py
x86_64-w64-mingw32-gcc -std=c11 -O2 -s -municode -static src/visual_worker.c -lm -o build/visual-worker.exe
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -Ibuild -Isrc -c src/visual.cpp -o build/visual.o
cp third_party/webview2/WebView2Loader.dll build/
python3 tools/build-hearing.py --windows
python3 tools/build-brain.py --windows
for part in playlist_tools navidrome lyrics listening story_hearing; do
    "${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -Ibuild -Isrc -c "src/$part.cpp" -o "build/$part.o"
done
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -c src/pitch.cpp -o build/pitch.o
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -c src/roulette.cpp -o build/roulette.o
"${ZIG:-zig}" c++ -std=c++17 -target x86_64-windows-gnu -Os -c src/cover.cpp -o build/cover.o
"${ZIG:-zig}" cc -target x86_64-windows-gnu -Os -s -DUNICODE -D_UNICODE -municode -Wl,--subsystem,windows -DOUTSIDE_SPEEX -DRANDOM_PREFIX=mantra -DFLOATING_POINT build/visual.o build/story_hearing.o build/listening.o build/lyrics.o build/navidrome.o build/playlist_tools.o build/pitch.o build/roulette.o build/cover.o -lws2_32 -lbcrypt -liphlpapi -lcrypt32 -lwinhttp -lxmllite -lshlwapi -lgdiplus -lc++ src/main.c src/audio.c third_party/speex/resample.c mantra.rc build/libmantrashare.a -lole32 -luuid -lcomctl32 -lcomdlg32 -lshell32 -ladvapi32 -luserenv -lgdi32 -ldwmapi -lwtsapi32 -luser32 -o build/MANTRA.exe
