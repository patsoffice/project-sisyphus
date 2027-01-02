# Sisyphus skeleton -- Atari System 1 (68010, bare metal).
# Build inside the Nix dev shell: `nix develop` then `make`.
# All outputs go under build/: rom3.elf and rom3.bin (the ROM3
# window, which `make` builds by default), the romset-stock and
# romset-mod ROM sets the gates drive, and the host test binaries.
#
# Several targets read staged Atari bytes from
# atari-assets/marble_program.bin, so run `python3 tools/roms.py`
# first (once per checkout).

# NO BUILTIN RULES. Without this, a target with no rule here falls
# through to make's own `%: %.c`, which builds it with $(CC) - the CROSS
# compiler. `make tests/test_slots` then cross-compiled a HOST test for
# the 68010 and reported `stdio.h: No such file or directory`, which
# reads like a missing include in a file whose stdio.h is perfectly
# correct. The host suites are build/test_<name>, or `make
# run-test_<name>`; a mistyped target now says there is no rule for it
# instead of inventing one. Nothing here relies on an implicit rule:
# every object, binary and generated file has its own recipe.
MAKEFLAGS += --no-builtin-rules
.SUFFIXES:

# A failed recipe leaves no half-written object or binary behind.
# Note this does NOT cover the tidy stamps below: make only deletes
# a target the recipe actually changed, and a stamp whose recipe
# died before the touch was never written. Those clear themselves
# instead - see the rule.
.DELETE_ON_ERROR:

# PARALLEL BY DEFAULT. Nothing here needs to be serial - the gates are
# independent, the per-routine comparisons especially so - and the full
# gate set is 54 seconds this way against about six minutes served one
# target at a time. Eight rather than $(nproc) because the heavy jobs
# are whole emulated machines rather than compiles: twenty-three of
# those on a smaller machine would swap, and eight is most of the win
# on any machine that can host this toolchain at all.
#
# ONLY WHEN THE USER DID NOT SAY. An explicit -j, -jN or --jobs=N
# appears in MAKEFLAGS as its own word, so this leaves it alone: -j1
# still serializes, which is what to reach for when a parallel failure
# needs reading in order.
ifeq (,$(filter -j% --jobs%,$(MAKEFLAGS)))
MAKEFLAGS += -j8
endif

BUILD   = build
CC      = m68k-none-elf-gcc
OBJCOPY = m68k-none-elf-objcopy
NM      = m68k-none-elf-nm
OBJDUMP = m68k-none-elf-objdump
ATARI_ASSETS = atari-assets

# THE TWO ROM SETS, DEFINED UP HERE AND NOT BESIDE THE RULES THAT BUILD
# THEM, because a PATTERN RULE EXPANDS ITS PREREQUISITES WHEN IT IS READ.
# These sat next to their own build rules at the bottom of the file while
# `check-phosphor-%: $(ROMSET_STOCK) $(ROMSET_MOD)` was read hundreds of
# lines earlier, so both expanded to EMPTY and that rule had no
# prerequisites at all. GNU Make reported it without complaint:
#
#     File 'check-phosphor-diff_26e14' does not exist.
#     Must remake target 'check-phosphor-diff_26e14'.
#
# and ran the script against whatever chips were on disk. Touching a
# source file and running one row recompiled NOTHING, so a differential
# could pass against a stale image: the $26E14 teeth run scored 0 of 14
# breaks caught, every one of them Atari compared with Atari. `all` and
# `romset-mod` were unaffected, their rules being read after line 825,
# which is why the combined gate invocation always looked sound.
#
# `run-%: $(BUILD)/%` is the only other pattern rule and BUILD is set
# above it, so this was the one.
ROMSET_STOCK = $(BUILD)/romset-stock/marble.zip
ROMSET_MOD = $(BUILD)/romset-mod/marble.zip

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
# -I$(BUILD) is for the generated memmap.h; see MEMMAP_H below.
# -fno-tree-loop-distribute-patterns BECAUSE A FREESTANDING TARGET HAS
# NO libc TO CALL. -ffreestanding stops GCC assuming the library exists,
# but it does NOT stop the loop-distribution pass recognising a
# hand-written byte loop and rewriting it as a call to memcpy, memmove
# or memset - the standard lets a freestanding implementation still
# require those four. There is no libc here and nothing to provide them,
# so the call is simply an undefined reference at link time.
#
# FOUND BY sis_unqueue AT -O2: its queue shift is `for (p2 = e; p2 < p1;
# p2++) *SIS_AT(p2) = at_b(p2 + 1);`, which the pass turned into memmove
# and which then failed to link. The flag keeps hand-written loops as
# loops.
#
# IT DOES NOT COVER STRUCT ASSIGNMENT AND NO FLAG DOES, which was tested
# rather than assumed: a 1KB `g_dst = g_src` compiled -ffreestanding for
# m68k emits a memcpy relocation at -Os and at -O2, with
# -fno-tree-loop-distribute-patterns, with -fno-builtin, and with
# -fno-builtin-memcpy - all four spellings, same result. The front end
# lowers a block move too large to expand into a call and that is not
# optional; the standard lets a freestanding implementation require
# memcpy, memmove, memset and memcmp precisely so it can.
#
# SO THERE ARE TWO CURES, not three. Either do not copy structs, which
# is the rule here and which has earned itself twice - the four
# `struct sis_kill k = r->kill` copies hid the reversed clear/grant
# pair, and sis_recclr's mutable-pointer-it-never-writes-through made
# its caller copy a sub-context to launder const - or supply the four
# functions. tools/libcalls.py checks the OBJECTS for them, so the
# signal no longer costs a link failure to collect.
CFLAGS  = -m68010 -ffreestanding -Os -fno-tree-loop-distribute-patterns \
          -DSIS_NATIVE_MEMBUS -I$(BUILD) $(WARNFLAGS)
LDLIBS  = -lgcc

# Header dependencies, written by the compiler as a side effect of
# each compile and read back by the -include at the foot of this
# file. Without them a header edit leaves a stale object in a build
# that reports success: flipping SIS_BOARD_WIRED in src/board.h did
# not rebuild main.o, the sis_board_boot() call was silently absent
# from the image, and check-ourboot passed anyway, because a
# cartridge that does nothing still boots. See
# project-sisyphus-makefile-header-deps-w59b.
#
# -MMD skips system headers, which no rule here should rebuild on.
# -MP emits a phony target per header so deleting or renaming one
# leaves make able to run rather than wedged on a prerequisite no
# rule can supply - checked by hiding src/slots.h and running make.
#
# Its own variable rather than folded into CFLAGS: the host rules
# below need a different mechanism entirely.
DEPFLAGS = -MMD -MP

# ---- the memory map, generated from the one table that holds it.
# tools/memmap.py emits a header for the C, an absolute-symbol
# fragment for the linker scripts to INCLUDE, and real objects for
# host builds. An address is written once, in that script, instead of
# once per consumer - which is what went wrong the first time, when
# one cell arrived in two linker scripts and a comment.
MEMMAP_H = $(BUILD)/memmap.h
MEMMAP_RECMAP_H = $(BUILD)/recmap.h
MEMMAP_LD = $(BUILD)/memmap.ld
MEMMAP_ASSERT_LD = $(BUILD)/memmap_assert.ld
MEMMAP_FREE_LD = $(BUILD)/memmap_free.ld
MEMMAP_C = $(BUILD)/memmap.c
MEMMAP_CARTDIR = $(BUILD)/memmap_cartdir.inc
MEMMAP = $(MEMMAP_H) $(MEMMAP_RECMAP_H) $(MEMMAP_LD) \
         $(MEMMAP_ASSERT_LD) $(MEMMAP_FREE_LD) $(MEMMAP_C) \
         $(MEMMAP_CARTDIR)

# THE HEADERS ARE PREREQUISITES BECAUSE THE CHECKS READ THEM, not
# because any of the output above is copied out of them. memmap.py
# validates the map against the C it generates for: a struct excused
# from a row has to have a size asserted in some src/*.h, a cell
# promoted to a typed global has to name a declared type. Both of
# those inputs live in src/, so with tools/memmap.py as the only
# prerequisite the checks ran against whatever src/ looked like the
# last time the SCRIPT changed. Deleting a struct and leaving its
# excuse behind then built green until something unrelated touched
# memmap.py, which is exactly how sis_desc and sis_sight_entry
# survived a rewrite: the failure was waiting, not absent.
#
# THE PHOSPHOR SCRIPTS ARE PREREQUISITES FOR THE SAME REASON.
# check_rhai_names reads every one of them for AT.<name>, and
# check_converted_rhai reads them for an address our C now owns. Without
# them here both ran against whatever tests/phosphor/ held the last time
# a header or the script changed, so re-keying a differential onto a
# retired cell was checked only by accident.
#
# AND check_bios READS .c AND .S, not only the headers, to prove every
# BIOS address is documented where it is used. Listing only the headers
# left that one reading a stale src/: moving the last mention of a slot
# out of a .c went unreported until a header changed.
# A wildcard is cheap and the alternative is a check that runs on
# yesterday's tree.
#
# AND THE HOST TESTS, for the fourth instance of the same bug.
# check_carried_host_tests reads tests/*.c for a carried cell reached by
# address - three tests did it and none of them noticed - and
# check_at_budget counts the accessor calls in them. With only src/ here
# both ran against whatever tests/ held the last time a src/ file or the
# script changed, so an at_put32 added to a host test was checked when
# something unrelated happened to touch memmap.py. A budget whose whole
# claim is that a count cannot go up unnoticed could be raised in tests/
# without a word.
MEMMAP_CHECK_SRC = $(wildcard src/*.h) $(wildcard src/*.c) \
                   $(wildcard src/*.S) $(wildcard tests/*.h) \
                   $(wildcard tests/*.c) $(wildcard tests/phosphor/*.rhai)

$(MEMMAP) &: tools/memmap.py $(MEMMAP_CHECK_SRC) | $(BUILD)
	python3 tools/memmap.py --outdir $(BUILD)

memmap: $(MEMMAP)

HOST_CC = cc
# Sanitizers run on the host tests: UBSan catches signed
# overflow, oversized shifts, and misaligned access, which
# is where 68000-arithmetic reproductions go wrong; ASan
# catches the memory errors. -fno-sanitize-recover makes
# any finding fatal.
HOSTCFLAGS = -std=c99 $(WARNFLAGS) -fsanitize=undefined,address \
	-fno-sanitize-recover=all -Isrc -I$(BUILD)
# The oracle tools run trap-input records that divide by zero
# on purpose: the 68010 traps, the harness catches SIGFPE and
# excludes those records, and the port stays trap-faithful.
# UBSan would abort before SIGFPE fires, so these two build
# with ASan only; the same sources stay under UBSan in the
# unit tests above.
# -I$(BUILD) for the generated memmap.h, exactly as HOSTCFLAGS has it.
# Without it this target cannot build at all: src/slots.c src/spawn.c includes
# memmap.h, which is generated into build/ and exists nowhere else. The
# breakage was latent because nothing forced dump_oracle to rebuild
# after that include arrived, so `make check-oracle` and `make world`
# both failed the moment it did.
ORACLECFLAGS = -std=c99 $(WARNFLAGS) -fsanitize=address -Isrc -I$(BUILD)

# THIS FILE IS A PREREQUISITE TOO. Every flag and every command line
# lives here, so editing CFLAGS or a link line changes what the output
# should be while changing no source file - and without this, nothing
# rebuilds. That is not hypothetical: adding a link flag for a
# shim-removal experiment left a stale ROM3 image behind, and the stale
# image is what got measured. It has to be defined ABOVE the first rule
# that names it, since a prerequisite list expands when the rule is
# read.
#
# NOT the generated build/routines.mk, which an `include` puts in
# MAKEFILE_LIST too. That file holds the names of the substituted
# routines for the parallel check-sub and check-cycles, so it changes
# whenever tests/phosphor/routines.rhai does - and nothing in the
# cartridge depends on a test table. Left in, editing a warmup frame
# rebuilt the whole ROM3 image.
MAKEDEPS = $(filter-out $(ROUTINES_MK),$(MAKEFILE_LIST))

# A RENAMED .c IN A STALE .d IS FATAL AT PARSE TIME, and no recipe can
# repair it. The -include at the foot of this file reads every .d
# before make builds anything, so a dep file still naming src/spawn.c
# after that file became src/display_mob.c kills the run with "No rule
# to make target" and the only way out is deleting dep files by hand.
# That happened on the $18E6C rename and cost two gate runs.
#
# -MP IS THE USUAL GUARD AND DOES NOT COVER THIS. It emits a phony
# target per prerequisite so a vanished one is harmless, but GCC emits
# them only for prerequisites that are NOT main inputs, and hostlink
# passes every .c as a main input. So headers are covered and sources
# are not.
#
# THE MAKEFILE IS THE RIGHT TRIGGER, because the uncovered case is
# exactly the one it sees: a .c is renamed only by editing the lists
# below, while a renamed HEADER needs no edit here and is already
# covered by -MP and by the $(wildcard src/*.h) the map globs. So
# dropping the dep files whenever this file is newer than them lines up
# with the gap rather than overshooting it.
#
# DELETING DEP FILES CANNOT HIDE A DEPENDENCY, it can only cost a
# rebuild, so this errs in the safe direction. The stamp is touched
# only when the drop happens, so a no-op parse does no work.
DEPSTAMP = $(BUILD)/.depstamp
$(shell mkdir -p $(BUILD); \
	test -f $(DEPSTAMP) -a $(DEPSTAMP) -nt $(firstword $(MAKEFILE_LIST)) \
	|| { rm -f $(BUILD)/*.d $(BUILD)/*/*.d; touch $(DEPSTAMP); })

