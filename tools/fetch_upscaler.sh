#!/bin/sh
# Downloads Real-ESRGAN's portable upscaler (realesrgan-ncnn-vulkan v0.2.5.0, BSD-3-Clause, with its
# models: realesrgan-x4plus, realesrgan-x4plus-anime, realesr-animevideov3) into tools/upscaler/,
# for tools/make_texture_pack.sh. The Windows build runs on the GPU from WSL too (WSL starts Windows
# programs); the Linux build needs a Vulkan GPU driver (a software one is far too slow).
#   tools/fetch_upscaler.sh [windows|linux|all]   (default: windows)
set -eu
cd "$(dirname "$0")"
which="${1:-windows}"
base="https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0"
fetch() { # platform, asset
    mkdir -p "upscaler/$1"
    echo "Downloading $base/$2"
    curl -fL --retry 3 -o "upscaler/$2" "$base/$2"
    python3 -c "import zipfile,sys; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])" "upscaler/$2" "upscaler/$1"
    rm -f "upscaler/$2"
    find "upscaler/$1" -name 'realesrgan-ncnn-vulkan*' -type f -exec chmod +x {} +
    echo "upscaler/$1: $(find "upscaler/$1" -name 'realesrgan-ncnn-vulkan*' -type f | head -1)"
}
case "$which" in
windows | all) fetch windows realesrgan-ncnn-vulkan-20220424-windows.zip ;;
esac
case "$which" in
linux | all) fetch linux realesrgan-ncnn-vulkan-20220424-ubuntu.zip ;;
esac
echo "The upscaler is in tools/upscaler/; make a pack with tools/make_texture_pack.sh"
