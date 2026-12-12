#!/bin/sh
# Downloads the Emscripten SDK (emcc, its clang, binaryen and a Node.js) into tools/emsdk/, for the
# web build's stage 1 (a headless run of the game under Node). See docs/web.md.
# EMSDK_VERSION picks another release.
set -eu

VERSION="${EMSDK_VERSION:-4.0.10}"
DEST="$(cd "$(dirname "$0")" && pwd)/emsdk"

if [ ! -d "${DEST}/.git" ]; then
    git clone --depth 1 https://github.com/emscripten-core/emsdk.git "${DEST}"
fi
cd "${DEST}"
./emsdk install "${VERSION}"
./emsdk activate "${VERSION}"
# (emsdk_env.sh puts emcc and node on PATH: the build scripts source it themselves)
. ./emsdk_env.sh >/dev/null
emcc --version | head -n 1
node --version