# WHAT A DEFAULT BUILD IS: the ROM3 window, which is where the work
# happens. The whole-program cartridge link is NOT built here any
# more; see the note above `world` for what it was and why it went,
# and project-sisyphus-d5wu for the size budget that blocks it.
#
# DECLARED, because make's own default is the FIRST target in the
# file and that is `memmap` four hundred lines up. A bare `make`
# brought one generated header up to date and said "is up to date",
# which reads exactly like a successful build of everything, while
# both docs described `make` as the cross build. Naming the goal
# here is what keeps that comment above from being aspirational.
.DEFAULT_GOAL := all

all: rom3

# The data tables that have a RECORD TYPE, emitted as C rather than cut
# out as bytes. tools/romdata.py follows each table in the staged image
# and writes typed arrays out, verifying every list by re-encoding it
# against the image it came from.
#
# A C array needs no address, so nothing here is placed by a linker
# script and no map cell survives it - which is the whole reason to
# prefer this form where a type exists.
#
# SPLIT BY WHOSE DATA IT IS. The transcribed tables are Atari's and go
# to atari-assets/, which may never be committed. The DERIVED ones are
# computed from a formula and only CHECKED against the cartridge, so
# they are ours and go to build/ with the rest of the generated output -
# putting them under atari-assets/ would claim a provenance they do not
# have.
ROMDATA_SRC = $(ATARI_ASSETS)/romdata_respawn.h \
              $(ATARI_ASSETS)/romdata_partoffs.h \
              $(ATARI_ASSETS)/romdata_tilepens.h \
	$(ATARI_ASSETS)/romdata_levels.h \
               $(ATARI_ASSETS)/romdata_lvlpal.h \
               $(ATARI_ASSETS)/romdata_palscatter.h \
               $(ATARI_ASSETS)/romdata_paltab.h \
               $(ATARI_ASSETS)/romdata_dsttab.h \
             $(ATARI_ASSETS)/romdata_rectab.h \
               $(ATARI_ASSETS)/romdata_framelists.h \
               $(ATARI_ASSETS)/romdata_drawparts.h \
               $(ATARI_ASSETS)/romdata_drawreqs.h \
               $(ATARI_ASSETS)/romdata_mobparts.h \
               $(ATARI_ASSETS)/romdata_frames.h \
               $(ATARI_ASSETS)/romdata_difftab.h \
               $(ATARI_ASSETS)/romdata_defscores.h \
               $(ATARI_ASSETS)/romdata_rlinkseed.h \
               $(ATARI_ASSETS)/romdata_border.h \
               $(ATARI_ASSETS)/romdata_tiletabs.h \
               $(ATARI_ASSETS)/romdata_lvl3.h \
               $(ATARI_ASSETS)/romdata_acthop.h \
               $(ATARI_ASSETS)/romdata_kind6.h \
              $(ATARI_ASSETS)/romdata_sightcol.h \
              $(ATARI_ASSETS)/romdata_sighttabs.h \
              $(ATARI_ASSETS)/romdata_cues.h \
              $(ATARI_ASSETS)/romdata_mark.h \
              $(ATARI_ASSETS)/romdata_extab.h \
              $(ATARI_ASSETS)/romdata_planes.h \
              $(ATARI_ASSETS)/romdata_pulse.h \
              $(ATARI_ASSETS)/romdata_tilt.h \
              $(ATARI_ASSETS)/romdata_height.h \
              $(ATARI_ASSETS)/romdata_maze.h \
              $(ATARI_ASSETS)/romdata_step.h \
              $(ATARI_ASSETS)/romdata_projcue.h \
              $(ATARI_ASSETS)/romdata_drag.h \
              $(ATARI_ASSETS)/romdata_actspawn.h \
              $(ATARI_ASSETS)/romdata_birds.h \
              $(ATARI_ASSETS)/romdata_scenepal.h \
              $(ATARI_ASSETS)/romdata_award.h \
              $(ATARI_ASSETS)/romdata_rlink.h \
              $(ATARI_ASSETS)/romdata_enemy.h \
              $(ATARI_ASSETS)/romdata_crossing.h \
              $(ATARI_ASSETS)/romdata_bump.h \
              $(ATARI_ASSETS)/romdata_titletiles.h \
             $(ATARI_ASSETS)/romdata_anim.h \
             $(ATARI_ASSETS)/romdata_acidseq.h \
              $(BUILD)/romdata_steps.h \
              $(BUILD)/romdata_sine.h \
              $(BUILD)/romdata_sqrttab.h \
              $(BUILD)/romdata_oritab.h \
              $(BUILD)/romdata_oribias.h \
              $(BUILD)/spans_romdata.json

# A GROUPED TARGET (`&:`), AND IT HAS TO BE. One run of the script
# writes BOTH of these, and an ordinary rule with two targets is two
# rules that each run the whole recipe: under -j16 make started two
# copies at once and they raced on the same files, which is visible in
# a build log as romdata.py reporting each file twice. `&:` tells make
# one recipe produces the whole group, so it runs once. Needs GNU Make
# 4.3 or newer, which this tree already requires elsewhere.
# AND tools/memmap.py, which romdata.py has imported from the start: the
# emitters take every cell's address and length from memmap.CELLS, and
# the record tables take their count and stride from memmap.RECORDS. The
# prerequisite was missing for as long as the import has existed, so a
# cell moved in the map left these headers alone. It bit when
# sis_idmap joined RECORD_TABLES_CARRIED: the declaration appeared in
# recmap.h, the definition did not, and the m68k link failed with an
# undefined reference to a table romdata.py --check reported as fine.
$(ROMDATA_SRC) &: tools/romdata.py tools/memmap.py \
		$(ATARI_ASSETS)/marble_program.bin \
		| $(BUILD)
	python3 tools/romdata.py

# src/romdata.c is the committed wrapper and #includes the generated
# file, so every object and host binary that compiles it needs the
# generator to have run. Declared once here rather than threaded
# through a dozen prerequisite lists.
# ORDER-ONLY, with the bar. The host rules link $^, so a normal
# prerequisite would hand the generated file to cc as a translation
# unit of its own - and it has no includes, because src/romdata.c
# supplies them, so it fails with an incomplete element type. The bar
# says "exist first" without joining the source list.
$(BUILD)/rom3/romdata.o: | $(ROMDATA_SRC)
$(BUILD)/test_%: | $(ROMDATA_SRC)

# The script content, on the same split and for the same reason: the
# LANGUAGE is ours and committed in src/scriptdata.h, the CONTENT is
# Atari's level data and goes to atari-assets/. One generator, one file,
# so no grouped target is needed here.
SCRIPTDATA_SRC = $(ATARI_ASSETS)/romdata_script.h

# TWO TARGETS NOW, so the group is needed after all: the same run writes
# the header and the manifest saying which of Atari's bytes it replaces.
$(SCRIPTDATA_SRC) $(BUILD)/spans_scriptgen.json &: tools/scriptgen.py \
		src/scriptdata.h \
		$(ATARI_ASSETS)/marble_program.bin | $(BUILD)
	python3 tools/scriptgen.py

# src/scriptdata.h is a prerequisite above, not just an include: the
# generated file is written AGAINST those shape macros, so changing a
# shape without regenerating leaves arguments bound to the wrong
# parameters. That is exactly the break check-scriptdata catches, and
# making it a prerequisite means the build fixes it instead.
$(BUILD)/rom3/scriptdata.o: | $(SCRIPTDATA_SRC)
$(BUILD)/test_%: | $(SCRIPTDATA_SRC)

# Each host binary compiles and links its sources in one command, so
# -MMD cannot do the job: given several inputs and a single -o, GCC
# writes one .d derived from the LAST source and the dependencies of
# every other source are silently dropped. -MM to stdout instead
# emits a rule per source, all retargeted at the binary with -MT, and
# make merges the prerequisite lines. Written via a temp file so a
# failed pass cannot leave a truncated .d for -include to trust.
#
# The sources come from $^, so each rule names them once instead of
# once as a prerequisite and once on the command line. Headers are no
# longer prerequisites by hand - the .d carries the real include
# graph, which the hand lists never did: test_vblank named three
# headers for twenty sources.
# EVERY host binary gets the generated host-side storage, appended here
# rather than listed in thirty rules: SIS_AT resolves to sis_host_image
# off the board, so any port source may now need it, and the cells need
# definitions wherever they are touched. Appended to the command rather
# than made a prerequisite because a pattern rule with no recipe CANCELS
# the rule in GNU make instead of adding to it - `check` carries the
# dependency so a stale file is still regenerated.
#
# $(MAKEDEPS) IS FILTERED OUT OF $^ BECAUSE IT IS A PREREQUISITE NOW.
# The host binaries gained a dependency on this Makefile, for the
# reason given where that rule sits, and $^ is every prerequisite: left
# in, the Makefile is handed to the compiler as an input and ld.bfd
# reports "Makefile:21: syntax error". An order-only `|` would keep it
# out of $^ but would not rebuild when the file changed, which is the
# whole point of the dependency, so the filter is the way to have both.
# WHAT EVERY HOST TEST READS AND NOT ONE OF THEM NAMED. hostlink
# compiles $(MEMMAP_C) into each binary and the sources include the
# generated headers, so an edit to tools/memmap.py or tools/romdata.py
# has to rebuild all of them. Before this was declared, none of the 38
# rules mentioned $(MEMMAP*) at all and the 20 that mentioned
# $(ROMDATA_SRC) had it order-only, which fires when a file is MISSING
# and never when it is present and stale. `check` listing $(MEMMAP_C)
# is not the same thing: it is a SIBLING of the run-% targets, so -j
# is free to compile a test while memmap.py is still writing.
#
# REAL PREREQUISITES, NOT ORDER-ONLY, for the reason given above
# hostlink. They are filtered out of the compiler's inputs there, the
# way $(MAKEDEPS) is: $(MEMMAP_C) is passed explicitly and would
# otherwise be compiled twice, and a .h handed to gcc as an input is
# built as a precompiled header rather than included.
HOSTGEN = $(MEMMAP_C) $(MEMMAP_H) $(MEMMAP_RECMAP_H) $(ROMDATA_SRC)

define hostlink
$(HOST_CC) $(HOSTCFLAGS) $(1) -o $@ \
	$(filter-out $(MAKEDEPS) $(HOSTGEN),$^) $(MEMMAP_C)
$(HOST_CC) $(HOSTCFLAGS) $(1) -MM -MP -MT $@ \
	$(filter-out $(MAKEDEPS) $(HOSTGEN),$^) \
	> $@.dtmp && mv -f $@.dtmp $@.d
endef

# Host-side parity tests for portable sources. Needs a host C
# compiler, which the dev shell provides. The frame and delay tests
# set the tick from a helper thread, hence -pthread.
# Each test is its own run-% target so `make -j` can build and run
# them concurrently instead of serializing the recipe.
# ONE, and it came back with its routine. The rest were retired with
# the ports they exercised, because they tested the transcription: a
# fixture staged a byte image at addresses it
# chose, which is how four slot records at $100 came to assert about
# sis_olist and a tile pair at $604 guarded a marker nothing overwrote.
# See sections 10 to 13 of docs/cleanup-intent.md.
#
# A rewritten routine brings a test back with it, written against
# variables rather than an image, and covering what its board oracle row
# cannot reach rather than repeating what it can.
TESTS = test_acid test_actor test_anim test_spawnpoint test_attract test_enemy test_birds test_hud \
	test_marble test_setup test_heightfield test_orient test_proximity \
        test_region test_tilt test_credits test_sight test_sndcue test_rng test_score test_drive \
        test_mini test_script test_palette test_rlink test_bump \
        test_display_mob test_input test_countdown test_tsearch test_trackball \
        test_strip test_gamestate test_playerstate test_boot test_proxwalk \
        test_round test_selftest

# THE ONE RULE THE 38 BELOW USED TO BE, each of which hand-listed its
# own prerequisites. That is how all 38 came to omit $(MEMMAP*) and how
# 19 of them came to carry $(ROMDATA_SRC) order-only: a shared
# prerequisite could be added 38 times or forgotten 38 times, and it
# was forgotten. Now there is one place to add one.
#
# .SECONDEXPANSION is what lets the stem choose the variable. The
# prerequisite list is expanded a second time, after $* is known, so
# $(BUILD)/test_acid reads test_acid_SRCS. Without it $* is still empty
# when the list is first read and every test links nothing but its own
# tests/test_%.c.
#
# THE STEM IS `acid` AND NOT `test_acid`, because the % stands only for
# what follows test_ in the pattern. $$($$*_SRCS) therefore asks for
# acid_SRCS, finds nothing, and drops the sources silently: the compile
# line still runs and the binary still links, because build/memmap.c
# satisfies enough of it. Written out the long way for that reason.
.SECONDEXPANSION:
$(BUILD)/test_%: tests/test_%.c $$(test_$$*_SRCS) $(HOSTGEN) | $(BUILD)
	$(call hostlink)

check: $(MEMMAP_C) $(addprefix run-,$(TESTS))
ifeq ($(strip $(TESTS)),)
	@echo "check: NO HOST TESTS TO RUN, so this is not a pass. They were"
	@echo "check: retired with the ports they exercised. A rewritten"
	@echo "check: routine brings one back, written against"
	@echo "check: variables rather than a staged byte image."
endif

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

# CAPPED, BECAUSE AN UNCAPPED HANG IS INVISIBLE. Every host test
# finishes in milliseconds, so the cap is three orders of magnitude of
# headroom and can only fire on a test that has stopped making
# progress. On 2026-12-26 two copies of test_tsearch span at 99% for
# three days before anyone noticed: `make check` had no timeout, so a
# test that never returns looks exactly like a build that is still
# going, and the two stolen cores slowed every gate run after it.
# timeout exits 124, which fails the target, which is the point.
TEST_TIMEOUT ?= 60

run-%: $(BUILD)/%
	timeout $(TEST_TIMEOUT) $(BUILD)/$*

