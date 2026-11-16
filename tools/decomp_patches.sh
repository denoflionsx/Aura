#!/bin/bash
# The port's local changes to the decomp (IMOQ_Decomp), one patch per file, mirroring the
# decomp's paths under tools/patches/decomp (e.g. src/source/menu.cpp.patch).
#
#   tools/decomp_patches.sh save    write the patches from the decomp's working tree
#   tools/decomp_patches.sh apply   apply them to a clean decomp checkout
#
# "save" replaces the folder's contents, so files no longer changed lose their patch. The
# patches are against the decomp commit in tools/patches/decomp/BASE.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
decomp=$root/IMOQ_Decomp
out=$root/tools/patches/decomp

case "${1:-}" in
save)
    find "$out" -name '*.patch' -delete
    find "$out" -mindepth 1 -type d -empty -delete
    git -C "$decomp" rev-parse HEAD >"$out/BASE"
    n=0
    # Changed tracked files
    while IFS= read -r -d '' f; do
        mkdir -p "$out/$(dirname "$f")"
        git -C "$decomp" diff --binary HEAD -- "$f" >"$out/$f.patch"
        n=$((n + 1))
    done < <(git -C "$decomp" diff --name-only -z HEAD)
    # New files (not ignored)
    while IFS= read -r -d '' f; do
        mkdir -p "$out/$(dirname "$f")"
        (cd "$decomp" && git diff --no-index --binary -- /dev/null "$f" >"$out/$f.patch") || true
        n=$((n + 1))
    done < <(git -C "$decomp" ls-files --others --exclude-standard -z)
    echo "wrote $n patches to $out (base $(cut -c1-8 "$out/BASE"))"
    ;;
apply)
    base=$(cat "$out/BASE")
    if [ "$(git -C "$decomp" rev-parse HEAD)" != "$base" ]; then
        echo "note: the decomp is not at the patches' base commit $base" >&2
    fi
    find "$out" -name '*.patch' -print0 | sort -z | xargs -0 git -C "$decomp" apply --whitespace=nowarn
    echo "applied $(find "$out" -name '*.patch' | wc -l) patches to $decomp"
    ;;
*)
    echo "usage: $0 save|apply" >&2
    exit 2
    ;;
esac
