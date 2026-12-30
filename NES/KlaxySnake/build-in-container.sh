#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

podman build -t rust-nes-hello -f Containerfile .
container="$(podman create rust-nes-hello)"
trap 'podman rm "$container" >/dev/null' EXIT
podman cp "$container:/project/KlaxySnake.nes" KlaxySnake.nes
echo "ROM written to $(pwd)/KlaxySnake.nes"
