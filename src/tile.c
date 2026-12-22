/* Tile uploader, row painter, and bitstream decoder. Wrap and
 * packing constants mirror the ROM byte arithmetic in word
 * units: rows are 64 words, the painter wraps back 0xFC0 words
 * past word 0x1000, and the uploader wraps back 0x800 words
 * past the same line while pulling low starts up 0x1000 words.
 */
#include "level.h"
#include "tile.h"

#include "cpuops.h"
#include "membus.h"

#include <stddef.h>

/* Thin wrappers over src/membus.h, matching the moves in t6g,
 * dchain, slots, respawn, script, bios and text: the byte assembly
 * used to opt this TU out of SIS_NATIVE_MEMBUS at every one of its
 * 13 call sites. Names stay so the diff stays reviewable.
 *
 * The POINTER forms, as slots.c uses, because these take a pointer
 * rather than a base and an offset - tile_be32(bits + o) - so the
 * pointer form is what audits the true address. */
static inline uint16_t tile_be16(const uint8_t *p)
{
    return rd_be16(p);
}

static inline uint32_t tile_be32(const uint8_t *p)
{
    return rd_be32(p);
}

/* THE RUN COUNT IS A BYTE THAT WRAPS, and it used to be read as a
 * signed one. The comment here claimed the encoder packs it as an
 * int8_t "matching the 68010's move.b/ext.w read of the same stream".
 * There is no ext.w: $1A668 is 118 instructions and not one of them
 * sign-extends. The count lives in D2 and is only ever touched as
 * `move.b (A1)+,D2b`, `tst.b D2b` and `subq.b #1,D2b` - a byte, so a
 * stored 0 decrements to $FF and the stream is not re-read for another
 * 255 words.
 *
 * The signed read diverged on exactly the bytes the sign bit reaches.
 * A count of 0 or anything from $80 up went NEGATIVE in C and never
 * returned to zero, so the reload stopped happening at all and `hi`
 * froze for the rest of the tile. uint8_t is the ROM's own arithmetic
 * and needs no cast.
 *
 * tests/models/tile_model.py had the same reading in its s8(), which
 * is why the cross-model agreed instead of catching it: both were
 * written from the same misreading of the stream rather than from the
 * instructions. The live window cannot see the difference either -
 * every run byte the game's streams carry is $02 to $24 - so this is
 * a latent bug fixed by reading, not one a test reported. */
