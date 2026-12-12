/* Tile uploader, row painter, and bitstream decoder. Wrap and
 * packing constants mirror the ROM byte arithmetic in word
 * units: rows are 64 words, the painter wraps back 0xFC0 words
 * past word 0x1000, and the uploader wraps back 0x800 words
 * past the same line while pulling low starts up 0x1000 words.
 */
#include "tile.h"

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

/* Each run byte below is read as signed on purpose: the encoder
 * packs the run count as an int8_t, matching the 68010's
 * move.b/ext.w read of the same stream, so the (int8_t) cast is
 * the deliberate sign-extension and not a misuse. */
void sis_decode_tile(uint16_t *dest, const uint8_t *bits,
                     const uint8_t *pen, const uint8_t *tA,
                     const uint8_t *tB, int *d6)
{
    unsigned b = 0;
    unsigned o = 0;
    int count = 0;
    uint16_t hi = 0;
    const uint8_t *pp = pen;
    unsigned i = 0;

    while (i < SIS_TILE_WORDS) {
        uint32_t w = tile_be32(bits + o);
        unsigned s = (0x12u - b) & 0x3Fu;
        unsigned v = s >= 32 ? 0u : (w >> s);
        unsigned code = v & 0x1FFFu;
        unsigned cls = code & 0x1C00u;
        unsigned k;
        unsigned j;

        if (v & 0x2000u) {
            if (count == 0) {
                count = (int8_t)*pp++; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                hi = (uint16_t)((uint16_t)*pp++ << 8);
            }
            --count;
            if (code & 1u) {
                *d6 = (int)(code >> 1);
            }
            dest[i++] = (uint16_t)(hi + (code >> 1));
            b += 14;
        } else if (cls == 0) {
            k = ((code >> 7) & 7u) + 1u;
            for (j = 0; j < k; ++j) {
                if (count == 0) {
                    count = (int8_t)*pp++; // NOLINT(bugprone-signed-char-misuse,cert-str34-c) // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                *d6 += 1;
                dest[i++] = (uint16_t)(hi + (unsigned)*d6);
            }
            b += 7;
        } else if (cls == 0x1C00u) {
            if (count == 0) {
                count = (int8_t)*pp++; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                hi = (uint16_t)((uint16_t)*pp++ << 8);
            }
            --count;
            dest[i++] = (uint16_t)(hi + tile_be16(tA + ((code >> 4) & 0x3Eu)));
            b += 9;
        } else if (cls < 0x1001u) {
            uint16_t sv = tile_be16(tB + ((code >> 9) & 0x0Eu));

            k = ((code >> 7) & 7u) + 1u;
            for (j = 0; j < k; ++j) {
                if (count == 0) {
                    count = (int8_t)*pp++; // NOLINT(bugprone-signed-char-misuse,cert-str34-c) // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                dest[i++] = (uint16_t)(hi + sv);
            }
            b += 7;
        } else {
            unsigned u = (code & 0x400u) == 0 ? 0x4Eu : 0x4Du;

            k = ((code >> 7) & 7u) + 1u;
            for (j = 0; j < k; ++j) {
                if (count == 0) {
                    count = (int8_t)*pp++; // NOLINT(bugprone-signed-char-misuse,cert-str34-c) // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                    hi = (uint16_t)((uint16_t)*pp++ << 8);
                }
                --count;
                dest[i++] = (uint16_t)(hi + u);
                u ^= 3u;
            }
            b += 7;
        }
        if (b & 0x10u) {
            o += 2;
        }
        b &= 0xEFu;
    }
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

        sis_decode_tile(play + w, m->mem + m->tilebit +
                        (uint32_t)(int32_t)tiles[start + n],
                        m->mem + m->penbase + pens[start + n],
                        m->tA, m->tB, d6);
        nxt = w + 64;
        if (nxt >= SIS_PLAY_WORDS) {
            nxt = w - 0xFC0u;
        }
        w = nxt;
    }
}

int sis_upload(uint16_t *play, const struct sis_tilemem *m,
               uint32_t lvl6, const struct sis_upreq *q, int *d6)
{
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
                    uint32_t penrow = tile_be32(m->mem + lvl6 + 0x2A) +
                        0x4Eu + s8u;
                    /* $13544: the index is the low word of the
                     * data block's own address, taken from the
                     * register rather than read through it. */
                    uint32_t tilerow = tile_be32(m->mem + lvl6 + 4) +
                        (uint32_t)(((int32_t)(int16_t)q->recaddr +
                                    s8) * 2);

                    for (unsigned n = 0; n < rows; ++n) {
                        if (dest >= SIS_PLAY_WORDS) {
                            dest -= SIS_PLAY_WORDS;
                        }
                        sis_decode_tile(play + dest,
                                        m->mem + m->tilebit +
                                        tile_be16(m->mem + tilerow),
                                        m->mem + m->penbase +
                                        m->mem[penrow], m->tA, m->tB,
                                        d6);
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

/* $16F6C: the base row count, the state the branch tests, and
 * the row step in words. */
#define PR_ROWS 0x20
#define PR_STATE 4
#define PR_STEP 64

void sis_16f6c(uint16_t *play, const struct sis_tilemem *m,
               const struct sis_paintreq *q, int *d6)
{
    uint32_t hdr = tile_be32(m->mem + q->hdrptr);
    uint32_t tiles = tile_be32(m->mem + hdr + 4u);
    uint32_t pens = tile_be32(m->mem + hdr + 0x2Au);
    unsigned rows = PR_ROWS;
    unsigned dest = 3;
    unsigned n;

    /* $16FAC: a word compare on the state cell. */
    if (tile_be16(m->mem + q->state) == PR_STATE) {
        /* $16FB8: one adjustment, as a word, applied to both
         * tables and to the run. */
        int16_t adj = (int16_t)((int16_t)tile_be16(m->mem + hdr + 0x12u) >> 3);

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
        int16_t tile = (int16_t)tile_be16(m->mem + at);
        uint8_t pen = m->mem[pens + n];

        sis_decode_tile(play + dest,
                        m->mem + q->tilebase + (uint32_t)(int32_t)tile,
                        m->mem + q->penbase + pen, m->tA, m->tB, d6);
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

void sis_16e8e(uint8_t *mem, const struct bios_video *v, int8_t start)
{
    uint8_t row = (uint8_t)start;

    /* $16EBC: the condition is tested first and exits on
     * equality, so the byte counter is what bounds a high
     * start. */
    while (row != TZ_ROWS) {
        uint32_t at = bios_vaddr(mem, v, TZ_COL, (int8_t)row);
        uint8_t k = 0;

        /* $16EB0: a do-while, so all 36 words go either way. */
        do {
            mem[at] = 0;
            mem[at + 1u] = 0;
            at += 2u;
            ++k;
        } while (k != SIS_TILE_WORDS);
        ++row;
    }
}
