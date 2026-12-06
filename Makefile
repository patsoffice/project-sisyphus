# Sisyphus skeleton -- Atari System 1 (68010, bare metal).
# Build inside the Nix dev shell: `nix develop` then `make`.
# All outputs go under build/: game.elf, game.bin, game.map (cartridge
# at $010000, checksummed to 128KB); sisyphus-test.bin (flat test
# image: real BIOS at 0, cartridge at $010000, for the Phosphor
# flat-poke boot path).
#
# The test image reuses the staged BIOS bytes from
# atari-assets/marble_program.bin, so run `python3 tools/roms.py`
# first (once per checkout).

BUILD   = build
CC      = m68k-none-elf-gcc
OBJCOPY = m68k-none-elf-objcopy
OBJDUMP = m68k-none-elf-objdump
ATARI_ASSETS = atari-assets

# -m68010 stays explicit on every invocation even though the toolchain
# defaults to it: belt and braces, and it documents the one CPU this
# game runs on.
CFLAGS  = -m68010 -ffreestanding -O2 -Wall -Wextra
LDFLAGS = -T sys1.ld -nostdlib -nostartfiles
LDLIBS  = -lgcc

OBJS = $(BUILD)/crt0.o $(BUILD)/main.o $(BUILD)/rand.o
ELF  = $(BUILD)/game.elf
BIN  = $(BUILD)/game.bin
TEST = $(BUILD)/sisyphus-test.bin
HOST_CC = cc

all: $(ELF) $(BIN)

$(ELF): $(OBJS) sys1.ld | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS) -Wl,-Map,$(BUILD)/game.map

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.S | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@
	python3 tools/checksum.py $@

# Host-side parity tests for portable sources. Needs a host C
# compiler, which the dev shell provides.
check: tests/test_rand.c src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) -std=c99 -Wall -Wextra -Isrc -o $(BUILD)/test_rand tests/test_rand.c src/rand.c
	$(BUILD)/test_rand

# Flat test image for Phosphor: BIOS at 0, cartridge at $010000.
test-image: $(BIN) $(ATARI_ASSETS)/marble_program.bin | $(BUILD)
	dd if=/dev/zero of=$(TEST) bs=1024 count=544 status=none
	dd if=$(ATARI_ASSETS)/marble_program.bin of=$(TEST) bs=1024 count=32 conv=notrunc status=none
	dd if=$(BIN) of=$(TEST) bs=1024 seek=64 conv=notrunc status=none

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)

.PHONY: all check test-image clean
