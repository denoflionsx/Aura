#!/bin/sh
# A texture pack from a texture dump, upscaled by Real-ESRGAN (tools/fetch_upscaler.sh first):
#
#   tools/make_texture_pack.sh DUMP OUT.zip [--model M] [--rgba] [--work DIR] [--gpu N]
#
# DUMP: a folder --dump-all-textures (or --dump-textures) wrote. Each texture is padded with itself
# (imoq_texpack prepare: textures tile, so their edges upscale as the game draws them), its colours
# and its transparency upscaled 4x (M: realesrgan-x4plus, the default, for painted textures;
# realesrgan-x4plus-anime for flat, drawn ones), then cut back and mapped onto its own palette
# (imoq_texpack finish: indexed, so the game's recolours, other players' looks and palette
# animations still work; --rgba keeps the upscaler's colours as they are). OUT.zip holds
# textures/<key>.png: put it in the game's mods folder. The work folder (default beside OUT.zip)
# keeps the upscaled images: run again and only the finishing is redone. --gpu N picks the upscaler's
# GPU (it lists them as it starts; 0, its default, may be a laptop's integrated one).
#
# From WSL the Windows build of the upscaler runs on the GPU; the work folder is best on a Windows
# drive (/mnt/c, /mnt/d: it reads and writes thousands of files).
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$here")"
[ $# -ge 2 ] || { sed -n '2,17p' "$0"; exit 2; }
dump="$(cd "$1" && pwd)"
out="$2"
shift 2
model=realesrgan-x4plus
rgba=""
work=""
gpu=""
while [ $# -gt 0 ]; do
    case "$1" in
    --model) model="$2"; shift 2 ;;
    --rgba) rgba="--rgba"; shift ;;
    --work) work="$2"; shift 2 ;;
    --gpu) gpu="-g $2"; shift 2 ;;
    *) echo "unknown option $1"; exit 2 ;;
    esac
done
outdir="$(cd "$(dirname "$out")" && pwd)"
name="$(basename "$out" .zip)"
[ -n "$work" ] || work="$outdir/$name-work"
mkdir -p "$work"
work="$(cd "$work" && pwd)"

# The upscaler: the Windows build when WSL can start it (it runs on the GPU), else the Linux one.
exe=""
if [ -x "$here/upscaler/windows/realesrgan-ncnn-vulkan.exe" ] && grep -qi microsoft /proc/version 2>/dev/null; then
    exe="$here/upscaler/windows/realesrgan-ncnn-vulkan.exe"
    win() { wslpath -w "$1"; }
elif [ -x "$here/upscaler/linux/realesrgan-ncnn-vulkan" ]; then
    exe="$here/upscaler/linux/realesrgan-ncnn-vulkan"
    win() { echo "$1"; }
else
    exe="$(find "$here/upscaler" -name 'realesrgan-ncnn-vulkan*' -type f 2>/dev/null | head -1)"
    [ -n "$exe" ] || { echo "No upscaler in tools/upscaler: run tools/fetch_upscaler.sh"; exit 1; }
    case "$exe" in *.exe) win() { wslpath -w "$1"; } ;; *) win() { echo "$1"; } ;; esac
fi
models="$(dirname "$exe")/models"

# imoq_texpack (built here if need be).
texpack="${TEXPACK:-$root/build/linux-headless-game/imoq_texpack}"
if [ ! -x "$texpack" ]; then
    echo "Building imoq_texpack"
    cmake --build "$root/build/linux-headless-game" --target imoq_texpack
fi

echo "== Preparing $dump"
"$texpack" prepare "$dump" "$work"
for part in rgb alpha; do
    mkdir -p "$work/out-$part"
    # Only what isn't upscaled yet (prepare drops an upscaled image whose input changed).
    rm -rf "$work/todo-$part"
    mkdir -p "$work/todo-$part"
    for f in "$work/$part"/*.png; do
        [ -e "$f" ] || continue
        [ -e "$work/out-$part/$(basename "$f")" ] || ln "$f" "$work/todo-$part/" 2>/dev/null || cp "$f" "$work/todo-$part/"
    done
    n=$(find "$work/todo-$part" -name '*.png' | wc -l)
    if [ "$n" -eq 0 ]; then
        echo "== $part: all upscaled already"
    else
        echo "== Upscaling $n images ($part) with $model (this takes a while)"
        "$exe" -i "$(win "$work/todo-$part")" -o "$(win "$work/out-$part")" -n "$model" -s 4 -f png -m "$(win "$models")" $gpu
    fi
    rm -rf "$work/todo-$part"
done
echo "== Finishing"
rm -rf "$work/pack"
"$texpack" finish "$dump" "$work" "$work/pack" $rgba
cat > "$work/pack/README.txt" <<TXT
$name: a texture pack for the IMOQ PC port

The game's textures, each upscaled 4x by Real-ESRGAN ($model)$( [ -n "$rgba" ] && echo ", in full colour" || echo ", mapped onto its own palette (so the game's recolours and palette animations still work)").
Put $name.zip in the game's mods folder; the GPU renderer (--gs-backend gpu) draws it.
Made with tools/make_texture_pack.sh.
TXT
rm -f "$out"
(cd "$work/pack" && python3 -c "
import zipfile,os,sys
z=zipfile.ZipFile(sys.argv[1],'w',zipfile.ZIP_STORED)
z.write('README.txt','README.txt')
for f in sorted(os.listdir('textures')): z.write('textures/'+f,'textures/'+f)
z.close()" "$outdir/$name.zip")
echo "== $outdir/$name.zip: $(find "$work/pack/textures" -name '*.png' | wc -l) textures"
