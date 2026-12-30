#!/usr/bin/env bash
# Installs everything needed to build this project (Linux x86_64, Ubuntu 24.04-like):
#   - llvm-mos SDK (clang + NES linker scripts/startup code)
#   - rust-mos (Rust fork with the mos-unknown-none target) incl. rust-src
#   - a local compiler_builtins checkout, because the rust-src dependency on it
#     pulls a git submodule (musl) from a host that is often unreachable
# Requires: bash, curl, git, tar, xz, sed. No root needed.
#
# Usage: ./setup.sh [prefix]     (default prefix: $HOME/.nes-rust)
# Then:  source <prefix>/env.sh && cargo build --release
set -euo pipefail

PREFIX="$(realpath -m "${1:-$HOME/.nes-rust}")"
LLVM_MOS_URL=https://github.com/llvm-mos/llvm-mos-sdk/releases/download/v23.5.0/llvm-mos-linux.tar.xz
RUST_MOS_URL=https://github.com/mrk-its/rust-mos/releases/download/rust-mos-ubuntu-24.04
RUST_MOS_VER=1.87.0-dev
HOST=x86_64-unknown-linux-gnu
CB_BRANCH=mos-0.1.148

for tool in curl git tar xz sed; do
    command -v "$tool" >/dev/null || { echo "missing required tool: $tool" >&2; exit 1; }
done

mkdir -p "$PREFIX/dl"
cd "$PREFIX/dl"

if [ ! -x "$PREFIX/llvm-mos/bin/mos-nes-nrom-clang" ]; then
    echo "==> llvm-mos SDK"
    curl -fsSL "$LLVM_MOS_URL" | tar xJ -C "$PREFIX"
fi

if [ ! -x "$PREFIX/rust-mos/bin/rustc" ]; then
    echo "==> rust-mos"
    for pkg in "rustc-$RUST_MOS_VER-$HOST" "cargo-$RUST_MOS_VER-$HOST" \
               "rust-std-$RUST_MOS_VER-$HOST" "rust-src-$RUST_MOS_VER"; do
        curl -fsSL -O "$RUST_MOS_URL/$pkg.tar.gz"
        tar xzf "$pkg.tar.gz"
        (cd "$pkg" && ./install.sh --prefix="$PREFIX/rust-mos" --disable-ldconfig >/dev/null)
    done
fi

CB="$PREFIX/compiler-builtins"
if [ ! -d "$CB/libm/src" ]; then
    echo "==> compiler_builtins ($CB_BRANCH)"
    rm -rf "$CB"
    git clone -q --depth 1 -b "$CB_BRANCH" https://github.com/mrk-its/compiler-builtins "$CB"
    git -C "$CB" submodule update --init libm
fi

echo "==> patching rust-src to use the local compiler_builtins"
LIB="$PREFIX/rust-mos/lib/rustlib/src/rust/library"
sed -i "s|^compiler_builtins = {git = .*|compiler_builtins = {path = '$CB'}|" "$LIB/Cargo.toml"
sed -i '/^source = "git+https:\/\/github.com\/mrk-its\/compiler-builtins/d' "$LIB/Cargo.lock"

cat > "$PREFIX/env.sh" <<EOF
export PATH="$PREFIX/rust-mos/bin:$PREFIX/llvm-mos/bin:\$PATH"
export LD_LIBRARY_PATH="$PREFIX/rust-mos/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
export RUSTC_BOOTSTRAP=1
EOF

rm -rf "$PREFIX/dl"
echo "Done. Run: source $PREFIX/env.sh && cargo build --release"
