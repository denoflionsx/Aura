#!/bin/sh
# Runs a build made with IMOQ_SANITIZE (docs/building.md) with the options it needs:
#   tools/sanitizers/run.sh build/linux-asan/imoq --iso game.iso --quick-start ...
# Leaks aren't reported (the game keeps what it allocates); array cookies aren't checked (the game
# heap, in EE RAM, reuses memory without the sanitizer knowing, which leaves stale cookie marks).
here=$(cd "$(dirname "$0")" && pwd)
export ASAN_OPTIONS="detect_leaks=0:poison_array_cookie=0:halt_on_error=1${ASAN_OPTIONS:+:$ASAN_OPTIONS}"
export UBSAN_OPTIONS="print_stacktrace=1:suppressions=$here/ubsan.supp${UBSAN_OPTIONS:+:$UBSAN_OPTIONS}"
exec "$@"
