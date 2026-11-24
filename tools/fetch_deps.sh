#!/bin/bash
# Fetches source libraries the build uses when present, into third_party/:
#   miniz/  miniz 3.0.2 (MIT; deflate and inflate): the asset converter's PNGs and gzip
#           (--extract-textures, and textures read from the asset overlay; docs/modernization.md,
#           milestone 7). Without it those are left out.
#   lua/    Lua 5.4.7 (MIT): UI mods (docs/ui-mods.md) and dedicated servers' scripts
#           (docs/server-scripting.md). Without it neither runs.
#
#   tools/fetch_deps.sh [miniz|lua]   (default: both)
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

want="${1:-all}"

if [ "$want" = all ] || [ "$want" = lua ]; then
    curl -fsSL https://www.lua.org/ftp/lua-5.4.7.tar.gz -o "$work/lua.tar.gz"
    # (lua.org's published SHA-256 for 5.4.7: a changed or damaged download stops here)
    got=$(sha256sum "$work/lua.tar.gz" | cut -d' ' -f1)
    if [ "$got" != 9fbf5e28ef86c69858f6d3d34eccc32e911c1a28b4120ff3e84aaa70cfbf1e30 ]; then
        echo "lua-5.4.7.tar.gz's SHA-256 is $got, not lua.org's: not used" >&2
        exit 1
    fi
    tar -xzf "$work/lua.tar.gz" -C "$work"
    rm -rf "$root/third_party/lua"
    mkdir -p "$root/third_party/lua"
    cp -r "$work/lua-5.4.7/src" "$root/third_party/lua/"
    sed -n '/^Copyright/,/SOFTWARE\./p' "$work/lua-5.4.7/doc/readme.html" > "$root/third_party/lua/LICENSE" || true
    echo "Lua in $root/third_party/lua"
fi
[ "$want" = all ] || [ "$want" = miniz ] || exit 0

curl -fsSL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip -o "$work/miniz.zip"
mkdir -p "$work/miniz"
python3 -I -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' "$work/miniz.zip" "$work/miniz"
mkdir -p "$root/third_party/miniz"
src=$(dirname "$(find "$work/miniz" -name miniz.c | head -1)")
# The release's sources as pinned (a changed or damaged download stops here, nothing copied).
(cd "$src" && sha256sum -c --quiet) <<'SUMS'
0fcdc9888cb3a29ca8f176bac087e5fe6c7258a6ab06b1c271c1e109a11d3740  miniz.c
295d1a0041aea09609598c0f1f35c1977ca05ad662acbadcfdaac44c140af37b  miniz.h
SUMS
cp "$src/miniz.c" "$src/miniz.h" "$root/third_party/miniz/"
[ -f "$src/LICENSE" ] && cp "$src/LICENSE" "$root/third_party/miniz/"
echo "miniz in $root/third_party/miniz"
