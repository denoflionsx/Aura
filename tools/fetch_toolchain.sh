#!/bin/sh
# Downloads llvm-mingw (clang + MinGW-w64 UCRT runtime) into tools/toolchain/.
# Used to cross-compile the Windows x64 build from Linux/WSL; see docs/building.md.
set -eu

VERSION=20250114
NAME="llvm-mingw-${VERSION}-ucrt-ubuntu-20.04-x86_64"
URL="https://github.com/mstorsjo/llvm-mingw/releases/download/${VERSION}/${NAME}.tar.xz"
DEST="$(cd "$(dirname "$0")" && pwd)/toolchain"

if [ -x "${DEST}/${NAME}/bin/x86_64-w64-mingw32-clang++" ]; then
    echo "llvm-mingw ${VERSION} is already installed in ${DEST}/${NAME}"
    exit 0
fi

mkdir -p "${DEST}"
echo "Downloading ${URL}"
# (to .part first: an interrupted download isn't taken for the archive; set LLVM_MINGW_SHA256 to
# check it against a known hash, which the release doesn't publish)
curl -fL -o "${DEST}/${NAME}.tar.xz.part" "${URL}"
if [ -n "${LLVM_MINGW_SHA256:-}" ]; then
    echo "${LLVM_MINGW_SHA256}  ${DEST}/${NAME}.tar.xz.part" | sha256sum -c -
fi
sha256sum "${DEST}/${NAME}.tar.xz.part"
mv "${DEST}/${NAME}.tar.xz.part" "${DEST}/${NAME}.tar.xz"
tar -xf "${DEST}/${NAME}.tar.xz" -C "${DEST}"
rm "${DEST}/${NAME}.tar.xz"
ln -sfn "${NAME}" "${DEST}/llvm-mingw"
"${DEST}/llvm-mingw/bin/x86_64-w64-mingw32-clang++" --version | head -n 1
