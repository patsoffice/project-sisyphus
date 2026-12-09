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
# game runs on. WARNFLAGS rides on both the cross build and every
# host test line below, so the code that ships and the code under
# test are checked the same way.
WARNFLAGS = -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow \
	-Wstrict-prototypes -Wmissing-prototypes -Wundef -Wcast-align \
	-Wpedantic -Werror
CFLAGS  = -m68010 -ffreestanding -O2 $(WARNFLAGS)
LDFLAGS = -T sys1.ld -nostdlib -nostartfiles
LDLIBS  = -lgcc

OBJS = $(BUILD)/crt0.o $(BUILD)/main.o $(BUILD)/rand.o \
       $(BUILD)/frame.o $(BUILD)/delay.o $(BUILD)/overlap.o \
       $(BUILD)/extents.o $(BUILD)/interp.o $(BUILD)/slots.o \
       $(BUILD)/olist.o $(BUILD)/display.o $(BUILD)/tile.o \
       $(BUILD)/phys.o $(BUILD)/script.o $(BUILD)/text.o \
       $(BUILD)/respawn.o $(BUILD)/t6g.o $(BUILD)/w121b8.o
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

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@
	python3 tools/checksum.py $@

# Host-side parity tests for portable sources. Needs a host C
# compiler, which the dev shell provides. The frame and delay tests
# set the tick from a helper thread, hence -pthread.
check: $(BUILD)/test_rand $(BUILD)/test_frame $(BUILD)/test_delay $(BUILD)/test_overlap $(BUILD)/test_extents $(BUILD)/test_interp $(BUILD)/test_slots $(BUILD)/test_olist $(BUILD)/test_display $(BUILD)/test_build $(BUILD)/test_tile $(BUILD)/test_phys $(BUILD)/test_sight $(BUILD)/test_orient $(BUILD)/test_setup $(BUILD)/test_script $(BUILD)/test_text $(BUILD)/test_respawn $(BUILD)/test_t6g
	$(BUILD)/test_rand
	$(BUILD)/test_frame
	$(BUILD)/test_delay
	$(BUILD)/test_overlap
	$(BUILD)/test_extents
	$(BUILD)/test_interp
	$(BUILD)/test_slots
	$(BUILD)/test_olist
	$(BUILD)/test_display
	$(BUILD)/test_build
	$(BUILD)/test_tile
	$(BUILD)/test_phys
	$(BUILD)/test_sight
	$(BUILD)/test_orient
	$(BUILD)/test_setup
	$(BUILD)/test_script
	$(BUILD)/test_text
	$(BUILD)/test_respawn
	$(BUILD)/test_t6g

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

$(BUILD)/test_slots: tests/test_slots.c src/slots.c src/slots.h src/phys.c src/phys.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_slots.c src/slots.c src/phys.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c

$(BUILD)/test_olist: tests/test_olist.c src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_olist.c src/olist.c src/extents.c src/overlap.c

$(BUILD)/test_display: tests/test_display.c src/display.c src/display.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_display.c src/display.c src/olist.c src/extents.c src/overlap.c

$(BUILD)/test_build: tests/test_build.c src/display.c src/display.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_build.c src/display.c src/olist.c src/extents.c src/overlap.c

$(BUILD)/test_tile: tests/test_tile.c src/tile.c src/tile.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_tile.c src/tile.c

$(BUILD)/test_phys: tests/test_phys.c src/phys.c src/phys.h src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_phys.c src/phys.c src/interp.c

$(BUILD)/test_sight: tests/test_sight.c src/phys.c src/phys.h src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_sight.c src/phys.c src/interp.c

$(BUILD)/test_orient: tests/test_orient.c src/phys.c src/phys.h src/interp.c src/interp.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_orient.c src/phys.c src/interp.c

$(BUILD)/test_setup: tests/test_setup.c src/slots.c src/slots.h src/phys.c src/phys.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_setup.c src/slots.c src/phys.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c

$(BUILD)/test_script: tests/test_script.c src/script.c src/script.h src/slots.c src/slots.h src/phys.c src/phys.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_script.c src/script.c src/slots.c src/phys.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c

