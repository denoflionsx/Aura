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
cp "$src/miniz.c" "$src/miniz.h" "$root/third_party/miniz/"
[ -f "$src/LICENSE" ] && cp "$src/LICENSE" "$root/third_party/miniz/"
echo "miniz in $root/third_party/miniz"
