#!/bin/sh
# Build the standalone Album Forge helper on Ubuntu using MinGW-w64.
set -eu
root=$(pwd)
output="$root/build"
sources="$output/ffmpeg-source"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$sources" "$work/prefix"
cd "$work"
fetch() {
    if ! { curl --fail --location --silent --show-error --retry 3 "$2" -o "$sources/$1" &&
           echo "$3  $sources/$1" | sha256sum --check; }; then
        # The portable release carries the exact corresponding source archive.
        # Extract only that member and apply the original pin before unpacking.
        [ "$1" = zlib-1.3.2.tar.gz ] || return 1
        curl --fail --location --silent --show-error --retry 3 \
            https://github.com/caffinatedchicken/Mantra/releases/download/v0.47/MANTRA-0.47-Windows-x64.zip -o prior.zip
        unzip -p prior.zip "ffmpeg-source/$1" > "$sources/$1"
        echo "$3  $sources/$1" | sha256sum --check
    fi
    tar xf "$sources/$1"
}
fetch ffmpeg-8.1.4.tar.xz https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz 8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac
fetch lame-3.100.tar.gz https://deb.debian.org/debian/pool/main/l/lame/lame_3.100.orig.tar.gz ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e
fetch zlib-1.3.2.tar.gz https://zlib.net/fossils/zlib-1.3.2.tar.gz bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16
host=x86_64-w64-mingw32
prefix="$work/prefix"
jobs=$(nproc)
(cd zlib-1.3.2 && CHOST="$host" CC="$host-gcc" ./configure --static --prefix="$prefix" && make -j"$jobs" && make install)
(cd lame-3.100 && ./configure --host="$host" --prefix="$prefix" --disable-shared --enable-static --disable-frontend --disable-decoder && make -j"$jobs" && make install)
cd ffmpeg-8.1.4
PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig" ./configure --arch=x86_64 --target-os=mingw32 --cross-prefix="$host-" \
    --enable-cross-compile --pkg-config=pkg-config --pkg-config-flags=--static \
    --extra-cflags="-I$prefix/include" --extra-ldflags="-L$prefix/lib -static" \
    --disable-autodetect --disable-network --disable-everything --disable-doc --disable-debug \
    --disable-x86asm --disable-ffplay --disable-ffprobe --enable-ffmpeg --enable-zlib --enable-libmp3lame \
    --enable-protocol=file --enable-demuxer=flac,mp3,image2,wav,mov,matroska,mpegts --enable-muxer=flac,mp3,ffmetadata,wav \
    --enable-parser=flac,mpegaudio,png,mjpeg,aac,opus,vorbis \
    --enable-decoder=flac,mp3,mp3float,png,mjpeg,aac,opus,vorbis,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le \
    --enable-encoder=flac,libmp3lame,pcm_s16le --enable-filter=aresample
make -j"$jobs" ffmpeg.exe
"$host-strip" -o "$output/ffmpeg.exe" ffmpeg.exe
cp COPYING.LGPLv2.1 "$sources/FFmpeg-COPYING.txt"
cp LICENSE.md "$sources/FFmpeg-LICENSE.md"
cp ../lame-3.100/COPYING "$sources/LAME-COPYING.txt"
cp ../lame-3.100/LICENSE "$sources/LAME-LICENSE.txt"
cp ../zlib-1.3.2/LICENSE "$sources/zlib-LICENSE.txt"
cp "$root/tools/ffmpeg-windows.sh" "$sources/"
