# Toolset

Run the following to install devkitARM:

```
wget -U "dkp-apt" https://apt.devkitpro.org/install-devkitpro-pacman && \
chmod +x ./install-devkitpro-pacman && \
sudo ./install-devkitpro-pacman && \
rm ./install-devkitpro-pacman && \
sudo dkp-pacman -Sy && \
sudo dkp-pacman -S nds-dev
```

Instructions were taken from https://devkitpro.org/wiki/devkitPro_pacman on 2026-12-16.

# Build

From this directory, build the Nintendo DS ROM with:

```
make
```

This creates `Klaxytris.nds`. To remove generated files, run `make clean`.
The build enables extra and pedantic warnings and treats warnings as errors.
devkitPro headers are treated as system headers.

# Controls

The colored playfield is displayed on the top screen. Score, lines, and controls
are shown on the bottom screen.

- D-pad left/right: move the falling piece
- D-pad down: move the piece down
- A: rotate
- B: hard drop
- START: restart after game over

# Emulator

```
sudo flatpak install org.desmume.DeSmuME
```

Start the emulator:

```
flatpak run --cwd=`pwd` --filesystem=`pwd`:ro org.desmume.DeSmuME `pwd`/Klaxytris.nds
```

It crashes most of the time, but keep retrying.
