# LLVM-MOS build for Linux.

LLVM_MOS ?= ../llvm-mos
LLVM_MOS_URL = https://github.com/llvm-mos/llvm-mos-sdk/releases/download/v23.4.0/llvm-mos-linux.tar.xz
CLANG ?= $(LLVM_MOS)/bin/clang-24
LLVM_MOS_CONFIG = $(LLVM_MOS)/bin/mos-nes-nrom.cfg
NAME = klaxytris
MUSIC_DATA = .build/TestMusic3-mos.s
NES_LIBS = -Wl,--start-group -lnesdoug -lneslib -lfamitone2 -Wl,--end-group
CFLAGS = -std=c23 -fgnu-keywords -Wall -Wextra -Wpedantic -Wno-language-extension-token -Werror

.PHONY: all default debug toolchain clean

all: $(NAME).nes

default: all

# Debug assertions halt in kl_debug_fail; step past its entry to inspect
# kl_failure_line. Assertions add runtime cost and can affect NES timing.
debug: $(NAME)-debug.nes

$(NAME).nes: makefile $(NAME).c chr.s Alpha.chr $(MUSIC_DATA) | toolchain
	$(CLANG) --config=$(LLVM_MOS_CONFIG) $(CFLAGS) -Os $(NAME).c chr.s $(MUSIC_DATA) $(NES_LIBS) -o $@
	@echo $@ created

$(NAME)-debug.nes: makefile $(NAME).c chr.s Alpha.chr $(MUSIC_DATA) | toolchain
	$(CLANG) --config=$(LLVM_MOS_CONFIG) $(CFLAGS) -Os -g -DKL_DEBUG $(NAME).c chr.s $(MUSIC_DATA) $(NES_LIBS) -o $@
	@echo $@ created

# Install only if the SDK directory does not already exist. Override LLVM_MOS
# to use a different installation directory; its parent directory must exist.
toolchain:
	@if [ -x "$(CLANG)" ] && [ -f "$(LLVM_MOS_CONFIG)" ]; then \
		:; \
	elif [ -e "$(LLVM_MOS)" ] || [ -L "$(LLVM_MOS)" ]; then \
		echo "Incomplete LLVM-MOS installation at $(LLVM_MOS); refusing to overwrite it." >&2; \
		exit 1; \
	else \
		set -eu; \
		tmp=$$(mktemp -d "$$(dirname "$(LLVM_MOS)")/.llvm-mos-download.XXXXXXXX"); \
		trap 'rm -rf "$$tmp"' EXIT HUP INT TERM; \
		curl --fail --location --retry 3 --output "$$tmp/llvm-mos.tar.xz" "$(LLVM_MOS_URL)"; \
		tar -xJf "$$tmp/llvm-mos.tar.xz" -C "$$tmp"; \
		test -x "$$tmp/llvm-mos/bin/clang-24"; \
		test -f "$$tmp/llvm-mos/bin/mos-nes-nrom.cfg"; \
		mv -T -n "$$tmp/llvm-mos" "$(LLVM_MOS)"; \
		test ! -e "$$tmp/llvm-mos" || { echo "Destination $(LLVM_MOS) already exists." >&2; exit 1; }; \
	fi

$(MUSIC_DATA): MUSIC/TestMusic3.s | .build
	{ printf '.section .rodata\n.globl TestMusic3_music_data\n'; sed 's/@/.L/g' $<; } > $@

.build:
	mkdir -p $@

clean:
	rm -f $(NAME).nes $(NAME).nes.elf $(NAME).mlb $(NAME)-debug.nes $(NAME)-debug.nes.elf $(NAME)-debug.mlb $(MUSIC_DATA)
