/* Sisyphus terrain builder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The chain behind $16EC6: the level header loader, the row-strip
 * builder, and the bit packers under them.
 *
 * SLAPSTIC. Four call sites in this chain switch banks, and none
 * of them is ported: docs/hw-seam-audits.md forbids any ported
 * module from reading $080000-$087FFF, because live reads there
 * drive the chip's bank FSM. Every one of the four is pure
 * ceremony - $2FFB8's return is discarded at $16F0A, $2FF28 reads
 * its parameter and never uses it, and $2BC5C's answer is thrown
 * away by $1AD54's epilogue - so the port RECORDS each request
 * and the board's own ROM routines perform it. That is the same
 * handoff src/bios.h makes for the $2572 and $3520 blitters.
 *
 * Banked data never enters through a pointer either: the level
 * header's +$00, +$04, +$26 and +$2A fields hold $08xxxx
 * addresses, and this code only ever copies them.
 */
#ifndef SISYPHUS_TERRAIN_H
#define SISYPHUS_TERRAIN_H

#include <stdint.h>

#include "level.h"
#include "memmap.h"

/* WHICH GUARDED ACCESS a staged request names. Each value is the ROM
 * entry address, so a record says plainly which sequence the cartridge
 * asked for - and the addresses come from the map, as the ROM kind,
 * because they are the GENUINE cartridge's. In our own image those
 * addresses hold our ports, not these routines.
 *
 * They were SIS_BANK_ARM/FIXED/MULTI, which named a mechanism this
 * machine does not have. Each masks interrupts and then touches the
 * window at $08xxxx; none of them selects a bank. */
#define SIS_ACCESS_IDX SIS_ACCESS_IDX_ADDR      /* $80000, then $80080+n*32 */
#define SIS_ACCESS_FIXED SIS_ACCESS_FIXED_ADDR  /* ($87A48) = ($87A28) */
#define SIS_ACCESS_SEQ SIS_ACCESS_SEQ_ADDR      /* a flag-chosen sequence */

/* One staged bank request: the entry, its argument, and how many
 * requests a call made, so a vector can assert that a routine
 * asked once and with what. */
struct sis_accessreq {
    uint32_t entry;
    uint16_t arg;
    unsigned int n;
    /* WHAT ACTUALLY PERFORMS THE ACCESS, on a board. Recording alone
     * is right for a host - there is no bus behind it and a vector
     * wants the request, not its effect - but on a board the ROM
     * makes these accesses and we were making none, $2FF28's store
     * into $87A48 included.
     *
     * A hook, as struct sis_1ace0's select is, because the three
     * routines that answer live in machine.c and naming them here
     * would pull machine.c and everything it calls into every host
     * binary that links terrain.c. src/board.c supplies one; NULL
     * leaves this a witness and nothing else. */
    void (*perform)(uint32_t entry, uint16_t arg);
};

void sis_stage_access(struct sis_accessreq *stage, uint32_t entry,
                    uint16_t arg);

/* $1A9CC: pack a terrain strip into the playfield's bitplane
 * form.
 *
 * Reads eight words from `src` at a stride of 8 and writes ten
 * bytes to `dst` - a long, a long, then a word - then steps `src`
 * on by $40 and repeats. $1A9F6 tests the counter AFTER the first
 * long is written, so the sixth pass writes only that long: five
 * full rounds of ten bytes and one of four, 54 in all.
 *
 * The packing needs the 68010's exact widths. aslw and orw work
 * on low words and leave the high half alone; rorl rotates all
 * 32 bits, always over a word the ROM has just zero-extended;
 * swap exchanges the halves; and one orb reaches only the low
 * byte.
 *
 * NO `mem` PARAMETER: the ROM passes two arguments and so does this,
 * so the genuine ROM can call it with no shim beyond a jmp. */
void sis_1a9cc(uint32_t dst, uint32_t src);

