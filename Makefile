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

# A failed recipe leaves no half-written object or binary behind.
# Note this does NOT cover the tidy stamps below: make only deletes
# a target the recipe actually changed, and a stamp whose recipe
# died before the touch was never written. Those clear themselves
# instead - see the rule.
.DELETE_ON_ERROR:

BUILD   = build
CC      = m68k-none-elf-gcc
OBJCOPY = m68k-none-elf-objcopy
OBJDUMP = m68k-none-elf-objdump
ATARI_ASSETS = atari-assets

# -m68010 stays explicit on every invocation even though the toolchain
# defaults to it: belt and braces, and it documents the one CPU this
# game runs on. WARNFLAGS rides on both the cross build and every
# host test line below, so the code that ships and the code under
# test are checked the same way.
WARNFLAGS = -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow \
	-Wstrict-prototypes -Wmissing-prototypes -Wundef -Wcast-align \
	-Wpedantic -Werror
# -Os, not -O2. The cartridge is 128K and -O2 filled 122K of it
# at 40% of the routines ported; -Os is 42% smaller, which is the
# difference between the rest of the port fitting and not. Frame
# timing on the real 68010 is unmeasured either way.
# SIS_NATIVE_MEMBUS: one big-endian load per word and long
# instead of assembling each from bytes. Worth about 29% of
# the cartridge, which the space budget needs - see
# project-sisyphus-d5wu. Safe because `make check-membus`
# runs the whole host suite with an audit that aborts on any
# odd word or long access, and the suite is clean.
#
# The native path reads and writes through memcpy, so it does
# not need -fno-strict-aliasing; GCC folds it to a single
# instruction at -Os.
CFLAGS  = -m68010 -ffreestanding -Os -DSIS_NATIVE_MEMBUS $(WARNFLAGS)
LDFLAGS = -T sys1.ld -nostdlib -nostartfiles
LDLIBS  = -lgcc

OBJS = $(BUILD)/crt0.o $(BUILD)/main.o $(BUILD)/rand.o \
       $(BUILD)/frame.o $(BUILD)/delay.o $(BUILD)/overlap.o \
       $(BUILD)/extents.o $(BUILD)/interp.o $(BUILD)/slots.o \
       $(BUILD)/olist.o $(BUILD)/display.o $(BUILD)/tile.o \
       $(BUILD)/phys.o $(BUILD)/script.o $(BUILD)/text.o \
       $(BUILD)/respawn.o $(BUILD)/t6g.o $(BUILD)/w121b8.o \
       $(BUILD)/dchain.o $(BUILD)/bios.o $(BUILD)/round.o $(BUILD)/round2.o $(BUILD)/rt.o $(BUILD)/machine.o $(BUILD)/terrain.o $(BUILD)/boot.o $(BUILD)/vblank.o $(BUILD)/sysctl.o $(BUILD)/board.o $(BUILD)/cartdata.o $(BUILD)/biosabi.o
ELF  = $(BUILD)/game.elf
BIN  = $(BUILD)/game.bin
TEST = $(BUILD)/sisyphus-test.bin
HOST_CC = cc
# Sanitizers run on the host tests: UBSan catches signed
# overflow, oversized shifts, and misaligned access, which
# is where 68000-arithmetic reproductions go wrong; ASan
# catches the memory errors. -fno-sanitize-recover makes
# any finding fatal.
HOSTCFLAGS = -std=c99 $(WARNFLAGS) -fsanitize=undefined,address \
	-fno-sanitize-recover=all -Isrc
# The oracle tools run trap-input records that divide by zero
# on purpose: the 68010 traps, the harness catches SIGFPE and
# excludes those records, and the port stays trap-faithful.
# UBSan would abort before SIGFPE fires, so these two build
# with ASan only; the same sources stay under UBSan in the
# unit tests above.
ORACLECFLAGS = -std=c99 $(WARNFLAGS) -fsanitize=address -Isrc

all: $(ELF) $(BIN)

