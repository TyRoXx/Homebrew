#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

# optional argument for the path to nes-rust installation
NES_RUST_DIR="${1:-$HOME/.nes-rust}"

source "$NES_RUST_DIR/env.sh"
cargo build --release
cp ./target/mos-unknown-none/release/KlaxySnake KlaxySnake.nes