/* $1ABD4: find a word in a sorted table and answer its index.
 *
 * The cursor starts at the base with a step of 1024 BYTES, moves a
 * whole step toward the key, clamps to the two bounds, halves the
 * step, and repeats. An exact match answers (cursor - base) / 2 -
 * a word INDEX, not a byte offset.
 *
 * The comparison is a cmp.w with a BCC, so it is UNSIGNED and the
 * table must be sorted that way. The argument is read as a long
 * but only its low word is ever compared.
 *
 * THERE IS NO MISS PATH, and an absent key ends in an ADDRESS
 * ERROR. The step halves 1024, 512, ... 2, 1, and a step of ONE
 * moves the cursor by a single byte - so the next "cmp.w (a2)"
 * reads an odd address and the 68010 faults. Confirmed on the
 * board: searching a two-entry table for a key between them stops
 * at $1ABEE with an address error, not in a loop.
 *
 * The port reproduces that on the cartridge, where the native
 * accessors fault the same way. On the HOST the portable
 * accessors read an odd address happily, so the same search spins
 * instead - which is why no host vector searches for an absent
 * key, and why no miss path is invented here. $1AA38, the only
 * caller, derives its key from a table walk that has already
 * matched.
 *
 * The two bounds are the longs at $40065A and $40065E, holding the
 * first and LAST entry's addresses. They are sis_tsearch_bounds in
 * the generated map, NOT a context field: the ROM reads both with
 * absolute long addressing, and a struct could only be reached with
 * two loads and an indexed read apiece - which measured as most of a
 * 2.55x cycle ratio against the ROM. A name can be absolute.
 *
 * NO `mem` PARAMETER, and that is deliberate. The ROM passes one
 * argument; a routine taking two cannot be called by it without a
 * shim, and the shim measured at about 106 of the 289 cycles this
 * routine cost. The bounds are a named cell and the addresses in them
 * are reached through SIS_AT, which is nothing on a board. */
int32_t sis_1abd4(int32_t key);

/* $1AA38: classify twenty-two groups of four corner values.
 *
 * Each pass reads four words, works out a code, hands it to
 * sis_1abd4, and writes the answer back over the FIRST word of the
 * group it just read.
 *
 * The paths, in the order the ROM tries them:
 *
 *   corner 0 non-zero and below 4096   the code IS corner 0, and
 *                                      nothing else is looked at
 *   any NON-ZERO corner outside the
 *     band [ref - 64, ref + 64)        the general path. The band
 *                                      is half open: ref - 64 is
 *                                      in and ref + 64 is out, and
 *                                      a zero corner is exempt
 *   all four corners equal             corner 0 - ref - 4032, or
 *                                      plain 0 when they are 0
 *   exactly two distinct values        a band code, below
 *   anything else                      the general path
 *
 * THE BAND CODE is (larger - ref + 64) plus the difference run
 * through `difftab` and shifted left seven, plus one bit for each
 * corner holding the larger value: $1000 for corner 1, $2000 for
 * corner 2, $4000 for corner 3 and $8000 for corner 0. A
 * difference where the SMALLER value is zero is taken as 4096,
 * which short-circuits to a band index of 31 with no lookup; any
 * other difference above 96, or a table entry that is negative,
 * falls through to the general path instead.
 *
 * THE GENERAL PATH rebases every non-zero corner by (128 - ref),
 * packs them into a long as corner1:corner2 over corner3:corner0 a
 * byte each, and walks `keytab` for it. The walk checks one entry
 * for the $FFFFFFFF terminator and compares the NEXT against the
 * key, so the terminator check runs one entry ahead of the match;
 * either way the code is the byte offset reached.
 *
 * `keytab` is TWO loads deep on the board: $400474 holds a pointer
 * to the pointer. Reading it one load short leaves the terminator
 * value itself as the base, which faults immediately.
 *
 * The twenty-second pass is conditional: when `flag` is non-zero
 * that group is not classified at all, its first word is zeroed
 * and the routine returns.
 *
 * On the board `difftab` is $1EC28. */
struct sis_tclass {
    uint32_t keyptr;
    const uint8_t *difftab;   /* ROM table: a symbol on a board */
};

void sis_1aa38(const struct sis_tclass *t, int32_t flag,
               int32_t ref, uint32_t groups);

