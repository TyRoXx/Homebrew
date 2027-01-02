# Rust NES Snake game

A `no_std` Rust ROM (NROM, 32 KB PRG + 8 KB CHR) that prints text with the PPU.
It displays a five-digit frame counter, which wraps from 99999 to 00000.
It uses the [rust-mos](https://github.com/mrk-its/rust-mos) fork of Rust
(target `mos-unknown-none`) and the [llvm-mos SDK](https://github.com/llvm-mos/llvm-mos-sdk),
whose `mos-nes-nrom-clang` provides the NES startup code, memory map and iNES header.

## Build

To build with Podman using the Containerfile:

```sh
./build-in-container.sh
```

The validated ROM is written to `KlaxySnake.nes` in this directory.

Alternatively, build locally:

```sh
./setup.sh                      # installs llvm-mos + rust-mos into ~/.nes-rust (no root)
./build.sh
```

`setup.sh [prefix]` needs `bash curl git tar xz sed` and Linux x86_64. It also patches
rust-src to use a local `compiler_builtins` checkout, since the pinned git dependency
needs a `musl` submodule from a host that is often unreachable.

The local build produces `target/mos-unknown-none/release/KlaxySnake`; load it in an emulator
(rename to `.nes` if needed).

## Reproducible test

`./build-in-container.sh` builds `Containerfile` with podman on a clean Ubuntu 24.04:
it runs `setup.sh`, builds the ROM and checks the iNES header and embedded CHR.

## Limits

2 KB RAM, no heap, a tiny hardware stack, and an experimental compiler: use `u8`
math and static buffers. `Alpha.chr` has tiles in ASCII order.
The ROM was verified to be a valid iNES image with the CHR data embedded.
The frame counter was also verified in the FCEUX emulator.

To check rendering, frame timing, and snake movement with FCEUX and Xvfb:

```sh
result="$(mktemp)"
NES_CHR="$PWD/Alpha.chr" NES_TEST_RESULT="$result" timeout 60 xvfb-run -a fceux \
  --no-config 1 --sound 0 --loadlua "$PWD/tests/render.lua" "$PWD/KlaxySnake.nes"
grep -Fx PASS "$result"
rm -f "$result"
```

## VS Code

```
rustup component add --toolchain 1.87.0 rust-analyzer
```

Tests run as a native Linux x64 test harness, rather than for the NES target:

```sh
cargo test --target x86_64-unknown-linux-gnu
```

The workspace configures rust-analyzer's analysis and runnable commands to use
this host target, so the `Run Test`/`Debug` test actions in VS Code use it
without changing the default NES build target used by `cargo build` and
`./build.sh`. The runnable target also applies to non-test run actions; build
and run the NES ROM separately using `./build.sh` and an emulator.
