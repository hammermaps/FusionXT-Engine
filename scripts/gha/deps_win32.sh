#!/bin/bash

. scripts/lib.sh

# not checked out by default, needed for --enable-tui
git submodule update --init --checkout 3rdparty/maintui || die

curl -L "https://github.com/libsdl-org/SDL/releases/download/release-$SDL3_VERSION/SDL3-devel-$SDL3_VERSION-VC.zip" -o SDL3.zip
7z x SDL3.zip
mv "SDL3-$SDL3_VERSION" SDL3_VC

curl -L https://github.com/FWGS/potential-meme/releases/download/prebuilts/mingw-w64-x86_64-pkgconf-1.2.3.0-1-any.pkg.tar.zst -o pkgconf.tar.zst
7z x pkgconf.tar.zst
7z x pkgconf.tar
rm pkgconf.tar*
mv mingw64 pkgconf

FFMPEG_ARCHIVE=$(get_ffmpeg_archive)
curl -L "https://github.com/FWGS/FFmpeg-Builds/releases/download/latest/$FFMPEG_ARCHIVE.zip" -o ffmpeg.zip
if [ -f ffmpeg.zip ]; then
	7z x ffmpeg.zip
	mv "$FFMPEG_ARCHIVE" ffmpeg
fi