$(ELF): $(OBJS) sys1.ld | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS) -Wl,-Map,$(BUILD)/game.map

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.S | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

# The data runs the cartridge carries verbatim. tools/extents.py cuts
# them out of the staged image into atari-assets/ (gitignored), and
# src/cartdata.S .incbin's them from the repo root, so the assembler
# runs with -I. and the dumps never enter the repo.
EXTENT_RUNS = $(ATARI_ASSETS)/extent_1d35f.bin

$(EXTENT_RUNS): tools/extents.py $(ATARI_ASSETS)/marble_program.bin
	python3 tools/extents.py

$(BUILD)/cartdata.o: src/cartdata.S $(EXTENT_RUNS) | $(BUILD)
	$(CC) $(CFLAGS) -I. -c $< -o $@

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@
	python3 tools/checksum.py $@

# Host-side parity tests for portable sources. Needs a host C
# compiler, which the dev shell provides. The frame and delay tests
# set the tick from a helper thread, hence -pthread.
# Each test is its own run-% target so `make -j` can build and run
# them concurrently instead of serializing the recipe.
TESTS = test_rand test_frame test_delay test_overlap test_extents \
	test_interp test_slots test_olist test_display test_build \
	test_tile test_phys test_sight test_orient test_setup \
	test_script test_text test_respawn test_t6g test_dchain \
	test_machine test_boot test_vblank

check: $(addprefix run-,$(TESTS))

# Does any word or long access in the port land on an odd address?
# On the host both accessor paths are correct either way, so the
# tests passing says nothing - the question has to be asked. This
# rebuilds the suite with src/membus.h's audit on, which aborts on
# the first odd access, and a clean run is the evidence that
# SIS_NATIVE_MEMBUS is safe on a 68010. See project-sisyphus-d5wu.
check-membus:
	$(MAKE) clean-tests
	$(MAKE) check HOSTCFLAGS='$(HOSTCFLAGS) -DSIS_MEMBUS_AUDIT'
	$(MAKE) clean-tests
	@echo "check-membus: no odd word or long access in the whole suite"

clean-tests:
	@rm -f $(addprefix $(BUILD)/,$(TESTS))

run-%: $(BUILD)/%
	$(BUILD)/$*

$(BUILD)/test_rand: tests/test_rand.c src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_rand.c src/rand.c

$(BUILD)/test_frame: tests/test_frame.c src/frame.c src/frame.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -pthread -o $@ tests/test_frame.c src/frame.c

$(BUILD)/test_delay: tests/test_delay.c src/delay.c src/delay.h src/frame.c src/frame.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -pthread -o $@ tests/test_delay.c src/delay.c src/frame.c

$(BUILD)/test_overlap: tests/test_overlap.c src/overlap.c src/overlap.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_overlap.c src/overlap.c

$(BUILD)/test_extents: tests/test_extents.c src/extents.c src/extents.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_extents.c src/extents.c

$(BUILD)/test_interp: tests/test_interp.c src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_interp.c src/interp.c

$(BUILD)/test_slots: tests/test_slots.c src/slots.c src/slots.h src/w121b8.c src/t6g.c src/t6g.h src/respawn.c src/respawn.h src/script.c src/script.h src/phys.c src/phys.h src/text.c src/text.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_slots.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/bios.c

$(BUILD)/test_olist: tests/test_olist.c src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_olist.c src/olist.c src/extents.c src/overlap.c

$(BUILD)/test_display: tests/test_display.c src/display.c src/display.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_display.c src/display.c src/olist.c src/extents.c src/overlap.c

$(BUILD)/test_build: tests/test_build.c src/display.c src/display.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_build.c src/display.c src/olist.c src/extents.c src/overlap.c

$(BUILD)/test_tile: tests/test_tile.c src/tile.c src/tile.h src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_tile.c src/tile.c src/bios.c

$(BUILD)/test_phys: tests/test_phys.c src/phys.c src/phys.h src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_phys.c src/phys.c src/interp.c

