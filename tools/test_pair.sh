#!/bin/bash
# The Windows game and server for a test, always as a pair: a session only takes programs built from
# the same commit, so one rebuilt without the other is refused ("different game version").
#   tools/test_pair.sh FOLDER          builds both, copies both there, checks them
#   tools/test_pair.sh --check FOLDER  only checks: fails unless both carry the same commit
cd "$(dirname "$0")/.." || exit 1
check() {
    local g s
    [ -f "$1/imoq.exe" ] && [ -f "$1/imoq_mmo.exe" ] || { echo "test_pair: no game and server in $1"; return 1; }
    # (the newest commits of every branch, looked for in each program)
    g=$(git log --all -500 --format=%H | grep -aoFf - "$1/imoq.exe" | sort -u)
    s=$(git log --all -500 --format=%H | grep -aoFf - "$1/imoq_mmo.exe" | sort -u)
    if [ -n "$g" ] && [ "$g" = "$s" ]; then
        echo "test_pair: game and server are both ${g:0:8}"
        return 0
    fi
    echo "test_pair: DIFFERENT VERSIONS in $1 (game ${g:0:8}, server ${s:0:8}): run tools/test_pair.sh $1"
    return 1
}
if [ "$1" = --check ]; then check "$2"; exit; fi
[ -n "$1" ] || { echo "usage: tools/test_pair.sh [--check] FOLDER"; exit 1; }
cmake --build build/windows-game -j 10 --target imoq > build/test_pair_game.log 2>&1 & game=$!
(cd mmo && PATH="$(ls -d "$PWD"/../tools/toolchain/llvm-mingw-*/bin | tail -1):$HOME/.cargo/bin:$PATH" cargo build --release --target x86_64-pc-windows-gnullvm -p imoq_mmo) > build/test_pair_server.log 2>&1 & server=$!
wait $game || { tail -20 build/test_pair_game.log; exit 1; }
wait $server || { tail -20 build/test_pair_server.log; exit 1; }
mkdir -p "$1" && cp build/windows-game/{imoq.exe,imoq_mpeg.dll,parallel_gs.dll} mmo/target/x86_64-pc-windows-gnullvm/release/imoq_mmo.exe "$1/" && check "$1"
