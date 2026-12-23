#!/bin/bash
# Debian 13 headers and runtime libraries for Clang and SDL.
set -euo pipefail
case ${1:-$(uname -m)} in
    x86_64|amd64|x64) arch=amd64; suffix= ;;
    aarch64|arm64) arch=arm64; suffix=-arm64 ;;
    *) echo "usage: bash tools/fetch_linux_sysroot.sh [x64|arm64]" >&2; exit 1 ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
out=$root/third_party/sysroot-linux$suffix
work=$out-debs
mirror=${DEBIAN_MIRROR:-https://deb.debian.org/debian}
suite=trixie

packages=(
    libc6 libc6-dev linux-libc-dev libcrypt1 libcrypt-dev
    libgcc-s1 libgcc-14-dev libstdc++6 libstdc++-14-dev libasan8 libtsan2 libubsan1 liblsan0 libatomic1 libitm1 libhwasan0
    libx11-6 libx11-dev x11proto-dev libxau6 libxau-dev libxdmcp6 libxdmcp-dev libxcb1 libxcb1-dev
    libxext6 libxext-dev libxrandr2 libxrandr-dev libxrender1 libxrender-dev libxcursor1 libxcursor-dev
    libxi6 libxi-dev libxfixes3 libxfixes-dev libxss1 libxss-dev libxinerama1 libxinerama-dev libxtst6 libxtst-dev
    libxkbcommon0 libxkbcommon-dev
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libwayland-server0 libwayland-dev wayland-protocols
    libdecor-0-0 libdecor-0-dev
    libdrm2 libdrm-dev libgbm1 libgbm-dev libegl1 libegl-dev libgl1 libgl-dev libglvnd0 libglx0 libopengl0
    libasound2t64 libasound2-dev libpulse0 libpulse-dev libpipewire-0.3-0t64 libpipewire-0.3-dev libspa-0.2-dev
    libudev1 libudev-dev libdbus-1-3 libdbus-1-dev
    libsystemd0 libsystemd-dev libcap2 libcap-dev # (dbus-1.pc needs libsystemd's: without it SDL has no D-Bus)
    libffi8 libffi-dev
)

if [ "$arch" = amd64 ]; then
    packages+=(libquadmath0)
fi

mkdir -p "$work"
cd "$work"
echo "Debian $suite $arch package index..."
index=main/binary-$arch/Packages.xz
curl -fsSL --retry 3 "$mirror/dists/$suite/Release" -o Release
curl -fsSL --retry 3 "$mirror/dists/$suite/$index" -o Packages.xz
awk -v file="$index" 'length($1)==64 && $3==file {print $1, " Packages.xz"}' Release | sha256sum -c -
python3 -I - "${packages[@]}" > files.txt <<'EOF'
import lzma
import sys

wanted = set(sys.argv[1:])
with lzma.open("Packages.xz", "rt", encoding="utf-8") as index:
    for line in index:
        if line.startswith("Package: "):
            package = line.split()[1]
        elif package in wanted:
            if line.startswith("Filename: "):
                path = line.split()[1]
            elif line.startswith("SHA256: "):
                print(line.split()[1], path)
                wanted.remove(package)
if wanted:
    sys.exit("missing packages: " + " ".join(sorted(wanted)))
EOF
while read -r digest path; do
    deb=$(basename "$path")
    if ! echo "$digest  $deb" | sha256sum -c --status - 2>/dev/null; then
        curl -fsSL --retry 3 "$mirror/$path" -o "$deb"
        echo "$digest  $deb" | sha256sum -c -
    fi
done < files.txt

rm -rf "$out"
mkdir -p "$out"
while read -r digest path; do
    dpkg-deb -x "$(basename "$path")" "$out"
done < files.txt

# Merged /usr (as trixie installs it), and absolute symlinks made relative to the sysroot.
cd "$out"
for d in lib lib64 bin sbin; do
    if [ -d "$d" ] && [ ! -L "$d" ]; then
        mkdir -p "usr/$d"
        cp -a "$d"/. "usr/$d"/
        rm -rf "$d"
    fi
    [ -e "$d" ] || ln -s "usr/$d" "$d"
done
# include too: clang reaches the C++ headers as lib/../include (lib is usr/lib), which its
# dependency files keep as include/...; without the link those paths don't exist, and ninja
# rebuilds every object each time (a Linux release build took minutes instead of seconds).
[ -e include ] || ln -s usr/include include
find . -type l | while read -r l; do
    t=$(readlink "$l")
    case $t in
    /*)
        rel=$(python3 -I -c 'import os,sys; print(os.path.relpath(sys.argv[1], os.path.dirname(sys.argv[2])))' ".$t" "$l")
        ln -sfn "$rel" "$l"
        ;;
    esac
done
echo "Debian $suite $arch sysroot in $out"
