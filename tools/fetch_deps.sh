#!/bin/bash
# Fetches source libraries the build uses when present, into third_party/:
#   miniz/  miniz 3.0.2 (MIT; deflate and inflate): the asset converter's PNGs and gzip
#           (--extract-textures, and textures read from the asset overlay; docs/modernization.md,
#           milestone 7). Without it those are left out.
#
#   tools/fetch_deps.sh
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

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