$(BUILD)/test_sight: tests/test_sight.c src/phys.c src/phys.h src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_sight.c src/phys.c src/interp.c

$(BUILD)/test_orient: tests/test_orient.c src/phys.c src/phys.h src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_orient.c src/phys.c src/interp.c

$(BUILD)/test_vblank: tests/test_vblank.c src/vblank.c src/vblank.h src/sysctl.c src/sysctl.h src/boot.c src/boot.h src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/bios.c src/display.c src/dchain.c src/frame.c | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_vblank.c src/vblank.c src/sysctl.c src/boot.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/bios.c src/display.c src/dchain.c src/frame.c

$(BUILD)/test_boot: tests/test_boot.c src/boot.c src/boot.h src/bios.c src/bios.h src/display.c src/extents.c src/overlap.c src/olist.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/rand.c src/dchain.c src/frame.c | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_boot.c src/boot.c src/bios.c src/display.c src/extents.c src/overlap.c src/olist.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/rand.c src/dchain.c src/frame.c

$(BUILD)/test_machine: tests/test_machine.c src/machine.c src/machine.h src/terrain.c src/terrain.h src/bios.c src/bios.h src/display.c src/extents.c src/overlap.c src/olist.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/rand.c src/dchain.c src/frame.c src/delay.c src/delay.h src/round.c src/round.h src/round2.c src/tile.c src/tile.h src/vblank.c src/vblank.h src/sysctl.c src/boot.c | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -pthread -o $@ tests/test_machine.c src/machine.c src/terrain.c src/bios.c src/display.c src/extents.c src/overlap.c src/olist.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/rand.c src/dchain.c src/frame.c src/delay.c src/round.c src/round2.c src/tile.c src/vblank.c src/sysctl.c src/boot.c

$(BUILD)/test_setup: tests/test_setup.c src/slots.c src/slots.h src/w121b8.c src/t6g.c src/t6g.h src/respawn.c src/respawn.h src/script.c src/script.h src/phys.c src/phys.h src/text.c src/text.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h src/dchain.c src/dchain.h src/bios.c src/bios.h src/round.c src/round.h src/round2.c src/display.c src/display.h src/tile.c src/tile.h src/frame.c src/frame.h src/delay.c src/delay.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -pthread -o $@ tests/test_setup.c src/round.c src/round2.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/dchain.c src/bios.c src/display.c src/tile.c src/frame.c src/delay.c

$(BUILD)/test_script: tests/test_script.c src/script.c src/script.h src/slots.c src/slots.h src/w121b8.c src/t6g.c src/t6g.h src/respawn.c src/respawn.h src/phys.c src/phys.h src/text.c src/text.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_script.c src/script.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/bios.c

$(BUILD)/test_text: tests/test_text.c src/text.c src/text.h src/script.c src/script.h src/slots.c src/slots.h src/w121b8.c src/t6g.c src/t6g.h src/respawn.c src/respawn.h src/phys.c src/phys.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_text.c src/text.c src/script.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/phys.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/bios.c

$(BUILD)/test_respawn: tests/test_respawn.c src/respawn.c src/respawn.h src/script.c src/script.h src/slots.c src/slots.h src/w121b8.c src/t6g.c src/t6g.h src/phys.c src/phys.h src/text.c src/text.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h src/dchain.c src/dchain.h src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_respawn.c src/respawn.c src/script.c src/slots.c src/w121b8.c src/t6g.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/dchain.c src/bios.c

$(BUILD)/test_t6g: tests/test_t6g.c src/t6g.c src/t6g.h src/w121b8.c src/respawn.c src/respawn.h src/script.c src/script.h src/slots.c src/slots.h src/phys.c src/phys.h src/text.c src/text.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_t6g.c src/t6g.c src/w121b8.c src/respawn.c src/script.c src/slots.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/bios.c

