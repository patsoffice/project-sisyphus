#!/usr/bin/env python3
"""The memory map, and the one place it is written down.

Every address this port touches used to be spelled where it was used:
169 of them across 26 context structs in src/board.c, 38 cells named
by more than one context, and `make ramaudit` to find out how bad it
was. The repair is a name per address, but a name needs a value, and a
value written in three files is the same disease one layer up - which
is exactly what happened when sis_ram_65a arrived in two linker
scripts and a comment. So the map lives HERE and everything else is
generated from it.

This is also how Atari would have had it. The original 68000 source
carried an EQU per address; the disassembly is what lost them, and
naming them back is restoration rather than invention.

FOUR KINDS, because they resolve differently and conflating them is
what made the old scheme confusing:

  HARD  Fixed by the board or the BIOS. $880000 the watchdog,
        $A00000 the playfield, $B00000 the colour RAM, the cartridge
        contract at $10000. Nobody can move these; a name buys
        legibility, not freedom.

  RAM   Work RAM the GAME owns, $400000-$401EFF. Atari's choices, not
        the hardware's - so ours to place, eventually. Not yet: a
        substituted routine shares work RAM with the genuine code
        calling it, so a grid written anywhere but $400A9C is a grid
        the real classifier cannot read. Pinned by interoperation
        until nothing genuine is left in the loop.

  ROM   Cartridge ROM - tables and routine entries - whose address
        differs PER TARGET. $1ECEA is the step table in the genuine
        cartridge and somewhere else entirely in our relocated copy,
        and $2BC5C is a window-access routine there and our own port
        here. So these emit an _ADDR macro and NO linker symbol: the
        macro is for the target that reads Atari's own image, which is
        the ROM3 substitution, and our cartridge computes its own.

  FREE  The one cell that is a DESTINATION rather than a fact:
        sis_work_free, the slack above the record block where our own
        writable state goes. Resolves like RAM, and is the one kind
        the overlap assert skips - see the note beside it.

WHAT IS GENERATED, and consumed where:

  build/memmap.h          declarations and _ADDR/_LEN macros; the C
                          and, behind a guard, src/crt0.S
  build/memmap.ld         absolute symbols with an _end apiece, so a
                          script takes both an address and a bound
                          from here rather than spelling either
  build/memmap_assert.ld  cells must sit below what a script allocates
  build/memmap_free.ld    and the allocation must fit the FREE cell
  build/memmap_cartdir.inc  the checksum directory, from PASSES
  build/memmap.c          real objects for host builds
  build/memmap.rhai       the same map for the phosphor tests, which
                          were the last consumer spelling their own
                          addresses. Under build/ rather than beside
                          the tests, as callmap.rhai is: an import
                          takes a relative path, so a generated file
                          need not litter the source tree

Usage:
    python3 tools/memmap.py --outdir build
"""

import argparse
import os
import sys
import typing

HARD = "HARD"
RAM = "RAM"
ROM = "ROM"

# A FOURTH KIND, and the bound check is what forced it. Every RAM cell
# is Atari's and has to sit BELOW what our linker scripts allocate, so
# the generated assert checks exactly that. sis_work_free is the
# opposite: it IS the allocation area, the slack above the record block
# that belongs to the port rather than the game. Asking whether it
# collides with our allocations is meaningless - it is where they go.
#
# So FREE resolves like RAM everywhere - a symbol, an _end, host
# storage - and is the one kind the overlap assert skips. Naming it
# rather than special-casing sis_work_free by name, because a
# name-shaped exception in a generator is a bug waiting for its second
# member.
FREE = "FREE"

# Where a generated comment line wraps, matching the tree's prose.
WRAP_AT = 70

# ALIGNMENT IS NOT COSMETIC, and leaving it out cost real cycles. A
# cell is declared `uint8_t[]`, whose alignment is 1, and the 68010
# faults on an unaligned word or long - so GCC will not emit `move.l`
# through such a pointer. It synthesises the load from four `move.b`
# and a reassembly instead, which is how reading one long out of a
# named cell came to cost more than reaching it through a struct.
#
# Every cell here is at an even address because the ROM reaches it with
# word and long accesses, so saying `aligned(2)` says something true
# and lets the compiler emit the instruction the ROM uses. A cell that
# genuinely wants an odd address would be byte-accessed anyway.
ALIGN_ATTR = "__attribute__((aligned(2)))"

# The motherboard BIOS owns $000000-$007FFF: vectors, POST, and the
# services the cartridge calls. An entry point outside it is a
# transcription error, not a BIOS routine.
BIOS_END = 0x8000

# (name, address, length, kind, note)
#
# A HARD cell's LENGTH IS ITS SLOT, not what currently sits in it: the
# jump table is 36 bytes of content in the 84 the BIOS leaves before
# the self-test hook, and the useful check is that the content stays
# inside the slot. The four cartridge-contract cells tile exactly -
# $10000 +84 = $10054 +24 = $1006C +20 = $10080 +64 = $100C0 - so each
# one's address IS the bound on the one before it, which is what the
# assertions in sys1.ld now say instead of restating the number.
#
# A RUN is one entry, not one per cell: adjacent cells share a symbol
# and are reached by constant index. Two fields meant two spellings of
# one place, and an 8-bit displacement off a base already in a
# register costs nothing on this CPU - the m68k (d8,An,Xn) mode is the
# same four bytes as (An,Xn).
#
# ONLY WHAT IS MIGRATED IS LISTED. The rest still lives as literals in
# src/board.c, and `make ramaudit` ratchets that count downward. A
# name here with no user is worse than no name: it reads as done.
CELLS = [
    (
        "sis_slap_window",
        0x080000,
        2,
        HARD,
        "THE SLAPSTIC HAS NO DATA PINS, so this is an address and not a "
        "value: reading it is a command to the protection PAL that gates "
        "$080000-$087FFF into four 8 KB banks. $2BC5C reads it once "
        "unconditionally and again on two of its flag bits, and $2FFB8 "
        "reads it before every table lookup. What comes back is thrown "
        "away in all three, which is why src/membus.h carries "
        "at_rd16_io: a plain read with an unused result is deleted at "
        "-Os and the sequence then does not happen at all.",
    ),
    (
        "sis_slap_alt",
        0x086984,
        2,
        HARD,
        "The second address $2BC5C reads, on flag bit 0 alone. Same "
        "window and the same rule as sis_slap_window: the access is the "
        "event. Why this address and not another is the PAL's business "
        "and is not documented anywhere we can reach; it is transcribed "
        "from $2BC74 rather than derived.",
    ),
    (
        "sis_slap_table",
        0x080080,
        0x62,
        HARD,
        "THE BANK SELECT, and the one window access whose VALUE is used: "
        "$2BC5C ends on `move.w (A0),D0` here and leaves that word in "
        "D0 as its answer. Four entries 32 bytes apart, picked by flag "
        "bits 5 and 6 at $2BCAC and by n * 32 in $2FFB8, which "
        "sis_terrainbank's note describes from the other end. The span "
        "is 0x62 because the fourth entry is a word at +0x60.",
    ),
    (
        "sis_slap_src",
        0x087A28,
        2,
        HARD,
        "The word $2FF28 and $2FF40 both READ, and the only window "
        "address either one reads. Like sis_slap_window the value is "
        "noise - what the PAL sees is the access - but this one is the "
        "source of a `move.w (A1),(A2)` whose destination is "
        "sis_slap_sel, so the read and the write are one instruction "
        "and happen in that order.",
    ),
    (
        "sis_slap_sel",
        0x087A48,
        8,
        HARD,
        "Where that word goes: $2FF28 writes the base and $2FF40 writes "
        "the base plus twice its argument. A WRITE into the window is a "
        "command like a read, and nothing reads either address back. "
        "The span records the only BOUNDED caller, $2BC5C, which passes "
        "two flag bits and so reaches +6; sis_paint_rows' index comes "
        "from level data and is not bounded here, exactly as the ROM "
        "leaves it. The write only COMMITS out of the FSM's alt-valid "
        "state, which one address arms and only one - $2FF5A, inside "
        "$2FF40 itself - so that routine cannot be relocated. See "
        "src/slapstic.h.",
    ),
    (
        "sis_cart_entry",
        0x10000,
        84,
        HARD,
        "The jump table the BIOS chains through at the cartridge's "
        "first byte: entry, VBLANK, and spares. The BIOS jumps here "
        "after POST, so this address is the whole reason the cartridge "
        "is reachable. 36 bytes of content in an 84-byte slot. Filled "
        "by src/crt0.S's .cart_entry.",
    ),
    (
        "sis_selftest_hook",
        0x10054,
        24,
        HARD,
        "The BIOS's optional cartridge self-test hook. At $3DEA it "
        "compares this word against $4EF9 - a JMP opcode - and calls "
        "through it when it matches. We answer it; src/crt0.S has the "
        "opcode and the long explanation of why the BNE that declines "
        "lands on the tst.l and inherits D0. Reserved rather than "
        "empty, so nothing drifts into the gap before the directory.",
    ),
    (
        "sis_cartcfg",
        0x1006C,
        20,
        HARD,
        "Cartridge configuration the BIOS and the audit services read "
        "back out of ROM: $1006F is bios_counter's counter $D and "
        "$10072 is bios_vinit's layout byte. Settings, not extracted "
        "data - see src/crt0.S.",
    ),
    (
        "sis_cartdir",
        0x10080,
        64,
        HARD,
        "The checksum directory the BIOS walks: three pass entries and "
        "a terminator, sixteen bytes each. Each entry names a start, "
        "an end and a pair count, and the BIOS will not run a "
        "cartridge whose passes do not sum to $FF. src/crt0.S builds "
        "it and tools/checksum.py solves the fixups it names.",
    ),
    (
        "sis_draw_frame",
        0x400970,
        4,
        RAM,
        "THE DRAW REQUEST, and the gate on it. $13334 posts the long "
        "from the record's +$3E here and $1344C picks it up: its first "
        "instruction tests it and returns on zero, its last "
        "clears it. So a null means NO REQUEST rather than a request "
        "for nothing, and $13334 never posts one - $13344 dereferences "
        "+$3E and bails on a terminator before writing.\n"
        "IT IS A POINTER THE READER DEREFERENCES. $13456 and $1347E "
        "spell `movea.l` then read the two longs a frame record "
        "carries; it holds the frame, not the pixels.\n"
        "THREE GLOBAL VARIABLES, NOT A BLOCK, which this entry used to "
        "model as a 12-byte sis_pubreq_cells. They hold three different "
        "things - a frame pointer, a record pointer, a frame pointer - "
        "nothing anywhere takes the block's address or passes it, and "
        "$10504 writes all three one at a time, descending, at $10564, "
        "$1056C and $10572. Naming them one by one is what let every "
        "port stop spelling +$4 and +$8.\n"
        "THE ADDRESSING MODE IS NOT THE EVIDENCE, though this entry "
        "said it was: every access is absolutely addressed, and a "
        "GLOBAL STRUCT compiles to absolute accesses too, because its "
        "base is a link-time constant. `cur.frame` and a standalone "
        "`cur_frame` are the same instruction. What separates the two "
        "is char padding, and all three of these are longs, so there is "
        "none to read. See the $400666 run in src/records.h for the "
        "case where that test can be applied.\n"
        "THEY ARE ATARI'S VARIABLES AND NONE IS DECLARED IN OUR C. The "
        "ports reach all three through SIS_AT because $1344C, $13EE6 "
        "and $10504 still read them: while any Atari reader remains, "
        "the address is the contract and a variable of ours would be a "
        "fourth copy nobody reads. Declaring them needs those three "
        "ported and a type for what they point AT - both routines "
        "dereference a two-long frame record that has no struct yet. "
        "project-sisyphus-vmdr carries that work.",
    ),
    (
        "sis_draw_rec",
        0x400974,
        4,
        RAM,
        "The drive record the posted frame belongs to. $13388 writes "
        "it, $1346C and $13FAA read it, and $1344C reaches +$1E, +$1F, "
        "+$26 and +$28 off it to decide how to blit.\n"
        "ASYMMETRIC BY DESIGN: $12F44 reads this as a record pointer "
        "and compares it against the record IT was handed, where "
        "$13334 writes it as the slot it was handed. One variable, two "
        "spellings of the same thing. $12F44 clears it only on a "
        "match, so a port that cleared unconditionally would retract "
        "another record's request.",
    ),
    (
        "sis_drawn_frame",
        0x400978,
        4,
        RAM,
        "The frame last actually blitted, which outlives the request. "
        "$1360A copies sis_draw_frame in here once $1344C has drawn "
        "it, and $13F9C tests it before $13FB0 dereferences it the "
        "same way $1344C dereferences the request - so the two hold "
        "the same kind of pointer at different times, one pending and "
        "one done.\n"
        "WHAT WRITES IT WAS 'NOT ESTABLISHED' here until the xrefs "
        "were read: $1360A writes it, $13F9C and $13FB0 read it, and "
        "$10564 clears it with the other two. $12F44 clears it FIRST, "
        "before sis_draw_rec, which the ROM's order makes plain.",
    ),
    (
        "sis_camtotal",
        0x40097C,
        4,
        RAM,
        "The camera total, and A LONG: $16F4A writes `move.l D0,($40097C)` "
        "from the level header's +$10 sign-extended, and $16F60 adds the "
        "+$12 word to the same long on level 4. $10504, $1344C and $13EE6 "
        "read all four bytes and $14470 writes them. "
        "IT WAS sis_h97e AT $40097E, TWO BYTES UP, which is this long's "
        "LOW HALF and the view four of our ports take of it: $13334 adds "
        "that word at $133B2 when it packs a slot's +$4E pair, and a "
        "reader wanting the bias casts to int16_t rather than reading a "
        "cell of its own. The halves could not both be cells, the map "
        "refusing the overlap, and the long is the one Atari's own write "
        "settles; the word readers lose nothing, since the origin word is "
        "negative at both of the two values it takes and the high half is "
        "its sign.",
    ),
    # $1BBAA'S TWO RAM BYTES, both written together at level setup by
    # $10FA6 and $10FAE and read nowhere else: $10FB6 pushes $100 and
    # calls sis_rand, then $10FBE stores the LOW BYTE of the answer.
    # So one is a draw and the other is the latch that says the draw
    # has not been spent.
    (
        "sis_markroll",
        0x400444,
        1,
        RAM,
        "The level's draw: the low byte of sis_rand($100), stored at "
        "$10FBE and read only by $1BBDA, which compares it against "
        "sis_markodds. Two xrefs in the whole cartridge, one write and "
        "one read.",
    ),
    (
        "sis_markarm",
        0x40076C,
        1,
        RAM,
        "The one-shot latch beside sis_markroll: $10FAE sets it to 1 at "
        "level setup, $1BBC0 tests it and returns when it is clear, and "
        "$1BC32 clears it on the one frame the mark fires. Three xrefs "
        "and nothing else in the cartridge touches it, so whatever the "
        "mark means, it happens at most once a level.",
    ),
    (
        "sis_slots",
        0x400018,
        0x1C4,
        RAM,
        "The object slots, $E2 apart. The TWO PLAYER slots are the "
        "first pair, $400018 and $4000FA, and that is a fact several "
        "routines test rather than derive: $261D4 compares its slot "
        "pointer against both before it will touch the score counter, "
        "and $1C014 reads the first. board.c reached the base as "
        "base0 in a dozen contexts.\n"
        "THE LENGTH IS THE TWO PLAYERS, not every slot: the foes run "
        "on past this with their own count in sis_nslots, and naming "
        "the whole array would be a guess at how many. Two is what is "
        "known, and what the comparisons above need.",
    ),
    (
        "sis_sidelabel",
        0x1EEF0,
        8,
        ROM,
        "TWO LONGS, the string tables $18A88 prints at column $C row 5 "
        "to say which end of the cabinet a finished player was on: "
        "$22E9A reaches '   LEFT PLAYER  ' and $22E9E '  RIGHT PLAYER "
        " '. Indexed by the slot's own loop counter and read ONLY when "
        "sis_nslots is 2, since a lone player has no other end to be "
        "told apart from. Eight bytes and not more: sis_rescale_curve "
        "starts at $1EEF8.",
    ),
    (
        "sis_rescale_curve",
        0x1EEF8,
        0x22,
        ROM,
        "The curve $261D4 interpolates when a PLAYER slot's speed is "
        "rescaled: four bits of the scaled speed pick an entry and the "
        "next one, and three more bits blend between them. Seventeen "
        "words, because the index reaches 15 and the routine reads "
        "index+1 - the length is that indexing, not a measured extent.",
    ),
    (
        "sis_panelcol",
        0x2399C,
        3,
        ROM,
        "THE TEXT COLUMN PER SLOT, indexed by `slot + nslots - 1` so that "
        "the player count picks the layout and the slot picks the side: "
        "$0D centers a lone player, and $04 and $16 put two of them at "
        "opposite ends. $16A20 is the reader, in all three of its panels. "
        "THREE BYTES BECAUSE THAT IS THE INDEXING'S REACH - one player "
        "takes index 0, two take 1 and 2 - and the fourth byte before "
        "sis_accesstab_idx is zero padding rather than a fourth column. "
        "NOT sis_timercol, WHICH IS THE SAME IDEA AND A DIFFERENT TABLE: "
        "that one is at $23D3C, holds $13, $D, $19 and $13, is indexed "
        "the same way and is read by $286EE for the timer boxes. The two "
        "disagree on where a lone player goes ($D against this table's "
        "$0D is the same column, but $D and $19 against $04 and $16 are "
        "not), so a port reaching for the wrong one draws text where the "
        "boxes are.",
    ),
    (
        "sis_accesstab_idx",
        0x239A0,
        12,
        ROM,
        "SIX WORDS, ONE PER LEVEL, and the first of the two tables $16EC6 "
        "indexes with the level word doubled: $16EF2 reads this one into "
        "sis_access_idx_arg and hands it straight to $2FFB8, which reads "
        "the word at $80080 + (n << 5) and so selects a bank. The entries "
        "are 0 for level 0 and 1 for the other five.",
    ),
    (
        "sis_accesstab_fixed",
        0x239AC,
        12,
        ROM,
        "SIX WORDS, ONE PER LEVEL, the second table $16EC6 indexes, read "
        "at $16F24 into sis_access_fixed_arg. The entries are 1, 1, 2, 2, "
        "3, 3, so the six levels fall into three pairs. "
        "WHAT READS IT IS ONE CALL BEHIND: $16F0A pushes the value this "
        "table left in sis_access_fixed_arg on the PREVIOUS entry and "
        "only then does $16F24 overwrite it, which diff_16ec6.rhai pins "
        "as a vector. $2FF28 ignores the argument anyway, copying $87A28 "
        "to $87A48 whatever it is handed.",
    ),
    (
        "sis_level_dir",
        0x2BE00,
        0x18,
        ROM,
        "THE LEVEL DIRECTORY: six longs, one per race, each the address "
        "of that race's struct sis_level_header - see src/level.h and "
        "docs/level-format.md. Read off the ROM: $2BE00 holds $0002BEE2, "
        "$0002C54C, $0002CD9E, $0002D648, $0002DE1E and $0002E790, six "
        "plausible header addresses, and $2BE18 is the pen table rather "
        "than a seventh entry, so the length is six longs and not a "
        "guess. $13490's uploader reads the LAST entry with "
        "`movea.l ($0002BE14).l,A0` - a literal, not an index - which is "
        "the reason this needs a name: a context field cannot be an "
        "instruction literal.",
    ),
    (
        "sis_tile_pens",
        0x2BE18,
        202,
        ROM,
        "THE PEN TABLE THE PLAYFIELD PAINTERS INDEX, and the answer to "
        "the 202 bytes docs/level-format.md could say nothing about. "
        "$1358C reads a byte from the level header's +$2A stream and "
        "$1358E adds it to this base with `addi.l #$2BE18,D1`, so the "
        "stream's bytes are INDICES into here and this is what they "
        "index. The result is handed to $1A668 as its third argument.\n"
        "TWO ROUTINES READ IT, and the second is the general one. "
        "$16FEE walks the same +$2A stream a byte at a time and "
        "$16FF0 adds it to this base the same way, once per painted "
        "row, on EVERY level build rather than only the $19 path. "
        "The $1344C reader was found first and named the cell, which "
        "is why the paragraph above reads narrower than the table is."
        "\n"
        "THE LENGTH IS THE GAP AND IT IS EXACT: the directory above "
        "ends at $2BE17 and sis_level_dir's own note settles that the "
        "sixth long is the last, while the first header begins at "
        "$2BEE2, which that same note reads off the ROM. $2BEE2 minus "
        "$2BE18 is 202.\n"
        "GHIDRA REPORTS NO XREFS TO IT, which is why the doc said no "
        "instruction named it. An address used as an `addi.l` "
        "immediate is not an xref to the tool: $1353E's "
        "`movea.l ($2BE14),A0` eighty bytes earlier shows two, and "
        "$1358E shows none.",
    ),
    (
        "sis_tile_bits",
        0x800E4,
        2,
        HARD,
        "COMPRESSED TILEMAP STREAMS, PART OF THE LEVEL DATA, inside the "
        "Slapstic window: $13596 reads a word from the level header's "
        "+$04 stream and $1359A adds it to this base, handing the sum "
        "to $1A668 as its second argument. $16FF8 and $16FFC are the "
        "second reader and do the same on every level build, which is "
        "where the signed index below is witnessed twice.\n"
        "NOT BITMAPS, WHICH THIS NOTE CALLED THEM AND WHICH IS WRONG. "
        "$1A668 is sis_decode_tile(dest, bits, pen) and its dest is "
        "SIS_PLAYFIELD_ADDR, $A00000 - TILEMAP RAM, where a cell is a "
        "tile index and a pen. The video hardware fetches the actual "
        "pixels from the graphics ROMs on its own bus and cannot see "
        "through a PAL that gates $08xxxx at all, so pixel artwork "
        "could not live here even in principle. What the CPU expands "
        "out of this window is WHICH TILE GOES IN WHICH CELL.\n"
        "SO THE LEVELS ARE MOSTLY IN HERE. sis_level_dir at $2BE00 and "
        "the bodies from $2BEE2 are the directory and the index "
        "streams; the terrain they describe is behind the Slapstic, "
        "along with the class table $1ABD4 binary-searches. That is "
        "what the protection PAL is for - the level designs, not the "
        "code - and it is why a cell census cannot size the gap: over "
        "600 attract frames the window takes 68455 reads at 4053 "
        "distinct addresses across all four banks, and nothing here "
        "can name any of it.\n"
        "A BASE AND NOT A RUN, the same shape as sis_slap_window "
        "above, because the extent cannot be measured from here: "
        "$080000-$087FFF is four banks the Slapstic gates and it reads "
        "$FFFF throughout in the emulator, so neither end can be read "
        "off. The index is a SIGNED word, so the run reaches both ways "
        "from this address and a length would be a guess in two "
        "directions at once.\n"
        "THIS IS WHY diff_1344c.rhai PINS ONLY THE RAW PATH, and why "
        "diff_16f6c.rhai asserts each painted row against the first "
        "rather than against any expected pixels. The source is open "
        "bus on the board, so a differential cannot stage it; what it "
        "can still pin is that every row decoded the same garbage, "
        "which is the row set, the count and the start.",
    ),
    # sis_titletiles WAS HERE, $19F04 for 240 bytes: the MARBLE MADNESS
    # logo as six rows of twenty tile codes, stamped into the playfield at
    # $A00116 - row 2 cell 11, exactly centered, (336 - 160) / 2 being 88.
    # Confirmed on screen at frame 216 of the all-levels movie.
    #
    # MIGRATED, and it is the only cell that HAD to be: $19F04 sits inside
    # $18000-$1D35B, which sys1.ld fills with our own code, so it was the
    # one ROM address src/ reached that tools/extents.py's runs did not
    # carry. tools/romdata.py emits it as sis_titletiles[6][20] and
    # sis_title_stamp walks the array, so no address survives. 125 of the
    # 126 ROM cells src/ reads were already inside an extent; this was the
    # one that was not.
    #
    # THE FRAME IS WHAT THE EMITTER CHECKS, and it is checked because
    # docs/decomp-inventory.md calls the run 'ascending halfwords ($0F84,
    # $0F85, and onward)', which is true of the first two words and of
    # nothing after them: row 0 is $0F84, eighteen $0F85 and $0F86, rows 1
    # to 4 are edged by $0F87 and $0F9A, row 5 is $0FCE, eighteen $0FCF and
    # $0FD0, and two $0000 blanks sit inside rows 3 and 4. A port that
    # GENERATED the run would be wrong from word three.
    (
        "sis_script_levels",
        0x1DEC0,
        24,
        ROM,
        "THE SIX-LONG SPAWN DIRECTORY, one list per level, read by "
        "$12E0E as `movea.l #$1DEC0,A0` then `movea.l (0,A0,D0w*1),A2` "
        "with the level word scaled by 4. The six targets are $1DF26, "
        "$1DF7A, $1DFB6, $1DFD4, $1E022 and $1E046, each a run of "
        "six-byte struct sis_script_entry ended by a $FF in its first "
        "byte. SIX AND NOT MORE, because $1DED8 below starts 24 bytes "
        "in and the level word never exceeds 5. INDEXED AND NOT "
        "OFFSET: the multiply is what a compiler emits for "
        "sis_script_levels[level], which is the array "
        "tools/scriptgen.py generates from these bytes and the port "
        "reads instead of them.",
    ),
    (
        "sis_script_subtabs",
        0x1DED8,
        64,
        ROM,
        "FOUR GROUPS OF FOUR SCRIPT POINTERS, which $12DFA picks between "
        "when a spawn record's own script is null: $13A98 answers in "
        "[0,4), $12E5A and $12E5C scale it by 16, and $12E90 then reads "
        "four longs with `move.l (A3)+` as the loop runs its four "
        "passes. "
        "THE 64 IS MEASURED, not a reach. The 16 longs run $1D40C to "
        "$1D70E on a $32 stride and the table ends exactly where "
        "sis_awardmap begins at $1DF18, with sis_spawndir immediately "
        "below it, so both ends are pinned by a neighbor. "
        "tools/scriptgen.py generates these as sis_script_subtabs, "
        "pointing into the decoded stream, and the port indexes that.",
    ),
    (
        "sis_projcue",
        0x1DF18,
        14,
        ROM,
        "THE CUE RAMP $1342E INDEXES when a slot's +$1F is 3, by the gap "
        "between its +$3E and +$46 pointers over eight. TWO PARITY ARMS "
        "OF SEVEN, not a flat fifteen: $13424 adds 7 only when +$46 is "
        "sis_drawreq_21192, and that 7 is the row stride of a [2][7], the "
        "same shape as sis_gridstep's $12.\n"
        "THE TWO ARMS ARE COMPLEMENTS: 0 1 1 2 2 3 3 rising and 3 2 2 1 "
        "1 0 0 falling, which sum to 3 at every column, 3 being the "
        "highest arm $26B66 answers to.\n"
        "FOURTEEN IS MEASURED, NOT A REACH. The name was sis_awardmap "
        "and this note said the length was the indexing's reach; "
        "romdata.py went further and read 15, on the reasoning that the "
        "byte after was $0D and so out of range. $0D IS THE SECOND BYTE "
        "OF A SPAWN RECORD: $1DEC0's first long says level 1's list "
        "starts at $1DF26, and its first entry is 00 0D 00 01 DE 9E, so "
        "the 15th byte belonged to sis_spawn1. Watching $1DF26 over "
        "22000 frames of full-playthrough agrees - every reader is "
        "$12E18's family or the BIOS checksum, and $1342E never "
        "appears.",
    ),
    (
        "sis_contstr",
        0x22EB2,
        20,
        ROM,
        "FIVE POINTERS TO THE CONTINUE SCREEN'S LINES, handed to $286B0 "
        "by address rather than by value: that routine takes the "
        "ADDRESS OF THE POINTER and reads the string through it, which "
        "is why $10BB8 pushes $22EB2 and not $23928. The five are 18 "
        "characters each, space padded and NUL terminated: blank, "
        '"TO", "CONTINUE RACE", "WITH" and "sec", at $23928, '
        "$2393C, $23950, $23964 and $23978. "
        "sis_hiroller is the same kind of cell sixteen bytes below, and "
        "the four longs between them are reached by neither.",
    ),
    (
        "sis_support_rank",
        0x2398C,
        6,
        ROM,
        "SHAPE: const int8_t[6] = { 0, 0, 1, 2, 4, 0 }, read one signed "
        "byte at a time and sign-extended with an ext.w. The port has to "
        "carry these bytes verbatim, because our cartridge supplies its "
        "own ROM and nothing else in the image produces them. "
        "The support rank $160F6 ranks a direction by, SMALLEST WINS: "
        "the loop keeps the candidate whose byte is lowest and then "
        "takes the chosen edge's height less that byte as the amount to "
        "raise the record's +$14. So 0 is a sub-tile dead on an edge's "
        "centre and 4 is the furthest off it, which is why the live "
        "values ramp 0,0,1,2,4. "
        "ONE READER, BOTH ITS OWN IMMEDIATES: $165C6 and $165D6 each do "
        "`movea.l #$0002398C,a0` then `move.b (0,a0,d0w)`, and no other "
        "function in the cartridge references the address - a private "
        "lookup table rather than a shared one, which is also why it is "
        "not a struct: a scalar sub-tile indexes it, there is no stride "
        "and no record. "
        "THE EXTENT IS SIX AND THE INDEXING REACHES FIVE. Both arms of "
        "the pick index a value already proven under 5, so only $2398C "
        "through $23990 can be read; Ghidra attributes a read to $23991 "
        "as well, and the sixth byte is taken here rather than argued "
        "away, since a read off the end costs more than a spare byte. "
        "The word run at $23992 is NOT part of this: it has no xref at "
        "all and belongs to something else. "
        "WHY IT IS WRITTEN DOWN AT ALL: slots.c spelled this table as "
        "SIS_CELLS_ADDR + $118C, which is $401C28 - RAM, and the block "
        "$1CABA writes - so the rank came from whatever the stack had "
        "left there. test_slots.c staged the same eight bytes at the "
        "same wrong address, so the fixture and the port agreed with "
        "each other and not with the ROM.",
    ),
    (
        "sis_coinrule",
        0x23C04,
        20,
        ROM,
        "Five longs, each a descriptor for the UNDERLINE beneath one "
        "coinage message, which $28232 indexes with `(sis_coinmode + 1) * "
        "4` and blits at priority $1800. THE NEXT TABLE BOUNDS IT "
        "EXACTLY: sis_cointext starts at $23C18, twenty bytes along, and "
        "is indexed by the same expression from the same routine.\n"
        "The five entries are $22852, $2286A, $22882, $2289A and "
        "$228B2, which is every other member of a run of twelve-byte "
        "descriptors on a $18 stride. sis_cointext holds the five "
        "between them. Each descriptor's text is a row of ASCII "
        'underscores: nine of them for "FREE PLAY", fifteen for "1 '
        'COIN PER PLAY".',
    ),
    (
        "sis_cointext",
        0x23C18,
        20,
        ROM,
        "Five longs, each a descriptor for one coinage message, indexed "
        "by $28232 with the same `(sis_coinmode + 1) * 4` that reads "
        "sis_coinrule and blitted at $3400, or $1400 on the dimmed "
        "attract page. BOTH ENDS ARE PINNED: sis_coinrule's twenty bytes "
        "end here, and a table of words ($13, $14, $15, $16) begins at "
        "$23C2C.\n"
        "The entries are $2285E, $22876, $2288E, $228A6 and $228BE, each "
        "a row below its underline: the pairs sit at rows $1B and $1C of "
        'the same column. Entry 0 reads "FREE PLAY" and entry 1 "1 '
        "COIN PER PLAY\", which is how sis_coinmode's -1 was read as "
        "free play rather than as an error.",
    ),
    (
        "sis_bordercol1",
        0x23C2C,
        24,
        ROM,
        "THE COLUMNS OF THE ONE-PLAYER SCORE BOX, twelve words that "
        "$283C2 walks beside sis_borderrow and sis_borderglyph when "
        "sis_nslots is 1, chosen at $2841A. sis_cointext's description "
        "already named this table's first four words as its own bound.\n"
        "The twelve trace a box: $13 $14 $15 $16 $17 along the top, $17 "
        "held for the right edge, then $16 $15 $14 $13 back along the "
        "bottom. Paired with the rows the path is the perimeter of a "
        "five-wide, four-tall box with its left edge left open.",
    ),
    (
        "sis_borderrow",
        0x23C44,
        48,
        ROM,
        "THE ROWS OF THE SCORE BOX, read by $283C2 from $28404 for every "
        "entry whichever column table it picked. Twenty-four words that "
        "are TWO IDENTICAL HALVES of twelve - 0 0 0 0 0 1 2 3 3 3 3 3 - "
        "because the two-player layout draws the same box twice at "
        "different columns, so only sis_bordercol2 differs between the "
        "halves. The one-player run reads the first twelve and stops.",
    ),
    (
        "sis_borderglyph",
        0x23C74,
        48,
        ROM,
        "THE GLYPHS OF THE SCORE BOX, read by $283C2 from $2840A and "
        "passed to BIOS $3784 with attribute $1C00. Twenty-four words in "
        "TWO IDENTICAL HALVES of twelve, matching sis_borderrow: $5F four "
        "times for the top edge, $FF for the corner, $DF twice down the "
        "right edge, $1B for the bottom corner, then $5E four times back "
        "along the bottom.",
    ),
    (
        "sis_bordercol2",
        0x23CA4,
        48,
        ROM,
        "THE COLUMNS OF THE TWO SCORE BOXES, twenty-four words $283C2 "
        "picks at $28424 when sis_nslots is anything but 1. Unlike "
        "sis_borderrow and sis_borderglyph the two halves DIFFER: $D to "
        "$11 for the left box and $19 to $1D for the right, each tracing "
        "the same twelve-step perimeter. THE EXTENT IS THE NEXT TABLE: "
        "sis_awarddelta begins at $23CD4, forty-eight bytes along.",
    ),
    (
        "sis_timercol",
        0x23D3C,
        4,
        ROM,
        "FOUR COLUMN BYTES, one per $286EE selector, indexed at $2875E "
        "by the low byte of its second argument. THEY ARE THE COLUMNS "
        "sis_border_draw PAINTS ITS BOXES AT: $13 for selector 0, the "
        "only slot of a one-player game; $D and $19 for selectors 1 and "
        "2, the left and right slots of a two-player game, matching "
        "sis_bordercol2's two halves; and $13 again for selector 3, the "
        "global clock, which $28746 then puts on row 0 instead of row "
        "1. So the number always lands inside the box drawn for it.\n"
        "FOUR AND NOT MORE: a table of words begins at $23D40, and the "
        "callers only ever compute sis_nslots + i - 1, which reaches 0 "
        "to 2, or pass the literal 3.",
    ),
    (
        "sis_awarddelta",
        0x23CD4,
        0x22,
        ROM,
        "The score deltas $285B0 indexes, one word per award index, as "
        "$285C2's `movea.l #$00023CD4,a0` states outright. THE EXTENT IS "
        "THE NEXT TABLE: sis_awardlong begins at $23CF6, $22 further on, "
        "so this holds at most 17 words. The indexing only reaches 15 - "
        "$F is the largest index any caller passes, from sis_253ec - "
        "which leaves the seventeenth word spoken for by nothing ported.",
    ),
    (
        "sis_awardlong",
        0x23CF6,
        0x44,
        ROM,
        "The award longs $285B0 copies to a player's +$D4, one per award "
        "index, from $285DE's `movea.l #$00023CF6,a0`. SEVENTEEN LONGS, "
        "WHICH IS THE EXTENT AND NOT THE REACH. The indexing reaches 15 "
        "and no further - 3 from sis_killslot, $E and $F from sis_253ec, "
        "up to $D from sis_121b8, and state*2+3 from the text path, where "
        "state is the level word and so tops out at 13 - and this row was "
        "16 longs on that reach for as long as nothing had to carry the "
        "bytes. THREE WITNESSES SAY 17: $23CF6 + 17 * 4 is $23D3A, which "
        "is exactly where sis_scorex starts and what tools/romdata.py "
        "asserts; sis_awarddelta holds seventeen words on the same index; "
        "and at 16 this cell ended at $23D35 and left $23D36-$23D39 in no "
        "cell and no array, so the extent kept four bytes nothing claimed. "
        "The seventeenth entry is still reached by nothing ported, which "
        "is a fact about the REACH and does not shorten the table.",
    ),
    (
        "sis_drawreq_21192",
        0x21192,
        60,
        ROM,
        "Seven (frame, tail) rows and the $FFFFFFFF that ends them, "
        "$21192-$211CD, the same shape and length as sis_drawreq_21156 "
        "and tailed by the same seven tails in the opposite order: "
        "$1B9B0 down to $1B908, $1C apart.\n"
        "THE COMPARISON IS NOT THE DATUM. $13418 compares a slot's +$46 "
        "against this address to add 7 to the award index, and the cell "
        "was four bytes on the strength of that test alone, this note "
        "saying they were the bytes compared `and nothing more`. They "
        "are a table's base. $13616 reads row 0's SECOND long, the tail "
        "pointer, from another routine on the same cadence, measured "
        "over the all-levels movie at frames 2128-2570; $13360, $1B45A "
        "and $27AB8 read the first. An address a test names is still "
        "whatever it points at.",
    ),
    (
        "sis_anim_caught",
        0x20FAA,
        12,
        ROM,
        "Two frame pointers and a terminator, $021386 and $021392 then "
        "$FFFFFFFF, which $15064 plants in a caught marble's +$5A.\n"
        "THE CELL ABOVE PREDICTED IT. sis_kind6_rowbias's note already "
        "read $20FA9 as a pad byte and said THE THREE LONGS AFTER IT ARE "
        "A SCRIPT OF THEIR OWN; this is that script, and its twelve "
        "bytes run from the pad to where sis_anim_long begins. Both ends "
        "were pinned before anything read it.\n"
        "IT IS THE SHORTER OF TWO DEATHS. $14E92 plants sis_anim_long "
        "when the marble's mode is 1 and this when it is anything but 1 "
        "or 5, with a sound request of $39 alongside, so a mode 1 marble "
        "gets six frames in silence and every other one gets two frames "
        "and a noise.",
    ),
    (
        "sis_anim_long",
        0x20FB6,
        0x1C,
        ROM,
        "Six frame pointers and a terminator, the script $260A0 points a "
        "record at when its mode is 1 or 5 and its +$56 is past 6.\n"
        "THE LENGTH IS THE TERMINATOR'S. $25FC2 steps a record's +$5A "
        "through longs until one reads -1, which here is the long at "
        "$20FCE, so seven longs is the script and $20FD2 is the next "
        "one. The three abut: a byte added to any of them is taken off "
        "its neighbor.",
    ),
    (
        "sis_anim_short",
        0x20FD2,
        0x0C,
        ROM,
        "Two frame pointers and a terminator. $260B6 and $260DC both "
        "point a record here: mode 1 or 5 with +$56 at 6 or below, and "
        "mode 2 at stage 0, which is the same script reached by two "
        "different routes rather than two scripts that happen to "
        "match.",
    ),
    (
        "sis_anim_break",
        0x20FDE,
        0x84,
        ROM,
        "Thirty-two frame pointers and a terminator, and the only "
        "script $25FC2 knows by address: $25FE0 and $25FEE bracket a "
        "record's +$5A against $20FDE and $20FDE plus $80, and "
        "$25FFC turns the offset into a frame number.\n"
        "THE BOUND IS THE ROM'S OWN ARITHMETIC, not a count this file "
        "chose: $25FE8 is `addi.l #$80,D0` on the base, so 32 frames is "
        "what the comparison means, and the terminator at $2105E is the "
        "long the walk stops on. Both the bracket and the length follow "
        "from that one immediate.\n"
        "FRAME 9 IS SINGLED OUT TWICE. Past it, $26016 advances the "
        "record's second pointer every call; exactly at it, $26050 arms "
        "that pointer and fires sound $5F.",
    ),
    (
        "sis_anim_mode9",
        0x21062,
        0x20,
        ROM,
        "MODE 9'S SCRIPT, and the reader is what found it: $27CF2's op 9 "
        "arm plants $21062 in a record's +$5A and sets the mode to 9 "
        "immediately after, which src/setup.c had as a bare 0x21062 with "
        "no cell behind it at all.\n"
        "SEVEN FRAMES AND A TERMINATOR. The run begins where "
        "sis_anim_break's terminator ends and stops on the long at "
        "$2107E, which is the same walk $26026 ends on. Its seven frames "
        "are the seven the other player scripts leave out: break, caught, "
        "long and short together name frames 0 to 20 of the run at "
        "$2137A, sis_anim_aux names 28 to 33, and this one names 21 to "
        "27 exactly.",
    ),
    (
        "sis_anim_aux",
        0x215F6,
        0xB4,
        ROM,
        "The script $26050 parks in a record's +$62 when the main one "
        "reaches frame 9.\n"
        "FOUR BYTES, BECAUSE THAT IS WHAT IS KNOWN. $25FC2 stores the "
        "address and advances it by four at a time; it never reads "
        "through it, and no routine that does has been read, so the "
        "extent is nobody's yet. Sizing the cell to the address says "
        "that instead of guessing a count from the frames that follow "
        "it.",
    ),
    (
        "sis_kind6_code",
        0x20F64,
        0x2E,
        ROM,
        "One sprite code per animation frame for $26F3E's kind 6 arm, "
        "indexed by how far the record's shown frame is past its first: "
        "$27B2C is `(+$42 less +$46) >> 2`. A code of $FFFF draws "
        "nothing, which is what the FIRST THREE entries hold.\n"
        "TWENTY-THREE ENTRIES, MEASURED FROM BOTH SIDES. The words run "
        "to $20F92, where sis_kind6_rowbias starts, and that table holds "
        "23 bytes before the next structure; two parallel tables of the "
        "same length corroborate each other. There is no terminator at "
        "the END to take the length from - the $FFFF entries are at the "
        "front - so the extent is the only thing that gives it.\n"
        "NOTHING BOUNDS THE INDEX. A record past frame 22 reads off the "
        "end of both, which the port reproduces rather than guards.",
    ),
    (
        "sis_kind6_rowbias",
        0x20F92,
        23,
        ROM,
        "A signed row offset per animation frame, read with the same "
        "index as sis_kind6_code above and added to the record's row "
        "less $30 at $27B64. 23 bytes, which is where the count in that "
        "cell's note comes from; $20FA9 is a pad byte and the three "
        "longs after it are a script of their own.",
    ),
    (
        "sis_frame_squash",
        0x215C6,
        0x0C,
        ROM,
        "THE SQUASH FRAME, and TWO readers agree it is a frame and not a "
        "script, because both dereference the cursor before comparing: "
        "$1C478 tests a slot's frame against it, which src/orient.c names "
        "SQUASH, and $27440 tests the same value and emits sprite code "
        "$104 instead of 5 when it matches.\n"
        "TWELVE BYTES, one struct sis_frame. It was declared as four on "
        "the reasoning that the cell is what the comparison reads, but an "
        "identity test never reads the object at all: the four bytes are "
        "the VALUE compared and the object at that address is a frame. "
        "Player slot 49 of the run at $2137A.",
    ),
    (
        "sis_frame_stretch",
        0x215EA,
        0x0C,
        ROM,
        "THE STRETCH FRAME, the other value both readers test: $1C48A in "
        "src/orient.c and $2745C, which gives code $108 and moves the "
        "column rather than the row. One struct sis_frame, player slot "
        "52, and it ENDS at $215F6, where sis_anim_aux begins - which is "
        "what bounds the player frame run at 53 frames.",
    ),
    (
        "sis_enemy_seq",
        0x21342,
        0x38,
        ROM,
        "ENEMY.C'S SEQ HEAD, assigned to a cursor, so a script: 13 "
        "entries and a terminator over four distinct frames at "
        "$21312-$21336. It ran as a bare 0x21342 behind a #define, "
        "which scan_rom_literals cannot see because it only matches an "
        "address inside SIS_AT.",
    ),
    (
        "sis_anim_mode8",
        0x216AA,
        0xDC,
        ROM,
        "MODE 8'S SCRIPT. $256FE's case 0 hands a slot to it and case 8 "
        "walks it, which src/playerstate.c records in prose while "
        "writing the address as a bare 0x216AA.\n"
        "FIFTY-FOUR ENTRIES AND "
        "A TERMINATOR, ending at $21785 - exactly where the acid frame "
        "run begins. The script stops where the next object starts, "
        "which is how its length is known.",
    ),
    (
        "sis_mini_face8_still",
        0x2194E,
        0x08,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 1 frame pointer and a "
        "terminator, walked to the long at $21952. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face8_right",
        0x2197A,
        0x14,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 4 frame pointers and a "
        "terminator, walked to the long at $2198A. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face8_down",
        0x219B2,
        0x14,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 4 frame pointers and a "
        "terminator, walked to the long at $219C2. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face8_left",
        0x219EA,
        0x24,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 8 frame pointers and a "
        "terminator, walked to the long at $21A0A. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face8_up",
        0x21A32,
        0x24,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 8 frame pointers and a "
        "terminator, walked to the long at $21A52. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_anim8",
        0x21A62,
        0x08,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 1 frame pointer and a "
        "terminator, walked to the long at $21A66. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face9_right",
        0x21D4E,
        0x24,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 8 frame pointers and a "
        "terminator, walked to the long at $21D6E. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face9_left",
        0x21DC6,
        0x24,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 8 frame pointers and a "
        "terminator, walked to the long at $21DE6. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face9_down",
        0x21E3E,
        0x24,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 8 frame pointers and a "
        "terminator, walked to the long at $21E5E. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face9_up",
        0x21EB6,
        0x24,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 8 frame pointers and a "
        "terminator, walked to the long at $21ED6. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_anim_21ef2",
        0x21EF2,
        0x0C,
        ROM,
        "Two mini-9 frames and the terminator: $21EDA, then the $21EE6 "
        "that sis_mini_anim9 names on its own. THE ONLY LONG IN THE "
        "IMAGE THAT NAMES $21EDA, which is how that frame and its group "
        "at $29B74 went unreached: the descent from the scripts and "
        "from src/ arrives at neither without this cell.",
    ),
    (
        "sis_mini_anim9",
        0x21EFE,
        0x08,
        ROM,
        "THE MODE 9 SQUASH SCRIPT, and src/mini.c had it twice: "
        "SIS_SQUASH_ANIM9 and SIS_MINI_ANIM9 were two #define of the "
        "one address $21EFE. One frame and a terminator, over the frame "
        "at $21EE6.\n"
        "TWO WRITERS, which is why it had two names: $19302 stores it "
        "as the kind 9 splat and $194BA plants it as the kind 9 "
        "sequence from $19532.",
    ),
    (
        "sis_mini_face9_still",
        0x21F06,
        0x30,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 11 frame pointers and a "
        "terminator, walked to the long at $21F32. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_face7",
        0x21F72,
        0x08,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 1 frame pointer and a "
        "terminator, walked to the long at $21F76. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_squash_anim7",
        0x21F7A,
        0x10,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 3 frame pointers and a "
        "terminator, walked to the long at $21F86. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_mini_anim7",
        0x21F8A,
        0x08,
        ROM,
        "src/mini.c assigns it to a record's cursor, which is what "
        "makes it a SCRIPT and not a frame: 1 frame pointer and a "
        "terminator, walked to the long at $21F8E. Its frames sit in "
        "the squashed-marble run the port never declared, which is also "
        "why the acid and actor runs could not be bounded from their "
        "own scripts.",
    ),
    (
        "sis_birdanim",
        0x224CA,
        0x0C,
        ROM,
        "THE LAUNCH SCRIPT $19A40 HANDS EVERY RECORD IT PLACES: $19B44 "
        "stores it into the record's +$1C. Two frame pointers and a "
        "terminator of all ones, over $22452 and $2245E. src/romdata.h "
        'had the address as a #define and called it "an address and '
        'not a table", which the walk agrees with - it is a script, '
        "and the table it heads is these two longs.",
    ),
    (
        "sis_birdflap",
        0x224D6,
        0x0C,
        ROM,
        "THE FLIGHT SCRIPT, stored into +$1C by $19C56 the way $19B44 "
        "stores sis_birdanim. Two frames and a terminator, $2246A and "
        "$22476; the tick returns to it EVERY time a script ends on a "
        "live record, so a climbing bird runs it over and over.",
    ),
    (
        "sis_birdburst",
        0x224E2,
        0x64,
        ROM,
        "THE BURST SCRIPT, stored into +$1C by $19D2A and the only one "
        "the tick switches to on an event rather than on a terminator: "
        "it goes in when $1CC62's ground rises above the bird. "
        "Twenty-four entries and a terminator over six distinct frames "
        "$22482-$224BE, the longest of the three, and it holds the "
        "first four on one frame.",
    ),
    (
        "sis_bird_catch_anim",
        0x22546,
        0x14,
        ROM,
        "THE CATCH SCRIPT, assigned to a cursor in src/birds.c. Four "
        "frames and a terminator spanning $22452-$224BE, so it draws "
        "from both ends of the bird run rather than from one stretch of "
        "it.",
    ),
    (
        "sis_enemyframes",
        0x21312,
        0x30,
        ROM,
        "THE FOUR FRAMES sis_enemy_seq NAMES, and all four of them: its "
        "13 entries resolve to exactly these slots and to nothing else, "
        "every one on the 12-byte stride. One struct sis_frame each.\n"
        "IT ENDS WHERE ITS OWN SCRIPT BEGINS, at $21342. That is the "
        "layout everywhere in this region - frames, then the script over "
        "them - and it is what bounds the block at both ends.",
    ),
    (
        "sis_acidframes",
        0x21786,
        0x1A4,
        ROM,
        "THE 35 FRAMES THE FOUR ACID SEQUENCES NAME, saturated: every "
        "slot in $21786-$21929 is named by sis_acidseq_xpos, _ypos, "
        "_yneg or _rest, and no named frame falls off the stride. "
        "Nothing here is inferred from the bytes.\n"
        "ITS TOP IS THE NEXT RUN'S BASE. $2192A begins the frames the "
        "mini face8 scripts name, which is what closes this one: reading "
        "$2192A as a script yields $FEFE0404, frame data and not a "
        "pointer.",
    ),
    (
        "sis_mini7frames",
        0x21F42,
        0x30,
        ROM,
        "THE FOUR FRAMES THE KIND 7 MINI SCRIPTS NAME, all four named "
        "and all on the stride. It starts where sis_frame_21f36 ends and "
        "stops at $21F72, which is sis_mini_face7 - frames then script "
        "again.",
    ),
    (
        "sis_birdframes",
        0x22452,
        0x78,
        ROM,
        "THE TEN FRAMES THE FOUR BIRD SCRIPTS NAME, saturated and on the "
        "stride: the launch, the flight, the burst and the catch "
        "together name every slot in $22452-$224C9. It ends at $224CA, "
        "which is sis_birdanim.",
    ),
    (
        "sis_frame_21f36",
        0x21F36,
        0x0C,
        ROM,
        "The frame kind 2 draws when the record's status is not 2, "
        "pushed STRAIGHT to $1A8D2 at $27272 rather than through a "
        "pointer. One struct sis_frame, which is where the $0C comes "
        "from: this is the descriptor itself and not a cursor to one.",
    ),
    (
        "sis_anim_22016",
        0x22016,
        0x0C,
        ROM,
        "The frame list $29CCE's flavor $0B arm requires: $2AB90 compares "
        "a drive record's +$46 against this address and runs no part of "
        "the arm unless they match, so the whole steering wall is gated "
        "on the record showing THIS animation. An identity test on an "
        "address, so the cell is the four bytes compared, on "
        "sis_frame_220ee's shape below.",
    ),
    (
        "sis_anim_220a6",
        0x220A6,
        0x0C,
        ROM,
        "The twin of sis_anim_22016 and the other half of the same wall: "
        "$2AD28 gates $29CCE's flavor $0D arm on it. The two arms are "
        "mirror images across the axes and so are their gates.",
    ),
    (
        "sis_frame_220ee",
        0x220EE,
        0x0C,
        ROM,
        "The threshold kind 6 sorts its own sprite by: $27AC4 compares "
        "the frame the record is showing against this address and picks "
        "attribute $2800 below it, $3800 at or above. An ORDER test on a "
        "frame address, so what sits there is one struct sis_frame and "
        "not the four bytes this cell used to claim.",
    ),
    (
        "sis_anim_2227a",
        0x2227A,
        0x60,
        ROM,
        "The script kind 6 tests its +$46 against to decide whether the "
        "four-object tail from sis_kind6_code is drawn at all: $27B0A, "
        "and an exact match is the only case that draws it.",
    ),
    (
        "sis_marbspawn",
        0x22706,
        0x18,
        ROM,
        "Six longs, one per level, each the address of that level's "
        "marble-spawn list. $15A1E reads the level word and $15A2C takes "
        "the long at four times it, so the index is the level zero "
        "based and the count is however many levels there are.\n"
        "THE LENGTH IS THE TABLE'S AND IT ABUTS ITS OWN DATA: "
        "$22706 plus 24 is $2271E, which is level 0's list, and that "
        "list is a lone $FF terminator. So a seventh long would be read "
        "out of level 0's own entry, and the table cannot grow without "
        "the lists moving.",
    ),
    (
        "sis_coinline",
        0x22852,
        120,
        ROM,
        "THE FIVE COINAGE LINES $28232 draws, ten records of twelve "
        "bytes: a rule and its text for each setting, INTERLEAVED at a "
        "twelve-byte stride so sis_coinrule takes the even positions "
        "and sis_cointext the odd. Declared in C as sis_coinline; "
        "`python3 tools/romcells.py --desc` compares every field with "
        "these bytes and follows each text pointer to the string.\n"
        "BOTH ENDS ARE MEASURED: the run starts at the region's first "
        "byte and sis_creditsrule begins exactly where it stops.",
    ),
    (
        "sis_creditsrule",
        0x228CA,
        12,
        ROM,
        "ONE DESCRIPTOR, SINGLED OUT BY ADDRESS, like sis_marbpath_26e "
        "below: $282AE pushes $228CA as a literal rather than reading it "
        "out of a table. It is the underline over the credit counter, "
        "blitted at $1800 and skipped on the dimmed attract page.\n"
        "WAS sis_bonusrule, renamed 2026-12-30. Its string is a "
        "fifteen-glyph rule and the line it underlines is 'CREDITS:  ', "
        "so nothing about either one is a bonus; the old name said "
        "bonus for the pair and was wrong for both.\n"
        "Twelve bytes, which is the stride of the descriptor pool it "
        "sits in: $228BE before it is sis_cointext's last entry and "
        "$228D6 after it is sis_creditsline, so both ends are held by "
        "descriptors that code cites. Column $18, row $1B, text at "
        "$22FE8.",
    ),
    (
        "sis_animempty",
        0x20C14,
        4,
        ROM,
        "A BARE $FFFFFFFF, AND POINTING A CURSOR AT IT IS HOW A RECORD "
        "IS GIVEN NOTHING TO DRAW. $12954, $1299A and $13068's mode 3 "
        "and 4 arms all store this address into the sequence fields, "
        "and every reader stops on the first long: $13362 gives up "
        "before registering anything and $132E0 answers that the "
        "sequence is spent.\n"
        "IT IS NOT A FRAME and the four bytes are the whole of it. "
        "$20C00 is sprite pixels and $20C18 begins the next cursor "
        "list, so this terminator belongs to neither; src/script.c "
        "called it a rest frame before the two neighbors were read.",
    ),
    (
        "sis_driveframes",
        0x211CE,
        48,
        ROM,
        "FOUR struct sis_frame, THE FLAVOR-3 SWEEP'S, and the three "
        "cursor lists below point at nothing else. Twelve bytes each, "
        "which is the struct's own size and what makes the four a table: "
        "$211CE, $211DA, $211E6 and $211F2.\n"
        "THE LAST ONE IS ALSO A SENTINEL. $130B2 compares the entry a "
        "wrapped cursor just consumed against $211F2 and restarts the "
        "forward list or the backward one on the answer, so the fourth "
        "frame's address is read as a value and not only followed.",
    ),
    (
        "sis_driveanim1",
        0x211FE,
        64,
        ROM,
        "A PING-PONG PAIR OF CURSOR LISTS over sis_driveframes, and the "
        "two halves are one cell because $13068 moves between them: "
        "seven longs and a $FFFFFFFF at $211FE run $211CE up to $211F2, "
        "seven and a terminator at $2121E run back down.\n"
        "WHICH WAY NEXT IS DECIDED BY THE ENTRY JUST CONSUMED, not by a "
        "direction flag: the forward half ends on $211F2 and restarts "
        "the backward one, the backward half ends on $211CE and "
        "restarts the forward one. Each restart also pauses, $130C6 "
        "adding $F to the step counter and $130D2 adding $1E, which is "
        "17 frames at the far end of the sweep and 32 at the near one.",
    ),
    (
        "sis_driveanim2",
        0x2126E,
        20,
        ROM,
        "THE SECOND CURSOR LIST A FLAVOR-3 RECORD STEPS, four longs and "
        "a terminator: $2123E, $2124A, $21256 and $21262. $12FD0 seeds "
        "the cursor at sis_drive_cursors+4 with this address and "
        "$13102 restarts it here, both as a literal, so the list has no "
        "second reader and no table of its own.\n"
        "A FLAT LOOP AND NOT A PING-PONG, unlike the cell above: it "
        "restarts unconditionally and its step counter goes back to 3 "
        "rather than being added to.",
    ),
    (
        "sis_driveanim3",
        0x212B2,
        28,
        ROM,
        "THE THIRD CURSOR LIST, six longs and a terminator, and it walks "
        "out and part way back within one list: $21282, $2128E, $2129A, "
        "$212A6, $2129A, $2128E. $13138 restarts it the same flat way "
        "sis_driveanim2 is restarted, counter back to 3.",
    ),
    (
        "sis_terrainbank",
        0x24994,
        6,
        ROM,
        "A BYTE PER RACE, the ROM bank $1A444 arms before it paints: 2, "
        "2, 1, 2, 0 and 0 for the six values the level word takes while "
        "a level is being built. $1A4E2 indexes it by that word "
        "DIRECTLY, not less one, and sign-extends the byte before "
        "handing it to $2FFB8, which turns n into a dummy read at "
        "$80080 + n * 32 - the slapstic selecting a bank. "
        "SIX AND NOT SEVEN, WHICH THE NEXT CELL SETTLED: $2499A is "
        "sis_tileword, so a seventh entry would overlap it and the map "
        "says so. The reach agrees: the builder runs from $16EC6, "
        "which $118D2 calls only while the level word is under 6, and "
        "sis_level is zero based, so the word here is 0 through 5.",
    ),
    (
        "sis_paltest_desc",
        0x22A9E,
        12,
        "ROM",
        "THE 'COLOR PALETTE TEST' BLIT DESCRIPTOR, twelve bytes whose "
        "+2 long points at the string itself at $238F0. $1A2AC is the "
        "only reference to it in the program: it belongs to the "
        "operator's palette-test screen and to nothing else.",
    ),
    (
        "sis_pressstart_desc",
        0x22906,
        24,
        "ROM",
        "THE 'Press PLAYER 1 START' PAIR, text at $23904 and a second "
        'record at $22912 for "for Next Test" that the link at +$8 '
        "reaches; mapped as one record until the chain was walked. "
        "SHARED BY THE TWO OPERATOR SCREENS and so not named for "
        "either: $1A026 inside $19FF4 pushes it and so does $1A2BC "
        "inside $1A286. Both screens paint it and then spin on bit 0 "
        "of sis_inport waiting for that button.",
    ),
    (
        "sis_gameover_desc",
        0x22AAA,
        108,
        ROM,
        "THE GAME-OVER PAGE'S FOUR DESCRIPTOR CHAINS, which $18A88 "
        "blits once per finished slot, and the span ends exactly where "
        "sis_roundlabel begins at $22B16. +$00 is a chain of SIX "
        "records, the body: 'YOU HAVE COMPLETED' and 'THE ULTIMATE "
        "RACE!' at rows 7 and 8, then four more down to row 19. +$48, "
        "+$54 and +$60 are single records with zero links, printing "
        "'FINAL' at column 4 row $16, 'SCORE:' at column $C row $18 "
        "and 'CONGRATULATIONS!' at column 6 row 2. The body goes "
        "through the WORD blitter at $142 and the other three through "
        "the GLYPH blitter at $200, which is the only thing the four "
        "differ in besides position.",
    ),
    (
        "sis_scorelabel",
        0x22B16,
        48,
        ROM,
        "FOUR BLIT DESCRIPTORS, TWO PER PLAYER SLOT, which $10504 "
        "registers at $10690 onward as the round comes up: +$00 and "
        "+$0C at banks $1C00 and $2000 for slot 0, +$18 and +$24 at "
        "$1C00 and $2400 for slot 1 and only when sis_nslots is 2. Each "
        "is a single record with a zero link. The positions are the "
        "evidence they pair off: columns 3 and $20 with rows 0 and 1, "
        "which is a label above a figure at each end of the top line. "
        "Never retired: these stay up for the whole round.",
    ),
    (
        "sis_contbonus",
        0x22B46,
        48,
        ROM,
        "TWO DESCRIPTOR CHAINS OF TWO RECORDS EACH, one per player "
        "slot, which $10504 puts up for the per-player bonus countdown "
        "and retires at $1091A. +$00 chains to +$0C and +$18 chains to "
        "+$24, each pair sitting at rows 3 and 4 of columns 3 and $17. "
        "ONE BANK PER SLOT AND NOT ONE PER CHAIN: $107D4 picks $2C00 "
        "for slot 1 and $107DC picks $2800 for slot 0, and that word "
        "goes to the register, the digits and the retire alike. "
        "THE REGISTER AT $10806 PUSHES A THIRD LONG, $5A, AND $2572 "
        "NEVER READS IT: that routine takes the descriptor at $18(SP) "
        "and the bank's low word at $1E(SP) and touches nothing above, "
        "so the port's two-argument call is the same call. "
        "It ends at $22B76, where sis_bonuspanel's own pair begins.",
    ),
    (
        "sis_chasetext",
        0x22BB2,
        372,
        ROM,
        "THE CHASE'S SEVEN TEXT CHAINS, 31 records of twelve bytes, which "
        "sis_chasetextdir heads and $181F0 walks. Declared in C as "
        "sis_chasetext; `python3 tools/romcells.py --desc` compares every "
        "field against these bytes and follows each text pointer to the "
        "string on both sides.\n"
        "BOTH ENDS ARE MEASURED AND NOT COUNTED: sis_bonuspanel runs to "
        "$22BB1 and sis_creditsdesc_a begins at $22D26, so the run is "
        "exactly what fits between two cells this map already had.",
    ),
    (
        "sis_advancedesc",
        0x22B76,
        12,
        ROM,
        '"PRESS START 1 OR START 2 TO ADVANCE" at $23128, which $11B18 '
        "puts under the high score table while it waits. The only "
        "descriptor between sis_contbonus, which ends at $22B75, and "
        "sis_bonuspanel at $22B82; src/initials.c called it DESC_A.",
    ),
    (
        "sis_bonuspanel",
        0x22B82,
        48,
        ROM,
        "TWO BLIT DESCRIPTOR CHAINS, ONE PER PLAYER SLOT, which $118D2 "
        "hands the BIOS word blitter as the bonus panel's two lines. "
        "Each chain is two records of twelve bytes: a struct "
        "bios_desc_rec, a pad byte, and a long pointing at the next "
        "record or null. Slot 0's chain sits at column 3 and slot 1's "
        "at column $16, rows 3 and 4 in both, and the text they point "
        'at is "BONUS FOR" and "TIME LEFT:" at $233AE. '
        "THE ROM HAS TWO LITERALS HERE AND NOT AN INDEX: $11944 and "
        "$11958 push $22B9A and $22B82 from two arms of a branch, so "
        "the cell covers both chains and the port picks between them "
        "the way the ROM does.",
    ),
    (
        "sis_creditsline",
        0x228D6,
        12,
        ROM,
        "THE CREDIT COUNTER'S LABEL, pushed as a literal by $282C6 and "
        "blitted at $3400, or $1400 on the dimmed page. It is drawn only "
        "when sis_coinmode is not -1, since free play has no credits to "
        "count, and $28232 follows it with a quotient at column $21 and "
        "a fraction at column $23.\n"
        "WAS sis_bonustext, renamed 2026-12-30. Its string is "
        "'CREDITS:  ', with the two trailing spaces the number lands in, "
        "and what src/coinage.c prints there is that counter divided by "
        "twelve with the remainder as twelfths: a credit and a fraction "
        "of one, the way a coin door reads mid-credit. Nothing in it is "
        "a bonus. The counter's own cell is still called sis_snd_timer, "
        "which the divide says is wrong too.\n"
        "Column $18, row $1C, text at $22FF8: the row below "
        "sis_creditsrule, the same pairing the coinage tables use. "
        "Twelve bytes, bounded by that cell before it and by the "
        "descriptor at $228E2 after it, which $14826 cites by address "
        "in turn.",
    ),
    (
        "sis_sndfaildesc",
        0x228E2,
        12,
        ROM,
        'THE "6502 NOT RESPONDING!" BANNER, and the text at $22F18 is '
        "what names it: twelve bytes on the same descriptor shape as "
        "sis_bonustext above it, column $A, row $C, pointing at that "
        "string. $14826 is its only xref and pushes it to the BIOS "
        "register service with the same $3400 destination and $28 "
        "attribute the fault banner below uses.\n"
        "WHAT PUTS IT UP IS A SOUND BOARD THAT NEVER ANSWERED. $100E0 "
        "arms sis_snd_disable at 300 and the 255 event the video "
        "service posts is the only thing that clears it, so $14810 "
        "finding the cell still set 60 frames into the boot means the "
        "6502 is dead. The loop that follows cannot end itself, which "
        "is the banner sitting there until the board comes up.",
    ),
    (
        "sis_marbpath0",
        0x2276E,
        84,
        ROM,
        "The leading tile pair of one marble path, singled out by "
        "address: $15A9A compares the spawned record's +$72 against "
        "$2276E itself and subtracts $10 from the record's +$78 when "
        "they match. An identity test on an address, like $13418's, so "
        "what the cell has to be is the address.\n"
        "THE WHOLE PATH, NOW THAT THE TERMINATOR SAYS WHERE IT ENDS. "
        "This was two bytes while the rest was unestablished: it is 20 "
        "struct sis_acid_node and the $FFFFFF after them, reached from "
        "sis_marblist1 entry 0. $15AAC reads the leading pair and "
        "nothing else here; the bytes after it are "
        "walked by whatever advances the record's +$6E, which has not "
        "been read. Sizing the cell to the pair says what is known "
        "instead of guessing an extent.",
    ),
    (
        "sis_marbrec",
        0x4009A4,
        0xF8,
        RAM,
        "The two marble records $158CC walks on a $7C stride. Both the "
        "base and the stride are the ROM's: $158CE is "
        "`move.l #$004009A4,D3`, and harvest.rhai names $4009A4 and "
        "nothing else in that frame.\n"
        "IT IS HERE BECAUSE IT WAS NOT, which is the whole point of the "
        "cell. The records were a bare #define B_MARB in board.c and "
        "nothing else, so when the port invented $400A00 for $18E6C's "
        "scratch box the overlap check had no way to notice that the "
        "address lands $5C inside record 0 - two unmapped regions "
        "cannot collide as far as this file is concerned. The box is a "
        "local now and the address is gone; the cell stays so the next "
        "one is refused.\n"
        "THE LENGTH IS THE WALK'S AND IT ABUTS BOTH NEIGHBOURS: "
        "sis_hudrec's 24 bytes end at $4009A3 and two times $7C ends at "
        "$400A9C, where sis_driverec begins.",
    ),
    (
        "sis_acthop",
        0x2255A,
        0x20,
        ROM,
        "THE MARBLE MUNCHERS' HOP, and it reads as one: 00 05 0A 0F 12 "
        "16 18 1A 1C 1D 1E 1E 1F 1F 20 20 1F 1F 1E 1E 1D 1C 1A 18 16 11 "
        "0D 08 02 FA, which rises to $20, comes back down and finishes "
        "at -6. $14A60 indexes it by the chase counter at the foe's "
        "+$27 LESS SIX and shifts the byte into the high word of +$14, "
        "where the low word is the ground sis_rground just answered - "
        "so the arc is a height above whatever the foe is standing on. "
        "ONE REFERENCE IN THE WHOLE ROM, from $14A60, which is what "
        "makes it this routine's own table rather than shared.\n"
        "THE LENGTH IS THE GATE'S REACH, not a measured extent: $14A28 "
        "accepts a +$27 of 6 through $25 and rejects both edges, so the "
        "index runs 0 through $1F and the last two bytes it can reach "
        "are the 00 00 after the arc. The pointer table at $2257A "
        "begins immediately above.",
    ),
    # $1D06A'S PEN TRIPLET TABLES, which were ONE 429-byte sis_pentab
    # cell until the four arrays that carry them got cells of their own.
    # The group is still one object in the ROM - from $24C98 the rows
    # are evenly spaced $26 apart, which is what made it a table of
    # tables rather than a dozen coincidences - but a cell that spans
    # four arrays can be carried by none of them, so sis_pentab read as
    # ADDRESS ONLY while src/rlink.c had been walking all four for
    # months. The old cell's map of the group, kept because the offsets
    # are how the arms name their rows:
    #   +$000  row selector, a byte per quarter-pen ($24C7A)
    #   +$01E  column selector ($24C98)
    #   +$04A +$096 +$0E2  the three words a row-0 triplet takes
    #   +$12E +$154 +$17A  the row 1, 2 and 3 third words
    #   +$0BC +$070 +$108  the else arm's three
    #   +$1A0  the pen map, 13 bytes for pens under $D ($24E1A)
    # Every one of them is an ADDRESS in the ROM's own instructions, not
    # a pointer cell - checked against $1D06A before this group went
    # anywhere near a board, because sis_rcaba's t65a was not.
    (
        "sis_rlink_op",
        0x24C7A,
        30,
        ROM,
        "The opcode run $1D0D4 walks: 22 live bytes and then eight "
        "$FF terminators, which the walk needs rather than merely "
        "tolerates - a `tst.b` with a `blt` is how a run shorter than "
        "four steps stops. Carried by sis_rlink_op.",
    ),
    (
        "sis_rlink_sel",
        0x24C98,
        44,
        ROM,
        "ELEVEN SELECTOR GROUPS, four bytes each, based at $24C98. "
        "$1D0A6 indexes it at 28, 32, 36 and 40, so only groups 7 "
        "through 10 are reachable, and the `+ 7` that puts them there "
        "is the ROM's own: a table indexed from 7 has eleven groups. "
        "Carried by sis_rlink_sel as [11][4]; romdata.py checks groups "
        "0, 7 and 10 against spot values so a base off by one group "
        "fails by value and not only by arithmetic.\n"
        "THIS WAS TWO CELLS. sis_rlink_selbase named the first 28 "
        "bytes and argued they should stay in the extent because "
        "nothing reads them and a transcription nothing reads cannot "
        "be caught being wrong. The generator's verify against the "
        "cartridge is that check, and it runs on every build.",
    ),
    (
        "sis_rlink_word",
        0x24CC4,
        342,
        ROM,
        "The nine word rows, 19 words each on a $26 stride. $1D072 and "
        "$1D078 hold rows 0 and 2 in registers because every opcode arm "
        "reads them; the other seven are literal bases in the arms. "
        "Carried by sis_rlink_word as [9][19], whose shape is asserted "
        "from both sides - sizeof in src/romdata.h and the stride in "
        "tools/romdata.py.",
    ),
    (
        "sis_rlink_remap",
        0x24E1A,
        13,
        ROM,
        "THE REMAP IS WHAT MAKES THE NUMBER SMALL. $1D080 compares "
        "against 12: at or under, the argument indexes these 13 bytes, "
        "which map 0..12 onto 0..6; over, six is subtracted outright. "
        "NOTHING IN THE DATA BOUNDS THE COUNT - the byte after the "
        "thirteenth is $00, a plausible entry, and widening the count "
        "passes every check romdata.py makes. The 13 comes from "
        "$1D07E's `moveq #12` instead, which leaves one number to get "
        "wrong rather than a check that cannot fail.",
    ),
    (
        "sis_tileword",
        0x2499A,
        0x40,
        ROM,
        "The word $1A668 emits for a single-word code, picked by five "
        "bits: the decoder indexes it with `(code >> 4) & $3E`, which "
        "reaches 62, so 32 words. THAT INDEXING IS THE LENGTH, not a "
        "measured extent - but $2499A + $40 lands exactly on "
        "sis_tilerun below, and two tables being adjacent is a check "
        "the reach alone does not give.\n"
        "Read off the RUNNING ROM rather than the listing: break on the "
        "decoder in attract and A0 holds $2499A after the lea at "
        "$1A678. It is NOT an argument - the caller pushes three longs "
        "and the stack past those is the caller's own locals, which is "
        "what makes it look like a fourth.",
    ),
    (
        "sis_tilerun",
        0x249DA,
        0x0A,
        ROM,
        "The word $1A668 fills a RUN with, picked by three bits. A5 "
        "after the lea at $1A67E, from the same break as sis_tileword.\n"
        "FIVE WORDS AND NOT EIGHT, AND THE MASK IS NOT THE REACH. This "
        "cell read 16 bytes and said the top half was doubtful because "
        "the self-test's Game Difficulty string starts inside them, "
        "offering two explanations and settling neither. The arm's own "
        "guards settle it. $1A668 reaches this table only when the "
        "class bits 12..10 are neither 0 nor 7 and not above 4 - "
        "$1A6CA, $1A6F8 and $1A71C in that order - and the index at "
        "$1A72C is those same bits doubled, so it can only ever be 2, "
        "4, 6 or 8. Word 0 belongs to class 0, which $1A6CA sends to "
        "the accumulator run, and words 5 to 7 to classes 5, 6 and 7, "
        "which the two arms past it take. So words 1 to 4 are read, "
        "word 0 is addressable and dead, and the string beginning at "
        "$249E4 is past the end rather than inside it.\n"
        "THE PORT IS WHAT MADE THAT ANSWERABLE. src/tile.c reaches the "
        "arm, and tests/phosphor/diff_1a668.rhai vector L1 is built to "
        "land on class 4 exactly, the boundary $1A71C's bgt decides; "
        "widening the port's test to `<` reddens it.",
    ),
    (
        "sis_chasecur",
        0x400446,
        4,
        RAM,
        "$1815A's script cursor: a LONG pointing at the current "
        "four-byte entry - x tile, y tile, speed, sound index - in "
        "the attract chase script. Read off the routine as "
        "`move.l A3,(0x00400446).l` at $18218, which is where it "
        "stores the advanced cursor. src/board_rsp.c spelled it as "
        "a literal in the $1815A context.",
    ),
    (
        "sis_chasetimer",
        0x40075A,
        2,
        RAM,
        "The word $1815A sets to 1 when its script runs out, read "
        "off `move.w #0x1,(0x0040075a).l` at $1820A. TWO BYTES and "
        "not one: the ROM writes it with move.w. It abuts "
        "sis_reccount at $40075C, which is a different cell with a "
        "different owner, and the overlap check proves the two do "
        "not run together.",
    ),
    (
        "sis_reccount",
        0x40075C,
        1,
        RAM,
        "The live-record counter $12F44's sub-op 1 decrements, and only "
        "when the record's +$1F is 6. A BYTE, decremented with subq.b, "
        "so it wraps at 0 rather than going negative. One byte and not "
        "two: $40075E beside it is the dchain flag byte, a different "
        "cell with a different owner.",
    ),
    (
        "sis_tick",
        0x400016,
        1,
        RAM,
        "The VBLANK tick: $10116 bumps it every interrupt and $28DEA "
        "CLEARS it and then spins until it comes back, which is the "
        "whole of the game's frame pacing. A byte, read and written as "
        "one, and volatile in every sense that matters - a port that "
        "lets a compiler lift the spin's read out of the loop hangs.",
    ),
    (
        "sis_bios_stamp",
        0x401F82,
        16,
        RAM,
        "THE PLAYTIME ACCOUNTING BLOCK: a timestamp long and the three "
        "counters behind it. $43D6 replaces the long at +$0 with "
        "sis_bios_ticks, takes the difference, and adds it to +$4 when "
        "bit 0 of the flag byte is set, to +$8 when bit 1 is set and to "
        "+$C always, then answers +$4. Sixteen bytes is those four "
        "longs and nothing beyond: $4416 answers +$4 as the FIRST of "
        "them, which is what says the three are a run. "
        "THE FLAG BYTE IS NOT IN HERE, and that is the awkward part of "
        "this block rather than an omission: it is $401F81, which is "
        "the last byte of sis_bios_hirec, where the high score record's "
        "unwritten pad sits. The BIOS owns both and overlays them; a "
        "caller reaches it as SIS_BIOS_HIREC_ADDR + 7. "
        "NOTHING IN THE CARTRIDGE READS THE COUNTERS, so this is the "
        "operator's accounting and not game state.",
    ),
    (
        "sis_bios_hirec",
        0x401F7A,
        8,
        RAM,
        "THE ONE HIGH SCORE THE BIOS UNPACKS INTO, and the buffer every "
        "reader of the table sees: $41D0 loads this address, $4220 writes "
        "the score there as a long and $426C the three initials at +$4, "
        "and $4286 answers the address itself. It writes no terminator, "
        "so the pad at +$7 has to be zero already; the BIOS owns the "
        "block and leaves it so. One record, overwritten by every call, "
        "which is why $11FF8 reads each entry out before asking for the "
        "next.",
    ),
    (
        "sis_bios_credits",
        0x401FF4,
        4,
        RAM,
        "THE TWO CREDIT BYTES, AT +$1 AND +$3, and they are one cell "
        "because neither is at an even address: this file's own rule is "
        "that a cell carries aligned(2), so $401FF5 and $401FF7 cannot "
        "each have one and the pair is named from the word below them. "
        "+$3 ($401FF7) IS SPENT FIRST, one at a time, while $4008's "
        "request is still positive SIGNED and the byte still non-zero: "
        "$403E is tst.b then bls, and tst.b clears the carry, so that "
        "test reduces to a zero test and $80 is spent like any other "
        "value. +$1 ($401FF5) takes whatever is left, in one "
        "subtraction narrowed to a byte at $4048, so a request over 255 "
        "wraps rather than carrying. $3F88 drains +$3 into +$1 instead, "
        "unsigned, and caps +$1 at 25; $3FF6 charges a whole game "
        "against +$1 alone. "
        "+$0 AND +$2 ARE NOT ACCOUNTED FOR. Nothing this tree has read "
        "touches either, so the span is the two bytes' alignment and "
        "not a measured record.",
    ),
    (
        "sis_bios_ticks",
        0x401FF8,
        4,
        RAM,
        "THE RUNNING TICK COUNT $43D6 DIFFERENCES against the timestamp "
        "in sis_bios_stamp. A long, from $43DE's move.l, and it abuts "
        "sis_bios_hictl at $401FFC exactly. Nothing in the cartridge "
        "writes it: the motherboard does, and the cartridge only ever "
        "sees it through $43D6's subtraction.",
    ),
    (
        "sis_bios_hictl",
        0x401FFC,
        4,
        RAM,
        "THE LONG THE BIOS CHASES FOR THE OPERATOR BLOCK, and the only "
        "way to the stored high scores: $41D6 reads it and $41DE adds "
        "$1E, so the table is thirty bytes in and five bytes an entry. "
        "The audit counters and the play-time histogram hang off the "
        "same long.",
    ),
    (
        "sis_deadman_stall",
        0x4003F4,
        1,
        RAM,
        "THE THIRD FIELD OF THE DEADMAN, beside sis_heartbeat's two: "
        "$28848 compares the counter at $4003F0 against the copy at "
        "$4003F2 and, when they agree, bumps THIS byte and reboots the "
        "board through $2822E once it passes $14. A frame that moved the "
        "counter clears it instead. $117B2's prologue clears it at boot, "
        "which is the only other writer. $4003F5 is unreferenced.",
    ),
    (
        "sis_slip",
        0x400014,
        1,
        RAM,
        "FRAMES SINCE THE MAIN LOOP LAST LOOKED. $10126, the VBLANK "
        "handler, bumps it; $11812 clears it once a pass; and $287DE "
        "reads it as part of the deadman's one test of whether exactly "
        "one frame has gone by. It is the count where sis_tick, two "
        "bytes up, is the flag, and the loop clears both together. "
        "$400015 is unreferenced.",
    ),
    (
        "sis_ram_3e4",
        0x4003E4,
        1,
        RAM,
        "A STATE BYTE THREE ROUTINES SHARE and none of them settles: "
        "$117EA clears it when the main loop arms the state machine, "
        "$1130A writes it from inside the machine itself, and $114DA "
        "reads it back and $11514 writes it again. What it selects is "
        "not known from the loop, which only clears it.",
    ),
    (
        "sis_heartbeat",
        0x4003F0,
        4,
        RAM,
        "The frame counter $28DEA bumps once a frame, at +$0, and the "
        "copy the deadman compares it against, at +$2.\n"
        "IT IS NOT A PRIVATE COUNTER, which is the thing to know before "
        "pointing a port at a byte of its own: $28788 compares the two "
        "and reboots the board through sis_deadman after 21 frames with "
        "no change. A pacer that counts somewhere else leaves the cell "
        "the deadman watches frozen, and the board resets.",
    ),
    (
        "sis_inputdbnc",
        0x4003A8,
        6,
        RAM,
        "The three bytes $2893C folds a switch sample through: the "
        "previous sample at +$0, the debounced state at +$2 and the "
        "edge mask at +$4. ONE BYTE EVERY TWO ADDRESSES - the routine "
        "reads each with a byte move at a word-aligned address, so the "
        "odd halves are not part of it. The state byte is also $28468's "
        "`fold`, whose low two bits clear bits 0 and 1 of the flag word "
        "it answers.",
    ),
    (
        "sis_effortpair",
        0x4006A8,
        4,
        RAM,
        "The two effort bytes $180BE leaves, from a slot's +$C7 at +$0 "
        "and +$C6 at +$2, which $28468 then rotates into a diagonal "
        "pair.\n"
        "THIS CELL IS THE TAIL OF A FOUR-WORD MECHANISM AND THE OTHER "
        "HALF IS ALREADY NAMED. $28468's two accumulators are $4006A4 "
        "and $4006A6, which fall INSIDE sis_dispblock - they are its "
        "+$3A and +$3C, the same words $1CC62 is handed as g6a4 and "
        "g6a6. Declaring them again as a block of their own is what the "
        "overlap assert refused, and it was right to: the four words are "
        "contiguous but the first two already belong to another "
        "routine's record, which is a thing to know before reading "
        "either one as private.",
    ),
    (
        "sis_printbuf",
        0x4006AC,
        36,
        RAM,
        "sis_printdesc's string buffer, the first of the four "
        "$28580 points its descriptors at ($28586). $286C6 copies a "
        "NUL-terminated string here a byte at a time and nothing "
        "bounds the copy, so THE LENGTH IS THE NEXT POINTER'S: "
        "sis_effortpair ends at $4006AB below and $28590's $4006D0 "
        "begins above, which makes 36 bytes the room a string has "
        "before it reaches the next buffer.",
    ),
    (
        "sis_textbuf",
        0x4006D0,
        18,
        RAM,
        "sis_textdesc's string buffer, the second of $28580's four "
        "($28590). Eighteen bytes, bounded by sis_coinstr beginning at "
        "$4006E2 - the same 18 that cell has, the two being adjacent "
        "entries in one group.",
    ),
    (
        "sis_coinstr",
        0x4006E2,
        18,
        RAM,
        "The string sis_coindesc points at, which $2859A sets up. "
        "EIGHTEEN BYTES BECAUSE THE NEXT ONE STARTS THERE: $28580's four "
        "stores name $4006AC, $4006D0, $4006E2 and $4006F4 as the four "
        "buffers' starts, so this one runs to $4006F3. The first is "
        "bounded the same way at its other end, by sis_effortpair's four "
        "bytes ending at $4006AB.\n"
        "$28232 WRITES FIVE OF THE EIGHTEEN: a space, then either three "
        "glyphs of a fraction or three more spaces, then a terminating "
        "zero. The fractions are ASCII, built a byte at a time rather "
        'than copied: "1/4", "1/3", "1/2", "2/3" and "3/4" for '
        "sis_snd_timer's remainder of 3, 4, 6, 8 and 9 twelfths, and "
        "blanks for every other remainder.",
    ),
    (
        "sis_vreg_xscroll",
        0x800000,
        2,
        HARD,
        "THE HORIZONTAL SCROLL REGISTER, and $28788 CLEARS IT EVERY "
        "FRAME: $287CC is `clr.w $800000` on the unconditional path, "
        "outside the latch arm, so nothing in this game ever scrolls the "
        "playfield sideways. The course scrolls vertically and the "
        "register is held at zero to say so.\n"
        "NAMED FROM THE HARDWARE, NOT FROM OUR OWN NOTES. "
        "machines/src/atari/system1/board.rs in the emulator decodes "
        "$80_0000 to xscroll and $82_0000 to yscroll; the transcription "
        "in our retired board.c had the pair the other way round, carrying "
        "$400002 as `.hscroll`, which is the staging cell for THIS "
        "register's neighbor. Board-fixed either way.",
    ),
    (
        "sis_vreg_yscroll",
        0x820000,
        2,
        HARD,
        "THE VERTICAL SCROLL REGISTER. $287C2 is `move.w $400002,"
        "$820000`, so what reaches it is sis_yscroll_live and nothing "
        "else: the write is unconditional and happens every frame "
        "whether or not the latch arm refreshed the staging cell. See "
        "sis_vreg_xscroll for why the axis is the hardware's word and "
        "not the old transcription's.",
    ),
    (
        "sis_hw_840000",
        0x840000,
        2,
        HARD,
        "ONE WRITER IN THE WHOLE PROGRAM, and it runs once. $100B6 is "
        "`clr.w $840000` inside the cartridge entry prologue at $100A8, "
        "between the stack mark at $400440 and the $4003B6 fill, and "
        "Ghidra finds no other reference of any kind - no read, no "
        "second write, nothing per frame.\n"
        "SO THE NAME IS THE ADDRESS, deliberately. It sits on the same "
        "0x20000 stride as sis_vreg_xscroll, _yscroll and _bank, which "
        "is suggestive and is not evidence; calling it sis_vreg_anything "
        "would claim a decode nothing here establishes, and the "
        "emulator does not model it either. A single clearing access at "
        "cold boot is all that is known, which makes it HARD - "
        "board-fixed, with no value for a caller to choose - and "
        "nothing more.",
    ),
    (
        "sis_vreg_bank",
        0x860000,
        2,
        HARD,
        "THE BANK SELECT REGISTER, which carries the playfield and motion "
        "object bank fields. $28788 writes it TWICE from the same cell: "
        "$287D2 forwards sis_pageword_live unconditionally, and $288E0 "
        "forwards sis_pageword again on the display-build arm, the same "
        "word the arm has just copied into sis_pageword_live. A port "
        "that folded the pair into one write would publish the staged "
        "value a frame early.\n"
        "THE EMULATOR DECODES THE FIELDS, not us: board.rs reads the "
        "bank as bits 3 to 5, eight banks, which is where our own note "
        "on sis_pageword gets its shape from.",
    ),
    (
        "sis_watchdog",
        0x880000,
        2,
        HARD,
        "The watchdog. $28A24 is `clr.w $880000` and any write clears "
        "it - the value does not matter, only the access. The head of "
        "this file has cited it as the archetypal HARD cell since the "
        "four kinds were written down, and it was the one that never "
        "got an entry: src/sysctl.c took it as an argument and three "
        "board contexts carried it as a `watchdog` field. Board-fixed, "
        "so there was never anything for a caller to choose.",
    ),
    (
        "sis_vblank_ack",
        0x8A0000,
        2,
        HARD,
        "THE VBLANK LATCH. $10116 opens with `clr.w $8A0000` and that is "
        "the acknowledge: like sis_watchdog above, any access clears it "
        "and the value written means nothing. src/crt0.S has written it "
        "literally since before this cell existed, in the harness's own "
        "_vblank, with the comment `ack VBLANK: any access clears the "
        "latch`; that is a hand-written .S file which includes no header "
        "and so cannot take the name, and the duplication is left rather "
        "than papered over. Board-fixed.",
    ),
    (
        "sis_stackfloor",
        0x400440,
        4,
        RAM,
        "THE DEEPEST SP EVER SEEN, AND NOTHING READS IT. $10116 compares "
        "SP against it after the frame service returns and stores SP when "
        "SP is lower; $100B0 seeds it with SP itself at boot. Those are "
        "its only two writers and the handler's own compare is its only "
        "reader, so the figure it accumulates is consumed by no code at "
        "all: it is there for somebody with a debugger. That is what "
        "makes it safe for our port to disagree with Atari's value, our "
        "interrupt frame being a different size, and it is why the "
        "differential pins the RULE - written only when SP is below it - "
        "instead of the number.",
    ),
    (
        "sis_trackball",
        0xF20000,
        8,
        HARD,
        "The trackball deltas, four bytes a player: $1AC18 reads +$1 and "
        "+$3 for player 0 and +$5 and +$7 for player 1, stepping the "
        "port by 4. The even bytes are not read. Board-fixed.",
    ),
    (
        "sis_inport",
        0xF60001,
        1,
        HARD,
        "The switch byte $2893C samples. ODD ADDRESS, which is the "
        "8-bit port sitting on the low half of a 16-bit bus, so it is a "
        "byte read and never a word one. Board-fixed.",
    ),
    (
        "sis_cornermask",
        0x24176,
        8,
        ROM,
        "The corner-bit mask $177F8 tests a tile's high nibble against, "
        "one word per direction: $3000, $6000, $9000, $C000.\n"
        "FOUR ENTRIES, AND THE LENGTH IS NOT A GUESS. Each mask is "
        "exactly the pair of corner bits that sis_cornerpair's matching "
        "entry names - corner bits being $1000, $2000, $4000 and $8000, "
        "(0,1) is $3000, (1,2) is $6000, (0,3) is $9000 and (2,3) is "
        "$C000. The two tables agreeing on all four is what bounds them; "
        "$24176 + 8 then lands exactly on sis_cornerpair below.",
    ),
    (
        "sis_cornerpair",
        0x2417E,
        0x20,
        ROM,
        "The two corner indices $177F8 probes for a tile's height, eight "
        "bytes per direction as a pair of LONGS: (0,1), (1,2), (0,3), "
        "(2,3). Each is an offset added to the level record's height "
        "stream, and the routine takes the greater of the two bytes it "
        "finds.\n"
        "Read off the running ROM, and bounded by sis_cornermask above "
        "agreeing with every pair. $2419E, just past the end, is "
        "unrelated data - $12 $12 - rather than a fifth entry.",
    ),
    (
        "sis_tilerow",
        0x400706,
        72,
        RAM,
        "THE ROW OF TILES THE SCROLL DECODES BEFORE IT PAINTS, and the "
        "one buffer between sis_frame_scroll's two halves. The paint "
        "half decodes a row into it through sis_decode_tile and then "
        "copies $24 WORDS of it into the playfield, which is where the "
        "72 comes from - it is the copy's length, not a measured "
        "extent.\n"
        "THE SECOND DECODE WRITES INTO THE MIDDLE OF IT, at "
        "sis_draw_rec's +$26 words in, which is why the buffer is one "
        "cell and not two: a row and an overlay share it. sis_blitbuf "
        "ends at $400705, immediately below.",
    ),
    (
        "sis_blitbuf",
        0x4006F4,
        18,
        RAM,
        "sis_blitdesc's string buffer, the last of $28580's four "
        "($285A4). THE LENGTH IS THE STRIDE AND NOT A MEASUREMENT: "
        "sis_coinstr ends at $4006F3 just below, and the next named "
        "address above is sis_sightcur at $40074E, 90 bytes up. The 18 "
        "here is what its two neighbors in the group are, so a longer "
        "string would have room the map does not know is taken. Widen "
        "it from a measurement if one turns up, as sis_refs's note "
        "says of its own.",
    ),
    (
        "sis_sightcur",
        0x40074E,
        4,
        RAM,
        "$264AA's EMIT CURSOR, and a pointer rather than a count: "
        "$264BA holds this address in A3 for the whole call and every "
        "append is `move.w D,(A0)+` through it followed by `move.l "
        "A0,(A3)`, three words to a triple.\n"
        "WHERE IT POINTS IS CHOSEN BY THE MODE, and the three targets "
        "are all inside a record rather than a shared buffer: $264D0 "
        "takes rec+$38 for modes 0 and 1, $264E0 rec+$2C for mode 2, "
        "and $264E8 A1+$26 for anything above, where A1 is a register "
        "the routine never sets and the caller supplies.\n"
        "IT IS LEFT PAST THE LAST ENTRY. Nothing resets it at the end, "
        "so its value after a call is the append point, which is how a "
        "reader tells how many triples were written. $264F6 clears ONE "
        "word per six-byte triple before the walk, not three.",
    ),
    (
        "sis_probebias",
        0x400988,
        4,
        RAM,
        "The long $177F8 adds to its direction argument to pick an entry "
        "in sis_cornermask and sis_cornerpair, and whose LOW WORD it "
        "separately adds to its COLUMN argument. One cell read two ways, "
        "which is why it is four bytes and not two.\n"
        "THE LOW WORD'S HALF SAID 'ROW' HERE UNTIL THE PORT WAS WRITTEN, "
        "and the two arguments are not interchangeable: $17806 bounds the "
        "first against the level header's +$18 row count and $178CC "
        "indexes sis_refs with it, while $17822 adds this word to the "
        "second, which $17828 halves to reach sis_pf_extract's column "
        "pairs. A row bound and a column extract cannot be one "
        "argument.\n"
        "$264AA is the only writer - the xrefs are one READ here, a "
        "WRITE and a READ_WRITE there. It reads ZERO throughout attract, "
        "so the bias is an untested dimension of $177F8's row: every "
        "live call there has direction and row unbiased.",
    ),
    (
        "sis_playfield",
        0xA00000,
        0x2000,
        HARD,
        "The playfield's LOW ROWS, 0 through 62 on a $80 stride, which "
        "is $4E + 62 x $80 = $1F4E for the last base and $1FCE for its "
        "end. THE CELL STOPS AT $A02000 BECAUSE THE ROW TABLE DOES: "
        "entry 63 of $1EB3A is $2400 and not $1FCE, a jump of $4B2 that "
        "lands in sis_mobram below. THE BOARD SETS THE SAME EDGE "
        "independently: its region table reads Playfield $A00000+$2000, "
        "Mob $A02000+$1000, Alpha $A03000+$1000, and one BIOS clear "
        "instruction at $0004AC writes $A01FFE as Playfield RAM and "
        "$A02000 as Motion-object RAM in the same frame. The row table "
        "and the hardware agree to the byte, which is why this cell's "
        "length is not a judgment call.\n"
        "THE OLD LENGTH WAS $3000, SPANNING THE HOLE, and the note "
        "defending it argued from `$4E + $80 x pair + $37 < $3000 holds "
        "to pair 94, so a level of up to 190 rows stays inside`. That "
        "formula assumes the $80 stride all the way and the table does "
        "not: it switches to $36 at entry 63 and ENDS at $2F9A with "
        "$FFFF, 119 entries. A level's row count was never the bound, "
        "because only a window of rows is resident at once, which is "
        "also why the stride changes. The old reasoning reached the "
        "right extent for the wrong reason and hid the hole.\n"
        "The painter writes level data here through the "
        "$1EB3A row table ($1A618) and $1CABA reads it back through the "
        "SAME table, so the terrain store and the display buffer are "
        "one thing: the walker asks what tile is painted at a position "
        "rather than keeping a second copy. Packed TEN BITS PER CELL, "
        "which the offset and shift tables settle - the field's bit "
        "position relative to a row base is (offset - 2) x 8 + 21 - "
        "shift, which comes out 0, 10, 20, 30 across the columns.\n"
        "$12174's CLEAR IS NOT THE EXTENT and never was: it covers 2048 "
        "longs, $2000, which happens to equal this cell now but for an "
        "unrelated reason. What gets CLEARED is not what gets "
        "ADDRESSED. Board-fixed; nothing can move it.",
    ),
    (
        "sis_mobram",
        0xA02000,
        0x1000,
        HARD,
        "MOTION-OBJECT RAM, the board's own region: Playfield "
        "$A00000+$2000, Mob $A02000+$1000, Alpha $A03000+$1000, Palette "
        "$B00000+$800. ONE CELL AND NOT TWO. A separate `sis_moblist` "
        "cell carving out the first $400 was an invention: there is no "
        "such boundary on the board, only a layout software puts here.\n"
        "EIGHT BANKS OF $200, not two pages. The renderer selects with "
        "bits 3 to 5 of the $860001 latch and reads four 64-word "
        "streams per bank at +$000 y, +$080 attribute, +$100 x and "
        "+$180 sequence, which is 8 x $200 = this whole region. The "
        "GAME flips banks 0 and 1 only, $A02000 and $A02200: $26E14 "
        "seeds sis_mobcur at the one bit 3 of sis_pageword selects and "
        "replays the other into it, and $1A8D2 appends through those "
        "cursors a word per sprite part.\n"
        "READ LIVE at attract frame 1100: the four cursors held "
        "$A02216, $A02296, $A02316 and $A02394, so the high page was "
        "the write page eleven entries in, and sis_mobseq read 11. The "
        "sequence stream at $A02180 read 1,2,3..9,A,A,B.. whose "
        "self-reference at index 10 is the terminator $26E14 stops on.\n"
        "SO BANKS 2 THROUGH 7 ARE ADDRESSABLE AND NEVER SCANNED, "
        "$A02400 to $A02FFF, and that $C00 is where $1EB3A's second "
        "band writes. Entry 63 of that table is $2400 and the entries "
        "run to $2F9A on a $36 stride, 119 in all, where 0 to 62 step "
        "$80 and stop at $1FCE exactly where the playfield does. The "
        "two strides are TWO ROW WIDTHS: $80 is a playfield row, 64 "
        "cells of a word, and $36 is what $1A9CC emits in a call, 44 "
        "TEN-BIT values packed into 54 bytes from 8-byte source records "
        "stepping $160 = 44 x 8 a row. Ten bits is the shared palette "
        "index, so it packs PENS; it is the pen row packer, and "
        "diff_1a9cc.rhai's `terrain strip packer` was our own name with "
        "the wrong noun.\n"
        "DO NOT TREAT THE SPARE BANKS AS FREE. Nothing here confirms "
        "the game never selects 2 through 7; that rests on the live "
        "cursors alone, and reading the $860001 latch across a level is "
        "what would settle it.",
    ),
    (
        "sis_alpharam",
        0xA03000,
        0x1000,
        HARD,
        "ALPHA RAM, the character layer. NOT MOTION-OBJECT RAM, which "
        "is what this cell said for as long as it existed, under the "
        "name sis_mobram and on the authority of "
        "docs/decomp-inventory.md ($A03000-$A03EFF, cited at lines 299, "
        "317, 318 and 807). The board's own region table reads "
        "Playfield $A00000+$2000, Mob $A02000+$1000, Alpha "
        "$A03000+$1000, Palette $B00000+$800, so motion objects end "
        "where this begins and nothing about $A03000 was ever a motion "
        "object.\n"
        "TWO THINGS ALREADY AGREED WITH THE BOARD and were read the "
        "other way. src/bios.h records `$2572 and $3520 blit into video "
        "RAM at $A03000`, and decomp-inventory.md's own line 807 puts "
        "XOR masks from $7294 in the `$A03000 region`: BLITTING "
        "CHARACTERS WITH XOR MASKS IS AN ALPHA LAYER, not a sprite "
        "list. The doc named the region wrongly and everything "
        "downstream inherited it.\n"
        "THE LENGTH IS THE BOARD'S $1000, not the $F00 of the BIOS "
        "clear. $28580's $31D0 block clear zeroes $A03000-$A03EFF and "
        "$28C7E re-clears the same span word by word, p to $77F; that "
        "is what the game CLEARS, and the last $100 is simply left "
        "alone. Sizing a cell from a clear is the same mistake "
        "sis_playfield's note warns about.",
    ),
    (
        "sis_planter_gate",
        0x400762,
        1,
        RAM,
        "The gate $19BBA tests before the planter runs. ONE BYTE, which "
        "the reader settles rather than the name: dchain.c asks "
        "`at_b(t->gate762) != 0` and pairs it with the low bits of "
        "sis_ram_010, so a wider read would take in $400763, which "
        "nothing here accounts for. board_19baa wired it as gate762.",
    ),
    (
        "sis_snd_delay",
        0x400768,
        2,
        RAM,
        "A FRAME COUNTDOWN THAT FIRES ONE SOUND. $117B2's attract loop "
        "holds the whole mechanism: `if (timer >= 0) { if (--timer < 0) "
        "{ sound($13); flags |= 4; } }`, so it ticks once a frame, fires "
        "as it crosses BELOW zero and then stays negative, which is what "
        "makes it one-shot without a separate armed bit.\n"
        "SIGNED, AND THE SIGN IS THE STATE. $1181E tests it against -1 "
        "with a signed compare before decrementing, so -1 means spent "
        "and any value from 0 up means counting. A port reading it "
        "unsigned would fire on the wrap at $FFFF instead of never.\n"
        "A WORD, because $13A0C arms it with `move.w #$3C` - sixty "
        "frames, a second - and $11338 and $105AA write it the same "
        "width. $13966 is the only routine that arms it; $10504 clears "
        "it at startup.",
    ),
    (
        "sis_snd_once",
        0x40076A,
        1,
        RAM,
        "THE ONE-SHOT SOUND FLAGS: which cues have already been asked "
        "for, so that a level does not ask twice. Three bits are "
        "reached. $13966 tests bit 0 with `btst.b #0` and sets it with "
        "`ori.b #1` around its first sound, and bit 1 around its "
        "second; $11834 sets bit 2 when sis_snd_delay above expires. "
        "Every use is a byte: btst.b, ori.b, and $105B2's clear.\n"
        "THE BITS ARE PER LEVEL, NOT PER SOUND. $13966 uses bit 0 for "
        "sound $15 on level 4 and for sound $0F on level 3, and bit 1 "
        "for $16 and $12 the same way, so the same bit guards a "
        "different cue depending on the level word. That is why it is "
        "one byte of flags and not one per sound id.",
    ),
    (
        "sis_rlinks",
        0x40076E,
        0x202,
        RAM,
        "SHARED SCRATCH, which is the first thing to know about it: "
        "$1CABA follows links here - an extent word under $1000 and at "
        "or above $800 is an index back into this table, chased until "
        "it leaves that window - and $1D06A writes its pen triplets to "
        "the SAME base, three words per quarter-pen from $1D0BC. Two "
        "routines, one buffer, used at different times.\n"
        "THE LENGTH IS THE GAP to sis_draw_frame at $400970, not a "
        "measured extent, and it has shrunk twice as cells were named "
        "above it. $1CBC4 masks its index to $7FE, which would reach "
        "far past any of those bounds, so the words actually followed "
        "must stay well below the mask. The map refusing each overlap "
        "is what keeps raising it.",
    ),
    (
        "sis_gridstep",
        0x24B3A,
        0x24,
        ROM,
        "THE STEP TRIPLES $1CABA WALKS, one per corner: three words each "
        "of a sub-step, a cell step and an output step, in two parity "
        "arms. $1CAF4 takes the even arm and $1CB00 the odd one with "
        "`lea (0x12,A6),A6`, and $12 is sizeof(row) of a [2][3] of "
        "triples rather than a second table's address.\n"
        "IT WAS TWO CELLS, sis_rstep0 and sis_rstep1, and that is what "
        "let the array be carried twice: romdata.py transcribes all 36 "
        "bytes as one sis_gridstep, so a cell covering half of it never "
        "matched the array it names and never dropped out of the "
        "extent. src/romdata.h had already reconciled them by hand, "
        "asserting sizeof against RSTEP0_LEN + RSTEP1_LEN; a sum spelled "
        "out like that is the tell that the split was the port's and "
        "not Atari's.",
    ),
    (
        "sis_chasetextdir",
        0x242AA,
        28,
        ROM,
        "The seven TEXT CHAINS $1815A asks for when the chase reaches a "
        "waypoint: $22BB2, $22BEE, $22C1E, $22C4E, $22C8A, $22CBA and "
        "$22CEA, all of them in sis_chasetext. NOT SOUND SCRIPTS, which "
        "is what the note here said and what the name said for longer: "
        "the chains are the chase's warnings - 'FINISH RACE IN THIS "
        "TIME', 'WARNING: CLIFFS!', 'AVOID DELAYS', 'BONUS FOR REMAINING "
        "TIME' and 'DANGER: MARBLE MUNCHER'. The old name came from the "
        "call that stages them, bios_stage_sound, which boot.c uses the "
        "same way for the fault descriptor.\n"
        "Named by $181F0's `movea.l #0x242aa,A0` and indexed by the "
        "waypoint's fourth byte, shifted left two at $181EE, so the "
        "entries are LONGS. Declared in C as sis_chasetextdir, an array "
        "of pointers, which is why nothing byte-compares it; "
        "check_desc_dirs follows each entry instead.\n"
        "BOTH ENDS ARE PINNED BY A NEIGHBOR AND NOT BY A COUNT. "
        "sis_spawnattr1 runs $24292 for 24 bytes and so ends exactly "
        "here, and sis_lvl3_word2 begins exactly where this stops: the "
        "seven are what fits between two cells this map already had, "
        "which is why 28 is a measurement rather than a guess.",
    ),
    (
        "sis_enemy_delay",
        0x242C6,
        0x60,
        ROM,
        "THE TYPE $29 RECORDS' DETACH DELAYS, TWO TABLES OF 24 WORDS. "
        "[0] at $242C6 is what a record's countdown STARTS at when the "
        "set is armed and [1] at $242F6 is what it RELOADS to after a "
        "detach finishes. THE WHOLE BODY IS GATED ON LEVEL 3: $186BC "
        "loads 3 and $186BE compares it against sis_level, branching "
        "past everything when it differs. "
        "$18748 names the first and $1874E writes `(0x0,A0,D0w)` to the "
        "record's +$2 as a WORD, with D0 the slot index doubled.\n"
        "THE WORD IS THE DETACH DELAY. +$2 counts down, $18498 taking one "
        "off every second frame, and at zero the enemy peels off the "
        "playfield: $184A4 sets +$8, $184AC writes $FFFF over the timer, "
        "and $1853C reloads it with 100 when the attack ends. The start "
        "table is multiples of $28 - 0, $28, $50, $78, $A0, $C8 for the "
        "first patch of twelve and the same offset by $14 for the "
        "second - so the two patches interleave rather than launching "
        "together. Read off the board at frame 7254 of all_levels the "
        "live words are those values less twelve decrements, which is "
        "what ties the table to the behavior. THE RELOAD TABLE IS "
        "TWENTY-FOUR HUNDREDS, which is the same 100 $1853C is "
        "documented above as writing, from the other side.\n"
        "TWENTY-FOUR ENTRIES EACH, NOT THIRTY-SIX, and the ROM says so: "
        "$1873C compares the index against $18 and branches past the "
        "read when it is not below, so only 0 through $17 reach either "
        "table. The records at or above $18 take a different path that "
        "reads through the delay cursor instead, into the four pairs of "
        "twelve at sis_enemy_delaypick that sis_enemy_delaysel picks "
        "between.",
    ),
    (
        "sis_enemy_delaypick",
        0x24326,
        0xC0,
        ROM,
        "THE DETACH DELAYS FOR THE IDS AT OR OVER 24, FOUR PAIRS OF "
        "TWELVE. The 36 type $29 records split at $18: the first 24 read "
        "sis_enemy_delay's two tables and the last 12 read one of the "
        "four pairs here, which $13A98 picks between. Each pair is a "
        "START half then a RELOAD half, the same two phases the fixed "
        "tables are, and the four start exactly where the reload table "
        "ends.\n"
        "THE SELECTORS SAY SO, which is why none of this is read off the "
        "values: sis_enemy_delaysel's eight longs name these eight "
        "halves, so the $30 stride, the split at twelve words and the "
        "order are all stated by the cartridge. Every value is a "
        "multiple of the same 20 the fixed tables stagger by.",
    ),
    (
        "sis_enemy_delaysel",
        0x243E6,
        0x20,
        ROM,
        "THE TWO SELECTOR ARMS, four longs each, naming the halves of "
        "sis_enemy_delaypick. THE WHOLE BODY IS GATED ON LEVEL 3: $186BC "
        "loads 3 and $186BE compares it against sis_level, branching "
        "past everything when it differs.\n"
        "WHICH ARM IS READ IS THE PHASE, not the slot: $18726 takes a "
        "byte from $13A98, $1872A shifts it left two, and $18732 stores "
        "the long from the FIRST arm into the delay cursor for the fill; "
        "$187B6 shifts the same byte again and $187BE stores the SECOND "
        "arm's long over it at the end, which is what the tick then "
        "reloads through. A port writing only one would fill correctly "
        "and leave the wrong half behind, or the reverse.\n"
        "ONE CELL AND NOT TWO because it is one [2][4] array: the arms "
        "abut, are the same width, and are indexed by the same shifted "
        "byte. They were sis_lvl3_sel0 and sis_lvl3_sel1 while what they "
        "pointed at was unidentified. Bounded by sis_lvl3_byte4 at "
        "$24406.",
    ),
    (
        "sis_lvl3_byte4",
        0x24406,
        0x24,
        ROM,
        "$186AC fills the 36 records at $401650 from six tables, and this "
        "is one of them. THE WHOLE BODY IS GATED ON LEVEL 3: $186BC "
        "loads 3 and $186BE compares it against sis_level, branching "
        "past everything when it differs. "
        "$1876E names it and $18774 writes one BYTE to the record's +$4. "
        "THIRTY-SIX ENTRIES: $187AC bounds the loop at $24 and this read "
        "sits on the path every slot takes, unlike sis_lvl3_word2's. "
        "$24406 + $24 bytes is $2442A, the next table, so the count and "
        "the abutment agree.",
    ),
    (
        "sis_lvl3_byte5",
        0x2442A,
        0x24,
        ROM,
        "$186AC fills the 36 records at $401650 from six tables, and this "
        "is one of them. THE WHOLE BODY IS GATED ON LEVEL 3: $186BC "
        "loads 3 and $186BE compares it against sis_level, branching "
        "past everything when it differs. "
        "$1877E names it and $18784 writes one BYTE to the record's +$5, "
        "the field beside sis_lvl3_byte4's. Also 36, also bounded by "
        "what follows: $2442A + $24 is $2444E.",
    ),
    (
        "sis_lvl3_word6",
        0x2444E,
        0x48,
        ROM,
        "$186AC fills the 36 records at $401650 from six tables, and this "
        "is one of them. THE WHOLE BODY IS GATED ON LEVEL 3: $186BC "
        "loads 3 and $186BE compares it against sis_level, branching "
        "past everything when it differs. "
        "$18798 names it and $1879E writes a WORD to the record's +$6, "
        "with the index doubled at $18796. Thirty-six words is $48. "
        "UNLIKE THE OTHERS THIS ONE DOES NOT ABUT: board_19baa's pairs "
        "table is at $244F6, $60 further on, so $24496 to $244F5 belongs "
        "to something nothing here reaches.",
    ),
    (
        "sis_roundcol",
        0x1D362,
        2,
        ROM,
        "A BYTE PER PLAYER SLOT, the column $10504 prints that player's "
        "round count at: $0D for slot 0 and $21 for slot 1. The twin of "
        "sis_bonuscol twelve bytes further on, which holds $0E and $21 "
        "for the bonus figure, and the pair is why neither is folded "
        "into the other: two columns that nearly agree are two tables. "
        "TWO XREFS AND BOTH ARE $10504's, at $10828 and $10892, both "
        "indexing with sis_ram_3a4 on an arm that has already ruled out "
        "-1, so the reachable subscripts are 0 and 1. The bytes after "
        "it are sis_chasetab's and are not a continuation.",
    ),
    (
        "sis_bonuscol",
        0x1D36E,
        2,
        ROM,
        "A BYTE PER PLAYER SLOT, the column $118D2 prints that player's "
        "bonus figure at: $0E for slot 0 and $21 for slot 1. The two "
        "agree with the descriptor chains at sis_bonuspanel, whose "
        "panels sit at columns 3 and $16 and whose text is 11 "
        "characters wide. ONE READER AND TWO BYTES: $119B2 is the only "
        "xref, it sign-extends the byte, and the loop it sits in is "
        "bounded by sis_nslots, so nothing can reach a third entry. "
        "The bytes that follow ($9A, $B4, $F0, $04, $9F, $84) belong "
        "to whatever comes next and are not a continuation.",
    ),
    (
        "sis_rlinkseed",
        0x1D370,
        0x84,
        ROM,
        "THE SEED FOR sis_rlinks, copied there wholesale by $11AC2: "
        "`movea.l #$0001D370,A1` against `movea.l #$0040076E,A0`, a "
        "`moveq #$41` and a word copy, so 66 words move and nothing is "
        "read on the way. That makes this a THIRD routine on that "
        "buffer, after the two its own comment names, and the one that "
        "puts something there to begin with.\n"
        "TWENTY-TWO RECORDS OF THREE WORDS, which is $1D06A's shape and "
        "not a guess: most rows read $9AB4 $F004 $9F84, and the four "
        "that differ ($BF84, $F004 and $DF84 in the third word, at rows "
        "4, 5, 6 and again at 16, 17, 18) differ only there. The last "
        "row is $00F8 $CF84 $8F84 and breaks the pattern in all three. "
        "The extent is exact rather than inferred from the stride: "
        "$1D370 plus $84 is $1D3F4, where sis_windrose_x starts.\n"
        "This is the gap sis_bonuscol's comment pointed at. It lists "
        "the bytes that follow it ($9A, $B4, $F0, $04, $9F, $84) as "
        "belonging to whatever came next, and they are this table's "
        "first record.",
    ),
    (
        "sis_windrose_x",
        0x1D3F4,
        8,
        ROM,
        "The x component of each of the eight compass directions, one "
        "SIGNED byte apiece. $25B52's `movea.l #$0001D3F4,A0` states it "
        "and the next instruction reads `(0x0,A0,D0w*0x1)`, so the index "
        "is the direction and the stride is one. Each byte is sign "
        "extended and shifted left eleven ($25B5E loads 11 into D0 and "
        "$25B60 shifts), landing in the slot's rose at +$74.\n"
        "THE LENGTH IS EIGHT AND THREE THINGS SAY SO: sis_windrose in "
        "phys.c walks `i < 8`, sis_player_rec declares rose[3][8], and "
        "this table and sis_windrose_y ABUT - $1D3F4 + 8 is $1D3FC - so "
        "a ninth byte here would be the other table's first.\n"
        "SIGNED IS THE PART A PORT DROPS. A byte with bit 4 set is a "
        "negative component and must arrive negative BEFORE the shift; "
        "shifting an unsigned byte left eleven loses it, which is why "
        "the port takes `const int8_t *`.",
    ),
    (
        "sis_windrose_y",
        0x1D3FC,
        8,
        ROM,
        "The y component per direction, read exactly as sis_windrose_x "
        "is and in the same loop: $25B66 names it, $25B6C indexes it by "
        "the same D0, and $25B74 applies the same shift of eleven. Also "
        "eight signed bytes, and it is what bounds the table above.",
    ),
    (
        "sis_rshift",
        0x1ED0A,
        0x58,
        ROM,
        "Two byte tables $1CABA indexes by its sub-cell: +$00 gives the "
        "offset subtracted from the window address, +$2C the shift "
        "applied to the long read there. $1CB40 and $1CB50 read them, "
        "and the $2C between the halves is what sets the length.",
    ),
    (
        "sis_rwindow",
        0x1EB3A,
        0xEE,
        ROM,
        "Screen offsets $1CB30 adds to the playfield base, indexed by "
        "the cell's low byte with bit 0 cleared. THE LENGTH IS THE GAP "
        "to sis_difftab at $1EC28, not a measured extent: the $FE mask "
        "at $1CB30 would reach $1EC38, eighteen bytes into that table, "
        "so either the index is bounded below $EE in practice or these "
        "two tables are one. Overlapping difftab is what the map "
        "refused, which is the only reason the question was asked.",
    ),
    (
        "sis_rbias",
        0x1ED62,
        0x40,
        ROM,
        "The bias table $1CACA reads when an extent word carries a "
        "neighbor code: $1000 means take no bias, anything else is "
        "subtracted from the corner height. Indexed by six bits of the "
        "word, so 32 entries.",
    ),
    (
        "sis_palette",
        0xB00000,
        2048,
        HARD,
        "The colour RAM $121A6 clears: 512 longs, which is where the "
        "LENGTH matters rather than only the address - the count is a "
        "fact about the hardware, not about the routine, so the loop "
        "bound comes from SIS_PALETTE_LEN. $26B10 copies 32 words to "
        "the same base. Board-fixed; nothing can move it.",
    ),
    (
        "sis_scroll_dir",
        0x400004,
        1,
        RAM,
        "THE SCROLL'S DIRECTION: $26D8A reads it, and $FF there negates "
        "sis_scroll_step before it is added into sis_yscroll_live, so the "
        "screen and every sprite move the other way. 1 is up and $FF is "
        "down; sis_frame_scroll writes one or the other at $14498 and "
        "leaves it alone on a frame that does not move.\n"
        "THE NAME WAS A SHAPE UNTIL $13EE6 WAS PORTED, because twelve of "
        "its thirteen references are inside that routine, which pins it "
        "in A3 beside sis_scroll_step in A2 and sis_scroll_pending in A4 "
        "and reads it eleven times. The port is what settled it: every "
        "read is a test for 1 or for $FF deciding which way a step is "
        "applied. $400005 stays unclaimed; nothing reads it.",
    ),
    (
        "sis_row_request",
        0x400006,
        1,
        RAM,
        "THE PAINT HALF'S REQUEST BYTE: sis_frame_scroll runs its tile "
        "decode only when this is non-zero, and clears it on the way "
        "out. The scroll half sets it when a step carries the camera "
        "across an eight-pixel boundary, which is what ties the two "
        "halves together - the move decides, the paint follows a frame "
        "behind.\n"
        "WAS THE FRONT OF sis_ram_006, a six-byte blob over $400006, "
        "$400008 and $40000A. Porting $13EE6 is what split it: the "
        "routine pins all three in address registers and the three mean "
        "different things. $400007 stays unclaimed; nothing reads it.",
    ),
    (
        "sis_scroll_armed",
        0x400008,
        1,
        RAM,
        "SET WHILE THE CAMERA IS MOVING, and the reason the scroll's two "
        "early returns are not one test: a gated frame returns at once "
        "only when this is CLEAR, and an accumulator that did not move "
        "returns only when this is clear. With it set the routine runs "
        "either way, which is how a move already under way carries on "
        "after the thing that started it has stopped asking.\n"
        "sis_frame_scroll sets it when a step is taken, and clears it "
        "when the step would carry the camera outside the level's bounds "
        "or when the remaining distance is inside a sixteen-unit margin. "
        "$1101E's state 4 saves the byte, which is all the old "
        "sis_ram_006 note claimed for it.",
    ),
    (
        "sis_scroll_step",
        0x40000A,
        1,
        RAM,
        "THE PIXELS THE CAMERA MOVES THIS FRAME, one of the three values "
        "in sis_scroll_ramp: 1, 2 or 4. sis_frame_scroll picks it from "
        "how far the camera still has to travel and then adds it to "
        "sis_yscroll and sis_camrow, negated when sis_scroll_dir is $FF. "
        "Pinned in A2 across $13EE6.\n"
        "A BYTE READ AND A WORD CLEARED. The routine compares it as a "
        "byte against the ramp's three step bytes; attractseq.c and "
        "diag.c clear it as a word, which also clears the unclaimed "
        "$40000B.",
    ),
    (
        "sis_scroll_pending",
        0x40000C,
        2,
        RAM,
        "THE DISTANCE STILL OWED, latched when the accumulator stops "
        "asking for a move and paid down a step at a time. Pinned in A4 "
        "across $13EE6, which is its only reader and writer: zero means "
        "nothing is owed, and on the frame the scan first comes up empty "
        "the routine seeds it from sis_scroll_ramp's thresholds, picking "
        "the base for the current direction and widening it by one of "
        "the two margins when the last step was 4 or 2.\n"
        "IT IS WHAT MAKES A SCROLL COAST. Without it the camera would "
        "stop the instant the players stopped pulling it.",
    ),
    (
        "sis_faultcode",
        0x40000E,
        1,
        RAM,
        "WHY THE CARTRIDGE CAME UP, as a signed byte. Two writers and "
        "they are the two ways in: $100A8 is the ordinary entry and "
        "stores -1, $100D8 is the fault gate and stores whatever D0 "
        "held, and both fall into the same seed-and-jump at $100B0. The "
        "motherboard self test at $FA0 writes it too, which is where "
        "the exception numbers come from.\n"
        "ONE READER IN THE CARTRIDGE AND IT BRANCHES THREE WAYS. "
        "$14774's blt skips the whole banner block on a negative code, "
        "$14794's bne skips the registration of sis_faultdesc on a "
        "non-zero one, and $147EA skips the matching retire, so a "
        "positive code still clears sis_master and loads the level "
        "palette while putting no message up. A BYTE, from the three "
        "tst.b that read it; the branches are signed.",
    ),
    # $10456'S CELLS. The slot reset takes no arguments and every
    # address in it is an instruction literal, so naming them is what
    # lets it be substituted at all. Each entry below says which
    # instruction establishes its WIDTH and which routines xref it;
    # none of them claims a purpose the references do not show, and the
    # addressed names follow sis_ram_006 above where there is no
    # established role to name.
    (
        "sis_drive_cursors",
        0x40044A,
        12,
        RAM,
        "THREE SCRIPT CURSORS ON A FOUR STRIDE, one per countdown in "
        "sis_drive_counts below. $13068's flavor-3 trio advances each "
        "by four when its counter expires - $130A4 `addq.l #0x4,(A1)` "
        "with A1 the first, then $130EC and $13122 on the other two "
        "absolutely - and reloads it from a literal at a -1 entry: "
        "$211F2/$2121E/$211FE for the first, $2126E for the second, "
        "$212B2 for the third.\n"
        "TWELVE BYTES BECAUSE THE THIRD ENDS AT $400455, where "
        "sis_drive_counts begins. The port spelled these six cells "
        "TWICE, as BOARD_SCRIPT's w44a/w44e/w452 and BOARD_DRIVE's "
        "p44a/p44e/p452, which is the duplication naming them once "
        "removes.",
    ),
    (
        "sis_drive_counts",
        0x400456,
        6,
        RAM,
        "THE THREE COUNTDOWNS THAT DRIVE sis_drive_cursors, and ONE "
        "BYTE EVERY TWO ADDRESSES the way sis_inputdbnc is: $1309A, "
        "$130D6 and $1310C are each `subq.b #0x1` at $400456, $400458 "
        "and $40045A, so the odd halves are not part of it. Each "
        "reloads to a small constant when it hits zero - 2 for the "
        "first (plus $0F or $1E depending which literal the cursor "
        "reloaded), 3 for the other two.",
    ),
    (
        "sis_ram_45c",
        0x40045C,
        2,
        RAM,
        "One word $13272 derives from a flavor-$19 record's cursor "
        "distance: `(cursor - head) >> 3` put through the word, then "
        "re-read at $13278 and multiplied by $90. A word because all "
        "three accesses are `move.w`. What reads it afterwards is not "
        "established, so the name says where it is and no more; "
        "board.c reached it as B_F45C.",
    ),
    (
        "sis_palcyc_phase",
        0x40045E,
        1,
        RAM,
        "The palette cycle's phase, counting 0..5. $26D6A steps it "
        "each time the prescaler beside it wraps, $26D6C wraps it with "
        "a signed inclusive `cmpi.b #5; ble`, and $26D74 sign-extends "
        "it and adds 12 to make the set number it hands $26B66. So the "
        "sets it cycles are 12 through 17. A byte: every access is a "
        "byte op, and $1059C seeds it with `clr.b`.",
    ),
    (
        "sis_palcyc_pre",
        0x400460,
        1,
        RAM,
        "The palette cycle's prescaler, counting 0..6, so the phase "
        "beside it steps once every seven calls. A NEGATIVE VALUE "
        "DISABLES THE WHOLE CYCLE: $26D5A is `tst.b` followed by "
        "`blt`, and $105A2 is `move.b #$FF,($400460).l`, so the round "
        "prep switches the cycling off by writing -1 rather than by "
        "clearing a separate flag. Five routines seed it and only "
        "$26D4E steps it.",
    ),
    (
        "sis_respawn_x",
        0x400462,
        4,
        RAM,
        "The x the respawn search settles on, a long: $262C2 and "
        "$2635A both write it with `move.l`, and $25928 reads it back "
        "as the long $2591A shifts into a slot's pos_x. Ten xrefs "
        "across five routines - $2591A, $262B2, $2637A, $17934 and "
        "$251DE - so it is a real handoff cell and not scratch. The "
        "value written is a TILE INDEX TIMES 8 PLUS 4, which is the "
        "tile's centre; boardrespawn.c wired it as `.g462`.",
    ),
    (
        "sis_respawn_y",
        0x400466,
        4,
        RAM,
        "The y twin of sis_respawn_x, written by the same two "
        "instructions one after the other and read by the same "
        "$2591A. `.g466` in the wiring.",
    ),
    (
        "sis_prox_idx",
        0x40046A,
        4,
        RAM,
        "Which record the proximity scan hit, a long: $17CB8 writes it "
        "three times - once per array it sweeps, players then marbles "
        "then type 4 - through an address register, `move.l D0,(A2)`. "
        "THREE WRITES AND NO READ in the whole cartridge, which reads "
        "as a witness the caller is expected to look at rather than "
        "something the scan itself consumes; $17CB8 answers WHICH "
        "array through its return value, so the index is the only way "
        "to learn which entry. `.idx` in the wiring.",
    ),
    (
        "sis_respawn_attr",
        0x400472,
        1,
        RAM,
        "The spawn attribute the respawn search found, one byte: "
        "$262BA holds the address in A4 and $262CE writes $FF through "
        "it, $2636A copies the table entry's third byte in, and "
        "$262DA tests it against $FF to decide whether the search "
        "already succeeded. $FF IS THE SENTINEL, which is why the "
        "routine clears it before searching and the caller tests it "
        "after. $2591A copies it to the slot's +$1B, the same byte the "
        "spawn list carries, which players.h calls region. THIS CELL "
        "KEEPS ITS OWN NAME because attr is what it holds: the third "
        "byte of whichever table entry the search settled on. It is the "
        "region's SEED and not the region, which is the distinction "
        "$1365C draws by overwriting +$1B on every crossing while "
        "nothing writes here again. The retired records.h called the "
        "field spawn_attr, as this note did. `.g472` in the wiring.",
    ),
    (
        "sis_scroll_margin",
        0x1F1D4,
        4,
        ROM,
        "THE TWO WIDENINGS THE SCROLL'S RAMP USES, 16 and 48, read only "
        "by sis_frame_scroll and read as WORDS. Going up it subtracts "
        "them from sis_rowbound's 72 to get the step-4 and step-2 "
        "thresholds; going down it adds them to the 168. sis_rowbound's "
        "note already called these a different pair from its own, and "
        "the port is what gave them a reader.",
    ),
    (
        "sis_rowbound",
        0x1F1D0,
        4,
        ROM,
        "The screen rows a respawn band may be centered on, two words: "
        "$17992 is `cmp.w (0x1f1d0).l,D7w` against the low one and "
        "$1797C the same against $1F1D2, and $17934 clamps the other "
        "slot's trail row between them before widening it into a band. "
        "72 and 168. FOUR BYTES AND NOT TWO because the pair is read as "
        "a pair: $13EE6 reaches the same two words eight times. The "
        "words at $1F1D4 and $1F1D6 are 16 and 48 and are a DIFFERENT "
        "pair, so the cell stops before them.",
    ),
    (
        "sis_spawnattr0",
        0x24262,
        24,
        ROM,
        "Six per-level pointers to $FF-terminated lists of spawn attrs "
        "acceptable to PLAYER SLOT 0, indexed by the level word times "
        "four: $17A46 is `movea.l #0x24262,A0` and $17A4C indexes it. "
        "$17934 asks two questions of the list it picks, one about the "
        "other slot's region and one about a candidate's own attr. "
        "24 bytes is six longs and stops at $2427A, where two of the "
        "lists themselves begin; the rest live below $24262.",
    ),
    (
        "sis_spawnattr1",
        0x24292,
        24,
        ROM,
        "The sis_spawnattr0 twin for SLOT 1, reached by $17A34's "
        "`movea.l #0x24292,A0`. Levels 0, 1, 4 and 5 hold the same "
        "pointers as slot 0's table and only levels 2 and 3 differ, "
        "which is why there are two tables rather than one: $2427A and "
        "$24284 are slot 1's own lists for those two levels and nothing "
        "else points at them.",
    ),
    (
        "sis_respawntab",
        0x1EF1A,
        24,
        ROM,
        "Six per-level pointers to respawn-point lists, indexed by the "
        "level word times four: $262EE is `movea.l #0x1ef1a,A0` and "
        "$262F4 indexes it. Each list is (tile_x, tile_y, attr, pad) "
        "on a four-byte stride terminated by an $FF first byte, and "
        "both $262B2 and $2637A walk it from the terminator BACKWARDS "
        "to the entry before the base. 24 bytes is six longs and ends "
        "exactly at $1EF32 where sis_ringoffs begins, which is the "
        "same two-tables-meeting evidence sis_dsttab and sis_rectab "
        "give each other. NOT the per-level spawn lists at $22706 - "
        "those are a different table for a different walker.",
    ),
    (
        "sis_ram_75e",
        0x40075E,
        1,
        RAM,
        "One byte $13252 sets to 1 when a flavor-6 record's +$25 tick "
        "reaches $1E, and $129D0 clears. A byte because both are "
        "`move.b`; what consumes the flag is not established.",
    ),
    (
        "sis_bounce_x",
        0x400666,
        1,
        RAM,
        "The X reflect request $29CCE raises and $121B8 consumes, one "
        "byte: every writer is `move.b #1` and every reader a `tst.b`. "
        "$29CCE's own tail is the proof of what it MEANS - when this "
        "byte is set it restores pos_x from sis_save_x and negates the "
        "velocity's x long, which is a bounce off a wall perpendicular "
        "to X. $121B8 clears both this and sis_bounce_y before each "
        "leaf and calls $1BAB2 when either came back set.\n"
        "THESE TWO WERE THE PATTERN FOR THE REST OF THE RUN. The note "
        "here used to justify them against a sis_dispblock that claimed "
        "the sixty-two bytes above, saying $400668 and below were not "
        "its. That block is gone: the whole of $400666 to $4006A7 is "
        "individually named now, because the access widths say Atari "
        "declared it as a run of globals, and these two are simply the "
        "first of them. src/records.h carries the reconstruction.",
    ),
    (
        "sis_bounce_y",
        0x400668,
        1,
        RAM,
        "The Y twin of sis_bounce_x, and the same evidence: $29CCE "
        "restores pos_y from save_y and negates the velocity's y long "
        "when it is set. Several of $29CCE's cases raise BOTH, which is "
        "a corner rather than a contradiction.",
    ),
    (
        "sis_ram_760",
        0x400760,
        1,
        RAM,
        "A byte, and seven xrefs agree on the width: $10596, $187C2 and "
        "$18814 write it with `move.b` and $1846A, $18708, $187CC and "
        "$18830 read it the same way. $186AC both reads and writes it, "
        "which reads as a latch that routine owns. $1881C gates its "
        "whole body on this byte being non-zero AND the level word "
        "holding 3, so whatever arms it is level-3 state; "
        "boardrespawn.c wired it as `.go` from $186B0 before it had a "
        "name. What it MEANS is not established - the name says where "
        "it lives, and the readers say it is one byte.",
    ),
    (
        "sis_enemy_delaycur",
        0x400764,
        4,
        RAM,
        "THE DELAY CURSOR: the long $18732 and $187BE store a selector's "
        "pointer into, and $18566 reads back to reload a detached "
        "record's countdown. It is a POINTER VARIABLE Atari's linker put "
        "here, which is why the cell holds an address rather than a "
        "count.\n"
        "IT WAS DELETED AND THAT WAS THE BUG. 1149d92 replaced the cell "
        "with a free-standing C pointer of the same name, on the "
        "reasoning that nothing read $400764 any more. ATARI'S OWN CODE "
        "READS IT: every gate that plants $1844A or $186AC runs a "
        "routine that fetches the cursor from this address, so with the "
        "cell gone the planted leg read a cell nothing wrote and "
        "check-effects 1844A reported three records' delay bytes "
        "differing. The cell is the shared ground between the two "
        "legs.\n"
        "WHAT IT POINTS AT IS OURS NOW, not $24326: our $186AC stores "
        "the address of sis_enemy_delaypick's half, so Atari's planted "
        "reader indexes into our array and gets our values. That is what "
        "makes the arrays and the planting agree.",
    ),
    (
        "sis_master",
        0x400390,
        2,
        RAM,
        "THE MASTER WORD, and the port has spelled it eight different "
        "ways without ever naming the cell: board.c's B_MASTER, "
        "machine.h's w390 twice, `master` twice and `attract` once, "
        "board_rsp.c's `.state`, and delay.h's prose. Those names "
        "disagree because the cell does two jobs at once - $1101E "
        "dispatches the whole machine on it, and $17F84 reads it as "
        "`is this ATTRACT`, comparing against 1 to send the player "
        "slot to the chaser instead of the trackball. Both are the "
        "same state number; attract is one of its states.\n"
        "TWO BYTES, from $17F84's `cmp.w (0x00400390).l,D0w`, and "
        "$400392 below sis_level is left unclaimed because nothing "
        "establishes it.",
    ),
    (
        "sis_nslots",
        0x400396,
        2,
        RAM,
        "The active slot count, and the most-read cell in this map: 67 "
        "references, written by $1464A at $146F6, $11452 at $1153C and "
        "$28972, and compared against a loop counter by routine after "
        "routine - $10456 at $10472 is one. The port has always spelled "
        "it, as board.c's B_F396 and as `count_addr`, `count` and "
        "`nslots` in six contexts; this names the cell those agree on. "
        "Two bytes because every access is a word and sis_level's "
        "two below it end at $400395.",
    ),
    (
        "sis_ram_398",
        0x400398,
        1,
        RAM,
        "One byte $10456 derives at $104E4 from $4003DC masked with "
        "$30, and the round driver $10504 then reads at $10AD4 and "
        "rewrites at $10B12. A byte because $104E4 is a move.b; no "
        "wider claim is supported, and sis_score_request sits at "
        "$40039C.",
    ),
    (
        "sis_countdown",
        0x40039E,
        6,
        RAM,
        "The global bonus countdown: a struct sis_timer, which is a "
        "seconds word and two prescalers. SIX BYTES FROM TWO "
        "DIRECTIONS - $28A96 hands $40039E to $28C38, which reads a "
        "word at +$0 and bytes at +$2 and +$4, and the same routine "
        "writes $FF to $4003A2 when the clock expires, which is this "
        "record's +$4 and that type's stop value. The length is also "
        "what the map had left: sis_ram_3a4 begins exactly here plus "
        "six. Also read by $10D7A, $147D8 and $11D0A and written by "
        "the three round drivers that own those.",
    ),
    (
        "sis_ram_3a4",
        0x4003A4,
        1,
        RAM,
        "Set to -1 by $10456 at $104B8 and then owned by the round "
        "driver: nine reads in $10504 and a write at $10FA4, plus one "
        "read in $1365C. The -1 start is what makes it read as an "
        "index with a none state, but the references do not establish "
        "more than that. A byte, from $104B8's move.b.",
    ),
    (
        "sis_ram_3ba",
        0x4003BA,
        1,
        RAM,
        "Cleared by $10456 at $104C0 and otherwise entirely $121B8's: "
        "it reads and read-writes it three times over, at $1255A, "
        "$12566 and the two pairs after. A byte, from $104C0's clr.b; "
        "sis_snd_disable's two end at $4003B9 and sis_dlist starts at "
        "$4003BC.",
    ),
    (
        "sis_ram_3dc",
        0x4003DC,
        2,
        RAM,
        "Read by $10456 at $104DA and by $10504 twice, and written by "
        "$1464A at $1489E. A word, from that write's `move.w`.\n"
        "THIS WAS A SIX-BYTE CELL CALLED TWO, and the third word is what "
        "corrected it: sis_coinmode at $4003DE is read three times by "
        "$28232 and twice by $1464A, which is more traffic than either "
        "word named here. The gap is still exactly accounted for, which "
        "is what the old note was for: sis_dlist's 32 bytes end at "
        "$4003DB and sis_attract_count begins at $4003E2, so $4003DC "
        "through $4003E1 is three words and all three are now named.",
    ),
    (
        "sis_coinmode",
        0x4003DE,
        2,
        RAM,
        "THE COINAGE SETTING, 0 through 3, or -1 for free play. $1464A "
        "reads operator option $0B through the BIOS at $1486A, masks the "
        "answer to a byte and stores it here; $E0 or more means the "
        "option is unset, and then both this word and sis_snd_timer "
        "become -1. Otherwise only the low two bits are kept, so the "
        "stored value is 0 to 3.\n"
        "$28232 USES IT AS A TABLE INDEX, one past itself: `(this + 1) * "
        "4` picks a long out of sis_coinrule and the same long out of "
        "sis_cointext, which is why those tables have FIVE entries for "
        'four settings. Free play is entry 0 and reads "FREE PLAY"; '
        'setting 0 is entry 1 and reads "1 COIN PER PLAY".\n'
        "A word, and read signed: $14876 is `cmpi.w #$E0` with `blt` and "
        "$2829E compares it with -1 before deciding whether a bonus line "
        "follows.",
    ),
    (
        "sis_ram_3e0",
        0x4003E0,
        2,
        RAM,
        "Cleared by $10456 at $104C6 and read, written and read-written "
        "by $10504 at $107B4, $10F2A and $10F4E. The third word of what "
        "used to be a six-byte sis_ram_3dc; see that cell for the gap it "
        "accounts for.",
    ),
    (
        "sis_ram_3e8",
        0x4003E8,
        1,
        RAM,
        "Set to 1 by $10456 at $104D2, read by $11B18 at $11B66 and "
        "written by $1101E at $113FE - three references and no more. A "
        "byte, from $104D2's move.b; sis_snd_timer starts at $4003EA.",
    ),
    (
        "sis_ram_654",
        0x400654,
        6,
        RAM,
        "The three bytes $10456 clears at $104EC, $104F2 and $104F8, "
        "two apart, and the span ENDS WHERE sis_tsearch_bounds BEGINS "
        "at $40065A - which is where the 6 comes from rather than from "
        "the three writes alone. $400654 is also read-written by "
        "$16A20 at $16B1C and read by $1101E at $1125A.",
    ),
    (
        "sis_ram_010",
        0x400010,
        4,
        RAM,
        "Cleared as a LONG by $10456 at $104CC, which is where the 4 "
        "comes from. Read seventeen times, almost all of them from the "
        "BIOS-region routine at $FA0, and once by $13EE6 at $1411C "
        "where it is masked with 7 - so the low three bits are a flag "
        "set the BIOS and the cartridge share. The scroll bytes below "
        "it end at $40000B.",
    ),
    (
        "sis_lvlrec",
        0x400474,
        4,
        RAM,
        "The long holding the level record's address. Read by the "
        "painter to reach the height streams at record + $20, and by "
        "$1AA38 to reach the key table - which is why it was .lvlrec "
        "in one context and .keyptr in another, two names for one "
        "place, and exactly where two pieces of code can disagree "
        "about what is supposed to be there.",
    ),
    (
        "sis_supmask",
        0x40066A,
        1,
        RAM,
        "The 8-bit support mask $1C676 builds and $160F6, $1706C and "
        "$1B5C2 ride. $1C676 sets one bit per candidate with eight "
        "separate ORs and clears the byte with `move.b` at $1C6A6, so "
        "the width is the instruction's. Bits 1,2,4,8 mark a candidate "
        "that is strictly BELOW the other three in its group of four "
        "grid words and bits $10 to $80 one strictly above, which is "
        "why the two halves write the same four heights.",
    ),
    (
        "sis_dir0",
        0x40066C,
        1,
        RAM,
        "First of four direction codes, one per edge of the tile under "
        "the marble, paired with sis_height0. $1C676 writes 1 or 3 "
        "from a pair of grid comparisons and adds 1 when a third is "
        "equal, so the live values are 1 through 4; $160F6 rides it as "
        "`nonzero and below 3`. A byte: every write is `move.b` and "
        "every read a byte read. THE FOUR ARE SEPARATE VARIABLES, NOT "
        "AN ARRAY - they sit at stride 2, which is a compiler aligning "
        "four char globals, where `char dir[4]` would have packed them "
        "adjacent at +$02 through +$05.",
    ),
    (
        "sis_dir1",
        0x40066E,
        1,
        RAM,
        "The second direction code, paired with sis_height1. See "
        "sis_dir0 for the shared evidence.",
    ),
    (
        "sis_dir2",
        0x400670,
        1,
        RAM,
        "The third direction code, paired with sis_height2.",
    ),
    (
        "sis_dir3",
        0x400672,
        1,
        RAM,
        "The fourth direction code, paired with sis_height3.",
    ),
    (
        "sis_height0",
        0x400674,
        2,
        RAM,
        "The first of EIGHT height words, one per candidate $1C676 ranks around the tile under the marble. It pairs with sis_dir0, the edge this height belongs to.\n"
        "THEY ARE EIGHT VARIABLES AND NOT AN ARRAY, which is what earns eight rows. $1C676 normalizes them at $1CA66 through $1CAAE as eight separate `sub.w` against eight absolute addresses, RELOADING sis_norm into A5 before every one; an array would be one `sub.w D0,(A4)+` under a dbra. $160F6 picks among them with a cascade of comparisons on the support bit rather than an index, and sis_support names its locals h74 through h82. The only indexing anywhere was OURS, a SIS_DISP_HEIGHT macro and a `+ i * 2` in test_slots.c, both written from a cell that claimed an array nothing in the ROM walks.",
    ),
    (
        "sis_height1",
        0x400676,
        2,
        RAM,
        "Height word 1, paired with sis_dir1. See sis_height0 for why these are eight cells.",
    ),
    (
        "sis_height2",
        0x400678,
        2,
        RAM,
        "Height word 2, paired with sis_dir2. See sis_height0 for why these are eight cells.",
    ),
    (
        "sis_height3",
        0x40067A,
        2,
        RAM,
        "Height word 3, paired with sis_dir3. See sis_height0 for why these are eight cells.",
    ),
    (
        "sis_height4",
        0x40067C,
        2,
        RAM,
        "Height word 4, the candidate support bit $10 marks. $1C676 writes it from whichever of two grid words wins its comparison, so the bit says WHICH won and this says how high.",
    ),
    (
        "sis_height5",
        0x40067E,
        2,
        RAM,
        "Height word 5, the candidate support bit $20 marks. $1C676 writes it from whichever of two grid words wins its comparison, so the bit says WHICH won and this says how high.",
    ),
    (
        "sis_height6",
        0x400680,
        2,
        RAM,
        "Height word 6, the candidate support bit $40 marks. $1C676 writes it from whichever of two grid words wins its comparison, so the bit says WHICH won and this says how high.",
    ),
    (
        "sis_height7",
        0x400682,
        2,
        RAM,
        "Height word 7, the candidate support bit $80 marks. $1C676 writes it from whichever of two grid words wins its comparison, so the bit says WHICH won and this says how high.",
    ),
    (
        "sis_save_x",
        0x400684,
        4,
        RAM,
        "The x of the position to put back on a bounce, a long. $14966 "
        "writes the triple at $14B74 before the chase moves a foe and "
        "reads it back at $14BAA to UNDO the move when the ground "
        "changed under it, $121B8 writes it at $121EA, and $2648C "
        "copies all three into a record's +$C, +$10 and +$14 - which "
        "is what says they ARE pos_x, pos_y and ground. Nine routines "
        "reach them, $29CCE four times.",
    ),
    (
        "sis_save_y",
        0x400688,
        4,
        RAM,
        "The y twin of sis_save_x, restored by the same routines.",
    ),
    (
        "sis_save_gnd",
        0x40068C,
        4,
        RAM,
        "The ground of the saved position, the third long $2648C "
        "copies back into a record's +$14.",
    ),
    (
        "sis_pub_x",
        0x400690,
        2,
        RAM,
        "The x of the point whose ground is being queried, in eighths "
        "of a tile. $13334 writes a record's pos_x whole into it, "
        "$1BB28 writes an enemy record's +$4 shifted left 3, and $1BB50 "
        "splits it into sis_tile_x and sis_sub_x. A word: every access "
        "is `move.w`, and board.c observed the address as B_G690.\n"
        "THE NAME IS THE PORTER'S, not Atari's, and "
        "project-sisyphus-oeb4 carries the rename of the whole pub "
        "family; it is kept here so this split stays mechanical.",
    ),
    (
        "sis_pub_y",
        0x400692,
        2,
        RAM,
        "The y twin of sis_pub_x, board.c's B_G692.",
    ),
    (
        "sis_norm",
        0x400694,
        2,
        RAM,
        "The reference height subtracted from all eight of "
        "sis_height0 through sis_height7. $1BAB2 writes it at $1BADE and seven routines "
        "read it, $121B8 three times. A word.",
    ),
    (
        "sis_tile_x",
        0x400696,
        2,
        RAM,
        "The tile the queried point falls in: sis_pub_x arithmetic "
        "shifted right 3 by $1BB50 at $1BB78. Eighteen references, the "
        "widest-shared word in the group - $1CABA, $1BAB2, $160F6, "
        "$121B8, $1B5C2 and $29CCE among them. A word.",
    ),
    (
        "sis_tile_y",
        0x400698,
        2,
        RAM,
        "The y twin of sis_tile_x, written by $1BB50 at $1BB86.",
    ),
    (
        "sis_prev_tile_x",
        0x40069A,
        2,
        RAM,
        "The tile the marble was in BEFORE the move. $121B8 is the "
        "only writer, at $1220C, in the same routine that saves the "
        "position at $121EA, and $160F6 reads it at $16130 only to "
        "take `this minus sis_tile_x` and test the difference against "
        "1 and -1. $1B5C2 and $29CCE read it the same way. $1365C DOES "
        "NOT: it compares this cell whole against a boundary record's "
        "own tile byte, so the pair is a POSITION there and the earlier "
        "claim that every reader differences it was wrong.",
    ),
    (
        "sis_prev_tile_y",
        0x40069C,
        2,
        RAM,
        "The y twin of sis_prev_tile_x, differenced against sis_tile_y.",
    ),
    (
        "sis_sub_x",
        0x40069E,
        2,
        RAM,
        "Where inside its tile the queried point sits, 0 to 7: "
        "sis_pub_x masked with 7 by $1BB50 at $1BB5A. $1CC62 "
        "multiplies it by a gradient to interpolate the ground, and "
        "$160F6 uses it as an index. A WORD whose low byte is read on "
        "its own: sis_tilttab is indexed by $40069F, the odd half of "
        "this cell, which is what a byte index into a word costs on a "
        "big-endian machine.",
    ),
    (
        "sis_sub_y",
        0x4006A0,
        2,
        RAM,
        "The y twin of sis_sub_x, whose low byte at $4006A1 indexes "
        "sis_tilttab the same way.",
    ),
    (
        "sis_slope",
        0x4006A2,
        2,
        RAM,
        "Which triangular half of the tile the point is in: $1BB50 "
        "sets it to 1 at $1BB8C and clears it at $1BBA2 on `sub_y "
        "below sub_x`, splitting the tile along its diagonal. $1CC62 "
        "is the only reader and picks a different pair of gradients "
        "for each half.\n"
        "A WORD, AND IT WAS MODELED AS A BYTE. The writes are `move.w "
        "#1` and `clr.w`, so value 1 is the bytes 00 01 and a byte "
        "read of $4006A2 is the ZERO half. The ports were right by "
        "accident: all of them reach it as an address and spell the "
        "width themselves, slots.c with wr_be16.",
    ),
    (
        "sis_gdelta_0",
        0x4006A4,
        2,
        RAM,
        "The first of two ground gradients $1CC62 writes, chosen by "
        "sis_slope from four corner heights of the grid at $401C28, "
        "then multiplied by sis_sub_x to interpolate. $25DF6 and "
        "$28468 also reach the pair.",
    ),
    (
        "sis_gdelta_1",
        0x4006A6,
        2,
        RAM,
        "The second gradient, multiplied by sis_sub_y. $4006A7 is the "
        "end of the run: $4006A8 begins the slot and effort code's "
        "own set - $11B18, $180BE, $17F66 and $28468.",
    ),
    (
        "sis_tilttab",
        0x23D40,
        10,
        ROM,
        "The slope magnitudes $1706C adds to a marble's velocity: five "
        "words descending by $400, $3000 down to $2000. Loaded into A3 "
        "as a long immediate at $17078 and indexed FOUR WAYS from one "
        "base - by each of the two sub-tile bytes at $40069F and "
        "$4006A1, and by each one's complement against 7 - which is why "
        "the entry reads it through a register rather than absolutely "
        "like every other cell it touches.\n"
        "THE LENGTH IS MEASURED FROM ABOVE, and it is the reason this "
        "cell is worth writing down. An index of 0 to 7 would want "
        "eight entries, and diff_1706c.rhai's header says eight - but "
        "$23D4A begins a table of LONG POINTERS with a reader of its "
        "own, $17360 inside $17346, so the words cannot run that far. "
        "Five is what fits, and the run of $400 steps stopping at "
        "$2000 agrees with it. The gates that follow each load admit "
        "only indices 0 to 3; index 4 is loaded and then discarded; "
        "anything above reads into those pointers. THE PORT NO LONGER "
        "DOES THE SAME: carrying the table made an out-of-range index "
        "undefined in C, so src/tilt.c bounds it and reads inside the "
        "gate. diff_1706c retired eight vectors for this, and its own "
        "note says why they could not survive - the indices they "
        "reached spanned five declarations, so they pinned Atari's "
        "data order and not the routine.",
    ),
    (
        "sis_score_request",
        0x40039C,
        1,
        RAM,
        "The score-upload request byte: $28608 ORs in the bit its slot's "
        "+$19 names, one per player, and $28624 reads it as the request "
        "to upload. board.c already called it the request byte and "
        "spells it .flag in the uploader's context.",
    ),
    (
        "sis_attract_count",
        0x4003E2,
        1,
        RAM,
        "The byte naming how many ten-byte drifting-marble records "
        "$18DCA walks: three in the attract state machine's state 2, "
        "six on the high score entry $11B18 runs, and 28 on the "
        "congratulations screen $18A88 draws. $26F3E reads the same "
        "cell as its nosort flag; both readings are board-confirmed in "
        "their own routine, and whether the cell is dual-purpose or one "
        "of the names is loose is not settled. Nothing depends on "
        "settling it, and naming it once is what stops a third reading "
        "arriving as a third literal.",
    ),
    (
        "sis_snd_timer",
        0x4003EA,
        2,
        RAM,
        "The word $288F8 thresholds to pick one of three sound "
        "ids: 24 and over asks for $67, 12 to 23 for $65, under 12 for "
        "$61, compared SIGNED. Two bytes because the ROM reads it as a "
        "word; it sits two cells above sis_snd_disable, which $158AC "
        "tests on the way past.\n"
        "IT IS COUNTED IN TWELFTHS, and a SECOND reader settles that: "
        "$282CE divides this same word by 12 and renders the quotient "
        "and the remainder as a banner reading N and N-twelfths - "
        "src/slots.c, sis_28232. Two independent readers both treating "
        "12 as the unit is what makes the unit real, and $288F8's "
        "thresholds are 24 and 12, which is two units and one. "
        "SO THE NAME IS THE UNSETTLED PART: a quantity the banner "
        "SHOWS is not obviously a timer, and nothing here establishes "
        "what it counts. Kept as sis_snd_timer because the sound "
        "threshold was the first reader found, not because it is "
        "right.",
    ),
    (
        "sis_refs",
        0x400478,
        320,
        RAM,
        "The reference words $18FD0 expands the level header's +$0C "
        "run-length stream into. FOUR NAMES FOR ONE PLACE before this "
        "entry, which is the duplication ramaudit counts: .refs in "
        "board_build, .sums and .extb in board_rsp.c, and .lanes in "
        "slots.h. THE LENGTH IS MEASURED rather than proven: the stream "
        "the attract level reaches sums to 160 words, read off the "
        "stream at $18FD0's entry without letting it run. A later level "
        "may expand further, and the room for it is there - the next "
        "work-RAM address anything names is $400662 - so widen this "
        "with a measurement, not a guess, if one turns up.",
    ),
    (
        "sis_pageword_live",
        0x4003AE,
        2,
        RAM,
        "THE PAGE WORD THE HARDWARE IS SHOWING, the latched twin of "
        "sis_pageword below. $28788 copies $4003B0 into this cell when "
        "sis_frame_latch is set and then writes THIS to the $860000 "
        "video register, so sis_pageword is what the game has staged "
        "and this is what the beam is acting on.\n"
        "BIT 3 IS THE MOTION-OBJECT BANK SELECT. The board reads "
        "$860000's bank field as bits 3 to 5, eight banks of $200 in "
        "sis_mobram, and the only thing the cartridge ever does to that "
        "field is flip bit 3: $26E22 and $26FD0 both EOR #8 and nothing "
        "writes bits 4 or 5. That is why the game lives in banks 0 and "
        "1 and why banks 2 through 7 are never selected.\n"
        "NINE REFERENCES. $26E1C and $26E8C read it in the cursor seed, "
        "once for the flip and once for the page it replays FROM; "
        "$26DC0, $26FC6 and $100E4 read it; $287B6 and $288DE write it "
        "in the latch routine, which also reads it at $287D2; and "
        "$100C4 writes it. Every one the instruction's own operand.",
    ),
    (
        "sis_pageword",
        0x4003B0,
        2,
        RAM,
        "THE CELL THAT FLIPS THE DISPLAYED PAGE. $26FD0 stores the "
        "option word XORed with 8 into it and $26FD6 reads it straight "
        "back; $26E26 and $26E2C are the same write-then-read pair in "
        "the cursor seed; and $287B6 and $288D8 are where $28788 "
        "forwards it to the $860000 video register. Six references, "
        "all six the instruction's own operand. "
        "TWO NAMES BEFORE THIS ENTRY: `.b0` in struct sis_btables and "
        "`.b0_addr` in struct sis_curseed, and display.h's own note "
        "said they were one cell.",
    ),
    (
        "sis_access_idx_arg",
        0x400662,
        2,
        RAM,
        "THE ARGUMENT SIS_ACCESS_IDX IS HANDED, and that is all it is "
        "claimed to be: $16EF2 stores a per-level word into it from the "
        "table at $239A0 and $16EFA pushes it straight into $2FFB8, "
        "which terrain.h names SIS_ACCESS_IDX. $1A5A6 reads it back and "
        "pushes it into the same routine. Nothing else reads it, and "
        "what the access DOES with the word is not claimed here - see "
        "terrain.h, which is careful not to call these bank selects. "
        "FOUR NAMES FOR TWO CELLS before this entry and the one below: "
        ".cell662 in board_level, .armword in board_build - board.c's "
        "own note already called that a duplication - and .bank_out in "
        "machine.h.",
    ),
    (
        "sis_access_fixed_arg",
        0x400664,
        2,
        RAM,
        "THE ARGUMENT SIS_ACCESS_FIXED IS HANDED, the twin of the cell "
        "above: $16F24 stores a per-level word into it from the table "
        "at $239AC - adjacent to $239A0, which is what makes both "
        "tables six words - and $16F0A pushes it into $2FF28. "
        "THE PUSH COMES FIRST: $16F0A reads this cell BEFORE $16F24 "
        "rewrites it, so the fixed access runs one level behind. Spelled "
        ".cell664 and .bank_in before this.",
    ),
    (
        "sis_driverec",
        0x400A9C,
        0x866,
        RAM,
        "25 records on a $56 stride, the array sis_drivetab's pointer table "
        "at $1F016 indexes and $1B402 walks. 25 x $56 = $866, which lands "
        "exactly on the munchers at $401302. THIS CELL READ $85A UNTIL THE "
        "RECORD TABLE CHECKED IT, 12 bytes short, and the note here called "
        "those 12 bytes at $4012F6 a gap no record array covers - they are "
        "the LAST 12 BYTES of the twenty-fifth record, offsets $4A-$55. "
        "Four things said so and none of them was being compared: "
        "sis_drivetab is 100 bytes, which is 25 longs; its own note walks "
        "the entries to $4012AC, and $4012AC + $56 is $401302; "
        "sis_actorrec's note says SIS_CELLS_ADDR + $866 is where the 25 "
        "drive records end; and collide.c says rom3.c already spells "
        "$401302 that way. The gap reading even explained its own evidence "
        "away: those bytes are written by the same $1A4C4/$1AF9x/$1B0Bx PCs "
        "as the arrays BECAUSE they are part of one. See SIS_RECORD_ARRAYS "
        "in src/recmap.h, which is what now makes the two disagree loudly. "
        "Was the base of sis_cells, spelled bare SIS_CELLS_ADDR at 39 "
        "sites. THE LEVEL BUILDER BORROWS THE WHOLE RECORD BLOCK. $400A9C "
        "to $401C27 has two tenants in time, not one: during each level "
        "build the painter ($1A444, $1AD54, $1AA38) treats it as a flat "
        "cell buffer - .cells in the paint context - fills it with cell "
        "paint and zeroes it at $1A658, and only then do the records live "
        "here. Watched over the full playthrough, the painter's window at "
        "every level start (f115-297, f1135-1219, f2638-2721, f5125-5187, "
        "f8498-8619) writes these bytes from $1A4C4, $1AF9x and $1B0Bx, and "
        "the record writers ($19B4C, $19CAA for the $0F records at f9803) "
        "only ever run after it closes. That is why an array read before "
        "its level seeds it holds $3F/$40 paint rather than zeros.",
    ),
    (
        "sis_actorrec",
        0x401302,
        0x180,
        RAM,
        "THE FOUR MARBLE MUNCHERS, type 4, on a $60 stride, from "
        "sis_extab_t4 at $1F006 via $1B1E0. This is the $401302 $14940 "
        "holds as an immediate and board_rsp.c wired as .foes before it had "
        "a name; it was SIS_CELLS_ADDR + $866, which is exactly where the "
        "25 drive records end. THE LEVEL BUILDER BORROWS THE WHOLE RECORD "
        "BLOCK. $400A9C to $401C27 has two tenants in time, not one: during "
        "each level build the painter ($1A444, $1AD54, $1AA38) treats it as "
        "a flat cell buffer - .cells in the paint context - fills it with "
        "cell paint and zeroes it at $1A658, and only then do the records "
        "live here. Watched over the full playthrough, the painter's window "
        "at every level start (f115-297, f1135-1219, f2638-2721, "
        "f5125-5187, f8498-8619) writes these bytes from $1A4C4, $1AF9x and "
        "$1B0Bx, and the record writers ($19B4C, $19CAA for the $0F records "
        "at f9803) only ever run after it closes. That is why an array read "
        "before its level seeds it holds $3F/$40 paint rather than zeros.",
    ),
    (
        "sis_acidrec",
        0x401482,
        0x1CE,
        RAM,
        "7 acid pools, type $0E, on a $42 stride, from sis_extab_t0e at "
        "$1F07A via $1B202. Abuts the munchers above and the enemies below. "
        "Was SIS_CELLS_ADDR + $9E6. THE LEVEL BUILDER BORROWS THE WHOLE "
        "RECORD BLOCK. $400A9C to $401C27 has two tenants in time, not one: "
        "during each level build the painter ($1A444, $1AD54, $1AA38) "
        "treats it as a flat cell buffer - .cells in the paint context - "
        "fills it with cell paint and zeroes it at $1A658, and only then do "
        "the records live here. Watched over the full playthrough, the "
        "painter's window at every level start (f115-297, f1135-1219, "
        "f2638-2721, f5125-5187, f8498-8619) writes these bytes from "
        "$1A4C4, $1AF9x and $1B0Bx, and the record writers ($19B4C, $19CAA "
        "for the $0F records at f9803) only ever run after it closes. That "
        "is why an array read before its level seeds it holds $3F/$40 paint "
        "rather than zeros.",
    ),
    (
        "sis_enemyrec",
        0x401650,
        0x240,
        RAM,
        "36 records on a $10 stride, the type $29 path's own array: $1B272 "
        "reaches them directly rather than through a pointer table, and "
        "$186AC fills all 36 from six ROM tables with the whole body gated "
        "on level 3. Was SIS_CELLS_ADDR + $BB4, which the $1B12A shim had "
        "to spell as an offset because the enemies could not be their own "
        "cell while this block was one entry. THE LEVEL BUILDER BORROWS THE "
        "WHOLE RECORD BLOCK. $400A9C to $401C27 has two tenants in time, "
        "not one: during each level build the painter ($1A444, $1AD54, "
        "$1AA38) treats it as a flat cell buffer - .cells in the paint "
        "context - fills it with cell paint and zeroes it at $1A658, and "
        "only then do the records live here. Watched over the full "
        "playthrough, the painter's window at every level start (f115-297, "
        "f1135-1219, f2638-2721, f5125-5187, f8498-8619) writes these bytes "
        "from $1A4C4, $1AF9x and $1B0Bx, and the record writers ($19B4C, "
        "$19CAA for the $0F records at f9803) only ever run after it "
        "closes. That is why an array read before its level seeds it holds "
        "$3F/$40 paint rather than zeros.",
    ),
    (
        "sis_minirec",
        0x401890,
        0x168,
        RAM,
        "9 records on a $28 stride, types 7, 8 and 9 sharing one array, "
        "from sis_extab_mini at $1F096 via $1B330. All nine go live "
        "together on frame 8630 of the full playthrough, the first frames "
        "of level 5. Was SIS_CELLS_ADDR + $DF4. THE LEVEL BUILDER BORROWS "
        "THE WHOLE RECORD BLOCK. $400A9C to $401C27 has two tenants in "
        "time, not one: during each level build the painter ($1A444, "
        "$1AD54, $1AA38) treats it as a flat cell buffer - .cells in the "
        "paint context - fills it with cell paint and zeroes it at $1A658, "
        "and only then do the records live here. Watched over the full "
        "playthrough, the painter's window at every level start (f115-297, "
        "f1135-1219, f2638-2721, f5125-5187, f8498-8619) writes these bytes "
        "from $1A4C4, $1AF9x and $1B0Bx, and the record writers ($19B4C, "
        "$19CAA for the $0F records at f9803) only ever run after it "
        "closes. That is why an array read before its level seeds it holds "
        "$3F/$40 paint rather than zeros.",
    ),
    (
        "sis_birdrec",
        0x4019F8,
        0x230,
        RAM,
        "10 records on a $38 stride, type $0F, from sis_extab_t0f at $1F0BA "
        "via $1B3A4. Six go live at frame 9810 on level 5. The last array "
        "in the block: $4019F8 + $38 x 10 = $401C28, where sis_ram_1c28 "
        "begins, which is what proves the six arrays tile the painter's "
        "buffer exactly. Was SIS_CELLS_ADDR + $F5C. THE LEVEL BUILDER "
        "BORROWS THE WHOLE RECORD BLOCK. $400A9C to $401C27 has two tenants "
        "in time, not one: during each level build the painter ($1A444, "
        "$1AD54, $1AA38) treats it as a flat cell buffer - .cells in the "
        "paint context - fills it with cell paint and zeroes it at $1A658, "
        "and only then do the records live here. Watched over the full "
        "playthrough, the painter's window at every level start (f115-297, "
        "f1135-1219, f2638-2721, f5125-5187, f8498-8619) writes these bytes "
        "from $1A4C4, $1AF9x and $1B0Bx, and the record writers ($19B4C, "
        "$19CAA for the $0F records at f9803) only ever run after it "
        "closes. That is why an array read before its level seeds it holds "
        "$3F/$40 paint rather than zeros.",
    ),
    (
        "sis_heightgrid",
        0x401C28,
        0x20,
        RAM,
        "ONE ARRAY OF FOUR FOUR-WORD CELLS, $401C28 through $401C47, the "
        "height field's 2x2 tile neighborhood: int16_t grid[2][2][4], four "
        "corner heights per tile. $1A642 sizes its clear by naming $401C48 "
        "and subtracting the base, which is this $20 exactly. WAS FOUR "
        "SEPARATE CELLS HERE, argued from $1C676 holding $401C28, $401C30, "
        "$401C38 and $401C40 in A1, A2, A3 and A0 as four flat literals. "
        "That is one unrolled reader, and three other witnesses outvote it. "
        "The WRITER $1CABA walks all four with a SINGLE pointer: it starts "
        "at $401C28 and advances by `*psVar14 + 8` per iteration, four "
        "iterations then return, where the addend comes from the "
        "stride-3-word ROM table at $24B3A ($24B4C on odd parity). Those "
        "addends read +8, -16, +8 (the fourth is computed and discarded), "
        "so the walk is $401C28, $401C38, $401C30, $401C40: a row stride of "
        "$10 and a column stride of 8, which is column-major traversal of a "
        "2x2 and not four objects. $1CC62 likewise reaches all four off ONE "
        "base in A1, as `lea (0x8,A1)`, `lea (0x10,A1)` and `lea (0x18,A1)` "
        "at $1CC7E, $1CC84 and $1CC8A. And boardrespawn.c has asserted the "
        "4-uint16_t stride between the former cells since before they had "
        "one name. THE ROTATING PIVOT IS THE 2x2, NOT A COUNTERARGUMENT. "
        "$1CC62 takes one word from each cell - $401C2C, $401C36, $401C38 "
        "and $401C42, the four boardrespawn.c wires - which are word "
        "indices 2, 3, 0 and 1 of cells 0, 1, 2 and 3. Each tile "
        "contributes the one corner facing the sample point, which is what "
        "a bilinear read of a 2x2 neighborhood needs and what a rotating "
        "pivot means. It subtracts them pairwise into dispblock's gdelta_0 "
        "and gdelta_1, scales by sub_x and sub_y, and returns 16.16 with "
        "$401C42's word as the whole part; dispblock's slope at $4006A2 "
        "picks which of two triangles by selecting a different corner "
        "triple. $1C676 reads all sixteen words and reduces each cell to "
        "one direction code in dispblock's dir0 through dir3 ($40066C to "
        "$400672) and one height at $400674 to $40067A. WHAT FILLS IT: "
        "$1CABA, from the level's height field, reading sis_lvlrec, "
        "sis_refs, sis_rlinks and the dispblock tile position, biasing a "
        "run of four consecutive bytes by a common base - the four corner "
        "bytes of one tile. STILL OPEN: which compass direction each cell "
        "is. The reduction above is read off the two readers; the mapping "
        "to directions is not.",
    ),
    (
        "sis_work_free",
        0x401C4C,
        0x2B4,
        FREE,
        "The slack above the record block, where OUR OWN writable "
        "state goes - the only RAM here that is not Atari's. sys1.ld "
        "puts the cartridge's .data at its start and rom3.ld the "
        "substitution witness's .bss, and both used to spell $401C4C "
        "with the same justification written out twice. The length is "
        "the room to the stack at $401F00, so a script's bound comes "
        "from here too.\n"
        "THE TOP 0x100 IS RESERVED FOR BOARD SCRIPTS, $401E00 through "
        "$401EFF, and emit_free_ld bounds .bss below it rather than "
        "below the cell. A script that plants a call has to stage its "
        "inputs where the routine under test will not wipe them, and "
        "for the terrain chain that rules out everything below "
        "$401C48, which $1A444 clears on its way out - so the scripts "
        "come here. diff_11ff8 and diff_1a444 both keep their tables "
        "in the reservation. Before it existed they relied on being "
        "'above our BSS', which held until $286EE was ported and put "
        "a witness at $401D06, inside diff_11ff8's block.",
    ),
    (
        "sis_roundhud",
        0x1F15E,
        24,
        ROM,
        "SIX BLIT DESCRIPTORS, ONE PER LEVEL, which $10504 registers at "
        "bank $3000 on its way into the round and retires at $10AA0 on "
        "the way out. Pointers and not descriptors themselves: $10956 "
        "reads `(level * 4)(A0)` and pushes what it finds, which is "
        "$22966 through $229A2 on a twelve-byte stride. Those six are "
        "single-record descriptors with a zero link, so nothing here "
        "names them: the pointer table is the whole interface.",
    ),
    (
        "sis_roundbonus",
        0x1F176,
        24,
        ROM,
        "The second six, registered at bank $3400 in the same breath as "
        "sis_roundhud and retired beside it at $10AB6. $2296C reads it "
        "the same way and the targets are $229AE through $229EA, "
        "adjacent to the first table's. TWO TABLES AND NOT ONE OF "
        "TWELVE: the banks differ, which is what keeps them apart.",
    ),
    (
        "sis_bonusrow",
        0x1F1AC,
        8,
        ROM,
        "WHICH DIFFICULTY ROW THE LEVEL BONUS COMES FROM: eight bytes, "
        "0, 1, 2, 3, 4, 2, 2, 2, indexed by the low three bits of "
        "sis_ram_3dc at $10992. The repeated 2 in the top half is "
        "Atari's, not a transcription slip - five rows exist and the "
        "three settings above 4 all take the middle one.",
    ),
    (
        "sis_munchlist0",
        0x22592,
        8,
        ROM,
        "LEVEL 0 SPAWNS NO MUNCHERS: the list is the $FF terminator "
        "alone, eight bytes of it, which is still an object $14C46 "
        "dereferences.",
    ),
    (
        "sis_munchlist1",
        0x2259A,
        32,
        ROM,
        "LEVEL 1'S MUNCHER SPAWN LIST: 3 struct sis_spawn_entry and the "
        "$FF that ends them. $14C46 indexes the table at $2257A with "
        "the level and walks this. Regions 3, 3, 4.",
    ),
    (
        "sis_munchlist2",
        0x225BA,
        24,
        ROM,
        "LEVEL 2'S MUNCHER SPAWN LIST: 2 struct sis_spawn_entry and the "
        "$FF that ends them. $14C46 indexes the table at $2257A with "
        "the level and walks this. Regions 1, 2.",
    ),
    (
        "sis_munchlist3",
        0x225D2,
        8,
        ROM,
        "LEVEL 3 SPAWNS NO MUNCHERS: the list is the $FF terminator "
        "alone, eight bytes of it, which is still an object $14C46 "
        "dereferences.",
    ),
    (
        "sis_munchlist4",
        0x225DA,
        8,
        ROM,
        "LEVEL 4 SPAWNS NO MUNCHERS: the list is the $FF terminator "
        "alone, eight bytes of it, which is still an object $14C46 "
        "dereferences.",
    ),
    (
        "sis_munchlist5",
        0x225E2,
        40,
        ROM,
        "LEVEL 5'S MUNCHER SPAWN LIST: 4 struct sis_spawn_entry and the "
        "$FF that ends them. $14C46 indexes the table at $2257A with "
        "the level and walks this. Regions 4, 4, 5, 5.",
    ),
    (
        "sis_marblist0",
        0x2271E,
        8,
        ROM,
        "LEVEL 0 SPAWNS NO STEEL MARBLES: the list is the $FF "
        "terminator alone, eight bytes of it, which is still an object "
        "$15A12 dereferences.",
    ),
    (
        "sis_marblist1",
        0x22726,
        24,
        ROM,
        "LEVEL 1'S STEEL MARBLE SPAWN LIST: 2 struct sis_spawn_entry "
        "and the $FF that ends them. $15A12 indexes the table at $22706 "
        "with the level and walks this. Regions 1, 7.",
    ),
    (
        "sis_marblist2",
        0x2273E,
        8,
        ROM,
        "LEVEL 2 SPAWNS NO STEEL MARBLES: the list is the $FF "
        "terminator alone, eight bytes of it, which is still an object "
        "$15A12 dereferences.",
    ),
    (
        "sis_marblist3",
        0x22746,
        16,
        ROM,
        "LEVEL 3'S STEEL MARBLE SPAWN LIST: 1 struct sis_spawn_entry "
        "and the $FF that ends them. $15A12 indexes the table at $22706 "
        "with the level and walks this. Regions 4.",
    ),
    (
        "sis_marblist4",
        0x22756,
        8,
        ROM,
        "LEVEL 4 SPAWNS NO STEEL MARBLES: the list is the $FF "
        "terminator alone, eight bytes of it, which is still an object "
        "$15A12 dereferences.",
    ),
    (
        "sis_marblist5",
        0x2275E,
        16,
        ROM,
        "LEVEL 5'S STEEL MARBLE SPAWN LIST: 1 struct sis_spawn_entry "
        "and the $FF that ends them. $15A12 indexes the table at $22706 "
        "with the level and walks this. Regions 9.",
    ),
    (
        "sis_acidlist0",
        0x23D9A,
        8,
        ROM,
        "LEVEL 0 SPAWNS NO ACID POOLS: the list is the $FF terminator "
        "alone, eight bytes of it, which is still an object $17346 "
        "dereferences.",
    ),
    (
        "sis_acidlist1",
        0x23DA2,
        8,
        ROM,
        "LEVEL 1 SPAWNS NO ACID POOLS: the list is the $FF terminator "
        "alone, eight bytes of it, which is still an object $17346 "
        "dereferences.",
    ),
    (
        "sis_acidlist2",
        0x23DAA,
        64,
        ROM,
        "LEVEL 2'S ACID POOL SPAWN LIST: 7 struct sis_spawn_entry and "
        "the $FF that ends them. $17346 indexes the table at $23D4A "
        "with the level and walks this. Regions 5, 6, 6, 6, 6, 6, 6.",
    ),
    (
        "sis_acidlist3",
        0x23DEA,
        8,
        ROM,
        "LEVEL 3 SPAWNS NO ACID POOLS: the list is the $FF terminator "
        "alone, eight bytes of it, which is still an object $17346 "
        "dereferences.",
    ),
    (
        "sis_acidlist4",
        0x23DF2,
        8,
        ROM,
        "LEVEL 4 SPAWNS NO ACID POOLS: the list is the $FF terminator "
        "alone, eight bytes of it, which is still an object $17346 "
        "dereferences.",
    ),
    (
        "sis_acidlist5",
        0x23DFA,
        40,
        ROM,
        "LEVEL 5'S ACID POOL SPAWN LIST: 4 struct sis_spawn_entry and "
        "the $FF that ends them. $17346 indexes the table at $23D4A "
        "with the level and walks this. Regions 3, 3, 30, 30.",
    ),
    (
        "sis_munchpath0",
        0x2260A,
        56,
        ROM,
        "A munch patrol path: 13 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (51, "
        "45) and links to 1; node 12 links to 0, so the path is a "
        "cycle.",
    ),
    (
        "sis_munchpath1",
        0x22642,
        56,
        ROM,
        "A munch patrol path: 13 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (45, "
        "51) and links to 1; node 12 links to 0, so the path is a "
        "cycle.",
    ),
    (
        "sis_munchpath2",
        0x2267A,
        28,
        ROM,
        "A munch patrol path: 6 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (61, "
        "51) and links to 1; node 5 links to 0, so the path is a cycle.",
    ),
    (
        "sis_munchpath3",
        0x22696,
        20,
        ROM,
        "A munch patrol path: 4 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (44, "
        "33) and links to 1; node 3 links to 0, so the path is a cycle.",
    ),
    (
        "sis_munchpath4",
        0x226AA,
        20,
        ROM,
        "A munch patrol path: 4 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (32, "
        "45) and links to 1; node 3 links to 0, so the path is a cycle.",
    ),
    (
        "sis_munchpath5",
        0x226BE,
        28,
        ROM,
        "A munch patrol path: 6 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (40, "
        "48) and links to 1; node 5 links to 0, so the path is a cycle.",
    ),
    (
        "sis_munchpath6",
        0x226DA,
        20,
        ROM,
        "A munch patrol path: 4 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (41, "
        "57) and links to 1; node 3 links to 0, so the path is a cycle.",
    ),
    (
        "sis_munchpath7",
        0x226EE,
        12,
        ROM,
        "A munch patrol path: 2 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (58, "
        "52) and links to 1; node 1 links to 0, so the path is a cycle.",
    ),
    (
        "sis_munchpath8",
        0x226FA,
        12,
        ROM,
        "A munch patrol path: 2 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_munchlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (64, "
        "49) and links to 1; node 1 links to 0, so the path is a cycle.",
    ),
    (
        "sis_marbpath1",
        0x227C2,
        72,
        ROM,
        "A marb patrol path: 17 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_marblist entry's "
        "def field, which is why no cell named it. Node 0 is tile (57, "
        "69) and links to 1; node 16 links to 255, so the path is a "
        "cycle.",
    ),
    (
        "sis_marbpath2",
        0x2280A,
        48,
        ROM,
        "A marb patrol path: 11 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_marblist entry's "
        "def field, which is why no cell named it. Node 0 is tile (67, "
        "53) and links to 1; node 10 links to 255, so the path is a "
        "cycle.",
    ),
    (
        "sis_marbpath3",
        0x2283A,
        24,
        ROM,
        "A marb patrol path: 5 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_marblist entry's "
        "def field, which is why no cell named it. Node 0 is tile (79, "
        "83) and links to 1; node 4 links to 255, so the path is a "
        "cycle.",
    ),
    (
        "sis_acidpath0",
        0x240E6,
        36,
        ROM,
        "A acid patrol path: 8 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_acidlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (48, "
        "40) and links to 1; node 7 links to 0, so the path is a cycle.",
    ),
    (
        "sis_acidpath1",
        0x2410A,
        36,
        ROM,
        "A acid patrol path: 8 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_acidlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (50, "
        "43) and links to 1; node 7 links to 0, so the path is a cycle.",
    ),
    (
        "sis_acidpath2",
        0x2412E,
        36,
        ROM,
        "A acid patrol path: 8 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_acidlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (50, "
        "59) and links to 1; node 7 links to 0, so the path is a cycle.",
    ),
    (
        "sis_acidpath3",
        0x24152,
        36,
        ROM,
        "A acid patrol path: 8 struct sis_acid_node and the $FFFFFF "
        "that ends them. Reached only through a sis_acidlist entry's "
        "def field, which is why no cell named it. Node 0 is tile (56, "
        "66) and links to 1; node 7 links to 0, so the path is a cycle.",
    ),
    (
        "sis_spawnrgn0",
        0x24226,
        3,
        ROM,
        "THE REGIONS BOTH TABLES' LEVEL 0 ACCEPTS, 2 of them and the "
        "$FF that ends them: 0, 5. $17934 asks whether the OTHER slot's "
        "region is in this list and runs the respawn search only if it "
        "is.",
    ),
    (
        "sis_spawnrgn1",
        0x2422A,
        9,
        ROM,
        "THE REGIONS BOTH TABLES' LEVEL 1 ACCEPTS, 8 of them and the "
        "$FF that ends them: 0, 1, 2, 3, 4, 6, 10, 11. $17934 asks "
        "whether the OTHER slot's region is in this list and runs the "
        "respawn search only if it is.",
    ),
    (
        "sis_spawnrgn2",
        0x24234,
        9,
        ROM,
        "THE REGIONS SIS_SPAWNATTR0'S LEVEL 2 ACCEPTS, 8 of them and "
        "the $FF that ends them: 0, 1, 3, 5, 6, 7, 8, 9. $17934 asks "
        "whether the OTHER slot's region is in this list and runs the "
        "respawn search only if it is.",
    ),
    (
        "sis_spawnrgn3",
        0x2423E,
        13,
        ROM,
        "THE REGIONS SIS_SPAWNATTR0'S LEVEL 3 ACCEPTS, 12 of them and "
        "the $FF that ends them: 0, 30, 31, 32, 3, 20, 4, 5, 7, 9, 10, "
        "11. $17934 asks whether the OTHER slot's region is in this "
        "list and runs the respawn search only if it is.",
    ),
    (
        "sis_spawnrgn4",
        0x2424C,
        7,
        ROM,
        "THE REGIONS BOTH TABLES' LEVEL 4 ACCEPTS, 6 of them and the "
        "$FF that ends them: 0, 2, 3, 4, 5, 6. $17934 asks whether the "
        "OTHER slot's region is in this list and runs the respawn "
        "search only if it is.",
    ),
    (
        "sis_spawnrgn5",
        0x24254,
        14,
        ROM,
        "THE REGIONS BOTH TABLES' LEVEL 5 ACCEPTS, 13 of them and the "
        "$FF that ends them: 0, 1, 2, 3, 4, 5, 6, 7, 30, 31, 8, 9, 10. "
        "$17934 asks whether the OTHER slot's region is in this list "
        "and runs the respawn search only if it is.",
    ),
    (
        "sis_spawnrgn2b",
        0x2427A,
        9,
        ROM,
        "THE REGIONS SIS_SPAWNATTR1'S LEVEL 2 ACCEPTS, 8 of them and "
        "the $FF that ends them: 0, 2, 4, 5, 6, 7, 8, 9. $17934 asks "
        "whether the OTHER slot's region is in this list and runs the "
        "respawn search only if it is. The b suffix is the second "
        "slot's variant: index 0 and index 1 disagree only at levels 2 "
        "and 3.",
    ),
    (
        "sis_spawnrgn3b",
        0x24284,
        14,
        ROM,
        "THE REGIONS SIS_SPAWNATTR1'S LEVEL 3 ACCEPTS, 13 of them and "
        "the $FF that ends them: 0, 2, 33, 34, 35, 3, 20, 4, 5, 7, 9, "
        "10, 11. $17934 asks whether the OTHER slot's region is in this "
        "list and runs the respawn search only if it is. The b suffix "
        "is the second slot's variant: index 0 and index 1 disagree "
        "only at levels 2 and 3.",
    ),
    (
        "sis_chasescript0",
        0x2419E,
        84,
        ROM,
        "LEVEL 0'S ATTRACT CHASE SCRIPT: 21 struct sis_chase_step, the "
        "last of them the (0, 0, -1, -1) terminator sis_roll_chase stops "
        "on. sis_chasetab[0] names it and nothing else reaches it, which "
        "is why no cell did until the table was carried. It runs from "
        "tile (18, 18) down to (73, 66) and asks for four sounds.",
    ),
    (
        "sis_chasescript1",
        0x241F2,
        52,
        ROM,
        "LEVEL 1'S, 13 steps and the same terminator. sis_chasetab[1]. "
        "It abuts level 0's script and sis_spawnrgn0 follows it, so the "
        "run from $2419E to $242A9 is one unbroken stretch of data.",
    ),
    (
        "sis_bonusfig0",
        0x1F18E,
        6,
        ROM,
        "THE EASIEST ROW OF BONUS FIGURES, one per level: 60, 65, 45, "
        "40, 30 and 25. Nothing reaches it but sis_bonustab[0], which "
        "is why no cell named it until the table was carried.",
    ),
    (
        "sis_bonusfig1",
        0x1F194,
        6,
        ROM,
        "60, 65, 40, 35, 25, 20. sis_bonustab[1].",
    ),
    (
        "sis_bonusfig2",
        0x1F19A,
        6,
        ROM,
        "60, 60, 35, 30, 20, 20. sis_bonustab[2], and the row three of "
        "sis_bonusrow's eight option settings land on.",
    ),
    (
        "sis_bonusfig3",
        0x1F1A0,
        6,
        ROM,
        "60, 55, 30, 25, 20, 20. sis_bonustab[3].",
    ),
    (
        "sis_bonusfig4",
        0x1F1A6,
        6,
        ROM,
        "THE HARSHEST ROW: 60, 50, 30, 20, 20, 20. sis_bonustab[4]. "
        "Level 0 is 60 in all five rows and only the later levels "
        "differ, which is what makes these five rows and not one.",
    ),
    (
        "sis_bonustab",
        0x1F1B4,
        20,
        ROM,
        "FIVE POINTERS TO THE BONUS ROWS, picked by sis_bonusrow's "
        "answer at $1099C and then indexed by the level. The rows are "
        "sis_bonusfig0 through sis_bonusfig4, which have cells of their "
        "own now; carrying the table is what named them, since nothing "
        "reaches the run from $1F18E except through these pointers. "
        "FIVE AND NOT MORE, which sis_bonusrow sets: its largest entry "
        "is 4, and the longs after this table ($00000100, $00020004) "
        "are not pointers at all.",
    ),
    (
        "sis_startlevel",
        0x1F1C8,
        1,
        ROM,
        "The level the boot arm starts on, read as a BYTE by $110C4 and "
        "sign-extended into sis_level. It is zero, so a cold start runs "
        "level 1 in the ROM's one-based numbering.\n"
        "ONE BYTE, AND THE LENGTH IS THE READ RATHER THAN THE EXTENT. "
        "What sits here is 00 00 01 00 02 00 04 00, which looks like the "
        "front of a word table, and this address has exactly ONE xref in "
        "the cartridge: $110C4's move.b. Naming eight words would be a "
        "guess at a table nothing is known to index; naming the byte the "
        "ROM reads is what is known. THE SECOND READER TURNED UP: it is "
        "$13EE6, and what it reads is sis_scroll_ramp below rather than "
        "more of this table, so this entry stays one byte.",
    ),
    (
        "sis_scroll_ramp",
        0x1F1CA,
        6,
        ROM,
        "THE SCROLL'S THREE STEP SIZES, read only by sis_frame_scroll: "
        "1, 2 and 4 at $1F1CA, $1F1CC and $1F1CE, each the HIGH BYTE of "
        "a word. The routine compares sis_scroll_step against them as "
        "bytes and stores one of them back, so the camera moves one, two "
        "or four units in a frame.\n"
        "THE RAMP IS THIS TABLE PLUS TWO OTHERS. Which step is chosen "
        "comes from how far the camera still has to go, measured against "
        "sis_rowbound's 72 and 168 widened by sis_scroll_margin's 16 and "
        "48: furthest takes 4, nearest takes 1. The three cells are "
        "separate because their readers are - $17992 and $17934 reach "
        "sis_rowbound and nothing else here.\n"
        "SIX BYTES IS THE READ. The three reads are byte reads at even "
        "addresses, so the odd bytes are never read and the low halves "
        "of the step words are assumed rather than known.",
    ),
    (
        "sis_steps",
        0x1ECEA,
        32,
        ROM,
        "The painter's step table: eight direction entries indexed by "
        "four, whose signs decide which end of each axis the walk "
        "starts from. THE FIRST ROM CELL, and the kind's whole point "
        "is here - this is the address in the GENUINE cartridge, which "
        "is the only target that reads it at Atari's address. The note "
        "here used to say our cartridge relocates the data run and "
        "that board.c computes the table off sis_cartdata_1d35f; both "
        "are gone. tools/extents.py places every surviving run at its "
        "own absolute address, so this cell is at $1ECEA in the "
        "whole-program image too and src/ reads it through the _ADDR "
        "macro on either target. The length is the documented "
        "indexing, eight by four, not a measured extent.",
    ),
    (
        "sis_difftab",
        0x1EC28,
        194,
        ROM,
        "$1AA38's only ROM table: a word per corner difference, indexed "
        "by the difference itself, which the routine bounds at 96 - so "
        "97 words, and the length is that indexing rather than a "
        "measured extent. It is corroborated anyway: $1EC28 + 194 is "
        "$1ECEA, which is sis_steps, so the table ends exactly where "
        "the painter's begins. Read by the substituted $1AA38 at "
        "Atari's address, and at that same address in the whole-program "
        "image, which places each surviving data run absolutely.",
    ),
    (
        "sis_sinetab",
        0x1EDA2,
        204,
        ROM,
        "The quadrant $13ADE folds through four ways to walk its ring, "
        "402 steps in all. MEASURED, and corroborated by its neighbour: "
        "102 words descending from 16384 to -120, crossing zero at the "
        "last, and $1EDA2 + 204 is exactly $1EE6E, where sis_interptab "
        "begins. Two tables whose ends meet is the same evidence "
        "sis_dsttab and sis_rectab give each other.",
    ),
    (
        "sis_acidspawn",
        0x23D4A,
        24,
        ROM,
        "Six per-level pointers to the acid pools' spawn lists, the "
        "table $17346 indexes with the level word times four. MEASURED "
        "FROM THE ROM: all six are $0002xxxx longs, $23D9A, $23DA2, "
        "$23DAA, $23DEA, $23DF2 and $23DFA, each the head of an "
        "$FF-terminated run of struct sis_spawn_entry. THE LENGTH IS "
        "SIX LEVELS and not a measured extent, and what follows at "
        "$23D62 is a different table in the same shape, which is why "
        "that one is its own cell below rather than more of this one. "
        "This is one of the five lists scriptdata.h tables; the other "
        "four walkers are still Atari's.",
    ),
    (
        "sis_driveframes2",
        0x2123E,
        48,
        ROM,
        "4 struct sis_frame, read by sis_driveanim2. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_driveframes3",
        0x21282,
        48,
        ROM,
        "4 struct sis_frame, read by sis_driveanim3. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_2137a",
        0x2137A,
        588,
        ROM,
        "49 struct sis_frame, shared by sis_anim_aux, sis_anim_break, "
        "sis_anim_caught, sis_anim_long, sis_anim_mode8, "
        "sis_anim_mode9, sis_anim_short. A FRAME BLOCK AND NOT A "
        "SCRIPT: the scripts above are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_215d2",
        0x215D2,
        24,
        ROM,
        "2 struct sis_frame, read by sis_anim_mode8. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini8frames",
        0x2192A,
        36,
        ROM,
        "3 struct sis_frame, shared by sis_mini_face8_down, "
        "sis_mini_face8_left, sis_mini_face8_right, "
        "sis_mini_face8_still, sis_mini_face8_up. A FRAME BLOCK AND NOT "
        "A SCRIPT: the scripts above are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini8frames_right",
        0x21956,
        36,
        ROM,
        "3 struct sis_frame, read by sis_mini_face8_right. A FRAME "
        "BLOCK AND NOT A SCRIPT: the scripts above are arrays of longs "
        "pointing INTO blocks like this one, and this is the twelve "
        "bytes a long names. Its bounds are the referenced frames' own: "
        "consecutive, twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini8frames_down",
        0x2198E,
        36,
        ROM,
        "3 struct sis_frame, read by sis_mini_face8_down. A FRAME BLOCK "
        "AND NOT A SCRIPT: the scripts above are arrays of longs "
        "pointing INTO blocks like this one, and this is the twelve "
        "bytes a long names. Its bounds are the referenced frames' own: "
        "consecutive, twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini8frames_left",
        0x219C6,
        36,
        ROM,
        "3 struct sis_frame, read by sis_mini_face8_left. A FRAME BLOCK "
        "AND NOT A SCRIPT: the scripts above are arrays of longs "
        "pointing INTO blocks like this one, and this is the twelve "
        "bytes a long names. Its bounds are the referenced frames' own: "
        "consecutive, twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini8frames_up",
        0x21A0E,
        36,
        ROM,
        "3 struct sis_frame, read by sis_mini_face8_up. A FRAME BLOCK "
        "AND NOT A SCRIPT: the scripts above are arrays of longs "
        "pointing INTO blocks like this one, and this is the twelve "
        "bytes a long names. Its bounds are the referenced frames' own: "
        "consecutive, twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini8frames_anim",
        0x21A56,
        12,
        ROM,
        "1 struct sis_frame, read by sis_mini_anim8. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_21a6a",
        0x21A6A,
        624,
        ROM,
        "52 struct sis_frame, shared by sis_anim_m4_x_neg, "
        "sis_anim_m4_x_pos, sis_anim_m4_y_neg, sis_anim_m4_y_pos, "
        "sis_anim_mode1, sis_anim_mode2, sis_anim_mode5, "
        "sis_anim_mode6, sis_anim_rest, sis_anim_x_neg, sis_anim_x_pos, "
        "sis_anim_y_neg, sis_anim_y_pos, sis_mini_face9_down, "
        "sis_mini_face9_left, sis_mini_face9_right, "
        "sis_mini_face9_still, sis_mini_face9_up. A FRAME BLOCK AND NOT "
        "A SCRIPT: the scripts above are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini9frames_right",
        0x21CE2,
        108,
        ROM,
        "9 struct sis_frame, shared by sis_mini_face9_right, "
        "sis_mini_face9_still. A FRAME BLOCK AND NOT A SCRIPT: the "
        "scripts above are arrays of longs pointing INTO blocks like "
        "this one, and this is the twelve bytes a long names. Its "
        "bounds are the referenced frames' own: consecutive, twelve "
        "apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini9frames_left",
        0x21D72,
        84,
        ROM,
        "7 struct sis_frame, read by sis_mini_face9_left. A FRAME BLOCK "
        "AND NOT A SCRIPT: the scripts above are arrays of longs "
        "pointing INTO blocks like this one, and this is the twelve "
        "bytes a long names. Its bounds are the referenced frames' own: "
        "consecutive, twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini9frames_down",
        0x21DEA,
        84,
        ROM,
        "7 struct sis_frame, shared by sis_mini_face9_down, "
        "sis_mini_face9_still. A FRAME BLOCK AND NOT A SCRIPT: the "
        "scripts above are arrays of longs pointing INTO blocks like "
        "this one, and this is the twelve bytes a long names. Its "
        "bounds are the referenced frames' own: consecutive, twelve "
        "apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini9frames_up",
        0x21E62,
        84,
        ROM,
        "7 struct sis_frame, read by sis_mini_face9_up. A FRAME BLOCK "
        "AND NOT A SCRIPT: the scripts above are arrays of longs "
        "pointing INTO blocks like this one, and this is the twelve "
        "bytes a long names. Its bounds are the referenced frames' own: "
        "consecutive, twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_mini9frames_anim",
        0x21EE6,
        12,
        ROM,
        "1 struct sis_frame, read by sis_mini_anim9. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_21fb6",
        0x21FB6,
        12,
        ROM,
        "1 struct sis_frame, read by sis_anim_22016. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_2200a",
        0x2200A,
        12,
        ROM,
        "1 struct sis_frame, read by sis_anim_22016. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_22046",
        0x22046,
        12,
        ROM,
        "1 struct sis_frame, read by sis_anim_220a6. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_2209a",
        0x2209A,
        12,
        ROM,
        "1 struct sis_frame, read by sis_anim_220a6. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_22106",
        0x22106,
        36,
        ROM,
        "3 struct sis_frame, read by sis_anim_2227a. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_22136",
        0x22136,
        240,
        ROM,
        "20 struct sis_frame, read by sis_anim_2227a. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts above are arrays of longs pointing "
        "INTO blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_anim_212fe",
        0x212FE,
        20,
        ROM,
        "AN ANIMATION SCRIPT, 4 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D8A4, $1D8C0, $1D8D8 and $1D8F4, four longs on a "
        "$1C stride, which is itself unnamed data in the extent region "
        "and the layer above this one.",
    ),
    (
        "sis_anim_21fc2",
        0x21FC2,
        36,
        ROM,
        "AN ANIMATION SCRIPT, 8 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D768, which is itself unnamed data in the extent "
        "region and the layer above this one.",
    ),
    (
        "sis_anim_21fe6",
        0x21FE6,
        36,
        ROM,
        "AN ANIMATION SCRIPT, 8 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D746 and $1D754, which is itself unnamed data in "
        "the extent region and the layer above this one.",
    ),
    (
        "sis_anim_22052",
        0x22052,
        36,
        ROM,
        "AN ANIMATION SCRIPT, 8 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D7AE, which is itself unnamed data in the extent "
        "region and the layer above this one.",
    ),
    (
        "sis_anim_22076",
        0x22076,
        36,
        ROM,
        "AN ANIMATION SCRIPT, 8 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D78C and $1D79A, which is itself unnamed data in "
        "the extent region and the layer above this one.",
    ),
    (
        "sis_anim_2222e",
        0x2222E,
        56,
        ROM,
        "AN ANIMATION SCRIPT, 13 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D868, which is itself unnamed data in the extent "
        "region and the layer above this one.",
    ),
    (
        "sis_anim_22266",
        0x22266,
        20,
        ROM,
        "AN ANIMATION SCRIPT, 4 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D876, which is itself unnamed data in the extent "
        "region and the layer above this one.",
    ),
    (
        "sis_anim_22346",
        0x22346,
        64,
        ROM,
        "AN ANIMATION SCRIPT, 15 frames and the $FFFFFFFF that ends it. "
        "ITS LENGTH IS THE TERMINATOR'S, not a guess: $26070 tests "
        "exactly that long and the walk has no other bound. Handed to a "
        "cursor from $1D428, $1D45A, $1D48C and $1D4BE, four longs on a "
        "$32 stride, which is itself unnamed data in the extent region "
        "and the layer above this one.",
    ),
    (
        "sis_frames_212ce",
        0x212CE,
        48,
        ROM,
        "4 struct sis_frame, read by sis_anim_212fe. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_21f92",
        0x21F92,
        36,
        ROM,
        "3 struct sis_frame, read by sis_anim_21fc2 and sis_anim_21fe6. "
        "A FRAME BLOCK AND NOT A SCRIPT: the scripts are arrays of "
        "longs pointing INTO blocks like this one, and this is the "
        "twelve bytes a long names. Its bounds are the referenced "
        "frames' own: consecutive, twelve apart, and cut where a named "
        "cell begins.",
    ),
    (
        "sis_frames_22022",
        0x22022,
        36,
        ROM,
        "3 struct sis_frame, read by sis_anim_22052 and sis_anim_22076. "
        "A FRAME BLOCK AND NOT A SCRIPT: the scripts are arrays of "
        "longs pointing INTO blocks like this one, and this is the "
        "twelve bytes a long names. Its bounds are the referenced "
        "frames' own: consecutive, twelve apart, and cut where a named "
        "cell begins.",
    ),
    (
        "sis_frames_220b2",
        0x220B2,
        60,
        ROM,
        "5 struct sis_frame, read by sis_anim_2222e. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_220fa",
        0x220FA,
        12,
        ROM,
        "1 struct sis_frame, read by sis_anim_2222e. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_2212a",
        0x2212A,
        12,
        ROM,
        "1 struct sis_frame, read by sis_anim_22266. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_222da",
        0x222DA,
        108,
        ROM,
        "9 struct sis_frame, read by sis_anim_22346. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_22386",
        0x22386,
        204,
        ROM,
        "17 struct sis_frame, read by sis_awardlong. A FRAME BLOCK AND "
        "NOT A SCRIPT: the scripts are arrays of longs pointing INTO "
        "blocks like this one, and this is the twelve bytes a long "
        "names. Its bounds are the referenced frames' own: consecutive, "
        "twelve apart, and cut where a named cell begins.",
    ),
    (
        "sis_frames_21082",
        0x21082,
        72,
        ROM,
        "6 struct sis_frame, named from $210CA to $21122, longs four "
        "apart. FOUND BY SIGNATURE AND NOT BY A WINDOW: every frame's "
        "+$8 names a part list, and romcells' check_animgraph now looks "
        "for that rather than trusting a lower bound. These eleven sat "
        "below the bound the check first used and nothing had reported "
        "them.",
    ),
    (
        "sis_frames_21126",
        0x21126,
        48,
        ROM,
        "4 struct sis_frame, named from $21156 to $211CA, records EIGHT "
        "apart, so a struct and not a plain array; sis_drawreq_21192 is one "
        "such record's frame pointer. FOUND BY SIGNATURE AND NOT BY A "
        "WINDOW: every frame's +$8 names a part list, and romcells' "
        "check_animgraph now looks for that rather than trusting a "
        "lower bound. These eleven sat below the bound the check first "
        "used and nothing had reported them.",
    ),
    (
        "sis_frames_21eda",
        0x21EDA,
        12,
        ROM,
        "1 struct sis_frame, named from $21EF2. FOUND BY SIGNATURE AND "
        "NOT BY A WINDOW: every frame's +$8 names a part list, and "
        "romcells' check_animgraph now looks for that rather than "
        "trusting a lower bound. These eleven sat below the bound the "
        "check first used and nothing had reported them.",
    ),
    (
        "sis_mobparts_29014",
        0x29014,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2901a",
        0x2901A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29022",
        0x29022,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29036",
        0x29036,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2904a",
        0x2904A,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2905e",
        0x2905E,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29072",
        0x29072,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29086",
        0x29086,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2909a",
        0x2909A,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_290ae",
        0x290AE,
        12,
        ROM,
        "ONE SPRITE GROUP, format A, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_290ba",
        0x290BA,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_290ce",
        0x290CE,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_290e2",
        0x290E2,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_290ea",
        0x290EA,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_290f2",
        0x290F2,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_290fa",
        0x290FA,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29102",
        0x29102,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29112",
        0x29112,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29122",
        0x29122,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29132",
        0x29132,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29142",
        0x29142,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2914c",
        0x2914C,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29156",
        0x29156,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2915e",
        0x2915E,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2916e",
        0x2916E,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29178",
        0x29178,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29188",
        0x29188,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29192",
        0x29192,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291a2",
        0x291A2,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291aa",
        0x291AA,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291b2",
        0x291B2,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291b8",
        0x291B8,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291c0",
        0x291C0,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291cc",
        0x291CC,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291d4",
        0x291D4,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291e0",
        0x291E0,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_291f8",
        0x291F8,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29210",
        0x29210,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29228",
        0x29228,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2923c",
        0x2923C,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2924c",
        0x2924C,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29264",
        0x29264,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29278",
        0x29278,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2928c",
        0x2928C,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_292a0",
        0x292A0,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_292b4",
        0x292B4,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_292c8",
        0x292C8,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_292d8",
        0x292D8,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_292e8",
        0x292E8,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_292f8",
        0x292F8,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29304",
        0x29304,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2930c",
        0x2930C,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29318",
        0x29318,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29324",
        0x29324,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29348",
        0x29348,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2936c",
        0x2936C,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29390",
        0x29390,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_293b4",
        0x293B4,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_293c8",
        0x293C8,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_293dc",
        0x293DC,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack. NOTHING POINTS AT IT, and it tiles anyway.",
    ),
    (
        "sis_mobparts_293f0",
        0x293F0,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29404",
        0x29404,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29418",
        0x29418,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack. NOTHING POINTS AT IT, and it tiles anyway.",
    ),
    (
        "sis_mobparts_2942c",
        0x2942C,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29432",
        0x29432,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29438",
        0x29438,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2943e",
        0x2943E,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29444",
        0x29444,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29468",
        0x29468,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29490",
        0x29490,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_294b8",
        0x294B8,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_294e0",
        0x294E0,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29508",
        0x29508,
        44,
        ROM,
        "ONE SPRITE GROUP, format B, 10 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29534",
        0x29534,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2955c",
        0x2955C,
        44,
        ROM,
        "ONE SPRITE GROUP, format B, 10 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29588",
        0x29588,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_295b0",
        0x295B0,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_295d4",
        0x295D4,
        32,
        ROM,
        "ONE SPRITE GROUP, format B, 7 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_295f4",
        0x295F4,
        28,
        ROM,
        "ONE SPRITE GROUP, format B, 6 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29610",
        0x29610,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29628",
        0x29628,
        44,
        ROM,
        "ONE SPRITE GROUP, format B, 10 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29654",
        0x29654,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2967c",
        0x2967C,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_296a0",
        0x296A0,
        32,
        ROM,
        "ONE SPRITE GROUP, format B, 7 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_296c0",
        0x296C0,
        28,
        ROM,
        "ONE SPRITE GROUP, format B, 6 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_296dc",
        0x296DC,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_296f4",
        0x296F4,
        44,
        ROM,
        "ONE SPRITE GROUP, format B, 10 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29720",
        0x29720,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29748",
        0x29748,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2976c",
        0x2976C,
        32,
        ROM,
        "ONE SPRITE GROUP, format B, 7 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2978c",
        0x2978C,
        28,
        ROM,
        "ONE SPRITE GROUP, format B, 6 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_297a8",
        0x297A8,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_297c0",
        0x297C0,
        44,
        ROM,
        "ONE SPRITE GROUP, format B, 10 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_297ec",
        0x297EC,
        40,
        ROM,
        "ONE SPRITE GROUP, format B, 9 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29814",
        0x29814,
        36,
        ROM,
        "ONE SPRITE GROUP, format B, 8 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29838",
        0x29838,
        32,
        ROM,
        "ONE SPRITE GROUP, format B, 7 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29858",
        0x29858,
        28,
        ROM,
        "ONE SPRITE GROUP, format B, 6 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29874",
        0x29874,
        24,
        ROM,
        "ONE SPRITE GROUP, format B, 5 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2988c",
        0x2988C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29894",
        0x29894,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2989c",
        0x2989C,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_298ac",
        0x298AC,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_298bc",
        0x298BC,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_298d0",
        0x298D0,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_298e4",
        0x298E4,
        20,
        ROM,
        "ONE SPRITE GROUP, format B, 4 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_298f8",
        0x298F8,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29908",
        0x29908,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29910",
        0x29910,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2991c",
        0x2991C,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2992c",
        0x2992C,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2993c",
        0x2993C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29944",
        0x29944,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2994c",
        0x2994C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29954",
        0x29954,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29964",
        0x29964,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29974",
        0x29974,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2997c",
        0x2997C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29984",
        0x29984,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2998c",
        0x2998C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29994",
        0x29994,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_2999c",
        0x2999C,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299ac",
        0x299AC,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299bc",
        0x299BC,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299c4",
        0x299C4,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299cc",
        0x299CC,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299d4",
        0x299D4,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299dc",
        0x299DC,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299e4",
        0x299E4,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299ec",
        0x299EC,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299f4",
        0x299F4,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_299fc",
        0x299FC,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a0c",
        0x29A0C,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a16",
        0x29A16,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a20",
        0x29A20,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a2a",
        0x29A2A,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a34",
        0x29A34,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a44",
        0x29A44,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a4c",
        0x29A4C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a54",
        0x29A54,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a5c",
        0x29A5C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a64",
        0x29A64,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a6c",
        0x29A6C,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a74",
        0x29A74,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a7e",
        0x29A7E,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a88",
        0x29A88,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29a92",
        0x29A92,
        16,
        ROM,
        "ONE SPRITE GROUP, format B, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29aa2",
        0x29AA2,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29aac",
        0x29AAC,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29ab6",
        0x29AB6,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29ac0",
        0x29AC0,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29aca",
        0x29ACA,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29ad4",
        0x29AD4,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29ade",
        0x29ADE,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29ae8",
        0x29AE8,
        10,
        ROM,
        "ONE SPRITE GROUP, format A, 3 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29af2",
        0x29AF2,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29af8",
        0x29AF8,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29afe",
        0x29AFE,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b06",
        0x29B06,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b0e",
        0x29B0E,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b14",
        0x29B14,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b1a",
        0x29B1A,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b20",
        0x29B20,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b26",
        0x29B26,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b2c",
        0x29B2C,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b32",
        0x29B32,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b38",
        0x29B38,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b3e",
        0x29B3E,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b44",
        0x29B44,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b4a",
        0x29B4A,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b50",
        0x29B50,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b56",
        0x29B56,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b5c",
        0x29B5C,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b62",
        0x29B62,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b68",
        0x29B68,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b6e",
        0x29B6E,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b74",
        0x29B74,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b7a",
        0x29B7A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b82",
        0x29B82,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b88",
        0x29B88,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b8e",
        0x29B8E,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b94",
        0x29B94,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29b9a",
        0x29B9A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack. NOTHING POINTS AT IT, and it tiles anyway.",
    ),
    (
        "sis_mobparts_29ba2",
        0x29BA2,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29baa",
        0x29BAA,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bb0",
        0x29BB0,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bb6",
        0x29BB6,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bbc",
        0x29BBC,
        6,
        ROM,
        "ONE SPRITE GROUP, format A, 1 cell. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bc2",
        0x29BC2,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bca",
        0x29BCA,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bd2",
        0x29BD2,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bde",
        0x29BDE,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bea",
        0x29BEA,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bf2",
        0x29BF2,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29bfa",
        0x29BFA,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c02",
        0x29C02,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c0a",
        0x29C0A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c12",
        0x29C12,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c1a",
        0x29C1A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c22",
        0x29C22,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c2a",
        0x29C2A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c32",
        0x29C32,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c3a",
        0x29C3A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c42",
        0x29C42,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c4a",
        0x29C4A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c52",
        0x29C52,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c5a",
        0x29C5A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c62",
        0x29C62,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c6a",
        0x29C6A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c72",
        0x29C72,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c7a",
        0x29C7A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c82",
        0x29C82,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c8e",
        0x29C8E,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29c9a",
        0x29C9A,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29ca2",
        0x29CA2,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29caa",
        0x29CAA,
        12,
        ROM,
        "ONE SPRITE GROUP, format B, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29cb6",
        0x29CB6,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29cbe",
        0x29CBE,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_mobparts_29cc6",
        0x29CC6,
        8,
        ROM,
        "ONE SPRITE GROUP, format A, 2 cells. The byte stream "
        "$1A8D2 walks from a frame's +$8; its length is the count "
        "byte's, and the region tiles with no slack.",
    ),
    (
        "sis_anim_210ca",
        0x210CA,
        84,
        ROM,
        "AN ANIMATION SCRIPT. Twenty frames and the $FFFFFFFF that ends it, every one in sis_frames_21082, and $210B2 held for ten ticks running. "
        "NAMED FROM THE SCRIPT STREAM, not from a sweep: $1D7xx's "
        "SCR_FRAMES hands this address to a record's +$5A cursor, "
        "and until it was named that operand was a bare cartridge "
        "address sitting inside data we already carry.",
    ),
    (
        "sis_anim_2111e",
        0x2111E,
        8,
        ROM,
        "AN ANIMATION SCRIPT. One frame, $2108E, and the $FFFFFFFF that ends it. "
        "NAMED FROM THE SCRIPT STREAM, not from a sweep: $1D7xx's "
        "SCR_FRAMES hands this address to a record's +$5A cursor, "
        "and until it was named that operand was a bare cartridge "
        "address sitting inside data we already carry.",
    ),
    (
        "sis_drawreq_16658",
        0x16658,
        52,
        ROM,
        "THE LONG LIST THE $0C OPCODE HANDS FOR FLAVOR $27, $FFFFFFFF-ended. "
        "NOT A FRAME LIST, whatever the opcode is called: its longs "
        "come in pairs and sis_anim_step advances by four, so a "
        "reader that steps this as frames takes the second of each "
        "pair for a frame and emits from a count. Six pairs. The first of each is a $166xx block opening $0A $06 and then sixty words, on a $7A stride; the second a $169xx block of a long count, nine, and nine words, on a $16 stride. "
        "Its targets are the layer below this one and have no cells "
        "yet.",
    ),
    (
        "sis_drawreq_1668c",
        0x1668C,
        52,
        ROM,
        "THE LONG LIST THE $0C OPCODE HANDS FOR FLAVOR $27, $FFFFFFFF-ended. "
        "NOT A FRAME LIST, whatever the opcode is called: its longs "
        "come in pairs and sis_anim_step advances by four, so a "
        "reader that steps this as frames takes the second of each "
        "pair for a frame and emits from a count. THE SAME TWELVE TARGETS AS sis_drawreq_16658 IN REVERSE, which is what makes it a second list rather than a continuation: $1DE7C runs this one after that one at a slower rate. "
        "Its targets are the layer below this one and have no cells "
        "yet.",
    ),
    (
        "sis_drawreq_21156",
        0x21156,
        60,
        ROM,
        "THE LONG LIST THE $0C OPCODE HANDS FOR FLAVOR $03, $FFFFFFFF-ended. "
        "NOT A FRAME LIST, whatever the opcode is called: its longs "
        "come in pairs and sis_anim_step advances by four, so a "
        "reader that steps this as frames takes the second of each "
        "pair for a frame and emits from a count. Seven pairs. The first of each IS a frame, in sis_frames_21126; the second a $1B9xx block of a long count, twelve, and twelve words, on a $1C stride. "
        "Its targets are the layer below this one and have no cells "
        "yet.",
    ),
    (
        "sis_drawreq_24e2a",
        0x24E2A,
        36,
        ROM,
        "THE LONG LIST THE $0C OPCODE HANDS FOR FLAVOR $19, $FFFFFFFF-ended. "
        "NOT A FRAME LIST, whatever the opcode is called: its longs "
        "come in pairs and sis_anim_step advances by four, so a "
        "reader that steps this as frames takes the second of each "
        "pair for a frame and emits from a count. Four pairs, and $1DB4A hands this same address to the SPAWN before SCR_FRAMES. The first of each is a small value, $4E to $A8 on an $1E stride, not a pointer; the second a $24Exx block of a long count, 112, and 112 words, on an $E4 stride. "
        "Its targets are the layer below this one and have no cells "
        "yet.",
    ),
    (
        "sis_strip_166c0",
        0x166C0,
        122,
        ROM,
        "A DRAW REQUEST'S STRIP, the `block` of struct sis_drawreq. "
        "ITS HEADER IS TWO BYTES, NOT ONE WORD, which is the whole "
        "point: $13490 takes the width with move.b (A2),D3b and the "
        "span with move.b (A5),D4b, 10 and 6 here, and reading the "
        "pair as a word sees $0A06. 2 + 2*10*6 is the 122 bytes to "
        "the next, and the six tile exactly. $135EE walks the words; "
        "$13FC8 reads the header alone.",
    ),
    (
        "sis_strip_1673a",
        0x1673A,
        122,
        ROM,
        "A DRAW REQUEST'S STRIP, the `block` of struct sis_drawreq. "
        "ITS HEADER IS TWO BYTES, NOT ONE WORD, which is the whole "
        "point: $13490 takes the width with move.b (A2),D3b and the "
        "span with move.b (A5),D4b, 10 and 6 here, and reading the "
        "pair as a word sees $0A06. 2 + 2*10*6 is the 122 bytes to "
        "the next, and the six tile exactly. $135EE walks the words; "
        "$13FC8 reads the header alone.",
    ),
    (
        "sis_strip_167b4",
        0x167B4,
        122,
        ROM,
        "A DRAW REQUEST'S STRIP, the `block` of struct sis_drawreq. "
        "ITS HEADER IS TWO BYTES, NOT ONE WORD, which is the whole "
        "point: $13490 takes the width with move.b (A2),D3b and the "
        "span with move.b (A5),D4b, 10 and 6 here, and reading the "
        "pair as a word sees $0A06. 2 + 2*10*6 is the 122 bytes to "
        "the next, and the six tile exactly. $135EE walks the words; "
        "$13FC8 reads the header alone.",
    ),
    (
        "sis_strip_1682e",
        0x1682E,
        122,
        ROM,
        "A DRAW REQUEST'S STRIP, the `block` of struct sis_drawreq. "
        "ITS HEADER IS TWO BYTES, NOT ONE WORD, which is the whole "
        "point: $13490 takes the width with move.b (A2),D3b and the "
        "span with move.b (A5),D4b, 10 and 6 here, and reading the "
        "pair as a word sees $0A06. 2 + 2*10*6 is the 122 bytes to "
        "the next, and the six tile exactly. $135EE walks the words; "
        "$13FC8 reads the header alone.",
    ),
    (
        "sis_strip_168a8",
        0x168A8,
        122,
        ROM,
        "A DRAW REQUEST'S STRIP, the `block` of struct sis_drawreq. "
        "ITS HEADER IS TWO BYTES, NOT ONE WORD, which is the whole "
        "point: $13490 takes the width with move.b (A2),D3b and the "
        "span with move.b (A5),D4b, 10 and 6 here, and reading the "
        "pair as a word sees $0A06. 2 + 2*10*6 is the 122 bytes to "
        "the next, and the six tile exactly. $135EE walks the words; "
        "$13FC8 reads the header alone.",
    ),
    (
        "sis_strip_16922",
        0x16922,
        122,
        ROM,
        "A DRAW REQUEST'S STRIP, the `block` of struct sis_drawreq. "
        "ITS HEADER IS TWO BYTES, NOT ONE WORD, which is the whole "
        "point: $13490 takes the width with move.b (A2),D3b and the "
        "span with move.b (A5),D4b, 10 and 6 here, and reading the "
        "pair as a word sees $0A06. 2 + 2*10*6 is the 122 bytes to "
        "the next, and the six tile exactly. $135EE walks the words; "
        "$13FC8 reads the header alone.",
    ),
    (
        "sis_tail_1699c",
        0x1699C,
        22,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_16658. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 9 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*9 is the 22 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_169b2",
        0x169B2,
        22,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_16658. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 9 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*9 is the 22 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_169c8",
        0x169C8,
        22,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_16658. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 9 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*9 is the 22 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_169de",
        0x169DE,
        22,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_16658. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 9 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*9 is the 22 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_169f4",
        0x169F4,
        22,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_16658. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 9 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*9 is the 22 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_16a0a",
        0x16A0A,
        22,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_16658. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 9 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*9 is the 22 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_1b908",
        0x1B908,
        28,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_21156. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 12 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*12 is the 28 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_1b924",
        0x1B924,
        28,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_21156. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 12 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*12 is the 28 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_1b940",
        0x1B940,
        28,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_21156. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 12 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*12 is the 28 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_1b95c",
        0x1B95C,
        28,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_21156. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 12 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*12 is the 28 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_1b978",
        0x1B978,
        28,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_21156. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 12 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*12 is the 28 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_1b994",
        0x1B994,
        28,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_21156. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 12 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*12 is the 28 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_1b9b0",
        0x1B9B0,
        28,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_21156. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 12 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*12 is the 28 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_24e4e",
        0x24E4E,
        228,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_24e2a. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 112 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*112 is the 228 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_24f32",
        0x24F32,
        228,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_24e2a. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 112 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*112 is the 228 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_25016",
        0x25016,
        228,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_24e2a. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 112 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*112 is the 228 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_tail_250fa",
        0x250FA,
        228,
        ROM,
        "A DRAW REQUEST'S TAIL, the `tail` of struct sis_drawreq, "
        "behind a pair in sis_drawreq_24e2a. AN INDEX WORD AND A COUNT WORD, "
        "not one long: $13620 doubles the index, $13630 takes the "
        "count, 112 here, and $13636 copies that many into "
        "sis_rlinks with move.w (A2)+,(A4)+. 4 + 2*112 is the 228 "
        "bytes to the next. EVERY INDEX IN THE IMAGE IS ZERO, which "
        "is how reading the two words as a long gave right lengths "
        "and the wrong shape.",
    ),
    (
        "sis_acidsolo",
        0x23D62,
        8,
        ROM,
        "THE PAIR $17346 PICKS FROM FOR REGION $05, one long per "
        "sis_rand(2) outcome, and the loop bound beside it is 1: the "
        "arm plants a SINGLE pool. sis_acidgroup holds the six-long "
        "sets the other regions take, and the two were one 56-byte "
        "cell until the chains they name got cells of their own. "
        "ADJACENT TO sis_acidlevtab AND NOT PART OF IT: the walker "
        "reaches this base from an immediate, never by running off the "
        "end of the pointers.",
    ),
    (
        "sis_acidgroup",
        0x23D6A,
        48,
        ROM,
        "TWO SETS OF SIX CHAINS, $23D6A and $23D82, one picked by "
        "sis_rand(2) for any region but $05, with the loop bound 6: "
        "the arm plants ALL SIX at once. Set 0's chains are eighteen "
        "stops each and set 1's are eight, which is the only thing "
        "that tells them apart; both cover the same corner of level "
        "6. $23D66 holds $23FFE, the chain "
        "tests/phosphor/diff_17346.rhai names in its header.",
    ),
    (
        "sis_acidchain0",
        0x23E22,
        20,
        ROM,
        "ONE ACID POOL'S ROUTE, region $05's first chain, four tiles around (60,58). A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidsolo, entry 0 "
        "of the pair.",
    ),
    (
        "sis_acidchain1",
        0x23FFE,
        16,
        ROM,
        "ONE ACID POOL'S ROUTE, region $05's second chain, three tiles around (59,57). A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidsolo, entry 1 "
        "of the pair.",
    ),
    (
        "sis_acidchain2",
        0x23E36,
        76,
        ROM,
        "ONE ACID POOL'S ROUTE, set 0's first, eighteen tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 0 "
        "of set 0.",
    ),
    (
        "sis_acidchain3",
        0x23E82,
        76,
        ROM,
        "ONE ACID POOL'S ROUTE, set 0's second, eighteen tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 1 "
        "of set 0.",
    ),
    (
        "sis_acidchain4",
        0x23ECE,
        76,
        ROM,
        "ONE ACID POOL'S ROUTE, set 0's third, eighteen tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 2 "
        "of set 0.",
    ),
    (
        "sis_acidchain5",
        0x23F1A,
        76,
        ROM,
        "ONE ACID POOL'S ROUTE, set 0's fourth, eighteen tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 3 "
        "of set 0.",
    ),
    (
        "sis_acidchain6",
        0x23F66,
        76,
        ROM,
        "ONE ACID POOL'S ROUTE, set 0's fifth, eighteen tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 4 "
        "of set 0.",
    ),
    (
        "sis_acidchain7",
        0x23FB2,
        76,
        ROM,
        "ONE ACID POOL'S ROUTE, set 0's sixth, eighteen tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 5 "
        "of set 0.",
    ),
    (
        "sis_acidchain8",
        0x2400E,
        36,
        ROM,
        "ONE ACID POOL'S ROUTE, set 1's first, eight tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 0 "
        "of set 1.",
    ),
    (
        "sis_acidchain9",
        0x24032,
        36,
        ROM,
        "ONE ACID POOL'S ROUTE, set 1's second, eight tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 1 "
        "of set 1.",
    ),
    (
        "sis_acidchain10",
        0x24056,
        36,
        ROM,
        "ONE ACID POOL'S ROUTE, set 1's third, eight tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 2 "
        "of set 1.",
    ),
    (
        "sis_acidchain11",
        0x2407A,
        36,
        ROM,
        "ONE ACID POOL'S ROUTE, set 1's fourth, eight tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 3 "
        "of set 1.",
    ),
    (
        "sis_acidchain12",
        0x2409E,
        36,
        ROM,
        "ONE ACID POOL'S ROUTE, set 1's fifth, eight tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 4 "
        "of set 1.",
    ),
    (
        "sis_acidchain13",
        0x240C2,
        36,
        ROM,
        "ONE ACID POOL'S ROUTE, set 1's sixth, eight tiles. A chain of "
        "struct sis_acid_node: an x and y tile, the index of the next "
        "stop scaled by four, and a zero. The live stops close into a "
        "cycle - the last one's next is 0 - and a stop whose x and y "
        "are both -1 ends the walk. REACHED ONLY THROUGH "
        "sis_acidgroup, entry 5 "
        "of set 1.",
    ),
    (
        "sis_ringoffs",
        0x1EF32,
        16,
        ROM,
        "A signed x and y pair per particle for $13ADE's ring, eight of "
        "them, and $13D38 walks the same sixteen bytes. THE LENGTH IS "
        "THE ROUTINE'S INDEXING, not a measured extent: the data "
        "carries on past them in the same shape, so nothing in it marks "
        "an end and the bound is that both routines lay out eight "
        "particles of two bytes each. IT SAID 32 UNTIL THE ROUTINES "
        "WERE READ, which contradicted the eight-particle reasoning in "
        "this very note: at_b reads ONE byte per coordinate and the "
        "cursor advances two per particle, so sixteen is the whole "
        "span. Ported as sis_partoffs.",
    ),
    # THE THREE CUE TABLES, $1EF42-$1EF79. They filled a 56-byte hole no
    # cell covered, because one array claimed the whole 1024-byte span a
    # SIGNED byte index can reach from the first of them and so claimed
    # eighteen other cells with it. Measured 2026-12-30: the gap is
    # exactly 6 + 6 + 2 longs and ends where sis_roundcue begins.
    (
        "sis_classcue",
        0x1EF42,
        0x18,
        ROM,
        "Six longs, the cue $13966 asks for after matching a record's "
        "class against the slot's. $13A60 reads the class with move.b "
        "then ext.w and ext.l, so the index is (int8_t)class - $1E as a "
        "SIGNED long and a class under $1E reads BELOW this table; "
        "tests/phosphor/diff_13966.rhai calls this the class sound table "
        "and its R4 walks that path. The values are $47 $49 $4B $4D $4F "
        "$51, the odd half of a run this table and sis_regioncue split "
        "between them.",
    ),
    (
        "sis_regioncue",
        0x1EF5A,
        0x18,
        ROM,
        "Six longs, $12896's own base six entries past sis_classcue, "
        "read as $1EF5A + (region - $1E) * 4. The values are $48 $4A "
        "$4C $4E $50 $52, the even half of the same run: two tables of "
        "six over one contiguous $47-$52, which is why a single array "
        "with an interleaved reading looked plausible.",
    ),
    (
        "sis_playercue",
        0x1EF72,
        8,
        ROM,
        "Two longs, $2F and $30, read by $1365C at $13868 as "
        "$1EF72 + index * 4 with a PLAYER index rather than a region, "
        "which is why there are two. THE ONLY ONE OF THE THREE SEEN "
        "READ IN RANGE: pc $01386E reads $1EF72 at frames 1033 and 2536 "
        "of the full playthrough, index 0. The other two are touched "
        "only by the BIOS checksum at frame 20.",
    ),
    (
        "sis_interptab",
        0x1EE6E,
        50,
        ROM,
        "The 25 words $1C61E interpolates between, indexed by the top "
        "six bits of its argument less twelve. MEASURED: idx 0 to 24 is "
        "one smooth ascending run, $376D to $6000, and idx 25 is zero "
        "with the words after it unrelated, so the run ends where the "
        "length says. The words BELOW the base are a different "
        "sequence, which is how the base is known to be the start. The "
        "routine can compute an index past 24 from a large argument; "
        "the game's own calls stay inside, 4 to 20 over 60 of them.",
    ),
    (
        "sis_oritab",
        0x24ADE,
        78,
        ROM,
        "The words $1C014 reads for each of a slot's four descriptor "
        "triplets, indexed by its clamped run and rise as s9 + s5 * 3 "
        "with s9 at most 2 and s5 at most $0C, which is 39 words. THE "
        "TWO TABLES CORROBORATE EACH OTHER: $24ADE + 78 is exactly "
        "$24B2C, where sis_oribias begins, and the words themselves "
        "stop being regular there - 13 through 33 in steps of one for "
        "the first seven rows, then 2082 through 2116 in steps of two "
        "for the last six. Loaded as a long immediate at $1C5D4.",
    ),
    (
        "sis_oribias",
        0x24B2C,
        13,
        ROM,
        "The signed byte $1C014 adds to each descriptor's second word, "
        "indexed by the same clamped rise, so $0C is the last index and "
        "13 bytes is the whole of it. MEASURED AND CORROBORATED: the "
        "bytes are -6 to -1 then seven zeros, a ramp that saturates "
        "exactly at the index the routine clamps to, and what follows "
        "at $24B39 is unrelated. Loaded as a long immediate at $1C5F4.",
    ),
    (
        "sis_blitslot",
        0x401F04,
        0x10,
        RAM,
        "FOUR LONGS, one registered descriptor each. $2A24 walks sis_blitflag beside it and writes the descriptor into the first free index, which is what makes these six tables one record split six ways rather than six tables. "
        "ONE OF THE SIX $2A24 REGISTRATION TABLES, whose addresses lived "
        "only in a comment in src/bios.h until $11654 became the first "
        "port to call bios_register. The cartridge does not touch them "
        "itself: the BIOS writes all six and bios_register models that "
        "write for the host.",
    ),
    (
        "sis_blitdest",
        0x401F14,
        8,
        RAM,
        "FOUR WORDS, the destination each registered descriptor blits to. $11654 passes $1800, $3000, $3800 and $3C00 here, each less the page bias. "
        "ONE OF THE SIX $2A24 REGISTRATION TABLES, whose addresses lived "
        "only in a comment in src/bios.h until $11654 became the first "
        "port to call bios_register. The cartridge does not touch them "
        "itself: the BIOS writes all six and bios_register models that "
        "write for the host.",
    ),
    (
        "sis_blitflag",
        0x401F1C,
        4,
        RAM,
        "FOUR BYTES, non-zero when the matching sis_blitslot index is taken. $2A4E tests for NON-ZERO rather than for the 2 it writes, so any value busies a slot. "
        "ONE OF THE SIX $2A24 REGISTRATION TABLES, whose addresses lived "
        "only in a comment in src/bios.h until $11654 became the first "
        "port to call bios_register. The cartridge does not touch them "
        "itself: the BIOS writes all six and bios_register models that "
        "write for the host.",
    ),
    (
        "sis_blitattr",
        0x401F20,
        8,
        RAM,
        "FOUR WORDS, the attribute each registered descriptor carries. $11654 passes $1E to all eight of its calls. "
        "ONE OF THE SIX $2A24 REGISTRATION TABLES, whose addresses lived "
        "only in a comment in src/bios.h until $11654 became the first "
        "port to call bios_register. The cartridge does not touch them "
        "itself: the BIOS writes all six and bios_register models that "
        "write for the host.",
    ),
    (
        "sis_blitzero",
        0x401F28,
        8,
        RAM,
        "FOUR WORDS the registration CLEARS and nothing here sets. Named for what is known about it, which is only that $2A24 zeros the matching index. "
        "ONE OF THE SIX $2A24 REGISTRATION TABLES, whose addresses lived "
        "only in a comment in src/bios.h until $11654 became the first "
        "port to call bios_register. The cartridge does not touch them "
        "itself: the BIOS writes all six and bios_register models that "
        "write for the host.",
    ),
    (
        "sis_blitlive",
        0x401F30,
        4,
        RAM,
        "FOUR BYTES set to 1 as the registration's last write. Separate from sis_blitflag, which is written 2 at the same moment: nothing found so far reads one without the other. "
        "ONE OF THE SIX $2A24 REGISTRATION TABLES, whose addresses lived "
        "only in a comment in src/bios.h until $11654 became the first "
        "port to call bios_register. The cartridge does not touch them "
        "itself: the BIOS writes all six and bios_register models that "
        "write for the host.",
    ),
    (
        "sis_ranksdesc",
        0x228EE,
        12,
        ROM,
        '"ENTER THE RANKS OF THE" at $23164, the upper half of the high '
        "score entry banner; sis_troublemakers below carries the lower. "
        "$11B18 registers both and retires both, which is the only thing "
        "pairing them: the link at +$8 is zero. Declared in C as "
        "sis_ranksdesc, and src/initials.c spelled this address as a "
        "bare DESC_B until it was.",
    ),
    (
        "sis_roundbanner",
        0x2291E,
        72,
        ROM,
        "TWO DESCRIPTOR CHAINS OF THREE RECORDS EACH, the level banner "
        "$10504 raises before the bonus payout and retires once it is "
        "paid. +$00 is taken below level 2 and +$24 from level 2 up, "
        "both at bank $3000: $1092C is a `moveq #2` against the level "
        "word with a `ble`, so the fork is at the level and not at the "
        "player count. Each chain is rows 8, 9 and $0B of column 8, "
        "which is three lines of a centered caption. "
        "THE SIX DESCRIPTORS AFTER IT ARE sis_roundhud's TARGETS and "
        "are reached only through that pointer table, which is why the "
        "length stops at $22966 rather than running on.",
    ),
    (
        "sis_rounddesc",
        0x22966,
        180,
        ROM,
        "THE PER-LEVEL ROUND BANNERS $10928 puts up, fifteen records of "
        "twelve bytes: six chains for sis_roundhud, six for "
        "sis_roundbonus, and the three the silly race's bonus chain "
        "links on to for EVERYTHING YOU KNOW IS WRONG. Declared in C as "
        "sis_rounddesc and checked by romcells.py --desc.\n"
        "THE LAST THREE ARE ONLY REACHABLE BY LINK. Counting the two "
        "directories gives twelve and stops short; following the +$8 "
        "pointers is what finds $229F6, $22A02 and $22A0E.",
    ),
    (
        "sis_faultdesc",
        0x22A1A,
        12,
        ROM,
        'THE "SOFTWARE EXCEPTION ERROR" BANNER at $22F2E, twelve bytes '
        "on the descriptor shape sis_creditdesc below documents: column "
        "7, row $C, the string pointer, and a null chain. $147A4 is its "
        "only xref and $147EC retires it again.\n"
        "IT IS THE OTHER HALF OF sis_faultcode. $100D8 records the "
        "exception number D0 carries and rejoins the cartridge entry, "
        "and $14774 branches three ways on what it left: a negative "
        "code is the ordinary boot and skips the block, a code of "
        "exactly zero puts this descriptor up for 30 ticks or until a "
        "start button is pressed, and a positive code clears the master "
        "word without a banner. So the one value that shows a message "
        "is 0, which is what $100D8 stores when D0 was zero.",
    ),
    (
        "sis_copyline",
        0x22A26,
        24,
        ROM,
        "THE ATTRACT PAGE'S BOTTOM TWO LINES: a rule at column $C row "
        "$1C and '@ 1984 ATARI GAMES' on the row under it. $11654 "
        "pushes both, src/credits.c blits the rule at $1800 and the "
        "copyright after it.\n"
        "WAS THE HEAD OF sis_creditdesc, split out 2026-12-30. That "
        "cell ran $22A26-$22A9D over ten records and the note already "
        "said what they were: two headers, a chained pair belonging to "
        "another screen, and two groups of three. One span over four "
        "unrelated groups let three files reach in at a constant "
        "offset, and &sis_creditdesc[2] reading 'MOTION  OBJECT' is "
        "what a cell boundary is supposed to prevent.",
    ),
    (
        "sis_mobtest",
        0x22A3E,
        24,
        ROM,
        "THE OBSCURING TEST'S TITLE, two chained descriptors: $22A3E "
        "carries +6 of $02 and +8 of $00022A4A, so one blit draws "
        "'MOTION  OBJECT' and 'OBSCURING TEST' under it. $1A016 pushes "
        "the first, inside $19FF4.\n"
        "IT SAT INSIDE sis_creditdesc BY STRIDE ALONE and the credits "
        "page never reaches it; the old note had called the pair "
        "orphans before $1A016 was found. Split out 2026-12-30.",
    ),
    (
        "sis_push1start",
        0x22A56,
        36,
        ROM,
        "'PUSH 1 PLAYER START' AT THREE ROWS, column $B and rows $18, "
        "$19 and $1A. src/gamestate.c picks one of the three rather "
        "than drawing all of them, which is what three identical "
        "strings at consecutive rows are for: the prompt moves up the "
        "screen as the lines above it fill.\n"
        "Atari stores the text three times over, once per descriptor, "
        "because a 1984 compiler pooled no literals; our three point "
        "at one object. Split out of sis_creditdesc 2026-12-30.",
    ),
    (
        "sis_push12start",
        0x22A7A,
        36,
        ROM,
        "'PUSH 1 OR 2 PLAYER START' AT THREE ROWS, column $9 and the "
        "same rows $18 to $1A as sis_push1start, which is the other "
        "arm of the same choice: one prompt per coinage, three "
        "positions each. src/credits.c pushes these three.\n"
        "Split out of sis_creditdesc 2026-12-30. $22A9E after it is "
        "sis_paltest_desc, which the credits page does not reach "
        "either; the old cell's length stopped where its reader did "
        "rather than where the group does.",
    ),
    (
        "sis_attract_page",
        0x400392,
        2,
        RAM,
        "WHICH ATTRACT PAGE IS SHOWING, 0 through 2, and the gap between "
        "sis_master and sis_level is exactly its two bytes. $1101E's "
        "state 1 is the whole mechanism: when sis_pagetimer runs out it "
        "steps this word, wraps anything over 2 back to 0 and calls "
        "$11452 for the new page's setup; reaching 0 hands the state "
        "machine to $10FCE. $11654 is page 2's setup instead of $11452's, "
        "and state 2 arrives at page 2 directly.\n"
        "A WORD, and read signed: $1101E compares it with `cmp.w` and "
        "tests the step with a signed branch. Page 2 is the one that "
        "DIMS: $28232 reads this word and subtracts $2000 from every "
        "blit priority on page 2, and skips the underline rule it would "
        "otherwise draw at $1800.",
    ),
    (
        "sis_level",
        0x400394,
        2,
        RAM,
        "THE LEVEL, ZERO BASED, which is what every reader of this "
        "cell is really asking. Measured on the genuine ROM: it holds "
        "0 through attract's level 1 demo and 1 through level 2, and "
        "poking 5 at the transition builds level 6. It was called "
        "sis_level because $1C014 tests it against 4 to decide "
        "whether a STILL marble gets a tilt - but that test is "
        "`is this level 5`, not a tilt mode, and src/phys.c's own "
        "comment already called it the level word while the macro "
        "said otherwise. $1912C gates on 4 and $1844A on 3 the same "
        "way. board.c reached it as B_TOGGLE and board_rsp.c spells "
        "it .lvl, which was the only name that was right.",
    ),
    (
        "sis_paltab",
        0x1FBD0,
        64,
        ROM,
        "The 32 words $26B10 copies into the color RAM base, which is "
        "where its length comes from: the ROM's byte counter trips at "
        "32 exactly, so 64 bytes is the routine's own bound rather than "
        "a measured extent. $121A6 clears that base just before, which "
        "is what makes the copy observable at all. Read by the "
        "substituted $26B10 at Atari's address.",
    ),
    # $1BBAA'S THREE TABLES, and they tile $24A94 to $24AC5 exactly with
    # no gap, which is how the middle one's extent was measured. The six
    # pointers at $24AAE read $24A9A, $24A9C, $24AA0, $24AA4, $24AA8 and
    # $24AAA - all of them inside the run between the thresholds and the
    # pointer table, so that run is the lists and its length is the
    # difference. $24AAE minus $24A94 is $1A, six threshold bytes plus
    # $14 of lists.
    (
        "sis_markodds",
        0x24A94,
        6,
        ROM,
        "One threshold byte per level, read at $1BBD6 and compared "
        "UNSIGNED against sis_markroll: 0, $C8, $AF, $96, $7D, $64. "
        "$1BBE0's `bls` exits when the threshold is at or below the "
        "roll, so the routine is armed on roughly 200 draws in 256 at "
        "level 2 and 100 in 256 at level 6, and NEVER on level 1, whose "
        "byte is zero. Six bytes because six is the game's level count "
        "and the seventh byte is the first level's region list.",
    ),
    (
        "sis_markregion",
        0x24A9A,
        0x14,
        ROM,
        "Six $FF-terminated region lists, one per level, which $1BBFC "
        "walks a byte at a time against each marble's +$1B: level 1's "
        "is EMPTY - a bare $FF, which $1BBE4 tests before the walk "
        "starts and exits on - and the rest hold $09/$0A, $06/$07/$08, "
        "$07/$08/$0A, $14, and $08/$09. The extent is the gap between "
        "the thresholds above and the pointer table below, and every "
        "one of that table's six longs lands inside it.",
    ),
    (
        "sis_markregtab",
        0x24AAE,
        0x18,
        ROM,
        "Six longs, one per level, each the start of a list in "
        "sis_markregion above. $1BBB4's `asl.w #2` on the level word is "
        "where the four-byte stride comes from. Read by the substituted "
        "$1BBAA at Atari's address.",
    ),
    # $26B2A'S TWO TABLES, and their extents corroborate each other the
    # way the $1B12A set below does. The slice base is where sis_paltab
    # ends: $1FBD0 plus 64 is $1FC10 exactly. The slices run to the
    # pointer table at $20534, which is $924 of gap - and $924 is six
    # slices of $186, where $186 is the routine's own stride
    # (`mulu.w #0xc3` then `add.l D0,D0`, so $C3 words). Six is the
    # game's level count. Two independent facts landing on one number.
    (
        "sis_lvlslice",
        0x1FC10,
        0x924,
        ROM,
        "The six $C3-word level slices $26B2A copies through the "
        "pointer table below, indexed by the level it is handed. "
        "$26B32 and $26B36 derive the stride as $C3 words, which is "
        "where $186 comes from, and six of those reach exactly the "
        "table at $20534. Read by the substituted $26B2A at Atari's "
        "address.",
    ),
    (
        "sis_lvltab",
        0x20534,
        0x30C,
        ROM,
        "The $C3 destination pointers $26B2A walks, one long per word "
        "of the slice: $26B4C through $26B5A read a pointer, store one "
        "word through it and step the table by four until the counter "
        "trips at $C3. The length is the routine's own bound, the way "
        "sis_paltab's 64 bytes are.",
    ),
    # $1B12A'S RECORD TABLES, one per record type, and the set is
    # measured by TWO CHAINS THAT CORROBORATE EACH OTHER. The tables
    # are adjacent in ROM, so each one's end is the next one's start;
    # the record arrays they point at are adjacent in work RAM, so the
    # same is true there on each type's own stride. sis_drivetab below
    # was measured independently and lands exactly on sis_extab_t0e,
    # which is the chain arriving at an answer already known.
    (
        "sis_idmap",
        0x1F0E2,
        124,
        ROM,
        "The lookup $1A7A8 sorts through: one pointer per object slot, "
        "which is where the length comes from and what corroborates it. "
        "MEASURED as 31 entries on an exact $E stride, $4001DC through "
        "$40038D, with entry 31 off the stride and out of work RAM - "
        "and 31 is SIS_OLIST_NSLOTS, the slot count the port already "
        "had. The records begin where sis_extab_t1's end, which is the "
        "same chain $1B12A's tables sit in. Loaded as a long immediate "
        "at $1A7C0 and read by the sort's compare.",
    ),
    # THE SIX RESPAWN POINT LISTS at $1F1D8-$1FBCF, named by
    # sis_respawntab's six longs at $1EF1A and abutting with no gap.
    #
    # MAPPED 2026-12-30, AND THEY WERE ALREADY C. romdata.py has carried
    # all 632 points since before this map had a cell for any of them,
    # which is why 2552 bytes of recovered source read as a hole: being
    # transcribed and being DECLARED are different facts, and only the
    # second one arms the overlap check.
    (
        "sis_respawnpts1",
        0x1F1D8,
        240,
        ROM,
        "LEVEL 1'S 59 RESPAWN POINTS and the $FF that ends them, four "
        "bytes each as struct sis_respawn_pt. sis_respawntab[0] names "
        "the list. ALREADY RECOVERED: tools/romdata.py transcribes all "
        "six into respawn_lvl1 and re-encodes them against these bytes, "
        "and the cell is what finally pins the extent.",
    ),
    (
        "sis_respawnpts2",
        0x1F2C8,
        320,
        ROM,
        "LEVEL 2'S 79 RESPAWN POINTS and the $FF that ends them, four "
        "bytes each as struct sis_respawn_pt. sis_respawntab[1] names "
        "the list. ALREADY RECOVERED: tools/romdata.py transcribes all "
        "six into respawn_lvl2 and re-encodes them against these bytes, "
        "and the cell is what finally pins the extent.",
    ),
    (
        "sis_respawnpts3",
        0x1F408,
        352,
        ROM,
        "LEVEL 3'S 87 RESPAWN POINTS and the $FF that ends them, four "
        "bytes each as struct sis_respawn_pt. sis_respawntab[2] names "
        "the list. ALREADY RECOVERED: tools/romdata.py transcribes all "
        "six into respawn_lvl3 and re-encodes them against these bytes, "
        "and the cell is what finally pins the extent.",
    ),
    (
        "sis_respawnpts4",
        0x1F568,
        640,
        ROM,
        "LEVEL 4'S 159 RESPAWN POINTS and the $FF that ends them, four "
        "bytes each as struct sis_respawn_pt. sis_respawntab[3] names "
        "the list. ALREADY RECOVERED: tools/romdata.py transcribes all "
        "six into respawn_lvl4 and re-encodes them against these bytes, "
        "and the cell is what finally pins the extent.",
    ),
    (
        "sis_respawnpts5",
        0x1F7E8,
        420,
        ROM,
        "LEVEL 5'S 104 RESPAWN POINTS and the $FF that ends them, four "
        "bytes each as struct sis_respawn_pt. sis_respawntab[4] names "
        "the list. ALREADY RECOVERED: tools/romdata.py transcribes all "
        "six into respawn_lvl5 and re-encodes them against these bytes, "
        "and the cell is what finally pins the extent.",
    ),
    (
        "sis_respawnpts6",
        0x1F98C,
        580,
        ROM,
        "LEVEL 6'S 144 RESPAWN POINTS and the $FF that ends them, four "
        "bytes each as struct sis_respawn_pt. sis_respawntab[5] names "
        "the list. ALREADY RECOVERED: tools/romdata.py transcribes all "
        "six into respawn_lvl6 and re-encodes them against these bytes, "
        "and the cell is what finally pins the extent.",
    ),
    # THE SIX DRIVE SPAWN LISTS at $1DF26-$1E0D5, one per level, each a
    # run of struct sis_spawn_rec ended by a record whose band_lo is
    # $FF. They abut with no gap and the sixth ends the run: the record
    # model breaks on the very next long, $1E0D6 holding 6 where a band
    # pair would be.
    #
    # MAPPED 2026-12-30. sis_awardmap above was 32 bytes and reached 18
    # bytes into the first of them; the overlap check could not see it,
    # having only the NEXT CELL to compare against and $1EB3A being the
    # next. Declaring these is what made it fail.
    #
    # CARRIED BY tools/scriptgen.py AND NOT BY romdata.py, as
    # sis_script_level1 through sis_script_level6, whose entries point
    # into the decoded stream rather than at $1D40C. These cells are
    # the bytes that generator reads; there is no PORTED_ROMDATA row
    # because that table pairs a cell with an array romdata.py emits.
    (
        "sis_script_level1",
        0x1DF26,
        84,
        ROM,
        "LEVEL 1'S SPAWN POINTS, 13 of them and the $FF that ends them. "
        "A record's two bytes are POSITIONS ALONG THE COURSE, rows of "
        "the scrolling height field: $12DFA is handed the scroll "
        "position before and after a move and plants the record whose "
        "row the course has just come into, retiring it at the other. "
        "sis_script_levels[0] names the list; a record whose script "
        "is null rolls one out of sis_script_subtabs instead.\n"
        "THE CELL IS NAMED FOR THE ARRAY, and that is what makes it "
        "recovered rather than merely transcribed: extents.py matches "
        "a cell against the extern declarations in src/, so a cell "
        "called sis_spawn1 could never match an array called "
        "sis_script_level1 however completely scriptgen generated it. "
        "All six lists, the directory above and the sub-tables were "
        "generated and linked for as long as they were misnamed.",
    ),
    (
        "sis_script_level2",
        0x1DF7A,
        60,
        ROM,
        "LEVEL 2'S SPAWN POINTS, 9 of them and the $FF that ends them. "
        "A record's two bytes are POSITIONS ALONG THE COURSE, rows of "
        "the scrolling height field: $12DFA is handed the scroll "
        "position before and after a move and plants the record whose "
        "row the course has just come into, retiring it at the other. "
        "sis_script_levels[1] names the list; a record whose script "
        "is null rolls one out of sis_script_subtabs instead.",
    ),
    (
        "sis_script_level3",
        0x1DFB6,
        30,
        ROM,
        "LEVEL 3'S SPAWN POINTS, 4 of them and the $FF that ends them. "
        "A record's two bytes are POSITIONS ALONG THE COURSE, rows of "
        "the scrolling height field: $12DFA is handed the scroll "
        "position before and after a move and plants the record whose "
        "row the course has just come into, retiring it at the other. "
        "sis_script_levels[2] names the list; a record whose script "
        "is null rolls one out of sis_script_subtabs instead.",
    ),
    (
        "sis_script_level4",
        0x1DFD4,
        78,
        ROM,
        "LEVEL 4'S SPAWN POINTS, 12 of them and the $FF that ends them. "
        "A record's two bytes are POSITIONS ALONG THE COURSE, rows of "
        "the scrolling height field: $12DFA is handed the scroll "
        "position before and after a move and plants the record whose "
        "row the course has just come into, retiring it at the other. "
        "sis_script_levels[3] names the list; a record whose script "
        "is null rolls one out of sis_script_subtabs instead.",
    ),
    (
        "sis_script_level5",
        0x1E022,
        36,
        ROM,
        "LEVEL 5'S SPAWN POINTS, 5 of them and the $FF that ends them. "
        "A record's two bytes are POSITIONS ALONG THE COURSE, rows of "
        "the scrolling height field: $12DFA is handed the scroll "
        "position before and after a move and plants the record whose "
        "row the course has just come into, retiring it at the other. "
        "sis_script_levels[4] names the list; a record whose script "
        "is null rolls one out of sis_script_subtabs instead.",
    ),
    (
        "sis_script_level6",
        0x1E046,
        144,
        ROM,
        "LEVEL 6'S SPAWN POINTS, 23 of them and the $FF that ends them. "
        "A record's two bytes are POSITIONS ALONG THE COURSE, rows of "
        "the scrolling height field: $12DFA is handed the scroll "
        "position before and after a move and plants the record whose "
        "row the course has just come into, retiring it at the other. "
        "sis_script_levels[5] names the list; a record whose script "
        "is null rolls one out of sis_script_subtabs instead.",
    ),
    # THE FOURTEEN ANIMATION SEQUENCES at $20C14-$20EA3, thirteen of
    # them here and sis_animempty above the fifth. A sequence is a run
    # of longs naming one frame each and ended by $FFFFFFFF; $149A8 is
    # the walk that follows one.
    #
    # MAPPED 2026-12-30, and src/sequence.h had thirteen #define of
    # these addresses before that. Its note said there was nothing here
    # for romdata.py to transcribe because $15460 stores the address
    # and never reads through it, which was wrong twice over: the data
    # is 150 frame pointers, and a reader elsewhere is still a reader.
    (
        "sis_anim_rest",
        0x20C18,
        48,
        ROM,
        "THE SEQUENCE A RECORD FALLS BACK TO. $14CC4 and $14CCA plant it in both fields at a spawn, the stop arm compares against it, and $15460's modes 0 and 3 reach it when neither axis wants to move. FRAME POINTERS AND A SENTINEL, 11 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_x_pos",
        0x20C48,
        36,
        ROM,
        "Modes 0 and 3, stepping toward a larger x. FRAME POINTERS AND A SENTINEL, 8 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_y_pos",
        0x20C6C,
        36,
        ROM,
        "Modes 0 and 3, stepping toward a larger y. y wins when both axes want to move. FRAME POINTERS AND A SENTINEL, 8 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_y_neg",
        0x20C90,
        36,
        ROM,
        "Modes 0 and 3, stepping toward a smaller y. FRAME POINTERS AND A SENTINEL, 8 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_x_neg",
        0x20CB4,
        36,
        ROM,
        "Modes 0 and 3, stepping toward a smaller x. FRAME POINTERS AND A SENTINEL, 8 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_mode1",
        0x20CD8,
        140,
        ROM,
        "Mode 1's own, and the longest of the fourteen. FRAME POINTERS AND A SENTINEL, 34 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_mode2",
        0x20D64,
        8,
        ROM,
        "Mode 2's own, a single frame. The arm that reads what is already there, stepping back while the cursor is within four entries of home. FRAME POINTERS AND A SENTINEL, 1 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_mode6",
        0x20D6C,
        108,
        ROM,
        "Mode 6's own. FRAME POINTERS AND A SENTINEL, 26 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_m4_x_pos",
        0x20DD8,
        20,
        ROM,
        "Mode 4 facing a larger x, from the velocity copy at +$1C. FRAME POINTERS AND A SENTINEL, 4 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_m4_y_pos",
        0x20DEC,
        20,
        ROM,
        "Mode 4 facing a larger y. The tie goes to y, $155E2's cmp.l being followed by ble. FRAME POINTERS AND A SENTINEL, 4 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_m4_y_neg",
        0x20E00,
        20,
        ROM,
        "Mode 4 facing a smaller y. FRAME POINTERS AND A SENTINEL, 4 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_m4_x_neg",
        0x20E14,
        20,
        ROM,
        "Mode 4 facing a smaller x. FRAME POINTERS AND A SENTINEL, 4 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_anim_mode5",
        0x20E28,
        124,
        ROM,
        "Mode 5's own. FRAME POINTERS AND A SENTINEL, 30 of each: a sequence is a "
        "run of longs naming one frame each, ended by $FFFFFFFF. The "
        "walk at $149A8 follows it and stops on that long.",
    ),
    (
        "sis_acidseq_xpos",
        0x20EA4,
        0x20,
        ROM,
        "The animation script $1D242 picks when an acid record's x step "
        "is positive, which the Ghidra decompile shows as "
        "PTR_DAT_00020EA4. A script is a list of longs ending in "
        "$FFFFFFFF - sis_1725a walks it until that terminator - and this "
        "one holds seven entries plus the terminator, read off the "
        "running ROM. NAMED FOR THE SIGN THAT SELECTS IT and not for a "
        "direction: dx > 0 is not 'right' in an isometric game, and "
        "docs/record-format.md is still unpicking two porter-invented "
        "names. The four scripts are contiguous - $20EA4 + $20 is "
        "$20EC4, + $20 is $20EE4, + $40 is $20F24, + $40 ends the run - "
        "so each extent is bounded by its neighbour as well as by its "
        "own terminator. All four begin with the same $21786 entry.",
    ),
    (
        "sis_acidseq_ypos",
        0x20EC4,
        0x20,
        ROM,
        "The dy > 0 script, seven entries plus the terminator. Taken "
        "before the x arm: $1D242 tests dy first.",
    ),
    (
        "sis_acidseq_yneg",
        0x20EE4,
        0x40,
        ROM,
        "The dy < 0 script, and twice the length of the two above - "
        "fifteen entries plus the terminator. Why two of the four are "
        "long and two short is not established.",
    ),
    (
        "sis_acidseq_rest",
        0x20F24,
        0x40,
        ROM,
        "The script taken when neither arm fires, fifteen entries plus "
        "the terminator. The port reaches it through a plain `else`, so "
        "'rest' describes the selector and not an observed behaviour.",
    ),
    (
        "sis_rng",
        0x4003A6,
        2,
        RAM,
        "The LFSR seed, read and written by the rand routine itself: "
        "$13AA2 is `move.w $004003A6.L,d0` and the store comes back to "
        "the same absolute. Two bytes because the routine reads and "
        "writes a WORD there. Every caller that looked like it carried "
        "this cell - struct sis_foe's `rng`, the wave contexts - was "
        "carrying something the callee already owns.",
    ),
    (
        "sis_stepx",
        0x244B6,
        0x20,
        ROM,
        "The x deltas $19976 indexes by a mini record's facing byte, "
        "loaded as `movea.l #$000244B6,a1` and read as a word that the "
        "routine shifts left 8 before adding to pos_x. Sixteen words, "
        "the facing being a byte the game keeps in 0 through $F - the "
        "same indexing sis_solidmap above is bounded by - and $244D6 "
        "begins exactly $20 further on, which bounds it from the other "
        "side.",
    ),
    (
        "sis_stepy",
        0x244D6,
        0x20,
        ROM,
        "The y deltas for the same index, from $1999C's `movea.l "
        "#$000244D6,a1`. The pair is read together in one routine and "
        "nothing else reaches either.",
    ),
    (
        "sis_palscatter_src",
        0x24514,
        0x180,
        ROM,
        "The 192 words $1A41E scatters into the palette, from its "
        "`movea.l #$00024514,a1`. Read as a straight run, one word an "
        "entry, against the pointer table below.",
    ),
    (
        "sis_palscatter_dst",
        0x24694,
        0x300,
        ROM,
        "The 192 DESTINATIONS for those words, from $1A41E's `move.l "
        "#$00024694,d1`: one long an entry, each an absolute address "
        "inside sis_palette. NOT A STRAIGHT RUN - the first entries "
        "step through $B00400 by twos and the last eight are $B002E0 "
        "to $B002EE, so the table has to be READ rather than computed, "
        "which is the whole reason $1A41E indirects at all. "
        "THE TWO SIZES CHECK EACH OTHER AND THE MAP: 192 words put "
        "this table's base exactly at the source's end, and 192 longs "
        "end it exactly at sis_terrainbank, with no slack either side.",
    ),
    (
        "sis_proxrecs",
        0x24AC6,
        0x10,
        ROM,
        "SHAPE: const uint32_t[4] = { $400018, $4000FA, $4009A4, "
        "$400A20 } - the two PLAYER slots on the $E2 stride and the two "
        "MARBLE records on $7C, read off the live ROM. $1BC88 walks it "
        "with `asl.w #2` then `movea.l (0,a0,d0w),a3` and tests the "
        "fetched record's +$18 status, which is what says the entries "
        "are records rather than tables. "
        "THE SCAN IS LEVEL-GATED AND THAT BOUNDS IT: $1BCA6 seeds the "
        "count at 4 and $1BCBA drops it to 2 unless the level word is "
        "1, 3 or 5, so four entries is the most the ROM ever reaches. "
        "ADJACENT: $10 bytes ends exactly at $24AD6 where sis_proxvel "
        "begins, which bounds it from the other side too. "
        "The port carried this as `ac6t` on struct sis_t6g; $1BCE6 "
        "loads it as `movea.l #$00024AC6,a0`, so it was never a "
        "caller's choice.",
    ),
    (
        "sis_proxvel",
        0x24AD6,
        8,
        ROM,
        "SHAPE: const int8_t[8] = { 8, 8, 9, 9, $0A, $0B, $0C, $0D }. "
        "$1BC88 holds the base in A4 from $1BC9A's `movea.l "
        "#$00024AD6,a4` and reads it at four sites as `move.b "
        "(0,a0,d0w),d0` followed by ext.w/ext.l, then shifts the result "
        "left twelve into a velocity. "
        "THE INDEX IS AN ABSOLUTE VELOCITY WORD, not a bounded one: "
        "$1BE36 takes the record's +$00 high word and negates it when "
        "negative, so a fast enough marble indexes past the end and the "
        "ROM reads whatever follows. The extent here is the NEIGHBOUR "
        "rather than the indexing - the eight bytes end at $24ADE where "
        "an unrelated word ramp ($000D, $000E, $000F ...) starts. "
        "The port carried this as `ad6t`.",
    ),
    (
        "sis_planes",
        0x24B5E,
        256,
        ROM,
        "SIXTEEN PLANES OF COLLISION GEOMETRY, which the seven lists in "
        "sis_planetab point into: a normal of three words, a bounding "
        "box of six signed bytes, an origin of three more, and a spare. "
        "Sixteen bytes each, which is $1CD00's own `moveq 0x10,D0` at "
        "$1D054 plus the seven pointers landing $10, $30, $20, $30, "
        "$10 and $30 apart.\n"
        "A LIST ENDS INSIDE A NORMAL. $1CDD4 compares the first word "
        "against $800 and, when it is larger, takes $1000 off it and "
        "stops after that plane, so the x normal of a list's last entry "
        "carries both the value and the marker. There is no terminator "
        "record.\n"
        "THE EXTENT IS FIXED FROM BOTH ENDS: sis_rstep1 ends at $24B5D "
        "and sis_planetab begins at $24C5E, and sixteen records fill "
        "exactly the $100 between them.",
    ),
    (
        "sis_planetab",
        0x24C5E,
        0x1C,
        ROM,
        "SHAPE: const uint32_t[7] = { $24B5E, $24B6E, $24B9E, $24BBE, "
        "$24BEE, $24BFE, $24C2E }, every pointer landing in the block "
        "immediately below the table. "
        "$1CD00 indexes it with a SIGN-EXTENDED BYTE scaled by four - "
        "`move.b d1b,d0b; ext.w; asl.w #2` at $1CDBC - against "
        "$1CDC2's `movea.l #$00024C5E,a0`, then reads the first word of "
        "the entry and compares it with $800. "
        "THE NEIGHBOUR SET THE EXTENT, AND IT CORRECTED A GUESS. The "
        "bytes after the seventh pointer read as a zero long, so $20 "
        "looked right and would have taken a terminator in; the "
        "generator refused it as overlapping sis_pentab at $24C7A. "
        "That zero is sis_pentab's first long, not this table's end, "
        "so seven pointers and $1C is the whole of it. The port "
        "carried this as `c5et`.",
    ),
    (
        "sis_solidmap",
        0x24496,
        0x20,
        ROM,
        "The 16 words $19460 tests a map point against, loaded as "
        "`movea.l #$00024496,a0` and indexed by the tile row - the "
        "routine range-checks both coordinates to 0 through $F first "
        "and answers solid outside that, so sixteen words is the "
        "indexing's whole reach rather than a measured extent. One bit "
        "per column; the row is read as a word and shifted by x.",
    ),
    (
        "sis_olist",
        0x4001DC,
        31 * 0x0E,
        RAM,
        "The object-slot records sis_idmap above points into, one per "
        "slot. The extent is not inferred: the live table holds $4001DC, "
        "$4001EA, $4001F8 and on, an exact $0E stride, and sis_idmap's "
        "own note measures 31 of them ending at $40038D - which is one "
        "byte before sis_spawn's send cell at $40038E, so the array is "
        "bounded on both sides. A $0E stride is a TYPE, Atari's ROM "
        "having come from C, and the type already existed: struct "
        "sis_extent_head in src/extents.h is 1 + 1 + 12, which "
        "src/display.c casts an idmap-resolved record to. $18F46 reads "
        "the first two bytes as a (type, index) handle.",
    ),
    (
        "sis_yscroll",
        0x400000,
        2,
        RAM,
        "THE VERTICAL SCROLL THE GAME STAGES, which the latch arm copies "
        "forward to sis_yscroll_live for publishing. NINETEEN REFERENCES "
        "and the writers are the course builders: $10504 twice, $1464A, "
        "$11452 and $13EE6, with $13EE6, $1344C, $10504 and $28D02 "
        "reading it back. $28788 only reads it, and only inside the "
        "latch arm.\n"
        "THE AXIS IS THE HARDWARE'S. See sis_vreg_xscroll: the value "
        "ends up in $82_0000, which the emulator decodes as yscroll, and "
        "our retired board.c had the pair inverted.",
    ),
    (
        "sis_yscroll_live",
        0x400002,
        2,
        RAM,
        "THE PUBLISHED VERTICAL SCROLL, read by $287C2 every frame and "
        "written to sis_vreg_yscroll. The latch arm at $287AC refreshes "
        "it from sis_yscroll; without the latch the same value is "
        "republished, which is what makes the register write "
        "unconditional and the copy conditional.",
    ),
    (
        "sis_snd_state",
        0x4003EE,
        1,
        RAM,
        "A THREE-STATE MARKER PAIRED WITH sis_snd_timer, and $1464A "
        "writes BOTH FROM ONE VALUE: $14744 stores D0's byte here and "
        "$1474C sign-extends the same D0 into the timer word. $11654 "
        "writes 1 on one path and 2 on another, and $28878 clears it "
        "when the BIOS queue query answers zero.\n"
        "THE NAME IS FOR WHAT THE READER DOES, as sis_frame_latch's is: "
        "$1101E holds both reads and pairs them with the timer. At "
        "$110EA a value of exactly 1 with a timer of $18 or more prints "
        "the one-player prompt; at $1112C a value of ZERO with a timer "
        "of $C or more writes -1 through A4. A 2 does neither. $18 is "
        "also what the BIOS routine behind $160 answers when its own "
        "inner call reports nothing, so the states track the sound "
        "board's handshake rather than anything on screen.",
    ),
    (
        "sis_frame_latch",
        0x40039A,
        1,
        RAM,
        "A ONE-SHOT THE FRAME ROUTINE CONSUMES. $28788 is its only "
        "reader and the whole of what it means: when the byte is "
        "nonzero that routine bumps the long at $400010, copies "
        "$400000 forward to $400002 and $4003B0 to $4003AE, and "
        "CLEARS THE BYTE. The two copies are then what it writes to "
        "$820000 and $860000, so setting this asks for the staged "
        "display values to be latched on the next frame.\n"
        "SIX WRITERS AND ONE READER, which is why the name is for what "
        "the reader does rather than for what any writer means by it: "
        "$10504 sets it four times, $1101E twice, and $117B2 and "
        "$28CA6 once each. A name taken from one of those callers "
        "would be a guess about the other five.",
    ),
    (
        "sis_dlist",
        0x4003BC,
        32,
        RAM,
        "The display list $1A7A8 reorders and $26B66 pushes onto: 32 "
        "bytes of slot ids, $FF terminated. The length is the ROM's "
        "own bound - $1A7BC takes `lea %a2@(32),%a5` as the end - and "
        "it is SIS_OLIST_LISTLEN, which the port already had at 32. "
        "Loaded as a long immediate at $1A7B2.",
    ),
    (
        "sis_roundcue",
        0x1EF7A,
        24,
        ROM,
        "SIX LONGS, ONE SOUND CUE PER LEVEL: 8, 10, 12, 14, 20 and 24. "
        "The round driver's own cue table, read at $1073C with the level "
        "known to be zero and at $10F16 with `level * 4` on the arm "
        "where it is not, so the two sites together reach entries 0 to "
        "5 and no more. TWO XREFS, both $10504's. "
        "IT TILES EXACTLY AGAINST sis_levelcue, which begins at $1EF92: "
        "six longs from $1EF7A end there to the byte, and that is what "
        "sets the length rather than a reader's bound alone. The two "
        "tables are a pair, and the values say so - this one is even "
        "throughout where sis_levelcue's first three are one higher.",
    ),
    (
        "sis_levelcue",
        0x1EF92,
        40,
        ROM,
        "SEVEN LONGS, ONE SOUND CUE PER RACE: 9, 11, 13, 18, 23, 25 and "
        "28. TWO READERS INDEX IT DIFFERENTLY, which is what sets the "
        "length. $11A08 in the bonus panel reads `(level - 1) * 4`, "
        "taking entries 0 to 5 for races 1 to 6; $16AD6 in $16A20 reads "
        "`level * 4` on the arm where the race is neither 3 nor 4, "
        "taking entries 1 to 6. "
        "A THIRD READER TAKES ENTRIES 6 TO 9 and is what sets the "
        "length at ten: $115F8 in $11452's state 2 reads "
        "`$1EFAA + sis_rand(3) * 4`, which is this table's entry 6 and "
        "the three after it, $1C through $1F. Four and not three, "
        "because $13A98 advances once per bit of the bound and masks "
        "with that many bits, so a bound of 3 answers 0 through 3. The "
        "union of the three windows is entries 0 to 9 exactly; the "
        "longs that follow, $22 and $20, are reached by none of them. "
        "IT SITS INSIDE THE SPAN $13966 READS, the 256-entry spawn-cue "
        "window romdata.h declares from $1ECCA, which runs off the end "
        "of its own table and over this one. That is Atari's packing, "
        "not an error: the regions the board reaches are all well under "
        "$1E, so the window's live entries are elsewhere.",
    ),
    (
        "sis_extab_t1",
        0x1EFF6,
        8,
        ROM,
        "Type 1's two record pointers for $1B12A, $400018 and $4000FA "
        "on the $E2 slot stride - the player slots, the same $400018 "
        "that $1C014 is handed. ADJACENT: 8 bytes ends at $1EFFE where "
        "sis_extab_t2 begins, and the records end at $4001DC where a "
        "further table's begin.",
    ),
    (
        "sis_extab_t2",
        0x1EFFE,
        8,
        ROM,
        "Type 2's two record pointers, $4009A4 and $400A20 on a $7C "
        "stride. ADJACENT at both ends: 8 bytes reaches $1F006 where "
        "sis_extab_t4 begins, and the records run to $400A9C, which is "
        "exactly where sis_drivetab's records start.",
    ),
    (
        "sis_extab_t4",
        0x1F006,
        16,
        ROM,
        "Type 4's four record pointers, $401302 through $401422 on a "
        "$60 stride. 16 bytes ends at $1F016, sis_drivetab's base, and "
        "the records end at $401482 where sis_extab_t0e's start.",
    ),
    (
        "sis_extab_t0e",
        0x1F07A,
        28,
        ROM,
        "Type $0E's seven record pointers, $401482 through $40160E on a "
        "$42 stride. ITS RECORDS END AT $401650, which is sis_enemyrec's "
        "base as read off the `%a1@(4)` displacement at $1B272 - an "
        "address derived from an instruction, met here by an extent. "
        "28 bytes ends at $1F096 where sis_extab_mini begins.",
    ),
    (
        "sis_extab_mini",
        0x1F096,
        36,
        ROM,
        "The nine record pointers types 7, 8 and 9 share, $401890 "
        "through $4019D0 on a $28 stride. 36 bytes ends at $1F0BA where "
        "sis_extab_t0f begins, and the records end at $4019F8 where "
        "sis_extab_t0f's begin.",
    ),
    (
        "sis_extab_t0f",
        0x1F0BA,
        40,
        ROM,
        "Type $0F's ten record pointers, $4019F8 through $401BF0 on a "
        "$38 stride. THE LAST OF THE CHAIN, so this one is measured "
        "rather than bounded: entry ten is $4001DC, off the stride, and "
        "is where another table starts - the same $4001DC that "
        "sis_extab_t1's records end at.",
    ),
    (
        "sis_hudrec",
        0x40098C,
        24,
        RAM,
        "The two HUD records type $2A indexes on a $0C stride, read at "
        "the base with no displacement - $1B2C8's own read is `%a1@`. "
        "Two of them, which is the player count, and 24 bytes reaches "
        "$4009A4 where sis_extab_t2's records begin.",
    ),
    (
        "sis_drivetab",
        0x1F016,
        100,
        ROM,
        "Pointers to the 25 stride-$56 drive records, which $12D6E scans "
        "for the first whose +$18 byte is clear and $12DAE scans for one "
        "holding a caller pointer. MEASURED: the entries run $400A9C to "
        "$4012AC on an exact $56 stride and the twenty-sixth long is "
        "$401482, off the stride, so the table ends where the count "
        "says. Read by the substituted $12D6E at Atari's address.",
    ),
    (
        "sis_dsttab",
        0x20840,
        268,
        ROM,
        "$26B88's destination table: 67 pointers to the sprite cells "
        "the patch records write through, $B002C2 and up. THE LENGTH IS "
        "MEASURED, not documented - the entries stop pointing into "
        "color RAM at $2094C, and $2094C is exactly where sis_rectab's "
        "first record points, so the table's end and the record block's "
        "start corroborate each other. Read by the substituted $26B88 at "
        "Atari's address; board.c names the same cell.",
    ),
    (
        "sis_rectab",
        0x20AE4,
        80,
        ROM,
        "$26B88's record table: 20 pointers to patch records, indexed by "
        "the popped byte times four. Measured the same way as "
        "sis_dsttab - the twenty-first long is not a pointer into the "
        "data run, and the table ends at $20B34, which is $26BEE's "
        "animation table. Two independent ends agreeing is the whole "
        "reason these lengths are numbers and not guesses.",
    ),
    (
        "sis_pulsetab0",
        0x20B34,
        32,
        ROM,
        "The marble color pulse for the slot whose +$19 is zero: 16 "
        "words, which $26BEE walks one per call and writes into the "
        "palette word at $B00006. THE LENGTH IS THE CURSOR'S RANGE "
        "rather than a guess: $26C4E wraps the cursor past $3F and "
        "$26C2A turns it into an offset with `asr.l #2` then `add.l "
        "D0,D0`, so 64 cursor values index 16 words and the sixteenth "
        "is the last. The data corroborates it: $F00F $F22F climbing "
        "to $FFFF and symmetrically back down, a ramp that ends "
        "exactly here.",
    ),
    (
        "sis_pulsetab1",
        0x20B54,
        32,
        ROM,
        "The same pulse for the slot whose +$19 is non-zero, written "
        "to $B0000E instead: 16 words of the same shape in a different "
        "hue, $AF00 climbing to $FFFF and back. TWO CELLS AND NOT ONE "
        "SHAPED TABLE, because $26BEE chooses between two LITERAL "
        "bases at $26C14 and $26C1C rather than indexing one. A 2x16 "
        "array here would invite the port to multiply where the ROM "
        "branches, and that trade is measured: a ternary between two "
        "arms is a btst and a lea.",
    ),
    (
        "sis_pulsetab2",
        0x20B74,
        32,
        ROM,
        "$26C78's pulse for the slot whose +$19 is zero, published to "
        "$B00016. BYTE FOR BYTE sis_pulsetab0, which is worth saying "
        "because the obvious reading of four tables is four ramps: "
        "Atari duplicated the pair rather than pointing both routines "
        "at one copy. What differs between the two routines is the "
        "RATE and the destination, not the data - $26CAC shifts the "
        "cursor by one where $26C2A shifts by two, so this pair is "
        "walked twice as fast over half the cursor range.",
    ),
    (
        "sis_pulsetab3",
        0x20B94,
        32,
        ROM,
        "$26C78's pulse for the slot whose +$19 is non-zero, published "
        "to $B0001E, and byte for byte sis_pulsetab1. The same "
        "duplication as sis_pulsetab2 above.",
    ),
    # THE THREE WINDOW-ACCESS ROWS ARE GONE, and they were never data.
    # $2BC5C, $2FF28 and $2FFB8 are the ENTRY POINTS of three routines:
    # $2BC5C opens `move.l %d2,-(%sp)` and ends `rts`, and all three are
    # ported and tagged, as sis_bank_select in src/sysctl.c and
    # FUN_0002ff28 and FUN_0002ffb8 in src/slapstic.c. The rows named
    # their first six bytes with a length that was the reader's guess,
    # so romcells listed 18 bytes of code as data still to recover and
    # every session that read the worklist had to rediscover that they
    # were not. What each routine does is written where it is ported,
    # which is also where diff_2bc5c can fail about it.
    (
        "sis_tsearch_bounds",
        0x40065A,
        8,
        RAM,
        "The terrain class search's two bounds: the long at $40065A is "
        "the first entry's address and the one at $40065E the last, at "
        "0 and 4. $1A470 computes the far end from the record's entry "
        "count and $1ABD4 binary-searches between them. The ROM reads "
        "both with ABSOLUTE long addressing, which is the point: our "
        "port threaded them through a struct sis_tsearch instead, and "
        "the two loads and two indexed reads that cost were most of a "
        "2.55x cycle ratio against the ROM. A context field cannot be "
        "an absolute address and a name can.",
    ),
    (
        "sis_mobcur",
        0x4003F6,
        16,
        RAM,
        "The four MOB stream cursors $1A8D2 appends through, one long "
        "each at $4003F6, $4003FA, $4003FE and $400402. ONE CELL AND "
        "NOT FOUR, because the routine advances all four by one entry "
        "per sprite part and writes one word through each: they are "
        "four parallel arrays indexed in lockstep, which is how the "
        "hardware takes its motion-object parameters. $26F3E pins the "
        "first of them in A2 for its whole body at $26F4C. The words "
        "they point at are the position pair, the attribute and the "
        "sequence number, in that order; diff_26f3e stages them at "
        "$A02000, $A02080, $A02100 and $A02180 and reads the entries "
        "back from there.",
    ),
    (
        "sis_mobseq",
        0x400406,
        2,
        RAM,
        "The sequence number $1A8D2 writes through the fourth cursor "
        "and then increments, one per emitted sprite part. A WORD: "
        "$1A8D2 reads and writes it with move.w, and $26F3E holds its "
        "address in A3 from $26F52. It sits between sis_mobcur's four "
        "longs and sis_dispq, which is what fixes its width at two "
        "rather than letting it run into either.",
    ),
    (
        "sis_dispq",
        0x400408,
        4,
        RAM,
        "THE DISPLAY QUEUE'S CURSOR, a char * into sis_dispq_buf just "
        "below. $26B66 writes where it points and advances; $26B88 "
        "walks back down to the buffer's first byte and stops. A zero "
        "is the push's lock, which the drain's opening `tst.l` reads as "
        "nothing to do. It was one eight-byte run with the buffer, "
        "which put the relationship in this note; it is two C "
        "declarations now and the relationship is the pointer. "
        "src/board.c spelled them as three unrelated macros (B_F408, "
        "B_F40C, B_QCAP) and src/board_rsp.c as two raw literals, so "
        "the relationship was nowhere at all. $400408 is also one of "
        "the cells `make ramaudit` reports under two names - .qc in one "
        "context and .sp in another.",
    ),
    (
        "sis_dispq_buf",
        0x40040C,
        4,
        RAM,
        "THE FOUR BYTES sis_dispq WALKS, one palette set number each. "
        "$26B7A clamps the cursor to the LAST of them, $40040F, so a "
        "fifth push overwrites the fourth rather than running past the "
        "end.",
    ),
    (
        "sis_scorex",
        0x23D3A,
        2,
        ROM,
        "The score upload's column table, read off $28624 as "
        "`movea.l #0x23d3a,A0` at $2866A and indexed by the slot "
        "counter. TWO BYTES, because the loop runs while the "
        "counter differs from the player count at $400396 and that "
        "is 1 or 2 - so indices 0 and 1 are the domain. $286EE's "
        "own column table is the adjacent $23D3C and is a separate "
        "four entries; the two abut and are not one table.",
    ),
    (
        "sis_troublemakers",
        0x228FA,
        12,
        ROM,
        "A WHOLE BLIT DESCRIPTOR IN ROM, TWELVE BYTES AND NOT SEVEN: "
        "this was mapped on sis_printdesc's seven-byte shape, which "
        "stops at the link and leaves the trailing pad unmapped. A "
        "column of $F at +$0, a row of 9 at +$1, a "
        'pointer at +$2 to "TROUBLEMAKERS" at $235A8, and a zero link '
        "at +$6. $12074 hands it straight to the word blitter rather "
        "than staging anything, which is what makes it a descriptor and "
        "not a string: it is the heading $11FF8 shows while the high "
        "score table still holds Atari's own defaults, whose initials "
        "are the development team's.",
    ),
    (
        "sis_creditdesc",
        0x22D26,
        204,
        ROM,
        "THE STAFF CREDITS, seventeen records carrying TWO INTERLEAVED "
        "CHAINS: eight roles from $22D26 and nine names from $22D32, "
        "each record linking to the one two along. $18F5C registers the "
        "role chain at bank $3000 and the name chain at $3400.\n"
        "A CELL OVER EITHER CHAIN ALONE WOULD BE WRONG, because the "
        "other chain's records sit between its own; this replaced "
        "sis_creditsdesc_a and sis_creditsdesc_b, which named the two "
        "heads as twelve bytes each and left the other 180 unmapped.\n"
        "NINE NAMES TO EIGHT ROLES: HARDWARE SUPPORT lists four people "
        "over $22DDA and $22DE6, so the chains are not equal length.",
    ),
    (
        "sis_contframe",
        0x22DF2,
        36,
        ROM,
        "THE CONTINUE RACE FRAME: three chained records at rows $18, "
        "$19 and $1A of column 6, registered at $10B48 at bank $3400 "
        "and never retired by name - $10E92 retires the heading "
        "instead, and this one goes with the screen. One chain and not "
        "two, so both players see the same box.",
    ),
    (
        "sis_contmsg",
        0x22E16,
        120,
        ROM,
        "TEN BLIT DESCRIPTORS, FIVE PER PLAYER SLOT, which $10504's "
        "continue screen swaps between as the offer is accepted, "
        "refused or run down. Column 6 is slot 0 and column $12 is "
        "slot 1, which is what pairs them off, and the pairing is NOT "
        "a clean two-dimensional table: the heading pair at row $0C is "
        "stored slot 1 first (+$30 then +$3C) where the four row-$0E "
        "pairs are stored slot 0 first. The port reaches all ten by "
        "constant offset for that reason rather than indexing. "
        "+$00/+$0C is the standing line, +$18/+$24 the line shown with "
        "one unit left, +$30/+$3C the heading, +$48/+$54 the line the "
        "80-frame tick swaps in and +$60/+$6C the line shown when more "
        "than one unit is short. It ends at $22E8E, where a five-long "
        "pointer table begins that sis_overstr now names.",
    ),
    (
        "sis_overstr",
        0x22E8E,
        20,
        ROM,
        "FIVE POINTERS TO THE BETWEEN-ROUNDS LINES, and the table "
        "sis_contmsg's note called unread until $16A20 was ported. Like "
        "every other table $286B0 is handed, the ARGUMENT IS THE ADDRESS "
        "OF THE POINTER and the routine dereferences it, so these cells "
        "hold pointers and a caller pushes a cell address. The targets "
        "are 18 bytes apart from $2370A, 16 characters space padded with "
        'two NULs: "   OUT OF TIME  ", "    GAME OVER   ", sixteen '
        'spaces, "   LEFT PLAYER  " and "  RIGHT PLAYER  ". '
        "THE FIRST THREE AND THE LAST TWO HAVE DIFFERENT READERS, which "
        "is why the run is one cell and not two: $16A20 pushes +$00, "
        "+$04 and +$08 by address for the game-over panel, while $18A88 "
        "reaches +$0C and +$10 only through sis_sidelabel, which holds "
        "pointers to THEM. The blank at +$08 is the spacing line between "
        "the rows of text and is pushed three times a panel.",
    ),
    (
        "sis_hiroller",
        0x22EA2,
        4,
        ROM,
        'A POINTER TO "HIGH ROLLERS" at $2379A, and the ordinary '
        "heading of the high score table. $1209A passes THIS ADDRESS to "
        "$286B0, which dereferences it, so the cell holds a pointer and "
        "the argument is a pointer to one. The longs above and below it "
        "are more of the same table: the three ABOVE are sis_readystr, "
        "which $16A20 reads, and sis_overstr covers the five below. "
        "THIS CELL IS THE ODD ONE OUT IN MORE THAN MAPPING - its target "
        "$2379A breaks the run of 18-byte strings the others walk "
        "through, so the table's order is not its targets' order.",
    ),
    (
        "sis_readystr",
        0x22EA6,
        12,
        ROM,
        "THREE POINTERS TO THE COUNTDOWN THAT STARTS A ROUND, read by "
        "$16A20 and by nothing else: it pushes each by address at row "
        "$1B with 60 frames of hold between them, so the player sees "
        '"     READY      ", "      SET       " and "      GO!       " '
        "in turn. The targets at $23764, $23776 and $23788 continue "
        "sis_overstr's 18-byte run, which sis_hiroller between the two "
        "cells does not. "
        "ONLY ON THE ARM WHERE ONE PLAYER SURVIVES, so a two-player game "
        "that loses both never shows it.",
    ),
    (
        "sis_defscores",
        0x1EEA0,
        80,
        ROM,
        "The ten default high score entries $11AD8 installs, eight "
        "bytes each: a long score then three initials and a pad byte. "
        "14500 for 'C R' down to 10000 for 'DAR', 500 apart, and the "
        "initials are Atari's own.\n"
        "EIGHTY BYTES EXACTLY, and both ends are read rather than "
        "assumed. $11AE6 shifts the rank left three for the stride and "
        "$11B0C stops the loop at ten, which is where the table ends; "
        "the eight bytes above it, at $1EEF0, are two longs that look "
        "like addresses ($22E9A and $22E9E) and belong to something "
        "else.\n"
        "THE PORT NEVER READS IT. $11AD8 passes an address per entry "
        "to the BIOS at $1B4, which is what packs the score into three "
        "bytes and the initials into a base-40 word, so this cell is "
        "here to name the pointer rather than to be transcribed.",
    ),
    (
        "sis_printdesc",
        0x400410,
        7,
        RAM,
        "The FIRST of $28580's four BIOS descriptors, and the one "
        "$286B0 prints a string through: $286BE loads this address, "
        "$286C6 reads the text pointer at +2 and copies a "
        "NUL-terminated string to it, $286CE and $286D0 set the column "
        "and row from the arguments, $286D4 clears the link byte, and "
        "$286E0 blits it through the BIOS at $142.\n"
        "BOUNDED ON BOTH SIDES. sis_dispq ends at $40040F and "
        "sis_textdesc begins at $40041C, so the twelve bytes here are "
        "exactly one descriptor stride; the record is 7 of them, as "
        "every other descriptor in this group is.",
    ),
    (
        "sis_textdesc",
        0x40041C,
        7,
        RAM,
        "The blit descriptor the TEXT path fills, distinct from "
        "sis_blitdesc at $400434 which $286EE uses. src/board.c "
        "reached it as B_TEXTDESC. Seven bytes on the same shape as "
        "the other: a column at +0, a row at +1, a cleared link at "
        "+6, and a POINTER at +2 to the string, which is storage "
        "elsewhere. $28624's score upload is one filler.",
    ),
    (
        "sis_coindesc",
        0x400428,
        7,
        RAM,
        "The third of the four descriptors $28580 fills, and the only "
        "one $28232 writes through. ITS BOUNDS ARE TWO CELLS ALREADY "
        "HERE: sis_textdesc starts at $40041C and sis_blitdesc at "
        "$400434, so this sits exactly twelve bytes after the one and "
        "twelve before the other, which is the stride $28580's four "
        "stores walk.\n"
        "Seven bytes, the same shape as its neighbors: a column at +0, a "
        "row at +1, a cleared link at +6, and a POINTER at +2 that "
        "$2859A sets to sis_coinstr. $28232 reads that pointer and "
        "writes five bytes of fraction glyphs through it, then hands the "
        "descriptor itself to the word blitter.",
    ),
    (
        "sis_blitdesc",
        0x400434,
        7,
        RAM,
        "The blit descriptor $286EE fills and hands to the glyph "
        "blitter, read off its entry as `movea.l #0x400434,A2` at "
        "$286FA. SEVEN BYTES, which is what the port touches rather "
        "than a guess at the BIOS structure: bios_desc writes the "
        "column at +0, the row at +1 and clears the link at +6, and "
        "bios_fmt_dec formats into the string the LONG at +2 points "
        "AT - so +2 through +5 is a pointer out of this cell, not "
        "storage in it. Anything past +6 is unestablished.",
    ),
    (
        "sis_biosslice",
        0x401F44,
        26,
        RAM,
        "THE BIOS SLICE, which is the motherboard's and not the "
        "cartridge's: it sits above sis_work_free's end at $401F00 "
        "and no routine in the game allocates it. Laid out as the two "
        "services that use it read it:\n"
        "  +$00  the mode byte $4D98 leaves, always with bit 7 set\n"
        "  +$01  cleared by $4D98\n"
        "  +$02  sixteen bytes of event ring\n"
        "  +$12  ring head\n"
        "  +$13  ring tail\n"
        "  +$16  a long $4D98 clears\n"
        "THE 26 IS THE LAYOUT'S REACH AND NOT A BOUNDARY. Nothing is "
        "mapped between $401E00 and $402000, so there is no next cell "
        "to take the length from; it ends after the long at +$16 "
        "because that is the last field either service touches. "
        "diff_boot_entry.rhai stages the ring and the head at these "
        "addresses, and src/bios.h documents the same six fields.",
    ),
    (
        "sis_ram_3b2",
        0x4003B2,
        1,
        RAM,
        "THE BYTE $10146 CLEARS ON AN EVENT THAT IS A MULTIPLE OF 8, "
        "and $100E0 clears at $100FA on the way into attract. Five "
        "writers and two readers: $100E0, $10146, $28972, $1464A and "
        "$117B2 write it, $10146 and $117B2 read it. A BYTE, from the "
        "clr.b at $100FA and the byte tests at $1016A and $1183E. "
        "ONE BYTE AND NOT TWO on purpose: $4003B3 has no reader or "
        "writer in the ROM, and $4003B4 is the count byte the poller "
        "bumps at $10186. Spelled .flag in src/boot.h's struct "
        "sis_boot, which the $100E0 port replaced.",
    ),
    (
        "sis_ram_3b4",
        0x4003B4,
        1,
        RAM,
        "THE EVENT COUNT $10146 BUMPS, and the companion of "
        "sis_ram_3b2 above: the poller clears both together when the "
        "flag is set and the event is a multiple of 8, and otherwise "
        "bumps this one alone. A BYTE, from the addq.b at $10186, so "
        "it wraps at 255 rather than carrying. $10146, $1464A and "
        "$117B2 write it; $10146 and $117B2 read it.\n"
        "ONE BYTE AND NOT TWO: $4003B5 has no reference in the ROM, "
        "the same gap sis_ram_3b2 leaves at $4003B3. Spelled .count "
        "in src/boot.h's struct sis_boot, which the $100E0 port "
        "replaced.",
    ),
    (
        "sis_ram_3b6",
        0x4003B6,
        2,
        RAM,
        "THE PASS COUNT OF THE CARTRIDGE ENTRY. $100BC seeds it at -1 "
        "and $100F4 bumps it by one, so it reads 0 on the first pass "
        "through $100E0 and counts up from there. A WORD: both are "
        ".w, and the span ends at $4003B8 where sis_snd_disable "
        "begins.\n"
        "NOTHING IN THE ROM READS IT. Those two writes are its only "
        "references, which is why the cell is named for the ROM "
        "address rather than for a use. Spelled .tick in src/boot.h's "
        "struct sis_boot, which the $100E0 port replaced.",
    ),
    (
        "sis_snd_disable",
        0x4003B8,
        2,
        RAM,
        "$158AC's suppression word. A WORD, not a byte: $158B0 is a "
        "tst.w, and a byte test agreed with the ROM only while the high "
        "byte was non-zero - $100E0 arms this at 300 and something "
        "counts down, so every value from 255 to 1 suppressed on the "
        "board and played in our port. Spelled B_F3B8 in src/board.c "
        "and .snd_dis, .sdis and .dis across its contexts.",
    ),
    (
        "sis_snd_latch",
        0x401C48,
        1,
        RAM,
        "The stand-in sound latch. $158AC hands the sound id to the "
        "driver through $23C on the real board, so there is no cell of "
        "Atari's to borrow and this byte is ours - which makes it the "
        "one RAM entry here that is not pinned by interoperation. It "
        "is pinned anyway, and by us: every board context carrying its "
        "address stays const in ROM only if the address is a "
        "compile-time constant, and work RAM cannot afford those "
        "tables. $401C48 is the first byte above the record block the "
        "terrain builder clears. Replaced a variable reserved by a "
        "section of its own, a macro in src/board.c, a bare literal in "
        "src/board_rsp.c that only a comment tied to it, and a "
        "hand-written ASSERT in sys1.ld.",
    ),
    (
        "sis_attract_jingle",
        0x4003E6,
        1,
        RAM,
        "WHETHER THE NEXT PASS THROUGH STATE 2 PLAYS A JINGLE. Four "
        "references and no more: $14752 clears it at boot, $11644 sets "
        "it when $4003DC's bit 14 is found during the credits, and "
        "$115D4 reads it and $115FE clears it again in state 2, which "
        "is what makes it a one-shot handshake between the credits "
        "page and the page after it rather than a mode byte.",
    ),
    (
        "sis_chasetab",
        0x1D364,
        8,
        ROM,
        "The two chase scripts $11452 picks between, sis_chasescript0 "
        "and sis_chasescript1, which have cells of their own now, "
        "indexed by sis_level's low bit after $1151C has flipped it and "
        "stored into sis_chasecur. TWO ENTRIES, not more: $11534 scales "
        "a word that $1151C has just reduced to 0 or 1, and the eight "
        "bytes that follow the pair are not addresses.",
    ),
    # THE 150 STRINGS, $22EC6-$2398B, one cell each. A string is the unit
    # of data here: every one is a separate object a text descriptor's
    # +$2 field points at by ADDRESS, so every one needs a name, a
    # length and an address of its own. A single cell over the block
    # would be an untyped blob and would name nothing.
    #
    # Lengths are content plus the terminator. The ROM pads 84 of them
    # with a second NUL to keep the next one word aligned; that padding
    # belongs to the assembler and is not in any cell.
    #
    # Generated from the block itself and pasted: tools/romdata.py's
    # textstr_walk finds the boundaries and textstr_names derives each
    # name from the content, which is the only thing about a string
    # this project can know. romdata.py reads these cells back and
    # transcribes each one, so the map is what says where a string is.
]

# THE RECORD TABLE: what binds a type tag to its array, its struct, its
# count and its ROM pointer table.
#
# WHY A SECOND TABLE RATHER THAN MORE PROSE. CELLS above owns WHERE a
# named place is, one row per place, and it has no way to say that two
# rows are ABOUT each other. Every relationship below was already
# written down - in a cell's note, in a sizeof assert, in a sentence in
# docs/record-format.md - and not one of them was ever compared against
# another. That is not a hypothetical failure:
#
#   sis_driverec carried 0x85A, twelve bytes short of 25 x $56, and its
#   own note called the remainder "the one part of the painter's buffer
#   no record array covers". Four rows of this file already disagreed
#   with that. sis_drivetab is 100 bytes, which is 25 longs. Its note
#   walks the entries to $4012AC, and $4012AC + $56 is $401302.
#   sis_actorrec's note says SIS_CELLS_ADDR + $866 is "exactly where the
#   25 drive records end". src/collide.c says rom3.c spells $401302 that
#   way. The first time anything multiplied count by stride, the error
#   fell out immediately - and the gap reading had been explaining away
#   its own evidence for months, because those twelve bytes are written
#   by the same $1A4C4/$1AF9x/$1B0Bx PCs as the arrays BECAUSE they are
#   the twenty-fifth record's tail, offsets $4A-$55.
#
# So a row here is a CLAIM THAT MUST CLOSE THREE WAYS, and the point is
# that the three ways are written in different places for different
# reasons: the cell's length is this file's, the stride is
# src/records.h's sizeof, and the pointer table's extent is our reading
# of the code that walks it. Any two of them disagreeing fails a build.
#
# ALL THREE ARE OURS, AND THAT IS THE LIMIT OF WHAT THIS PROVES. This
# table is a map, which is an INTERPRETATION of Atari's code and data,
# and nothing here can make the interpretation correct - only
# self-consistent. The distinction is not academic:
#
#   The bytes cannot even tell you where a table ENDS. sis_extab_mini's
#   nine records end exactly where sis_birdrec begins, so the next
#   table's first pointer continues the arithmetic run and a reader
#   following the data alone counts ten. Extent comes from the walker's
#   loop bound, which means reading code, which means interpreting it.
#
# What a row buys, then, is that an interpretation which used to live in
# 135 prose notes is in one place, and the parts of it that contradict
# each other fail a build instead of coexisting for months. Validating
# the interpretation against a running machine is a separate job, and
# the rhai differentials are where that belongs.
#
# WHAT A ROW DOES NOT DO. It carries no runtime table and costs the
# image nothing - we do not dispatch on a type tag, we keep a growing
# map consistent. The count is STATED rather than derived: it is the
# thing we discovered, and deriving it from the cell length would make
# the length check compare the length against itself.
#
# (tag, ram cell, C struct, count, pointer-table cell or None, note)
# WHICH POINTER TABLES OUR OWN C CARRIES. A RECORDS row's `tab` is the
# cell of longs holding &array[i]; these are the ones tools/romdata.py
# writes out as `struct X *const tab[]`, so recmap.h declares them and
# the cells count as recovered. The rest are still read out of the
# cartridge at SIS_<TAB>_ADDR.
#
# romdata.py ASSERTS THIS SET MATCHES ITS OWN, so the two cannot drift:
# adding a table there without adding it here fails the check, and the
# other way round leaves a declaration with no definition.
# NOT sis_extab_t1 OR sis_extab_t2, and the reason is worth keeping.
# Carrying them as two 2-entry tables builds, passes every host test and
# fails diff_182ba on the board: $182BA indexes $1EFF6 with a target of
# THREE. The cartridge holds four pointers there - $400018, $4000FA,
# $4009A4 and $400A20 - so entries 2 and 3 are the two MARBLE records,
# which is why src/speed.c reads that entry as a sis_marble_rec and not
# as the player slot the cell's name claims. $1EFF6 is one table of four
# and $1EFFE is a pointer into its middle; splitting it in two is this
# map's convention for the type dispatch, not Atari's object. Carrying
# the halves separately makes entry 3 an out-of-bounds read of a 2-entry
# C array. Model it as the four-entry table it is, with sis_extab_t2 as
# &sis_extab_t1[2], before carrying either.
RECORD_TABLES_CARRIED = {
    "sis_extab_t1",
    "sis_extab_t2",
    "sis_extab_t4",
    "sis_drivetab",
    "sis_extab_t0e",
    "sis_extab_mini",
    "sis_extab_t0f",
    "sis_idmap",
}

RECORDS = [
    (
        0x01,
        "sis_slots",
        "sis_player_rec",
        2,
        "sis_extab_t1",
        "The two player slots. Bound here for the first time: the cell, "
        "the struct and the type were each known and nothing connected "
        "them. sis_extab_t1 holds $400018 and $4000FA, which is the "
        "cell's base and base + $E2, and 2 x $E2 is its 452 bytes "
        "exactly.",
    ),
    (
        0x02,
        "sis_marbrec",
        "sis_marble_rec",
        2,
        "sis_extab_t2",
        "The two marbles, bound here for the first time like type 1 "
        "above. sis_extab_t2 holds $4009A4 and $400A20 on a $7C stride, "
        "and the second entry plus $7C is $400A9C, which is where "
        "sis_driverec starts - the same two-tables-meeting evidence the "
        "extent tables give each other.",
    ),
    (
        0x04,
        "sis_actorrec",
        "sis_actor_rec",
        4,
        "sis_extab_t4",
        "The four marble munchers, reached from sis_extab_t4 via $1B1E0.",
    ),
    (
        0x0E,
        "sis_acidrec",
        "sis_acid_rec",
        7,
        "sis_extab_t0e",
        "The seven acid pools, reached from sis_extab_t0e via $1B202. "
        "Dead in attract: $401482 is all zeros at frames 400 and 3000, "
        "so a differential that reads them proves nothing without a "
        "movie that reaches level 4.",
    ),
    (
        0x0F,
        "sis_birdrec",
        "sis_bird_rec",
        10,
        "sis_extab_t0f",
        "Ten records, reached from sis_extab_t0f via $1B3A4, six live at "
        "frame 9810 on level 5. THE LAST ARRAY IN THE BLOCK, so its end "
        "is what the tiling check below closes against.",
    ),
    (
        None,
        "sis_minirec",
        "sis_mini_rec",
        9,
        "sis_extab_mini",
        "TYPES 7, 8 AND 9 SHARE THIS ONE ARRAY, which is why the tag is "
        "None rather than a number: a single tag here would be a lie "
        "about the other two, and the nine records are not partitioned "
        "between them. Reached from sis_extab_mini via $1B330; all nine "
        "go live together on frame 8630, the first frames of level 5.",
    ),
    (
        0x29,
        "sis_enemyrec",
        "sis_enemy_rec",
        36,
        None,
        "THE ONE CLASS WITH NO POINTER TABLE, and it must not be given a "
        "fabricated one: $1B272 reaches the records directly off an "
        "`%a1@(4)` displacement rather than through a table, so the "
        "count comes from $186AC's fill loop, which writes all 36 from "
        "six ROM tables with its whole body gated on level 3. A row with "
        "None here gets the length check and no pointer check, because "
        "there is nothing to check it against.",
    ),
    (
        0x2A,
        "sis_hudrec",
        "sis_hud_rec",
        2,
        None,
        "The two HUD records, on a $0C stride. NO POINTER TABLE and none "
        "is to be invented: $1B12A's $2A arm takes the records' own "
        "address, so 24 bytes over a $C struct is the only arithmetic "
        "there is to close.",
    ),
    (
        None,
        "sis_driverec",
        "sis_drive_rec",
        25,
        "sis_drivetab",
        "NO TYPE TAG OF ITS OWN: sis_drivetab is indexed by slot rather "
        "than reached through the type dispatch, and $12D6E scans it for "
        "the first record whose +$18 byte is clear. This is the row "
        "whose arithmetic found the 12-byte error described above.",
    ),
    (
        None,
        "sis_olist",
        "sis_mob",
        31,
        "sis_idmap",
        "The motion object list: 31 records, each carrying a kind and an "
        "index in its first two bytes and a three-axis box in the twelve "
        "after them, which $1B12A fills and $1A80A compares. NO "
        "TYPE TAG, because the list is not a record kind - it names the "
        "other kinds. $18EEE adds a literal $E to step and $18EE6 bounds "
        "the walk at base + $1B2, and $1B2 over $E is the 31. "
        "ITS POINTER TABLE IS $1F0E2, named here after this row spent a "
        "while saying it had none. The reasoning was that the table's 31 "
        "longs are $4001DC + i * $E, this row's own base and stride, so "
        "it carries nothing the row does not and a port could compute the "
        "pointer rather than read it. Both halves were true and the "
        "conclusion was not: src/display_list.c read the table at "
        "SIS_IDMAP_ADDR twice per build, so the cell was live, and the "
        "bytes are in Atari's ROM either way. Carried now, like the "
        "tables of the kinds this list names.",
    ),
    (
        None,
        "sis_countdown",
        "sis_timer",
        1,
        None,
        "The global bonus countdown, one record and not an array. NO "
        "TYPE TAG and NO POINTER TABLE: $28A96 names this address as a "
        "literal at $28BF6 and the only other instance is reached as "
        "an offset inside a player record, so nothing indexes a table "
        "of these. The SECOND instance is why the type exists at all; "
        "this row is what binds it, and the player record will carry "
        "the same type at +$6A when $28A96 lands.",
    ),
    (
        None,
        "sis_inputdbnc",
        "sis_dbnc",
        1,
        None,
        "The switch fold's three bytes: the previous sample, the "
        "debounced state and the edge mask, one byte every two "
        "addresses. ONE RECORD AND NOT AN ARRAY OF THREE, because the "
        "three bytes are not alike - $2893C reads each of them for a "
        "different purpose and writes each with a different rule, and "
        "nothing indexes them. NO TYPE TAG and NO POINTER TABLE: every "
        "one of the three is an absolute in $2893C's own instruction "
        "stream, two of them held in A0 and A1 four bytes apart and the "
        "third a long-form absolute at $28968. THE ODD HALVES ARE IN "
        "THE RECORD AND NOT IN THE FOLD, named as what they are: the "
        "three reads are byte moves at word-aligned addresses, so a "
        "wider field would claim bytes no instruction touches.",
    ),
    (
        None,
        "sis_bios_hirec",
        "sis_hiscore_rec",
        1,
        None,
        "The BIOS's unpack buffer, ONE record and not an array: $41D0 "
        "loads this address as a literal and every call overwrites it, "
        "which is why $11FF8 reads each entry out before asking for the "
        "next. SAME LAYOUT AS sis_defscores, and that is a claim the "
        "ROM makes rather than this table: $12048 compares the long at "
        "+$0 of one against the other and $1202C their initials, so a "
        "layout that differed would make that comparison meaningless. "
        "sis_defscores holds ten of these and has no row of its own: a "
        "ROM cell cannot be a record array here, so its ten entries are "
        "pinned by $11B0C and $1205A both stopping at ten against the "
        "cell's eighty bytes.",
    ),
]

# THE MOTHERBOARD BIOS. A THIRD TABLE, and the reason is the debugger:
# phosphor names an address from the ELF's symbols, so a backtrace
# through a BIOS service currently reads $003874 and nothing else. An
# absolute symbol per documented entry point makes it read
# $003874 <bios_rom_3874>, which is the difference between reading a
# trace and decoding one.
#
# NAMED BY ADDRESS, deliberately. These are Atari's routines, not ours,
# and the address IS the identity - we did not choose it and there is
# no other handle on it. Our own MODEL of a service is a separate thing
# with its own name (bios_fmt_dec and the rest, at $2xxxx in our
# image), so the rom_ infix also keeps the two from colliding in a
# symbol table where both appear.
#
# NO LENGTH, so these are not cells: a cell is a place with an extent
# we know, and we do not know where a BIOS routine ends. They emit a
# linker symbol and nothing else - no header declaration, no host
# storage. check_bios() ties every entry to the comment that sourced it
# and fails if one goes missing in either direction.
#
# TWO JUMP TABLES, pointing OPPOSITE WAYS, and the low one is the
# BIOS's - not the cartridge's:
#
#   $10000      BIOS -> cartridge. sis_cart_entry, above: the cartridge
#               publishes entry, VBLANK and spares, and the BIOS jumps
#               in after POST.
#   $100-$254   cartridge -> BIOS. The BIOS publishes stable slots, so
#               a service can move between BIOS revisions without
#               breaking a cartridge that calls it.
#
# WHICH IS WHY THE SLOT IS THE CONTRACT AND THE ROUTINE IS NOT. The
# table exists so Atari can ship new BIOS code: a service moves, the
# slot does not, and the cartridge never notices. So a slot address is
# a STABLE FACT and a routine address is a claim about ONE BIOS IMAGE.
# marble.zip carries two revisions - 136032.105/106 and .205/.206 - so
# that is not hypothetical, and a symbol naming the wrong routine is
# worse than no symbol at all.
#
# WHICH IMAGE, exactly: phosphor maps the TTL Rev 2 pair,
#
#     136032.205.l13  $0000-$3FFF  crc32 0x88d0be26
#     136032.206.l12  $4000-$7FFF  crc32 0x3c79ef05
#
# and every routine address below is a claim about THAT pair. Against a
# different revision these names are wrong, which is the whole reason
# the slots exist.
#
# The pairings were therefore VERIFIED against the running BIOS rather
# than taken from the comments alone, by disassembling each slot in the
# image build/romset-stock boots: all eight are `JMP <target>.L` at the
# documented target, on 2026-12-14. BIOS_SLOTS carries the pair as DATA
# so the relationship is machine-checkable - a slot pointing somewhere
# the map does not name now fails check_bios().
#
# The slots also matter more for reading a trace: the cartridge jsr's
# $178, so $178 is what a backtrace shows first and $4D68 only below it.
#
# (name, address, target, note)
BIOS_SLOTS = [
    ("bios_slot_100", 0x100, 0x2A24, "Blit a descriptor."),
    (
        "bios_slot_10C",
        0x10C,
        0x3A08,
        "THE HEX FORMATTER, and the sibling of $112 below: $3A08 masks "
        "four bits, adds 7 above 9 and $30 to all of them, stores the "
        "byte with predecrement and shifts the value right four. It "
        "takes value, destination and width - AND A FOURTH ARGUMENT at "
        "22(sp), compared against 1 at $3A3E, which picks a space over "
        "a '0' for the positions left once the value runs out. ITS ONE "
        "CALLER DOES NOT PUSH THAT FOURTH LONG: $28E1A hands it three, "
        "so the pad flag is read from the caller's own saved D2, and "
        "$28E00 is the only jsr to this slot in the whole program. That "
        "is very likely why the pair is dead code.",
    ),
    (
        "bios_slot_112",
        0x112,
        0x3874,
        "The formatter. src/bios.h's header names this one as the "
        "example of how the seam works.",
    ),
    ("bios_slot_178", 0x178, 0x4D68, "Pop one byte from the event queue."),
    (
        "bios_slot_17E",
        0x17E,
        0x4D1A,
        "The real cartridge puts `jmp $17E` in its $1001E entry slot, "
        "and src/crt0.S does the same.",
    ),
    ("bios_slot_19C", 0x19C, 0x4790, "Fold a finished game's result in."),
    ("bios_slot_1A8", 0x1A8, 0x40D8, "Read one entry."),
    ("bios_slot_1CC", 0x1CC, 0x472A, "Start a game."),
    (
        "bios_slot_23C",
        0x23C,
        0x4C6E,
        "Hand a sound id to the 6502 sound board. $158AC calls this "
        "with the id sign-extended to a long, and it is the reason a "
        "substituted $158AC can make sound actually play: the BIOS is "
        "present whenever our code runs on a machine, so the slot is "
        "simply there to be called.",
    ),
    ("bios_slot_254", 0x254, 0x4D98, "Set the video mode."),
]

# (name, address, note)
BIOS_ROM = [
    (
        "bios_rom_4C6E",
        0x4C6E,
        "Deliver a sound id to the sound board. Reached through slot "
        "$23C, which is what $158AC calls.",
    ),
    (
        "bios_rom_4D1A",
        0x4D1A,
        "Reached through slot $17E, which is what the cartridge's "
        "$1001E entry slot jumps to.",
    ),
    (
        "bios_rom_255A",
        0x255A,
        "Stage the two position bytes of a descriptor.",
    ),
    ("bios_rom_2678", 0x2678, "Deregister a descriptor, then erase it."),
    ("bios_rom_2A24", 0x2A24, "Blit a descriptor. The cartridge reaches it as $100."),
    ("bios_rom_2ABC", 0x2ABC, "Erase every glyph string in a descriptor chain."),
    ("bios_rom_31D0", 0x31D0, "Bring up the text layer and the BIOS's own cells."),
    (
        "bios_rom_3784",
        0x3784,
        "Turn a column and row into a video word address, and store "
        "one word there. The storing half of the pair with $37E4.",
    ),
    (
        "bios_rom_37E4",
        0x37E4,
        "Turn a column and row into a video word address, and stop "
        "there. The addressing half of the pair with $3784.",
    ),
    (
        "bios_rom_383A",
        0x383A,
        "Store one word into the text layer by flat index. $3842 "
        "inside it adds index*2 to the base and stores.",
    ),
    (
        "bios_rom_3874",
        0x3874,
        "Format a value into the caller's buffer. The decimal path "
        "writes into a NUL-ended buffer; the selector the cartridge "
        "passes picks between three.",
    ),
    (
        "bios_rom_3A08",
        0x3A08,
        "Format a value as HEX into the caller's buffer, right to "
        "left: mask four bits, add 7 above 9, add $30, store with "
        "predecrement, shift right four, loop on DBF. A value of "
        "zero gets a single '0' at $3A1C. READS A FOURTH ARGUMENT "
        "ITS ONE CALLER DOES NOT PUSH - see bios_slot_10C.",
    ),
    (
        "bios_rom_3DEA",
        0x3DEA,
        "The cartridge self-test hook test: compares the word at "
        "$10054 against $4EF9 and calls through it when it matches. "
        "Sourced from src/crt0.S, not src/bios.h.",
    ),
    (
        "bios_rom_3DFC",
        0x3DFC,
        "Where $3DEA's BNE lands when the hook is declined - ON the "
        "tst.l, so a declining cartridge inherits D0. Sourced from "
        "src/crt0.S.",
    ),
    ("bios_rom_3F3E", 0x3F3E, "Read the control descriptor and classify it."),
    ("bios_rom_3F78", 0x3F78, "Turn credits into units and report a budget."),
    ("bios_rom_3FC6", 0x3FC6, "Can n players start, and if so, pay."),
    ("bios_rom_4008", 0x4008, "Spend n from the two credit bytes."),
    (
        "bios_rom_40D8",
        0x40D8,
        "Read one entry. The cartridge reaches it as $1A8.",
    ),
    ("bios_rom_41C8", 0x41C8, "Unpack one high-score entry into a scratch record."),
    ("bios_rom_43D6", 0x43D6, "Accumulate elapsed ticks, then latch new flags."),
    (
        "bios_rom_472A",
        0x472A,
        "Start a game. The cartridge reaches it as $1CC.",
    ),
    (
        "bios_rom_4790",
        0x4790,
        "Fold a finished game's result back in. The cartridge reaches it as $19C.",
    ),
    (
        "bios_rom_4D68",
        0x4D68,
        "Pop one byte from the event queue. The cartridge reaches it as $178.",
    ),
    (
        "bios_rom_4D98",
        0x4D98,
        "Set the video mode. The cartridge reaches it as $254.",
    ),
]

# THE CHECKSUM PASSES. A SECOND TABLE, because these are a different
# thing from a cell: not a place the board fixes, but a CHOICE, with
# every address around it derived from the choice.
#
# What the BIOS does with the directory, from tools/checksum.py's model
# of its loop: `end` is not a region end, it is the OUTER BOUND, and it
# decides how many passes an entry runs.
#
#     addr = start
#     while addr <= end:        <- how many passes
#         ...sum `pairs` pairs from addr...
#         addr += 2 * pairs     <- the next pass
#
# So an entry is (where the first pass starts, how long a pass is, and
# the bound), and the rest follows:
#
#     repeats     = (end - start) // (2*pairs) + 1   passes it runs
#     fixup(pass) = pass_start + 2*pairs - 2         the last even byte,
#                                                    odd one above it
#
# `end` IS GIVEN, not derived, and that was tested the hard way. The
# three entries spell it three different ways - start + 2*pairs - 1,
# start itself, and start + 4*pairs - 2 - and replacing all three with
# one rule that yields the same pass count still moved the boot:
# handoff 245 to 242, 714 interrupts to 566, final pc $2F498 to $2F460.
# It booted clean either way, so the rule was not wrong about the pass
# count, but something about the real BIOS's walk reads `end` more
# closely than the model does, and a shifted boot timeline churns every
# frame-indexed expectation for no gain. So the number the BIOS reads
# stays exactly as it was, and what hangs off it is computed.
#
# WHY THIS IS NOT FOUR MORE CELLS. $17FFE is not a fact about the
# hardware; it is what you get by starting a pass at $10000 with $4000
# pairs. Recording it as a cell would record a consequence and leave
# the choice unnamed, so the two could disagree. $1D35C makes the point
# twice over: it exists only because pass B was SHORTENED to $29AF
# pairs so its fixup would miss the data run, and the pair count and
# the fixup address were two spellings of that one decision sitting in
# two different files with nothing checking they agreed.
#
# (name, start, pairs, end, note)
PASSES = [
    (
        "cart_pass_a",
        0x10000,
        0x4000,
        0x17FFF,
        "The first 32KB, code from the cartridge entry up. One pass: a "
        "second would start at $18000, past the bound.",
    ),
    (
        "cart_pass_b",
        0x18000,
        0x29AF,
        0x18000,
        "SHORTENED, and the only entry that is. A full $4000-pair pass "
        "from $18000 would put its fixup at $1FFFE, which is inside the "
        "extracted data run at $1D35F-$251DD - and a fixup has to be our "
        "own padding, because the tool solves those two bytes. So the "
        "pass stops at $1D35D instead and the slice from $1D35E to "
        "$1FFFF goes unchecksummed: 11426 bytes of extracted data the "
        "BIOS does not verify. It verifies all of our code.",
    ),
    (
        "cart_pass_c",
        0x20000,
        0x4000,
        0x2FFFE,
        "Two passes, covering the rest of the data run and the last "
        "code hole. The only entry that repeats: the bound admits a "
        "second pass starting at $28000.",
    ),
]

# Every directory entry carries this as its fourth long. The BIOS only
# tests it for nonzero - a zero second long is what terminates the
# walk - so there is nothing to vary here.
PASS_FLAGS = 1

# ROM tables are not here yet, and the reason is worth stating rather
# than leaving as an omission. A table's address differs per target -
# the genuine cartridge has the steps table at $1ECEA, our build has a
# relocated copy somewhere else - so one absolute assignment cannot
# serve both and this script would have to emit a .ld PER TARGET.
# That is the right design and it is not needed while the cartridge
# build is paused (project-sisyphus-49yw): the only live target is the
# ROM3 window, substituted into the real cartridge, where every table
# is at Atari's own address.


# CELLS WHOSE _ADDR MACRO IS NOT EMITTED, because the data is recovered
# and src/ must reach the declaration instead.
#
# TAKING THE MACRO AWAY IS WHAT MAKES A RELAPSE A COMPILE ERROR rather
# than a silent read of Atari's copy. That failure is not hypothetical:
# the chase text's descriptors were declared, nothing read them, and
# src/speed.c went on pulling a pointer out of $242AA, so editing the
# string changed nothing on screen and no check anywhere said so.
#
# THE CELL STAYS, AND DELETING IT WOULD RETIRE A CHECK. romcells.py's
# check_descs walks CELLS to learn where Atari put each descriptor
# table; a table with no cell is never iterated, never compared and
# never reported missing. The map keeps the fact, C just cannot spell
# it. The rhai and linker faces keep theirs too, because a differential
# legitimately reads Atari's bytes to derive what to expect.
CONVERTED = {
    "sis_advancedesc",
    "sis_chasetextdir",
    "sis_coinline",
    "sis_coinrule",
    "sis_cointext",
    "sis_contstr",
    "sis_creditdesc",
    "sis_hiroller",
    "sis_overstr",
    "sis_pressstart_desc",
    "sis_ranksdesc",
    "sis_readystr",
    "sis_roundbonus",
    "sis_rounddesc",
    "sis_roundhud",
    "sis_sidelabel",
    "sis_troublemakers",
}


def fail(msg) -> typing.NoReturn:
    print(f"memmap: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def cell(name):
    """One entry by name, for a cross-check between the two tables.

    Also the way another tool reads the map: tools/checksum.py imports
    this to find the cartridge base and the directory, rather than
    spelling $10000 and $10080 a fourth and fifth time.
    """
    for entry in CELLS:
        if entry[0] == name:
            return entry
    fail(f"no cell named {name}")


def addr(name):
    """One cell's address."""
    return cell(name)[1]


def length(name):
    """One cell's length."""
    return cell(name)[2]


def pass_repeats(start, pairs, end):
    """How many passes the BIOS loop runs for one directory entry.

    `addr` starts at `start`, the loop admits a pass while `addr <=
    end`, and each pass advances `addr` by 2*pairs. So the count is how
    many strides of 2*pairs fit from start to end, plus the first.
    """
    return (end - start) // (2 * pairs) + 1


def fixups():
    """Every fixup pair, in image order: (name, even byte, pass).

    One per PASS, not per directory entry - the entry that repeats has
    two. The even byte is where the tool writes the even accumulator's
    answer and the odd byte is the one above it, so the pair is the two
    bytes a .fixup section reserves.
    """
    out = []
    n = 0
    for pname, start, pairs, end, _ in PASSES:
        for i in range(pass_repeats(start, pairs, end)):
            addr = start + 2 * pairs * i
            out.append((f"sis_fixup{n}", addr + 2 * pairs - 2, pname))
            n += 1
    return out


def check_passes():
    """The pass table, before anything derived from it is written."""
    end_of_last = None
    for name, start, pairs, end, _ in PASSES:
        if pairs < 1:
            fail(f"{name} has pairs {pairs}")
        if start % 2:
            fail(f"{name} starts at an odd address ${start:06X}")
        if end < start:
            fail(f"{name} ends ${end:06X} before it starts ${start:06X}")
        repeats = pass_repeats(start, pairs, end)
        span = 2 * pairs * repeats
        if end_of_last is not None and start < end_of_last:
            fail(f"{name} at ${start:06X} overlaps the pass before it")
        end_of_last = start + span

    # A fixup must be EVEN. The tool solves the last even and the last
    # odd byte of a pass, and an odd "even byte" would mean the two
    # accumulators had been swapped - which the BIOS would catch only
    # as a refusal to boot.
    for name, addr, pname in fixups():
        if addr % 2:
            fail(f"{name} for {pname} is odd at ${addr:06X}")

    # The two tables have to agree about the directory: three entries
    # and a terminator at sixteen bytes each have to fit the slot the
    # BIOS reads them out of.
    _, _, dirlen, _, _ = cell("sis_cartdir")
    want = (len(PASSES) + 1) * 16
    if want > dirlen:
        fail(
            f"the directory needs {want} bytes for {len(PASSES)} entries "
            f"and a terminator, but sis_cartdir is {dirlen}"
        )


ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SRC = os.path.join(ROOT, "src")
TESTS = os.path.join(ROOT, "tests")

# The phosphor scripts, which read this map as a rhai object map.
SCRIPT_DIR = os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "..", "tests", "phosphor"
)


def check_bios():
    """Tie the BIOS table to the comments that sourced it, both ways.

    A symbol in a debugger is worse than no symbol when it is wrong, and
    nothing in this script can tell whether $3874 really is the
    formatter - the tree's own documentation is the authority. So:

      forwards   every address here is documented in src/bios.h or
                 src/crt0.S, which is what makes it more than a guess
      backwards  every `BIOS $XXXX` marker in src/bios.h has an entry,
                 so documenting a service and forgetting to name it
                 fails here instead of going quiet

    The backward direction is the one that earns its keep: the forward
    one only catches a typo, while the backward one catches the whole
    class of "we learned something and the map did not."
    """
    import re

    # EVERY src/ source, not just bios.h and crt0.S. An address is
    # documented where it is USED - $23C's note is src/romcall.h's, on
    # the sound latch it reaches - and a check that reads two files
    # would call a true address undocumented.
    text = ""
    for name in sorted(os.listdir(SRC)):
        if name.endswith((".c", ".h", ".S")):
            with open(os.path.join(SRC, name), encoding="utf-8") as fh:
                text += fh.read()

    seen = set()
    entries = [(n, a) for n, a, _ in BIOS_ROM]
    entries += [(n, a) for n, a, _, _ in BIOS_SLOTS]
    for name, addr in entries:
        if name in seen:
            fail(f"{name} is listed twice")
        seen.add(name)
        # Either spelling: the tree writes a jump table slot as $178 and
        # a deep routine as $4D68, so a fixed width would miss one kind.
        spellings = {f"${addr:X}", f"${addr:04X}"}
        if not any(s in text for s in spellings):
            fail(
                f"{name} claims ${addr:X} and no source under src/ "
                f"documents that address"
            )
        if addr >= BIOS_END:
            fail(f"{name} at ${addr:04X} is outside the BIOS region $000000-$007FFF")

    # A slot has to land somewhere the map names. This is the check that
    # the slot/routine split buys: the pairing is data now, so pointing a
    # slot at an unnamed routine fails here rather than leaving a
    # backtrace half-labelled.
    named = {addr for _, addr, _ in BIOS_ROM}
    for name, _, target, _ in BIOS_SLOTS:
        if target not in named:
            fail(
                f"{name} jumps to ${target:04X} and the map does not name that routine"
            )

    have = {addr for _, addr, _ in BIOS_ROM} | {a for _, a, _, _ in BIOS_SLOTS}
    with open(os.path.join(SRC, "bios.h"), encoding="utf-8") as fh:
        for n, line in enumerate(fh, 1):
            m = re.search(r"BIOS \$([0-9A-F]{4})", line)
            if m and int(m.group(1), 16) not in have:
                fail(
                    f"src/bios.h:{n} documents BIOS ${m.group(1)} and the "
                    f"map does not name it"
                )


def check():
    """Overlaps and duplicates, before anything is written."""
    seen = {}
    for name, addr, length, kind, _ in CELLS:
        if name in seen:
            fail(f"{name} is listed twice")
        seen[name] = (addr, length)
        if kind not in (HARD, RAM, ROM, FREE):
            fail(f"{name} has unknown kind {kind!r}")
        if length < 1:
            fail(f"{name} has length {length}")
        # The generated declaration claims aligned(2), so an odd cell
        # would make the compiler emit a word access the 68010 faults
        # on. Catch it here rather than on the board.
        if kind in (RAM, FREE) and addr % 2:
            fail(
                f"{name} is at an odd address ${addr:06X}, and a cell is "
                f"declared aligned(2) - see ALIGN_ATTR"
            )
    ordered = sorted(CELLS, key=lambda e: e[1])
    for a, b in zip(ordered, ordered[1:]):
        if a[1] + a[2] > b[1]:
            fail(f"{a[0]} (${a[1]:06X}+{a[2]}) overlaps {b[0]} (${b[1]:06X})")


# A pointer table entry is a long: a 68010 address is 32 bits wide
# whatever the table holds. The one number in the record check that is
# not measured off something.
RECPTR_SIZE = 4

# A type tag is one byte, because $1B12A reads it with `move.b` and
# dispatches on it. Named rather than spelled inline so the bound is the
# ROM's fact and not a number in a comparison.
TYPE_TAG_MAX = 0xFF

# THE OLDER SPELLING OF EACH COUNT, bridged so the two cannot drift.
#
# src/records.h has defined these by hand since long before this table,
# and between 2 and 6 files walk an array with each. Generating a second
# spelling next to them created a hazard that neither had alone: edit
# SIS_DRIVE_COUNT to 24 and six files under-walk the drive array, while
# SIS_DRIVEREC_COUNT stays 25 and every gate passes, because nothing
# compares the two numbers. They agree today only because one person
# wrote both.
#
# The assert this emits is the cheap half of the fix and buys the
# expensive half time: migrating ~24 call sites onto the generated names
# is a real refactor, and until it happens this is what makes the old
# name safe to keep using.
#
# NAME THE EDIT THAT MAKES IT FAIL: change either number. They are
# written in two files by two mechanisms, so neither can move alone.
# WHICH CELLS GET A TYPED C ACCESSOR, emitted into recmap.h, instead of
# the byte blob memmap.h declares.
#
# ATARI WROTE C, and their routines take almost no arguments because the
# data were named globals: $259B4's second instruction is
# `movea.l #$400018,A2` because `sis_slots` was a variable, not because
# a caller handed it an address. A port that says `sis_slots[s].h.status`
# is their SOURCE; one that says `at_b(base + s * 0xE2 + 0x18)` is a
# transcription of their object code, and it drags a base parameter
# through every caller to do it.
#
# WHY AN ACCESSOR AND NOT AN `extern`. The byte declarations in memmap.h
# are backed two different ways: on the cartridge memmap.ld assigns
# `sis_slots = 0x400018`, which IS what SIS_AT(0x400018) yields, but on a
# host build memmap.c defines an ordinary object somewhere else entirely
# while SIS_AT yields `sis_host_image + 0x400018`. The two spellings are
# then TWO DIFFERENT PLACES on the host and the same place on the board,
# so a port writing one and a test reading the other disagree silently,
# host-only, with the cartridge correct. An accessor over SIS_AT has one
# backing in both builds. On m68k it emits the same `move.w $400396` the
# extern would; a converted cell drops its byte extern and its memmap.c
# storage, so the split cannot be reached through the old name either.
#
# BYTE ORDER IS NOT IN THE SOURCE. Atari wrote `short nslots;` and the
# 68010 made it big-endian. SIS_BE says the same thing to a host
# compiler and costs nothing on the board, where the target already
# agrees. It is harness machinery, not program semantics, which is why
# none of it reaches a call site: `sis_nslots` is an lvalue.
#
# THESE ARE NOW REAL VARIABLES RATHER THAN ACCESSORS, which is the
# destination the comment above was describing from a distance. An
# accessor was a macro over SIS_AT: one backing in both builds, but
# still a reach by address. `rom3.ld` includes `build/memmap.ld`, which
# already assigns `sis_slots = 0x400018`, so on the board a plain extern
# of the right type resolves to the hardware address with NO indirection
# at all. That is what Atari wrote, and `movea.l #0x400018,A2` at $259B8
# is the compiler having resolved it.
#
# WHY THIS BECAME POSSIBLE, having been impossible for the whole life of
# the port: a variable and an `at_u16(ADDR)` are different storage on a
# host, so every reader of a cell had to convert in one commit or they
# would disagree. For `sis_nslots` that was ~15 call sites, SEVEN wiring
# fields passing its address, and ~12 fixtures. With the ports retired
# a converting cell has NO readers left, so the atomic change is free.
# This is the cheapest this conversion will ever be.
#
# The host gets real storage too, defined in memmap.c with the type, so
# there is one object and not an image offset beside an object. Byte
# order then has nothing to do: a host variable holds what a test
# assigned it, in the host's own order, and `SIS_BE` is gone from the
# declarations below along with the image they were overlaid on.
#
#   ("u8",)/("u16",)/("u32",)   a scalar, as an LVALUE
#   ("i8",)/("i16",)    a SIGNED scalar, for a cell the ROM reads with
#                       arithmetic instructions: $1BB50 takes sis_pub_x
#                       apart with `asr`, not `lsr`, and the coordinate
#                       it splits comes from a record's int16_t
#                       `pos_x.w.whole`. Declaring such a cell unsigned
#                       costs a conversion warning at every assignment
#                       from the field that feeds it, which is the
#                       compiler pointing at a wrong type rather than
#                       noise to cast away.
#   ("ptr", "struct X") the cell HOLDS an address, so the variable is a
#                       pointer: that is what $259E2's `movea.l` reads
#   ("arr", "T")        the cell IS an array of T, sized LEN/sizeof(T)
#
# RAM ONLY. A ROM table has no host storage to define, so it stays an
# accessor until something needs it; `sis_windrose_x` came off this list
# for that reason and because $25B40 turns out to take no table at all.
# Index of an `arr` row's optional third element, the count macro.
CELL_VAR_COUNT_IDX = 2

CELL_VARS = {
    "sis_slots": ("arr", "struct sis_player_rec", "SIS_SLOTS_COUNT"),
    # THREE FRAME CURSORS, not twelve bytes. $13102 and its
    # neighbors store a list position here and the display
    # dereferences it, which is what a cursor IS.
    "sis_drive_cursors": ("arr", "const struct sis_frame *const *", "3"),
    # THE TWO $17CB8 SWEEPS AFTER THE PLAYERS. It walks all three arrays
    # with the same body, reading pos_x, pos_y and status off each, so
    # binding these two is what lets the port spell the second and third
    # loops with the record type rather than a stride.
    "sis_driverec": ("arr", "struct sis_drive_rec", "SIS_DRIVEREC_COUNT"),
    # $175C8 walks all seven and reaches +$18, +$19 and +$25, so the
    # cell stops being 462 bytes and becomes the array it is.
    "sis_acidrec": ("arr", "struct sis_acid_rec", "SIS_ACIDREC_COUNT"),
    # $186AC fills all 36 and clears all 36, reaching five fields.
    "sis_enemyrec": ("arr", "struct sis_enemy_rec", "SIS_ENEMYREC_COUNT"),
    # $1924E walks all nine looking for one to squash, reaching +$18,
    # +$1A, +$25, both position words, both velocity longs and +$1C.
    # Nine records of one struct and three kinds, which the struct's
    # own `kind` field is what distinguishes.
    "sis_minirec": ("arr", "struct sis_mini_rec", "SIS_MINIREC_COUNT"),
    # $28E3C reads the string pointer at +$2 with a move.l and hands it
    # to the formatter, and $28F62 fills the two position bytes through
    # bios_desc. Four fields with four readers, so the cell stops being
    # seven bytes and becomes the descriptor it is. sis_blitdesc is the
    # same shape and stays a blob until something reads it.
    "sis_textdesc": ("rec", "struct bios_desc_rec"),
    # The third of $28580's four, on the same shape as sis_textdesc.
    "sis_coindesc": ("rec", "struct bios_desc_rec"),
    # Eighteen bytes of which $28232 writes five. A byte array and not a
    # record: the five are a space, three glyphs and a terminator, built
    # one `move.b` at a time through the pointer at sis_coindesc + 2.
    "sis_coinstr": ("arr", "uint8_t", 18),
    # THE SIX REGISTRATION TABLES, which the map calls one record
    # split six ways. Four entries each, and the widths are the
    # map's own lengths: $10 over four longs, 8 over four words,
    # 4 over four bytes. Only the host arm of bios_register writes
    # them; on the cartridge $2A24 does the registration itself.
    "sis_blitslot": ("arr", "uint32_t", 4),
    "sis_blitdest": ("arr", "uint16_t", 4),
    "sis_blitflag": ("arr", "uint8_t", 4),
    "sis_blitattr": ("arr", "uint16_t", 4),
    "sis_blitzero": ("arr", "uint16_t", 4),
    "sis_blitlive": ("arr", "uint8_t", 4),
    "sis_printdesc": ("rec", "struct bios_desc_rec"),
    # THE LAST OF THE FOUR TO BECOME A RECORD. sis_coindesc and
    # sis_textdesc were typed when their routines were ported and this
    # one stayed a byte array, which $28580 made conspicuous: it writes
    # the same field of all four, and three of the writes were a field
    # name while the fourth was an offset. No C read the array form.
    "sis_blitdesc": ("rec", "struct bios_desc_rec"),
    "sis_printbuf": ("arr", "uint8_t", 36),
    "sis_textbuf": ("arr", "uint8_t", 18),
    "sis_blitbuf": ("arr", "uint8_t", 18),
    # A WORD, and never compared: $1489E writes it with move.w and
    # $1097E reads it with one. Unsigned because every reader MASKS it
    # ($4000, $8000, $3000, 7) rather than branching on its sign, which
    # is the test the two i16 cells below meet and this one does not.
    # $104DA reads its HIGH BYTE as a byte, which is an access width,
    # not a second type: the port spells that one with a shift.
    "sis_ram_3dc": ("u16",),
    # Both words are compared with signed branches; see their cells.
    "sis_attract_page": ("i16",),
    "sis_coinmode": ("i16",),
    # Signed, from the blt at $14774 that is the cartridge's only read of
    # it: a port spelling this unsigned puts the ordinary -1 boot on the
    # banner path.
    "sis_faultcode": ("i8",),
    # THE SWITCH FOLD'S THREE BYTES, promoted for $2893C, which is the
    # only routine that reads or writes any of them. A record and not
    # three cells because the row below already settled that the three
    # are one mechanism and the odd halves are not part of it: typing
    # them separately would drop that, and a byte array made the port
    # index 0, 2 and 4 with the layout spelled out at every use.
    "sis_inputdbnc": ("rec", "struct sis_dbnc"),
    # The global bonus countdown, as the record $28C38 is handed.
    "sis_countdown": ("rec", "struct sis_timer"),
    # $14966 saves both position longs here before a provisional move
    # and reads them back when the arc changed, with move.l either way.
    "sis_save_x": ("u32",),
    "sis_save_y": ("u32",),
    # $186AC's latch, and the table pointer it swaps halfway through.
    "sis_ram_760": ("u8",),
    "sis_enemy_delaycur": ("ptr", "const uint16_t"),
    "sis_marbrec": ("arr", "struct sis_marble_rec", "SIS_MARBREC_COUNT"),
    "sis_actorrec": ("arr", "struct sis_actor_rec", "SIS_ACTORREC_COUNT"),
    # PROMOTED FOR $264AA, which mode 3 hands one of these: $19E42 takes
    # its record from its caller $19A40, and $19A48 loads $4019F8 as an
    # immediate. The sight buffer at +$26 is a field of this record, so a
    # host test wanting the real array needs the real type.
    "sis_birdrec": ("arr", "struct sis_bird_rec", "SIS_BIRDREC_COUNT"),
    # TAGLESS AND TABLELESS, like sis_driverec: the object list is not a
    # record kind reached through the type dispatch, it is a list of
    # handles TO the kinds. The count macro comes from its RECORDS row,
    # so the extern's bound and that row's 31 are one fact.
    "sis_olist": ("arr", "struct sis_mob", "SIS_OLIST_COUNT"),
    # SIGNED, and $1181E is the whole reason: it compares the cell
    # against -1 with a signed branch before decrementing, so the spent
    # state is a negative value rather than a wrap. Read unsigned, the
    # countdown would fire at $FFFF and never at -1.
    "sis_snd_delay": ("i16",),
    # A WORD FOR THE SAME REASON AS sis_snd_disable BELOW: $13AA2 reads
    # it with `move.w` and $13AC2 writes it back with one, and the LFSR
    # shifts through all sixteen bits. Unsigned because it is a bit
    # pattern: $13ABA's `roxl.w` carries bit 15 out and the feedback bit
    # in, which a signed cell would describe as a sign change.
    "sis_rng": ("u16",),
    # A SIGNED WORD, which both its readers spell out: $288FA and $28914
    # compare it with `cmp.w` against a literal and branch on `bgt`, and
    # $282CE divides it by 12 with `divs.w`. A negative value therefore
    # takes $288F8's last arm rather than its first, which is a
    # different answer than an unsigned read would give.
    "sis_snd_timer": ("i16",),
    # The two scroll cells are words the routine only forwards, never
    # tests, so neither has a sign to respect; the state byte beside the
    # timer is compared against 0, 1 and 2.
    "sis_yscroll": ("u16",),
    "sis_yscroll_live": ("u16",),
    "sis_snd_state": ("u8",),
    # A LONG, AND EVERY READER AGREES. $104CC clears it with `clr.l`,
    # $1411C masks it with 7 after a `move.l`, and $19BC2 does the same
    # thing again for the bird tick's every-eighth-frame gate. A byte
    # array here would make both of those readers spell out a big-endian
    # fold of four bytes to ask about the low three bits.
    "sis_ram_010": ("u32",),
    # A WORD, which its own row has said since before anything read it:
    # $158B0 is a `tst.w` and nothing more, so the cell is tested whole
    # and never arithmetic. Unsigned because the test is against zero.
    "sis_ram_3b6": ("u16",),
    "sis_snd_disable": ("u16",),
    "sis_snd_once": ("u8",),
    "sis_frame_latch": ("u8",),
    "sis_master": ("i16",),
    "sis_nslots": ("u16",),
    # BOTH ARE WORDS, which is how $1A236 writes them: a clr.w at
    # $1A23E and a move.w #1 at $1A244. The cells carried no C form
    # until that routine was ported, because nothing in C had reached
    # them; a uint8_t[2] would have made the ROM's two word stores
    # into byte pairs.
    "sis_access_idx_arg": ("u16",),
    "sis_access_fixed_arg": ("u16",),
    "sis_level": ("u16",),
    "sis_tile_x": ("u16",),
    "sis_tile_y": ("u16",),
    # SIGNED, AND THE TWO ABOVE ARE NOT. Both readings are the ROM's and
    # they differ: $16130 takes `prev minus current` and tests it
    # against -1, which needs the sign, while $121B8 writes the pair
    # from an `asr.l #19` of a position that can be negative.
    #
    # THE CURRENT PAIR STAYS UNSIGNED because its own rows said so
    # before anything read them and changing a committed choice here
    # would be churn; a reader that needs them signed casts, which is
    # what $13704's `movea.w` does to sis_tile_x anyway. $121B8 plants
    # $FFFF in that cell at $121FC, so the difference between the two
    # readings is reachable and not theoretical.
    # THE THIRD SAVED LONG, typed because its two siblings are and the
    # same instruction writes all three: $121B8 copies a record's +$C,
    # +$10 and +$14 into them with three `move.l`s and $1BDE2 copies all
    # three back. A byte array for one of a matched trio made $1BC88's
    # restore spell out a fold the other two did not need.
    # $1C676'S OWN THIRTEEN CELLS, typed because that routine writes
    # every one of them and reads nothing else of its own. The four
    # direction codes and the support mask are BYTES, written with
    # `move.b` and `or.b`, and the eight heights are SIGNED WORDS: the
    # edge interpolation adds a `(dx * sub + 4) >> 3` that is negative
    # whenever the pair slopes the other way, and the normalization at
    # $1CA66 subtracts sis_norm from each with `sub.w`.
    #
    # STILL EIGHT VARIABLES AND NOT AN ARRAY. sis_height0's own row has
    # the evidence and it does not change here: typing each one does not
    # make them indexable, and the map keeps eight rows for the reason
    # that row gives.
    "sis_supmask": ("u8",),
    "sis_dir0": ("u8",),
    "sis_dir1": ("u8",),
    "sis_dir2": ("u8",),
    "sis_dir3": ("u8",),
    "sis_height0": ("i16",),
    "sis_height1": ("i16",),
    "sis_height2": ("i16",),
    "sis_height3": ("i16",),
    "sis_height4": ("i16",),
    "sis_height5": ("i16",),
    "sis_height6": ("i16",),
    "sis_height7": ("i16",),
    "sis_save_gnd": ("u32",),
    "sis_prev_tile_x": ("i16",),
    "sis_prev_tile_y": ("i16",),
    # THE THREE CELLS $262B2 ANSWERS AND $2591A READS BACK. Longs for the
    # first two from the instructions on both sides: $262C2 and $2635A
    # write with `move.l`, and $25928 and $25936 read with `move.l` and
    # then `asl.l #16` into a slot's pos_x. A word cell would have been
    # loaded with `move.w` and sign-extended.
    #
    # UNSIGNED IS THE RECORDED CHOICE AND NOT A FORCED ONE, the same way
    # sis_camtotal's is. Nothing on either side does arithmetic a sign would
    # change: a 16-bit left shift is blind to it, and the value is a tile
    # index times 8 plus 4, so it is non-negative by construction. A
    # writer that sign-extended, or a reader that compared it against
    # zero, would be the evidence to flip these; there is none today.
    # $17CB8 WRITES IT WITH `move.l D0,(A2)` at $17D96, through an address
    # register it loaded at $17CC8, so it is a long and not the four bytes
    # memmap.h spelled. Promoted with the scan itself: the port assigns it
    # once per sweep and there is no reader in the cartridge to disagree.
    "sis_prox_idx": ("u32",),
    "sis_respawn_x": ("u32",),
    "sis_respawn_y": ("u32",),
    # One byte, and $262CE's `move.b #$FF` sentinel is why it is unsigned:
    # $262DA tests it against $FF rather than against -1.
    "sis_respawn_attr": ("u8",),
    "sis_lvlrec": ("ptr", "struct sis_level_header"),
    # The queue cursor. A char * in Atari's source and a char * here,
    # volatile because the drain runs from an interrupt: see "vptr".
    "sis_dispq": ("vptr", "uint8_t"),
    # A WORD, AND THE ACCESS WIDTH AGREES WITH THE CELL for once:
    # $1166 clears it with `clr.w`, $14238 writes `move.w D1,(A4)`,
    # $14486 accumulates with `add.w D0,(A4)` and $141FC tests it
    # with `tst.w`. $40000D has no xrefs of its own, so there is no
    # pad here of the kind $400009 is beside sis_scroll_armed.
    # UNSIGNED because nothing proves otherwise: the branches after
    # those reads are `bne` and `bra`, which carry no sign, and the
    # values are sis_rowbound's 72 and 168 widened by 16.
    "sis_scroll_pending": ("u16",),
    # THE CELL HOLDS A RECORD'S ADDRESS, which $1337C writes with
    # `move.l A0,(abs)` and $13466 reads back with `movea.l`, so the
    # variable is the pointer. It was uint8_t[4] and the port spelled
    # it two ways: src/drive.c wrote the NAME through wr_be32 while
    # framescroll.c and upload.c read the IMAGE through
    # at_u32(SIS_DRAW_REC_ADDR). On the board both reach $400974; on a
    # host the array and the image are different bytes, so drive.c's
    # publication was invisible to the two routines that consume it,
    # and a host test could only ever exercise one side.
    "sis_draw_rec": ("ptr", "struct sis_drive_rec"),
    "sis_chasecur": ("ptr", "struct sis_chase_step"),
    "sis_chasetimer": ("u16",),
    # A CURSOR INTO A RECORD, so the pointee is the emitted word and not
    # a struct: $264AA writes three bare words per entry through it and
    # the triple has no declared type yet.
    "sis_sightcur": ("ptr", "uint16_t"),
    "sis_hudrec": ("arr", "struct sis_hud_rec", "SIS_HUDREC_COUNT"),
    "sis_pub_x": ("i16",),
    "sis_pub_y": ("i16",),
    # A WORD, from $1BA40's `move.w (0x0040097e).l,D2w`, where this had
    # been a bare 2-byte pair. SIGNED IS NOT FORCED BY THAT ROUTINE and
    # the choice is recorded rather than claimed: $1B9CC only ever adds
    # it in word arithmetic, which is blind to the sign, and never
    # sign-extends it alone. It is called a bias on heights and heights
    # here are signed, so i16 is the reading that composes; a reader that
    # sign-extends it would be the evidence either way.
    "sis_camtotal": ("i32",),
    # THE THREE BYTES $117B2 WRITES, each a counter or a flag the loop
    # reads back: signed for the deadman's stall, which $28852 compares
    # against $14 with a signed `cmpi.b`, and unsigned for the other two,
    # which are only tested against zero and one.
    # THE BIOS'S UNPACK BUFFER. sis_defscores carries the same layout
    # and takes no form of its own: it is a ROM cell, which the map
    # will not emit as a record array, so it is read through
    # SIS_AS_CONST at SIS_DEFSCORES_ADDR. Same for sis_troublemakers,
    # which is a whole descriptor in ROM.
    "sis_bios_hirec": ("rec", "struct sis_hiscore_rec"),
    # THE LONG THE BIOS CHASES for the operator block, so a pointer
    # and not a number. bios_classify, bios_counter and bios_hiscore
    # all chase it; typing the cell without typing those three
    # fields would leave the chase reading the image on a host while
    # the cell itself lives elsewhere.
    "sis_bios_hictl": ("ptr", "uint8_t"),
    "sis_deadman_stall": ("i8",),
    "sis_slip": ("u8",),
    # An ADDRESS held as a long, compared against SP and replaced by it,
    # so unsigned: $100B0 seeds it from SP and every value it ever holds
    # is a stack pointer in cart RAM.
    "sis_stackfloor": ("u32",),
    "sis_ram_3e4": ("u8",),
    # A LONG, which the cell note above already argued: $26978 is
    # `eor.l #1,(A5)` on it and $177F8 reads the whole long to index
    # one table and its low word to nudge a row.
    "sis_probebias": ("u32",),
    # A SIGNED WORD, added to $264AA's bitmap base as a BYTE count
    # rather than a column index: $266E2 sign-extends it and $266F4
    # adds the whole long to the pointer. Every access to it anywhere
    # is `move.w`.
    "sis_ram_45c": ("i16",),
    # BOTH SIGNED BYTES, and in this routine the sign is the point.
    # $26D5A tests the prescaler with `tst.b` and branches on `blt`, so
    # a negative value is how the cycle is switched off; and $26D74
    # sign-extends the phase through `ext.w` and `ext.l` before adding
    # 12, so the set number is signed arithmetic on a signed byte.
    "sis_palcyc_phase": ("i8",),
    "sis_palcyc_pre": ("i8",),
    "sis_norm": ("i16",),
    # UNSIGNED, unlike the published point they come from: $1BB5A and
    # $1BB6A store `pub & 7`, so the value is 0 to 7 whatever the sign
    # of the input, and both readers want it that way - $1CC62
    # multiplies it by a gradient and $160F6 indexes with it.
    "sis_sub_x": ("u16",),
    "sis_sub_y": ("u16",),
    # 0 or 1, and A WORD: the writes are `move.w #1` and `clr.w`, so a
    # byte read of $4006A2 is the high half and always the zero one.
    # The map's note records that the cell was modeled as a byte and
    # that the ports were right only by spelling the width at each use.
    "sis_slope": ("u16",),
    # The two ground gradients $1CC62 folds out of the height grid, one
    # per axis. SIGNED, and twice over: each is a `sub.w` of two corner
    # heights, so either sign is reachable, and $1CCE0 and $1CCEA read
    # them back with `muls.w`, which is the SIGNED multiply. A u16 here
    # would differ from the ROM on every downhill tile.
    "sis_gdelta_0": ("i16",),
    "sis_gdelta_1": ("i16",),
    # The height walker's own cells. THE GRID IS THE OUTPUT and the one
    # with a shape: four corners for each tile of the 2x2 neighborhood,
    # written a corner at a time in the order 0, 2, 1, 3 because the
    # output step in sis_gridstep walks it that way.
    # 2 tiles by 2 tiles by 4 corners, written from the GEOMETRY so the
    # assert compares it against the map's 32, which came off $1A642
    # naming $401C48 and subtracting the base.
    "sis_heightgrid": ("arr", "int16_t", "2 * 2 * 4"),
    # SIGNED: $1CBE2 and $1CC36 add a reference word to a height that
    # $1CBDE has already biased by -$40, and $1CC32's arm can leave the
    # sum either side of zero.
    # 160, the count the map's note says was MEASURED off $18FD0's
    # stream for the attract level rather than proven. The assert ties
    # it to that measurement; a level that expands further moves both.
    "sis_refs": ("arr", "int16_t", "160"),
    # The link table the walker chases a terrain word through. Unsigned:
    # the words are compared against $800 and $1000 as magnitudes, and
    # an entry is an index back into this same table.
    # 257 words. THE LENGTH IS A GAP, not an extent: the map says so,
    # and $1CBC4's $7FE mask would reach far past it. The reader's own
    # index is what stays small.
    "sis_rlinks": ("arr", "uint16_t", "257"),
    # PLAYFIELD RAM, and a word array because that is how it is
    # addressed. $1CABA is the one reader that wants the base as a
    # NUMBER, adding a screen offset to it and pulling a packed field
    # out; everything else writes it as a destination.
    # Words up to MOTION-OBJECT RAM at $A02000, which is where the cell
    # stops. This read `0x3000 / 2` and `motion-object RAM at $A03000`
    # until the board's region table settled both: $A03000 is ALPHA RAM
    # and Mob is $A02000+$1000. The count is written as the gap so the
    # generated assert compares it against the row's own length rather
    # than restating it, which is what caught this when the row moved.
    "sis_playfield": ("arr", "uint16_t", "0x2000 / 2"),
    # COLOR RAM IS MEMORY AND NOT A REGISTER, so it is typed for the
    # same reason sis_playfield above is: $121B0 clears it and every
    # reader takes back what was written. 512 longs in the map's
    # length, which is 1024 colors of one word each.
    "sis_palette": ("arr", "uint16_t", "SIS_PALETTE_LEN / 2"),
    # TWO POINTERS, which is what the cell is: $1A470 writes the first
    # entry's address and the last's, and $1ABD4 binary-searches
    # between them. The height walker reads only [0], as the base of
    # the terrain word table it indexes.
    #
    # A LITERAL 2 AND NOT A COUNT MACRO. A count from the cell length
    # would divide 8 by sizeof(pointer), which is 4 on the 68010 and 8
    # on the host this also compiles for; the pair is two either way,
    # and a pointer cell is already exempt from the size assert for
    # exactly that reason.
    "sis_tsearch_bounds": ("arr", "const uint16_t *", "2"),
    # The four MOB stream cursors, as $1A8D2 advances them: each points
    # at the next word of its own parallel array, so they are writable
    # pointers to words rather than the const ones above.
    "sis_mobcur": ("arr", "uint16_t *", "4"),
    "sis_mobseq": ("u16",),
    # THE PAGE WORD PAIR, staged and latched. $26E14 reads the live one
    # twice (the flip, and the bank it replays FROM) and writes the
    # staged one, so both are typed rather than address-only.
    "sis_pageword": ("u16",),
    "sis_pageword_live": ("u16",),
}


def cell_var_decl(cell, spec):
    """One CELL_VARS declaration, without the `extern` or the `;`.

    Shared by recmap.h and memmap.c so the declaration and the host
    definition cannot drift: one of them saying `[2]` while the other
    says `[4]` is the bug that let a fixture stage four slot records
    over sis_olist.
    """
    kind = spec[0]
    up = cell.upper()
    if kind in ("u8", "u16", "u32"):
        return f"uint{kind[1:]}_t {cell}"
    if kind in ("i8", "i16", "i32"):
        return f"int{kind[1:]}_t {cell}"
    if kind == "ptr":
        return f"{spec[1]} *{cell}"
    if kind == "vptr":
        # A POINTER AN INTERRUPT ALSO TOUCHES. sis_dispq is the one:
        # $26B66 blanks it, writes through it and puts it back, and the
        # drain's opening `tst.l` reads the blank as nothing to do. Plain,
        # the compiler drops the blanking store as dead - measured, the
        # push came out with no `clr.l` at all - and a drain arriving
        # mid-update would walk a cursor that is being changed.
        return f"{spec[1]} *volatile {cell}"
    if kind == "rec":
        # ONE record, not an array of one. The length assert below is
        # the same claim an `arr` row makes and catches the same edit:
        # a field added to the struct without the map's length growing.
        return f"{spec[1]} {cell}"
    if kind == "arr":
        # A third element names the count macro the record binding
        # already emits. Preferred over `LEN / sizeof(T)` because that
        # division is arithmetic a static analyzer cannot see through:
        # cppcheck read `sis_slots[1]` as out of bounds, having sized
        # the record without its packed attributes. The count is also
        # the map's own number rather than one computed here.
        if len(spec) > CELL_VAR_COUNT_IDX:
            return f"{spec[1]} {cell}[{spec[CELL_VAR_COUNT_IDX]}]"
        return f"{spec[1]} {cell}[{up}_LEN / sizeof({spec[1]})]"
    fail(f"{cell} has unknown CELL_VARS kind {kind!r}")
    return ""


def emit_cell_vars(lines):
    """The CELL_VARS block, at the foot of recmap.h.

    It goes last because a ptr or arr row names a record struct, and by
    here every one of them is declared.
    """
    if not CELL_VARS:
        return
    lines.append("/* ---- the cells that are REAL VARIABLES. See CELL_VARS in")
    lines.append(" * tools/memmap.py for why these are externs rather than")
    lines.append(" * accessors over SIS_AT, and why no byte order appears.")
    lines.append(" *")
    lines.append(" * On the board build/memmap.ld assigns each of these its")
    lines.append(" * hardware address, so `sis_slots[s].h.status` compiles to")
    lines.append(" * the same absolute access the ROM uses. On a host memmap.c")
    lines.append(" * defines the storage, so there is one object either way.")
    lines.append(" */")
    for cell in sorted(CELL_VARS):
        spec = CELL_VARS[cell]
        if spec[0] == "ptr" or spec[0] == "vptr":
            lines.append(f"/* {cell} HOLDS an address: the variable IS the pointer. */")
        lines.append(f"extern {cell_var_decl(cell, spec)};")
        if spec[0] == "arr":
            # NAME THE EDIT THAT MAKES THIS FAIL: change the record's
            # size, or the map's count for it, without the other. The
            # array then stops covering the cell exactly, either too few
            # records to fill it or more than fit, and this catches both
            # directions where a modulo on the length alone caught only
            # a ragged remainder.
            # AN ARRAY OF POINTERS CANNOT MAKE THIS CLAIM, for the same
            # reason a scalar pointer is exempt below: the element is 4
            # bytes on the 68010 and 8 on the host this also builds for,
            # so the one cell length cannot equal both. The count is the
            # fact worth keeping there and it is written as a literal.
            if len(spec) > CELL_VAR_COUNT_IDX and not spec[1].endswith("*"):
                lines.extend(
                    pointer_width_guard(
                        spec[1].replace("struct ", ""),
                        f"SIS_LAYOUT_ASSERT({spec[CELL_VAR_COUNT_IDX]} "
                        f"* sizeof({spec[1]}) == {cell.upper()}_LEN);",
                    )
                )
            else:
                lines.append(
                    f"SIS_LAYOUT_ASSERT({cell.upper()}_LEN % sizeof({spec[1]}) == 0);"
                )
        elif spec[0] != "ptr" and spec[0] != "vptr":
            # A SCALAR MUST COVER ITS CELL EXACTLY. NAME THE EDIT THAT
            # MAKES THIS FAIL: give sis_pub_x the kind "i32" and it
            # fires, because $400690 is two bytes and the variable would
            # then reach into sis_pub_y.
            #
            # Not redundant with the row's own length: that number comes
            # from the map and this type comes from CELL_VARS, which are
            # two independent statements about the same cell. The `arr`
            # rows above have had this since they existed; a scalar row
            # had nothing, so a wrong width was a silent overlap rather
            # than a build failure. That is the §11 bug class exactly,
            # and it is the one a count of 167 asserts did not catch.
            lines.append(f"SIS_LAYOUT_ASSERT(sizeof({cell}) == {cell.upper()}_LEN);")
    lines.append("")


# A RECORD WHOSE SIZE FOLLOWS THE POINTER WIDTH. The same fact the
# pointer-array note above records, one level in: struct sis_actor_rec
# holds two real `struct sis_waypoint *` members, which the 68010
# compiles to the four-byte longs Atari's record holds and a 64-bit host
# compiles to eight. So its size is $60 on the board and larger here,
# and an assert comparing it with the map's length can only be made
# where a pointer is four bytes.
#
# A NAME MUST EARN ITS WAY IN. A record that grows a real pointer and is
# not listed here fails the HOST build on the assert, which is the
# direction that failure should go: the guard is granted deliberately
# and never by default.
POINTER_BEARING_RECORDS = (
    "sis_actor_rec",
    "sis_marble_rec",
    "sis_acid_rec",
)


def pointer_width_guard(struct, body):
    """`body`, under the pointer-width guard if the struct needs one."""
    if struct not in POINTER_BEARING_RECORDS:
        return [body]
    return [
        "#if __SIZEOF_POINTER__ == 4 /* the board, where Atari's layout holds */",
        body,
        "#endif",
    ]


# WHICH RECORD KINDS STILL HAVE A C STRUCT, and so can have their
# stride checked against the compiler's sizeof. Every other kind's
# struct went with the retired records.h and the ports that read it:
# naming one here that is not declared in src/ does not weaken a check,
# it stops the generated header compiling.
#
# A KIND IS ADDED WHEN A ROUTINE THAT READS IT LANDS, not before. The
# tower this replaces declared twenty-two, seventeen of which no live
# code mentioned, and six hundred lines of field names with no reader
# read as a finished map rather than an unfinished one.
LIVE_RECORD_STRUCTS = frozenset(
    {
        "sis_player_rec",
        "sis_marble_rec",
        "sis_actor_rec",
        "sis_drive_rec",
        # $175C8 is the routine that read it: it walks all seven pools,
        # tests +$18, and writes +$19 and +$25. Added when it landed and
        # not before, per the note above.
        "sis_acid_rec",
        "sis_enemy_rec",
        # $1924E is the routine that read it, and it reads nine records
        # of three kinds through the one struct. Added with that port.
        "sis_mini_rec",
        # $2893C is the routine that reads it, and it is the only one:
        # all three bytes are absolutes in its own instruction stream.
        # Added with that port, per the note above.
        "sis_dbnc",
        # $28C38 is the routine that reads it, and it reads TWO of
        # them: the global at sis_countdown and the one inside each
        # player record at +$6A. Added with that port.
        "sis_timer",
        # $18A1E is the routine that reads it: it takes the three world
        # words at +$00, +$02 and +$04, the style byte at +$0A, and
        # writes the screen long at +$06. Added with that port and
        # $189E2's walk over the two records, per the note above.
        "sis_hud_rec",
    }
)

# EMPTY, AND THE SEVEN THAT WERE HERE ARE GONE WITH THEIR TARGETS. Each
# bridged a count this table generates to a hand-written #define of the
# same number in src/records.h, so that neither could move alone. That
# file was retired with the ports, taking all seven defines, so every
# bridge outlived the thing it was bridging to at once.
#
# IT IS NOT DELETED, because an entry added here still earns the check
# below: a future kind may well arrive with a count spelled twice.
LEGACY_COUNTS = {}

# THE ROM DATA TABLES, as an element type and a count.
#
# RECORDS above covers arrays of records in Atari's RAM. This covers the
# other half of what the map holds: tables of scalars in Atari's ROM,
# where the thing a reader needs is how WIDE one entry is. Mistaking a
# word table for a byte table is the cheapest way to read Atari's data
# wrongly, and until now the width lived only in prose.
#
# WHAT THE CHECK IS. width(type) * count against the cell's length, and
# the two numbers are written in different places: the count here, the
# length in CELLS. Changing either alone fails, which is the same drift
# protection the record rows get and the same error sis_driverec had.
#
# WHAT IT IS NOT. SIGNEDNESS IS PROSE. int8_t against uint8_t changes no
# length and no check here can see it, so a row's signedness is the
# note's claim and nothing more. It is still worth spelling, because a
# reader reaching for this table wants the type and not just the width,
# but do not read `int16_t` as established the way the count is.
#
# ONLY WHAT THE NOTE ALREADY SETTLED. A row here states nothing new. It
# is admitted when its own note gives a count and a width that multiply
# to the cell's length, which is why the list stops at 20 of 55 unbound
# ROM cells rather than covering them. The rest say things like "the
# painter's step table: eight direction entries indexed by four", where
# a width is readable but not stated, and a guessed width in a checked
# table is worse than a width left in prose: the check would pass and
# the guess would look settled.
#
# A NOTE THAT COUNTS BYTES IS NOT A COUNT. Five cells were nearly
# admitted on a phrase giving their TOTAL size - sis_respawntab's "24
# bytes" is six longs, not twenty-four of anything. Width 1 rows are
# therefore only taken where the note names the element, as
# sis_proxvel's SHAPE line does.
#
# (cell, element C type, count, note)
ROMDATA = [
    (
        "sis_anim_rest",
        "struct sis_frame *const",
        12,
        "THE SEQUENCE A RECORD FALLS BACK TO. $14CC4 and $14CCA plant it in both fields at a spawn, the stop arm compares against it, and $15460's modes 0 and 3 reach it when neither axis wants to move.",
    ),
    (
        "sis_anim_x_pos",
        "struct sis_frame *const",
        9,
        "Modes 0 and 3, stepping toward a larger x.",
    ),
    (
        "sis_anim_y_pos",
        "struct sis_frame *const",
        9,
        "Modes 0 and 3, stepping toward a larger y. y wins when both axes want to move.",
    ),
    (
        "sis_anim_y_neg",
        "struct sis_frame *const",
        9,
        "Modes 0 and 3, stepping toward a smaller y.",
    ),
    (
        "sis_anim_x_neg",
        "struct sis_frame *const",
        9,
        "Modes 0 and 3, stepping toward a smaller x.",
    ),
    (
        "sis_anim_mode1",
        "struct sis_frame *const",
        35,
        "Mode 1's own, and the longest of the fourteen.",
    ),
    (
        "sis_anim_mode2",
        "struct sis_frame *const",
        2,
        "Mode 2's own, a single frame. The arm that reads what is already there, stepping back while the cursor is within four entries of home.",
    ),
    (
        "sis_anim_mode6",
        "struct sis_frame *const",
        27,
        "Mode 6's own.",
    ),
    (
        "sis_anim_m4_x_pos",
        "struct sis_frame *const",
        5,
        "Mode 4 facing a larger x, from the velocity copy at +$1C.",
    ),
    (
        "sis_anim_m4_y_pos",
        "struct sis_frame *const",
        5,
        "Mode 4 facing a larger y. The tie goes to y, $155E2's cmp.l being followed by ble.",
    ),
    (
        "sis_anim_m4_y_neg",
        "struct sis_frame *const",
        5,
        "Mode 4 facing a smaller y.",
    ),
    (
        "sis_anim_m4_x_neg",
        "struct sis_frame *const",
        5,
        "Mode 4 facing a smaller x.",
    ),
    (
        "sis_anim_mode5",
        "struct sis_frame *const",
        31,
        "Mode 5's own.",
    ),
    # THE ACID RECORD'S FOUR, the same object as the thirteen above and
    # walked by $1725A rather than $149A8. $1D242 picks one from the sign
    # of the step and plants its address in the record.
    (
        "sis_acidseq_xpos",
        "struct sis_frame *const",
        8,
        "A positive x step: seven frames and the sentinel.",
    ),
    (
        "sis_acidseq_ypos",
        "struct sis_frame *const",
        8,
        "A positive y step, which takes priority over either x. Seven frames and the sentinel.",
    ),
    (
        "sis_acidseq_yneg",
        "struct sis_frame *const",
        16,
        "A negative y step, fifteen frames and the sentinel - twice the length of either positive run.",
    ),
    (
        "sis_acidseq_rest",
        "struct sis_frame *const",
        16,
        "Neither axis moving, which is the else arm and not a fourth direction. Fifteen frames and the sentinel.",
    ),
    (
        "sis_difftab",
        "int16_t",
        97,
        "A word per corner difference, indexed by the difference itself.",
    ),
    (
        "sis_cornermask",
        "uint16_t",
        4,
        "One word per probe direction. TRANSCRIBED BUT CHECKED LIKE A "
        "COMPUTED ROW, which no other transcribed row here can be: "
        "tools/romdata.py derives each mask from sis_cornerpair's "
        "matching entry, corner n being bit 12 + n, and fails if the "
        "two disagree. Its partner carries a [4][2] shape and is "
        "declared in src/romdata.h for the reason sis_gridstep is.",
    ),
    (
        "sis_enemy_delaypick",
        "uint16_t",
        96,
        "The four picked pairs, start half then reload half each. THE "
        "COUNT IS THE BYTE EXTENT IN WORDS; the SHAPE is "
        "src/romdata.h's [4][2][12], asserted back against this cell's "
        "length the way sis_oritab's is. Its selector arms carry "
        "POINTERS into it and so have no row here, for the reason "
        "sis_sightcol has none: a host pointer is not four bytes.",
    ),
    (
        "sis_enemy_delay",
        "uint16_t",
        48,
        "Both detach-delay tables, start then reload. THE COUNT IS THE "
        "BYTE EXTENT IN WORDS and so covers the pair; the SHAPE is "
        "src/romdata.h's [2][24], asserted back against this cell's "
        "length the way sis_oritab's is. Transcribing the start half "
        "under a second name is what this row prevents: it was carried "
        "twice, once here and once as a sis_lvl3_word2 nothing checked "
        "against this one.",
    ),
    (
        "sis_sinetab",
        "int16_t",
        102,
        "The 402-step ring folds through these 102 words four ways. "
        "PORTED, AND THE ONLY ROW HERE THAT IS: our sis_sine carries "
        "the same 102 words, computed from round($4000 * cos(i / 64)) "
        "rather than copied, and tools/romdata.py checks every one of "
        "them against this address before emitting the array. The "
        "generated file asserts this cell's address and count back, so "
        "re-counting the row or moving the cell fails the build "
        "instead of leaving that check pointed somewhere stale. "
        "Nothing in the sources reads this address any more: phys.c "
        "and slots.c index sis_sine.",
    ),
    ("sis_interptab", "int16_t", 25, "The 25 words $1C61E interpolates between."),
    (
        "sis_windrose_x",
        "int8_t",
        8,
        "Eight signed bytes, one per compass direction, emitted by "
        "tools/romdata.py and read by sis_rose_seed in src/setup.c. The "
        "row is here so the array's bound and this cell's element count "
        "stay one fact: the generated file asserts the address back.",
    ),
    (
        "sis_windrose_y",
        "int8_t",
        8,
        "The y half of the pair above, read in the same loop and bounded the same way.",
    ),
    (
        "sis_scorex",
        "uint8_t",
        2,
        "The two score columns, carried as sis_scorecol. Named for its "
        "address when nothing had been read; the array it feeds was "
        "found by searching romdata.py for THIS ADDRESS and not for the "
        "cell's name.",
    ),
    (
        "sis_markodds",
        "uint8_t",
        6,
        "One threshold byte per level, compared unsigned against "
        "sis_markroll. Level 1's is zero, which is what makes the "
        "marking never fire there.",
    ),
    (
        "sis_markregion",
        "uint8_t",
        20,
        "Six $FF-terminated region lists in one block. NO MACRO SITE AND "
        "READ EVERY FRAME: region.c walked it through the pointer it "
        "took out of sis_markregtab, so it had to be carried in the same "
        "commit as that table or the image would drop bytes our code "
        "reads.",
    ),
    (
        "sis_markregtab",
        "uint32_t",
        6,
        "Six pointers into sis_markregion, one per level. COUNTED AS "
        "LONGS BECAUSE ROMDATA_WIDTH TAKES SCALARS ONLY: the array is "
        "const uint8_t *const [6], declared in src/romdata.h, which is "
        "the sis_oritab pattern and why there is no PORTED_ROMDATA row.",
    ),
    (
        "sis_timercol",
        "uint8_t",
        4,
        "The column each $286EE selector paints its box at. Selectors 0 "
        "and 3 share one, which is what romdata.py checks.",
    ),
    (
        "sis_pulsetab0",
        "uint16_t",
        16,
        "The slow pulse ramp for the slot whose index is zero: 16 words, "
        "a palindrome about a two-entry plateau at 0xFFFF.",
    ),
    (
        "sis_pulsetab1",
        "uint16_t",
        16,
        "The slow ramp for the other slot, the same shape in a different hue.",
    ),
    (
        "sis_pulsetab2",
        "uint16_t",
        16,
        "The fast ramp for index zero, byte for byte sis_pulsetab0.",
    ),
    (
        "sis_pulsetab3",
        "uint16_t",
        16,
        "The fast ramp for the other slot, byte for byte sis_pulsetab1.",
    ),
    (
        "sis_projcue",
        "uint8_t",
        14,
        "The cue ramp, as 14 bytes: two parity arms of seven that sum "
        "to 3 at every column. SHAPED IN src/romdata.h as a [2][7] with "
        "an assert against SIS_PROJCUE_LEN, the sis_oritab pattern, "
        "which is why there is no PORTED_ROMDATA row here.",
    ),
    (
        "sis_gridstep",
        "int16_t",
        18,
        "The step triples, as 18 words: two parity arms of three "
        "triples, each a sub-step, a cell step and an output step. "
        "COUNTED IN WORDS BECAUSE ROMDATA_WIDTH TAKES SCALARS ONLY, so "
        "the shape lives in src/romdata.h as a [2][3] of struct "
        "sis_gridstep with an assert against SIS_GRIDSTEP_LEN. That is "
        "the sis_oritab pattern, and the reason there is no "
        "PORTED_ROMDATA row for this cell.",
    ),
    (
        "sis_oribias",
        "int8_t",
        13,
        "A signed byte per rise, added to each descriptor's second word. "
        "COMPUTED as min(i - 6, 0) and checked against this address. "
        "PORTED, so nothing reads the cell in place: the ramp saturates "
        "at zero exactly where $1C014 clamps the rise, which is why 13 "
        "is the whole table rather than a prefix of something longer.",
    ),
    (
        "sis_rwindow",
        "uint16_t",
        119,
        "Screen offsets the height walker adds to the playfield base, "
        "one per ROW PAIR: $1CB3C indexes by the diagonal row's low "
        "byte with bit 0 cleared, so the word index is the row halved. "
        "PORTED as sis_pf_rowbase. The count is the cell length halved "
        "and the cell length is the GAP to sis_difftab, not a measured "
        "extent, so this says how much is transcribed and not where "
        "Atari's table ends. The reader bounds its index on the level's "
        "row count, which is the real limit.",
    ),
    (
        "sis_rbias",
        "int16_t",
        32,
        "The corner bias, indexed by six bits of a terrain word. SIGNED, "
        "because $1CBF4 negates it before adding. PORTED as "
        "sis_cornerbias, where $1000 keeps its meaning as the sentinel "
        "for no bias rather than a bias of $1000.",
    ),
    (
        "sis_ringoffs",
        "int8_t",
        16,
        "Eight signed x/y pairs, read a byte at a time by both "
        "particle routines. SIGNED BYTES, so no byte order arises "
        "and a host test reads the ported array with nothing staged.",
    ),
    (
        "sis_paltab",
        "uint16_t",
        32,
        "The 32 words $26B10 copies into the color RAM base.",
    ),
    (
        "sis_dsttab",
        "uint32_t",
        67,
        "67 pointers to the sprite cells the patch records fill.",
    ),
    (
        "sis_rectab",
        "uint32_t",
        20,
        "20 pointers to patch records, indexed by the popped byte.",
    ),
    (
        "sis_respawntab",
        "uint32_t",
        6,
        "Six per-level pointers to respawn-point lists. Its 24 bytes are SIX LONGS, which is the phrase that nearly admitted this row as 24 of something.",
    ),
    (
        "sis_awarddelta",
        "int16_t",
        17,
        "One word per award index, as $285C2's movea.l reads it.",
    ),
    (
        "sis_awardlong",
        "struct sis_frame *const",
        17,
        "Seventeen longs, one per award index, which sis_awardanim carries. THE DISAGREEMENT THIS NOTE USED TO RECORD IS SETTLED: it read seventeen words in sis_awarddelta against sixteen longs here and said neither row could say which was right. Registering the pair settled it, because the compiler then compared this count against sis_awardanim's bound and stopped the build. 17 is the extent, 16 was the index reach; see the cell.",
    ),
    (
        "sis_tilttab",
        "int16_t",
        5,
        "Five words descending, the slope magnitudes $1706C adds.",
    ),
    ("sis_solidmap", "uint16_t", 16, "The 16 words $19460 tests a map point against."),
    (
        "sis_classcue",
        "uint32_t",
        6,
        "The six cues $13966 indexes by record class. A LONG IS READ AND "
        "A BYTE IS USED: $13A74 reads the whole long and pushes it, and "
        "$158AC takes only the last byte of the pushed long, so the type "
        "is the ROM's read and not the cue's width.",
    ),
    (
        "sis_regioncue",
        "uint32_t",
        6,
        "The six cues $12896 indexes by region, read as longs for the "
        "same reason as sis_classcue.",
    ),
    (
        "sis_playercue",
        "uint32_t",
        2,
        "The two cues $1365C indexes by player, read as longs for the "
        "same reason as sis_classcue.",
    ),
    (
        "sis_rshift",
        "uint8_t",
        88,
        "The playfield column shifts $17828 halves to reach. A ROW HERE "
        "ONLY BECAUSE THE CELL HAD NONE: sis_pf_extract has carried these "
        "88 bytes all along, and with no row there was no _COUNT to size a "
        "PORTED_ROMDATA declaration with, so nothing tied array to cell "
        "and the image carried both.",
    ),
    (
        "sis_rescale_curve",
        "uint16_t",
        17,
        "The 17 words of the drag curve, which sis_drag carries. Same "
        "reason for the row as sis_rshift above: the cell had none, so "
        "the pair could not be registered.",
    ),
    (
        "sis_stepx",
        "int16_t",
        16,
        "Sixteen words, the x deltas $19976 indexes by facing byte.",
    ),
    (
        "sis_tileword",
        "uint16_t",
        32,
        "The word $1A668 emits for a single-word code, 32 of them, and "
        "unlike sis_tilerun below every one of them is reached: the "
        "index at $1A706 is five bits doubled, so it spans the table.",
    ),
    (
        "sis_tilerun",
        "uint16_t",
        5,
        "The word $1A668 fills a RUN with. Five words, of which the "
        "decoder's class guards reach only 1 to 4; see the cell.",
    ),
    (
        "sis_oritab",
        "int16_t",
        39,
        "The 39 words $1C014 reads for a slot's descriptor triplets. "
        "COMPUTED now, not transcribed: they are a sprite number ramp "
        "that tools/romdata.py checks against this address entry by "
        "entry. The count stays 39 because a cell is a byte extent; the "
        "SHAPE is src/romdata.h's [13][3], asserted back against this "
        "row's length the way sis_gridstep's is.",
    ),
    (
        "sis_rlink_op",
        "int8_t",
        30,
        "The opcode run, SIGNED because $1D0D4's `tst.b` with a `blt` "
        "reads the $FF terminators as -1. 22 live and eight to stop on.",
    ),
    (
        "sis_rlink_sel",
        "int8_t",
        44,
        "All eleven selector groups. int8_t with a count of 44 because "
        "a row claims a byte extent; the SHAPE is [11][4], declared in "
        "src/romdata.h and asserted there, which is the sis_oritab "
        "pattern. SIS_RLINK_SEL_GROUPS and _WIDTH stay hand-written "
        "for that reason: a row cannot carry two dimensions.",
    ),
    (
        "sis_rlink_word",
        "uint16_t",
        171,
        "The nine word rows, 19 words each. 171 is the word count and "
        "the SHAPE is [9][19] in src/romdata.h, the sis_oritab pattern "
        "again, so SIS_RLINK_WORD_ROWS and _COLS stay hand-written. "
        "tools/romdata.py checks the $26 stride from the other side.",
    ),
    (
        "sis_rlink_remap",
        "int8_t",
        13,
        "The 13-byte pen map, which compresses 0..12 onto 0..6. The "
        "count comes from $1D07E's `moveq #12` and not from the data: "
        "the byte above is $00 and would read as a valid entry.",
    ),
    (
        "sis_planes",
        "uint8_t",
        256,
        "Sixteen planes of collision geometry, 16 bytes each. uint8_t "
        "BECAUSE NO SCALAR IS SIXTEEN BYTES WIDE: a row claims a width "
        "this script knows, so this one claims the byte extent and the "
        "SHAPE is struct sis_plane, declared in src/heightfield.h and "
        "asserted back against this row's length the way sis_oritab's "
        "is. No PORTED_ROMDATA row for the same reason as the respawn "
        "lists: that table would emit `extern const uint8_t` beside a "
        "struct array. tools/romdata.py writes the definition and "
        "checks every list against the pointers below.",
    ),
    (
        "sis_planetab",
        "uint32_t",
        7,
        "Seven pointers to the plane records $1CD00 walks. CARRIED AS "
        "POINTERS INTO OUR OWN ARRAY, `const struct sis_plane *const` "
        "in src/heightfield.h, so the row type and the declaration "
        "differ here too and there is no PORTED_ROMDATA row. The "
        "generator checks that each long lands on a record boundary "
        "and that each list ends exactly where the next begins, which "
        "is what ties these seven to the sixteen records.",
    ),
    ("sis_level_dir", "uint32_t", 6, "THE LEVEL DIRECTORY: six longs, one per race."),
    (
        "sis_proxvel",
        "int8_t",
        8,
        "Eight bytes, named as such by the cell's own SHAPE line. SIGNED "
        "BECAUSE THE ROM SIGN-EXTENDS IT: $1BC88 reads each byte with "
        "`move.b` and follows it with ext.w and ext.l. Every value is "
        "positive, so the port read the same answers through a uint8_t "
        "sis_bump_push until the PORTED_ROMDATA row made the map emit a "
        "declaration beside that one and the two types had to agree.",
    ),
    # THE SIX RESPAWN LISTS, which romdata.py has carried since before the
    # map had a cell for any of them. No PORTED_ROMDATA row for any of the
    # six: that table emits `extern const <row type> <array>[...]`, and the
    # row type here is uint32_t while the array is struct sis_respawn_pt.
    # The declaration is src/romdata.h's instead, which is the sis_oritab
    # pattern and the same one sis_gridstep uses.
    (
        "sis_respawnpts1",
        "uint32_t",
        60,
        "Level 1's 59 respawn points and the $FF that ends them. "
        "uint32_t BECAUSE A ROW CLAIMS A WIDTH THIS SCRIPT KNOWS, and four "
        "bytes is the record: the SHAPE is struct sis_respawn_pt, declared "
        "in src/romdata.h and asserted back against this row's length, the "
        "way sis_oritab's is. tools/romdata.py writes the definition with "
        "its own count.",
    ),
    (
        "sis_respawnpts2",
        "uint32_t",
        80,
        "Level 2's 79 respawn points and the $FF that ends them. "
        "uint32_t BECAUSE A ROW CLAIMS A WIDTH THIS SCRIPT KNOWS, and four "
        "bytes is the record: the SHAPE is struct sis_respawn_pt, declared "
        "in src/romdata.h and asserted back against this row's length, the "
        "way sis_oritab's is. tools/romdata.py writes the definition with "
        "its own count.",
    ),
    (
        "sis_respawnpts3",
        "uint32_t",
        88,
        "Level 3's 87 respawn points and the $FF that ends them. "
        "uint32_t BECAUSE A ROW CLAIMS A WIDTH THIS SCRIPT KNOWS, and four "
        "bytes is the record: the SHAPE is struct sis_respawn_pt, declared "
        "in src/romdata.h and asserted back against this row's length, the "
        "way sis_oritab's is. tools/romdata.py writes the definition with "
        "its own count.",
    ),
    (
        "sis_respawnpts4",
        "uint32_t",
        160,
        "Level 4's 159 respawn points and the $FF that ends them. "
        "uint32_t BECAUSE A ROW CLAIMS A WIDTH THIS SCRIPT KNOWS, and four "
        "bytes is the record: the SHAPE is struct sis_respawn_pt, declared "
        "in src/romdata.h and asserted back against this row's length, the "
        "way sis_oritab's is. tools/romdata.py writes the definition with "
        "its own count.",
    ),
    (
        "sis_respawnpts5",
        "uint32_t",
        105,
        "Level 5's 104 respawn points and the $FF that ends them. "
        "uint32_t BECAUSE A ROW CLAIMS A WIDTH THIS SCRIPT KNOWS, and four "
        "bytes is the record: the SHAPE is struct sis_respawn_pt, declared "
        "in src/romdata.h and asserted back against this row's length, the "
        "way sis_oritab's is. tools/romdata.py writes the definition with "
        "its own count.",
    ),
    (
        "sis_respawnpts6",
        "uint32_t",
        145,
        "Level 6's 144 respawn points and the $FF that ends them. "
        "uint32_t BECAUSE A ROW CLAIMS A WIDTH THIS SCRIPT KNOWS, and four "
        "bytes is the record: the SHAPE is struct sis_respawn_pt, declared "
        "in src/romdata.h and asserted back against this row's length, the "
        "way sis_oritab's is. tools/romdata.py writes the definition with "
        "its own count.",
    ),
    ("sis_spawnrgn0", "uint8_t", 3, "One region per byte and the $FF."),
    ("sis_spawnrgn1", "uint8_t", 9, "One region per byte and the $FF."),
    ("sis_spawnrgn2", "uint8_t", 9, "One region per byte and the $FF."),
    ("sis_spawnrgn3", "uint8_t", 13, "One region per byte and the $FF."),
    ("sis_spawnrgn4", "uint8_t", 7, "One region per byte and the $FF."),
    ("sis_spawnrgn5", "uint8_t", 14, "One region per byte and the $FF."),
    ("sis_spawnrgn2b", "uint8_t", 9, "One region per byte and the $FF."),
    ("sis_spawnrgn3b", "uint8_t", 14, "One region per byte and the $FF."),
    (
        "sis_driveframes2",
        "struct sis_frame",
        4,
        "4 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_driveframes3",
        "struct sis_frame",
        4,
        "4 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_2137a",
        "struct sis_frame",
        49,
        "49 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_215d2",
        "struct sis_frame",
        2,
        "2 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini8frames",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini8frames_right",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini8frames_down",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini8frames_left",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini8frames_up",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini8frames_anim",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_21a6a",
        "struct sis_frame",
        52,
        "52 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini9frames_right",
        "struct sis_frame",
        9,
        "9 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini9frames_left",
        "struct sis_frame",
        7,
        "7 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini9frames_down",
        "struct sis_frame",
        7,
        "7 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini9frames_up",
        "struct sis_frame",
        7,
        "7 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_mini9frames_anim",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_21fb6",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_2200a",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_22046",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_2209a",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_22106",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_22136",
        "struct sis_frame",
        20,
        "20 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_anim_212fe",
        "struct sis_frame *const",
        5,
        "4 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [5], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_21fc2",
        "struct sis_frame *const",
        9,
        "8 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [9], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_21fe6",
        "struct sis_frame *const",
        9,
        "8 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [9], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_22052",
        "struct sis_frame *const",
        9,
        "8 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [9], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_22076",
        "struct sis_frame *const",
        9,
        "8 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [9], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_2222e",
        "struct sis_frame *const",
        14,
        "13 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [14], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_22266",
        "struct sis_frame *const",
        5,
        "4 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [5], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_22346",
        "struct sis_frame *const",
        16,
        "15 frame pointers and the $FFFFFFFF terminator. The C "
        "type is const struct sis_frame *const [16], with the last "
        "entry the terminator rather than a frame.",
    ),
    (
        "sis_anim_22016",
        "struct sis_frame *const",
        3,
        "2 frame pointers and the $FFFFFFFF terminator, the last entry being the terminator rather than a frame.",
    ),
    (
        "sis_anim_220a6",
        "struct sis_frame *const",
        3,
        "2 frame pointers and the $FFFFFFFF terminator, the last entry being the terminator rather than a frame.",
    ),
    (
        "sis_anim_2227a",
        "struct sis_frame *const",
        24,
        "23 frame pointers and the $FFFFFFFF terminator, the last entry being the terminator rather than a frame.",
    ),
    (
        "sis_animempty",
        "struct sis_frame *const",
        1,
        "THE EMPTY LIST: the terminator and nothing else, which is what a script loads to show no frames at all.",
    ),
    (
        "sis_frames_212ce",
        "struct sis_frame",
        4,
        "4 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_21f92",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_22022",
        "struct sis_frame",
        3,
        "3 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_220b2",
        "struct sis_frame",
        5,
        "5 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_220fa",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_2212a",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_222da",
        "struct sis_frame",
        9,
        "9 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_22386",
        "struct sis_frame",
        17,
        "17 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_21082",
        "struct sis_frame",
        6,
        "6 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_21126",
        "struct sis_frame",
        4,
        "4 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_frames_21eda",
        "struct sis_frame",
        1,
        "1 animation frames. uint8_t BECAUSE TWELVE IS NOT A SCALAR "
        "WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_frame, in src/mobrec.h, which asserts the $0C itself.",
    ),
    (
        "sis_anim_210ca",
        "struct sis_frame *const",
        21,
        "20 frame pointers and the terminator, which is what $26070 tests.",
    ),
    (
        "sis_anim_2111e",
        "struct sis_frame *const",
        2,
        "1 frame pointer and the terminator, which is what $26070 tests.",
    ),
    (
        "sis_drawreq_16658",
        "uint8_t *const",
        13,
        "6 pairs and the terminator.",
    ),
    (
        "sis_drawreq_1668c",
        "uint8_t *const",
        13,
        "6 pairs and the terminator.",
    ),
    (
        "sis_drawreq_21156",
        "uint8_t *const",
        15,
        "7 pairs and the terminator.",
    ),
    (
        "sis_drawreq_21192",
        "uint8_t *const",
        15,
        "7 pairs and the terminator, as sis_drawreq_21156. Longs and "
        "not struct sis_drawreq because the terminator is not a row: "
        "15 is 7 eights and a four, so a row-wide ctype cannot divide "
        "the cell and the width check would reject it.",
    ),
    (
        "sis_acidframes",
        "struct sis_frame",
        35,
        "35 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_birdframes",
        "struct sis_frame",
        10,
        "10 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_driveframes",
        "struct sis_frame",
        4,
        "4 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_enemyframes",
        "struct sis_frame",
        4,
        "4 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_frame_21f36",
        "struct sis_frame",
        1,
        "1 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_frame_220ee",
        "struct sis_frame",
        1,
        "1 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_frame_squash",
        "struct sis_frame",
        1,
        "1 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_frame_stretch",
        "struct sis_frame",
        1,
        "1 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_anim_21ef2",
        "struct sis_frame *const",
        3,
        "Two frames and the terminator. NOTHING IN THE PROGRAM NAMES "
        "THIS LIST: it is the only long that names the frame at "
        "$21EDA, and that frame is the only one naming the group at "
        "$29B74, so all three are data Atari shipped and no code "
        "reaches. rom3.ld KEEPs it, which is what holds the other two "
        "in as well.",
    ),
    (
        "sis_mini_anim8",
        "struct sis_frame *const",
        2,
        "THE MODE 8 SQUASH SCRIPT: one frame and the terminator, over "
        "the frame at $21A56. Carrying it is what reaches that frame "
        "and the group it names at $29B9A; neither is reached any "
        "other way.",
    ),
    (
        "sis_mini7frames",
        "struct sis_frame",
        4,
        "4 frames; the cell is exactly twelve times that, no slack.",
    ),
    (
        "sis_anim_caught",
        "struct sis_frame *const",
        3,
        "2 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_anim_long",
        "struct sis_frame *const",
        7,
        "6 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_anim_short",
        "struct sis_frame *const",
        3,
        "2 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_anim_break",
        "struct sis_frame *const",
        33,
        "32 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_anim_mode9",
        "struct sis_frame *const",
        8,
        "7 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_anim_aux",
        "struct sis_frame *const",
        45,
        "44 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_enemy_seq",
        "struct sis_frame *const",
        14,
        "13 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_anim_mode8",
        "struct sis_frame *const",
        55,
        "54 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face8_still",
        "struct sis_frame *const",
        2,
        "1 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face8_right",
        "struct sis_frame *const",
        5,
        "4 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face8_down",
        "struct sis_frame *const",
        5,
        "4 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face8_left",
        "struct sis_frame *const",
        9,
        "8 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face8_up",
        "struct sis_frame *const",
        9,
        "8 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face9_right",
        "struct sis_frame *const",
        9,
        "8 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face9_left",
        "struct sis_frame *const",
        9,
        "8 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face9_down",
        "struct sis_frame *const",
        9,
        "8 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face9_up",
        "struct sis_frame *const",
        9,
        "8 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_anim9",
        "struct sis_frame *const",
        2,
        "1 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face9_still",
        "struct sis_frame *const",
        12,
        "11 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_face7",
        "struct sis_frame *const",
        2,
        "1 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_squash_anim7",
        "struct sis_frame *const",
        4,
        "3 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mini_anim7",
        "struct sis_frame *const",
        2,
        "1 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_birdanim",
        "struct sis_frame *const",
        3,
        "2 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_birdflap",
        "struct sis_frame *const",
        3,
        "2 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_birdburst",
        "struct sis_frame *const",
        25,
        "24 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_bird_catch_anim",
        "struct sis_frame *const",
        5,
        "4 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_driveanim1",
        "struct sis_frame *const",
        16,
        "15 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_driveanim2",
        "struct sis_frame *const",
        5,
        "4 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_driveanim3",
        "struct sis_frame *const",
        7,
        "6 frames and the terminator. A FRAME LIST and not "
        "a run of longs: every entry lands in a frame cell, which is "
        "what romdata.py checks before it writes the name.",
    ),
    (
        "sis_mobparts_29014",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29014 + 1`.",
    ),
    (
        "sis_mobparts_2901a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2901a + 1`.",
    ),
    (
        "sis_mobparts_29022",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29022 + 1`.",
    ),
    (
        "sis_mobparts_29036",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29036 + 1`.",
    ),
    (
        "sis_mobparts_2904a",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2904a + 1`.",
    ),
    (
        "sis_mobparts_2905e",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2905e + 1`.",
    ),
    (
        "sis_mobparts_29072",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29072 + 1`.",
    ),
    (
        "sis_mobparts_29086",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29086 + 1`.",
    ),
    (
        "sis_mobparts_2909a",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2909a + 1`.",
    ),
    (
        "sis_mobparts_290ae",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_290ae + 1`.",
    ),
    (
        "sis_mobparts_290ba",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_290ba + 1`.",
    ),
    (
        "sis_mobparts_290ce",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_290ce + 1`.",
    ),
    (
        "sis_mobparts_290e2",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_290e2 + 1`.",
    ),
    (
        "sis_mobparts_290ea",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_290ea + 1`.",
    ),
    (
        "sis_mobparts_290f2",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_290f2 + 1`.",
    ),
    (
        "sis_mobparts_290fa",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_290fa + 1`.",
    ),
    (
        "sis_mobparts_29102",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29102 + 1`.",
    ),
    (
        "sis_mobparts_29112",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29112 + 1`.",
    ),
    (
        "sis_mobparts_29122",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29122 + 1`.",
    ),
    (
        "sis_mobparts_29132",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29132 + 1`.",
    ),
    (
        "sis_mobparts_29142",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29142 + 1`.",
    ),
    (
        "sis_mobparts_2914c",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2914c + 1`.",
    ),
    (
        "sis_mobparts_29156",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29156 + 1`.",
    ),
    (
        "sis_mobparts_2915e",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2915e + 1`.",
    ),
    (
        "sis_mobparts_2916e",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2916e + 1`.",
    ),
    (
        "sis_mobparts_29178",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29178 + 1`.",
    ),
    (
        "sis_mobparts_29188",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29188 + 1`.",
    ),
    (
        "sis_mobparts_29192",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29192 + 1`.",
    ),
    (
        "sis_mobparts_291a2",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291a2 + 1`.",
    ),
    (
        "sis_mobparts_291aa",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291aa + 1`.",
    ),
    (
        "sis_mobparts_291b2",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291b2 + 1`.",
    ),
    (
        "sis_mobparts_291b8",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291b8 + 1`.",
    ),
    (
        "sis_mobparts_291c0",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291c0 + 1`.",
    ),
    (
        "sis_mobparts_291cc",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291cc + 1`.",
    ),
    (
        "sis_mobparts_291d4",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291d4 + 1`.",
    ),
    (
        "sis_mobparts_291e0",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291e0 + 1`.",
    ),
    (
        "sis_mobparts_291f8",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_291f8 + 1`.",
    ),
    (
        "sis_mobparts_29210",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29210 + 1`.",
    ),
    (
        "sis_mobparts_29228",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29228 + 1`.",
    ),
    (
        "sis_mobparts_2923c",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2923c + 1`.",
    ),
    (
        "sis_mobparts_2924c",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2924c + 1`.",
    ),
    (
        "sis_mobparts_29264",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29264 + 1`.",
    ),
    (
        "sis_mobparts_29278",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29278 + 1`.",
    ),
    (
        "sis_mobparts_2928c",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2928c + 1`.",
    ),
    (
        "sis_mobparts_292a0",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_292a0 + 1`.",
    ),
    (
        "sis_mobparts_292b4",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_292b4 + 1`.",
    ),
    (
        "sis_mobparts_292c8",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_292c8 + 1`.",
    ),
    (
        "sis_mobparts_292d8",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_292d8 + 1`.",
    ),
    (
        "sis_mobparts_292e8",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_292e8 + 1`.",
    ),
    (
        "sis_mobparts_292f8",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_292f8 + 1`.",
    ),
    (
        "sis_mobparts_29304",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29304 + 1`.",
    ),
    (
        "sis_mobparts_2930c",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2930c + 1`.",
    ),
    (
        "sis_mobparts_29318",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29318 + 1`.",
    ),
    (
        "sis_mobparts_29324",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29324 + 1`.",
    ),
    (
        "sis_mobparts_29348",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29348 + 1`.",
    ),
    (
        "sis_mobparts_2936c",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2936c + 1`.",
    ),
    (
        "sis_mobparts_29390",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29390 + 1`.",
    ),
    (
        "sis_mobparts_293b4",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_293b4 + 1`.",
    ),
    (
        "sis_mobparts_293c8",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_293c8 + 1`.",
    ),
    (
        "sis_mobparts_293dc",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_293dc + 1`.",
    ),
    (
        "sis_mobparts_293f0",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_293f0 + 1`.",
    ),
    (
        "sis_mobparts_29404",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29404 + 1`.",
    ),
    (
        "sis_mobparts_29418",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29418 + 1`.",
    ),
    (
        "sis_mobparts_2942c",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2942c + 1`.",
    ),
    (
        "sis_mobparts_29432",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29432 + 1`.",
    ),
    (
        "sis_mobparts_29438",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29438 + 1`.",
    ),
    (
        "sis_mobparts_2943e",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2943e + 1`.",
    ),
    (
        "sis_mobparts_29444",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29444 + 1`.",
    ),
    (
        "sis_mobparts_29468",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29468 + 1`.",
    ),
    (
        "sis_mobparts_29490",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29490 + 1`.",
    ),
    (
        "sis_mobparts_294b8",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_294b8 + 1`.",
    ),
    (
        "sis_mobparts_294e0",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_294e0 + 1`.",
    ),
    (
        "sis_mobparts_29508",
        "uint8_t",
        44,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29508 + 1`.",
    ),
    (
        "sis_mobparts_29534",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29534 + 1`.",
    ),
    (
        "sis_mobparts_2955c",
        "uint8_t",
        44,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2955c + 1`.",
    ),
    (
        "sis_mobparts_29588",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29588 + 1`.",
    ),
    (
        "sis_mobparts_295b0",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_295b0 + 1`.",
    ),
    (
        "sis_mobparts_295d4",
        "uint8_t",
        32,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_295d4 + 1`.",
    ),
    (
        "sis_mobparts_295f4",
        "uint8_t",
        28,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_295f4 + 1`.",
    ),
    (
        "sis_mobparts_29610",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29610 + 1`.",
    ),
    (
        "sis_mobparts_29628",
        "uint8_t",
        44,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29628 + 1`.",
    ),
    (
        "sis_mobparts_29654",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29654 + 1`.",
    ),
    (
        "sis_mobparts_2967c",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2967c + 1`.",
    ),
    (
        "sis_mobparts_296a0",
        "uint8_t",
        32,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_296a0 + 1`.",
    ),
    (
        "sis_mobparts_296c0",
        "uint8_t",
        28,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_296c0 + 1`.",
    ),
    (
        "sis_mobparts_296dc",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_296dc + 1`.",
    ),
    (
        "sis_mobparts_296f4",
        "uint8_t",
        44,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_296f4 + 1`.",
    ),
    (
        "sis_mobparts_29720",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29720 + 1`.",
    ),
    (
        "sis_mobparts_29748",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29748 + 1`.",
    ),
    (
        "sis_mobparts_2976c",
        "uint8_t",
        32,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2976c + 1`.",
    ),
    (
        "sis_mobparts_2978c",
        "uint8_t",
        28,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2978c + 1`.",
    ),
    (
        "sis_mobparts_297a8",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_297a8 + 1`.",
    ),
    (
        "sis_mobparts_297c0",
        "uint8_t",
        44,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_297c0 + 1`.",
    ),
    (
        "sis_mobparts_297ec",
        "uint8_t",
        40,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_297ec + 1`.",
    ),
    (
        "sis_mobparts_29814",
        "uint8_t",
        36,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29814 + 1`.",
    ),
    (
        "sis_mobparts_29838",
        "uint8_t",
        32,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29838 + 1`.",
    ),
    (
        "sis_mobparts_29858",
        "uint8_t",
        28,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29858 + 1`.",
    ),
    (
        "sis_mobparts_29874",
        "uint8_t",
        24,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29874 + 1`.",
    ),
    (
        "sis_mobparts_2988c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2988c + 1`.",
    ),
    (
        "sis_mobparts_29894",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29894 + 1`.",
    ),
    (
        "sis_mobparts_2989c",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2989c + 1`.",
    ),
    (
        "sis_mobparts_298ac",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_298ac + 1`.",
    ),
    (
        "sis_mobparts_298bc",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_298bc + 1`.",
    ),
    (
        "sis_mobparts_298d0",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_298d0 + 1`.",
    ),
    (
        "sis_mobparts_298e4",
        "uint8_t",
        20,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_298e4 + 1`.",
    ),
    (
        "sis_mobparts_298f8",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_298f8 + 1`.",
    ),
    (
        "sis_mobparts_29908",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29908 + 1`.",
    ),
    (
        "sis_mobparts_29910",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29910 + 1`.",
    ),
    (
        "sis_mobparts_2991c",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2991c + 1`.",
    ),
    (
        "sis_mobparts_2992c",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2992c + 1`.",
    ),
    (
        "sis_mobparts_2993c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2993c + 1`.",
    ),
    (
        "sis_mobparts_29944",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29944 + 1`.",
    ),
    (
        "sis_mobparts_2994c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2994c + 1`.",
    ),
    (
        "sis_mobparts_29954",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29954 + 1`.",
    ),
    (
        "sis_mobparts_29964",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29964 + 1`.",
    ),
    (
        "sis_mobparts_29974",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29974 + 1`.",
    ),
    (
        "sis_mobparts_2997c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2997c + 1`.",
    ),
    (
        "sis_mobparts_29984",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29984 + 1`.",
    ),
    (
        "sis_mobparts_2998c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2998c + 1`.",
    ),
    (
        "sis_mobparts_29994",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29994 + 1`.",
    ),
    (
        "sis_mobparts_2999c",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_2999c + 1`.",
    ),
    (
        "sis_mobparts_299ac",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299ac + 1`.",
    ),
    (
        "sis_mobparts_299bc",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299bc + 1`.",
    ),
    (
        "sis_mobparts_299c4",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299c4 + 1`.",
    ),
    (
        "sis_mobparts_299cc",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299cc + 1`.",
    ),
    (
        "sis_mobparts_299d4",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299d4 + 1`.",
    ),
    (
        "sis_mobparts_299dc",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299dc + 1`.",
    ),
    (
        "sis_mobparts_299e4",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299e4 + 1`.",
    ),
    (
        "sis_mobparts_299ec",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299ec + 1`.",
    ),
    (
        "sis_mobparts_299f4",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299f4 + 1`.",
    ),
    (
        "sis_mobparts_299fc",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_299fc + 1`.",
    ),
    (
        "sis_mobparts_29a0c",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a0c + 1`.",
    ),
    (
        "sis_mobparts_29a16",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a16 + 1`.",
    ),
    (
        "sis_mobparts_29a20",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a20 + 1`.",
    ),
    (
        "sis_mobparts_29a2a",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a2a + 1`.",
    ),
    (
        "sis_mobparts_29a34",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a34 + 1`.",
    ),
    (
        "sis_mobparts_29a44",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a44 + 1`.",
    ),
    (
        "sis_mobparts_29a4c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a4c + 1`.",
    ),
    (
        "sis_mobparts_29a54",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a54 + 1`.",
    ),
    (
        "sis_mobparts_29a5c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a5c + 1`.",
    ),
    (
        "sis_mobparts_29a64",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a64 + 1`.",
    ),
    (
        "sis_mobparts_29a6c",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a6c + 1`.",
    ),
    (
        "sis_mobparts_29a74",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a74 + 1`.",
    ),
    (
        "sis_mobparts_29a7e",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a7e + 1`.",
    ),
    (
        "sis_mobparts_29a88",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a88 + 1`.",
    ),
    (
        "sis_mobparts_29a92",
        "uint8_t",
        16,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29a92 + 1`.",
    ),
    (
        "sis_mobparts_29aa2",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29aa2 + 1`.",
    ),
    (
        "sis_mobparts_29aac",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29aac + 1`.",
    ),
    (
        "sis_mobparts_29ab6",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29ab6 + 1`.",
    ),
    (
        "sis_mobparts_29ac0",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29ac0 + 1`.",
    ),
    (
        "sis_mobparts_29aca",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29aca + 1`.",
    ),
    (
        "sis_mobparts_29ad4",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29ad4 + 1`.",
    ),
    (
        "sis_mobparts_29ade",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29ade + 1`.",
    ),
    (
        "sis_mobparts_29ae8",
        "uint8_t",
        10,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29ae8 + 1`.",
    ),
    (
        "sis_mobparts_29af2",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29af2 + 1`.",
    ),
    (
        "sis_mobparts_29af8",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29af8 + 1`.",
    ),
    (
        "sis_mobparts_29afe",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29afe + 1`.",
    ),
    (
        "sis_mobparts_29b06",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b06 + 1`.",
    ),
    (
        "sis_mobparts_29b0e",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b0e + 1`.",
    ),
    (
        "sis_mobparts_29b14",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b14 + 1`.",
    ),
    (
        "sis_mobparts_29b1a",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b1a + 1`.",
    ),
    (
        "sis_mobparts_29b20",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b20 + 1`.",
    ),
    (
        "sis_mobparts_29b26",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b26 + 1`.",
    ),
    (
        "sis_mobparts_29b2c",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b2c + 1`.",
    ),
    (
        "sis_mobparts_29b32",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b32 + 1`.",
    ),
    (
        "sis_mobparts_29b38",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b38 + 1`.",
    ),
    (
        "sis_mobparts_29b3e",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b3e + 1`.",
    ),
    (
        "sis_mobparts_29b44",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b44 + 1`.",
    ),
    (
        "sis_mobparts_29b4a",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b4a + 1`.",
    ),
    (
        "sis_mobparts_29b50",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b50 + 1`.",
    ),
    (
        "sis_mobparts_29b56",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b56 + 1`.",
    ),
    (
        "sis_mobparts_29b5c",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b5c + 1`.",
    ),
    (
        "sis_mobparts_29b62",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b62 + 1`.",
    ),
    (
        "sis_mobparts_29b68",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b68 + 1`.",
    ),
    (
        "sis_mobparts_29b6e",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b6e + 1`.",
    ),
    (
        "sis_mobparts_29b74",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b74 + 1`.",
    ),
    (
        "sis_mobparts_29b7a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b7a + 1`.",
    ),
    (
        "sis_mobparts_29b82",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b82 + 1`.",
    ),
    (
        "sis_mobparts_29b88",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b88 + 1`.",
    ),
    (
        "sis_mobparts_29b8e",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b8e + 1`.",
    ),
    (
        "sis_mobparts_29b94",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b94 + 1`.",
    ),
    (
        "sis_mobparts_29b9a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29b9a + 1`.",
    ),
    (
        "sis_mobparts_29ba2",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29ba2 + 1`.",
    ),
    (
        "sis_mobparts_29baa",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29baa + 1`.",
    ),
    (
        "sis_mobparts_29bb0",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bb0 + 1`.",
    ),
    (
        "sis_mobparts_29bb6",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bb6 + 1`.",
    ),
    (
        "sis_mobparts_29bbc",
        "uint8_t",
        6,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bbc + 1`.",
    ),
    (
        "sis_mobparts_29bc2",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bc2 + 1`.",
    ),
    (
        "sis_mobparts_29bca",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bca + 1`.",
    ),
    (
        "sis_mobparts_29bd2",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bd2 + 1`.",
    ),
    (
        "sis_mobparts_29bde",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bde + 1`.",
    ),
    (
        "sis_mobparts_29bea",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bea + 1`.",
    ),
    (
        "sis_mobparts_29bf2",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bf2 + 1`.",
    ),
    (
        "sis_mobparts_29bfa",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29bfa + 1`.",
    ),
    (
        "sis_mobparts_29c02",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c02 + 1`.",
    ),
    (
        "sis_mobparts_29c0a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c0a + 1`.",
    ),
    (
        "sis_mobparts_29c12",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c12 + 1`.",
    ),
    (
        "sis_mobparts_29c1a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c1a + 1`.",
    ),
    (
        "sis_mobparts_29c22",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c22 + 1`.",
    ),
    (
        "sis_mobparts_29c2a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c2a + 1`.",
    ),
    (
        "sis_mobparts_29c32",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c32 + 1`.",
    ),
    (
        "sis_mobparts_29c3a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c3a + 1`.",
    ),
    (
        "sis_mobparts_29c42",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c42 + 1`.",
    ),
    (
        "sis_mobparts_29c4a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c4a + 1`.",
    ),
    (
        "sis_mobparts_29c52",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c52 + 1`.",
    ),
    (
        "sis_mobparts_29c5a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c5a + 1`.",
    ),
    (
        "sis_mobparts_29c62",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c62 + 1`.",
    ),
    (
        "sis_mobparts_29c6a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c6a + 1`.",
    ),
    (
        "sis_mobparts_29c72",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c72 + 1`.",
    ),
    (
        "sis_mobparts_29c7a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c7a + 1`.",
    ),
    (
        "sis_mobparts_29c82",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c82 + 1`.",
    ),
    (
        "sis_mobparts_29c8e",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c8e + 1`.",
    ),
    (
        "sis_mobparts_29c9a",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29c9a + 1`.",
    ),
    (
        "sis_mobparts_29ca2",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29ca2 + 1`.",
    ),
    (
        "sis_mobparts_29caa",
        "uint8_t",
        12,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29caa + 1`.",
    ),
    (
        "sis_mobparts_29cb6",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29cb6 + 1`.",
    ),
    (
        "sis_mobparts_29cbe",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29cbe + 1`.",
    ),
    (
        "sis_mobparts_29cc6",
        "uint8_t",
        8,
        "A sprite group. ITS LENGTH IS THE COUNT BYTE, not the map's "
        "guess: check_animparts walks the region group by group and "
        "lands exactly on its end, which is what says the reading is "
        "right. Aligned to two where it is defined, so a frame can "
        "spell the horizontal flip as `sis_mobparts_29cc6 + 1`.",
    ),
    (
        "sis_drawreq_24e2a",
        "uint8_t *const",
        9,
        "4 pairs and the terminator.",
    ),
    (
        "sis_strip_166c0",
        "uint8_t",
        122,
        "A width byte, a span byte and sixty tile words.",
    ),
    (
        "sis_strip_1673a",
        "uint8_t",
        122,
        "A width byte, a span byte and sixty tile words.",
    ),
    (
        "sis_strip_167b4",
        "uint8_t",
        122,
        "A width byte, a span byte and sixty tile words.",
    ),
    (
        "sis_strip_1682e",
        "uint8_t",
        122,
        "A width byte, a span byte and sixty tile words.",
    ),
    (
        "sis_strip_168a8",
        "uint8_t",
        122,
        "A width byte, a span byte and sixty tile words.",
    ),
    (
        "sis_strip_16922",
        "uint8_t",
        122,
        "A width byte, a span byte and sixty tile words.",
    ),
    (
        "sis_tail_1699c",
        "uint8_t",
        22,
        "An index word, a count word of 9, and 9 words.",
    ),
    (
        "sis_tail_169b2",
        "uint8_t",
        22,
        "An index word, a count word of 9, and 9 words.",
    ),
    (
        "sis_tail_169c8",
        "uint8_t",
        22,
        "An index word, a count word of 9, and 9 words.",
    ),
    (
        "sis_tail_169de",
        "uint8_t",
        22,
        "An index word, a count word of 9, and 9 words.",
    ),
    (
        "sis_tail_169f4",
        "uint8_t",
        22,
        "An index word, a count word of 9, and 9 words.",
    ),
    (
        "sis_tail_16a0a",
        "uint8_t",
        22,
        "An index word, a count word of 9, and 9 words.",
    ),
    (
        "sis_tail_1b908",
        "uint8_t",
        28,
        "An index word, a count word of 12, and 12 words.",
    ),
    (
        "sis_tail_1b924",
        "uint8_t",
        28,
        "An index word, a count word of 12, and 12 words.",
    ),
    (
        "sis_tail_1b940",
        "uint8_t",
        28,
        "An index word, a count word of 12, and 12 words.",
    ),
    (
        "sis_tail_1b95c",
        "uint8_t",
        28,
        "An index word, a count word of 12, and 12 words.",
    ),
    (
        "sis_tail_1b978",
        "uint8_t",
        28,
        "An index word, a count word of 12, and 12 words.",
    ),
    (
        "sis_tail_1b994",
        "uint8_t",
        28,
        "An index word, a count word of 12, and 12 words.",
    ),
    (
        "sis_tail_1b9b0",
        "uint8_t",
        28,
        "An index word, a count word of 12, and 12 words.",
    ),
    (
        "sis_tail_24e4e",
        "uint8_t",
        228,
        "An index word, a count word of 112, and 112 words.",
    ),
    (
        "sis_tail_24f32",
        "uint8_t",
        228,
        "An index word, a count word of 112, and 112 words.",
    ),
    (
        "sis_tail_25016",
        "uint8_t",
        228,
        "An index word, a count word of 112, and 112 words.",
    ),
    (
        "sis_tail_250fa",
        "uint8_t",
        228,
        "An index word, a count word of 112, and 112 words.",
    ),
    (
        "sis_acidspawn",
        "uint32_t",
        6,
        "One per level: the acid spawn list $17346 walks. The C type is "
        "const struct sis_spawn_entry *const [6].",
    ),
    (
        "sis_acidlist0",
        "uint8_t",
        8,
        "Level 1 has no acid pools, so its list is the terminator alone. "
        "uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the SHAPE is "
        "struct sis_spawn_entry, in src/scriptdata.h.",
    ),
    (
        "sis_acidlist1",
        "uint8_t",
        8,
        "Level 2 has no acid pools, so its list is the terminator alone. "
        "uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the SHAPE is "
        "struct sis_spawn_entry, in src/scriptdata.h.",
    ),
    (
        "sis_acidlist2",
        "uint8_t",
        64,
        "Level 3's seven entries and the terminator, all taking the "
        "random arm. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the "
        "SHAPE is struct sis_spawn_entry, in src/scriptdata.h.",
    ),
    (
        "sis_acidlist3",
        "uint8_t",
        8,
        "Level 4 has no acid pools, so its list is the terminator alone. "
        "uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the SHAPE is "
        "struct sis_spawn_entry, in src/scriptdata.h.",
    ),
    (
        "sis_acidlist4",
        "uint8_t",
        8,
        "Level 5 has no acid pools, so its list is the terminator alone. "
        "uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the SHAPE is "
        "struct sis_spawn_entry, in src/scriptdata.h.",
    ),
    (
        "sis_acidlist5",
        "uint8_t",
        40,
        "Level 6's four entries and the terminator, the only four in the "
        "cartridge that name a route of their own. uint8_t BECAUSE A ROW "
        "CLAIMS A SCALAR WIDTH; the SHAPE is struct sis_spawn_entry, in "
        "src/scriptdata.h.",
    ),
    (
        "sis_acidpath0",
        "uint8_t",
        36,
        "One of the four routes a level 6 entry names, 8 live stops and "
        "the -1 stop. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the "
        "SHAPE is struct sis_acid_node, in src/mobrec.h.",
    ),
    (
        "sis_acidpath1",
        "uint8_t",
        36,
        "One of the four routes a level 6 entry names, 8 live stops and "
        "the -1 stop. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the "
        "SHAPE is struct sis_acid_node, in src/mobrec.h.",
    ),
    (
        "sis_acidpath2",
        "uint8_t",
        36,
        "One of the four routes a level 6 entry names, 8 live stops and "
        "the -1 stop. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the "
        "SHAPE is struct sis_acid_node, in src/mobrec.h.",
    ),
    (
        "sis_acidpath3",
        "uint8_t",
        36,
        "One of the four routes a level 6 entry names, 8 live stops and "
        "the -1 stop. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; the "
        "SHAPE is struct sis_acid_node, in src/mobrec.h.",
    ),
    (
        "sis_acidsolo",
        "uint32_t",
        2,
        "One chain per sis_rand(2) outcome for region $05. The C type "
        "is const struct sis_acid_node *const [2].",
    ),
    (
        "sis_acidgroup",
        "uint32_t",
        12,
        "Two sets of six chains, one set per sis_rand(2) outcome for "
        "any region but $05. The C type is "
        "const struct sis_acid_node *const [2][6], and the reader picks "
        "an arm by a ternary between two constant addresses rather than "
        "indexing: a computed row costs a multiply the ROM's select "
        "does not pay.",
    ),
    (
        "sis_acidchain0",
        "uint8_t",
        20,
        "One acid pool's route, 4 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain1",
        "uint8_t",
        16,
        "One acid pool's route, 3 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain2",
        "uint8_t",
        76,
        "One acid pool's route, 18 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain3",
        "uint8_t",
        76,
        "One acid pool's route, 18 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain4",
        "uint8_t",
        76,
        "One acid pool's route, 18 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain5",
        "uint8_t",
        76,
        "One acid pool's route, 18 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain6",
        "uint8_t",
        76,
        "One acid pool's route, 18 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain7",
        "uint8_t",
        76,
        "One acid pool's route, 18 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain8",
        "uint8_t",
        36,
        "One acid pool's route, 8 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain9",
        "uint8_t",
        36,
        "One acid pool's route, 8 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain10",
        "uint8_t",
        36,
        "One acid pool's route, 8 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain11",
        "uint8_t",
        36,
        "One acid pool's route, 8 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain12",
        "uint8_t",
        36,
        "One acid pool's route, 8 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_acidchain13",
        "uint8_t",
        36,
        "One acid pool's route, 8 live stops and the -1 stop "
        "that ends them. uint8_t BECAUSE A ROW CLAIMS A SCALAR WIDTH; "
        "the SHAPE is struct sis_acid_node, in src/mobrec.h, which the "
        "extern spells with sizeof rather than a literal 4.",
    ),
    (
        "sis_marbpath0",
        "uint8_t",
        84,
        "One of the four node graphs, 13 live nodes and the "
        "four-way -1 node that ends them. uint8_t BECAUSE SIX IS NOT A "
        "SCALAR WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_spawn_node, in src/mobrec.h, which the extern spells with "
        "sizeof rather than a literal 6.",
    ),
    (
        "sis_marbpath1",
        "uint8_t",
        72,
        "One of the four node graphs, 11 live nodes and the "
        "four-way -1 node that ends them. uint8_t BECAUSE SIX IS NOT A "
        "SCALAR WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_spawn_node, in src/mobrec.h, which the extern spells with "
        "sizeof rather than a literal 6.",
    ),
    (
        "sis_marbpath2",
        "uint8_t",
        48,
        "One of the four node graphs, 7 live nodes and the "
        "four-way -1 node that ends them. uint8_t BECAUSE SIX IS NOT A "
        "SCALAR WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_spawn_node, in src/mobrec.h, which the extern spells with "
        "sizeof rather than a literal 6.",
    ),
    (
        "sis_marbpath3",
        "uint8_t",
        24,
        "One of the four node graphs, 3 live nodes and the "
        "four-way -1 node that ends them. uint8_t BECAUSE SIX IS NOT A "
        "SCALAR WIDTH and a row has to claim one; the SHAPE is struct "
        "sis_spawn_node, in src/mobrec.h, which the extern spells with "
        "sizeof rather than a literal 6.",
    ),
    (
        "sis_marbspawn",
        "uint32_t",
        6,
        "One per level: the steel-marble spawn list $15A12 walks. The C "
        "type is const struct sis_marble_spawn *const [6].",
    ),
    (
        "sis_munchpath0",
        "uint32_t",
        14,
        "One of the nine patrol routes, 13 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath1",
        "uint32_t",
        14,
        "One of the nine patrol routes, 13 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath2",
        "uint32_t",
        7,
        "One of the nine patrol routes, 6 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath3",
        "uint32_t",
        5,
        "One of the nine patrol routes, 4 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath4",
        "uint32_t",
        5,
        "One of the nine patrol routes, 4 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath5",
        "uint32_t",
        7,
        "One of the nine patrol routes, 6 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath6",
        "uint32_t",
        5,
        "One of the nine patrol routes, 4 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath7",
        "uint32_t",
        3,
        "One of the nine patrol routes, 2 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_munchpath8",
        "uint32_t",
        3,
        "One of the nine patrol routes, 2 live stops and "
        "the terminator. uint32_t FOR THE SAME REASON sis_chasescript0 "
        "takes one: a row claims a width and the stop is four bytes; the "
        "SHAPE is struct sis_waypoint, in src/mobrec.h.",
    ),
    (
        "sis_spawnattr0",
        "uint32_t",
        6,
        "Slot 0's six per-level region lists. The C type is const uint8_t *const [6].",
    ),
    (
        "sis_spawnattr1",
        "uint32_t",
        6,
        "Slot 1's, which hold the SAME long as slot 0's at levels 0, 1, "
        "4 and 5 and differ only at 2 and 3.",
    ),
    (
        "sis_chasescript0",
        "uint32_t",
        21,
        "Level 0's chase script. uint32_t BECAUSE A ROW CLAIMS A WIDTH "
        "THIS SCRIPT KNOWS and four bytes is the record; the SHAPE is "
        "struct sis_chase_step, declared in src/speed.h and asserted "
        "back against this row's length, the way sis_respawnpts1's is.",
    ),
    ("sis_chasescript1", "uint32_t", 13, "Level 1's, the same way."),
    (
        "sis_chasetab",
        "uint32_t",
        2,
        "The two per-level pointers. The C type is "
        "const struct sis_chase_step *const [2].",
    ),
    (
        "sis_bonusfig0",
        "int8_t",
        6,
        "One bonus figure per level. SIGNED because $109B4 reads the "
        "byte with move.b into a word it then sign-extends, which is "
        "also what makes a figure over 127 impossible.",
    ),
    ("sis_bonusfig1", "int8_t", 6, "The second row, the same way."),
    ("sis_bonusfig2", "int8_t", 6, "The third."),
    ("sis_bonusfig3", "int8_t", 6, "The fourth."),
    ("sis_bonusfig4", "int8_t", 6, "The fifth and harshest."),
    (
        "sis_bonustab",
        "uint32_t",
        5,
        "Five pointers to the rows above. uint32_t BECAUSE A ROW CLAIMS "
        "A WIDTH THIS SCRIPT KNOWS and a long is what the ROM holds; "
        "the C type is const int8_t *const [5], declared in "
        "src/romdata.h and asserted back against this row's length, the "
        "way sis_respawntab's is.",
    ),
    (
        "sis_accesstab_idx",
        "uint16_t",
        6,
        "Six words, one per level, read at the width $16EF2 reads them: "
        "the level word doubled is a word index. VALUES AND NOT "
        "ADDRESSES, so carrying them as integers is the whole of it; "
        "what the cartridge does with the word afterwards is $2FFB8's "
        "business and not this table's.",
    ),
    (
        "sis_accesstab_fixed",
        "uint16_t",
        6,
        "The second of the pair $16EC6 indexes, six words read exactly "
        "as sis_accesstab_idx's are. Its entries are 1, 2, 2, 3, 3 and "
        "0, which unlike the first table's are not all the same past "
        "level 0.",
    ),
    (
        "sis_startlevel",
        "int8_t",
        1,
        "ONE SIGNED BYTE, which is the whole cell: $110C4's move.b is "
        "its only xref, and the cell's own note says why naming the "
        "words after it would be a guess at a table nothing indexes. A "
        "count of one rather than a bare scalar because that is the "
        "shape this registry holds, and the reader spells the [0].",
    ),
    (
        "sis_rowbound",
        "int16_t",
        2,
        "The two screen rows a respawn band may be centered on, 72 and "
        "168, read as a PAIR by every one of the six sites: $17992 and "
        "$1797C compare against one each and $17934 clamps between "
        "them. The different pair at $1F1D4 is not in this cell.",
    ),
    (
        "sis_proxrecs",
        "struct sis_player_rec *const",
        4,
        "$1BC88's directory: the two player slots and the two marble "
        "records, as POINTERS and not longs, which is what the walk "
        "reads them as. The two marble entries are cast to the player "
        "type, the one place that cast now lives: src/bump.c holds ten "
        "layout asserts saying every field this walk touches is at the "
        "same offset in both records, and the port used to rebuild the "
        "directory with `i < 2 ? &sis_slots[i] : ...` at the use "
        "instead.",
    ),
    (
        "sis_roundcue",
        "uint32_t",
        6,
        "Six sound cues, one per level, as LONGS: that is the width "
        "$1073C and $10F16 read them at. Cue NUMBERS and not addresses, "
        "which is what makes them safe to carry as integers; the cell's "
        "own note has the values and the two readers' bounds.",
    ),
    (
        "sis_levelcue",
        "uint32_t",
        10,
        "Ten sound cues as LONGS, the same width and the same kind of "
        "value as sis_roundcue. TEN AND NOT SEVEN because a third "
        "reader, $115F8, takes entries 6 to 9 at random; the cell's note "
        "sets out all three readers' ranges.",
    ),
    (
        "sis_bonusrow",
        "int8_t",
        8,
        "Eight bytes saying which of sis_bonustab's rows a race uses. "
        "SIGNED because $1099C's reader is, and the cast is the port's "
        "evidence: round.c narrows the byte to int8_t before using it.",
    ),
    (
        "sis_support_rank",
        "int8_t",
        6,
        "Six signed bytes ranking how much a corner supports the ball, "
        "indexed by the corner mask's population. Signed for its "
        "reader's reason: $1C8xx sign-extends each byte before adding "
        "it, which src/heightfield.c reproduces with (int8_t).",
    ),
    (
        "sis_panelcol",
        "uint8_t",
        3,
        "Three columns, one per `nslots + slot - 1`, read UNSIGNED: "
        "roundover.c's panel_col hands the byte straight to a column "
        "argument with no sign extension, and 13, 4 and 22 are columns "
        "rather than offsets.",
    ),
    (
        "sis_terrainbank",
        "int8_t",
        6,
        "Six signed bytes, the tile bank each level's terrain lives in. "
        "Signed because display_tiles.c narrows to int8_t before passing "
        "the value to sis_bank_read, which is what $1A4xx's ext.w does.",
    ),
    (
        "sis_roundcol",
        "uint8_t",
        2,
        "The two columns the round banner is drawn at, 13 and 33, read "
        "as unsigned bytes and indexed by the slot. TWO BYTES is the "
        "whole cell, and the pair below it is sis_bonuscol's.",
    ),
    (
        "sis_bonuscol",
        "uint8_t",
        2,
        "The two columns the bonus panel is drawn at, 14 and 33. "
        "score.c takes a POINTER to this one rather than indexing it in "
        "place, which is why the carried array is what it now points at.",
    ),
    (
        "sis_scroll_ramp",
        "uint8_t",
        6,
        "The scroll's three step sizes and the padding between them: 1, "
        "0, 2, 0, 4, 0. SIX ELEMENTS AND NOT THREE, because six is what "
        "the cell covers and the odd bytes belong to no reader; the port "
        "takes [0], [2] and [4], the byte at the even address that "
        "$142E0, $14302 and $14312 read.\n"
        "WHETHER ATARI WROTE THREE char GLOBALS OR ONE PADDED ARRAY IS "
        "NOT DECIDABLE FROM THE CODE: a byte read at a 2-byte stride is "
        "what both compile to when the index is constant, so the honest "
        "declaration is the bytes the cell holds. What IS decided is that "
        "a step is not a word. The reads are move.b at EVEN addresses, "
        "so a word table would carry these values in its high byte, and "
        "that is not a shape to invent.\n"
        "UNSIGNED TO MATCH ITS DESTINATION. The port's sis_scroll_step "
        "is a uint8_t, so a signed table would put a cast on every "
        "comparison for a question the values never raise. $14318's "
        "ext.w sign-extends the byte ALREADY STORED there, which is the "
        "destination's business and not this table's.",
    ),
    (
        "sis_scroll_margin",
        "int16_t",
        2,
        "The two widenings of the scroll's deadband, 16 and 48, read as "
        "WORDS. Going up, $142CA and $142F4 subtract them from "
        "sis_rowbound's 72 to get the step-4 and step-2 thresholds; going "
        "down, $143AC and $143CE add them to the 168. BOTH EDGES SHARE "
        "THE ONE PAIR, which is what makes it a pair and not four "
        "numbers.",
    ),
]

# The widths a ROMDATA row may claim. Spelled out rather than taken from
# a struct module format, so the table cannot quietly accept a type
# whose width this script is guessing at.
# A CARRIED TABLE WHOSE TARGETS ARE NOT READ-ONLY. The declaration
# below opens `extern const`, which is right for every table of values
# and for a table of pointers into ROM, and wrong for a table of
# pointers into RAM: sis_proxrecs names two player slots and two marble
# records, and $1BC88 is physics - it writes velocities and positions
# through exactly these pointers. `const` on the pointee would not
# compile against the generated definition, which is the check that
# found this rather than a reviewer.
#
# THE POINTER ITSELF STAYS CONST either way, because the table is in our
# .rodata: the `*const` is in the row's own type.
ROMDATA_MUTABLE_TARGET = {
    "sis_proxrecs",
}

ROMDATA_WIDTH = {
    # A FRAME POINTER IS FOUR BYTES ON THE BOARD, which is all this table
    # is asked for: the check is width times count against the cell's
    # length, in the board's bytes. Carrying a frame list as uint32_t
    # made the row's own note say "The C type is const struct sis_frame
    # *const [16]" while the declaration said otherwise, and an array of
    # addresses is not what Atari wrote.
    "struct sis_frame *const": 4,
    "uint8_t *const": 4,
    "struct sis_player_rec *const": 4,
    "struct sis_frame": 12,
    "int8_t": 1,
    "uint8_t": 1,
    "int16_t": 2,
    "uint16_t": 2,
    "int32_t": 4,
    "uint32_t": 4,
}

# THE ROMDATA CELLS WE NO LONGER READ IN PLACE. The key is the cell, so
# Atari's copy, and the value is OUR array: tools/romdata.py computes it
# from a formula and checks it against that cell entry by entry.
#
# THIS IS WHERE THE DECLARATION COMES FROM, and the reason is the count.
# The array's bound and the cell's element count are the SAME FACT, and
# this script already knows it - it emits <CELL>_COUNT from the ROMDATA
# row. Writing `extern const int16_t sis_sine[102]` by hand in
# src/romdata.h, which is how this started, restated that number in a
# second place for nothing: the two agreed because somebody typed the
# same digits twice, and a re-count of the row would not have moved the
# declaration.
#
# Emitting it here means the bound is the map's number, while
# tools/romdata.py's own count goes into the DEFINITION it writes. Those
# are two independent authorings of the same fact, and the C compiler
# compares them for us: a definition whose bound disagrees with its
# declaration is `error: conflicting types`. No assert needed, and an
# assert COMPARING THE TWO NAMES WOULD NOW BE A TAUTOLOGY, since both
# would come from this table.
#
# NAME THE EDIT THAT MAKES IT FAIL: change the count in the ROMDATA row
# below, or in the DERIVED row in tools/romdata.py, and the build stops
# at the conflicting declaration.
PORTED_ROMDATA = {
    # THE FRAME LISTS A SCRIPT LOADS, carried as the pointer arrays
    # they are. Each is named by a SCR_FRAMES operand, which is a
    # pointer member of sis_scripts, so pointing that member at the
    # array is what takes the list out of Atari's ROM.
    "sis_anim_210ca": ("sis_anim_210ca", "transcribed"),
    "sis_anim_2111e": ("sis_anim_2111e", "transcribed"),
    "sis_anim_212fe": ("sis_anim_212fe", "transcribed"),
    "sis_anim_21fc2": ("sis_anim_21fc2", "transcribed"),
    "sis_anim_21fe6": ("sis_anim_21fe6", "transcribed"),
    "sis_anim_22016": ("sis_anim_22016", "transcribed"),
    "sis_anim_22052": ("sis_anim_22052", "transcribed"),
    "sis_anim_22076": ("sis_anim_22076", "transcribed"),
    "sis_anim_220a6": ("sis_anim_220a6", "transcribed"),
    "sis_anim_2222e": ("sis_anim_2222e", "transcribed"),
    "sis_anim_22266": ("sis_anim_22266", "transcribed"),
    "sis_anim_2227a": ("sis_anim_2227a", "transcribed"),
    "sis_anim_22346": ("sis_anim_22346", "transcribed"),
    "sis_animempty": ("sis_animempty", "transcribed"),
    "sis_anim_caught": ("sis_anim_caught", "transcribed"),
    "sis_anim_long": ("sis_anim_long", "transcribed"),
    "sis_anim_short": ("sis_anim_short", "transcribed"),
    "sis_anim_break": ("sis_anim_break", "transcribed"),
    "sis_anim_mode9": ("sis_anim_mode9", "transcribed"),
    "sis_anim_aux": ("sis_anim_aux", "transcribed"),
    "sis_enemy_seq": ("sis_enemy_seq", "transcribed"),
    "sis_anim_mode8": ("sis_anim_mode8", "transcribed"),
    "sis_mini_face8_still": ("sis_mini_face8_still", "transcribed"),
    "sis_mini_face8_right": ("sis_mini_face8_right", "transcribed"),
    "sis_mini_face8_down": ("sis_mini_face8_down", "transcribed"),
    "sis_mini_face8_left": ("sis_mini_face8_left", "transcribed"),
    "sis_mini_face8_up": ("sis_mini_face8_up", "transcribed"),
    "sis_mini_face9_right": ("sis_mini_face9_right", "transcribed"),
    "sis_mini_face9_left": ("sis_mini_face9_left", "transcribed"),
    "sis_mini_face9_down": ("sis_mini_face9_down", "transcribed"),
    "sis_mini_face9_up": ("sis_mini_face9_up", "transcribed"),
    "sis_mini_anim9": ("sis_mini_anim9", "transcribed"),
    "sis_mini_face9_still": ("sis_mini_face9_still", "transcribed"),
    "sis_mini_face7": ("sis_mini_face7", "transcribed"),
    "sis_squash_anim7": ("sis_squash_anim7", "transcribed"),
    "sis_mini_anim7": ("sis_mini_anim7", "transcribed"),
    "sis_birdanim": ("sis_birdanim", "transcribed"),
    "sis_birdflap": ("sis_birdflap", "transcribed"),
    "sis_birdburst": ("sis_birdburst", "transcribed"),
    "sis_bird_catch_anim": ("sis_bird_catch_anim", "transcribed"),
    "sis_driveanim1": ("sis_driveanim1", "transcribed"),
    "sis_driveanim2": ("sis_driveanim2", "transcribed"),
    "sis_driveanim3": ("sis_driveanim3", "transcribed"),
    "sis_acidframes": ("sis_acidframes", "transcribed"),
    "sis_birdframes": ("sis_birdframes", "transcribed"),
    "sis_driveframes": ("sis_driveframes", "transcribed"),
    "sis_driveframes2": ("sis_driveframes2", "transcribed"),
    "sis_driveframes3": ("sis_driveframes3", "transcribed"),
    "sis_enemyframes": ("sis_enemyframes", "transcribed"),
    "sis_frame_21f36": ("sis_frame_21f36", "transcribed"),
    "sis_frame_220ee": ("sis_frame_220ee", "transcribed"),
    "sis_frame_squash": ("sis_frame_squash", "transcribed"),
    "sis_frame_stretch": ("sis_frame_stretch", "transcribed"),
    "sis_frames_21082": ("sis_frames_21082", "transcribed"),
    "sis_frames_21126": ("sis_frames_21126", "transcribed"),
    "sis_frames_212ce": ("sis_frames_212ce", "transcribed"),
    "sis_frames_2137a": ("sis_frames_2137a", "transcribed"),
    "sis_frames_215d2": ("sis_frames_215d2", "transcribed"),
    "sis_frames_21a6a": ("sis_frames_21a6a", "transcribed"),
    "sis_frames_21f92": ("sis_frames_21f92", "transcribed"),
    "sis_frames_21fb6": ("sis_frames_21fb6", "transcribed"),
    "sis_frames_2200a": ("sis_frames_2200a", "transcribed"),
    "sis_frames_22022": ("sis_frames_22022", "transcribed"),
    "sis_frames_22046": ("sis_frames_22046", "transcribed"),
    "sis_frames_2209a": ("sis_frames_2209a", "transcribed"),
    "sis_frames_220b2": ("sis_frames_220b2", "transcribed"),
    "sis_frames_220fa": ("sis_frames_220fa", "transcribed"),
    "sis_frames_22106": ("sis_frames_22106", "transcribed"),
    "sis_frames_2212a": ("sis_frames_2212a", "transcribed"),
    "sis_frames_22136": ("sis_frames_22136", "transcribed"),
    "sis_frames_222da": ("sis_frames_222da", "transcribed"),
    "sis_frames_22386": ("sis_frames_22386", "transcribed"),
    "sis_mini7frames": ("sis_mini7frames", "transcribed"),
    "sis_mini_anim8": ("sis_mini_anim8", "transcribed"),
    "sis_frames_21eda": ("sis_frames_21eda", "transcribed"),
    "sis_mobparts_29b74": ("sis_mobparts_29b74", "transcribed"),
    "sis_anim_21ef2": ("sis_anim_21ef2", "transcribed"),
    "sis_mini8frames_anim": ("sis_mini8frames_anim", "transcribed"),
    "sis_mini8frames": ("sis_mini8frames", "transcribed"),
    "sis_mini8frames_down": ("sis_mini8frames_down", "transcribed"),
    "sis_mini8frames_left": ("sis_mini8frames_left", "transcribed"),
    "sis_mini8frames_right": ("sis_mini8frames_right", "transcribed"),
    "sis_mini8frames_up": ("sis_mini8frames_up", "transcribed"),
    "sis_mini9frames_anim": ("sis_mini9frames_anim", "transcribed"),
    "sis_mini9frames_down": ("sis_mini9frames_down", "transcribed"),
    "sis_mini9frames_left": ("sis_mini9frames_left", "transcribed"),
    "sis_mini9frames_right": ("sis_mini9frames_right", "transcribed"),
    "sis_mini9frames_up": ("sis_mini9frames_up", "transcribed"),
    "sis_mobparts_29014": ("sis_mobparts_29014", "transcribed"),
    "sis_mobparts_2901a": ("sis_mobparts_2901a", "transcribed"),
    "sis_mobparts_29022": ("sis_mobparts_29022", "transcribed"),
    "sis_mobparts_29036": ("sis_mobparts_29036", "transcribed"),
    "sis_mobparts_2904a": ("sis_mobparts_2904a", "transcribed"),
    "sis_mobparts_2905e": ("sis_mobparts_2905e", "transcribed"),
    "sis_mobparts_29072": ("sis_mobparts_29072", "transcribed"),
    "sis_mobparts_29086": ("sis_mobparts_29086", "transcribed"),
    "sis_mobparts_2909a": ("sis_mobparts_2909a", "transcribed"),
    "sis_mobparts_290ae": ("sis_mobparts_290ae", "transcribed"),
    "sis_mobparts_290ba": ("sis_mobparts_290ba", "transcribed"),
    "sis_mobparts_290ce": ("sis_mobparts_290ce", "transcribed"),
    "sis_mobparts_290e2": ("sis_mobparts_290e2", "transcribed"),
    "sis_mobparts_290ea": ("sis_mobparts_290ea", "transcribed"),
    "sis_mobparts_290f2": ("sis_mobparts_290f2", "transcribed"),
    "sis_mobparts_290fa": ("sis_mobparts_290fa", "transcribed"),
    "sis_mobparts_29102": ("sis_mobparts_29102", "transcribed"),
    "sis_mobparts_29112": ("sis_mobparts_29112", "transcribed"),
    "sis_mobparts_29122": ("sis_mobparts_29122", "transcribed"),
    "sis_mobparts_29132": ("sis_mobparts_29132", "transcribed"),
    "sis_mobparts_29142": ("sis_mobparts_29142", "transcribed"),
    "sis_mobparts_2914c": ("sis_mobparts_2914c", "transcribed"),
    "sis_mobparts_29156": ("sis_mobparts_29156", "transcribed"),
    "sis_mobparts_2915e": ("sis_mobparts_2915e", "transcribed"),
    "sis_mobparts_2916e": ("sis_mobparts_2916e", "transcribed"),
    "sis_mobparts_29178": ("sis_mobparts_29178", "transcribed"),
    "sis_mobparts_29188": ("sis_mobparts_29188", "transcribed"),
    "sis_mobparts_29192": ("sis_mobparts_29192", "transcribed"),
    "sis_mobparts_291a2": ("sis_mobparts_291a2", "transcribed"),
    "sis_mobparts_291aa": ("sis_mobparts_291aa", "transcribed"),
    "sis_mobparts_291b2": ("sis_mobparts_291b2", "transcribed"),
    "sis_mobparts_291b8": ("sis_mobparts_291b8", "transcribed"),
    "sis_mobparts_291c0": ("sis_mobparts_291c0", "transcribed"),
    "sis_mobparts_291cc": ("sis_mobparts_291cc", "transcribed"),
    "sis_mobparts_291d4": ("sis_mobparts_291d4", "transcribed"),
    "sis_mobparts_291e0": ("sis_mobparts_291e0", "transcribed"),
    "sis_mobparts_291f8": ("sis_mobparts_291f8", "transcribed"),
    "sis_mobparts_29210": ("sis_mobparts_29210", "transcribed"),
    "sis_mobparts_29228": ("sis_mobparts_29228", "transcribed"),
    "sis_mobparts_2923c": ("sis_mobparts_2923c", "transcribed"),
    "sis_mobparts_2924c": ("sis_mobparts_2924c", "transcribed"),
    "sis_mobparts_29264": ("sis_mobparts_29264", "transcribed"),
    "sis_mobparts_29278": ("sis_mobparts_29278", "transcribed"),
    "sis_mobparts_2928c": ("sis_mobparts_2928c", "transcribed"),
    "sis_mobparts_292a0": ("sis_mobparts_292a0", "transcribed"),
    "sis_mobparts_292b4": ("sis_mobparts_292b4", "transcribed"),
    "sis_mobparts_292c8": ("sis_mobparts_292c8", "transcribed"),
    "sis_mobparts_292d8": ("sis_mobparts_292d8", "transcribed"),
    "sis_mobparts_292e8": ("sis_mobparts_292e8", "transcribed"),
    "sis_mobparts_292f8": ("sis_mobparts_292f8", "transcribed"),
    "sis_mobparts_29304": ("sis_mobparts_29304", "transcribed"),
    "sis_mobparts_2930c": ("sis_mobparts_2930c", "transcribed"),
    "sis_mobparts_29318": ("sis_mobparts_29318", "transcribed"),
    "sis_mobparts_29324": ("sis_mobparts_29324", "transcribed"),
    "sis_mobparts_29348": ("sis_mobparts_29348", "transcribed"),
    "sis_mobparts_2936c": ("sis_mobparts_2936c", "transcribed"),
    "sis_mobparts_29390": ("sis_mobparts_29390", "transcribed"),
    "sis_mobparts_293b4": ("sis_mobparts_293b4", "transcribed"),
    "sis_mobparts_293c8": ("sis_mobparts_293c8", "transcribed"),
    "sis_mobparts_293dc": ("sis_mobparts_293dc", "transcribed"),
    "sis_mobparts_293f0": ("sis_mobparts_293f0", "transcribed"),
    "sis_mobparts_29404": ("sis_mobparts_29404", "transcribed"),
    "sis_mobparts_29418": ("sis_mobparts_29418", "transcribed"),
    "sis_mobparts_2942c": ("sis_mobparts_2942c", "transcribed"),
    "sis_mobparts_29432": ("sis_mobparts_29432", "transcribed"),
    "sis_mobparts_29438": ("sis_mobparts_29438", "transcribed"),
    "sis_mobparts_2943e": ("sis_mobparts_2943e", "transcribed"),
    "sis_mobparts_29444": ("sis_mobparts_29444", "transcribed"),
    "sis_mobparts_29468": ("sis_mobparts_29468", "transcribed"),
    "sis_mobparts_29490": ("sis_mobparts_29490", "transcribed"),
    "sis_mobparts_294b8": ("sis_mobparts_294b8", "transcribed"),
    "sis_mobparts_294e0": ("sis_mobparts_294e0", "transcribed"),
    "sis_mobparts_29508": ("sis_mobparts_29508", "transcribed"),
    "sis_mobparts_29534": ("sis_mobparts_29534", "transcribed"),
    "sis_mobparts_2955c": ("sis_mobparts_2955c", "transcribed"),
    "sis_mobparts_29588": ("sis_mobparts_29588", "transcribed"),
    "sis_mobparts_295b0": ("sis_mobparts_295b0", "transcribed"),
    "sis_mobparts_295d4": ("sis_mobparts_295d4", "transcribed"),
    "sis_mobparts_295f4": ("sis_mobparts_295f4", "transcribed"),
    "sis_mobparts_29610": ("sis_mobparts_29610", "transcribed"),
    "sis_mobparts_29628": ("sis_mobparts_29628", "transcribed"),
    "sis_mobparts_29654": ("sis_mobparts_29654", "transcribed"),
    "sis_mobparts_2967c": ("sis_mobparts_2967c", "transcribed"),
    "sis_mobparts_296a0": ("sis_mobparts_296a0", "transcribed"),
    "sis_mobparts_296c0": ("sis_mobparts_296c0", "transcribed"),
    "sis_mobparts_296dc": ("sis_mobparts_296dc", "transcribed"),
    "sis_mobparts_296f4": ("sis_mobparts_296f4", "transcribed"),
    "sis_mobparts_29720": ("sis_mobparts_29720", "transcribed"),
    "sis_mobparts_29748": ("sis_mobparts_29748", "transcribed"),
    "sis_mobparts_2976c": ("sis_mobparts_2976c", "transcribed"),
    "sis_mobparts_2978c": ("sis_mobparts_2978c", "transcribed"),
    "sis_mobparts_297a8": ("sis_mobparts_297a8", "transcribed"),
    "sis_mobparts_297c0": ("sis_mobparts_297c0", "transcribed"),
    "sis_mobparts_297ec": ("sis_mobparts_297ec", "transcribed"),
    "sis_mobparts_29814": ("sis_mobparts_29814", "transcribed"),
    "sis_mobparts_29838": ("sis_mobparts_29838", "transcribed"),
    "sis_mobparts_29858": ("sis_mobparts_29858", "transcribed"),
    "sis_mobparts_29874": ("sis_mobparts_29874", "transcribed"),
    "sis_mobparts_2988c": ("sis_mobparts_2988c", "transcribed"),
    "sis_mobparts_29894": ("sis_mobparts_29894", "transcribed"),
    "sis_mobparts_2989c": ("sis_mobparts_2989c", "transcribed"),
    "sis_mobparts_298ac": ("sis_mobparts_298ac", "transcribed"),
    "sis_mobparts_298bc": ("sis_mobparts_298bc", "transcribed"),
    "sis_mobparts_298d0": ("sis_mobparts_298d0", "transcribed"),
    "sis_mobparts_298e4": ("sis_mobparts_298e4", "transcribed"),
    "sis_mobparts_298f8": ("sis_mobparts_298f8", "transcribed"),
    "sis_mobparts_29908": ("sis_mobparts_29908", "transcribed"),
    "sis_mobparts_29910": ("sis_mobparts_29910", "transcribed"),
    "sis_mobparts_2991c": ("sis_mobparts_2991c", "transcribed"),
    "sis_mobparts_2992c": ("sis_mobparts_2992c", "transcribed"),
    "sis_mobparts_2993c": ("sis_mobparts_2993c", "transcribed"),
    "sis_mobparts_29944": ("sis_mobparts_29944", "transcribed"),
    "sis_mobparts_2994c": ("sis_mobparts_2994c", "transcribed"),
    "sis_mobparts_29954": ("sis_mobparts_29954", "transcribed"),
    "sis_mobparts_29964": ("sis_mobparts_29964", "transcribed"),
    "sis_mobparts_29974": ("sis_mobparts_29974", "transcribed"),
    "sis_mobparts_2997c": ("sis_mobparts_2997c", "transcribed"),
    "sis_mobparts_29984": ("sis_mobparts_29984", "transcribed"),
    "sis_mobparts_2998c": ("sis_mobparts_2998c", "transcribed"),
    "sis_mobparts_29994": ("sis_mobparts_29994", "transcribed"),
    "sis_mobparts_2999c": ("sis_mobparts_2999c", "transcribed"),
    "sis_mobparts_299ac": ("sis_mobparts_299ac", "transcribed"),
    "sis_mobparts_299bc": ("sis_mobparts_299bc", "transcribed"),
    "sis_mobparts_299c4": ("sis_mobparts_299c4", "transcribed"),
    "sis_mobparts_299cc": ("sis_mobparts_299cc", "transcribed"),
    "sis_mobparts_299d4": ("sis_mobparts_299d4", "transcribed"),
    "sis_mobparts_299dc": ("sis_mobparts_299dc", "transcribed"),
    "sis_mobparts_299e4": ("sis_mobparts_299e4", "transcribed"),
    "sis_mobparts_299ec": ("sis_mobparts_299ec", "transcribed"),
    "sis_mobparts_299f4": ("sis_mobparts_299f4", "transcribed"),
    "sis_mobparts_299fc": ("sis_mobparts_299fc", "transcribed"),
    "sis_mobparts_29a0c": ("sis_mobparts_29a0c", "transcribed"),
    "sis_mobparts_29a16": ("sis_mobparts_29a16", "transcribed"),
    "sis_mobparts_29a20": ("sis_mobparts_29a20", "transcribed"),
    "sis_mobparts_29a2a": ("sis_mobparts_29a2a", "transcribed"),
    "sis_mobparts_29a34": ("sis_mobparts_29a34", "transcribed"),
    "sis_mobparts_29a44": ("sis_mobparts_29a44", "transcribed"),
    "sis_mobparts_29a4c": ("sis_mobparts_29a4c", "transcribed"),
    "sis_mobparts_29a54": ("sis_mobparts_29a54", "transcribed"),
    "sis_mobparts_29a5c": ("sis_mobparts_29a5c", "transcribed"),
    "sis_mobparts_29a64": ("sis_mobparts_29a64", "transcribed"),
    "sis_mobparts_29a6c": ("sis_mobparts_29a6c", "transcribed"),
    "sis_mobparts_29a74": ("sis_mobparts_29a74", "transcribed"),
    "sis_mobparts_29a7e": ("sis_mobparts_29a7e", "transcribed"),
    "sis_mobparts_29a88": ("sis_mobparts_29a88", "transcribed"),
    "sis_mobparts_29a92": ("sis_mobparts_29a92", "transcribed"),
    "sis_mobparts_29aa2": ("sis_mobparts_29aa2", "transcribed"),
    "sis_mobparts_29aac": ("sis_mobparts_29aac", "transcribed"),
    "sis_mobparts_29ab6": ("sis_mobparts_29ab6", "transcribed"),
    "sis_mobparts_29ac0": ("sis_mobparts_29ac0", "transcribed"),
    "sis_mobparts_29aca": ("sis_mobparts_29aca", "transcribed"),
    "sis_mobparts_29ad4": ("sis_mobparts_29ad4", "transcribed"),
    "sis_mobparts_29ade": ("sis_mobparts_29ade", "transcribed"),
    "sis_mobparts_29ae8": ("sis_mobparts_29ae8", "transcribed"),
    "sis_mobparts_29af2": ("sis_mobparts_29af2", "transcribed"),
    "sis_mobparts_29af8": ("sis_mobparts_29af8", "transcribed"),
    "sis_mobparts_29afe": ("sis_mobparts_29afe", "transcribed"),
    "sis_mobparts_29b06": ("sis_mobparts_29b06", "transcribed"),
    "sis_mobparts_29b0e": ("sis_mobparts_29b0e", "transcribed"),
    "sis_mobparts_29b14": ("sis_mobparts_29b14", "transcribed"),
    "sis_mobparts_29b1a": ("sis_mobparts_29b1a", "transcribed"),
    "sis_mobparts_29b20": ("sis_mobparts_29b20", "transcribed"),
    "sis_mobparts_29b26": ("sis_mobparts_29b26", "transcribed"),
    "sis_mobparts_29b2c": ("sis_mobparts_29b2c", "transcribed"),
    "sis_mobparts_29b32": ("sis_mobparts_29b32", "transcribed"),
    "sis_mobparts_29b38": ("sis_mobparts_29b38", "transcribed"),
    "sis_mobparts_29b3e": ("sis_mobparts_29b3e", "transcribed"),
    "sis_mobparts_29b44": ("sis_mobparts_29b44", "transcribed"),
    "sis_mobparts_29b4a": ("sis_mobparts_29b4a", "transcribed"),
    "sis_mobparts_29b50": ("sis_mobparts_29b50", "transcribed"),
    "sis_mobparts_29b56": ("sis_mobparts_29b56", "transcribed"),
    "sis_mobparts_29b5c": ("sis_mobparts_29b5c", "transcribed"),
    "sis_mobparts_29b62": ("sis_mobparts_29b62", "transcribed"),
    "sis_mobparts_29b68": ("sis_mobparts_29b68", "transcribed"),
    "sis_mobparts_29b6e": ("sis_mobparts_29b6e", "transcribed"),
    "sis_mobparts_29b7a": ("sis_mobparts_29b7a", "transcribed"),
    "sis_mobparts_29b82": ("sis_mobparts_29b82", "transcribed"),
    "sis_mobparts_29b88": ("sis_mobparts_29b88", "transcribed"),
    "sis_mobparts_29b8e": ("sis_mobparts_29b8e", "transcribed"),
    "sis_mobparts_29b94": ("sis_mobparts_29b94", "transcribed"),
    "sis_mobparts_29b9a": ("sis_mobparts_29b9a", "transcribed"),
    "sis_mobparts_29ba2": ("sis_mobparts_29ba2", "transcribed"),
    "sis_mobparts_29baa": ("sis_mobparts_29baa", "transcribed"),
    "sis_mobparts_29bb0": ("sis_mobparts_29bb0", "transcribed"),
    "sis_mobparts_29bb6": ("sis_mobparts_29bb6", "transcribed"),
    "sis_mobparts_29bbc": ("sis_mobparts_29bbc", "transcribed"),
    "sis_mobparts_29bc2": ("sis_mobparts_29bc2", "transcribed"),
    "sis_mobparts_29bca": ("sis_mobparts_29bca", "transcribed"),
    "sis_mobparts_29bd2": ("sis_mobparts_29bd2", "transcribed"),
    "sis_mobparts_29bde": ("sis_mobparts_29bde", "transcribed"),
    "sis_mobparts_29bea": ("sis_mobparts_29bea", "transcribed"),
    "sis_mobparts_29bf2": ("sis_mobparts_29bf2", "transcribed"),
    "sis_mobparts_29bfa": ("sis_mobparts_29bfa", "transcribed"),
    "sis_mobparts_29c02": ("sis_mobparts_29c02", "transcribed"),
    "sis_mobparts_29c0a": ("sis_mobparts_29c0a", "transcribed"),
    "sis_mobparts_29c12": ("sis_mobparts_29c12", "transcribed"),
    "sis_mobparts_29c1a": ("sis_mobparts_29c1a", "transcribed"),
    "sis_mobparts_29c22": ("sis_mobparts_29c22", "transcribed"),
    "sis_mobparts_29c2a": ("sis_mobparts_29c2a", "transcribed"),
    "sis_mobparts_29c32": ("sis_mobparts_29c32", "transcribed"),
    "sis_mobparts_29c3a": ("sis_mobparts_29c3a", "transcribed"),
    "sis_mobparts_29c42": ("sis_mobparts_29c42", "transcribed"),
    "sis_mobparts_29c4a": ("sis_mobparts_29c4a", "transcribed"),
    "sis_mobparts_29c52": ("sis_mobparts_29c52", "transcribed"),
    "sis_mobparts_29c5a": ("sis_mobparts_29c5a", "transcribed"),
    "sis_mobparts_29c62": ("sis_mobparts_29c62", "transcribed"),
    "sis_mobparts_29c6a": ("sis_mobparts_29c6a", "transcribed"),
    "sis_mobparts_29c72": ("sis_mobparts_29c72", "transcribed"),
    "sis_mobparts_29c7a": ("sis_mobparts_29c7a", "transcribed"),
    "sis_mobparts_29c82": ("sis_mobparts_29c82", "transcribed"),
    "sis_mobparts_29c8e": ("sis_mobparts_29c8e", "transcribed"),
    "sis_mobparts_29c9a": ("sis_mobparts_29c9a", "transcribed"),
    "sis_mobparts_29ca2": ("sis_mobparts_29ca2", "transcribed"),
    "sis_mobparts_29caa": ("sis_mobparts_29caa", "transcribed"),
    "sis_mobparts_29cb6": ("sis_mobparts_29cb6", "transcribed"),
    "sis_mobparts_29cbe": ("sis_mobparts_29cbe", "transcribed"),
    "sis_mobparts_29cc6": ("sis_mobparts_29cc6", "transcribed"),
    "sis_drawreq_16658": ("sis_drawreq_16658", "transcribed"),
    "sis_drawreq_1668c": ("sis_drawreq_1668c", "transcribed"),
    "sis_drawreq_21156": ("sis_drawreq_21156", "transcribed"),
    "sis_drawreq_21192": ("sis_drawreq_21192", "transcribed"),
    "sis_drawreq_24e2a": ("sis_drawreq_24e2a", "transcribed"),
    "sis_strip_166c0": ("sis_strip_166c0", "transcribed"),
    "sis_strip_1673a": ("sis_strip_1673a", "transcribed"),
    "sis_strip_167b4": ("sis_strip_167b4", "transcribed"),
    "sis_strip_1682e": ("sis_strip_1682e", "transcribed"),
    "sis_strip_168a8": ("sis_strip_168a8", "transcribed"),
    "sis_strip_16922": ("sis_strip_16922", "transcribed"),
    "sis_tail_1699c": ("sis_tail_1699c", "transcribed"),
    "sis_tail_169b2": ("sis_tail_169b2", "transcribed"),
    "sis_tail_169c8": ("sis_tail_169c8", "transcribed"),
    "sis_tail_169de": ("sis_tail_169de", "transcribed"),
    "sis_tail_169f4": ("sis_tail_169f4", "transcribed"),
    "sis_tail_16a0a": ("sis_tail_16a0a", "transcribed"),
    "sis_tail_1b908": ("sis_tail_1b908", "transcribed"),
    "sis_tail_1b924": ("sis_tail_1b924", "transcribed"),
    "sis_tail_1b940": ("sis_tail_1b940", "transcribed"),
    "sis_tail_1b95c": ("sis_tail_1b95c", "transcribed"),
    "sis_tail_1b978": ("sis_tail_1b978", "transcribed"),
    "sis_tail_1b994": ("sis_tail_1b994", "transcribed"),
    "sis_tail_1b9b0": ("sis_tail_1b9b0", "transcribed"),
    "sis_tail_24e4e": ("sis_tail_24e4e", "transcribed"),
    "sis_tail_24f32": ("sis_tail_24f32", "transcribed"),
    "sis_tail_25016": ("sis_tail_25016", "transcribed"),
    "sis_tail_250fa": ("sis_tail_250fa", "transcribed"),
    "sis_anim_rest": ("sis_anim_rest", "transcribed"),
    "sis_anim_x_pos": ("sis_anim_x_pos", "transcribed"),
    "sis_anim_y_pos": ("sis_anim_y_pos", "transcribed"),
    "sis_anim_y_neg": ("sis_anim_y_neg", "transcribed"),
    "sis_anim_x_neg": ("sis_anim_x_neg", "transcribed"),
    "sis_anim_mode1": ("sis_anim_mode1", "transcribed"),
    "sis_anim_mode2": ("sis_anim_mode2", "transcribed"),
    "sis_anim_mode6": ("sis_anim_mode6", "transcribed"),
    "sis_anim_m4_x_pos": ("sis_anim_m4_x_pos", "transcribed"),
    "sis_anim_m4_y_pos": ("sis_anim_m4_y_pos", "transcribed"),
    "sis_anim_m4_y_neg": ("sis_anim_m4_y_neg", "transcribed"),
    "sis_anim_m4_x_neg": ("sis_anim_m4_x_neg", "transcribed"),
    "sis_acidseq_xpos": ("sis_acidseq_xpos", "transcribed"),
    "sis_acidseq_ypos": ("sis_acidseq_ypos", "transcribed"),
    "sis_acidseq_yneg": ("sis_acidseq_yneg", "transcribed"),
    "sis_acidseq_rest": ("sis_acidseq_rest", "transcribed"),
    "sis_anim_mode5": ("sis_anim_mode5", "transcribed"),
    "sis_sinetab": ("sis_sine", "computed"),
    # COMPUTED FOR THE SAME REASON, and it is the second row that can
    # say so: round(sqrt((i + 12) / 16) * $4000) is arithmetic, and the
    # cartridge checks it rather than supplying it. The cell is named
    # for what $1C61E does with the words and the array for what they
    # mean, so sis_sqrt reads sis_sqrttab.
    "sis_interptab": ("sis_sqrttab", "computed"),
    "sis_ringoffs": ("sis_partoffs", "transcribed"),
    # The height walker's two FLAT tables. Its other three are shaped
    # [2][N] by the screen's two-row period, which is new information
    # rather than a count this map already holds, so those are declared
    # in src/romdata.h and tied back there by a size assert.
    "sis_rwindow": ("sis_pf_rowbase", "transcribed"),
    "sis_rbias": ("sis_cornerbias", "transcribed"),
    # THE CELL AND THE ARRAY SHARE A NAME, as the windrose rows do, and
    # "transcribed" is the honest provenance even though a formula
    # checks it: the formula is over ANOTHER CELL's bytes, not over an
    # index, so this is still Atari's authored data and not arithmetic
    # the cartridge merely confirms.
    "sis_cornermask": ("sis_cornermask", "transcribed"),
    # THE CELL AND THE ARRAY SHARE A NAME HERE, where sis_ringoffs and
    # sis_partoffs differ. Nothing is computed for these: the emitted
    # array IS Atari's eight bytes, checked against the cell, so a
    # second name would imply a transformation that is not happening.
    "sis_windrose_x": ("sis_windrose_x", "transcribed"),
    "sis_windrose_y": ("sis_windrose_y", "transcribed"),
    # THE SCROLL'S TUNING, transcribed: three step sizes and the two
    # widenings of the deadband they ramp across. Nothing computes 1, 2
    # and 4 against 16 and 48 - they are the feel of the camera, chosen
    # by hand - so these are Atari's data and not arithmetic we confirm.
    "sis_scroll_ramp": ("sis_scroll_ramp", "transcribed"),
    "sis_scroll_margin": ("sis_scroll_margin", "transcribed"),
    # THE FLAT TABLES tools/romdata.py's emit_flat transcribes together.
    # Each is scalars at an address with a count the map already holds,
    # so none of them needs an emitter of its own; what each DOES need
    # is an answer key, and FLAT_TABLES carries one per table.
    "sis_spawnrgn0": ("sis_spawnrgn0", "transcribed"),
    "sis_spawnrgn1": ("sis_spawnrgn1", "transcribed"),
    "sis_spawnrgn2": ("sis_spawnrgn2", "transcribed"),
    "sis_spawnrgn3": ("sis_spawnrgn3", "transcribed"),
    "sis_spawnrgn4": ("sis_spawnrgn4", "transcribed"),
    "sis_spawnrgn5": ("sis_spawnrgn5", "transcribed"),
    "sis_spawnrgn2b": ("sis_spawnrgn2b", "transcribed"),
    "sis_spawnrgn3b": ("sis_spawnrgn3b", "transcribed"),
    "sis_bonusfig0": ("sis_bonusfig0", "transcribed"),
    "sis_bonusfig1": ("sis_bonusfig1", "transcribed"),
    "sis_bonusfig2": ("sis_bonusfig2", "transcribed"),
    "sis_bonusfig3": ("sis_bonusfig3", "transcribed"),
    "sis_bonusfig4": ("sis_bonusfig4", "transcribed"),
    "sis_accesstab_idx": ("sis_accesstab_idx", "transcribed"),
    "sis_accesstab_fixed": ("sis_accesstab_fixed", "transcribed"),
    "sis_level_dir": ("sis_level_dir", "transcribed"),
    "sis_startlevel": ("sis_startlevel", "transcribed"),
    "sis_rowbound": ("sis_rowbound", "transcribed"),
    "sis_proxrecs": ("sis_proxrecs", "transcribed"),
    "sis_roundcue": ("sis_roundcue", "transcribed"),
    "sis_levelcue": ("sis_levelcue", "transcribed"),
    "sis_bonusrow": ("sis_bonusrow", "transcribed"),
    "sis_support_rank": ("sis_support_rank", "transcribed"),
    "sis_panelcol": ("sis_panelcol", "transcribed"),
    "sis_terrainbank": ("sis_terrainbank", "transcribed"),
    "sis_roundcol": ("sis_roundcol", "transcribed"),
    "sis_bonuscol": ("sis_bonuscol", "transcribed"),
    # sis_enemy_delay IS ABSENT FOR sis_oritab'S REASON. Its [2][24] is
    # new information rather than a count this map holds, so the
    # declaration stays in src/romdata.h and asserts back against the
    # cell's LEN. The ROMDATA row is still what makes the pair one cell,
    # which is what stops the start half being transcribed again under a
    # name nothing compares against this one.
    #
    # COMPUTED, AND FLAT, WHICH IS WHY IT IS HERE AND sis_oritab IS NOT.
    # min(i - 6, 0) is arithmetic and the cartridge checks it, so this
    # reads like sis_sine rather than like the transcribed rows. Its
    # partner table carries a [13][3] shape, which is new information
    # rather than a count this map holds, so it is declared in
    # src/romdata.h and asserted back from there - the same division
    # sis_gridstep and sis_pf_rowbase already make.
    "sis_oribias": ("sis_oribias", "computed"),
    # FOUR TABLES THAT WERE CARRIED UNDER A SECOND NAME. Each of these
    # arrays was transcribed from the cell's own address and had been in
    # the image for weeks, but the ARRAY's name is not the CELL's, so
    # nothing matched them up: tools/extents.py kept Atari's copy because
    # no row said the bytes were already recovered, and the cartridge
    # carried both. sis_sinetab -> sis_sine above is the same shape of
    # pair and was registered from the start, which is why it never
    # duplicated.
    #
    # HOW THEY WERE FOUND, since a name search cannot: search the linked
    # image for the cell's bytes and look at where the hit lands. A hit
    # at the cell's own address means the extent still carries Atari's
    # copy. Then grep tools/romdata.py for the ADDRESS, not the name -
    # $1ED0A finds PFSHIFT_ADDR, $24496 finds MAZE_ADDR.
    #
    # Each array keeps the hand declaration it already had in
    # src/romdata.h, so the shape macros there and the _COUNT emitted
    # here are two authorings of one bound and the compiler reconciles
    # them. NAME THE EDIT THAT MAKES IT FAIL: change SIS_MAZE_ROWS to 15
    # and the two declarations of sis_maze conflict.
    # THE THREE CUE TABLES, which replaced a 1024-long window. The window
    # was the reach of a SIGNED byte index around sis_classcue, not a
    # table: it began 158 longs below the base it indexed and swallowed
    # eighteen other cells, 860 of its 1024 bytes. Three arrays is what
    # the data says - 6 + 6 + 2 longs filling the gap exactly - and what
    # Atari's source had.
    "sis_classcue": ("sis_classcue", "transcribed"),
    "sis_regioncue": ("sis_regioncue", "transcribed"),
    "sis_playercue": ("sis_playercue", "transcribed"),
    "sis_markodds": ("sis_markodds", "transcribed"),
    # Only the two that are PLAIN ARRAYS of the row's own type.
    # sis_rlink_sel and sis_rlink_word are [4][4] and [9][19], so
    # their declarations stay in src/romdata.h: this table emits
    # `extern const <row type> <name>[<CELL>_COUNT]`, one
    # dimension only.
    "sis_rlink_op": ("sis_rlink_op", "transcribed"),
    "sis_rlink_remap": ("sis_rlink_remap", "transcribed"),
    "sis_markregion": ("sis_markregion", "transcribed"),
    "sis_timercol": ("sis_timercol", "transcribed"),
    "sis_tilttab": ("sis_tilttab", "transcribed"),
    "sis_pulsetab0": ("sis_pulsetab0", "transcribed"),
    "sis_pulsetab1": ("sis_pulsetab1", "transcribed"),
    "sis_pulsetab2": ("sis_pulsetab2", "transcribed"),
    "sis_pulsetab3": ("sis_pulsetab3", "transcribed"),
    "sis_proxvel": ("sis_bump_push", "transcribed"),
    "sis_scorex": ("sis_scorecol", "transcribed"),
    "sis_rshift": ("sis_pf_extract", "transcribed"),
    "sis_rescale_curve": ("sis_drag", "transcribed"),
    "sis_awardlong": ("sis_awardanim", "transcribed"),
    "sis_solidmap": ("sis_maze", "transcribed"),
}

# STRUCTS THAT MIRROR ATARI'S LAYOUT AND STILL HAVE NO ROW, each with
# the reason it cannot have one. This list is the answer to "what breaks
# if we forget to add a row", whose honest answer was NOTHING: a table
# only checks the rows it holds, so a binding nobody wrote reads exactly
# like a binding that passed. check_closure below makes forgetting loud,
# and this is the only way to stay quiet.
#
# A REASON IS REQUIRED, and the reason has to be a fact about the struct
# rather than a note to self, because this is the one place where "not
# yet" and "never" look the same from the outside. UNTAGGED_OK in
# tools/audit.py is what happens otherwise: a bare name in an exempt set
# claims nothing, so the duplicate check it was hiding stayed quiet for
# months.
#
# INNER means the struct is a member of a struct that IS bound, so its
# size and position are already pinned by offsetof asserts in its
# parent. Those are permanent. The rest are work.
NO_ROW = {
    "sis_text_desc": "IN ROM, where a RECORDS row cannot reach, the same "
    "reason as sis_acid_node below. It is not unbound though: every "
    "descriptor cell in the $22852 run is a whole number of these "
    "twelve bytes, which is what ties the struct to the cells, and "
    "tools/romcells.py checks that for each one. A RECORDS row would "
    "have to name a single RAM cell and there is no such cell: the "
    "descriptors are seventeen separate ROM cells and the struct "
    "describes all of them.",
    # SIX ENTRIES LEFT WITH THEIR STRUCTS when the ports moved out, and
    # the check below fails on an excuse whose struct is gone: it reads
    # as a considered decision about live code when there is no live
    # code to decide about.
    #
    # TWO HAVE COME BACK, each with the routine that needed it:
    # sis_spawn_node with $15DB6's reader and sis_acid_node with
    # $1D1EC's, and both are below again. sis_rec_head will not - it was
    # never Atari's, it was the prefix type five kinds embedded so they
    # could share one C signature, and $1778E's port went to
    # struct sis_acid_rec rather than revive it. sis_extent_head,
    # sis_clock and sis_plane_rec are still out.
    "sis_acid_node": "INNER: one node of the chain an acid pool's path "
    "points into, the same shape of reason as sis_spawn_node below. It "
    "is in ROM, where a RECORDS row cannot reach, and no port names the "
    "region by address: $1D1EC arrives through the record's +$2C and "
    "rewrites it from +$30, so every reader comes in through a record "
    "field. src/mobrec.h carries the level 6 blocks that fix the "
    "four-byte stride and the three sign extensions that fix the types",
    "sis_spawn_entry": "INNER: the spawn table's element",
    "sis_frame": "INNER: one animation frame inside a record's anim",
    "sis_spawn_node": "INNER: one node of the graph a marble record's "
    "path points into, and the same shape of reason as sis_waypoint "
    "below: it is in ROM, where a RECORDS row cannot reach, and no port "
    "names the region by address. $15DB6 reads it through +$6E and "
    "$160AE rewrites +$6E from +$72, so every reader arrives through a "
    "record field. src/mobrec.h carries the evidence that the two "
    "routines fix every byte of it",
    "sis_waypoint": "INNER: one stop on the chain an actor record's path "
    "points into, the same shape of reason as sis_frame above. It is also "
    "in ROM, and a RECORDS row is for a RAM array reached from one of "
    "Atari's extent tables; no port reads this region by address, every "
    "reader following +$4A or +$4E, so it gets no cell either. "
    "src/mobrec.h carries the extent evidence",
    "sis_plane": (
        "IT HAS A CELL AND THE CELL IS IN ROM, which a RECORDS row cannot "
        "be: that row is for a RAM array reached from one of Atari's "
        "extent tables, and these planes are reached only through "
        "sis_planetab and only by $1CD00. A CELL_VARS entry is barred for "
        "the same reason, an extern at a ROM address not being linkable, "
        "so the binding is an assert instead: src/heightfield.h holds "
        "SIS_PLANES_LEN == 16 * sizeof(struct sis_plane), which fails if "
        "either the cell's extent or the struct's layout moves."
    ),
    "sis_oridesc": "INNER: one of the four segment descriptors at a slot's "
    "+$A4, pinned by sis_player_rec's own offsetof assert on ori",
    "sis_chase_step": (
        "THE SCRIPT IS IN ROM AND THE CURSOR IS THE ONLY HANDLE ON IT. "
        "sis_chasecur holds a long pointing at the current waypoint, and "
        "$1815A advances that long rather than indexing a base, so there "
        "is no cell for the array: a RECORDS row would have to name one "
        "script and the cursor walks whichever one attract started. "
        "sis_chasecur's CELL_VARS entry carries the type, which is what "
        "binds the layout to something this map does name."
    ),
    "sis_strip_rec": (
        "NO SINGLE CELL HOLDS THESE, for the reason struct "
        "sis_script_entry has none either: the records sit in the level "
        "blob at the "
        "address that level's header carries at +$1C, which is $02BFD2 "
        "for level 1 and $02DF1A for level 5. A RECORDS row would have to "
        "name one level's table and would then be wrong about the other "
        "five. The binding is sis_level_header's own runs_ptr field, "
        "which every reader arrives through: $1A4D0 re-reads it at the "
        "top of every band and strides it by eight."
    ),
    "sis_tilegroup": "OVERLAYS A BUFFER THE CALLER OWNS: $1AA38 is handed "
    "the first group as its third argument, and $1A5A2 strides whole rows "
    "of twenty-two through a base this map does not name, so there is no "
    "cell for the struct to bind to",
    "sis_drift_rec": "OVERLAY: the ten-byte drifting marbles $26F3E's type "
    "$2C arm and $18DCA both read at $400A9C, which is sis_driverec's base "
    "on a $56 stride. Two layouts over one region, so a row of its own "
    "would need a second cell there and the overlap check is flat - and "
    "rightly, because a cell per reading is how a region ends up with two "
    "lengths and no authority. The larger reading keeps the cell and this "
    "struct takes SIS_DRIVEREC_ADDR as its base; src/mobrec.h carries the "
    "stride evidence and the `mulu.w #$a` that settles it",
    "sis_crossing": "MIGRATED: tools/romdata.py emits the six per-level "
    "boundary lists as C arrays in atari-assets/romdata_crossing.h and "
    "crossing.c reads sis_crossing[level]. The same shape of reason as "
    "sis_respawn_pt below, and for the same directory-of-six-lists shape "
    "of data: a C array needs no address",
    "sis_respawn_pt": "MIGRATED: tools/romdata.py emits the six lists as C "
    "arrays in atari-assets/romdata_respawn.h and respawn.c reads "
    "sis_respawntab[level]. A C array needs no address, so no cell "
    "survives the migration by design - that is the point of doing it",
    "sis_script_entry": "MIGRATED: tools/scriptgen.py emits the six per-level "
    "spawn lists as C arrays in atari-assets/romdata_script.h and the port "
    "reaches them through sis_script_levels[level], so the $1DEC0 directory "
    "and the lists it points at both stop being addresses. Same reason as "
    "sis_respawn_pt above",
    "sis_sight_ent": "MIGRATED: tools/romdata.py emits the 36 per-column "
    "terrain lists as C arrays in atari-assets/romdata_sightcol.h and the "
    "port reaches them through sis_sightcol[column][level], so neither the "
    "$1EA2A pointer table nor the six-word offset header inside each block "
    "survives as an address. THIS TABLE WAS CARRIED AS 36 POINTERS FIRST, "
    "which is the shape that made the migration worth doing: the five-word "
    "stride is this struct, and dereferencing a carried address would have "
    "left every host fixture reading through sis_host_image. Same reason as "
    "sis_respawn_pt above",
    "sis_sight_tri": "INNER: an array inside three other records and nowhere "
    "else, at the player's +$38, the actor record's +$2C and the $0F record's "
    "+$26, each of which has its own row. $264AA reaches them through "
    "sis_sightcur, which does have a cell, and that cell is the only address "
    "involved: the buffers themselves are fields",
    "sis_mob_head": "INNER: the first $18 bytes of eight other records, each "
    "of which has its own row, and no array of them exists anywhere to point "
    "a cell at. IT IS NOT sis_rec_head COMING BACK, and the note at the head "
    "of this table is about the other shape: that one was EMBEDDED, five "
    "records holding it as their first member so they could share a "
    "signature, which moved every field access through it and made the "
    "records unreadable as Atari laid them out. This one is an OVERLAY. "
    "Nothing embeds it, every record keeps its own fields and its own "
    "offsets, and the only thing it is used for is the parameter type of "
    "$264AA, whose three callers hand it a player record ($1281C), an actor "
    "record ($150D0 via $1493C's four at $401302) and a third from $19E42. "
    "The ROM reads +$C and +$10 out of all three with one pair of "
    "instructions before it branches on the mode, so Atari's source had one "
    "expression there with one type; what that type was called is not "
    "recoverable, but that it existed is. SIS_MOB_HEAD_AGREES is what keeps "
    "it honest, and it fails on a pos_y/ground swap in any of the eight",
    "sis_attract_marble": "OVERLAY: ten-byte records $18CD2 writes and $18DCA walks, "
    "at sis_driverec's base, which already has a row for the 25 drive records "
    "on a $56 stride. The region carries a third view as well, the terrain "
    "grid at a stride of $B0 that $1A452 and $1A5E4 establish, and Atari "
    "reuses it between scenes on purpose. NO CELL CAN BE SIZED BY THIS "
    "STRUCT: $866 does not divide by ten, and the walk is bounded by "
    "sis_attract_count rather than by the region, so a count here would be the "
    "port's invention and not the ROM's. Same shape of reason as "
    "sis_mob_head above, an overlay rather than an embedding, but for a "
    "different reason: that one has no array anywhere, this one has an array "
    "whose extent is a byte in RAM",
    "sis_drawreq": "REACHED ONLY THROUGH A POINTER, so there is no address "
    "to bind: $13334 posts one from a drive record's +$3E and $1344C reads it "
    "back out of sis_draw_frame with `movea.l`. The record itself lives "
    "wherever the script that queued it put it, which differs per request and "
    "per level, and nothing walks an array of them. The two offsetof asserts "
    "in mobrec.h are what pin the layout, and diff_1344c.rhai stages one at "
    "an address of its own choosing - which is the point: any address works, "
    "so no cell can claim it",
    "sis_script_stream": "MIGRATED: the whole $1D40C..$1DEC0 script region is "
    "one C object, emitted by tools/scriptgen.py and checked byte for byte "
    "by `make check-scriptdata`. Its three internal jumps are real pointers "
    "the linker resolves rather than addresses anything states, which is "
    "what the migration buys",
}

# DEFERRED, NOT EXEMPT, and kept apart from NO_ROW above on purpose.
#
# Every entry here is a struct that SHOULD have a row and cannot get one
# yet, with the missing fact named. Two lists rather than one because a
# permanent reason and an unfinished job are indistinguishable once they
# share a dict, and the moment they do, the list stops being read: that
# is how UNTAGGED_OK went from four considered exceptions to the place
# duplicate ports hid.
#
# The count prints on every run, so this shrinking is visible and
# standing still is visible too. An entry comes out by gaining a row,
# never by being moved up into NO_ROW.
#
# IT IS EMPTY, AND IT WAS NOT. Six structs sat here, each with a reason
# written from the shape of the problem rather than from the code, and
# checking them against the code moved every one into NO_ROW: none was
# unfinished work and all six had a structural reason a row cannot
# exist. The guesses were not close. sis_clock was "it may be a stack
# frame" when records.h says two lines up that it is embedded at +$6A of
# every animation record. sis_disp_pub was "the cell has not been
# identified" when the cell is sis_dispblock, which now has a row, and
# records.h says outright that the struct models our port. sis_spawn_point
# was a DEAD DUPLICATE of sis_respawn_pt - the same four bytes of the
# same $1EF1A table, no users anywhere, and the two names are the same
# two words in the other order.
#
# The lesson is the one this whole table exists for, turned on itself: a
# plausible reason written next to a real check reads as checked. Keep
# this list empty where the truth is "cannot", and put a fact in it, not
# a theory, where the truth is "not yet".
UNBOUND: dict[str, str] = {}


def check_records():
    """Each RECORDS row against the cells it claims, before anything is
    written. What the compiler cannot see is settled here; the stride
    against src/records.h's sizeof is the one part that needs C, and
    emit_recmap writes that assert out."""
    cells = {name: (addr, length) for name, addr, length, _, _ in CELLS}
    kinds = {name: kind for name, _, _, kind, _ in CELLS}
    seen = set()
    for tag, ram, _struct, count, tab, _ in RECORDS:
        if ram in seen:
            fail(f"{ram} has two RECORDS rows")
        seen.add(ram)
        if ram not in cells:
            fail(f"a RECORDS row names {ram}, which is not a cell")
        if kinds[ram] != RAM:
            fail(f"{ram} is a {kinds[ram]} cell and a record array must be RAM")
        if count < 1:
            fail(f"{ram} claims {count} records")
        if tag is not None and not 0 <= tag <= TYPE_TAG_MAX:
            fail(f"{ram} claims type tag {tag:#x}, which is not a byte")
        length = cells[ram][1]
        if length % count:
            # The stride would not be a whole number, so one of the two
            # is wrong and the emitted sizeof assert could not even be
            # written. Which one it is takes the pointer table below.
            fail(
                f"{ram} is {length} bytes and claims {count} records, "
                f"which is not a whole stride"
            )
        if tab is None:
            continue
        if tab not in cells:
            fail(f"{ram} names the pointer table {tab}, which is not a cell")
        if kinds[tab] != ROM:
            fail(
                f"{ram} names {tab} as its pointer table and that cell is "
                f"{kinds[tab]}, not ROM - a record array is reached from "
                f"Atari's table, not from one of ours"
            )
        tab_len = cells[tab][1]
        if tab_len != count * RECPTR_SIZE:
            fail(
                f"{ram} claims {count} records and {tab} is {tab_len} bytes, "
                f"which is {tab_len / RECPTR_SIZE:g} pointers"
            )


def check_closure():
    """That no struct mirroring Atari's layout was left out of the table.

    WHAT THIS IS FOR. Every other check here reads a row and tests it,
    so the one thing none of them can see is a row that was never
    written: discover a record type, add the struct, forget the binding,
    and the build is as green as if you had added it. That is the same
    hole UNTAGGED_OK left in make audit, and it is the reason a map that
    checks itself is not the same as a map that is complete.

    THE TRIGGER IS THE SIZE ASSERT, not the struct definition, and the
    distinction is what keeps this honest. A struct carrying
    `SIS_CT_ASSERT(sizeof(struct x) == $42)` is claiming that ATARI'S
    data dictates its size - the number came off the ROM. A struct we
    invented for the port has no such number to assert, so it is not
    making the claim and is not asked to account for itself.

    NAME THE EDIT THAT MAKES IT FAIL: add a struct with a size assert to
    any src/*.h, and this fires until the struct either gets a RECORDS
    row or gets a NO_ROW reason.
    """
    import re

    bound = {struct for _, _, struct, _, _, _ in RECORDS}
    pattern = re.compile(r"sizeof\(struct (sis_\w+)\)\s*==\s*(0x[0-9A-Fa-f]+|\d+)")
    found = {}
    for fn in sorted(os.listdir(SRC)):
        if not fn.endswith(".h"):
            continue
        with open(os.path.join(SRC, fn), encoding="utf-8") as fh:
            for n, line in enumerate(fh, 1):
                m = pattern.search(line)
                if m:
                    found.setdefault(m.group(1), (fn, n, int(m.group(2), 0)))
    overlap = (set(NO_ROW) | set(UNBOUND)) & bound
    if overlap:
        fail(
            f"{', '.join(sorted(overlap))} has a RECORDS row AND an excuse "
            f"- one of the two is stale, and together they say nothing"
        )
    both = set(NO_ROW) & set(UNBOUND)
    if both:
        fail(
            f"{', '.join(sorted(both))} is in NO_ROW and UNBOUND at once, "
            f"so it is permanently exempt and unfinished at the same time"
        )
    for struct, (fn, line, size) in sorted(found.items()):
        if struct not in bound and struct not in NO_ROW and struct not in UNBOUND:
            fail(
                f"src/{fn}:{line} asserts sizeof(struct {struct}) == "
                f"${size:X}, so it mirrors Atari's layout, and nothing "
                f"binds it to a cell. Give it a RECORDS row, or say why it "
                f"cannot have one: NO_ROW if that is permanent, UNBOUND "
                f"with the missing fact if it is not"
            )
    # An excuse for a struct that no longer exists is worse than no
    # excuse: it reads as a considered decision about live code.
    for struct in sorted(set(NO_ROW) | set(UNBOUND)):
        if struct not in found:
            fail(
                f"{struct} is excused from a row and no src/*.h asserts a "
                f"size for it - the struct went away and its excuse "
                f"outlived it"
            )
    return len(UNBOUND)


def check_romdata():
    """Each ROMDATA row's width times its count against the cell's length.

    Python's check and not C's, deliberately: the widths are fixed by
    ROMDATA_WIDTH above, so this script already knows everything an
    assert would, and a generated C assert comparing two numbers this
    function compared first would be the restatement AGENTS.md warns
    about. What C gets is the COUNT, so a walk can be bounded by the map
    instead of by a literal.

    NAME THE EDIT THAT MAKES IT FAIL: change a cell's length in CELLS
    without changing the count here, or the count without the length.
    That is the sis_driverec error exactly, which stood for months.
    """
    cells = {name: (addr, length) for name, addr, length, _, _ in CELLS}
    kinds = {name: kind for name, _, _, kind, _ in CELLS}
    bound = {tab for *_, tab, _ in RECORDS if tab}
    seen = set()
    for name, ctype, count, _ in ROMDATA:
        if name in seen:
            fail(f"{name} has two ROMDATA rows")
        seen.add(name)
        if name not in cells:
            fail(f"a ROMDATA row names {name}, which is not a cell")
        if kinds[name] != ROM:
            fail(f"{name} is a {kinds[name]} cell and ROMDATA covers ROM")
        if name in bound:
            fail(
                f"{name} is a RECORDS row's pointer table, which already "
                f"binds its extent - a ROMDATA row would claim it twice"
            )
        if ctype not in ROMDATA_WIDTH:
            fail(
                f"{name} claims element type {ctype}, which is not in "
                f"ROMDATA_WIDTH - add it there with its width, or fix it"
            )
        if count < 1:
            fail(f"{name} claims {count} elements")
        width = ROMDATA_WIDTH[ctype]
        length = cells[name][1]
        if width * count != length:
            fail(
                f"{name} is {length} bytes and claims {count} x {ctype} "
                f"({width * count} bytes)"
            )


def check_ported_romdata():
    """That every PORTED_ROMDATA key is a ROM table this script counts.

    The emitted declaration spells its bound <CELL>_COUNT, which only
    exists for a cell with a ROMDATA row. Naming a cell without one, or
    misspelling it, would emit C referring to a macro nobody defines -
    which the preprocessor reads as 0 and turns into a zero-length
    array, not an error anybody can read.

    NAME THE EDIT THAT MAKES IT FAIL: add a key for a cell with no
    ROMDATA row, or typo an existing one.
    """
    typed = {n for n, _, _, _ in ROMDATA}
    for cell, (ours, _prov) in sorted(PORTED_ROMDATA.items()):
        if cell not in typed:
            fail(
                f"PORTED_ROMDATA says {cell} is carried by {ours}, but "
                f"{cell} has no ROMDATA row, so {cell.upper()}_COUNT is "
                f"never defined and the emitted declaration would bind "
                f"{ours} to a zero-length array"
            )
    return len(PORTED_ROMDATA)


# PHOSPHOR SCRIPTS ALLOWED TO SPELL A CONVERTED CELL ANYWAY, keyed by
# (script, cell) with the reason. EMPTY IS THE RIGHT STATE and it is the
# state the tree is in; an entry here is a decision somebody made, not a
# place to put a failing check.
#
# The shape that will need one: a row whose table is built before the
# ELF is loaded, where the routine only stores what it is handed and a
# literal measures the same work.
RHAI_CONVERTED_OK: dict[tuple[str, str], str] = {
    ("diff_11b18.rhai", "sis_advancedesc"): (
        "the stock leg runs Atari's $11B18, which registers "
        "Atari's descriptor; the ported leg resolves ours from "
        "the ELF beside it"
    ),
    ("diff_11b18.rhai", "sis_ranksdesc"): "the other half of that pair",
    ("diff_11b18.rhai", "sis_overstr"): (
        "the side label's target, resolved from the ELF on the ported "
        "leg beside the two descriptors and spelled as Atari's $22E9E "
        "on the stock one"
    ),
    ("diff_16a20.rhai", "sis_overstr"): (
        "the game-over panel's five lines, resolved per leg by strp(): "
        "the literal is the STOCK leg's base and the ported leg reads "
        "sis_overstr out of the ELF"
    ),
    ("diff_16a20.rhai", "sis_readystr"): "the countdown's three, the same way",
    ("cycles_planted.rhai", "sis_hiroller"): (
        "a COST row, not a comparison of content: it hands ONE argument "
        "to Atari's $286B0 and to our shim and compares cycles, and the "
        "only argument-dependent cost is the string's length. Atari's "
        "leg can only dereference Atari's cell, and what holds the two "
        "strings the same length is romcells.py's check_strtabs, which "
        "compares the characters our pointer reaches against the ones "
        "Atari's reaches"
    ),
}


def check_converted():
    """That every CONVERTED name is a cell, and none is still read.

    A typo here is silent in the worst way: the name matches no cell, so
    nothing is suppressed, the macro is emitted as before and the guard
    this set exists to be simply is not there.

    NAME THE EDIT THAT MAKES IT FAIL: misspell a name in CONVERTED, or
    retire a cell that is still listed in it.
    """
    names = {c[0] for c in CELLS}
    for name in sorted(CONVERTED):
        if name not in names:
            fail(
                f"CONVERTED names {name}, which is not a cell, so no "
                f"macro is suppressed and src/ can still reach it"
            )
    return len(CONVERTED)


def converted_spellings(path, spans):
    """Every place one phosphor script spells a converted cell.

    Split out of check_converted_rhai to keep each side readable; the
    reasoning lives there.
    """
    import re

    out = []
    with open(os.path.join(SCRIPT_DIR, path), encoding="utf-8") as fh:
        body = fh.read()
    for lineno, raw in enumerate(body.splitlines(), 1):
        # COMMENTS ARE NOT CODE, and these scripts explain themselves by
        # address constantly. A header saying the routine indexes $23C04
        # is documentation, not an answer key.
        code = raw.split("//", 1)[0]
        for m in re.finditer(r"\b0[xX]([0-9A-Fa-f]+)\b", code):
            val = int(m.group(1), 16)
            for name, lo, hi in spans:
                if lo <= val < hi:
                    out.append((lineno, f"0x{val:X}", name, val))
        for m in re.finditer(r"\bAT\.(\w+)\b(?!\s*\()", code):
            if m.group(1) in CONVERTED:
                out.append((lineno, f"AT.{m.group(1)}", m.group(1), None))
        # THE THIRD SPELLING, AND THE ONE THAT COST A GATE RUN. An
        # answer key is a STRING, and the log it is compared against
        # writes addresses as bare lowercase hex: "str 22e96 c13 r18".
        # No 0x, so neither pass above sees it. diff_16a20 and
        # diff_11b18 both keyed panel pointers that way and went on
        # agreeing with memmap while disagreeing with the port.
        for s in re.finditer(r'"([^"\\]*)"', code):
            for m in re.finditer(r"\b([0-9a-fA-F]{4,6})\b", s.group(1)):
                val = int(m.group(1), 16)
                for name, lo, hi in spans:
                    if lo <= val < hi:
                        out.append((lineno, m.group(1), name, val))
    return out


# Where a script may read a carried POINTER table anyway, and why.
#
# THE ONE LEGITIMATE READ IS A REBASING. Atari's table holds an address
# in Atari's image; subtract the object's base and what is left is an
# OFFSET, which is the same number in both images and can be added to
# our array's address. diff_186ac does exactly that and says so. A
# value compared DIRECTLY against what the port stores is the mistake
# this guard exists for.
#
# AN ENTRY COVERS THE WHOLE FILE for that cell, which is weaker than
# the base-only rule check_converted_rhai uses: a rebasing reads
# base + i * 4 and so cannot be pinned to one address. The reason has
# to say why every spelling in that file is a rebasing.
RHAI_POINTER_TABLE_OK: dict[tuple[str, str], str] = {
    ("diff_2637a.rhai", "sis_respawntab"): (
        "the model walks ATARI'S OWN LIST through Atari's pointer to "
        "build the expected x, y and class, which is reading content "
        "and not an address: our sis_respawnpts<n> carry the same bytes "
        "transcribed, so the same walk gives the same answer and no "
        "address is ever compared"
    ),
    ("diff_186ac.rhai", "sis_enemy_delaysel"): (
        "both arms are read to recover an offset into "
        "sis_enemy_delaypick, which $243F6 and $243E6 name relative to "
        "$24326; the fixture subtracts that base and adds ours, so the "
        "offset is the shared fact and neither address is compared"
    ),
}


def pointer_table_cells():
    """Carried cells whose C declaration is an array of POINTERS.

    DERIVED FROM src/romdata.h AND NOT LISTED HERE, so a table carried
    tomorrow is covered without anyone remembering to add it. The
    pattern is the declaration's own shape: `*const <name>[`.
    """
    import re

    path = os.path.join(
        os.path.dirname(os.path.abspath(__file__)),
        "..",
        "src",
        "romdata.h",
    )
    with open(path, encoding="utf-8") as fh:
        body = " ".join(fh.read().split())
    return {m.group(1) for m in re.finditer(r"\*const (\w+)\[", body)}


def check_pointer_table_rhai():
    """That no phosphor script reads a carried table OF POINTERS.

    THE THIRD TIME THIS CLASS HAS COST A ROW. A content table is
    different: a fixture reading Atari's sine bytes to derive an
    expected value is doing the right thing, and 64 reads across the
    scripts do exactly that. A POINTER table holds nothing but Atari
    addresses, and our code never produces one, so a value read out of
    it can only be compared with something that cannot equal it.
    diff_11452 derived the expected chase cursor from $1D364 and broke
    the moment the scripts were carried.

    WHICH CELLS THOSE ARE IS DERIVED, from the `*const <name>[` in
    src/romdata.h. A table carried later is covered on the day it is
    declared, which is the point: a list here would need remembering.

    NAME THE EDIT THAT MAKES IT FAIL: put
    `h::rd32(m, 0x1D364 + 4)` back into diff_11452.rhai in place of
    SYM_CHASE1, or read 0x1F1B4 anywhere.
    """
    import re

    names = pointer_table_cells()
    spans = []
    for nm, lo, ln, _, _ in CELLS:
        if nm in names:
            spans.append((nm, lo, lo + (ln if ln else 1)))
    if not spans:
        fail(
            "memmap found no carried pointer tables in src/romdata.h, so "
            "this check is watching nothing; the declaration pattern "
            "`*const <name>[` must have changed"
        )
    seen = set()
    for path in sorted(os.listdir(SCRIPT_DIR)):
        if not path.endswith(".rhai"):
            continue
        with open(os.path.join(SCRIPT_DIR, path), encoding="utf-8") as fh:
            body = fh.read()
        for lineno, raw in enumerate(body.splitlines(), 1):
            code = raw.split("//", 1)[0]
            for m in re.finditer(r"\b0[xX]([0-9A-Fa-f]+)\b", code):
                val = int(m.group(1), 16)
                for name, lo, hi in spans:
                    if lo <= val < hi:
                        if (path, name) in RHAI_POINTER_TABLE_OK:
                            seen.add((path, name))
                            continue
                        fail(
                            f"tests/phosphor/{path}:{lineno} spells "
                            f"0x{val:X}, which is inside {name}, a carried "
                            f"table OF POINTERS. Every long in it is an "
                            f"Atari address our code does not produce, so "
                            f"nothing read from it can be compared with "
                            f"what the port stores. Resolve the target's "
                            f"symbol from the ELF instead"
                        )
    # A STALE ENTRY IS A HOLE, the same as in check_converted_rhai: it
    # permits a spelling nobody writes any more, so the next one to
    # appear in that file passes unremarked.
    for key in RHAI_POINTER_TABLE_OK:
        if key not in seen:
            fail(
                f"RHAI_POINTER_TABLE_OK permits {key[1]} in {key[0]} and "
                f"that file does not spell it any more; drop the entry"
            )


def check_carried_rhai_pokes():
    """That no phosphor script POKES a table our code carries.

    THE DIFFERENCE FROM check_converted_rhai IS THE DIRECTION. A
    CONVERTED cell has no _ADDR macro at all, so naming it is barred
    outright. A PORTED_ROMDATA cell keeps its macro, because
    romdata.py's CT_ASSERTs need it, and a fixture READING Atari's
    bytes at that address to derive an expected value is exactly
    right: that is where the answer key comes from. 64 reads across
    the scripts do it today and all of them are fine.

    A POKE IS THE OPPOSITE CLAIM. Our code reads the C array, so a
    byte written into Atari's copy lands where nothing looks: the
    vector either stages a value the routine never sees, or passes
    while asking nothing. diff_16ec6 poked both access tables at
    $239A0 and diff_1a444 poked sis_terrainbank at $24994, and both
    survived every targeted test and one whole gate run before failing
    in the next, because the leg that runs them stops at the first row
    that throws.

    WHAT THIS CANNOT SEE is a poke through a helper whose name holds
    neither "poke" nor "write". rpoke16 is covered by the "poke" in
    it; a helper called `put16` would not be, and the honest statement
    is that this bars the spellings the scripts actually use rather
    than every spelling possible.

    NAME THE EDIT THAT MAKES IT FAIL: put `m.poke(0, 0x24994, 0xFF)`
    back into diff_1a444.rhai's K5 in place of the SYM_TBANK poke, or
    spell 0x239A0 in diff_16ec6's rpoke16 calls again.
    """
    import re

    spans = []
    for nm, lo, ln, _, _ in CELLS:
        if nm in PORTED_ROMDATA and nm not in CONVERTED:
            spans.append((nm, lo, lo + (ln if ln else 1)))
    writer = re.compile(r"\b\w*(poke|write)\w*\s*\(")
    for path in sorted(os.listdir(SCRIPT_DIR)):
        if not path.endswith(".rhai"):
            continue
        with open(os.path.join(SCRIPT_DIR, path), encoding="utf-8") as fh:
            body = fh.read()
        for lineno, raw in enumerate(body.splitlines(), 1):
            code = raw.split("//", 1)[0]
            if not writer.search(code):
                continue
            for m in re.finditer(r"\b0[xX]([0-9A-Fa-f]+)\b", code):
                val = int(m.group(1), 16)
                for name, lo, hi in spans:
                    if lo <= val < hi:
                        fail(
                            f"tests/phosphor/{path}:{lineno} pokes "
                            f"0x{val:X}, which is inside {name}, a table "
                            f"our code CARRIES. The port reads the C "
                            f"array, so this byte lands where nothing "
                            f"looks. Resolve the symbol from the ELF and "
                            f"poke ours; reading Atari's bytes here to "
                            f"derive the expected value is still fine"
                        )


# tests/, for the host-side C tests. tests/phosphor is SCRIPT_DIR above.
HOST_TEST_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests")


def carried_rom_macros():
    """Every SIS_*_ADDR macro naming a ROM cell our own C defines.

    Split out of check_carried_host_tests to keep that function under
    the branch cap; the reasoning for the criterion is inline below.
    """
    import re

    # CARRIED IS WIDER THAN PORTED_ROMDATA, and narrowing it to that set
    # is how the first cut of this check passed the very bug it was
    # written for. sis_extab_t0f is in RECORD_TABLES_CARRIED and
    # sis_marbspawn in neither set, yet src/ defines both as C arrays
    # and reads them as sis_extab_t0f[first] and
    # sis_marbspawn[sis_level]. What matters to a host test is whether
    # our code has an object of that name at all, so the declaration in
    # src/ is the question, and the three sets only shortcut it.
    declared = set()
    srcdir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
    decl = re.compile(r"\b(sis_\w+)\s*(?:\[|;|\)|=)")
    for fn in sorted(os.listdir(srcdir)):
        if not (fn.endswith(".h") or fn.endswith(".c")):
            continue
        with open(os.path.join(srcdir, fn), encoding="utf-8") as fh:
            for raw in fh:
                if "extern" not in raw and "const " not in raw:
                    continue
                declared.update(decl.findall(raw))
    out = {}
    for nm, _lo, _ln, kind, _ in CELLS:
        if kind != "ROM" or nm in CONVERTED:
            continue
        ours = PORTED_ROMDATA.get(nm)
        if ours is not None:
            ours = ours[0] if isinstance(ours, (tuple, list)) else ours
        elif nm in RECORD_TABLES_CARRIED or nm in declared:
            ours = nm
        else:
            continue
        tail = nm[len("sis_") :].upper()
        out[f"SIS_{tail}_ADDR"] = (nm, ours)
    return out


def check_carried_host_tests():
    """That no host test reaches a carried cell by its address.

    WHY THE RHAI POKE GUARD IS NOT ENOUGH. check_carried_rhai_pokes bars
    this for phosphor scripts and its reasoning stops at
    tests/phosphor/. A host test has an `image[]` of its own, and
    naming Atari's address in it is the same mistake with none of the
    same excuses: a script on romset-mod can at least READ Atari's
    genuine bytes there to derive an answer key, which that guard's own
    note calls exactly right, but a host test's image holds only what
    the test itself staged, so a carried cell's address reads back the
    test's own poke or a zero.

    THREE TESTS DID IT, and none of them noticed. test_birds staged ten
    longs at SIS_EXTAB_T0F_ADDR, test_marble level 3's directory long at
    SIS_MARBSPAWN_ADDR, test_gamestate the start byte at
    SIS_STARTLEVEL_ADDR. src/ reads sis_extab_t0f[], sis_marbspawn[] and
    sis_startlevel[0], all C arrays, so every one of those writes landed
    where nothing looks: each test passed unchanged with 0xDEADBEEF
    staged in place of the value. In test_birds and test_marble that
    write was wr32's only caller, so removing it left the helper unused
    and -Werror found the rest. test_gamestate's own note had already
    retired the negative twin of its poke for reaching nothing.

    WHAT THIS CANNOT SEE is a bare 0x1EFF6 in place of the macro.
    Matching hex by value was tried and is not worth it here: these
    tests write 0x10000 for a velocity of one and 0x22000 for a length,
    both of which land inside a carried cell by arithmetic coincidence,
    so the value pass reports four of those for every real hit. The
    macro is the spelling the tests actually use.

    NAME THE EDIT THAT MAKES IT FAIL: put the
    `wr32(SIS_EXTAB_T0F_ADDR + (uint32_t)i * 4u, ...)` loop back into
    test_birds.c's stage_extab, or the `at_put16(SIS_STARTLEVEL_ADDR,
    0x0000u)` back above test_gamestate.c's state 5 step.
    """
    import re

    carried = carried_rom_macros()
    mac = re.compile(r"\bSIS_[A-Z0-9_]+_ADDR\b")
    names = sorted(os.listdir(HOST_TEST_DIR))
    for path in names:
        if not (path.endswith(".c") or path.endswith(".h")):
            continue
        with open(os.path.join(HOST_TEST_DIR, path), encoding="utf-8") as fh:
            body = fh.read()
        # A COMMENT SPANS LINES HERE. These files explain themselves in
        # block comments that name the very macros this bars, including
        # the note retiring one of them, so stripping only a leading /*
        # reports the explanation as the offence.
        code = re.sub(
            r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), body, flags=re.S
        )
        for lineno, raw in enumerate(code.splitlines(), 1):
            line = raw.split("//", 1)[0]
            for m in mac.finditer(line):
                hit = carried.get(m.group(0))
                if hit is None:
                    continue
                cell, ours = hit
                # The carrier often has the cell's own name, and saying
                # it twice reads as a tautology rather than a fact.
                as_what = "a C array of that name" if ours == cell else f"{ours}"
                fail(
                    f"tests/{path}:{lineno} spells {m.group(0)}, the "
                    f"address of {cell}, which our code carries as "
                    f"{as_what}. A host test's image holds only what it "
                    f"staged there, and the port reads the C array, so "
                    f"this reaches nothing either way: name {ours} "
                    f"instead"
                )


def check_converted_rhai():
    """That no phosphor script keys an answer on a CONVERTED cell.

    WHY THE NAMED CHECK ABOVE IS NOT ENOUGH. check_rhai_names covers
    AT.<name>; it cannot see a bare 0x23C04. That is the spelling which
    actually broke: diff_1815a asserted the chase sound came from
    $242AA, the port started handing out &sis_chasetextdir[n] instead,
    and the mismatch surfaced six minutes into a gate run rather than
    here. For a converted cell our code does not produce Atari's
    address at all, so a literal in that range either compares two
    things that can never be equal or passes while asking nothing.

    THREE SPELLINGS, one rule. A converted cell is barred as a
    literal, as AT.<name> and as bare hex inside an answer-key string;
    reading Atari's bytes to derive expected CONTENT is still fine, it
    just has to be a decision in RHAI_CONVERTED_OK.

    AN EXEMPTION IS FOR THE CELL'S BASE AND NOT FOR ITS INSIDES. A
    two-leg fixture needs to name Atari's array somewhere, so the base
    is permitted once a reason is recorded; an address PART WAY INTO
    the cell is a different claim, because it names an entry that only
    the stock leg can produce. diff_11b18 held $22E9E, which is
    sis_overstr entry 4, and the per-file exemption would have waved it
    through forever; it spells the base plus the offset now, and both
    legs add the same $10.

    NAME THE EDIT THAT MAKES IT FAIL: put `h::rd32(m, 0x23C04 + 4)`
    back into diff_28232.rhai in place of the sis_coinrule lookup,
    write AT.sis_roundhud in any script, or put `"str 22e96"` back into
    diff_16a20.rhai where it builds that string from k.blank.
    """
    spans = []
    base_of = {}
    for nm, lo, ln, _, _ in CELLS:
        if nm in CONVERTED:
            spans.append((nm, lo, lo + (ln if ln else 1)))
            base_of[nm] = lo
    hits, seen = [], set()
    for path in sorted(os.listdir(SCRIPT_DIR)):
        if path.endswith(".rhai"):
            for row in converted_spellings(path, spans):
                hits.append((path,) + row)
    for path, lineno, spelling, name, val in hits:
        if (path, name) in RHAI_CONVERTED_OK and (val is None or val == base_of[name]):
            seen.add((path, name))
            continue
        fail(
            f"tests/phosphor/{path}:{lineno} spells {spelling}, which is "
            f"inside {name}, a cell declared in C. Our code does not "
            f"produce Atari's address for it, so this key cannot match "
            f"what the port now stores. Resolve the symbol from the ELF "
            f"instead, or record the reason in RHAI_CONVERTED_OK; an "
            f"entry there permits the cell's BASE and not an address "
            f"part way into it"
        )
    # A STALE ENTRY IS A HOLE. It permits a spelling nobody writes any
    # more, so the next one to appear in that file passes unremarked.
    for key in sorted(set(RHAI_CONVERTED_OK) - seen):
        fail(
            f"RHAI_CONVERTED_OK permits {key[1]} in {key[0]}, which no "
            f"longer spells it; drop the entry"
        )
    return len(spans)


def check_rhai_names():
    """That every AT.<name> a phosphor script reads is a cell here.

    WHY THIS EXISTS, and it is not hypothetical. The rhai scripts take
    the map as a plain object map and reach a cell as AT.sis_slots.
    Rhai answers a MISSING KEY WITH (), so retiring or renaming a cell
    does not break those scripts at load: each reference quietly becomes
    () and then throws `+ ((), i64)` the moment it is used in an
    address. When sis_cells was retired in favor of sis_driverec, 61
    references in tests/phosphor/routines.rhai were left behind and
    killed 59 of the 60 ab_sub rows and the same 59 ab_cycles rows.
    That is a gate reporting nothing rather than a gate passing, and it
    hid for as long as it did because make stops at the first failing
    row - so the visible symptom was one broken routine, not 59.

    NAME THE EDIT THAT MAKES IT FAIL: rename or delete any cell a
    script names, or typo a name in one. Either now fails here, with
    the file and the count, rather than at the far end of a gate run.
    """
    import re

    names = {c[0] for c in CELLS}
    bad = []
    for path in sorted(os.listdir(SCRIPT_DIR)):
        if not path.endswith(".rhai"):
            continue
        full = os.path.join(SCRIPT_DIR, path)
        with open(full, encoding="utf-8") as fh:
            text = fh.read()
        # NOT FOLLOWED BY `(`, because some scripts bind AT to a plain
        # address and call a method on it: `AT.to_hex()` in
        # oracle_null.rhai and probe_entry.rhai is rhai's integer
        # formatter, not a cell lookup, and reporting it would have made
        # this check noise on a clean tree.
        used: dict[str, int] = {}
        # The \b BEFORE the lookahead is not decoration. Without it
        # `\w+` simply backtracks until the lookahead is happy, so
        # `AT.to_hex()` matched as `AT.to_he` followed by `x` and the
        # check reported a cell nobody had ever written.
        for m in re.finditer(r"\bAT\.(\w+)\b(?!\s*\()", text):
            used[m.group(1)] = used.get(m.group(1), 0) + 1
        for name, count in sorted(used.items()):
            if name not in names:
                bad.append((path, name, count))
    for path, name, count in bad:
        fail(
            f"tests/phosphor/{path} reads AT.{name} at {count} site(s) "
            f"and no cell by that name is in the map. Rhai reads a "
            f"missing key as (), so every one of those is a silent () "
            f"until it is used as an address"
        )
    return sum(c for _, _, c in bad)


# THE CELLS A RECORD FIELD CAN POINT INTO: a frame list, a frame, a
# drawreq table or a sequence. oracle_effects.rhai translates a field
# holding one of these between the two legs, and the class is spelled
# here rather than there so one edit covers both the list and its check.
SEQ_CLASS_PREFIXES = (
    "sis_anim",
    "sis_frames_",
    "sis_mini_",
    "sis_squash_",
    "sis_bird",
    "sis_driveanim",
    "sis_drawreq_",
    "sis_enemy_seq",
    "sis_seq_",
)


def seq_class():
    """The carried cells of that class, in address order."""
    return [
        name
        for name, _a, _l, _k, _d in sorted(CELLS, key=lambda r: r[1])
        if name.startswith(SEQ_CLASS_PREFIXES) and name in PORTED_ROMDATA
    ]


def check_seq_lists():
    """oracle_effects.rhai names every carried cell a field can hold.

    THE ORACLE TRANSLATES A CARRIED POINTER by name: SEQ_SYMS holds the
    cell, seq_rom_addrs() and seq_lens() read Atari's address and the
    length out of this map, and seq_ours() resolves ours from the ELF.
    Those were three hand-kept lists paired by index, and the effects
    oracle reported 40 findings when the five drawreq tables went in at
    index 14 of one and index 19 of the others: it read exactly like a bad
    port, because the counts moved, no message mentioned ordering, and the
    row that failed was not the row that was edited. Deriving two of the
    three retired that failure mode.

    AND THE LIST IS THE WHOLE CLASS, not the rows' own needs. A field that
    holds a list nobody translated reports a relocation as a divergence,
    in whichever row happens to reach it: six gate runs in one night each
    found the next such field. Requiring the class here is what stops a
    cell carried later from quietly staying out.

    NAME THE EDIT THAT MAKES IT FAIL: carry another frame list in
    romdata.py and leave SEQ_SYMS alone, or drop a name from it.
    """
    import re

    path = os.path.join(SCRIPT_DIR, "oracle_effects.rhai")
    with open(path, encoding="utf-8") as fh:
        body = fh.read()

    m = re.search(r"const SEQ_SYMS\s*=\s*\[(.*?)\]", body, re.S)
    if not m:
        fail("oracle_effects.rhai has no SEQ_SYMS to check")
    src = "\n".join(ln.split("//", 1)[0] for ln in m.group(1).splitlines())
    syms = [x.strip().strip('"') for x in src.split(",") if x.strip()]

    want = seq_class()
    if syms != want:
        extra = [s for s in syms if s not in want]
        short = [s for s in want if s not in syms]
        if extra:
            fail(
                f"oracle_effects.rhai: SEQ_SYMS names {extra[0]}, which is "
                f"not a carried cell of the class this map defines, so "
                f"seq_ours() has no symbol to resolve it to"
            )
        if short:
            fail(
                f"oracle_effects.rhai: SEQ_SYMS is missing {short[0]}, a "
                f"carried cell a record field can point into. A field "
                f"holding it reads as a divergence in whichever row "
                f"reaches it first"
            )
        fail(
            "oracle_effects.rhai: SEQ_SYMS holds the right names in the "
            "wrong order; it is read by index beside the map's addresses "
            "and lengths, so the order is part of it"
        )


def check_legacy_counts():
    """That the bridge to records.h's hand-written counts is still whole.

    Its own function rather than a tail of check_closure, because the
    two answer different questions - that one asks whether every struct
    is accounted for, this one whether the older spelling of a count
    still exists to be bridged - and a linter counting branches is a
    reasonable place to be told so.

    NAME THE EDIT THAT MAKES IT FAIL: add a LEGACY_COUNTS entry whose
    macro no src/*.h defines. The emitted assert would compare against a
    name the preprocessor reads as 0, which fails in generated C with no
    hint of why; this catches it where the message can say what
    happened.

    EVERY src/*.h, NOT records.h. It read that one file, which was
    retired with the ports, and an unguarded open() of it crashed the
    generator rather than reporting anything. Where a count is written
    by hand is not a fact this check needs to know.
    """
    import re

    if not LEGACY_COUNTS:
        return
    rows = {ram for _, ram, _, _, _, _ in RECORDS}
    defines = set()
    for fn in sorted(os.listdir(SRC)):
        if not fn.endswith(".h"):
            continue
        with open(os.path.join(SRC, fn), encoding="utf-8") as fh:
            for line in fh:
                m = re.match(r"#define\s+(SIS_\w+_COUNT)\b", line)
                if m:
                    defines.add(m.group(1))
    for ram, macro in sorted(LEGACY_COUNTS.items()):
        if ram not in rows:
            fail(f"LEGACY_COUNTS bridges {macro} to {ram}, which has no RECORDS row")
        if macro not in defines:
            fail(
                f"LEGACY_COUNTS bridges {macro}, which no src/*.h defines "
                f"- the call sites were migrated and the bridge outlived "
                f"them, so drop the entry"
            )


# ---------------------------------------------------------------------
# THE RATCHET. Two habits this port is being cleaned of, counted per file
# so the cleanup cannot go backwards.
#
# WHY A COUNT AND NOT A BAN. There were 443 accessor calls and 9
# width guards when this went in, on 2027-01-01. A ban fails on the
# first run and would have to be
# switched off, which is how a rule becomes decoration. A count ships
# now: every existing call is grandfathered and not one more can be
# added.
#
# BOTH DIRECTIONS FAIL, which is what makes it a ratchet rather than a
# ceiling. Over the number means a call was added. UNDER it means a
# cleanup landed and the number was not lowered - that failure is the
# point, because a budget left at its old value leaves room for a new
# call to slip in under it, and the number it prints is the commit's
# receipt.
#
# A NUMBER MAY ONLY GO DOWN. Raising one is the edit this table exists
# to make visible, so a reviewer who sees one go up should ask why.
ACCESSOR_NOTE = (
    "reach the cell by the C name the map declares for it - a CELL_VARS "
    "row gives it a type, and build/recmap.h declares it - rather than by "
    "its address through the membus. On a host build the image and the "
    "named cell are DIFFERENT STORAGE, so a port that addresses a cell in "
    "one file and names it in another has two halves that cannot see each "
    "other, and a host test that pokes the image tests nothing. If this "
    "one really is a hardware address - a register, not a cell - say so "
    "in a comment beside it and raise the number deliberately"
)

WIDTH_NOTE = (
    "model the C, not the hardware: declare the pointer and dereference "
    "it, and let the compiler answer for the width on whichever target it "
    "builds for. A struct whose sizeof has to be guarded to match a cell "
    "length is the wrong declaration, not the wrong target - split it "
    "into the globals Atari's source really had, which need no guard. "
    "There is no version of this that earns a higher number"
)

ACCESSORS = (
    "SIS_AT",
    "at_b",
    "at_b_live",
    "at_put16",
    "at_put32",
    "at_put32_live",
    "at_putb",
    "at_rd16_io",
    "at_s16",
    "at_u16",
    "at_u32",
    "at_u32_live",
)


AT_BUDGET = {
    "src/bios.c": 81,
    "src/boot.c": 2,
    "src/coinage.c": 5,
    "src/diag.c": 34,
    "src/display_alpha.c": 1,
    "src/display_mob.c": 1,
    "src/display_tiles.c": 35,
    "src/framescroll.c": 17,
    "src/gameover.c": 2,
    "src/heightfield.c": 2,
    "src/initials.c": 21,
    "src/input.c": 1,
    "src/level.h": 1,
    "src/mobrec.h": 1,
    "src/pace.c": 7,
    "src/palette.c": 2,
    "src/rlink.c": 1,
    "src/rom3.c": 3,
    "src/romcall.h": 1,
    "src/score.c": 4,
    "src/script.c": 6,
    "src/selftest.c": 2,
    "src/slapstic.c": 4,
    "src/sysctl.c": 8,
    "src/text.c": 9,
    "src/trackball.c": 1,
    "src/upload.c": 17,
    "tests/test_boot.c": 4,
    "tests/test_playerstate.c": 2,
    "tests/test_proxwalk.c": 1,
    "tests/test_setup.c": 5,
    "tests/test_strip.c": 4,
}


WIDTH_BUDGET = {
    "src/mobrec.h": 7,
    "src/romabi.h": 1,
    "src/scriptdata.h": 1,
}


def budget_counts(pattern, skip=frozenset()):
    """{path: count} for every src/ and tests/ C file `pattern` hits.

    tests/phosphor is walked past deliberately: those are .rhai, and
    check_carried_rhai_pokes already answers for them.
    """
    found = {}
    for sub in (SRC, TESTS):
        for dirpath, dirnames, filenames in os.walk(sub):
            dirnames[:] = [d for d in dirnames if d != "phosphor"]
            for fn in sorted(filenames):
                if not fn.endswith((".c", ".h")):
                    continue
                full = os.path.join(dirpath, fn)
                rel = os.path.relpath(full, ROOT).replace(os.sep, "/")
                if rel in skip:
                    continue
                with open(full, encoding="utf-8") as fh:
                    n = len(pattern.findall(fh.read()))
                if n:
                    found[rel] = n
    return found


def compare_budget(table, found, label, note):
    """That `found` matches `table` exactly, and say which way it went.

    `note` carries its own advice for going over, because the two
    budgets excuse different things: an accessor call may genuinely be a
    hardware address, and a width guard never is.
    """
    for rel in sorted(set(table) | set(found)):
        want = table.get(rel, 0)
        got = found.get(rel, 0)
        if got == want:
            continue
        if got > want:
            fail(f"{rel} has {got} {label}, up from {want}: {note}")
        fail(
            f"{rel} has {got} {label}, down from {want} - lower the "
            f"number to {got} in tools/memmap.py. The cleanup is the good "
            f"news; the stale budget would leave {want - got} slot(s) for "
            f"a new one to slip into"
        )


def check_at_budget():
    """That no file gained a membus accessor call.

    WHAT THE COUNT IS FOR. The port reaches some cells by address and
    others by name, and the address half is the half being retired. Which
    file holds how many is not interesting; that no file holds MORE than
    it did is.

    THE ACCESSOR LIST IS CHECKED AGAINST src/membus.h, because a count is
    dodged by spelling. A thirteenth accessor defined there and left out
    of ACCESSORS would be invisible to every budget below, so its absence
    fails here instead.

    NAME THE EDIT THAT MAKES IT FAIL: put `at_u32(SIS_DISPQ_ADDR)` back
    into src/palette.c, or define `at_u64` in src/membus.h without adding
    it to ACCESSORS.
    """
    import re

    with open(os.path.join(SRC, "membus.h"), encoding="utf-8") as fh:
        body = fh.read()
    defined = set(re.findall(r"^\s*#\s*define\s+(at_\w+|SIS_AT)\s*\(", body, re.M))
    defined |= set(
        re.findall(r"^(?:static\s+)?(?:inline\s+)?[\w \*]+?\b(at_\w+)\s*\(", body, re.M)
    )
    missing = sorted(defined - set(ACCESSORS))
    if missing:
        fail(
            f"src/membus.h defines {', '.join(missing)}, which ACCESSORS "
            f"does not list, so AT_BUDGET counts none of its call sites - "
            f"add the name"
        )
    gone = sorted(set(ACCESSORS) - defined)
    if gone:
        fail(
            f"ACCESSORS lists {', '.join(gone)}, which src/membus.h no "
            f"longer defines - drop the name"
        )
    pattern = re.compile(
        r"\b(" + "|".join(sorted(ACCESSORS, key=len, reverse=True)) + r")\s*\("
    )
    compare_budget(
        AT_BUDGET,
        budget_counts(pattern, skip=frozenset({"src/membus.h"})),
        "membus accessor calls",
        ACCESSOR_NOTE,
    )


def check_width_budget():
    """That no file gained a pointer-width conditional.

    NINE, IN THREE FILES, and the only reason this is a budget rather
    than a flat zero. Each one exists so a struct holding a real pointer
    can assert its layout on the board and say nothing on a host, which
    is a question that should not be asked: the declaration is either
    the one Atari's programmer wrote or it is not, and the compiler
    answers for the width either way.

    NAME THE EDIT THAT MAKES IT FAIL: wrap a new SIS_LAYOUT_ASSERT in
    `#if __SIZEOF_POINTER__ == 4`, or add a record to
    POINTER_BEARING_RECORDS, which emits one.
    """
    import re

    compare_budget(
        WIDTH_BUDGET,
        budget_counts(re.compile(r"__SIZEOF_POINTER__")),
        "pointer-width conditionals",
        WIDTH_NOTE,
    )


def wrap(note, prefix):
    """The note as comment lines, wrapped near 70 columns."""
    out = []
    line = prefix
    for word in note.split():
        if len(line) + 1 + len(word) > WRAP_AT and line != prefix:
            out.append(line)
            line = prefix + word
        else:
            line = line + (" " if line != prefix else "") + word
    if line != prefix:
        out.append(line)
    return out


def emit_header(path):
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * The map itself is the CELLS table in that script; this is one",
        " * of its outputs, beside build/memmap.ld for the linker and",
        " * build/memmap.c for host builds. Change an address there.",
        " *",
        " * TWO SPELLINGS PER CELL, because two kinds of code want it. The",
        " * _ADDR macro is an address, which is what the board contexts hold",
        " * - as uint32_t, so the tables carrying them can be const in ROM,",
        " * which a cast from a symbol could not be. The symbol is storage,",
        " * for code that touches the cell: `sis_scroll_armed[0] = 0` compiles to",
        " * the absolute addressing the ROM itself uses.",
        " *",
        " * ONLY RAM CELLS GET A SYMBOL. A HARD cell is a place on the board",
        " * or in the BIOS image - the cartridge entry, the watchdog - and",
        " * declaring one as storage would be a lie twice over: nothing can",
        " * allocate it, and a host build asked to define it would put the",
        " * name somewhere no board has. Those are addresses only.",
        " *",
        " * INCLUDABLE FROM .S. The addresses come first and the C comes",
        " * after an __ASSEMBLER__ guard, so src/crt0.S can name the entry",
        " * slots it fills instead of spelling them again.",
        " */",
        "#ifndef SISYPHUS_MEMMAP_H",
        "#define SISYPHUS_MEMMAP_H",
        "",
        "/* The u suffix is for C only: the assembler does not take C",
        "   integer suffixes, and $10000 unsuffixed would be a plain int",
        "   where a context field wants uint32_t. */",
        "#ifdef __ASSEMBLER__",
    ]
    # BIOS entries get an _ADDR too. They are code rather than storage,
    # but an address is an address, and a routine that calls through a
    # slot - src/rom3.c's $158AC shim calling $23C to play a sound -
    # needs the number, not a linker symbol it would have to declare.
    bios = [(n, a) for n, a, _, _ in BIOS_SLOTS] + [(n, a) for n, a, _ in BIOS_ROM]
    shown = [(n, a) for n, a, _, _, _ in CELLS if n not in CONVERTED]
    for name, addr in shown:
        lines.append(f"#define {name.upper()}_ADDR 0x{addr:X}")
    for name, addr in bios:
        lines.append(f"#define {name.upper()}_ADDR 0x{addr:X}")
    lines.append("#else")
    for name, addr in shown:
        lines.append(f"#define {name.upper()}_ADDR 0x{addr:X}u")
    for name, addr in bios:
        lines.append(f"#define {name.upper()}_ADDR 0x{addr:X}u")
    lines.append("#endif")
    # A LENGTH TOO, because for some cells the extent is the fact that
    # matters: $121A6 clears 512 longs of colour RAM, and that count
    # belongs to the hardware rather than to the routine, so the loop
    # bound should come from here rather than be retyped beside it.
    # OUTSIDE the suffix split, because a count is a count - no u, and
    # the assembler can use it too.
    lines.append("")
    for name, _, length, _, _ in CELLS:
        lines.append(f"#define {name.upper()}_LEN {length}")
    # THE ROM TABLES' ELEMENT COUNTS, for the same reason as _LEN above:
    # a walk's bound belongs to the data, not retyped beside the loop.
    # _LEN is bytes and says nothing about how wide one entry is, which
    # is the thing a reader of a word table needs; check_romdata has
    # already tested width x count against the length, so these two
    # macros cannot disagree about the same table.
    #
    # The element TYPE is in the comment and not in a macro. Nothing here
    # checks signedness, and a macro would make the claim look checked.
    lines.append("")
    for name, ctype, count, _ in ROMDATA:
        lines.append(f"/* {count} x {ctype} */")
        lines.append(f"#define {name.upper()}_COUNT {count}")
    lines.extend(["", "#ifndef __ASSEMBLER__", "", "#include <stdint.h>", ""])
    for name, addr, length, kind, note in CELLS:
        lines.append(
            f"/* [{kind}] ${addr:06X}, {length} byte{'s' if length != 1 else ''}."
        )
        lines.extend(wrap(note, " * "))
        lines.append(" */")
        # NOT GATED ON RAM. A cell reaches CELL_VARS only by being put
        # there, and the one HARD cell that is, sis_playfield, is
        # ORDINARY RAM that happens to sit in the hardware region: the
        # painter writes level data into it and $1CABA reads it back.
        # "A HARD cell is not storage" is true of a register and false
        # of a frame buffer, so the test is membership, not region.
        if name in CELL_VARS:
            lines.append(f"/* {name} IS A TYPED VARIABLE, declared in recmap.h.")
            lines.append(" * Not bytes here: declaring it both ways would be the")
            lines.append(" * host/cartridge split CELL_VARS exists to close, so the")
            lines.append(" * byte spelling is gone rather than deprecated and a call")
            lines.append(" * site still using it fails to compile. */")
        elif kind == RAM:
            lines.append(f"extern uint8_t {name}[{length}] {ALIGN_ATTR};")
        else:
            lines.append(
                f"/* {name.upper()}_ADDR only: a {kind} cell is not storage. */"
            )
        lines.append("")

    # A frame list is carried as an array of these; mobrec.h defines
    # the struct, and a declaration needs no more than the name.
    # THE WHOLE STRUCT AND NOT A FORWARD DECLARATION. A frame list is
    # an array of POINTERS, which an incomplete type satisfies; the
    # frame cells are arrays of the struct itself, and an array of an
    # incomplete element type is not a type at all. mobrec.h reaches
    # only membus.h and romabi.h, neither of which comes back here.
    lines.append('#include "../src/mobrec.h"')
    lines.append("")

    # The ported tables, declared here rather than by hand: see
    # PORTED_ROMDATA for why the bound has to be the map's number.
    romtype = {n: t for n, t, _, _ in ROMDATA}
    for cell, (ours, prov) in sorted(PORTED_ROMDATA.items()):
        how = (
            "computed by tools/romdata.py and checked against that cell entry by entry"
            if prov == "computed"
            else "transcribed from that cell by tools/romdata.py, being"
            " authored data no formula produces"
        )
        lines.append(
            f"/* OUR ARRAY AND NOT A CELL. {cell} is Atari's copy and nothing reads it"
        )
        lines.extend(
            wrap(
                f"in place any more; {ours} carries the same values, {how}. The", " * "
            )
        )
        lines.append(
            f" * bound is {cell.upper()}_COUNT because the array's length and the"
        )
        lines.append(
            " * cell's element count are one fact; the generator's own count goes"
        )
        lines.append(" * into the definition, and the compiler compares the two. */")
        lead = "" if ours in ROMDATA_MUTABLE_TARGET else "const "
        lines.append(f"extern {lead}{romtype[cell]} {ours}[{cell.upper()}_COUNT];")
        lines.append("")

    lines.append("#endif /* !__ASSEMBLER__ */")
    lines.append("#endif /* SISYPHUS_MEMMAP_H */")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def rom_symbol(name):
    """A ROM cell's linker symbol: Atari's address, in Atari's namespace.

    `sis_` is OUR prefix, and a ROM cell is not ours - it names a table
    in the GENUINE cartridge, at the address Atari put it. Emitting the
    map's own spelling would collide the moment tools/romdata.py writes
    a typed copy of the same table under the same name, which
    sis_respawntab ALREADY does: the cell is Atari's $1EF1A and the C
    array is our relocated copy, and a linker cannot hold both.

    So the symbol says whose address it is. sis_sinetab resolves as
    atari_sinetab, our own objects keep sis_, and a Phosphor trace of
    the genuine board names the two apart without being told.
    """
    if not name.startswith("sis_"):
        fail(
            f"{name} is a ROM cell whose name does not begin with sis_, so "
            f"there is no atari_ spelling for it - see rom_symbol"
        )
    return "atari_" + name[len("sis_") :]


def emit_ld(path):
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * Absolute symbols: an address, allocating nothing, which is the",
        " * idiom rom3.ld already uses for its own bounds. INCLUDE this",
        " * from a linker script rather than restating the addresses - two",
        " * scripts each spelling $40065A is what this file exists to",
        " * prevent.",
        " *",
        " * EVERY KIND IS HERE, ROM included. A ROM cell allocates nothing",
        " * and cannot move an image; what the symbol buys is the same",
        " * thing the BIOS block below buys, which is that the ELF's",
        " * symbol table can name the address. Loaded with --elf against",
        " * the genuine board, an operand reading $1EDA2 resolves as",
        " * atari_sinetab instead of a bare number. ROM cells were held",
        " * back while the cartridge build relocated the data runs, where",
        " * Atari's address would have been a lie about our own image;",
        " * f07d5be removed that build, and rom3.ld targets the genuine",
        " * cartridge, where the address is simply true.",
        " */",
    ]
    for name, cell_addr, cell_len, kind, _ in CELLS:
        sym = rom_symbol(name) if kind == ROM else name
        lines.append(f"{sym} = 0x{cell_addr:06X};  /* {kind} */")
        # The byte after, so a script can take a BOUND from the map
        # rather than spelling one: rom3.ld's .bss bound is exactly the
        # end of sis_work_free, and a ROM cell's _end is its extent.
        lines.append(f"{sym}_end = 0x{cell_addr + cell_len:06X};")
    lines.extend(
        [
            "",
            "/* The checksum fixups, derived from the PASSES table: each is",
            "   the last even byte of one pass, with the odd byte above it.",
            "   A linker script reserves the pair so no code lands there -",
            "   the tool solves those two bytes, and would be overwriting",
            "   an instruction. The ADDRESS comes from the pass; the",
            "   reservation is the script's business. */",
        ]
    )
    for name, addr, pname in fixups():
        lines.append(f"{name} = 0x{addr:06X};  /* {pname} */")
    lines.extend(
        [
            "",
            "/* The motherboard BIOS. Nothing here places these - they",
            "   exist so the ELF's symbol table can name them, which is",
            "   what makes a backtrace through a BIOS service readable.",
            "   The slots come first: a slot is the stable contract, a",
            "   routine address is a claim about one BIOS revision. */",
        ]
    )
    for name, addr, target, _ in BIOS_SLOTS:
        lines.append(f"{name} = 0x{addr:06X};  /* -> ${target:04X} */")
    for name, addr, _ in BIOS_ROM:
        lines.append(f"{name} = 0x{addr:06X};")
    lines.extend(
        [
            "",
            "/* A LENGTH AND NOT AN ADDRESS: the operator block $4F80",
            "   carves out of whatever stack pointer it is handed, which",
            "   is why a script that sets A7 has to subtract it. See the",
            "   BIOS_OPBLOCK note in tools/memmap.py for the derivation",
            "   and for what taking the cell's end instead cost. */",
            f"_bios_opblock = 0x{BIOS_OPBLOCK:X};",
        ]
    )
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_recmap(path):
    """The RECORDS table, as C for src/records.h to include at its foot.

    WHY THE FOOT OF THAT HEADER. The one claim a row makes that this
    script cannot settle is the stride: it has the cell's length and the
    count, so it knows what sizeof OUGHT to be, and only the compiler
    knows what the struct actually is. Included where every record
    struct is already defined and memmap.h's macros are already in
    scope, so the assert needs nothing of its own - and records.h has 20
    includers, so it is compiled by every host test and every ROM3
    object rather than sitting somewhere opt-in.

    NAME THE EDIT THAT MAKES IT FAIL, because that is the whole bar: add
    a field to a record struct and the sizeof assert here fires while
    the stride stays what the map says; change a map cell's length and
    check_records fires on the stride before this file is written; get
    the count wrong and the pointer-table check fires too, which is what
    says WHICH of the two moved.
    """
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * The RECORDS table in that script, as the checks only a",
        " * compiler can run. #included at the foot of src/records.h.",
        " *",
        " * Each row binds an array in Atari's RAM, the table in Atari's",
        " * ROM that reaches it, and the struct in our source that",
        " * describes one of its records. The count and the cell length",
        " * come from the map, the stride from the struct below it, and",
        " * the pointer table's extent from our reading of the code that",
        " * walks it - so no two of them can drift apart without a build",
        " * saying so.",
        " *",
        " * THESE ARE ALL OUR OWN READINGS. The map is an interpretation",
        " * of Atari's code and data, so what an assert below proves is",
        " * that our interpretation agrees with itself, never that it is",
        " * right. Checking it against a running machine is the rhai",
        " * differentials' job, not this file's.",
        " *",
        " * THE TYPE TAG IN EACH COMMENT IS PROSE. Nothing compares it",
        " * against the dispatch that reads it, so a wrong tag builds",
        " * green; read it as a pointer into docs/record-format.md and",
        " * not as something this file established.",
        " */",
        "",
        "/* SELF-CONTAINED ON PURPOSE, and the guard below is what makes",
        " * the circle legal. The host test rules link $^, so every",
        " * header prerequisite the generated .d records lands on the",
        " * command line, and cc compiles a listed .h as a translation",
        " * unit of its own. A bare fragment fails there with",
        " * \"expected declaration specifiers before 'sizeof'\", because",
        " * SIS_CT_ASSERT and every struct it names come from records.h.",
        " *",
        " * Including records.h back makes it stand alone. The guard is",
        " * set BEFORE that include, so records.h's own foot include of",
        " * this file is skipped and the asserts are emitted exactly",
        " * once whichever file the compiler was handed.",
        " *",
        " * The path is relative because build/ is not on the quoted",
        " * include path for the m68k leg - only -Ibuild is passed, and",
        " * the sources under src are found by sitting next to them.",
        " * atari-assets/romdata_respawn.h is generated under the same",
        " * constraint and reaches src/ the same way. */",
        "#ifndef SISYPHUS_RECMAP_H",
        "#define SISYPHUS_RECMAP_H",
        "",
        '#include "../src/level.h"',
        '#include "../src/players.h"',
        # mobrec.h for the marble and actor records, which $17CB8's second
        # and third sweeps read and CELL_VARS now binds as typed arrays.
        # The sizeof asserts below need the definition, not the tag.
        '#include "../src/mobrec.h"',
        '#include "../src/display_mob.h"',
        # bios.h for struct bios_desc_rec, which sis_textdesc now is.
        # The BIOS owns that layout, so the type sits beside the model
        # of $255A rather than with the cartridge's own records.
        '#include "../src/bios.h"',
        # input.h for struct sis_dbnc, which sis_inputdbnc now is.
        '#include "../src/input.h"',
        # countdown.h for struct sis_timer, which sis_countdown is.
        '#include "../src/countdown.h"',
        # score.h for struct sis_hiscore_rec, which sis_bios_hirec is
        # and sis_defscores holds ten of.
        '#include "../src/score.h"',
        "",
    ]
    cells = {name: (addr, length) for name, addr, length, _, _ in CELLS}
    for tag, ram, struct, count, tab, note in RECORDS:
        addr, length = cells[ram]
        stride = length // count
        head = f"${addr:06X}, {count} x ${stride:X}"
        head += f", type ${tag:02X}" if tag is not None else ", no type tag"
        head += f", from {tab}" if tab else ", no pointer table"
        lines.append(f"/* {ram} -> struct {struct}: {head}.")
        lines.extend(wrap(note, " * "))
        lines.append(" */")
        up = ram.upper()
        lines.append(f"#define {up}_COUNT {count}")
        lines.append(f"#define {up}_STRIDE {stride}")
        # NO _TYPE MACRO. The tag is in the comment above, where it is
        # honestly prose: nothing here compares it against the dispatch
        # that reads it, so a wrong tag builds green. It also has no
        # user, and the map's rule is that a name with no user is worse
        # than no name, because it reads as done. It stays a note until
        # something either uses it or checks it.
        # ONE ASSERT PER ROW, and only this one. A second comparing
        # COUNT * STRIDE against the cell's _LEN reads like a check and
        # cannot fail: STRIDE is _LEN // COUNT a few lines up, so the
        # product is _LEN by construction once check_records has passed
        # the divisibility test. It was written, generated, and deleted
        # on sight - see AGENTS.md, "Every check must be able to fail".
        # This one compares the compiler's struct against the map's
        # arithmetic, which are two authorities and two files.
        # ONLY FOR A KIND THAT STILL HAS A STRUCT. The twenty-two record
        # types used to live in src/records.h; seventeen had no caller
        # left once the ports were retired, and the whole tower went
        # with them. A sizeof against a struct nobody declares does
        # not fail, it fails to COMPILE, which is a different thing and
        # takes the generated header down with it.
        if struct in LIVE_RECORD_STRUCTS:
            lines.extend(
                pointer_width_guard(
                    struct,
                    f"SIS_LAYOUT_ASSERT(sizeof(struct {struct}) == {up}_STRIDE);",
                )
            )
        else:
            lines.append(f" /* No sizeof assert: struct {struct} went with the")
            lines.append("  * retired records.h. The kind earns one back when it")
            lines.append("  * enters ROM3 and is declared again. */")
        # THE CELL AS A C ARRAY OF ITS OWN RECORD, which is what Atari
        # wrote: their routines take no arguments because the arrays were
        # named globals the linker placed, so a port that reads
        # `sis_slots[s].h.status` is their source and
        # `at_b(base + s * 0xE2 + 0x18)` is a transcription of their
        # object code.
        #
        # IT IS DECLARED HERE AND NOT IN memmap.h ON PURPOSE. The byte
        # spelling lives there, but records.h INCLUDES memmap.h, so a
        # memmap.h that named a record struct would be circular. This
        # file already includes records.h, which is why the binding has
        # always been here.
        #
        # NAME THE EDIT THAT MAKES THE ASSERT ABOVE FAIL: change a
        # record's layout without changing the map's count, and the
        # compiler's sizeof stops matching the map's arithmetic. The
        # variable CELL_VARS declares for this cell is what makes the
        # assert worth having, because code then depends on the type and
        # not just on the size.
        if tab in RECORD_TABLES_CARRIED:
            lines.append(f"/* {tab}: the longs holding &{ram}[i], carried by our own")
            lines.append(
                " * .rodata rather than read out of the cartridge. Dimensioned"
            )
            lines.append(
                f" * by {up}_COUNT because the table has exactly one entry per"
            )
            lines.append(" * record - tools/romdata.py checks that against the stride.")
            lines.append(" */")
            lines.append(f"extern struct {struct} *const {tab}[{up}_COUNT];")
        legacy = LEGACY_COUNTS.get(ram)
        if legacy:
            lines.append(
                f"/* {legacy} is the hand-written spelling in records.h, which"
            )
            lines.append(" * call sites still use. Bridged so neither number can move")
            lines.append(" * alone - see LEGACY_COUNTS in tools/memmap.py. */")
            lines.append(f"SIS_CT_ASSERT({legacy} == {up}_COUNT);")
        lines.append("")
    emit_cell_vars(lines)
    lines.append("#endif /* SISYPHUS_RECMAP_H */")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_cartdir(path):
    """The checksum directory, as assembly for src/crt0.S to include.

    The BIOS reads these longs out of ROM at sis_cartdir and walks them;
    tools/checksum.py reads the same bytes back out of the built image
    and solves the fixups they imply. Both sides therefore come from
    the PASSES table, which is the point - the pair count and the fixup
    address used to be two spellings of one decision in two files.
    """
    lines = [
        "| GENERATED by tools/memmap.py. Do not edit.",
        "|",
        "| The PASSES table in that script is the map; this is the",
        "| directory the BIOS walks, and every long here is derived.",
        "| `end` is the outer bound that makes the loop run the right",
        "| number of passes, NOT a region end - see the table's comment.",
        "|",
        "|      start     end       pairs   flags",
    ]
    for name, start, pairs, end, _ in PASSES:
        repeats = pass_repeats(start, pairs, end)
        marks = " ".join(f"${a:05X}" for _, a, p in fixups() if p == name)
        plural = "passes" if repeats != 1 else "pass"
        lines.append(
            f"    .long 0x{start:05X}, 0x{end:05X}, 0x{pairs:04X}, "
            f"{PASS_FLAGS}"
            f"  | {name}: {repeats} {plural}, fixup {marks}"
        )
    lines.append("    .long 0, 0, 0, 0   | terminator: a zero second long")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_assert(path):
    """Bound checks, for a script that allocates below the cells.

    A SEPARATE fragment because this one is target-specific: sys1.ld
    puts .bss in the same work RAM and a cell drifting under it would
    be silent, while rom3.ld allocates nothing there and asserts its
    own .bss is empty instead. The including script says what the
    limit is by defining _memmap_limit; the lengths come from the
    table, which is the point - adding a cell should not mean
    hand-editing an assertion into a linker script.
    """
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * Define _memmap_limit to the lowest address this script",
        " * allocates before including these, and a cell that drifts",
        " * underneath it fails the link instead of being overwritten",
        " * at runtime.",
        " *",
        " * RAM cells only. A HARD cell is nowhere near work RAM and the",
        " * check would pass for a reason that says nothing.",
        " *",
        " * AND ONLY CELLS BELOW sis_work_free, for the same reason one",
        " * step further: the slack is the TOP of what the game owns, and",
        " * twelve cells sit above it - the blitter workspace at $401F04",
        " * and the BIOS state from $401F44 up. A script allocates INSIDE",
        " * the slack, so it cannot reach those however far it grows, and",
        " * asserting they are below it demands the opposite of the truth.",
        " * This fragment is included only by sys1.ld, which was dormant",
        " * for long enough that the cells arrived without the check ever",
        " * running: all twelve failed the first link that tried it.",
        " */",
    ]
    free_top = addr("sis_work_free")
    for name, cell_addr, length, kind, _ in CELLS:
        if kind != RAM:
            continue
        if cell_addr >= free_top:
            continue
        lines.append(
            f"ASSERT({name} + {length} <= _memmap_limit,\n"
            f'       "memmap: the {name} run overlaps what this script '
            f'allocates")'
        )
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


# THE TOP OF sis_work_free IS NOT OURS TO ALLOCATE. A board script that
# plants a call has to stage its inputs somewhere that survives the
# routine under test, and for the terrain chain that rules out every
# cell below $401C48, which $1A444 clears on the way out. So the scripts
# stage at the top of the slack instead - and until this reservation
# existed they did it on an assumption, "above our BSS", that held only
# until the next routine was ported.
#
# RESERVING IT MAKES THE COLLISION A LINK ERROR. .bss is bounded below
# the reservation rather than below the cell, so growing into a script's
# staging fails the build with a name, where before it silently moved a
# variable under a fixture and broke it somewhere else entirely. That is
# what $286EE's port did: a 14-byte witness landed at $401D06, inside
# diff_11ff8's block at $401D00.
#
# THE STACK IS UNAFFECTED, which is why this is a reservation and not a
# shorter cell: sys1.ld takes _stack_top from sis_work_free_end, so
# shrinking the cell would move the game's stack down to buy a bound the
# cartridge does not need.
SCRIPT_SCRATCH = 0x100


# AND THE NOTE ABOVE IS WRONG ABOUT THE STACK, which is a separate
# reservation because it answers to a different owner. "THE STACK IS
# UNAFFECTED" was true when sys1.ld took _stack_top from
# sis_work_free_end and our cartridge owned both ends. The game now
# runs on ATARI's ROM, whose stack descends from $401F00 into this
# very cell, and nothing bounded .bss against it.
#
# MEASURED, NOT ASSUMED. Watching the genuine cartridge over 600
# attract frames: $401D4A-$401D81 takes 10413 writes, and the values
# are consecutive return addresses pushed as word pairs ($401D7C =
# $8800, $8806, $880C from $028788 onward). The floor reached is
# $401D42, from $017CB8. Below that only the BIOS RAM clear writes, at
# frames 4 and 28. So the stack claims 0x1BE of the cell, not 0x100.
#
# WHAT IT COST TO FIND: our .bss crossing that floor put
# sis_round_blits at $401D74, where the ROM's own jsr writes the same
# bytes. The board then took an address error at frame 319 in
# sis_tsearch, reading an odd address in the Slapstic window, which
# looks like a banking fault and is not one: the search walks off when
# handed a class its table lacks, and a stomped blit stage is upstream
# of that. 56 bytes of .bss added to an otherwise untouched baseline
# reproduce it exactly, and 12 bytes of nops do not, so it is
# allocation and not placement or timing.
STACK_FLOOR = 0x1BE


# A THIRD CLAIM ON THE TOP OF THE CELL, and this one is the BIOS's own.
# $4F80 reads the cartridge config byte at $1006F, masks it to three
# bits - src/crt0.S declares $E3, so rows = 3 - and computes
# 20*rows + 80 = 140 bytes. It then SUBTRACTS that from the stack
# pointer it is holding and stores the result at sis_bios_hictl
# ($401FFC); $41D6 chases that long and $41DE adds $1E to reach the
# stored high scores, five bytes an entry. Called with A7 = $401F00 the
# block is [$401E74, $401F00).
#
# SO IT COMES OUT OF THE STACK, not out of anything the linker places,
# and it is why the real cartridge never reloads A7: $100A8 only
# records the BIOS's stack pointer with `move.l %a7,$400440` at $100B0,
# so its stack is already below the block. Stock runs the attract loop
# at A7 = $401E38.
#
# WHAT IT COST TO FIND: sys1.ld took _stack_top from sis_work_free_end,
# so our cartridge put its whole stack on top of the block. The BIOS's
# own high-score shift loop at $4362 then wrote 5-byte records over our
# live frames, the return address came back as $AE004056, and the board
# faulted at frame 308 and reset. Stock takes no fault in 400 frames.
# This is a separate reservation from STACK_FLOOR above because it is
# measured from the other end: STACK_FLOOR says how far the stack
# DESCENDS, this says where it may begin.
BIOS_OPBLOCK = 20 * 3 + 80


def emit_free_ld(path):
    """The bound on what a script may allocate in sis_work_free.

    Separate from memmap_assert.ld because that one checks cells
    against what a script allocates, and this is the opposite
    direction: it checks the ALLOCATION against the cell. Both scripts
    put their own writable state here, so both want the bound, and
    neither should spell $401F00 to get it.
    """
    base = addr("sis_work_free")
    end = base + length("sis_work_free")
    # The larger of the two claims on the top of the cell wins.
    reserve = max(SCRIPT_SCRATCH, STACK_FLOOR)
    bound = end - reserve
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * INCLUDE this after placing .bss or .data in sis_work_free.",
        " * The bound is the cell's length LESS the staging the board",
        " * scripts reserve at the top, so growing into a fixture's",
        " * block fails the link rather than the fixture.",
        " */",
        f"ASSERT(ADDR(.bss) + SIZEOF(.bss) <= 0x{bound:06X},",
        f'       "memmap: .bss has outgrown sis_work_free less the '
        f"0x{reserve:X} reserved at its top for the game stack and board "
        f'script staging")',
    ]
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_rhai(path):
    """The map for the phosphor tests, which were the last consumer
    still spelling their own addresses.

    FUNCTIONS, NOT CONSTANTS, because a top-level `const` in rhai is
    invisible inside a `fn` - the same gotcha that bit ab_cycles.rhai -
    and tests/phosphor/callmap.rhai already established the shape.

    It lives under build/ and a test reaches it by relative path, so
    nothing generated lands in the source tree.

    A test should say `mm::at().sis_driverec + 0x394` rather than
    $400E30: the offset into the array is the thing being described,
    and the base is the map's business.
    """
    lines = [
        "// GENERATED by tools/memmap.py. Do not edit.",
        "//",
        "// The CELLS table in that script is the map; this is its rhai",
        "// face, beside build/memmap.h for the C and build/memmap.ld",
        "// for the linker scripts.",
        "",
        "fn at() { #{",
    ]
    for name, addr, _, _, _ in CELLS:
        lines.append(f'  "{name}": 0x{addr:X},')
    lines.extend(["} }", "", "fn len() { #{"])
    for name, _, length, _, _ in CELLS:
        lines.append(f'  "{name}": {length},')
    lines.extend(["} }", ""])
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_c(path):
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * Real objects, for a host build where no linker places anything",
        " * and a test needs somewhere to write. Empty on the cartridge and",
        " * in the ROM3 window: there the linker script assigns each name an",
        " * absolute address, and a definition here would be a SECOND one at",
        " * a different place - the link would take whichever it saw first",
        " * and the port would write to a cell no board has.",
        " *",
        " * RAM cells and the typed ones, matching the header: a HARD cell",
        " * normally has no symbol to define, because nothing can allocate",
        " * the cartridge entry or the watchdog and a host build pretending",
        " * otherwise would hand the port a name pointing at neither. A",
        " * HARD cell that is RAM, like the playfield, is the exception and",
        " * gets storage, because a test has to be able to write it.",
        " */",
        '#include "memmap.h"',
        "",
        "/* recmap.h, not just memmap.h, because a CELL_VARS cell is",
        " * defined below with its RECORD TYPE rather than as bytes, and",
        " * recmap.h is where those cells are declared, so the definition",
        " * and the declaration are checked against each other by the",
        " * compiler rather than by this script. It carries the two",
        " * headers that declare the types it names.",
        " *",
        " * NAME THE EDIT THAT MAKES THAT FAIL: change one of the two kinds",
        " * in CELL_VARS without the other, and the types conflict here. */",
        '#include "recmap.h"',
        "",
        "#ifndef __m68k__",
        "",
        "/* The base SIS_AT adds on a host, set once by the test that owns",
        "   the image. On the board there is no such thing: an address IS",
        "   a pointer, which is the whole point of dropping the `mem`",
        "   parameter. Defined here because this is already the file that",
        "   exists only for host builds. */",
        "uint8_t *sis_host_image;",
        "",
        "/* THE SIX LEVELS, which a board build gets from a linker symbol",
        "   and a host build has to be given. src/level.h has which",
        "   script defines it where; on a host there is no script, so a",
        "   fixture fills this with real host pointers. Not a CELL_VARS",
        "   cell because it is not RAM - the note on that list is right",
        "   that a ROM table has no host storage to define, and this is",
        "   the exception a relocated blob forces: the port indexes an",
        "   array of pointers, so an accessor over a staged image cannot",
        "   stand in for it. */",
        "struct sis_level_header *sis_level_data[6];",
        "",
    ]
    for name, _, length, kind, _ in CELLS:
        # A TYPED CELL GETS HOST STORAGE WHATEVER ITS REGION, for the
        # reason at the header's matching gate: sis_playfield is HARD and
        # is still ordinary RAM a test must be able to write. Everything
        # else stays RAM-only, there being no host object that could
        # stand in for the watchdog.
        if kind != RAM and name not in CELL_VARS:
            continue
        # A CELL_VARS CELL GETS ITS STORAGE WITH ITS TYPE, not as bytes.
        # This is the host half of the split: a byte array here plus a
        # SIS_AT reach elsewhere were TWO DIFFERENT PLACES on a host and
        # one on the board. Defining the real object closes it, because
        # now there is exactly one `sis_slots` and both spellings of it
        # are the same spelling.
        #
        # No alignment attribute: the type carries its own, and forcing
        # the map's would silently over-align a record whose layout is
        # Atari's. No SIS_BE either - a host variable holds what a test
        # assigned, in the host's order, which is the point of it being
        # a variable rather than a window onto an image.
        if name in CELL_VARS:
            lines.append(f"{cell_var_decl(name, CELL_VARS[name])};")
            continue
        lines.append(f"uint8_t {name}[{length}] {ALIGN_ATTR};")
    lines.extend(["", "#endif"])
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--outdir", default="build")
    ap.add_argument(
        "--rhai",
        default=None,
        help="where the rhai face goes; defaults to memmap.rhai under "
        "--outdir, which the tests reach by relative path",
    )
    args = ap.parse_args()
    check()
    check_passes()
    check_bios()
    check_records()
    check_closure()
    check_romdata()
    check_ported_romdata()
    check_rhai_names()
    check_converted()
    check_converted_rhai()
    check_carried_rhai_pokes()
    check_carried_host_tests()
    check_pointer_table_rhai()
    check_seq_lists()
    check_legacy_counts()
    check_at_budget()
    check_width_budget()
    os.makedirs(args.outdir, exist_ok=True)
    emit_header(os.path.join(args.outdir, "memmap.h"))
    # .h RATHER THAN .inc, and not as a matter of taste. The oracle
    # harnesses link with `$(HOST_CC) -o $@ $^`, and the generated .d
    # lists whatever records.h includes, so this file lands on that
    # command line. GCC passes a .h through harmlessly - memmap.h has
    # ridden those same lines for as long as they have existed - and
    # hands an unrecognized extension to ld, which reads it as a linker
    # script and dies on the first brace.
    emit_recmap(os.path.join(args.outdir, "recmap.h"))
    emit_ld(os.path.join(args.outdir, "memmap.ld"))
    emit_assert(os.path.join(args.outdir, "memmap_assert.ld"))
    emit_c(os.path.join(args.outdir, "memmap.c"))
    emit_cartdir(os.path.join(args.outdir, "memmap_cartdir.inc"))
    emit_free_ld(os.path.join(args.outdir, "memmap_free.ld"))
    # UNDER --outdir like everything else. tests/phosphor/callmap.rhai
    # sits beside the tests and is gitignored for it, but an import
    # takes a relative path, so a generated file does not have to
    # litter the source tree to be importable.
    emit_rhai(args.rhai or os.path.join(args.outdir, "memmap.rhai"))
    kinds = {}
    for _, _, _, kind, _ in CELLS:
        kinds[kind] = kinds.get(kind, 0) + 1
    tally = ", ".join(f"{n} {k}" for k, n in sorted(kinds.items()))
    print(
        f"memmap: {len(CELLS)} cells ({tally}), {len(PASSES)} pass entries "
        f"with {len(fixups())} fixups, {len(BIOS_SLOTS)} BIOS slots and "
        f"{len(BIOS_ROM)} BIOS routines"
    )
    # THE DEFERRED COUNT, PRINTED EVERY RUN. The closure check makes
    # forgetting a row loud, and this is what keeps DEFERRING one from
    # being quiet: a number that does not move is the only outward sign
    # that the UNBOUND list has stopped being worked.
    print(
        f"memmap: {len(RECORDS)} bound, {len(UNBOUND)} structs still "
        f"unbound, {len(NO_ROW)} permanently exempt"
    )
    # ROM COVERAGE AS A FRACTION, because the denominator is the point.
    # 20 typed tables reads as progress; 20 of 55 reads as what it is,
    # and the 35 are not oversights - they are cells whose notes make a
    # width readable without stating one, which is not enough to put in
    # a checked table.
    romcells = sum(1 for _, _, _, k, _ in CELLS if k == ROM)
    tabs = sum(1 for *_, tab, _ in RECORDS if tab)
    print(
        f"memmap: {len(ROMDATA)} ROM tables typed and counted, of "
        f"{romcells - tabs} not already bound as a record table"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
