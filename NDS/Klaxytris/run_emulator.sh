#!/bin/bash

# If you want to reload a new ROM, just exit the emulator.

while true; do
	../melonDS "$(pwd)/Klaxytris.nds"
	while ! make; do
		sleep 5
	done
done
