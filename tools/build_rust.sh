#!/bin/sh
# Usage: sh tools/build_rust.sh PROJECT [linux|windows|linux-arm64|windows-arm64|both|all]
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
export PATH="$HOME/.cargo/bin:$ROOT/tools/toolchain/llvm-mingw/bin:$PATH"
project=$1
platform=${2:-both}
case "$platform" in
    both) set -- linux windows ;;
    all) set -- linux-x64 windows-x64 linux-arm64 windows-arm64 ;;
    *) set -- "$platform" ;;
esac
cd "$ROOT/$project"

for platform do
    (
        case "$platform" in
            linux|windows) arch=$(uname -m) ;;
            linux-x64|windows-x64) arch=x86_64 ;;
            linux-arm64|windows-arm64) arch=aarch64 ;;
            *) echo "Unknown target: $platform" >&2; exit 1 ;;
        esac
        case "$platform" in
            linux*)
                target=$arch-unknown-linux-gnu
                . "$ROOT/tools/linux_sysroot.sh"
                compiler=clang
                cxx=clang++
                ar=llvm-ar
                flags="--target=$arch-linux-gnu"
                rustflags="-C link-arg=$flags -C link-arg=-fuse-ld=lld"
                if [ -n "$IMOQ_LINUX_SYSROOT" ]; then
                    flags="$flags --sysroot=$IMOQ_LINUX_SYSROOT"
                    rustflags="$rustflags -C link-arg=--sysroot=$IMOQ_LINUX_SYSROOT"
                fi
                ;;
            windows*)
                target=$arch-pc-windows-gnullvm
                compiler=$arch-w64-mingw32-clang
                cxx=$compiler++
                ar=$arch-w64-mingw32-ar
                flags=""
                rustflags="-C target-feature=+crt-static"
                ;;
        esac
        key=$(echo "$target" | tr - _)
        cargo_key=CARGO_TARGET_$(echo "$key" | tr '[:lower:]' '[:upper:]')
        export "CC_$key=$compiler" "CXX_$key=$cxx" "AR_$key=$ar"
        export "CFLAGS_$key=$flags" "CXXFLAGS_$key=$flags" "${cargo_key}_LINKER=$compiler"
        export "${cargo_key}_RUSTFLAGS=$rustflags"
        set -- --release --locked --target "$target"
        if [ "$project" = mmo ]; then
            set -- "$@" --offline -p imoq_mmo -p imoq_net -p imoq_mmo_bot --bins
        fi
        cargo build "$@"
    )
done
