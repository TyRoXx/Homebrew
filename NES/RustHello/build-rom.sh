#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

podman build -t rust-nes-hello -f Containerfile .
container="$(podman create rust-nes-hello)"
trap 'podman rm "$container" >/dev/null' EXIT
podman cp "$container:/project/target/mos-unknown-none/release/rust_hello" rust_hello.nes
echo "ROM written to $(pwd)/rust_hello.nes"