$(BUILD)/test_text: tests/test_text.c src/text.c src/text.h src/script.c src/script.h src/slots.c src/slots.h src/phys.c src/phys.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_text.c src/text.c src/script.c src/slots.c src/phys.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c

$(BUILD)/test_respawn: tests/test_respawn.c src/respawn.c src/respawn.h src/script.c src/script.h src/slots.c src/slots.h src/phys.c src/phys.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_respawn.c src/respawn.c src/script.c src/slots.c src/phys.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c

$(BUILD)/test_t6g: tests/test_t6g.c src/t6g.c src/t6g.h src/w121b8.c src/respawn.c src/respawn.h src/script.c src/script.h src/slots.c src/slots.h src/phys.c src/phys.h src/text.c src/text.h src/interp.c src/interp.h src/olist.c src/olist.h src/extents.c src/extents.h src/overlap.c src/overlap.h src/rand.c src/rand.h | $(BUILD)
	$(HOST_CC) $(HOSTCFLAGS) -o $@ tests/test_t6g.c src/t6g.c src/w121b8.c src/respawn.c src/script.c src/slots.c src/phys.c src/text.c src/interp.c src/olist.c src/extents.c src/overlap.c src/rand.c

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

check-oracle: $(BUILD)/dump_c $(BUILD)/vcmp
	[ -f $(MARBLE_ROM) ] || (echo "missing ROM blob: set MARBLE_ROM" >&2; exit 1)
	$(BUILD)/dump_c $(MARBLE_ROM) $(ORACLE_DIR)/inputs_1c014.bin $(BUILD)/out_c.bin
	$(BUILD)/vcmp 73 $(ORACLE_DIR)/skip_1c014.txt $(ORACLE_DIR)/vectors_1c014.bin $(BUILD)/out_c.bin

# Phosphor RHAI checks: drive the real ROM set headless and
# assert on memory, failing on any nonzero script exit.
# Needs phosphor-script plus a ROM dir passed as MAME_ROMS;
# both are user-supplied, with no host paths baked in.
PHOSPHOR_SCRIPT ?= phosphor-script
MAME_ROMS ?=

check-phosphor:
	$(PHOSPHOR_SCRIPT) run tests/phosphor/boot_600f.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/level_vectors.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/sight_1800f.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_prox.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_caba.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_scroll.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_t6g_leaves.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_cd00.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_bc88.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/s2n_attract.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/s2n_coined.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/s2n_movement.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_15bd0.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/boot_ram.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_29cce.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_1881c.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_175c8.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_25e7c.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_25df6.rhai --machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/diff_121b8.rhai --machine marblemadness $(MAME_ROMS)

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
# they land. cppcheck stays a non-failing backlog (leading `-`,
# and cppcheck does not fail on findings by default) until its own
# findings are triaged per 2al. Needs cppcheck and clang-tidy on
# PATH.
lint-c:
	-cppcheck --enable=warning,style,performance,portability \
		--std=c99 -Isrc -q src/*.c tests/*.c tests/oracle/*.c
	clang-tidy --warnings-as-errors="*" \
		--checks="-*,bugprone-*,cert-*,clang-analyzer-*,performance-*,\
-bugprone-easily-swappable-parameters,-performance-no-int-to-ptr,\
-clang-analyzer-core.FixedAddressDereference" \
		src/*.c tests/*.c tests/oracle/*.c -- -std=c99 -Isrc

# Flat test image for Phosphor: BIOS at 0, cartridge at $010000.
test-image: $(BIN) $(ATARI_ASSETS)/marble_program.bin | $(BUILD)
	dd if=/dev/zero of=$(TEST) bs=1024 count=544 status=none
	dd if=$(ATARI_ASSETS)/marble_program.bin of=$(TEST) bs=1024 count=32 conv=notrunc status=none
	dd if=$(BIN) of=$(TEST) bs=1024 seek=64 conv=notrunc status=none

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)

.PHONY: all check check-oracle check-phosphor test-image clean lint-python lint-c analyze audit