/* WRITTEN FOR THE 68010'S ADDRESSING, because this one is hot: 32
 * calls paint one playfield and the port measured 1.85x against the
 * ROM, which at 5293 cycles a call is 169k for a pass - more than a
 * 7.16MHz frame holds. The algorithm below is unchanged and the
 * substitution agrees call for call either way; what changed is how
 * the loop reaches memory.
 *
 * FIRST FOUR THINGS, each one the ROM's own spelling:
 *
 * - THE STREAMS ARE POINTERS, not a base and an offset. `bits + o`
 *   with `o` a local meant GCC kept the offset in a stack slot and
 *   reloaded it every code - clr.l, movea.l and addq.l #2 against the
 *   frame - where the ROM holds the stream in A3 and advances it.
 * - THE ACCUMULATOR IS A LOCAL, copied in at entry and out at exit.
 *   Through `int *d6` every increment was a movea.l of the argument
 *   plus a load, an add and a store: four memory accesses per word, in
 *   the arm 31 of 32 calls reach. The ROM's is addq.w #1,D6w. The
 *   write-back at the end keeps the caller's contract - sis_paint_rows
 *   threads it across calls - which is a deviation from the ROM, since
 *   $1A668 saves and restores D6. See the note in rom3.c.
 * - THE DESTINATION IS A MOVING POINTER. `dest[i++]` rescaled the
 *   index into an address every word (addal, lea); the ROM writes
 *   through (A2)+ and compares the pointer against dest+$48, which is
 *   what `dp < end` now is.
 * - THE DECODE IS WORD-WIDE. `unsigned` made the masks andi.l #8191
 *   and the class test cmpi.l #7168; the ROM uses andi.w and cmpi.w,
 *   and uint16_t gets them back. Same narrowing lesson as
 *   src/cpuops.h, on plain operators rather than mul and div.
 *
 * THE SHIFT NO LONGER MASKS, and that rests on an invariant worth
 * stating: b is 0..15 always, because every arm adds at most 14 and
 * the bottom of the loop clears bit 4, so b + 14 <= 29 never carries
 * past bit 4 and the mask leaves 15 at most. The shift count is
 * therefore 3..18 and `& 0x3F` was dead, as was the `s >= 32` arm
 * guarding a case that cannot arise. The ROM relies on exactly the
 * same bound, through moveq #18 and sub.b.
 *
 * THE RUN LOOPS ARE do-while, because k is at least 1 in every arm -
 * ((code >> 7) & 7) + 1 - so the entry test was always taken. That is
 * the ROM's shape too: it writes, decrements, and branches on bge.
 *
 * THEN THE ALLOCATOR, WHICH WAS THE BIGGER HALF. Those four got 1.85x
 * to 1.17x and no further - two more rounds of restructuring measured
 * WORSE (1.28x widening b and k back out, 1.34x counting the run loops
 * on a stop pointer), because the problem had stopped being what the
 * code said and become where GCC put it. It was parking a 16-bit value
 * in an ADDRESS register and testing it with movea/clr/cmp where the
 * and already sets Z, and copying dp to a scratch for every run loop
 * and recomputing it afterwards from k.
 *
 * SIS_REG pins each local to the register the ROM uses for it, so the
 * two prologues agree on who holds what: dp in A2, bits in A3, pen in
 * A1, the bound in A4, count in D2, hi in D3, b in D4, the accumulator
 * in D6. That alone took 1.12x to 1.06x. See the caveat in
 * src/cpuops.h - it is only safe because this routine calls nothing.
 *
 * AND THE LOOP TESTS AT THE BOTTOM. GCC put the bound test at the top
 * with a bra back, 26 cycles a code against the ROM's 16; the tile is
 * always 36 words, so the body always runs at least once and do-while
 * is what the ROM already is. 1.06x to 1.02x.
 *
 * -O2 IS NOT ON THIS ONE, measured TWICE because the body changed
 * shape under it: 1.19x against -Os's 1.17x on the first rewrite, and
 * 1.08x against 1.02x on this one. It loses both times even though the
 * body is all loops. Re-measure rather than assume if the shape
 * changes again.
 *
 * STILL A CANDIDATE FOR MORE ASM, and the clearest piece is in the
 * literal arm: the ROM's asr.w #1,D5w leaves the shifted-out bit in
 * the carry and bcc reads it for free, where we pay btst #0,%d5 plus a
 * branch - ten cycles a literal word - because C cannot say "shift and
 * tell me what fell off". The others are smaller: the reload clears
 * hi's high byte before loading (clr.w) where the ROM lets asl.w #8
 * push the old one out, and the word store goes through a scratch
 * (move.w %d3,%d1; add.w) where the ROM adds into the register it is
 * about to store. Each wants a cpuops.h helper with a portable arm
 * beside it, not a hand-written arm - the rule at the head of that
 * file: the C is the specification.
 *
 * tA and tB are also still reached through the frame in their own
 * arms, pB having been spilled off A5 despite the pin. Those arms are
 * reached on 11 and 6 of the 32 live calls and the load is once per
 * code rather than per word, so it is the smallest of these. Atari
 * does not pass them at all - $1A678 and $1A67E are leas of two
 * constants - and they are parameters here only so host fixtures can
 * stage their own tables. */