$(BUILD)/test_dchain: tests/test_dchain.c src/dchain.c src/dchain.h src/respawn.c src/respawn.h src/script.c src/script.h src/slots.c src/slots.h src/w121b8.c src/t6g.c src/t6g.h src/phys.c src/phys.h src/text.c src/text.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_dchain.c src/dchain.c src/respawn.c src/script.c src/slots.c src/w121b8.c src/t6g.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/bios.c

# Differential oracle: replay pinned inputs through the C port
# and diff against the Marble Love golden outputs, dropping
# the trap-input records in the skip file. Needs the ROM blob
# (ignored by git); point MARBLE_ROM at it when absent.
MARBLE_ROM ?= atari-assets/marble_program.bin
ORACLE_DIR = tests/oracle

$(BUILD)/dump_c: $(ORACLE_DIR)/dump_c.c src/phys.c src/phys.h src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(ORACLECFLAGS) -o $@ $(ORACLE_DIR)/dump_c.c src/phys.c src/interp.c

$(BUILD)/vcmp: $(ORACLE_DIR)/vcmp.c | $(BUILD)
	$(HOST_CC) $(ORACLECFLAGS) -o $@ $(ORACLE_DIR)/vcmp.c

$(BUILD)/dump_oracle: $(ORACLE_DIR)/dump_oracle.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/dchain.c src/bios.c src/bios.h | $(BUILD)
	$(HOST_CC) $(ORACLECFLAGS) -o $@ $(ORACLE_DIR)/dump_oracle.c src/slots.c src/w121b8.c src/t6g.c src/respawn.c src/script.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c src/dchain.c src/bios.c

check-oracle: $(BUILD)/dump_c $(BUILD)/vcmp $(BUILD)/dump_oracle
	[ -f $(MARBLE_ROM) ] || (echo "missing ROM blob: set MARBLE_ROM" >&2; exit 1)
	$(BUILD)/dump_c $(MARBLE_ROM) $(ORACLE_DIR)/inputs_1c014.bin $(BUILD)/out_c.bin
	$(BUILD)/vcmp 73 $(ORACLE_DIR)/skip_1c014.txt $(ORACLE_DIR)/vectors_1c014.bin $(BUILD)/out_c.bin
	$(BUILD)/dump_oracle 15bd0 $(ORACLE_DIR)/inputs_15bd0.bin $(BUILD)/out_15bd0.bin
	$(BUILD)/vcmp 8192 $(ORACLE_DIR)/skip_15bd0.txt $(ORACLE_DIR)/vectors_15bd0.bin $(BUILD)/out_15bd0.bin
	$(BUILD)/dump_oracle 28608 $(ORACLE_DIR)/inputs_28608.bin $(BUILD)/out_28608.bin
	$(BUILD)/vcmp 8192 $(ORACLE_DIR)/skip_28608.txt $(ORACLE_DIR)/vectors_28608.bin $(BUILD)/out_28608.bin
	$(BUILD)/dump_oracle 262b2 $(ORACLE_DIR)/inputs_262b2.bin $(BUILD)/out_262b2.bin
	$(BUILD)/vcmp 8192 $(ORACLE_DIR)/skip_262b2.txt $(ORACLE_DIR)/vectors_262b2.bin $(BUILD)/out_262b2.bin

# Phosphor RHAI checks: drive the real ROM set headless and
# assert on memory, failing on any nonzero script exit.
# Needs phosphor-script plus a ROM dir passed as MAME_ROMS;
# both are user-supplied, with no host paths baked in.
# Each check is its own check-phosphor-% target so `make -j` can
# run them concurrently instead of serializing the recipe.
PHOSPHOR_SCRIPT ?= phosphor-script
MAME_ROMS ?=