# THREE FILES, where this rule used to name twenty-four. That is the
# closure collapsing: the routine's callees are Atari's now, reached
# through romcall.h and stubbed by the test, so almost nothing else has
# to be linked in. The old list was every port the old sis_setup could
# reach transitively, which is why one test took the whole tree.
#
# EVERY HOST BINARY DEPENDS ON THIS FILE, which the rom3 objects have
# always done and these never did: $(MAKEDEPS) is on the rules at
# $(BUILD)/rom3/%.o and on $(ROM3_ELF), and was on none of the rules
# below. So editing a source list here relinked nothing, and the stale
# .d from the previous list survived to be read on the next parse.
# A prerequisite-only rule rather than a word added to each line: make
# merges prerequisites across explicit rules for one target as long as
# only one of them carries the recipe, so this reaches every name in
# TESTS, including the ones that come back later.
$(addprefix $(BUILD)/,$(TESTS)): $(MAKEDEPS)

# romdata.c is the third, and it is DATA rather than a callee: $25B40
# seeds the wind rose from two transcribed tables, so the generated
# arrays have to exist and be linked before this runs.
# src/orient.c IS A REAL CALLEE HERE, not a stub: $259B4 calls $1C014 per
# slot and that routine is ours now, so the composition runs and group A
# asserts the four descriptors it leaves behind.
test_setup_SRCS = src/setup.c src/shadow.c src/display_mob.c src/screenpos.c src/orient.c src/romdata.c

test_heightfield_SRCS = src/heightfield.c src/romdata.c

# NO src/setup.c HERE, AND test_setup LINKS NO proximity.c EITHER. The two
# meet at one call, $262B2 asking the scan about a candidate point, and
# each side is checked without running the other: test_setup stands in a
# sis_prox that counts and answers on demand, which is the only way to see
# that the walk probes the terminator first, and this file runs the real
# scan over the real record arrays. Linking both would make group P's
# probe counts depend on where the marbles happen to be.
test_proximity_SRCS = src/proximity.c

# src/romdata.c FOR THE CUE TABLE AND sis_respawntab BOTH, which is what
# lets group F compare them: the two are generated by separate emitters,
# so a case asserting that one reads the other's bytes is comparing two
# independent transcriptions rather than one constant with itself.
# src/scriptdata.c for the two script pointers the walk plants.
# src/romdata.c for sis_bump_push: the push table the port indexes and
# group B walks entry by entry come from the generated header rather than
# being retyped here, so a retranscription moves both at once.
test_bump_SRCS = src/bump.c src/romdata.c

test_credits_SRCS = src/credits.c src/bios.c src/romdata.c src/scriptdata.c src/textdesc.c

test_boot_SRCS = src/boot.c src/bios.c src/romdata.c src/scriptdata.c src/textdesc.c

test_round_SRCS = src/round.c src/romdata.c src/textdesc.c

test_gamestate_SRCS = src/gamestate.c src/romdata.c src/scriptdata.c src/textdesc.c

test_playerstate_SRCS = src/playerstate.c src/romdata.c src/scriptdata.c

test_tilt_SRCS = src/tilt.c src/romdata.c src/scriptdata.c

test_region_SRCS = src/region.c src/romdata.c src/scriptdata.c

# src/romdata.c for sis_birdspawn and sis_birdsound, which the port walks
# and the groups index with the same expressions: the five candidates and
# their sounds come from the generated table rather than being retyped.
test_birds_SRCS = src/birds.c src/romdata.c

# Both of $175C8's callees are stubbed here: $25BAE is substituted, so
# the port calls sis_rspawn directly, and linking setup.c would drag in
# the whole respawn chain to watch one sub-op go past.
test_hud_SRCS = src/hud.c

# src/scriptdata.c SUPPLIES sis_script_goal, the entry proxwalk.c
# plants at the goal. It is generated data, not a dependency of the
# routine's logic.
# romdata.c FOR THE CARRIED FRAME LISTS: scriptdata.c's stream now
# names them, so the two link together.
test_proxwalk_SRCS = src/proxwalk.c src/scriptdata.c src/romdata.c

# WITH src/romdata.c, for the four sequences $1D242 plants: our own
# .rodata carries them, so SIS_OFF of each is what the arm stores.
test_acid_SRCS = src/acid.c src/romdata.c $(ROMDATA_SRC)

test_selftest_SRCS = src/selftest.c src/slapstic.c src/sysctl.c

test_enemy_SRCS = src/enemy.c src/romdata.c

# $158AC stays a stub here: it is the frontier call this routine exists
# to make, so the group counts and orders the cues rather than queueing
# them.
test_sndcue_SRCS = src/sndcue.c

# romdata.c is linked for sis_lvlslice and sis_lvltab: $26B2A reads
# the real tables now, so the test exercises the real scatter.
test_palette_SRCS = src/palette.c src/romdata.c

# THE TABLES ARE THE REAL ONES, which is the whole reason this group
# exists beside the board row: romdata.c is linked, so the remap, the
# opcode run and the selector are the cartridge's own.
test_rlink_SRCS = src/rlink.c src/romdata.c src/romdata.c

# THE RANDOM IS A LEAF and its host group can therefore be exhaustive
# about the one thing a window cannot show: the sequence. Nothing is
# stubbed here, so a group may assert a run of values and not just a
# bound.
test_rng_SRCS = src/rng.c

# THE SCORE ADD IS A LEAF TOO, and its groups are about the shift: the
# game only ever hands it an index of 0 or 1, so the arms above 7 are
# reachable from a host and nowhere else. src/romdata.c comes with it
# for the award tables $285B0 indexes.
test_score_SRCS = src/score.c src/romdata.c src/textdesc.c

# THE SQUASH TAKES THE SCORE PAIR WITH IT, because both of its payouts
# are ours now: stubbing sis_award and sis_score_add would leave the
# groups asserting against the stubs, where linking them means a case
# can read the score and the clock the squash actually paid.
# src/romdata.c comes with them for the award tables.
test_mini_SRCS = src/mini.c src/score.c src/romdata.c src/textdesc.c

# THE DRIVE RECORD'S START AND STOP needs the motion object list with
# it: sub-op 1's last act is a remove, and a stub for it would leave the
# group asserting against the stub rather than against the list.
# src/romdata.c comes with it for sis_projcue, which $13334's flavor 3
# arm indexes.
# src/scriptdata.c for sis_script_levels and sis_script_subtabs: the
# level spawn lists and the four sub-tables the roll draws from, which
# drive.c indexes as the arrays tools/scriptgen.py generates.
test_drive_SRCS = src/drive.c src/display_mob.c src/romdata.c src/scriptdata.c

# THE LIST RESET LINKS $1B12A WITH IT, because the box is the witness
# that says the slot was freed before it was boxed: stubbing it would
# leave the order unobservable, which is the one thing about $28CA6 no
# board gate can see. src/romdata.c comes with the file for the arms of
# $1B12A this suite does not enter.
test_display_mob_SRCS = src/display_mob.c src/romdata.c

# THE STRIP PAINTER reaches the group block and the level record by
# address, so the test owns the host image. src/sysctl.c comes with it
# for the bank request its tail makes; sis_terrain_build's own callees
# are stubbed in the file, being nothing to do with one strip.
test_strip_SRCS = src/display_tiles.c src/sysctl.c src/romdata.c src/scriptdata.c

# THE SWITCH FOLD LINKS NOTHING ELSE: $2893C reads one board port and
# three bytes of work RAM, and src/input.c carries the host side of the
# port itself, so there is no leaf to stage and no table to read.
# src/slapstic.c comes with src/sysctl.c: $2BC5C calls $2FF40, and both
# are ports now, so the real sis_bank_write_at links rather than a stub.
test_input_SRCS = src/input.c src/sysctl.c src/slapstic.c

# THE COUNTDOWN takes its record as an argument and reads no cell of its
# own, so this links the port alone: no recmap and no membus.
test_countdown_SRCS = src/countdown.c

# THE TABLE SEARCH reads its two bounds from sis_tsearch_bounds, which
# the map declares and build/memmap.c defines, so the test points them
# at a table of its own.
test_tsearch_SRCS = src/tsearch.c src/romdata.c

# THE TRACKBALL reaches sis_slots and sis_nslots, which the map defines,
# and answers its four ports from sis_ball_in on this side.
test_trackball_SRCS = src/trackball.c

# THE SCRIPT INTERPRETER needs the cue table and nothing else. Its two
# walks reach sis_slots, which is a variable; the registration and the
# kill it forwards to are stubbed, each having its own groups in the file
# that holds it, and what this suite is about is which arm reaches which.
test_script_SRCS = src/script.c src/romdata.c

test_marble_SRCS = src/marble.c

test_anim_SRCS = src/anim.c src/romdata.c

# AND romdata.c, for $25E7C's $1EEF8 curve.
test_actor_SRCS = src/actor.c src/romdata.c $(ROMDATA_SRC)

test_spawnpoint_SRCS = src/spawnpoint.c

# NOTHING BUT THE PORT. $18CD2's three callees are all the ROM's, so the
# test stubs $13A98, $26CFA and $18E6C and reads the bounds each was
# handed: what this routine decides is which bound, which arm and which
# order, and a stub is how a group can see that.
# src/romdata.c for sis_scenepal, the color sets $26CFA paints from.
test_attract_SRCS = src/attract.c src/romdata.c

# src/romdata.c for sis_sightrow, which the prologue picks a step pattern
# out of. The $264AA half here calls nothing, so nothing else links.
test_sight_SRCS = src/sight.c src/romdata.c

# src/romdata.c for sis_sqrttab, which the port indexes and the vectors
# read directly: the three entries orient.c and romdata.py cite by value
# are checked against the generated array rather than retyped.
test_orient_SRCS = src/orient.c src/romdata.c

# The Marble Love differential oracle WAS HERE AND IS GONE. It replayed
# pinned inputs through a port and diffed against golden outputs from a
# reference that has itself been dropped, and three of its four legs ran
# Atari's own routine against vectors taken from the same ROM, which
# could never fail for a port reason because no port was on the path.
# The board oracles do this job properly: check-effects plants the call
# from the ROM's own snapshot and compares every write below the stack
# floor against the genuine routine.

# check-oracle IS GONE, not stubbed. A target that prints and passes is
# a target somebody will keep putting in a gate list, and this one is
# never coming back: see the note where its rules were.

# Phosphor RHAI checks: drive the real ROM set headless and
# assert on memory, failing on any nonzero script exit.
# Needs phosphor-script plus a ROM dir passed as MAME_ROMS;
# both are user-supplied, with no host paths baked in.
# Each check is its own check-phosphor-% target so `make -j` can
# run them concurrently instead of serializing the recipe.
PHOSPHOR_SCRIPT ?= phosphor-script
MAME_ROMS ?=

# SAY WHAT IS MISSING. MAME_ROMS defaults to empty, and every consumer
# used to pass it through unchecked, so forgetting it reached the tool
# as a bare `--mame-roms` and came back as "argument --mame-roms:
# expected one argument" - accurate, and no help at all in working out
# that a variable was unset or what to set it to.
#
# Used by the recipes that hand the value to tools/cartrom.py. The
# phosphor targets take it as a positional and fail with their own
# message, so they are left alone rather than given a second one.
define need_roms
@test -n "$(MAME_ROMS)" || { \
	echo "This target reads a real ROM set and needs a directory:" >&2; \
	echo "    make $(MAKECMDGOALS) MAME_ROMS=<romdir>" >&2; \
	exit 1; }
endef

PHOSPHOR_CHECKS = boot_600f level_vectors sight_1800f diff_prox \
	diff_caba diff_scroll diff_collide_leaves diff_cd00 diff_bc88 \
	s2n_attract s2n_coined s2n_movement diff_15bd0 boot_ram boot_mod \
	diff_29cce diff_1881c diff_175c8 diff_25e7c diff_25df6 diff_121b8 \
	diff_1bb08 diff_1bbaa diff_17934 diff_132e0 diff_13068 \
	diff_150d0 diff_19e42 diff_19a40 diff_19baa diff_bab2 diff_160f6 \
	diff_10456 diff_11ac2 diff_121a6 diff_12174 diff_18fd0 diff_1a9cc diff_28580 diff_28c7e diff_11ad8 diff_26e14 diff_12d6e diff_12d46 diff_12fd0 diff_26b10 diff_26b2a diff_28f28 diff_1a668 diff_1a41e diff_190ee diff_13a98 diff_12f44 diff_12dfa diff_199d6 diff_1599a diff_15a12 diff_14bce diff_14c46 diff_172c2 diff_1778e diff_1d242 diff_1d1ec diff_12dae diff_193d8 diff_159d8 diff_18ffa diff_17346 diff_144e4 diff_1bb50 diff_182ba diff_1cc62 diff_158f6 diff_18cd2 \
	diff_bios_3874 diff_28f62 diff_28e3c diff_286b0 diff_286ee \
	diff_28624 diff_bios_3784 diff_283c2 diff_16e8e diff_16f6c diff_1a7a8 \
	diff_12886 diff_13334 diff_1344c diff_14c0c diff_15884 diff_158ac diff_15c46 diff_15fe6 diff_1605c diff_160ae diff_160d4 diff_1730c diff_18f46 diff_19460 diff_194ba diff_19976 diff_1a80a diff_1b12a diff_1b5a6 diff_1b5b4 diff_1b5c2 diff_1bb28 diff_1d06a diff_253bc diff_26b66 diff_285b0 \
	diff_15d10 diff_14dec diff_15670 diff_15148 diff_14966 diff_1493c \
	diff_1912c diff_189e2 diff_18972 diff_1725a diff_17230 \
	diff_1844a diff_1286e diff_1a236 diff_28232 \
	diff_25b40 diff_28fde diff_28e00 diff_13ade diff_13d38 \
	diff_1c61e diff_180be diff_1ace0 diff_1815a diff_17f66 \
	diff_176d2 diff_177f8 diff_2ff28 diff_2bc5c diff_28468 \
	diff_1010a \
	diff_1281c diff_1a286 diff_117b2 diff_118d2 diff_251de diff_2822e \
	diff_264aa \
	diff_18a88 diff_13ee6 diff_16a20 diff_11b18 \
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
	diff_boot_entry diff_100e0 diff_10146 \
	diff_26bee diff_288f8 \
	diff_26d4e diff_26b88 diff_1ac18 diff_18dca diff_28d02 \
	diff_28a96 diff_bios_472a diff_28972 diff_28788 \
	diff_10116 diff_1abd4 diff_1aa38 diff_1ad54 diff_1a444 \
	diff_16ec6 diff_4790 diff_11428 diff_2a24 diff_11654 \
	diff_11452 diff_12186 diff_10fce diff_1101e diff_40d8 diff_1464a \
	diff_28ca6 diff_2893c diff_28c38 diff_1a8d2 \
	diff_28db8 diff_1cd00 diff_1216a diff_158cc \
	diff_11ff8 diff_1bc88 diff_253ec

