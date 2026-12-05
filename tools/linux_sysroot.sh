# Sourced by the Linux x64 builds outside CMake (tools/build_ffmpeg.sh linux, tools/build_studio.sh,
# tools/build_launcher.sh): when third_party/sysroot-linux is here (tools/fetch_linux_sysroot.sh:
# Debian 13, glibc 2.41), they compile and link against it, as the linux-release presets do, so
# what's built runs on distributions older than the build machine. Without it they use the
# build machine's own libraries (and tools/package.py refuses the result: too new a glibc).
#   . tools/linux_sysroot.sh   (ROOT set to the tree first)
# Sets IMOQ_LINUX_SYSROOT (empty when there's none) and, with one, Cargo's and the cc crate's
# variables for the x86_64-unknown-linux-gnu target and pkg-config's.
IMOQ_LINUX_SYSROOT=""
if [ -f "$ROOT/third_party/sysroot-linux/usr/include/stdio.h" ]; then
    IMOQ_LINUX_SYSROOT="$ROOT/third_party/sysroot-linux"
    CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_LINKER=clang
    CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_RUSTFLAGS="-C link-arg=--target=x86_64-linux-gnu -C link-arg=--sysroot=$IMOQ_LINUX_SYSROOT -C link-arg=-fuse-ld=lld"
    CC_x86_64_unknown_linux_gnu=clang
    CXX_x86_64_unknown_linux_gnu=clang++
    CFLAGS_x86_64_unknown_linux_gnu="--target=x86_64-linux-gnu --sysroot=$IMOQ_LINUX_SYSROOT"
    CXXFLAGS_x86_64_unknown_linux_gnu="--target=x86_64-linux-gnu --sysroot=$IMOQ_LINUX_SYSROOT"
    PKG_CONFIG_SYSROOT_DIR="$IMOQ_LINUX_SYSROOT"
    PKG_CONFIG_LIBDIR="$IMOQ_LINUX_SYSROOT/usr/lib/x86_64-linux-gnu/pkgconfig:$IMOQ_LINUX_SYSROOT/usr/share/pkgconfig:$IMOQ_LINUX_SYSROOT/usr/lib/pkgconfig"
    PKG_CONFIG_PATH=""
    export CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_LINKER CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_RUSTFLAGS
    export CC_x86_64_unknown_linux_gnu CXX_x86_64_unknown_linux_gnu CFLAGS_x86_64_unknown_linux_gnu CXXFLAGS_x86_64_unknown_linux_gnu
    export PKG_CONFIG_SYSROOT_DIR PKG_CONFIG_LIBDIR PKG_CONFIG_PATH
else
    echo "note: no third_party/sysroot-linux (tools/fetch_linux_sysroot.sh): built against this machine's glibc" >&2
fi
