#!/bin/bash
# Builds the FFmpeg the movie library needs (port/mpeg/), as static LGPL libraries: libavcodec
# with the decoders the disc's movies and their replacements use (MPEG-2 and PCM from the disc;
# H.264, HEVC, VP9, Opus, Vorbis, AAC, FLAC for movies in the asset overlay), libavformat to read
# those containers (Matroska/WebM, MP4/MOV, MPEG-PS) and write Matroska (--extract-movies: the
# disc's movies remuxed losslessly), libswresample for audio at the mixer's rate, libavutil.
#
#   tools/build_ffmpeg.sh linux|windows|linux-arm64   (linux-arm64: tools/fetch_arm64_sysroot.sh first)
#
# Source: third_party/ffmpeg (git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg third_party/ffmpeg)
# Output: third_party/ffmpeg-build/<target>/{include,lib}, which CMake picks up.
set -euo pipefail
target=${1:?linux, windows or linux-arm64}
root=$(cd "$(dirname "$0")/.." && pwd)
src=$root/third_party/ffmpeg
out=$root/third_party/ffmpeg-build/$target
work=$root/third_party/ffmpeg-build/work-$target
[ -f "$src/configure" ] || { echo "no FFmpeg source in $src" >&2; exit 1; }
# FFmpeg's configure can't build from or into a path with whitespace (nor take a sysroot or
# toolchain path with it in its flags): stop with that, not partway through.
case $root in
*[[:space:]]*) echo "FFmpeg can't be built under a path with spaces ($root): move or link the tree elsewhere" >&2; exit 1 ;;
esac

common=(
    --prefix="$out" --enable-static --disable-shared --enable-pic
    --disable-programs --disable-doc --disable-autodetect --disable-network --disable-everything
    --disable-avdevice --disable-swscale --disable-avfilter
    --enable-avformat --enable-swresample --enable-protocol=file
    --enable-decoder=mpeg2video,h264,hevc,vp9,opus,vorbis,aac,flac,pcm_s16le,pcm_s16be,pcm_f32le
    --enable-parser=mpegvideo,h264,hevc,vp9,opus,vorbis,aac,flac
    --enable-demuxer=matroska,mov,mpegps,mpegvideo,wav
    --enable-muxer=matroska
    --enable-bsf=vp9_superframe_split
    --disable-x86asm # no nasm needed (HD replacements decode slower in C, with threads)
    --disable-debug
)
case $target in
linux)
    extra=(--cc=clang --cxx=clang++ --extra-cflags=-march=x86-64-v2)
    ;;
linux-arm64)
    sysroot=$root/third_party/sysroot-arm64
    [ -f "$sysroot/usr/include/stdio.h" ] || { echo "no arm64 sysroot: run tools/fetch_arm64_sysroot.sh" >&2; exit 1; }
    extra=(--enable-cross-compile --target-os=linux --arch=aarch64 --cc=clang --cxx=clang++
        --extra-cflags="--target=aarch64-linux-gnu --sysroot=$sysroot -march=armv8-a"
        --extra-ldflags="--target=aarch64-linux-gnu --sysroot=$sysroot -fuse-ld=lld"
        --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib)
    ;;
windows)
    tc=$root/tools/toolchain/llvm-mingw/bin
    extra=(--enable-cross-compile --target-os=mingw32 --arch=x86_64 --cross-prefix="$tc/x86_64-w64-mingw32-"
        --cc="$tc/x86_64-w64-mingw32-clang" --enable-w32threads --extra-cflags=-march=x86-64-v2)
    ;;
*)
    echo "unknown target $target" >&2
    exit 1
    ;;
esac

rm -rf "$work"
mkdir -p "$work"
cd "$work"
"$src/configure" "${common[@]}" "${extra[@]}"
make -j"$(nproc)"
make install
echo "FFmpeg for $target in $out"
