# Sourced by the Rust and FFmpeg builds. Keep host tools on the host libraries.
arch=${arch:-$(uname -m)}
IMOQ_LINUX_SYSROOT="$ROOT/third_party/sysroot-linux"
if [ "$arch" = aarch64 ]; then
    IMOQ_LINUX_SYSROOT=$IMOQ_LINUX_SYSROOT-arm64
fi
if [ -f "$IMOQ_LINUX_SYSROOT/usr/include/stdio.h" ]; then
    triple="$arch-linux-gnu"
    export PKG_CONFIG_SYSROOT_DIR="$IMOQ_LINUX_SYSROOT"
    export PKG_CONFIG_LIBDIR="$IMOQ_LINUX_SYSROOT/usr/lib/$triple/pkgconfig:$IMOQ_LINUX_SYSROOT/usr/share/pkgconfig:$IMOQ_LINUX_SYSROOT/usr/lib/pkgconfig"
    export PKG_CONFIG_PATH="" PKG_CONFIG_ALLOW_CROSS=1
elif [ "$arch" = "$(uname -m)" ]; then
    IMOQ_LINUX_SYSROOT=""
else
    echo "Missing $IMOQ_LINUX_SYSROOT. Run bash tools/fetch_linux_sysroot.sh $arch" >&2
    exit 1
fi
