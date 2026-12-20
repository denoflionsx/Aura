#!/bin/bash
# Static LGPL libraries for the movie decoder. See docs/building.md.
set -euo pipefail
target=${1:?linux, windows, linux-arm64, windows-arm64 or android}
case "$target" in
    linux|windows)
        if [[ $(uname -m) == aarch64 ]]; then
            target+=-arm64
        fi
        ;;
    windows-x64|linux-x64) target=${target%-x64} ;;
    windows-arm64|linux-arm64|android) ;;
    *) echo "Unknown target: $target" >&2; exit 1 ;;
esac
arch=x86_64
cpu_flags=-march=x86-64-v2
if [[ $target == *-arm64 || $target == android ]]; then
    arch=aarch64
    cpu_flags=-march=armv8-a
fi
root=$(cd "$(dirname "$0")/.." && pwd)
src=$root/third_party/ffmpeg
out=$root/third_party/ffmpeg-build/$target
[ -f "$src/configure" ] || { echo "no FFmpeg source in $src" >&2; exit 1; }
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
    linux*)
        ROOT=$root
        . "$root/tools/linux_sysroot.sh"
        extra=(--arch="$arch" --target-os=linux --cc=clang --cxx=clang++ --ar=llvm-ar --ranlib=llvm-ranlib --nm=llvm-nm --strip=llvm-strip)
        if [[ $arch != "$(uname -m)" ]]; then
            extra+=(--enable-cross-compile)
        fi
        if [[ -n $IMOQ_LINUX_SYSROOT ]]; then
            extra+=(--sysroot="$IMOQ_LINUX_SYSROOT")
        fi
        extra+=(--extra-cflags="--target=$arch-linux-gnu $cpu_flags" --extra-ldflags="--target=$arch-linux-gnu -fuse-ld=lld")
        ;;
    android) # (tools/fetch_android.sh's NDK)
        prefix=${ANDROID_TOOLS:-$HOME/tools/android}/ndk/toolchains/llvm/prebuilt/linux-x86_64/bin
        extra=(--enable-cross-compile --target-os=android --arch="$arch" --cc="$prefix/aarch64-linux-android29-clang"
            --ar="$prefix/llvm-ar" --ranlib="$prefix/llvm-ranlib" --nm="$prefix/llvm-nm" --strip="$prefix/llvm-strip"
            --extra-cflags="$cpu_flags")
        ;;
    windows*)
        prefix=$root/tools/toolchain/llvm-mingw/bin/$arch-w64-mingw32-
        extra=(--enable-cross-compile --target-os=mingw32 --arch="$arch" --cross-prefix="$prefix"
            --cc="${prefix}clang" --enable-w32threads --extra-cflags="$cpu_flags")
        ;;
esac

mkdir -p "$out"
work=$(mktemp -d "$root/third_party/ffmpeg-build/work-$target.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
cd "$work"
"$src/configure" "${common[@]}" "${extra[@]}"
make -j"${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}"
make install
echo "FFmpeg for $target in $out"