check-phosphor: $(addprefix check-phosphor-,$(PHOSPHOR_CHECKS))

# THE CHIPS ARE WHAT EXECUTE, so this needs both sets built and not only
# the ELF. load_elf gives a script the SYMBOLS; the code the emulated
# 68010 fetches comes from the romset, so a run after `make
# build/rom3.elf` executes the PREVIOUS image. That failure is silent in
# both directions: a stale pass is indistinguishable from a real one, and
# a stale fail sends you reading code that is not running. It cost a
# whole session's teeth testing - eleven deliberate breaks reported
# "not caught" against code that was never in the machine, and the one
# that finally gave it away was an arm rewritten to store $1234 that
# changed neither the output nor the cycle count.
#
# Running one of these by hand is the same hazard with nothing to catch
# it, which is what `make probe` below is for.
# THE PREREQUISITES BELOW MUST NOT BE EMPTY, and nothing but this says
# so. A pattern rule expands its prerequisites where it is READ, so a
# $(ROMSET_*) that is still unset here leaves the rule with none and
# every row runs against whatever chips are on disk. That failed open:
# make printed "Must remake target" and ran the script, so a row passed
# while the image was stale.
#
# NAME THE EDIT: move the two definitions back down beside their build
# rules, as they were, and this stops the build at parse time where the
# old arrangement stayed quiet and scored 0 of 14 teeth as green.
ifneq ($(words $(ROMSET_STOCK) $(ROMSET_MOD)),2)
$(error check-phosphor-% is being read with empty romset prerequisites: \
set ROMSET_STOCK and ROMSET_MOD before this line, because a pattern rule \
expands its prerequisites when it is read)
endif

check-phosphor-%: $(ROMSET_STOCK) $(ROMSET_MOD)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/$*.rhai --machine marblemadness $(MAME_ROMS)

# ONE SCRATCH SCRIPT, WITH THE CHIPS CURRENT: make probe SCRIPT=path.rhai
#
# There was no make path for this at all, so ad-hoc work went straight to
# `phosphor-script run` and got whatever was last built. A scratch script
# is exactly where it matters most, because that is where a teeth test
# and a diagnosis live before either is trusted enough to become a row.
.PHONY: probe
probe: $(ROMSET_STOCK) $(ROMSET_MOD)
	@test -n "$(SCRIPT)" || { echo "probe: give SCRIPT=<path to .rhai>"; exit 2; }
	$(PHOSPHOR_SCRIPT) run $(SCRIPT) --machine marblemadness $(MAME_ROMS) \
		$(if $(ONLY),--define only=$(ONLY))

# ---- the ROM3 window: our routines, where the genuine ROM can call
# them. See rom3.ld and src/rom3.c. These objects are built with
# -ffunction-sections so that --gc-sections can keep one routine's
# closure and discard the rest of its translation unit.
#
# The output size is therefore a measurement, not a budget: it reports
# what a substituted routine actually depends on.
# Whole translation units, trimmed by --gc-sections to the closure of
# the shims: adding a file here costs only what the shims reach in it.
# EMPTY OF ROUTINES ON PURPOSE. The 111 substituted routines and the
# rom3.c shims that were their entries were retired, so this image
# carries none of them and the patched romset is Atari's own code.
# That is a VALID configuration and the baseline the rewrite starts
# from: the game runs entirely on the ROM, and a routine coming back
# moves the substituted count off zero with its own oracle row.
#
# A returning routine adds itself here along with its shim.
ROM3_SRCS = src/rom3.c src/tile.c src/upload.c src/roll.c src/framescroll.c src/attractseq.c src/drivetab.c src/mathops.c src/setup.c src/acid.c src/actor.c src/anim.c src/attract.c src/enemy.c src/birds.c src/hud.c \
	src/marble.c \
	src/sight.c src/shadow.c src/display_mob.c src/display_list.c \
	src/screenpos.c src/orient.c src/heightfield.c src/romdata.c \
	src/bios.c src/scriptdata.c src/proximity.c src/region.c src/spawnpoint.c \
	src/sndcue.c src/rng.c src/pace.c src/score.c src/drive.c \
	src/mini.c src/script.c src/palette.c src/rlink.c src/sequence.c src/speed.c \
	src/bump.c src/input.c src/countdown.c src/tsearch.c src/trackball.c \
	src/tilt.c src/credits.c src/gamestate.c \
	src/playerstate.c \
	src/scroll.c src/coinage.c src/display_tiles.c src/display_alpha.c src/text.c src/textdesc.c \
	src/blank.c src/boot.c src/sysctl.c src/slapstic.c src/proxwalk.c src/initials.c src/round.c src/roundover.c \
	src/diag.c \
	src/selftest.c \
	src/gameover.c
# src/biosabi.S comes with it: bios.c's staged services call
# bios_perform on m68k, and a blit nobody performs draws nothing.
# --gc-sections keeps only what the shims reach, as above.
# src/rom3asm.S comes with it too, and for a sharper reason: $13A98's
# shim has to merge the caller's own D0 high word into its answer, which
# no C signature can express. The file says what the board oracle found.
#
# src/slapswitch.S is the third, and it is GENERATED rather than
# written: `disasm slapstic-encode` proves each of $2FF40's four
# selectors on the emulator's own core with every bus cycle fed to the
# chip, instruction fetches included, because the chip decodes the
# addresses our code is FETCHED FROM. Its NOP runs keep those prefetches
# off the alternate-address matchers, so the block only holds at the org
# it was proven at and rom3.ld asserts it lands there. Change
# SLAPSWITCH_ORG and regenerate together; the link insists on it.
#
# ONLY ROM3 STILL NEEDS IT. The cartridge dropped its copy on 2027-01-01
# for Atari's own thirty bytes at $2FF40, which ROM3 cannot do:
# tools/substitute.py writes a six-byte entry JMP over $2FF40 itself and
# ROM3's code lives in the $48000 socket, so there is nowhere in its
# window to put a routine whose first chip transition is a prefetch of
# its own penultimate instruction. See the note on sis_bank_write_at in
# src/slapstic.c. When ROM3 retires, this file retires with it.
SLAPSWITCH_ORG = 0x49800
ROM3_OBJS = $(patsubst src/%.c,$(BUILD)/rom3/%.o,$(ROM3_SRCS)) \
            $(BUILD)/rom3/biosabi.o $(BUILD)/rom3/rom3asm.o \
            $(BUILD)/rom3/slapswitch.o

.PHONY: slapswitch-regen
# Regenerate the selectors at SLAPSWITCH_ORG. Deliberately NOT wired
# into the build: the bytes are checked in so an ordinary build needs no
# disassembler, and regenerating is an act with a proof attached.
slapswitch-regen:
	disasm slapstic-encode --chip 103 \
		--switch sel0=0:alt:select --switch sel1=1:alt:select \
		--switch sel2=2:alt:select --switch sel3=3:alt:select \
		--org $(SLAPSWITCH_ORG) --out-source src/slapswitch.S.new \
		--out-code $(BUILD)/slapswitch.bin
	@echo "wrote src/slapswitch.S.new; rename selN_alt_select to"
	@echo "sis_slap_selN and set sis_slapswitch_org to $(SLAPSWITCH_ORG)"

ROM3_ELF = $(BUILD)/rom3.elf
ROM3_BIN = $(BUILD)/rom3.bin

$(BUILD)/rom3:
	mkdir -p $@

# -DSIS_ROM3 defines src/membus.h's SIS_PLACE away, so the cartridge's
# placement groups do not survive into this build. A named section is
# indivisible by -ffunction-sections, so without this one routine in
# .text.setup drags the whole group and everything it references into
# the window - which is what stopped $12D6E being substituted.
$(BUILD)/rom3/%.o: src/%.c $(MEMMAP_H) $(MAKEDEPS) | $(BUILD)/rom3
	$(CC) $(CFLAGS) -DSIS_ROM3 -ffunction-sections -fdata-sections \
		$(DEPFLAGS) -c $< -o $@

$(BUILD)/rom3/%.o: src/%.S $(MEMMAP_H) $(MEMMAP_CARTDIR) $(MAKEDEPS) \
		| $(BUILD)/rom3
	$(CC) $(CFLAGS) -DSIS_ROM3 -ffunction-sections -fdata-sections \
		$(DEPFLAGS) -c $< -o $@

$(ROM3_ELF): $(ROM3_OBJS) rom3.ld $(MEMMAP_LD) $(MAKEDEPS)
	$(CC) $(CFLAGS) -T rom3.ld -nostdlib -nostartfiles -Wl,--gc-sections \
		-o $@ $(ROM3_OBJS) -lgcc -Wl,-Map,$(BUILD)/rom3.map

$(ROM3_BIN): $(ROM3_ELF)
	$(OBJCOPY) -O binary $< $@

# The shim count is this branch's progress: one shim is one routine
# the GENUINE game calls instead of its own. The closure beside it is
# what --gc-sections had to keep to make that work, so the two
# together say how much of the port one substitution actually proves.
rom3: $(ROM3_BIN)
	@m68k-none-elf-size $(ROM3_ELF)

# THE IMAGE'S HASH IS A TARGET, so it cannot be read off a failed build.
# Hashing build/rom3.bin by hand is a trap: when a PREREQUISITE fails to
# compile, this binary's recipe never runs, nothing is half-written, and
# the file on disk is the last SUCCESSFUL build's - complete, current
# looking and wrong. .DELETE_ON_ERROR cannot help, because make only
# deletes a target whose own recipe died. Asking make for the hash makes
# the build a prerequisite of the answer: a broken tree prints nothing
# and exits nonzero. Proving a refactor byte-identical (AGENTS.md, and
# the only thing that lets the emulator gates be skipped) is what this is
# for, so it must not be the step that reports a stale success.
.PHONY: rom3-sha
rom3-sha: $(ROM3_BIN)
	@sak hash sha256 $<

# `make rom3-same SHA=<sha256>` for the other half of that proof: it
# fails loudly rather than leaving the comparison to an eye.
.PHONY: rom3-same
rom3-same: $(ROM3_BIN)
	@test -n "$(SHA)" || { echo "rom3-same: pass SHA=<sha256 of the reference image>"; exit 2; }
	@got=`sak hash sha256 $< | awk '{print $$1}'`; \
	if [ "$$got" = "$(SHA)" ]; then \
		echo "rom3-same: IDENTICAL $$got"; \
	else \
		echo "rom3-same: DIFFERS"; echo "  built    $$got"; echo "  expected $(SHA)"; \
		exit 1; \
	fi
	@printf 'rom3: %s substituted, %s in the closure\n' \
		"$$(m68k-none-elf-nm $(ROM3_ELF) | grep -c ' [Tt] rom3_[0-9a-f][0-9a-f]*$$')" \
		"$$(m68k-none-elf-nm $(ROM3_ELF) | grep -c ' [Tt] sis_')"
	@m68k-none-elf-nm -n $(ROM3_ELF) | grep ' [Tt] rom3_[0-9a-f][0-9a-f]*$$' \
		| sed 's/^/  substituted: /'

# There was a romset-sub here - our cartridge plus the four ROM3 chips
# - to prove that stuffing sockets the game never reads perturbs
# nothing. It did: identical boot, handoff 245, vblank 246, 604
# frames, 714 interrupts, 0 faults. romset-stock below carries the
# same proof against the genuine cartridge and is the one the
# comparison needs, so the extra set was retired rather than kept as a
# third thing to rebuild.

# ---- substitution: the genuine cartridge, calling one of our
# routines. REDIRECT names the ROM routine and the ROM3 address of the
# shim standing in for it; `make rom3` prints the shim addresses and
# nm on build/rom3.elf lists them.
#
# Two sets are built from the SAME pipeline so that anything the
# pipeline does shows up as agreement rather than hiding: the control
# carries the genuine cartridge untouched, byte for byte against
# $10000-$2FFFF of the staged image, and the other differs from it
# only at the substituted routines' entry JMPs and the call operands
# redirected into the ROM3 window, plus the checksum fixups that
# absorb them.
CART_STOCK = $(ATARI_ASSETS)/marble_stock.bin
CART_MOD = $(ATARI_ASSETS)/marble_mod.bin
# ROMSET_STOCK and ROMSET_MOD are set near the top of this file, with a
# note on why their position is not a style choice. Do not move them
# back here beside their build rules: check-phosphor-% is read first and
# would silently lose its prerequisites again.

$(CART_STOCK): tools/substitute.py $(ATARI_ASSETS)/marble_program.bin $(MAKEDEPS)
	python3 tools/substitute.py --image $(ATARI_ASSETS)/marble_program.bin \
		--out $@

# WHICH ROUTINES ARE SUBSTITUTED, derived from the ELF rather than
# written down. A shim's address is a linker output - it depends on how
# many shims there are and how big each one is - and the shim's NAME
# carries the ROM address it stands in for, so `nm` yields both halves
# of every redirect: 0003001a T rom3_1a9cc becomes 1A9CC=3001A.
#
# This replaced a hand-kept list, and the bug it fixes is one the list
# actually had: the list was a make VARIABLE, so changing it changed no
# file and the patched cartridge did not rebuild. A derived FILE is a
# real prerequisite, so adding a shim now invalidates the image by
# construction. Adding a routine is a shim in src/rom3.c and nothing
# else.
REDIRECTS_TXT = $(BUILD)/redirects.txt

