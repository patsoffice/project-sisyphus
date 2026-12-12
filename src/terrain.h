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

/* Which switcher a staged request names. The values are the ROM
 * entry addresses, so a record says plainly which sequence the
 * cartridge asked for. */
#define SIS_BANK_ARM 0x2FFB8u    /* read ($80000), then $80080+n*32 */
#define SIS_BANK_FIXED 0x2FF28u  /* ($87A48) = ($87A28) */
#define SIS_BANK_MULTI 0x2BC5Cu  /* the guarded multi-access */

/* One staged bank request: the entry, its argument, and how many
 * requests a call made, so a vector can assert that a routine
 * asked once and with what. */
struct sis_bankreq {
    uint32_t entry;
    uint16_t arg;
    unsigned int n;
};

void sis_stage_bank(struct sis_bankreq *stage, uint32_t entry,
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
 * byte. */
void sis_1a9cc(uint8_t *mem, uint32_t dst, uint32_t src);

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
 * On the board the two bounds are the longs at $40065A and
 * $40065E, holding the first and LAST entry's addresses. */
struct sis_tsearch {
    uint32_t base;
    uint32_t end;
};

int32_t sis_1abd4(const uint8_t *mem, const struct sis_tsearch *t,
                  int32_t key);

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
    uint32_t difftab;
    struct sis_tsearch search;
};

void sis_1aa38(uint8_t *mem, const struct sis_tclass *t, int32_t flag,
               int32_t ref, uint32_t groups);

#endif /* SISYPHUS_TERRAIN_H */
