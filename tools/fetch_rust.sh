#!/bin/sh
set -eu
PATH="$HOME/.cargo/bin:$PATH"
if ! command -v rustup >/dev/null; then
    echo "Install rustup from https://rustup.rs/ first." >&2
    exit 1
fi
rustup component add rust-docs
rustup target add x86_64-unknown-linux-gnu aarch64-unknown-linux-gnu x86_64-pc-windows-gnullvm aarch64-pc-windows-gnullvm
root=$(cd "$(dirname "$0")/.." && pwd)
cargo fetch --locked --manifest-path "$root/studio/Cargo.toml"
cargo fetch --locked --manifest-path "$root/launcher/Cargo.toml"