/* $1AD54: paint one terrain run into the cell block.
 *
 * Four header words describe the run:
 *
 *   word 0  high byte start column, low byte start row
 *   word 1  high byte column span,  low byte row span
 *   word 2  the base height added to every sample
 *   word 3  high byte: bit 7 raises flag $80, bits 5 and 6 pass
 *           through to $2BC5C, bits 0-4 pick the height stream.
 *           low byte: bit 3 negates the samples, bits 0-2 pick a
 *           step pair
 *
 * The high bytes are read SIGN-EXTENDED, the low ones masked, and
 * the run's far edge is (start - 1) + span on each axis.
 *
 * The flag word handed to $2BC5C is bit 0 when the start column is
 * EVEN, bit 1 when the two spans added together have bit 2, plus
 * (word2 & $C) + $10 when word 2 has bit 1, plus $80 from word 3,
 * plus word 3's bits 5 and 6.
 *
 * `last` gates the painting: zero means flags only.
 *
 * THE STEP PAIR comes from `steps` indexed by four. Directions 0
 * to 3 run rows outside and columns inside; 4 to 7 the other way
 * round. Each pair's signs also decide which end of each axis the
 * walk starts from.
 *
 * THE HEIGHT STREAM is two loads deep from the level record: the
 * long at record + $20 is a table of stream pointers, indexed by
 * four. The stream advances one byte per cell VISITED, whether or
 * not that cell was in range, and wraps to the start when the next
 * byte is $80.
 *
 * EACH CELL IS FOUR WORDS and the sample lands in one, two or all
 * four of them by where the cell sits in the run - +4 alone at the
 * start corner, +0 alone at the far corner, pairs along the edges,
 * and all four in the interior.
 *
 * A cell is skipped unless (col + row - `origin`) is non-negative
 * and below `limit`, and the row it maps to is non-negative and
 * below 22 less that sum's low bit.
 *
 * On the board: level record $400474, steps $1ECEA, cells
 * $400A9C, and the flag word goes to $2BC5C - ceremony, so it is
 * staged rather than performed. */
struct sis_paint {
    uint32_t lvlrec;
    const uint8_t *steps;     /* ROM table: a symbol on a board */
    uint32_t cells;
    struct sis_accessreq *bank;
};

/* THE SECOND ARGUMENT IS THE STRIP RECORD. It was `uint32_t hdr` - a
 * base the caller stepped by a literal 8 - and the eight bytes it
 * points at are struct sis_level_strip, which level.h declares. */
void sis_1ad54(const struct sis_paint *p,
               const struct sis_level_strip *s,
               int16_t origin, int16_t skew, int16_t limit, int16_t last);

/* $1A444: build the whole terrain picture, band by band.
 *
 * The driver the rest of this file hangs off. It walks the level in
 * bands of 24 rows and for each one clears the cell block, paints
 * every run into it through sis_1ad54, applies a patch list, runs
 * sis_1aa38 over the rows, and hands finished pairs of rows to
 * sis_1a9cc for the playfield.
 *
 * ONE STREAM FEEDS EVERYTHING and it is consumed across bands, not
 * restarted per band. The long at record + $08 starts it, and it
 * carries three kinds of word in sequence:
 *
 *   - one word of RUN BITS per sixteen runs, each bit becoming
 *     sis_1ad54's `last` argument for its run
 *   - PATCH PAIRS, a position word then a value word
 *   - a SENTINEL ending the patch list: $FFFE moves to the next
 *     band, $FFFF ends the routine
 *
 * $1A55A sign-extends the word before masking it with $FFFE, so
 * both sentinels land on the same test and only the band-loop's own
 * compare against -1 tells them apart.
 *
 * A PATCH POSITION is the row in its high byte and the column in
 * its low one, and the value goes to the cell's FIRST word - not
 * the +4 that sis_1ad54 writes for a run's start corner.
 *
 * THE BAND HEIGHT is 24 rows except where the level runs out:
 * record + $18 holds the total, and the last band is the
 * remainder. It can come out zero or negative, and the ROM lets it
 * - the loops simply do not run, while the clears still do.
 *
 * THE TWO CLEARS ARE DIFFERENT SIZES. Each band clears $420 longs,
 * which stops short of the block; the tail clear covers the whole
 * of it, computed as (`cellend` - `cells`) / 4.
 *
 * `refs` is a running pointer too: one word per row CLASSIFIED,
 * carried across bands the same way the stream is.
 *
 * TWO ACCESSES per band, both staged rather than performed: the
 * first takes a sign-extended byte from `idxtab` indexed by the level
 * word, the second the word at sis_access_idx_arg.
 *
 * sis_1ad54's row arguments come from the band top - `top` + 21 and
 * (`top` >> 1) + 21 - and its limit is the band height.
 *
 * `beat` is bumped once per run and once per classified row. It is
 * the byte $28788's deadman watches, which is why a long build does
 * not trip it.
 *
 * On the board: record $400474, cells $400A9C through $401C48,
 * refs $400478, idxtab $24994, the level word $400394, the access
 * argument $400662, row offsets $1EB3A, playfield $A00000 and beat
 * $4003F0. */
