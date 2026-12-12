#!/bin/sh
# llvm-mingw builds both Windows targets on Linux.
set -eu

version=20261202
case $(uname -m) in
    x86_64) host=x86_64; digest=a6e2251b0e80035795726afe6b8f5be7c095826ff28434188ce18c4b82f0802b ;;
    aarch64|arm64) host=aarch64; digest=b2cf20bc5e8ca2a1c9a15b4d060ab8de51cde47df4c98dd3eb4e7fab755bf4b7 ;;
    *) echo "llvm-mingw needs an x64 or ARM64 Linux host" >&2; exit 1 ;;
esac
name="llvm-mingw-$version-ucrt-ubuntu-22.04-$host"
url="https://github.com/mstorsjo/llvm-mingw/releases/download/$version/$name.tar.xz"
dest="$(cd "$(dirname "$0")" && pwd)/toolchain"
mkdir -p "$dest"
cd "$dest"
if [ ! -x "$name/bin/aarch64-w64-mingw32-clang++" ] || [ ! -x "$name/bin/x86_64-w64-mingw32-clang++" ]; then
    archive=$(mktemp ./llvm-mingw.XXXXXXXX)
    trap 'rm -f "$archive"' EXIT
    curl -fL --retry 3 -o "$archive" "$url"
    echo "${LLVM_MINGW_SHA256:-$digest}  $archive" | sha256sum -c -
    tar -xf "$archive"
fi
ln -sfnT "$name" llvm-mingw
llvm-mingw/bin/clang --version | head -n 1
