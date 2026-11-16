#!/bin/bash
# Builds the minimal FFmpeg the movie decoder library needs (port/mpeg/): libavcodec with only
# the MPEG-2 video decoder and parser, and libavutil, as static LGPL libraries.
#
#   tools/build_ffmpeg.sh linux|windows
#
# Source: third_party/ffmpeg (git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg third_party/ffmpeg)
# Output: third_party/ffmpeg-build/<target>/{include,lib}, which CMake picks up.
set -euo pipefail
target=${1:?linux or windows}
root=$(cd "$(dirname "$0")/.." && pwd)
src=$root/third_party/ffmpeg
out=$root/third_party/ffmpeg-build/$target
work=$root/third_party/ffmpeg-build/work-$target
[ -f "$src/configure" ] || { echo "no FFmpeg source in $src" >&2; exit 1; }

common=(
    --prefix="$out" --enable-static --disable-shared --enable-pic
    --disable-programs --disable-doc --disable-autodetect --disable-network --disable-everything
    --disable-avdevice --disable-avformat --disable-swscale --disable-swresample --disable-avfilter
    --enable-decoder=mpeg2video --enable-parser=mpegvideo
    --disable-x86asm # no nasm needed; 640x448 MPEG-2 decodes fast enough in C
    --disable-debug --extra-cflags=-march=x86-64-v2
)
case $target in
linux)
    extra=(--cc=clang --cxx=clang++)
    ;;
windows)
    tc=$root/tools/toolchain/llvm-mingw/bin
    extra=(--enable-cross-compile --target-os=mingw32 --arch=x86_64 --cross-prefix="$tc/x86_64-w64-mingw32-"
        --cc="$tc/x86_64-w64-mingw32-clang" --enable-w32threads)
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