$(REDIRECTS_TXT): $(ROM3_ELF) $(MAKEDEPS)
	@$(NM) $< \
		| sed -n 's/^0*\([0-9a-f][0-9a-f]*\) [Tt] rom3_\([0-9a-f][0-9a-f]*\)$$/\2=\1/p' \
		| tr 'a-f' 'A-F' > $@
# An EMPTY file is legitimate now: with no shims in the image there are
# no redirects, and the patched romset is Atari's own code. So the old
# `test -s` guard would fail the baseline for being the baseline.
#
# Deleting it outright would leave nothing, so it is replaced by the
# check it was really standing in for. NAME THE EDIT THAT MAKES THIS
# FAIL: change the symbol spelling, the section, or nm's output format
# so the sed above stops matching, and the symbol count and the line
# count diverge. `test -s` could not see that while even one shim
# survived; this sees it at any count, including zero.
	@n=`$(NM) $< | grep -c ' [Tt] rom3_[0-9a-f]*$$' || true`; \
	 m=`wc -l < $@`; \
	 test "$$n" -eq "$$m" || { \
	   echo "$< has $$n rom3_<addr> shims but $@ has $$m redirects" >&2; \
	   exit 1; }

# tools/rom_functions.txt is read by every entry patch, to bound the JMP
# against the next routine. It decides whether a redirect is allowed at
# all, so it belongs here with the tool itself.
$(CART_MOD): tools/substitute.py tools/rom_functions.txt \
             $(ATARI_ASSETS)/marble_program.bin \
             $(REDIRECTS_TXT) $(MAKEDEPS)
	python3 tools/substitute.py --image $(ATARI_ASSETS)/marble_program.bin \
		--out $@ --redirects-from $(REDIRECTS_TXT)

$(ROMSET_STOCK): $(CART_STOCK) $(ROM3_BIN) tools/cartrom.py tools/roms.py \
                 $(MAKEDEPS)
	$(need_roms)
	mkdir -p $(BUILD)/romset-stock
	python3 tools/cartrom.py --mame-roms $(MAME_ROMS) --out $@ \
		--program $(CART_STOCK) --rom3 $(ROM3_BIN)

$(ROMSET_MOD): $(CART_MOD) $(ROM3_BIN) tools/cartrom.py tools/roms.py \
               $(MAKEDEPS)
	$(need_roms)
	mkdir -p $(BUILD)/romset-mod
	python3 tools/cartrom.py --mame-roms $(MAME_ROMS) --out $@ \
		--program $(CART_MOD) --rom3 $(ROM3_BIN)

# ---- the whole-program cartridge ----
#
# OUR OWN 128KB IMAGE, with no Atari code in it: all 222 cartridge
# routines as C, both data runs, and the title logo. It is the thing
# this project is for, and it was absent from the Makefile entirely
# for long enough that sys1.ld, src/cartdata.S and tools/extents.py
# had no rule referencing them at all.
#
# WHY IT CAME BACK: the note above `world` says the link went because
# "an unrelated routine growing" broke it, and that is a fair account
# of a build with no room. There is room now - the holes were simply
# never balanced. B2's catch-all held 58196 bytes against its 32766
# while A1, A2 and B1 sat with 28302 free between them; dealing the
# five biggest objects into the other three holes fits the image with
# about 1950 bytes spare, spread so no hole carries less than 430.
#
# THAT MARGIN IS THE THING TO WATCH. A routine growing past its hole
# now fails with "will not fit in region", and the fix is to move an
# object between the groups in sys1.ld, not to cut the data.
# The extents the cartridge data sections are cut from, plus the two
# generated faces of them: the assembler src/cartdata.S includes and
# the linker fragment sys1.ld includes. Gitignored, so a fresh clone
# regenerates them from the staged image.
#
# WHICH RUNS EXIST IS DERIVED, so the .bin names are not knowable from
# here. These two are, and they are regenerated together with every
# .bin, which is why the grouped target names them and nothing depends
# on a run file by name.
EXTENT_ASM = $(ATARI_ASSETS)/extents.S
EXTENT_LD = $(BUILD)/extents.ld
EXTENT_SRC = $(EXTENT_ASM) $(EXTENT_LD)

