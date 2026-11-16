#!/bin/bash
# Applies the port's changes to the paraLLEl-GS checkout (third_party/parallel-gs):
# pipeline hints and smarter shader precompilation (see docs/building.md). Run once after cloning.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
pgs=$root/third_party/parallel-gs
git -C "$pgs" apply "$root/tools/patches/parallel-gs.patch"
git -C "$pgs/Granite" apply "$root/tools/patches/granite.patch"
echo "patched $pgs"