PHOSPHOR_CHECKS = boot_600f level_vectors sight_1800f diff_prox \
	diff_caba diff_scroll diff_t6g_leaves diff_cd00 diff_bc88 \
	s2n_attract s2n_coined s2n_movement diff_15bd0 boot_ram \
	diff_29cce diff_1881c diff_175c8 diff_25e7c diff_25df6 diff_121b8 \
	diff_1bb08 diff_1bbaa diff_17934 diff_132e0 diff_13068 \
	diff_150d0 diff_19e42 diff_19a40 diff_19baa diff_bab2 diff_160f6 \
	diff_10456 diff_11ac2 diff_121a6 diff_26e14 diff_12d6e diff_12d46 diff_12fd0 diff_26b10 diff_26b2a diff_28f28 diff_1a668 diff_1a41e diff_190ee diff_13a98 diff_12f44 diff_12dfa diff_199d6 diff_1599a diff_15a12 diff_14bce diff_14c46 diff_172c2 diff_1778e diff_1d242 diff_1d1ec diff_12dae diff_193d8 diff_159d8 diff_18ffa diff_17346 diff_144e4 diff_1bb50 diff_182ba diff_1cc62 diff_158f6 diff_18cd2 \
	diff_bios_3874 diff_28f62 diff_28e3c diff_286b0 diff_286ee \
	diff_28624 diff_bios_3784 diff_283c2 diff_16e8e diff_16f6c diff_1a7a8 \
	diff_12886 diff_13334 diff_1344c diff_14c0c diff_15884 diff_158ac diff_15c46 diff_15fe6 diff_1605c diff_160ae diff_160d4 diff_1730c diff_18f46 diff_19460 diff_194ba diff_19976 diff_1a80a diff_1b12a diff_1b5a6 diff_1b5b4 diff_1b5c2 diff_1bb28 diff_1d06a diff_253bc diff_26b66 diff_285b0 \
	diff_15d10 \
	diff_18a1e diff_1937c diff_2637a \
	diff_261bc diff_26196 \
	diff_1c676 \
	diff_15db6 \
	diff_15e24 \
	diff_1706c \
	diff_19d94 \
	diff_14e92 \
	diff_1924e \
	diff_186ac \
	diff_18e6c \
	diff_15460 \
	diff_19692 \
	diff_198bc \
	diff_1960e \
	diff_1973c \
	diff_1953e \
	diff_25fc2 \
	diff_25bae \
	diff_25c74 \
	diff_2591a \
	diff_13966 \
	diff_259b4 \
	diff_12896 \
	diff_1365c \
	diff_26f3e \
	diff_10392 \
	diff_bios_401f \
	diff_bios_2abc \
	diff_10504 \
	diff_machine \
	diff_41c8 \
	diff_1a9cc diff_boot_entry diff_26bee diff_288f8 \
	diff_26d4e diff_26b88 diff_1ac18 diff_18dca diff_28d02 \
	diff_28a96 diff_bios_472a diff_28972 diff_28788 \
	diff_10116 diff_1abd4 diff_1aa38 diff_1ad54 diff_1a444 \
	diff_16ec6 diff_4790 diff_11428 diff_2a24 diff_11654 \
	diff_11452 diff_12186 diff_1101e diff_40d8 diff_1464a

check-phosphor: $(addprefix check-phosphor-,$(PHOSPHOR_CHECKS))

check-phosphor-%:
	$(PHOSPHOR_SCRIPT) run tests/phosphor/$*.rhai --machine marblemadness $(MAME_ROMS)

# A bootable ROM set carrying OUR cartridge: tools/cartrom.py splits
# the checksummed image back into the eight program chips and copies
# every other entry - BIOS, Slapstic, graphics - from the real set.
# Output lands under build/, which is gitignored; no dump is written
# into the repo.
ROMSET = $(BUILD)/romset/marble.zip

$(ROMSET): $(BIN) tools/cartrom.py
	python3 tools/cartrom.py --mame-roms $(MAME_ROMS) --out $(BUILD)/romset

romset: $(ROMSET)

# Boot the port as a cartridge. Separate from check-phosphor because
# it is the only check that runs OUR image rather than planting calls
# into the real ROM, and because our eight chips carry our CRCs, so
# the set has to be opened with --no-verify.
check-ourboot: $(ROMSET)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/ourboot.rhai --machine marblemadness \
		--no-verify $(BUILD)/romset