void sis_decode_tile(uint16_t *dest, const uint8_t *bits,
                     const uint8_t *pen, const uint8_t *tA,
                     const uint8_t *tB, int *d6)
{
    SIS_REG(uint16_t *, dp, "a2") = dest;
    SIS_REG(const uint8_t *, bp, "a3") = bits;
    SIS_REG(const uint8_t *, pp, "a1") = pen;
    SIS_REG(const uint16_t *, end, "a4") =
        (const uint16_t *)(dest + SIS_TILE_WORDS);
    SIS_REG(const uint8_t *, pA, "a0") = tA;
    SIS_REG(const uint8_t *, pB, "a5") = tB;
    SIS_REG(uint16_t, acc, "d6") = (uint16_t)*d6;
    SIS_REG(uint16_t, b, "d4") = 0;
    SIS_REG(uint8_t, count, "d2") = 0;
    SIS_REG(uint16_t, hi, "d3") = 0;

    do {
        uint16_t v = bitwin16(tile_be32(bp), b);
        uint16_t code = v & 0x1FFFu;
        uint16_t cls = code & 0x1C00u;
        uint16_t k;

        if (v & 0x2000u) {
            if (count == 0) {
                count = *pp++;
                hi = (uint16_t)((uint16_t)*pp++ << 8);
            }
            --count;
            if (code & 1u) {
                acc = (uint16_t)(code >> 1);
            }
            *dp++ = (uint16_t)(hi + (code >> 1));
            b += 14;
        } else if (cls == 0) {
            k = (uint16_t)(((code >> 7) & 7u) + 1u);
            do {
                if (count == 0) {
                    count = *pp++;
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                ++acc;
                *dp++ = (uint16_t)(hi + acc);
            } while (--k);
            b += 7;
        } else if (cls == 0x1C00u) {
            if (count == 0) {
                count = *pp++;
                hi = (uint16_t)((uint16_t)*pp++ << 8);
            }
            --count;
            *dp++ = (uint16_t)(hi + tile_be16(pA + ((code >> 4) & 0x3Eu)));
            b += 9;
        } else if (cls < 0x1001u) {
            uint16_t sv = tile_be16(pB + ((code >> 9) & 0x0Eu));

            k = (uint16_t)(((code >> 7) & 7u) + 1u);
            do {
                if (count == 0) {
                    count = *pp++;
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                *dp++ = (uint16_t)(hi + sv);
            } while (--k);
            b += 7;
        } else {
            uint16_t u = (code & 0x400u) == 0 ? 0x4Eu : 0x4Du;

            k = (uint16_t)(((code >> 7) & 7u) + 1u);
            do {
                if (count == 0) {
                    count = *pp++;
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                *dp++ = (uint16_t)(hi + u);
                u ^= 3u;
            } while (--k);
            b += 7;
        }
        if (b & 0x10u) {
            bp += 2;
        }
        b &= 0xEFu;
    } while (dp < end);
    *d6 = (int)acc;
}

void sis_paint_rows(uint16_t *play, unsigned base,
                    const int16_t *tiles, const uint8_t *pens,
                    unsigned nrows, unsigned start,
                    const struct sis_tilemem *m, int *d6)
{
    unsigned w = base;
    unsigned n;

    for (n = 0; n < nrows; ++n) {
        unsigned nxt;

        /* THE INDEX IS ADDED TO THE POINTER, not to the address:
         * the tile index is signed and routinely negative, and
         * folding it into a uint32_t first is a conversion
         * -Wsign-conversion is right to reject. The ROM has a base
         * in an address register and a signed index in a data one,
         * which is exactly this shape. */
        sis_decode_tile(play + w,
                        SIS_AT(m->tilebit) +
                            (uint32_t)(int32_t)tiles[start + n],
                        SIS_AT(m->penbase) + pens[start + n],
                        m->tA, m->tB, d6);
        nxt = w + 64;
        if (nxt >= SIS_PLAY_WORDS) {
            nxt = w - 0xFC0u;
        }
        w = nxt;
    }
}

int sis_upload(uint16_t *play, const struct sis_tilemem *m,
               const struct sis_upreq *q, int *d6)
{
    /* THE LAST DIRECTORY ENTRY, AND IT IS A LITERAL: $1353E is
     * `movea.l ($0002BE14).l,A0`, which is sis_level_dir's sixth and
     * final long - level 6's header, fetched unconditionally. This was
     * `uint32_t lvl6`, a context field, and only the host fixture ever
     * filled it: on a board struct sis_round_prep leaves it zero, so
     * the two reads below were of addresses 4 and $2A. The round chain
     * is declined there, which is the only reason that never showed. */
    const struct sis_level_header *lvl6 = (const struct sis_level_header *)
        SIS_AT(at_u32(SIS_LEVEL_DIR_ADDR + 5u * 4u));
    unsigned rows = 0;

    if (q->rec != NULL) {
        if (q->gate == 1) {
            unsigned width;
            int span;
            int16_t s1;
            int16_t s8;
            int16_t s2;

            if (q->path == 0x19) {
                width = 0x24;
                span = 0x1E;
            } else {
                /* $13490: both are bytes, and the span is read
                 * signed because $134CC sign-extends it to a word
                 * before the compare below. The cast is that
                 * sign-extension, the same deliberate signed read
                 * the decoder above makes of its run counts. */
                width = q->rec[0];
                span = (int8_t)q->rec[1]; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
            }
            /* $134B0: the shift is 32-bit but $134B2 truncates to
             * a word, and the two subtractions are word wide. */
            s1 = (int16_t)((int16_t)(((int32_t)q->scroll - q->lvlscroll) >> 3) -
                           (int16_t)q->rowoff - 1);
            /* $134BA: copied as a word, then cleared if negative. */
            s8 = s1;
            if (s8 < 0) {
                s8 = 0;
            }
            /* $134C4: negated as a long, then taken as a word. */
            s2 = (int16_t)(-(int32_t)s1);
            if (s2 < 0) {
                s2 = 0;
            }
            if (span > s8 && s2 < 0x21) {
                int d = 3 + (s2 - 1 + q->page) * 64 + q->col;
                /* s8 is clamped non-negative above, so widening
                 * it through uint16_t is exact and keeps the
                 * sign-conversion check satisfied. */
                const uint32_t s8u = (uint16_t)s8;
                unsigned dest;

                if (d < 0) {
                    d += SIS_PLAY_WORDS;
                }
                dest = (unsigned)d;
                /* $13520: the clamp and the row count are word
                 * then byte wide. */
                s2 = (int16_t)(span - s1);
                if (s2 > 0x21) {
                    s2 = 0x21;
                }
                rows = (uint8_t)((int16_t)(s2 + s1) - s8);
                if (q->path == 0x19) {
                    uint32_t penrow = rd_be32(lvl6->pf_c) +
                        0x4Eu + s8u;
                    /* $13544: the index is the low word of the
                     * data block's own address, taken from the
                     * register rather than read through it. */
                    uint32_t tilerow = rd_be32(lvl6->pf_src) +
                        (uint32_t)(((int32_t)(int16_t)q->recaddr +
                                    s8) * 2);

                    for (unsigned n = 0; n < rows; ++n) {
                        if (dest >= SIS_PLAY_WORDS) {
                            dest -= SIS_PLAY_WORDS;
                        }
                        sis_decode_tile(play + dest,
                                        SIS_AT(m->tilebit +
                                               at_u16(tilerow)),
                                        SIS_AT(m->penbase +
                                               at_b(penrow)),
                                        m->tA, m->tB, d6);
                        dest += 64;
                        penrow += 1;
                        tilerow += 2;
                    }
                } else {
                    /* $135C4: the payload starts two bytes past
                     * the block, then skips s8 whole rows. */
                    const uint8_t *src = q->rec + 2u +
                        (size_t)(width * s8u * 2u);

                    for (unsigned n = 0; n < rows; ++n) {
                        unsigned k;

                        if (dest >= SIS_PLAY_WORDS) {
                            dest -= SIS_PLAY_WORDS;
                        }
                        for (k = 0; k < width; ++k) {
                            play[dest++] = tile_be16(src);
                            src += 2u;
                        }
                        dest += 64 - width;
                    }
                }
            }
        }
        if (q->tail != NULL) {
            unsigned n = q->tail[1];
            unsigned at = q->tail[0];
            unsigned i;

            for (i = 0; i < n; ++i) {
                q->copyp[at + i] = q->tail[2 + i];
            }
        }
    }
    return (int)rows;
}

/* $16F6C: the base row count, the LEVEL the branch tests, and the row
 * step in words. */
#define PR_ROWS 0x20
#define PR_LEVEL 4
#define PR_STEP 64

/* THE TWO BASES ARE INSTRUCTION LITERALS. $16FFC adds $800E4 to the
 * tile word and $16FF0 adds $2BE18 to the pen byte, both as addi.l
 * immediates, so neither is anything a caller chooses. $2BE18 is the
 * byte AFTER sis_level_dir's six longs, which is what pins both the
 * directory's length and this table's start. */
#define PR_TILEBASE 0x800E4u
#define PR_PENBASE 0x2BE18u

void sis_16f6c(uint16_t *play, const struct sis_tilemem *m, int *d6)
{
    /* NO CONTEXT. struct sis_paintreq held four fields and every one
     * was already somewhere the ROM reads it absolutely: `hdrptr` is
     * $400474, the cell the map calls sis_lvlrec ($16F70 loads it into
     * A2 and never lets go); `state` is $400394, the LEVEL word
     * ($16FAC); and `tilebase`/`penbase` are the two immediates above.
     * Only the host fixtures ever filled any of them. */
    const struct sis_level_header *lvl = (const struct sis_level_header *)
        SIS_AT(at_u32(SIS_LVLREC_ADDR));
    uint32_t tiles = rd_be32(lvl->pf_src);
    uint32_t pens = rd_be32(lvl->pf_c);
    unsigned rows = PR_ROWS;
    unsigned dest = 3;
    unsigned n;

    /* $16FAC: a word compare on the level word. */
    if (at_u16(SIS_LEVEL_ADDR) == PR_LEVEL) {
        /* $16FB8: one adjustment, as a word, applied to both
         * tables and to the run. */
        int16_t adj = (int16_t)((int16_t)rd_be16(lvl->origin_up) >> 3);

        adj = (int16_t)(adj - 1);
        /* The adjustment is signed and routinely negative: a zero
         * header scroll gives -1, which walks both tables back.
         * The sums stay signed so that is explicit. */
        tiles = (uint32_t)((int32_t)tiles + (int32_t)adj * 2);
        pens = (uint32_t)((int32_t)pens + (int32_t)adj);
        rows += 1u;
        /* $16FD0: step back one row, with the loop's own wrap. */
        if (dest < PR_STEP) {
            dest += SIS_PLAY_WORDS;
        }
        dest -= PR_STEP;
    }

    for (n = 0; n < rows; ++n) {
        uint32_t at = tiles + (uint32_t)(n * 2u);
        int16_t tile = (int16_t)at_u16(at);
        uint8_t pen = at_b(pens + n);

        sis_decode_tile(play + dest,
                        SIS_AT(PR_TILEBASE) + (uint32_t)(int32_t)tile,
                        SIS_AT(PR_PENBASE) + pen,
                        m->tA, m->tB, d6);
        /* $1700E: the wrap is checked after the step, unlike the
         * uploader's, which checks before the decode. */
        dest += PR_STEP;
        if (dest >= SIS_PLAY_WORDS) {
            dest -= SIS_PLAY_WORDS;
        }
    }
}

/* The screen row the walk stops at, and the column it starts
 * each row from. */
#define TZ_ROWS 0x1E
#define TZ_COL 3

void sis_16e8e(int8_t start)
{
    uint8_t row = (uint8_t)start;

    /* $16EBC: the condition is tested first and exits on
     * equality, so the byte counter is what bounds a high
     * start. */
    while (row != TZ_ROWS) {
        uint32_t at = bios_vaddr(TZ_COL, (int8_t)row);
        uint8_t k = 0;

        /* $16EB0: a do-while, so all 36 words go either way. */
        do {
            *SIS_AT(at) = 0;
            *SIS_AT(at + 1u) = 0;
            at += 2u;
            ++k;
        } while (k != SIS_TILE_WORDS);
        ++row;
    }
}
