#!/bin/sh
# Builds IMOQ Studio (studio/: the data modding tool) for Linux and Windows x64, into
# studio/target/{release,x86_64-pc-windows-gnullvm/release}. Needs Rust (tools/fetch_rust.sh on
# the online branches, or rustup) and, for Windows, llvm-mingw (tools/fetch_toolchain.sh).
#   tools/build_studio.sh [linux|windows]   (both by default)
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PATH="$HOME/.cargo/bin:$ROOT/tools/toolchain/llvm-mingw/bin:$PATH"
export PATH
cd "$ROOT/studio"

what="${1:-both}"
if [ "$what" = linux ] || [ "$what" = both ]; then
    # Against the Debian 13 sysroot when it's here (glibc 2.41: runs on older distributions too).
    ( . "$ROOT/tools/linux_sysroot.sh" && cargo build --release )
    echo "Linux: $ROOT/studio/target/release/imoq_studio"
fi
if [ "$what" = windows ] || [ "$what" = both ]; then
    cargo build --release --target x86_64-pc-windows-gnullvm
    echo "Windows: $ROOT/studio/target/x86_64-pc-windows-gnullvm/release/imoq_studio.exe"
fi