# The only check that exercises a target-specific path. Everything in
# PHOSPHOR_CHECKS drives the Atari ROM, and the host tests run our C
# on x86 where the `#ifdef __m68k__` branches in src/bios.c are not
# compiled - so the BIOS call ABI is reachable from nowhere else.
# Needs --elf to arm our own symbols by name.
check-ourbios: $(ROMSET) $(ELF)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/ourbios.rhai --machine marblemadness \
		--no-verify $(BUILD)/romset --elf $(ELF)

# ROM port coverage: live Ghidra inventory as the denominator,
# ported-% from the FUN_ citations in src/, ROM-verified-%
# from the differential tests. Report-only: prints numbers
# for the README, never fails the build.
coverage:
	python3 tools/coverage.py

# GCC static analyzer over the game sources with the
# cross compiler: path-sensitive null, uninitialized,
# and out-of-bounds checks on the target build itself.
# Slower than a normal build, so it runs on demand
# rather than on every build.
analyze:
	$(CC) $(CFLAGS) -fanalyzer -fsyntax-only src/*.c

# Python lint: black-compatible formatting plus the
# bug-finding, modernization, and mechanical rules
# (pyflakes, shebang/executable mismatch, unused
# unpacks, needless if-else, min/max, extra parens,
# unclosed files, printf-style and format() calls,
# magic values, branch/argument/statement caps,
# collapsible and return-if simplifications) over the
# owned scripts. reference/ is a read-only submodule and
# stays out. The models name every ROM immediate and stay
# under the complexity caps, so the full set holds.
# Needs ruff on PATH (the dev shell provides it).
lint-python:
	ruff format --check tests/models tools
	ruff check --select F,EXE001,RUF059,SIM108,PLR1730,UP034,SIM115,UP031,UP032,PLR2004,PLR0912,PLR0913,PLR0915,PLR0917,SIM102,SIM103,SIM109,SIM113 tests/models tools

# Provenance audit: tripwires for the reimplementation policy
# stated in the README. Fails on pasted decompiler output in
# shipped sources and models, on tracked binaries outside the
# oracle allowlist, and on tracked files under reference/
# beyond the submodule pointer. Needs python3 and git on PATH.
audit:
	python3 tools/audit.py

# C static analysis: cppcheck plus clang-tidy over the game
# sources and the host-side C tests (both already host-only,
# so clang-tidy's lack of an M68k backend costs nothing here).
# Second opinions alongside -Wconversion/-Wshadow and `make
# analyze`'s cross -fanalyzer pass, not a replacement for either:
# shiftNegativeLHS, knownConditionTrueFalse, implicit-widening-
# of-multiplication-result and narrowing-conversions are the
# classes this catches statically that the others don't.
# bugprone-easily-swappable-parameters, performance-no-int-to-ptr,
# and clang-analyzer-core.FixedAddressDereference are excluded:
# they fire on this project's normal positional-parameter and
# fixed-address MMIO style, not on real bugs. The clang-tidy leg
# gates: the backlog it found (8qc, qqk, kxv, m2j) is fixed or
# NOLINT'd with a cited reason, so --warnings-as-errors=* turns any
# new finding into a build failure, catching regressions before
# they land. The cppcheck leg gates the same way: its backlog
# (0ek, it6, z5r, 2al) is fixed or suppressed inline with a cited
# reason, so --error-exitcode=1 fails the build on any new
# finding. --inline-suppr honors those per-site suppressions.
# Needs cppcheck and clang-tidy on PATH. The two tools are
# independent passes over the same sources, split into their own
# targets so `make -j` runs them side by side.
lint-c: lint-cppcheck lint-tidy

# -j is cppcheck's own fan-out, 12.2s to 5.0s. It disables the
# whole-program unusedFunction check, which costs nothing here:
# that check is not active under --enable=style in this version,
# verified by feeding both forms a deliberately uncalled function
# and getting silence from each.
lint-cppcheck:
	cppcheck -j $(TIDY_JOBS) \
		--enable=warning,style,performance,portability \
		--inline-suppr --error-exitcode=1 \
		--std=c99 -Isrc -q src/*.c tests/*.c tests/oracle/*.c

# clang-tidy is the slowest gate in the tree and was the only one
# that could not use the machine: one invocation over all the
# sources, single-threaded, ninety-six seconds every time.
#
# One stamp per source fixes both halves of that. The stamps fan out
# under `make -j`, and a file whose stamp is newer than itself and
# every header is skipped, so an edit to one file re-lints one file.
# lint-tidy re-enters make with its own -j so a plain `make lint-c`
# is parallel too, rather than only `make -j lint-c`.
#
# The header dependency is deliberately coarse - every src header,
# not the real include graph - because clang-tidy's findings depend
# on what it can see, and a stale pass is worse than a redundant
# one.
TIDY_SRCS   = $(wildcard src/*.c) $(wildcard tests/*.c) \
	$(wildcard tests/oracle/*.c)
TIDY_STAMPS = $(patsubst %.c,$(BUILD)/tidy/%.tidy,$(TIDY_SRCS))
TIDY_JOBS  ?= $(shell nproc 2>/dev/null || echo 4)

lint-tidy:
	@$(MAKE) --no-print-directory -j$(TIDY_JOBS) $(TIDY_STAMPS)

$(BUILD)/tidy/%.tidy: %.c $(wildcard src/*.h)
	@mkdir -p $(dir $@)
	@rm -f $@
	clang-tidy --warnings-as-errors="*" \
		--checks="-*,bugprone-*,cert-*,clang-analyzer-*,performance-*,\
-bugprone-easily-swappable-parameters,-performance-no-int-to-ptr,\
-clang-analyzer-core.FixedAddressDereference" \
		$< -- -std=c99 -Isrc
	@touch $@

# A symbols-only ELF naming every routine in the Atari ROM, derived
# from tools/rom_functions.txt. Load it with --elf and a trace of the
# REAL machine reads as names instead of bare PCs, the way --elf
# build/game.elf already does for ours. Needs no marble.zip and
# carries no Atari bytes.
# Per-routine size against the Atari original, so the cartridge's
# size budget can be spent where it is worth it. Report-only.
sizediff: $(ELF) $(BUILD)/marble.elf
	python3 tools/sizediff.py

romelf: $(BUILD)/marble.elf

$(BUILD)/marble.elf: tools/romelf.py tools/rom_functions.txt | $(BUILD)
	python3 tools/romelf.py --out $@

# Flat test image for Phosphor: BIOS at 0, cartridge at $010000.
test-image: $(BIN) $(ATARI_ASSETS)/marble_program.bin | $(BUILD)
	dd if=/dev/zero of=$(TEST) bs=1024 count=544 status=none
	dd if=$(ATARI_ASSETS)/marble_program.bin of=$(TEST) bs=1024 count=32 conv=notrunc status=none
	dd if=$(BIN) of=$(TEST) bs=1024 seek=64 conv=notrunc status=none

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)

# Everything: build plus every check/lint/analysis target, including
# the ones that need ROM assets on hand (check-oracle, check-phosphor).
# `all` stays build-only so a bare `make` keeps working in a fresh
# checkout; run `make -jN world` for the full set in parallel.
world: all check check-oracle check-phosphor lint-c lint-python analyze audit

# run-% and check-phosphor-% stay out of this list: GNU Make
# resolves a .PHONY name against its own empty stub before trying
# pattern rules, which would shadow run-%/check-phosphor-% and
# silently no-op every test and phosphor check. Both already lack
# a matching file, so make treats them as always out of date
# without the .PHONY marking.
.PHONY: all check check-oracle check-phosphor check-ourboot check-ourbios romset \
	check-membus clean-tests \
	test-image clean lint-python romelf sizediff \
	lint-c lint-cppcheck lint-tidy analyze audit world
