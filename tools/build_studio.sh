#!/bin/sh
set -eu
tools=$(cd "$(dirname "$0")" && pwd)
exec sh "$tools/build_rust.sh" studio "$@"
