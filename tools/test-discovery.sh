#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cc -std=c11 -O2 tests/soundscape.c -lm -o "$out/soundscape"
"$out/soundscape"
cc -std=c11 -O2 tests/world.c -lm -o "$out/world"
"$out/world"
cc -std=c11 -O2 tests/story.c -lm -o "$out/story"
"$out/story"
cc -std=c11 -O2 tests/story_suggest.c -o "$out/story_suggest"
"$out/story_suggest"
cc -std=c11 -O2 tests/story_transcript.c -o "$out/story_transcript"
"$out/story_transcript"
c++ -x c++ -std=c++17 -O2 tests/story_transcript.c -o "$out/story_transcript_cpp"
"$out/story_transcript_cpp"
cc -std=c11 -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all tests/story_transcript.c -o "$out/story_transcript_san"
"$out/story_transcript_san"
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all tests/story_hearing.cpp -ldl -o "$out/story_hearing"
"$out/story_hearing" "$out/hearing.db" "$out/hearing.wav"
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all tests/story_brain.cpp -ldl -o "$out/story_brain"
"$out/story_brain" "$out/brain.db" tests/brain_cases.txt
c++ -std=c++17 tests/story_store.cpp -ldl -o "$out/story_store"
"$out/story_store" "$out/scores.db"
for test in book shelf metadata_results metadata_fetch brainz_retry lyrics_text; do
    c++ -std=c++17 "tests/$test.cpp" -o "$out/$test"
    "$out/$test"
done
c++ -std=c++17 tests/folder_hints.cpp -o "$out/folder_hints"
"$out/folder_hints"
printf '#define DR_FLAC_IMPLEMENTATION\n#include "third_party/dr_flac.h"\n' | cc -O2 -I. -x c -c - -o "$out/flac.o"
for test in discovery roulette_close roulette roulette_remote; do
    c++ -std=c++17 -O2 -pthread "tests/$test.cpp" src/roulette.cpp "$out/flac.o" -o "$out/$test"
done
for folder in Vinyl CD Other; do
    mkdir -p "$out/music/$folder"
    genre=Metal
    if [ "$folder" = Other ]; then genre=Jazz; fi
    ffmpeg -loglevel error -f lavfi -i anullsrc -t 0.1 -metadata album="Same Album" -metadata artist="Test Artist" -metadata genre="$genre" -metadata media="$folder" -metadata tracknumber=1 -metadata tracktotal=1 "$out/music/$folder/01.flac"
done
"$out/discovery"
"$out/roulette_close"
"$out/roulette" "$out/music"
"$out/roulette_remote" "$out/music"
c++ -std=c++17 tests/listening.cpp -ldl -o "$out/listening"
"$out/listening" "$out/history.db"
if command -v node >/dev/null; then
    node tests/lyrics.js
    if command -v google-chrome >/dev/null; then node tests/lyrics_layout.js; fi
fi