# SRC IS A REAL PREREQUISITE AND NOT BELT AND BRACES. The derivation
# asks which SIS_*_ADDR macros src/ still spells, so adding a read of a
# carried table has to re-cut the extent: without that the link would
# happily keep a hole where the new read points, and nothing would say
# so until the game followed it. tools/extents.py refuses that case,
# but only when it runs.
# THE SPAN MANIFESTS ARE PREREQUISITES, not an afterthought: extents.py
# drops a generator's bytes only if it can read the generator's claim,
# and on a clean tree make is free to carve before either generator has
# run. That ordering would quietly ship 5785 bytes twice and nothing
# would fail, because the image would still be correct.
$(EXTENT_ASM) $(EXTENT_LD) &: tools/extents.py tools/memmap.py \
		$(ATARI_ASSETS)/marble_program.bin \
		$(BUILD)/spans_romdata.json $(BUILD)/spans_scriptgen.json \
		$(wildcard src/*.c) $(wildcard src/*.h) $(MAKEDEPS) | $(BUILD)
	python3 tools/extents.py

GAME_ELF = $(BUILD)/game.elf
GAME_BIN = $(BUILD)/game.bin

# rom3.c is the ROM3 harness entry and has no place in our own
# cartridge; everything else in src/ belongs in it.
CART_SRCS = $(filter-out src/rom3.c,$(wildcard src/*.c))
CART_OBJS = $(patsubst src/%.c,$(BUILD)/cart/%.o,$(CART_SRCS)) \
            $(BUILD)/cart/crt0.o \
            $(BUILD)/cart/cartdata.o \
            $(BUILD)/cart/biosabi.o

$(BUILD)/cart:
	mkdir -p $@

# No -DSIS_ROM3 and no -ffunction-sections, which is the difference
# from the ROM3 objects beside these. SIS_PLACE's groups have to
# SURVIVE here - they are what sys1.ld places by name - and
# --gc-sections measured 866 bytes WORSE than not sectioning at all,
# because nothing in a whole-program image is unreachable and
# per-function alignment is pure cost.
#
# -fdata-sections IS DIFFERENT AND IS FREE. Without it romdata.o hands
# the linker 16718 bytes of .rodata as ONE input section, which no hole
# in the image can take; with it the same arrays arrive as 100, and
# tools/cartpack.py can place them in the holes the data extent frees.
# Measured on romdata.c: 16713 bytes against 16718, five bytes SMALLER,
# because an array that was being padded to the next alignment inside
# one section no longer is. --gc-sections is still off, so nothing is
# dropped: this only changes how the bytes are grouped.
$(BUILD)/cart/%.o: src/%.c $(MEMMAP_H) $(MEMMAP_RECMAP_H) $(ROMDATA_SRC) \
		$(MAKEDEPS) | $(BUILD)/cart
	$(CC) $(CFLAGS) -DSIS_CART -fdata-sections $(DEPFLAGS) -c $< -o $@

# cartdata.S .incbin's and .includes the extent files, so it depends
# on the extractor having run.
$(BUILD)/cart/%.o: src/%.S $(MEMMAP_H) $(MEMMAP_CARTDIR) $(EXTENT_SRC) \
		$(MAKEDEPS) | $(BUILD)/cart
	$(CC) $(CFLAGS) -DSIS_CART $(DEPFLAGS) -c $< -o $@

# WHICH ARRAY GOES IN WHICH HOLE, computed from the objects. It reads
# their section sizes, so it runs after them and before the link; it
# also reads sys1.ld, for the text each code hole is already holding.
CARTFILL_LD = $(BUILD)/cartfill.ld

$(CARTFILL_LD): tools/cartpack.py tools/extents.py sys1.ld $(CART_OBJS) \
		$(MAKEDEPS) | $(BUILD)
	python3 tools/cartpack.py --out $@

$(GAME_ELF): $(CART_OBJS) sys1.ld $(MEMMAP_LD) $(MEMMAP_ASSERT_LD) \
		$(MEMMAP_FREE_LD) $(EXTENT_LD) $(CARTFILL_LD) $(MAKEDEPS)
	$(CC) $(CFLAGS) -T sys1.ld -nostdlib -nostartfiles \
		-o $@ $(CART_OBJS) -lgcc -Wl,-Map,$(BUILD)/game.map

# AND THE BIOS CHECKSUM, which nothing ran until now. The BIOS walks the
# directory at sis_cartdir and sums each 32KB pass; tools/checksum.py
# solves the two fixup bytes per pass so both accumulators end in $FF.
# Every game.bin built before this carried those bytes as the zeroes
# objcopy left, so the self-test failed on a cartridge that was
# otherwise correct - which is why it has to run HERE, on the image
# itself, rather than in whatever packs a romset out of it.
#
# IT REFUSES AN IMAGE THAT IS NOT FRESH, by design: a fixup byte that
# does not read zero means it would be overwriting something, so
# patching twice fails instead of compounding.
$(GAME_BIN): $(GAME_ELF)
	$(OBJCOPY) -O binary $< $@
	python3 tools/checksum.py $@

.PHONY: game
game: $(GAME_BIN)
	@m68k-none-elf-size $(GAME_ELF)
	@python3 tools/holes.py $(BUILD)/game.map
	@python3 tools/extents.py --verify $(GAME_BIN)

# A PLAYABLE SET OF OUR OWN CARTRIDGE. No --rom3: the eight program
# chips are ours and the 17/18 sockets stay empty, which is the whole
# point of this one as against romset-mod.
ROMSET_GAME = $(BUILD)/romset/marble.zip

.PHONY: romset
romset: $(ROMSET_GAME)

$(ROMSET_GAME): $(GAME_BIN) tools/cartrom.py tools/roms.py $(MAKEDEPS)
	$(need_roms)
	mkdir -p $(BUILD)/romset
	python3 tools/cartrom.py --mame-roms $(MAME_ROMS) --out $@ \
		--program $(GAME_BIN)

# IS THE CHIP BEING DRIVEN THE WAY ATARI DRIVES IT? Nothing else asks.
# Every other check watches what the program COMPUTES, and the slapstic
# is driven by ADDRESSES, instruction fetches included: a build can walk
# the chip through the wrong states and still compute right answers,
# because the bank it leaves pending gets committed by whoever touches
# the window next.
#
# THIS CHECK EXISTS BECAUSE TWO BREAKS GOT PAST A GREEN GATE. The
# frame-327 fault relinked the fragments to an unproven org and committed
# selects Atari leaves pending, 41 bank changes against 27. The $28040
# org kept stock's bank sequence EXACTLY and still put an ordinary
# routine on a matcher-aliasing address. tools/slapcensus.py has both
# stories and the reasoning for keying on `addr` rather than `pc`.
#
# BOTH LEGS ARE TRACED, so the answer key cannot go stale and does not
# come from our own copy. That is two slapstic-trace runs, about a minute
# each, which is why this is its own target rather than part of
# check-phosphor.
.PHONY: check-slapstic
check-slapstic: $(ROMSET_GAME) $(ROMSET_STOCK) tools/slapcensus.py
	$(need_roms)
	python3 tools/slapcensus.py --stock $(ROMSET_STOCK) \
		--ours $(ROMSET_GAME) --out $(BUILD)/slapcensus

# DOES THE CARTRIDGE FILL WHAT OUR OWN C FILLS ELSEWHERE? No other check
# asks, and that is not an oversight that costs nothing: check-phosphor's
# pattern rule takes ROMSET_STOCK and ROMSET_MOD as its prerequisites, so
# build/romset is loaded by exactly one script in the whole set,
# ab_ram.rhai, which diffs against STOCK behind a percentage floor and
# calls a cell we never fill a worklist rather than a fault.
#
# This runs the cartridge beside romset-stock and fails on any byte the
# real machine filled that ours left zero. STOCK AND NOT ROMSET_MOD, even
# though mod runs the same C and lands within two frames: mod exists only
# while the ROM3 sockets do, and a gate that retires with them is a gate
# that stops asking. The verdict is blank-versus-filled rather than
# equality, which is what lets Atari's own timing stand in for ours.
#
# It is its own target rather than a PHOSPHOR_CHECKS row because it needs
# ROMSET_GAME, and that pattern rule cannot ask for it.
.PHONY: check-cartdata
check-cartdata: $(ROMSET_GAME) $(ROMSET_STOCK) tests/phosphor/cart_data.rhai
	$(PHOSPHOR_SCRIPT) run tests/phosphor/cart_data.rhai

# WHAT ONE NAME OR ADDRESS ALREADY IS, from every registry at once.
# SEVEN PLACES ANSWER "is this recovered?" - CELLS, ROMDATA,
# PORTED_ROMDATA, CONVERTED, NO_ROW, romdata.py's address constants and
# the externs in src/ - and none answers it alone. Reading six of the
# seven is how a session re-derives data that is already carried, which
# on 2026-12-31 cost an hour and a half and a reverted commit. Ask this
# before concluding that a byte range is a gap.
#
#     make whatis WHAT='0x1E0D6 sis_crossing'
#
# 0x AND NOT $, because make reads $1 as a variable and the
# shell eats what survives; the tool itself takes either, so
# python3 tools/whatis.py '$$1E0D6' works when typed directly.
#
# No gate runs it: it checks nothing and decides nothing. It is the
# index, and the checks it reads from are the law.
.PHONY: whatis
whatis:
	@python3 tools/whatis.py $(WHAT)

# WHICH ROM CELLS ARE STILL AN ADDRESS and not a C declaration, with
# every site that reads each one. The worklist for recovering the
# declarations Atari wrote. Depends on game.elf because the byte check
# compares against our own .rodata: without it a table converted under
# another name reads as unconverted, and the tool says so rather than
# quietly reporting the wrong total.
.PHONY: romcells
romcells: $(GAME_ELF)
	@python3 tools/romcells.py

# EVERY DESCRIPTOR WE DECLARE, AGAINST ATARI'S BYTES. src/textdesc.h's
# asserts hold the twelve-byte layout; nothing else holds the content,
# because our descriptor lands at our own address and a byte compare
# with $22852 would only ever report the pointers as different. This
# follows the pointers instead and compares the strings.
#
# It runs on rom3.elf, which has the tables and is what `all` builds.
# A table the linker dropped for want of a reference is reported, not
# skipped, or the check would pass while covering almost nothing.
.PHONY: check-desc
check-desc: $(BUILD)/rom3.elf
	@python3 tools/romcells.py --desc --elf $(BUILD)/rom3.elf

# THE INVARIANT, MECHANICALLY. Every byte ends up in C or in a blob we
# link, and nothing references Atari's ROMs. Writing that down did not
# hold it: src/level.h declared a 202-byte table, rom3.ld assigned the
# symbol Atari's address, and the whole thing read out of the cartridge
# for as long as it existed, past every check here. This asks the linked
# image for a SIZE, and reads rom3.ld for assignments into Atari's space.
#
# NAME THE EDIT THAT MAKES THIS FAIL: put `sis_tile_pens = 0x2BE18` back
# in rom3.ld, or drop romdata_tilepens.h's array and restore the bare
# extern.
.PHONY: check-invariants
check-invariants: $(BUILD)/rom3.elf
	@python3 tools/romcells.py --invariants --elf $(BUILD)/rom3.elf

# WHETHER ANY OF ATARI'S BYTES ARE IN THE IMAGE TWICE. A generator that
# turns a ROM table into C is the only thing that knows which bytes its
# array stands for, and tools/extents.py drops those bytes only when the
# generator says so in build/spans_*.json. A span nobody claims stays in
# the cartridge beside the C that replaced it, and the image is correct
# either way, so nothing else would notice: this is what notices.
#
# NOT PART OF THE IMAGE BUILD, deliberately. It reads the lines the
# generators print under --check, which is too weak to carve by and
# strong enough to spot a span the manifests missed.
.PHONY: check-spans
check-spans:
	@python3 tools/extents.py --check-spans

# THE WORKING TREE ITSELF. A file sync runs over this checkout and is
# staying, so a tracked file can be rewritten from another machine at
# any moment. A revert looks exactly like an edit to `git status`, and
# staging one commits stale work as new; treeguard separates them by
# asking whether the content is something an ancestor commit already
# held. Run it before staging.
.PHONY: check-tree
check-tree:
	@python3 tools/treeguard.py reverts

# THE WHOLE GATE, WITH THE TREE PINNED EITHER SIDE. The suites read the
# working tree and not the index, so a rewrite part way through leaves a
# green result describing a tree that is no longer here. The snapshot
# and the verify are what make the result mean something, and they have
# to bracket the run, which is why this recurses rather than listing the
# suites as prerequisites.
GATE_TARGETS = all check check-snapshot check-effects check-grid \
               check-desc check-invariants check-scriptdata check-spans \
               audit analyze lint-c \
               lint-python check-phosphor check-sub check-cycles \
               check-cycles-planted check-slapstic check-cartdata check-tree

.PHONY: gate
gate:
	@python3 tools/treeguard.py snapshot $(BUILD)/gate.tree
	$(MAKE) $(GATE_TARGETS)
	@python3 tools/treeguard.py verify $(BUILD)/gate.tree




# THE PLAYABLE IMAGE IS PART OF A BUILD, not a gate input picked up on
# the way to a check. `all` stopped at the ROM3 window, so an edit
# rebuilt rom3.bin and left build/romset-mod/marble.zip alone, and the
# emulator went on running the PREVIOUS image. Nothing else covered it
# either: check-effects builds romset-stock, because it plants calls
# into Atari's unpatched program, and check-sub and check-cycles were
# the targets that rebuilt romset-mod.
#
# That gap is not a stale file in a side directory. It is the thing a
# bug report is written against, and it reports as a code defect: a
# steelie frozen at its spawn point, invisible once the course scrolled
# past it, from an image whose board_158cc still had `shell` NULL
# hours after the source wired it. Both the C and the three effects
# rows were already right.
#
# Only when a ROM set is on hand, since these recipes need one; `make
# all` without MAME_ROMS keeps working and builds the window alone.
ifneq ($(MAME_ROMS),)
all: $(ROMSET_MOD) $(ROMSET_STOCK)
endif

# Names for the two sets, since both are things to RUN and not only
# gate inputs. romset-mod is the playable one: Atari's program with
# the call sites redirected into the ROM3 window, so it runs our
# code. romset-stock is the same chips around Atari's UNPATCHED
# program, where both entries are present and neither has displaced
# the other, which is what the snapshot-call oracle plants into.
# Both need MAME_ROMS, like every target that reads a real set.
romset-mod: $(ROMSET_MOD)

romset-stock: $(ROMSET_STOCK)

# ONE ROUTINE WHILE DEVELOPING IT, the whole table as the gate.
#
#   make check-sub ONLY=1A80A MAME_ROMS=...
#
# Both comparisons open two machines per routine and run each to its own
# warmup, so their cost grows with every substitution: the whole table
# is about two minutes served end to end, or 33 seconds under `-j16`,
# against ten seconds for one routine. That difference is the
# edit-and-check loop, and a loop nobody will wait for is a loop nobody
# runs - so ONLY stays, even now that `-j` has taken most of the sting
# out of the full gate.
#
# ONLY empty means every routine, so the gate cannot be narrowed by
# forgetting the flag - the failure mode is checking everything, never
# nothing.
ONLY ?=

# ONE PROCESS PER ROUTINE, so `make -j` can run them at once. Each
# routine opens its own two machines and warms each to its own frame,
# and nothing is shared between routines, so the table was always
# twenty-three independent jobs run end to end in one process. On
# sixteen cores that is the difference between two and a half minutes
# and about twenty seconds.
#
# `--define only=` is the mechanism, and it carries a hazard the serial
# form had too: a name that matches no row skips every row and exits 0,
# so `ONLY=typo` reported "0 routines" and passed. The names now come
# from the table through tools/routine_names.py and the summary fails
# on any routine that did not report, which closes that.
#
# The logs are per routine under $(BUILD) and are kept: the summary
# prints the table, and anything it leaves out - the cycle gates'
# per-call arrays, a phosphor backtrace - is in the log for that one
# routine rather than scrolled past in a combined stream.
ROUTINES_MK = $(BUILD)/routines.mk

# Written through a PID-scratch name and renamed, for the reason
# run_routine's own does: a second make reading this file while the
# first truncates it would see no routine names at all.
$(ROUTINES_MK): tests/phosphor/routines.rhai tools/routine_names.py | $(BUILD)
	@python3 tools/routine_names.py tests/phosphor/routines.rhai > $@.$$$$.tmp \
		&& mv $@.$$$$.tmp $@

-include $(ROUTINES_MK)

# The effect oracle keeps its OWN table, because it is a different list:
# four of the rows ab_sub retired are here and most of ab_sub's are not,
# and each row carries a measured warmup that its ab_sub row cannot
# supply. Same extractor, different variable.
ORACLES_MK = $(BUILD)/oracles.mk

$(ORACLES_MK): tests/phosphor/oracle_effects.rhai tools/routine_names.py | $(BUILD)
	@python3 tools/routine_names.py tests/phosphor/oracle_effects.rhai \
		--var ORACLE_NAMES > $@.$$$$.tmp && mv $@.$$$$.tmp $@

-include $(ORACLES_MK)

# ONLY names one routine; otherwise the whole table. Upper-cased so
# `ONLY=1a80a` finds the same log the table's `1A80A` names.
SUB_SEL = $(if $(ONLY),$(shell echo $(ONLY) | tr a-z A-Z),$(ROUTINE_NAMES))
SUB_LOGS = $(patsubst %,$(BUILD)/sub/%.log,$(SUB_SEL))
CYCLE_LOGS = $(patsubst %,$(BUILD)/cycles/%.log,$(SUB_SEL))
EFFECT_SEL = $(if $(ONLY),$(shell echo $(ONLY) | tr a-z A-Z),$(ORACLE_NAMES))
EFFECT_LOGS = $(patsubst %,$(BUILD)/effects/%.log,$(EFFECT_SEL))

# The script's own output goes to the log and is shown only when the
# routine fails, because twenty-three interleaved progress streams are
# unreadable. Written to a scratch name until it succeeds, so an
# interrupted run cannot leave a log the summary would read as a
# result, then renamed - the rename being atomic is what makes a
# half-written log impossible.
#
# THE SCRATCH NAME CARRIES THE SHELL'S PID, because two of these gates
# can be in flight at once: one in a terminal and one under an agent,
# or simply two terminals. With a fixed `.part` the second invocation
# renamed the file out from under the first and that routine failed for
# no reason of its own - observed on $26B66, which passed alone every
# time afterwards. These runs only READ the romsets, so concurrent
# invocations are legitimate and nothing here may assume it is alone.
define run_routine
@mkdir -p $(dir $@)
@echo "  $(notdir $(basename $@)) ($(1))"
@part=$@.$$$$.part; \
 $(PHOSPHOR_SCRIPT) run tests/phosphor/$(1).rhai \
	--machine marblemadness $(MAME_ROMS) \
	--define only=$(notdir $(basename $@)) > $$part 2>&1 \
	|| { echo "--- $(notdir $(basename $@)) FAILED ---"; \
	     cat $$part; rm -f $$part; exit 1; }; \
 mv $$part $@
endef

$(BUILD)/sub/%.log: tests/phosphor/ab_sub.rhai tests/phosphor/routines.rhai \
		$(ROM3_ELF) check-roms $(ROMSET_STOCK) $(ROMSET_MOD)
	$(call run_routine,ab_sub)

$(BUILD)/cycles/%.log: tests/phosphor/ab_cycles.rhai \
		tests/phosphor/routines.rhai \
		$(ROM3_ELF) check-roms $(ROMSET_STOCK) $(ROMSET_MOD)
	$(call run_routine,ab_cycles)

# ONLY THE STOCK SET: the oracle plants its call into the UNPATCHED
# image, where Atari's entry and our shim are both present and neither
# has displaced the other. ROMSET_MOD is deliberately not a dependency -
# needing it would make this gate wait on the substitution it does not
# use.
$(BUILD)/effects/%.log: tests/phosphor/oracle_effects.rhai \
		$(ROM3_ELF) check-roms $(ROMSET_STOCK)
	$(call run_routine,oracle_effects)

# THE SNAPSHOT ORACLE'S OWN TESTS, which judge the harness rather than
# a port. check-sub pairs two machines by call index and cannot judge a
# routine whose entry state moves; the replacement runs ONE machine and
# rewinds, and these two files are what say it works before anything
# trusts it. Not in the default gate list while the design is still
# landing - phosphor-emulator/docs/designs/snapshot-call-oracle.md,
# stages 1 and 2.
check-snapshot: check-roms $(ROMSET_STOCK)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/oracle_mech.rhai \
		--machine marblemadness $(MAME_ROMS)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/oracle_null.rhai \
		--machine marblemadness $(MAME_ROMS)

# DOES OUR ROUTINE LEAVE THE MACHINE AS ATARI'S DOES, from the same
# input? The call is planted from the ROM's own snapshot, so both runs
# see identical state by construction - which is what gives four of the
# six drift-retired rows a board oracle again - and EVERY write below
# the stack floor is compared, where an ab_sub row compares only the
# regions it declared.
#
# ONE PROCESS PER ROUTINE, like check-sub and for the same reason: each
# row boots its own machine and warms to its own frame, so serially the
# table is a minute and in parallel it is seconds. A probe itself costs
# about 62ms; the warmups are the cost.
#
# IT NEEDS ROMSET_STOCK REBUILT rather than just the ELF - the chips are
# what execute, which is how a teeth test comes back falsely green.
check-effects: $(EFFECT_LOGS)
	@python3 tools/ab_summary.py --kind effects --expect "$(EFFECT_SEL)" \
		$(EFFECT_LOGS)

# Is the port correct, judged by the real game? Throws on any call
# whose arguments, memory reads or answer differ.
check-sub: $(SUB_LOGS)
	@python3 tools/ab_summary.py --kind sub --expect "$(SUB_SEL)" $(SUB_LOGS)

# What the same substitutions COST, against the ROM they replace. The
# three size and cost measurements answer different questions and all
# three are needed:
#
#   sizediff      bytes, whole port. Grep by SYMBOL - sis_qpush, not
#                 sis_26b66 - and a `split?` flag means the number is
#                 wrong, because a routine's static helpers are not in
#                 its symbol's extent.
#   rom3          the true closure of what is substituted: the routine
#                 AND everything it reaches, which is what sizediff
#                 cannot see.
#   check-cycles  cycles, which bytes do not predict on this CPU.
#
# Report-only: a ratio is information, not a gate. It shares its
# routine table with check-sub, so a routine added for correctness is
# measured for cost with no second edit.
check-cycles: $(CYCLE_LOGS)
	@python3 tools/ab_summary.py --kind cycles --expect "$(SUB_SEL)" \
		$(CYCLE_LOGS)

# The cost of a routine check-cycles CANNOT REACH. A routine gated on
# the level word runs in neither attract nor the diagnostic menu, and
# driving two machines from the all-levels recording puts them on
# different levels - so their costs are of different work, which is how
# $1912C first read 0.03x. This plants both calls from ONE snapshot of
# the stock set, which carries Atari's unpatched entry and the ROM3
# chips at once, so the gate resolves the same way for both.
#
# NOT report-only, unlike check-cycles: this one can FAIL, because a
# planted call that never reaches its sentinel or a routine whose
# snapshot is on the wrong level is a broken measurement rather than a
# slow one, and a broken measurement that prints a number is worse than
# none. The ratios themselves are still information, not a threshold.
.PHONY: check-cycles-planted
# ONLY NARROWS IT TO ONE ROW, which matters more here than it looks:
# this gate is a single process that replays the movie to each distinct
# warmup frame, so the whole table costs about 50 seconds whatever is
# being worked on. The script has read params.only since it was written;
# only this recipe never passed it, so `ONLY=1CABA` was accepted and
# silently ignored. The script fails on a name no row carries.
check-cycles-planted: $(ROM3_ELF) $(ROMSET_STOCK)
	phosphor-script run tests/phosphor/cycles_planted.rhai \
		--machine marblemadness $(MAME_ROMS) \
		$(if $(ONLY),--define only=$(ONLY))

# $1CABA's second instrument, and the only one that reads the code the
# BOARD runs. src/heightfield.c compiles to 68010 assembly under
# __m68k__, so test_heightfield checks the C specification rather than
# the port, and the $1CABA row in check-effects reaches only two of the
# five class arms. This pokes the query tile to reach all five and
# compares the whole of sis_heightgrid. See the file for which breaks
# each of the two catches and why neither subsumes the other.
#
# ROMSET_STOCK, NOT JUST THE ELF, for the reason check-effects says
# above: the chips are what execute.
.PHONY: check-grid
check-grid: $(ROM3_ELF) $(ROMSET_STOCK)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/oracle_grid.rhai \
		--machine marblemadness $(MAME_ROMS)

# The only gate that trusts a user-supplied ROM dir: verify the
# set matches the MAME driver before any gate builds on it. Phony
# so a swapped MAME_ROMS cannot hide behind an up-to-date romset/
# and skip verification.
#
# NO CARTRIDGE IMAGE. cartrom.py skips it under --check-only, so
# this gate needs no cartridge link: check-sub and check-cycles run
# against the ROM3 window.
.PHONY: check-roms
check-roms:
	$(need_roms)
	python3 tools/cartrom.py --mame-roms $(MAME_ROMS) --check-only

# Which work-RAM cells are named by more than one context, and under
# what names. src/board.c is the one place every board address is
# written down; nothing else checks that two contexts naming one cell
# agree about what lives there. Region names come from ab_ram.rhai so
# there is one work-RAM map in the tree. Report-only: sharing is often
# right, and this says where to look.
ramaudit:
	python3 tools/ramaudit.py

# The port-to-ROM name map on its own, with --gaps naming every
# cartridge entry no C function is attributed to. Report-only; --check
# fails when a doc tag disagrees with its own function name.
callmap:
	python3 tools/callmap.py --gaps

# Can a routine be substituted, and what has to be patched for it?
# tools/substitute.py rewrites direct JSR/JMP abs.l operands and
# nothing else, so a routine the ROM ALSO reaches through
# `movea.l #FUN,An` is only partially redirected: some calls land on our
# port, the rest on Atari's, and check-sub only ever sees the patched
# ones. Twelve routines are in that state, $158AC among them.
#
# Run it before writing a shim - it is the cheapest of the pre-flight
# checks and the only one that catches a comparison which is lying by
# omission. Report-only; takes addresses, --all or --unpatchable.
callsites:
	python3 tools/callsites.py

# WHICH ROUTINE TO SUBSTITUTE NEXT, which used to take longer than
# porting one. Static and instant on its own; MAME_ROMS=<romdir> also
# runs the emulator over every candidate at once to say which the game
# actually ENTERS - the question that decides a pick and the one
# nothing in the source answers.
#
# MAME_ROMS, not a CENSUS of its own: every other target that needs a
# ROM directory spells it MAME_ROMS, and one target asking for the same
# path under a different name is a thing to remember for no reason.
candidates: $(REDIRECTS_TXT)
	python3 tools/candidates.py $(if $(MAME_ROMS),--census $(MAME_ROMS)) \
		$(if $(LIMIT),--limit $(LIMIT))

# WHAT OUR SUBSTITUTED CODE STILL CALLS INTO THE ROM FOR, derived from
# the ROM's own call graph rather than read off src/romcall.h. That list
# is hand-written and drifts both ways, so `audit` runs the --check leg
# of this and fails on either disagreement.
#
# --callers is the question for when the frontier empties: with the
# substituted set closed under calls there is no "called out in our
# source" signal left, so the next pick comes from going UP the graph,
# ranked by how many boundaries a conversion closes against how many it
# opens. Reachability is NOT answered there; that is `candidates` and
# `census`.
.PHONY: frontier
frontier: $(REDIRECTS_TXT)
	python3 tools/frontier.py --callers $(if $(LIMIT),--limit $(LIMIT))

# WHAT A RECORDED SESSION REACHES THAT ATTRACT DOES NOT, and what
# nothing reaches at all. `candidates` answers the attract half because
# that is what gates a pick; this answers whether a routine attract
# misses is unreachable in the GAME or only in the demo.
#
# MOVIE=<path> picks the session and FRAMES=<n> bounds it - pass the
# movie's own span, which `disasm replay --movie M --no-verify <roms>`
# prints. BIOS=1 censuses the 119 motherboard routines instead of the
# 221 cartridge ones, ONLY=<addrs> re-checks a dark set, and
# SET=<romdir> replays on a build other than romset-stock, which a
# movie RECORDED on ours needs. Report-only.
# $(REDIRECTS_TXT) because movie_census.py calls romtools.substituted()
# unconditionally, and that is the authority on which routines are
# owned. A missing file exits loudly, so the exposure is a STALE one:
# edit a shim, run census before anything relinks, and it reports the
# previous image's substituted set as this one's. That is the failure
# romtools.substituted() already carries a docstring about, reached by
# staleness rather than by reading the wrong file.
census: $(REDIRECTS_TXT)
	python3 tools/movie_census.py --roms $(MAME_ROMS) \
		$(if $(MOVIE),--movie $(MOVIE)) $(if $(FRAMES),--frames $(FRAMES)) \
		$(if $(BIOS),--bios) $(if $(ONLY),--only $(ONLY)) \
		$(if $(SET),--set $(SET))

# WHEN EACH RECORD KIND IS LIVE over a recorded movie: every record of
# every typed array plus the 25 drive records, sampled every STEP
# frames, printed as liveness transitions against the level word. This
# is how a creature gets tied to an array - the hammers were four
# flavor $0C drive records going live together on one frame, and the
# level 5 creatures were nine mini records doing the same.
#
# MOVIE=<path> picks the session, FRAMES=<n> bounds it and MUST be the
# movie's own span, which `disasm replay --movie M --no-verify <roms>`
# prints; short and the tail reads as an empty playfield. STEP=<n>
# trades resolution for time (10 is about a minute over 13000 frames),
# and SET=<romdir> replays on a build other than romset-stock, which a
# movie RECORDED on ours needs. Report-only.
timeline:
	$(PHOSPHOR_SCRIPT) run tests/phosphor/timeline.rhai \
		--machine marblemadness $(MAME_ROMS) \
		--define spec=$(MOVIE):$(FRAMES):$(STEP):$(SET)

# THE `coverage` AND `wirecheck` TARGETS ARE GONE, 2026-12-31, and the
# reason is this file's own rule: a target that fails by design teaches
# a reader to ignore a failure. `make coverage` died on a traceback for
# a tests/oracle directory that no longer exists, and wirecheck audited
# src/board.c, src/board_rsp.c, src/boardsight.c and src/boardrespawn.c,
# all four of which were retired in 8afed6e. Context structs were
# what it checked for drift, and typed globals replaced them, so its
# subject is gone and not merely relocated.
#
# tools/coverage.py SURVIVED THE TARGET: `audit` runs it with
# --ports-only for the ONE ROUTINE, ONE PORT duplicate check, which
# gates, and tools/candidates.py imports it as a library.

# GCC static analyzer over the game sources with the
# cross compiler: path-sensitive null, uninitialized,
# and out-of-bounds checks on the target build itself.
# Slower than a normal build, so it runs on demand
# rather than on every build.
analyze: $(MEMMAP_H)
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

# The level editor: a host tool, its own cargo workspace, sharing
# nothing with the cartridge build. The flake already provides cargo
# and rustc for the Phosphor harnesses, so this needs no new
# toolchain. fmt and clippy are part of the gate rather than a
# separate leg, since there is no reason to let either drift.
check-editor:
	cd level-editor && cargo fmt --check
	cd level-editor && cargo clippy --all-targets -- -D warnings
	cd level-editor && cargo test

# Provenance audit: tripwires for the reimplementation policy
# stated in the README. Fails on pasted decompiler output in
# shipped sources and models, on tracked binaries outside the
# oracle allowlist, and on tracked files under reference/
# beyond the submodule pointer. Needs python3 and git on PATH.
# ONE ROUTINE, ONE PORT rides along here rather than in `coverage`,
# because coverage is report-only and is not a gate - and a routine
# ported twice is exactly the defect its numbers cannot show, since
# they count the routine once either way. --ports-only skips the
# report and never needs Ghidra.
# $(ROM3_ELF) because libcalls.py disassembles it: a compiler helper
# in a ROM3 routine is a software divide or multiply where the 68010
# has one instruction, and it is invisible in the C.
audit: $(ROM3_ELF) $(REDIRECTS_TXT)
	python3 tools/audit.py
	python3 tools/coverage.py --ports-only
	python3 tools/libcalls.py $(ROM3_ELF) --objects $(ROM3_OBJS)
	python3 tools/romargs.py --check
	python3 tools/frontier.py --check

# BYTE-EXACTNESS FOR THE SCRIPT STREAM, and the only check that sees
# what the compiler actually emitted rather than what the generator
# meant to write. Compiles src/scriptdata.c for the 68010, links the
# stream at $1D40C so its three internal pointers resolve to Atari's own
# values, and compares all 2740 bytes against the staged image.
#
# It is cheap and it does not need a ROM dir, so it belongs with audit
# rather than with the emulator gates. What it costs is a build of one
# translation unit.
#
# NAME THE EDIT THAT MAKES IT FAIL: swap two parameters in any shape
# macro in src/scriptdata.h. Doing that to SCR_SHAPE_SPAWN_PUB_WAIT
# moved 74 bytes and the comparison reported every one.
#
# -fdata-sections is required, not tidiness: without it sis_scripts is
# merged into .rodata behind the spawn tables and cannot be placed. See
# tools/scriptplace.ld.
.PHONY: check-scriptdata
check-scriptdata: $(SCRIPTDATA_SRC) | $(BUILD)
	$(CC) -c $(CFLAGS) -fdata-sections \
		src/scriptdata.c -o $(BUILD)/scriptdata-check.o
	$(CC) $(CFLAGS) -T tools/scriptplace.ld -nostdlib -nostartfiles \
		$$(python3 tools/scriptgen.py --carried-syms) \
		$(BUILD)/scriptdata-check.o -o $(BUILD)/scriptdata-check.elf
	$(OBJCOPY) -O binary --only-section=.scripts \
		$(BUILD)/scriptdata-check.elf $(BUILD)/scriptdata-check.bin
	python3 tools/scriptgen.py \
		--verify-binary $(BUILD)/scriptdata-check.bin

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
# fixed-address MMIO style, not on real bugs.
# bugprone-casting-through-void is excluded for a harder reason:
# IT CONTRADICTS GCC. A record struct holding anything wider than a
# byte has an alignment above 1, so casting SIS_AT's uint8_t * to it
# is -Wcast-align, which -Werror makes fatal; routing that cast
# through void * is how C states the alignment is known good, and
# this check rejects exactly that, advising reinterpret_cast, which
# C99 does not have. One of the two has to give, and the C++ one is
# the one that does not understand the language. The clang-tidy leg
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
#
# -U__m68k__ KEEPS IT ON THE PORTABLE ARM. cppcheck explores both arms
# of an #ifdef, and src/cpuops.h's SIS_REG expands on m68k to a GCC
# register variable - `register T x __asm__("a2")` - whose declaration
# syntax cppcheck 2.22 cannot parse. It reports syntaxError and gives
# up on the whole file, so src/tile.c went unchecked entirely rather
# than noisily. Pinning it to the arm the host builds is no loss: that
# arm is the specification (see the head of src/cpuops.h), the asm arms
# are optimizations of it, and cppcheck has nothing to say about inline
# asm in any case. __cppcheck__ is NOT predefined by this version -
# checked with an #error - so the guard has to live here.
lint-cppcheck: $(MEMMAP_H)
	$(CPPCHECK) -j $(TIDY_JOBS) \
		--enable=warning,style,performance,portability \
		--inline-suppr --error-exitcode=1 -U__m68k__ \
		--std=c99 -Isrc -I$(BUILD) -q src/*.c tests/*.c tests/oracle/*.c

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

# NAMED RATHER THAN FOUND ON PATH. flake.nix exports both as absolute
# store paths, so inside the dev shell these resolve to the pinned
# clang-tools and cppcheck no matter where the user's profile sits in
# PATH; outside it they fall back to whatever is installed, which is
# the only sensible answer there. The ?= is what lets the environment
# win, and the gateTools note in flake.nix says what went wrong when
# PATH alone decided this.
CLANG_TIDY ?= clang-tidy
CPPCHECK   ?= cppcheck

# LINT THE BOARD-ONLY SOURCES IN THE MODE THEY ARE BUILT IN. These two
# appear in no host link line: rom3.c is ROM3_SRCS only and board.c is
# the full-cartridge wiring, so both are compiled for the 68010 and
# never for a host. Linting them as a host gives them the host SIS_AT,
# `sis_host_image + a`, and then rejects every static wiring initializer
# holding a derived pointer as "initializer element is not a
# compile-time constant" - a diagnostic about a configuration that does
# not exist. On the cartridge SIS_AT is a cast of an integer constant,
# which is a perfectly good address constant.
#
# THE FIX WENT THE WRONG WAY ONCE: a pointer field in struct sis_plantrec
# was changed back to uint32_t to quiet this, trading a correct type for
# a linter's wrong idea of the target. The define is the fix.
#
# `-D__m68k__` AND NOT `--target=m68k-none-elf`, which is the switch
# membus.h actually tests and the only thing that needs to move. The
# target triple works too and is tidier in principle, but it sends clang
# looking for a 32-bit glibc it has no sysroot for and every file then
# dies in gnu/stubs.h. Defining a compiler-reserved macro is distasteful;
# it is scoped to two files and it says exactly what it means, which is
# "analyze the branch of our header that this file is built with".
TIDY_NATIVE_SRCS = src/rom3.c src/board.c
TIDY_NATIVE_STAMPS = \
	$(patsubst %.c,$(BUILD)/tidy/%.tidy,$(TIDY_NATIVE_SRCS))

# THE ANALYZER RUNS ON THREE FILES, NOT FIFTY-SEVEN, and the split is
# measured rather than guessed. clang-analyzer-* is a symbolic
# execution engine and it is ~99% of this gate's cost: src/slots.c src/spawn.c is
# 0.7s under the syntactic checks and 54.6s under the analyzer alone,
# and peak RSS goes 86MB to 184MB, which at -j$(TIDY_JOBS) is the
# difference between about 1.4GB and 2.9GB of transient memory.
#
# WHAT IT BOUGHT IS IN ONE PLACE. Of the four backlog issues this leg
# found, three (8qc, qqk, kxv) closed as explicitly behavior-neutral
# and came from the syntactic checks. Only m2j found real defects:
# FILE * leaks on early-exit paths and unchecked fclose/fwrite/fprintf
# returns. The only fopen in the tree is in tests/oracle, and `make
# analyze` globs src/*.c alone, with the CROSS compiler and
# -ffreestanding, so nothing but this leg ever looks at those tools.
# So the analyzer runs where it caught something and where no other
# gate reaches, and src/ keeps GCC's -fanalyzer through `make
# analyze`.
TIDY_ORACLE_STAMPS = $(patsubst %.c,$(BUILD)/tidy/%.tidy,$(wildcard tests/oracle/*.c))

# ONE EXCLUSION PER LINE AND NO BACKSLASHES. A continuation inside a
# make VARIABLE becomes a SPACE, so `performance-*,\` then
# `-bugprone-...` resolves to `performance-*, -bugprone-...`, and a
# check name with a leading space matches nothing: every exclusion
# below would silently stop excluding. The recipe spelled this list
# with continuations safely only because a recipe's backslash-newline
# reaches the shell, which joins the halves without one.
TIDY_CHECKS_SYNTACTIC := -*,bugprone-*,cert-*,performance-*
TIDY_CHECKS_SYNTACTIC := $(TIDY_CHECKS_SYNTACTIC),-bugprone-easily-swappable-parameters
TIDY_CHECKS_SYNTACTIC := $(TIDY_CHECKS_SYNTACTIC),-performance-no-int-to-ptr
TIDY_CHECKS_SYNTACTIC := $(TIDY_CHECKS_SYNTACTIC),-bugprone-casting-through-void

# FixedAddressDereference is an analyzer check, so it only needs
# excluding where the analyzer runs.
TIDY_CHECKS_FULL := $(TIDY_CHECKS_SYNTACTIC),clang-analyzer-*
TIDY_CHECKS_FULL := $(TIDY_CHECKS_FULL),-clang-analyzer-core.FixedAddressDereference

TIDY_CHECKS = $(TIDY_CHECKS_SYNTACTIC)
$(TIDY_ORACLE_STAMPS): TIDY_CHECKS = $(TIDY_CHECKS_FULL)

# See TIDY_NATIVE_SRCS above: the board-only files are analyzed down the
# branch their real build takes, so SIS_AT is the integer cast it is on
# the 68010 rather than an offset from a runtime base.
$(TIDY_NATIVE_STAMPS): TIDY_DEFS = -D__m68k__

# $(MEMMAP_H) is a prerequisite because the sources include it and it
# is generated: without this a parallel `make lint-c audit` can read
# the header while it is being written, which is what it did.
lint-tidy: $(MEMMAP_H)
	@$(MAKE) --no-print-directory -j$(TIDY_JOBS) $(TIDY_STAMPS)

$(BUILD)/tidy/%.tidy: %.c $(wildcard src/*.h) $(MEMMAP_H)
	@mkdir -p $(dir $@)
	@rm -f $@
	$(CLANG_TIDY) --warnings-as-errors="*" --checks="$(TIDY_CHECKS)" \
		$< -- -std=c99 -Isrc -I$(BUILD) $(TIDY_DEFS)
	@touch $@

# EVERY STAGED SOUND IS DELIVERED, which is an invariant no other gate
# can see. sis_snd_latch at $401C48 is OUR cell - Atari's $158AC hands
# the id to BIOS slot $23C in a register and writes no RAM - so there
# is nothing on the ROM side for ab_sub to pair with, and the byte sits
# above check-effects' $401B00 floor, outside every effects row. The
# only observable is one-sided: how many ids were staged against how
# many reached the trampoline.
#
# IT CAUGHT A REAL ONE. Delivery used to live in rom3_158ac, and a shim
# is reached only from the patched ROM entry - so the 126 places our
# own C raises sound staged a byte nobody read. Nine of the thirty-four
# sound-raising ROM routines are substituted, so deaths, bounces and
# collisions were silent while the menu and score sounds played. On the
# recording below that was 75 staged against 69 delivered.
#
# NOT IN THE DEFAULT GATE LIST, because it needs a recording that
# actually plays sound and the one here is a developer artefact rather
# than a checked-in fixture. Point MOVIE at any recording that reaches
# gameplay. Teeth-tested: removing the delivery reports 59 staged
# against 0 and exits non-zero.
MOVIE ?= /tmp/ps_sound_bug
SOUND_FRAMES ?= 1400

.PHONY: check-sound
check-sound: $(ROM3_ELF) check-roms $(ROMSET_MOD)
	$(PHOSPHOR_SCRIPT) run tests/phosphor/watch_latch.rhai \
		--machine marblemadness $(MAME_ROMS) \
		--define movie=$(MOVIE) --define frames=$(SOUND_FRAMES)

# A compilation database, so an EDITOR sees what the build sees.
#
# WITHOUT ONE, CLANGD CANNOT FIND memmap.h AND EVERY MAP NAME IS AN
# ERROR. src/memmap.h does not exist - tools/memmap.py generates
# build/memmap.h - and with no database clangd builds a fallback
# command whose working directory is the SOURCE FILE'S OWN, so the
# relative -Isrc -Ibuild it is handed resolve to src/src and src/build.
# Measured: clangd reported 'memmap.h' file not found plus one
# undeclared-identifier error per SIS_*_ADDR, 14 for
# alone, while clang-tidy with the same flags from the repo root
# reported nothing at all. The `directory` field below is what
# separates those two cases.
#
# THE FLAGS ARE THE ONES THE GATE USES, $(WARNFLAGS) and the same two
# include paths as the lint-tidy recipe above, so the editor cannot
# disagree with `make lint-c` about what compiles. The sanitizer flags
# are left out: they change codegen, not parsing.
#
# GENERATED, LIKE memmap.h, and into $(BUILD) for the same reason - it
# is derived, so it is gitignored. .clangd points at this directory.
COMPDB = $(BUILD)/compile_commands.json
COMPDB_SRCS = $(wildcard src/*.c) $(wildcard tests/*.c) \
	$(wildcard tests/oracle/*.c)
COMPDB_FLAGS = -std=c99 $(WARNFLAGS) -Isrc -I$(BUILD)

$(COMPDB): $(MAKEDEPS) $(COMPDB_SRCS)
	@mkdir -p $(dir $@)
	@printf '[\n' > $@
	@first=1; for f in $(COMPDB_SRCS); do \
		if [ $$first -eq 0 ]; then printf ',\n' >> $@; fi; \
		printf '  {"directory": "%s", "file": "%s", ' \
			"$(CURDIR)" "$$f" >> $@; \
		printf '"command": "%s -c %s -o /dev/null"}' \
			"$(HOST_CC) $(COMPDB_FLAGS)" "$$f" >> $@; \
		first=0; \
	done
	@printf '\n]\n' >> $@
	@echo "wrote $@ ($(words $(COMPDB_SRCS)) entries)"

.PHONY: compdb
compdb: $(MEMMAP_H) $(COMPDB)

# A symbols-only ELF naming every routine in the Atari ROM, derived
# from tools/rom_functions.txt. Load it with --elf and a trace of the
# REAL machine reads as names instead of bare PCs, the way --elf
# build/rom3.elf already does for ours. Needs no marble.zip and
# carries no Atari bytes.
romelf: $(BUILD)/marble.elf

$(BUILD)/marble.elf: tools/romelf.py tools/rom_functions.txt | $(BUILD)
	python3 tools/romelf.py --out $@

# PER-ROUTINE SIZE, ours against Atari's, and report-only: nothing
# depends on it and it asserts nothing. It came out with the cartridge
# build in f07d5be because it read build/game.elf, which is not built
# any more; it reads build/rom3.elf now.
#
# IT NEEDS THE REDIRECTS FILE AND NOT ONLY THE ELF. The ELF cannot say
# which ROM address a port stands in for, and the port's NAME no longer
# says either - sis_final_tally, not sis_18a88. redirects.txt is the map
# tools/substitute.py patches the image with, so pairing through it
# measures what actually ran. Without it the tool falls back to the old
# naming guess, which matched 7 of 209.
.PHONY: sizediff
sizediff: $(ROM3_ELF) $(REDIRECTS_TXT) $(ATARI_ASSETS)/marble_program.bin
	python3 tools/sizediff.py

# THE PROFILING FORM, and a different artifact on purpose. The ELF
# above names routines and carries NO ROM bytes, which is what makes it
# safe anywhere; it cannot answer "which function is this PC in",
# because its symbols are absolutes in an empty .text. This one embeds
# the local dump, links it at the Atari layout and sizes every symbol,
# so a sampled PC resolves.
#
# IT CARRIES ATARI BYTES. Like every other ROM-derived artifact it
# lands under build/, which is gitignored, and it is never committed or
# distributed. It is also not a prerequisite of anything: nothing in
# the gate set reads it, so a tree without atari-assets/ still builds.
romelf-code: $(BUILD)/marble-code.elf

$(BUILD)/marble-code.elf: tools/romelf.py tools/rom_functions.txt \
                          $(ATARI_ASSETS)/marble_program.bin | $(BUILD)
	python3 tools/romelf.py --with-code --out $@

$(BUILD):
	mkdir -p $(BUILD)

# The generated header dependencies, read last. wildcard rather than
# a computed list so a .d that does not exist yet - a first build, or
# one after `make clean` - is simply absent: make never goes looking
# for a rule to create one, and the compile that writes it is the
# same compile that did not need it.
#
# BOTH LEVELS, and the second one is not decoration. The ROM3 objects
# compile into $(BUILD)/rom3/ and write their .d beside themselves, so
# a glob of $(BUILD) alone read none of them: an edit to a header -
# records.h, say - rebuilt every host test and left rom3.elf alone.
# That is silent and it invalidates measurements rather than failing:
# $17230's first cycle figure was taken against a ROM still holding a
# teeth-test SIS_ACID_COUNT of 1, and read 283 where the real number
# is 1793.
-include $(wildcard $(BUILD)/*.d) $(wildcard $(BUILD)/*/*.d)