struct sis_build {
    uint32_t lvlrec;
    uint32_t cells;
    uint32_t cellend;
    uint32_t refs;
    /* $24994, A SIGNED BYTE PER LEVEL, and the only thing established
     * about it is where the byte goes: $1A4DC loads it and $1A4D6
     * stages it as SIS_ACCESS_IDX's argument. It was `armtab`, a name
     * round.h used for a DIFFERENT table ($1EFF6, now sis_extab_t1),
     * so one name covered two unrelated arrays. A ROM table a board
     * supplies by symbol, hence the pointer. */
    const uint8_t *idxtab;
    /* No `armsel`: the index is the level word, which is a map cell.
     * No `armword` either - it was sis_access_idx_arg under a third
     * name, and board.c's own note already said so. */
    const uint8_t *rowtab;    /* ROM table: a symbol on a board */
    uint32_t playfield;
    uint32_t beat;
    struct sis_paint paint;
    struct sis_tclass tclass;
    struct sis_accessreq *bank;
};

void sis_1a444(const struct sis_build *b);

/* $16EC6: set a level up and start the terrain build.
 *
 * The chain's entry. The word at `level` picks a record out of
 * `rectab` by four and a word out of each of `tab662` and `tab664`
 * by two, and the routine publishes those, arms the window twice,
 * expands the per-row reference words, and hands off to sis_1a444.
 *
 * THE SEQUENCE MATTERS, because two cells are read on the way past
 * before they are rewritten:
 *
 *   `lvlrec`   = the long at rectab + level * 4
 *   idx arg    = the word at tab662 + level * 2
 *   arm        SIS_ACCESS_IDX with the NEW idx arg
 *   access     SIS_ACCESS_FIXED with the OLD fixed arg - the value
 *              from the previous call, since this one rewrites it
 *              only afterwards
 *   fixed arg  = the word at tab664 + level * 2
 *   sis_18fd0  expands the reference words into the build's `refs`
 *   `srchbase` = the long at record + $26
 *   sis_1a444  builds the terrain
 *   `total`    = the word at record + $10, sign-extended
 *
 * So THE FIXED ACCESS RUNS ONE LEVEL BEHIND. That is the routine's
 * own behaviour, not a quirk of how it is called.
 *
 * LEVEL 4 ALONE adds the word at record + $12 on top of `total`,
 * and both that add and the +$10 it lands on are signed.
 *
 * Only the low word of either window argument reaches its
 * switcher - $2FFB8 reads a WORD off its stack - so a staged
 * request holding sixteen bits loses nothing the board would have
 * used.
 *
 * On the board: level $400394, records $2BE00, words $239A0 and
 * $239AC, record pointer $400474, search base $40065A and total
 * $40097C. The two argument cells are map names now -
 * sis_access_idx_arg and sis_access_fixed_arg - because they were
 * spelled four ways across three contexts. */
/* RENAMED FROM `struct sis_level`, which is now the map's name for the
 * level word itself: $400394 is a typed global, so an object-like macro
 * `sis_level` would have expanded inside `struct sis_level` and the two
 * cannot share a spelling. The `ctx` is honest about what this is - a
 * context struct of addresses, OURS and not Atari's - and it is also
 * this struct's expiry date. Its `level` field IS sis_level and its
 * `lvlrec` field IS sis_lvlrec, so it empties out as those convert; see
 * CELL_ACCESSORS in tools/memmap.py. */
struct sis_levelctx {
    uint32_t level;
    /* A POINTER, not a mem offset like the fields around it. The level
     * table is the one thing here a board supplies as a symbol:
     * tools/extents.py relocates the blob, so its address is whatever
     * the linker chose and only known at link time. An offset field
     * would need `(uint32_t)(uintptr_t)sym` in a static initializer,
     * which is a GCC extension clang rejects outright; an address
     * constant is plain C. Host fixtures pass `mem + offset`. */
    const uint8_t *rectab;
    /* Pointers for the same reason as `rectab`: these are ROM tables
     * a board supplies by symbol, not work-RAM cells. */
    const uint8_t *tab662;
    const uint8_t *tab664;
    uint32_t lvlrec;
    /* No `cell662` or `cell664`: both are map cells, and both were
     * also named in two other contexts. */
    uint32_t srchbase;
    uint32_t total;
    struct sis_accessreq *bank;
};

void sis_16ec6(const struct sis_levelctx *s,
               const struct sis_build *b);

#endif /* SISYPHUS_TERRAIN_H */
