#!/bin/sh
# Prepare Emscripten's WebGPU port. Run fetch_emsdk.sh first.
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# (emsdk_env.sh finds its folder only when sourced from it)
cd "${ROOT}/tools/emsdk"
. ./emsdk_env.sh >/dev/null
cd "${ROOT}"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT
cat > "${TMP}/probe.cpp" <<'CPP'
#include <webgpu/webgpu.h>
int main() { return wgpuCreateInstance(nullptr) ? 0 : 1; }
CPP
em++ "${TMP}/probe.cpp" --use-port=emdawnwebgpu -o "${TMP}/probe.js"
ls -d "${ROOT}"/tools/emsdk/upstream/emscripten/cache/ports/emdawnwebgpu*
echo "emdawnwebgpu is ready"
