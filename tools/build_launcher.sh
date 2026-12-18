#!/bin/sh
set -eu
tools=$(cd "$(dirname "$0")" && pwd)
# The updater's built-in certificate (launcher/build.rs): relative to where this was started.
if [ -n "${IMOQ_UPDATE_CA:-}" ] && [ -f "$IMOQ_UPDATE_CA" ]; then
    IMOQ_UPDATE_CA="$(cd "$(dirname "$IMOQ_UPDATE_CA")" && pwd)/$(basename "$IMOQ_UPDATE_CA")"
    export IMOQ_UPDATE_CA
fi
exec sh "$tools/build_rust.sh" launcher "$@"
