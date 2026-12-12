#!/bin/sh
set -eu
tools=$(cd "$(dirname "$0")" && pwd)
if [ "${1:-}" = package ]; then
    shift
    exec python3 -I "$tools/package.py" all --server "$@"
fi
exec sh "$tools/build_rust.sh" mmo "$@"
