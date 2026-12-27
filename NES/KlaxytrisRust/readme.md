# Klaxytris Rust

Rust port of the NES game in `../Klaxytris`, using the original `Alpha.chr`
graphics and the `no_std` Rust NES setup from `../RustHello`.

## Build

Build a ROM in a Podman container:

```sh
./build-rom.sh
```

Or install the Rust-MOS and LLVM-MOS toolchains, then build locally:

```sh
./setup.sh
source ~/.nes-rust/env.sh
cargo build --release
```

The local ROM is `target/mos-unknown-none/release/klaxytris_rust`; rename it
to `.nes` for emulators that require that extension.

## Controls

- **D-pad:** navigate the title menu; move pieces; down soft-drops.
- **Left/Right:** change the selected title-menu setting.
- **A/B:** rotate clockwise/counterclockwise.
- **Select:** cycle the randomizer setting on the title screen.
- **Start:** start or pause the game; start again after game over.

The game logic retains the C version's seven tetrominoes, three randomizer
modes, wall kicks, level progression, soft-drop and line-clear scoring, and
high-score record layout. Audio playback is not yet implemented in this Rust
port.
