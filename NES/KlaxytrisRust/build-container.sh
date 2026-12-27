#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
podman build -t klaxytris-rust -f Containerfile .
