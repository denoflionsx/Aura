#!/bin/sh
set -eu
export UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1${UBSAN_OPTIONS:+:$UBSAN_OPTIONS}"
export IMOQ_HEAP_CHECK="${IMOQ_HEAP_CHECK:-1}"
exec "$@"
