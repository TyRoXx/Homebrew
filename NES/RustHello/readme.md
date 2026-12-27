# Rust NES hello world

A `no_std` Rust ROM (NROM, 32 KB PRG + 8 KB CHR) that prints text with the PPU.
It uses the [rust-mos](https://github.com/mrk-its/rust-mos) fork of Rust
(target `mos-unknown-none`) and the [llvm-mos SDK](https://github.com/llvm-mos/llvm-mos-sdk),
whose `mos-nes-nrom-clang` provides the NES startup code, memory map and iNES header.

## Build

To build with Podman using the Containerfile:

```sh
./build-rom.sh
```

The validated ROM is written to `rust_hello.nes` in this directory.

Alternatively, build locally:

```sh
./setup.sh                      # installs llvm-mos + rust-mos into ~/.nes-rust (no root)
source ~/.nes-rust/env.sh
cargo build --release
```

`setup.sh [prefix]` needs `bash curl git tar xz sed` and Linux x86_64. It also patches
rust-src to use a local `compiler_builtins` checkout, since the pinned git dependency
needs a `musl` submodule from a host that is often unreachable.

The local build produces `target/mos-unknown-none/release/rust_hello`; load it in an emulator
(rename to `.nes` if needed).

## Reproducible test

`./build-container.sh` builds `Containerfile` with podman on a clean Ubuntu 24.04:
it runs `setup.sh`, builds the ROM and checks the iNES header and embedded CHR.

## Limits

2 KB RAM, no heap, a tiny hardware stack, and an experimental compiler: use `u8`
math and static buffers. `Alpha.chr` has tiles in ASCII order.
The ROM was verified to be a valid iNES image with the CHR data embedded;
it has not been run in an emulator.
