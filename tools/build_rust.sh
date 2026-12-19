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

# The host's settings, the same for every platform built. Cargo applies a target's settings (its
# CC_*, CFLAGS_* and CARGO_TARGET_*_ variables) to the host's own build tools too when the target
# is the host (linux-x64 here), so with them set only for that platform each switch between
# platforms rebuilt the host's tools and nearly everything after them (minutes each, every release).
if [ "$(uname -s)" = Linux ]; then
    host_arch=$(uname -m)
    host=$host_arch-unknown-linux-gnu
    host_flags="--target=$host_arch-linux-gnu"
    host_rustflags="-C link-arg=$host_flags -C link-arg=-fuse-ld=lld"
    host_sysroot=$(arch=$host_arch; . "$ROOT/tools/linux_sysroot.sh"; echo "$IMOQ_LINUX_SYSROOT")
    if [ -n "$host_sysroot" ]; then
        host_flags="$host_flags --sysroot=$host_sysroot"
        host_rustflags="$host_rustflags -C link-arg=--sysroot=$host_sysroot"
    fi
    host_key=$(echo "$host" | tr - _)
    host_cargo_key=CARGO_TARGET_$(echo "$host_key" | tr '[:lower:]' '[:upper:]')
    export "CC_$host_key=clang" "CXX_$host_key=clang++" "AR_$host_key=llvm-ar"
    export "CFLAGS_$host_key=$host_flags" "CXXFLAGS_$host_key=$host_flags" "${host_cargo_key}_LINKER=clang"
    export "${host_cargo_key}_RUSTFLAGS=$host_rustflags"
fi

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
