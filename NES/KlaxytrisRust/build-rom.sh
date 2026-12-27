#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

podman build -t klaxytris-rust -f Containerfile .
container="$(podman create klaxytris-rust)"
trap 'podman rm "$container" >/dev/null' EXIT
podman cp "$container:/project/target/mos-unknown-none/release/klaxytris_rust" klaxytris_rust.nes
echo "ROM written to $(pwd)/klaxytris_rust.nes"
