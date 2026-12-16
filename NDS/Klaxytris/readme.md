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

# Emulator

```
sudo apt install desmume
```