clean:
	rm -rf $(BUILD)

# Everything: every check/lint/analysis target, including the ones
# that need ROM assets on hand (check-oracle, check-phosphor,
# check-sub). Run `make -jN world` for the full set in parallel.
#
# THE CARTRIDGE BUILD IS GONE FROM THIS FILE. Replacing Atari's
# cartridge is still the goal; linking one every build was not.
#
# Why: the whole-program link does not fit. .text_b2 is pinned at
# $28000 and its checksum fixup at $2FFFE, so it has $7FFE and wants
# $8356 - 856 bytes over - and ROM3 starts at $30000, so there is no
# room above to grow into. The link also dies on sis_respawntab,
# because OBJS never carried romdata.o. Neither is reachable from a
# rename or an optimization, but BOTH surfaced as a broken build
# whenever an unrelated routine grew, which is the whole reason this
# came out: a failure nobody could act on, attached to work that was
# going fine. project-sisyphus-d5wu carries the numbers.
#
# What replaces it: correctness is judged routine by routine against
# the REAL GAME, through check-sub - the genuine cartridge with one
# call site redirected into the ROM3 window where our code is linked.
# That is a stronger signal than "our cartridge boots" ever was, and
# it does not care where anything is placed.
#
# What it cost: check-ourboot, check-ourbios, check-arm6, check-ab,
# check-writers and check-calls booted our cartridge and are deleted.
# Their scripts are still in tests/phosphor/. Every source file the
# link used is still in src/ and still compiled by analyze and
# lint-c, and sys1.ld is still here, so bringing it back is a link
# rule, an object list and those six targets.
world: check check-effects check-phosphor check-sub lint-c lint-python \
	analyze audit check-editor

# run-% and check-phosphor-% stay out of this list: GNU Make
# resolves a .PHONY name against its own empty stub before trying
# pattern rules, which would shadow run-%/check-phosphor-% and
# silently no-op every test and phosphor check. Both already lack
# a matching file, so make treats them as always out of date
# without the .PHONY marking.
.PHONY: all check check-snapshot check-effects check-phosphor check-sub check-cycles callmap ramaudit rom3 check-roms \
	check-membus clean-tests callsites candidates census timeline \
	clean lint-python romelf romelf-code romset-mod romset-stock \
	lint-c lint-cppcheck lint-tidy analyze audit world check-editor
