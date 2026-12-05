#!/bin/bash
# Fetches the sysroot the Linux x64 release builds use (CMakePresets.json: linux-release,
# linux-release-headless; tools/build_ffmpeg.sh linux, tools/build_studio.sh,
# tools/build_launcher.sh), into third_party/sysroot-linux/:
#   Debian 13 (trixie) amd64 headers and libraries: glibc 2.41 and libstdc++ 14. A build against
#   them runs on any x64 distribution at least that new (Debian 13, Ubuntu 25.04, Fedora 42 ...);
#   one against the build machine's own glibc needs that machine's version or newer. Also the
#   headers SDL3 builds its window, input and sound backends from (X11, Wayland, ALSA, PulseAudio,
#   PipeWire, udev, D-Bus, DRM); SDL loads those libraries at run time, so a player needs only what
#   their desktop already has.
#
#   tools/fetch_linux_sysroot.sh
#
# Then: cmake --preset linux-release && cmake --build build/linux-release (tools/build_ffmpeg.sh
# linux first for movies). tools/package.py builds the Linux packages this way.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$root/third_party/sysroot-linux
work=$root/third_party/sysroot-linux-debs
mirror=${DEBIAN_MIRROR:-https://deb.debian.org/debian}
suite=trixie

packages=(
    libc6 libc6-dev linux-libc-dev libcrypt1 libcrypt-dev
    libgcc-s1 libgcc-14-dev libstdc++6 libstdc++-14-dev libasan8 libtsan2 libubsan1 liblsan0 libatomic1 libitm1 libquadmath0 libhwasan0
    libx11-6 libx11-dev x11proto-dev libxau6 libxau-dev libxdmcp6 libxdmcp-dev libxcb1 libxcb1-dev
    libxext6 libxext-dev libxrandr2 libxrandr-dev libxrender1 libxrender-dev libxcursor1 libxcursor-dev
    libxi6 libxi-dev libxfixes3 libxfixes-dev libxss1 libxss-dev libxinerama1 libxinerama-dev libxtst6 libxtst-dev
    libxkbcommon0 libxkbcommon-dev
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libwayland-server0 libwayland-dev wayland-protocols
    libdecor-0-0 libdecor-0-dev
    libdrm2 libdrm-dev libgbm1 libgbm-dev libegl1 libegl-dev libgl1 libgl-dev libglvnd0 libglx0 libopengl0
    libasound2t64 libasound2-dev libpulse0 libpulse-dev libpipewire-0.3-0t64 libpipewire-0.3-dev libspa-0.2-dev
    libudev1 libudev-dev libdbus-1-3 libdbus-1-dev
    libffi8 libffi-dev
)

mkdir -p "$work"
cd "$work"
echo "Debian $suite amd64 package index..."
curl -fsSL "$mirror/dists/$suite/main/binary-amd64/Packages.xz" -o Packages.xz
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
        found[pkg] = line[10:].strip()
missing = sorted(wanted - found.keys())
if missing:
    sys.stderr.write("not in the index: " + " ".join(missing) + "\n")
    sys.exit(1)
for p in sorted(found):
    print(found[p])
EOF
rm -rf "$out"
mkdir -p "$out"
while read -r f; do
    deb=$(basename "$f")
    [ -f "$deb" ] || curl -fsSL "$mirror/$f" -o "$deb"
    dpkg-deb -x "$deb" "$out"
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
find . -type l | while read -r l; do
    t=$(readlink "$l")
    case $t in
    /*)
        rel=$(python3 -I -c 'import os,sys; print(os.path.relpath(sys.argv[1], os.path.dirname(sys.argv[2])))' ".$t" "$l")
        ln -sfn "$rel" "$l"
        ;;
    esac
done
echo "sysroot in $out (libc6 $(dpkg-deb -f "$work"/libc6_*_amd64.deb Version))"
