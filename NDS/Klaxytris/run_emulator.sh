#!/bin/bash

# DeSmuME crashes most of the time, but we keep retrying.
# If you want to reload a new ROM, just exit the emulator.

while true; do
	flatpak run --cwd="$(pwd)" --filesystem="$(pwd)":ro org.desmume.DeSmuME "$(pwd)/Klaxytris.nds"
    sleep 0.5
done
