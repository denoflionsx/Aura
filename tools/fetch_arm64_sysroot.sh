#!/bin/bash
# Fetches what the Linux arm64 cross build needs (CMakePresets.json: linux-arm64), into third_party/:
#   sysroot-arm64/  Debian 12 (bookworm) arm64 headers and libraries: glibc 2.36 and libstdc++ 12
#                   (a build against them runs on any arm64 distribution at least that new), and
#                   the headers SDL3 builds its window, input and sound backends from (X11, Wayland,
#                   ALSA, PulseAudio, PipeWire, udev, D-Bus, DRM); SDL loads those libraries at run
#                   time, so the device needs only what its desktop already has.
#   sse2neon/       sse2neon.h (MIT): the SSE intrinsics the VU code uses, as NEON.
#
#   tools/fetch_arm64_sysroot.sh
#
# Then: cmake --preset linux-arm64 && cmake --build build/linux-arm64 (and tools/build_ffmpeg.sh
# linux-arm64 first for movies).
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$root/third_party/sysroot-arm64
work=$root/third_party/sysroot-arm64-debs
mirror=${DEBIAN_MIRROR:-https://deb.debian.org/debian}
suite=bookworm

packages=(
    libc6 libc6-dev linux-libc-dev libcrypt1 libcrypt-dev
    libgcc-s1 libgcc-12-dev libstdc++6 libstdc++-12-dev libasan8 libtsan2 libubsan1 liblsan0 libatomic1 libitm1 libhwasan0
    libx11-6 libx11-dev x11proto-dev libxau6 libxau-dev libxdmcp6 libxdmcp-dev libxcb1 libxcb1-dev
    libxext6 libxext-dev libxrandr2 libxrandr-dev libxrender1 libxrender-dev libxcursor1 libxcursor-dev
    libxi6 libxi-dev libxfixes3 libxfixes-dev libxss1 libxss-dev libxinerama1 libxinerama-dev libxtst6 libxtst-dev
    libxkbcommon0 libxkbcommon-dev
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libwayland-server0 libwayland-dev wayland-protocols
    libdecor-0-0 libdecor-0-dev
    libdrm2 libdrm-dev libgbm1 libgbm-dev libegl1 libegl-dev libgl1 libgl-dev libglvnd0 libglx0 libopengl0
    libasound2 libasound2-dev libpulse0 libpulse-dev libpipewire-0.3-0 libpipewire-0.3-dev libspa-0.2-dev
    libudev1 libudev-dev libdbus-1-3 libdbus-1-dev
    libffi8 libffi-dev
)

mkdir -p "$work"
cd "$work"
echo "Debian $suite arm64 package index..."
curl -fsSL "$mirror/dists/$suite/main/binary-arm64/Packages.xz" -o Packages.xz
xz -dkf Packages.xz
python3 -I - "$work/Packages" "${packages[@]}" > files.txt <<'EOF'
import sys
index, wanted = sys.argv[1], set(sys.argv[2:])
found = {}
pkg = None
for line in open(index, encoding="utf-8", errors="replace"):
    if line.startswith("Package: "):
        pkg = line[9:].strip()
    elif line.startswith("Filename: ") and pkg in wanted and pkg not in found:
        found[pkg] = [line[10:].strip(), None]
    elif line.startswith("SHA256: ") and pkg in found and found[pkg][1] is None:
        found[pkg][1] = line[8:].strip()
missing = sorted(wanted - found.keys())
if missing:
    sys.stderr.write("not in the index: " + " ".join(missing) + "\n")
    sys.exit(1)
for p in sorted(found):
    print(found[p][0], found[p][1])
EOF
rm -rf "$out"
mkdir -p "$out"
# Each package checked against the index's SHA256 (a partial or damaged one left by an earlier
# run is fetched again; downloads land as .part and are renamed once whole).
while read -r f sum; do
    deb=$(basename "$f")
    if [ -f "$deb" ] && ! echo "$sum  $deb" | sha256sum -c --quiet - 2>/dev/null; then
        rm -f "$deb"
    fi
    if [ ! -f "$deb" ]; then
        curl -fsSL "$mirror/$f" -o "$deb.part"
        echo "$sum  $deb.part" | sha256sum -c --quiet -
        mv "$deb.part" "$deb"
    fi
    dpkg-deb -x "$deb" "$out"
done < files.txt

# Merged /usr (as bookworm installs it), and absolute symlinks made relative to the sysroot.
cd "$out"
for d in lib lib64 bin sbin; do
    if [ -d "$d" ] && [ ! -L "$d" ]; then
        mkdir -p "usr/$d"
        cp -a "$d"/. "usr/$d"/
        rm -rf "$d"
    fi
    [ -e "$d" ] || ln -s "usr/$d" "$d"
done
find . -type l | while read -r l; do
    t=$(readlink "$l")
    case $t in
    /*)
        rel=$(python3 -I -c 'import os,sys; print(os.path.relpath(sys.argv[1], os.path.dirname(sys.argv[2])))' ".$t" "$l")
        ln -sfn "$rel" "$l"
        ;;
    esac
done
echo "sysroot in $out"

# sse2neon (a single header, pinned).
mkdir -p "$root/third_party/sse2neon"
curl -fsSL https://raw.githubusercontent.com/DLTcollab/sse2neon/v1.8.0/sse2neon.h -o "$root/third_party/sse2neon/sse2neon.h.part"
echo "07723c9f9457dd4316f1fde3dd4eb6f31dd67d9955f6c21f4e609ac1698be48a  $root/third_party/sse2neon/sse2neon.h.part" | sha256sum -c --quiet -
mv "$root/third_party/sse2neon/sse2neon.h.part" "$root/third_party/sse2neon/sse2neon.h"
echo "sse2neon in $root/third_party/sse2neon"
