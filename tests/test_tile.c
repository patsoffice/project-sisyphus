/* Host parity tests for src/tile.c. Decoder vectors come from
 * the independent Python model in /tmp/tile_model.py, which
 * implements the same flag-prefixed bitstream from the
 * decompile: flag, class-0 run, table A and B, dither, with pen
 * reloads mid-stream. Painter and uploader tests reuse that
 * stream; every row starts with a flag-setting code, so rows
 * reproduce identically under the threaded accumulator. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tile.h"

#include "bios.h"     /* BIOS_VBASE and the two cells beside it */
#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "memmap.h"   /* the cells and tables $16F6C and $1344C read */

static int failures = 0;

static void put32m(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1] = (uint8_t)(v >> 16);
    mem[off + 2] = (uint8_t)(v >> 8);
    mem[off + 3] = (uint8_t)v;
}

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
}

/* Model byte stream and pen pairs. */
static const uint8_t tbits[] = {
    0x80, 0x04, 0x3B, 0x8C, 0x7A, 0xF8, 0x00, 0x43,
    0x39, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t tpens[] = {
    5, 0x02, 10, 0x03, 25, 0x04, 40, 0x05
};
static const uint8_t tAbytes[] = {
    0x00, 0x10, 0x00, 0x20, 0x00, 0x30, 0x00, 0x40,
    0x00, 0x50, 0x00, 0x60, 0x00, 0x70, 0x00, 0x80,
    0x00, 0x90, 0x00, 0xA0, 0x00, 0xB0, 0x00, 0xC0,
    0x00, 0xD0, 0x00, 0xE0, 0x00, 0xF0, 0x01, 0x00
};
static const uint8_t tBbytes[] = {
    0x01, 0x00, 0x01, 0x10, 0x01, 0x20, 0x01, 0x30,
    0x01, 0x40, 0x01, 0x50, 0x01, 0x60, 0x01, 0x70
};
static const uint16_t twant[] = {
    0x0200, 0x0201, 0x0202, 0x0203, 0x0204, 0x0305,
    0x0306, 0x0307, 0x0308, 0x0340, 0x0410, 0x0410,
    0x0410, 0x0410, 0x0410, 0x0510, 0x0510, 0x0510,
    0x044D, 0x044E, 0x044D, 0x044E, 0x044D, 0x044E,
    0x044D, 0x044E, 0x0400, 0x0401, 0x0402, 0x0403,
    0x0404, 0x0405, 0x0406, 0x0407, 0x0460, 0x0400
};
/* Live ROM tables the $1A668 decoder reads, copied from
 * Ghidra at $2499A/$249DA for the model cross-check. */
static const uint8_t tAlive[] = {
    0x01, 0x5F, 0x01, 0x60, 0x01, 0x72, 0x01, 0x71,
    0x01, 0x51, 0x01, 0x52, 0x0E, 0x5D, 0x01, 0xC4,
    0x01, 0xC5, 0x0E, 0x90, 0x0E, 0x91, 0x02, 0x45,
    0x00, 0x3F, 0x01, 0x2A, 0x01, 0xA0, 0x00, 0x40,
    0x0D, 0x55, 0x01, 0x6A, 0x00, 0x41, 0x0D, 0x54,
    0x00, 0x1F, 0x01, 0x9F, 0x01, 0xD3, 0x01, 0xD6,
    0x04, 0x3B, 0x02, 0xDD, 0x02, 0x44, 0x01, 0x68,
    0x04, 0x26, 0x0D, 0xDA, 0x0D, 0xD9, 0x01, 0x9A
};
static const uint8_t tBlive[] = {
    0xAB, 0xCD, 0x00, 0x00, 0x00, 0x8A, 0x00, 0xAB,
    0x01, 0x73, 0x20, 0x47, 0x61, 0x6D, 0x65, 0x20
};
/* Live-table expectations from tests/models/tile_model.py. */
static const uint16_t tlive[] = {
    0x0200, 0x0201, 0x0202, 0x0203, 0x0204, 0x0305,
    0x0306, 0x0307, 0x0308, 0x0471, 0x0300, 0x0300,
    0x0300, 0x0300, 0x0300, 0x0400, 0x0400, 0x0400,
    0x044D, 0x044E, 0x044D, 0x044E, 0x044D, 0x044E,
    0x044D, 0x044E, 0x0400, 0x0401, 0x0402, 0x0403,
    0x0404, 0x0405, 0x0406, 0x0407, 0x0552, 0x0400
};
static const uint16_t twant4[] = {
    0x0400, 0x0401, 0x0402, 0x0403, 0x0404, 0x0405,
    0x0406, 0x0407, 0x0408, 0x0440, 0x0510, 0x0510,
    0x0510, 0x0510, 0x0510, 0x0510, 0x0510, 0x0510,
    0x044D, 0x044E, 0x044D, 0x044E, 0x044D, 0x044E,
    0x044D, 0x054E, 0x0500, 0x0501, 0x0502, 0x0503,
    0x0504, 0x0505, 0x0506, 0x0507, 0x0560, 0x0500
};

/* $16E8E fixture: a video window with the BIOS mode word and
 * shift table beside it. The expected counts and bounds below
 * come from tests/models/tile_model.py, which prints them. */
/* THE REAL VIDEO CELLS, since bios_vaddr names them itself now.
 * The image below is sized from TZ_VID, so it follows. */
#define TZ_VID BIOS_VBASE
#define TZ_WIN 2048u
#define TZ_SENT 0x1111u
#define TZ_MODE BIOS_VMODE_CELL
#define TZ_SHTAB BIOS_VSHTAB

/* Heap images: an out-of-range offset meets an ASan redzone
 * and aborts instead of landing in .bss padding. calloc keeps
 * the old zeroed-array start state. */
static uint8_t *tz_mem;

static uint16_t tz_rd(uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)tz_mem[off] << 8) |
                      tz_mem[off + 1u]);
}

static void tz_base(int32_t mode)
{
    unsigned int k;

    memset(tz_mem, 0, TZ_VID + TZ_WIN * 2u);
    for (k = 0; k < TZ_WIN; k++) {
        tz_mem[TZ_VID + k * 2u] = (uint8_t)(TZ_SENT >> 8);
        tz_mem[TZ_VID + k * 2u + 1u] = (uint8_t)TZ_SENT;
    }
    tz_mem[TZ_MODE] = (uint8_t)((uint32_t)mode >> 8);
    tz_mem[TZ_MODE + 1u] = (uint8_t)mode;
    tz_mem[TZ_SHTAB] = 0;
    tz_mem[TZ_SHTAB + 2u] = 6;
}

static void tz_run(int32_t start)
{
    /* NOTHING TO WIRE: bios_vaddr names the three video cells itself
     * now, so TZ_VID, TZ_MODE and TZ_SHTAB are the map's addresses
     * and this block stages them in place. The image pointer has to
     * be live instead, since SIS_AT resolves through it. */
    sis_host_image = tz_mem;
    sis_16e8e((int8_t)start);
}

/* How many words in the window the call cleared, and where the
 * run of cleared words begins and ends. */
static unsigned int tz_cleared(void)
{
    unsigned int k;
    unsigned int n = 0;

    for (k = 0; k < TZ_WIN; k++) {
        if (tz_rd(TZ_VID + k * 2u) == 0)
            n++;
    }
    return n;
}

static uint32_t tz_edge(int last)
{
    unsigned int k;
    uint32_t at = 0;
    int seen = 0;

    for (k = 0; k < TZ_WIN; k++) {
        if (tz_rd(TZ_VID + k * 2u) != 0)
            continue;
        if (!seen || last) {
            at = k * 2u;
            seen = 1;
        }
    }
    return at;
}

/* $16F6C fixture: a flat image holding the level header, its
 * tile and pen tables, and the two streams the decoder reads.
 * Every tile word and pen byte is staged the same, so every
 * painted row comes out identical and the checks can be about
 * the row set rather than the pixels. The ROM's streams live in
 * the Slapstic window, which no ported module may read, so the
 * image carries them as bytes like the port expects. */
/* THE REAL ADDRESSES, every one of them. The four that were this
 * fixture's own - a header cell at $100, a state word at $700 and two
 * stream bases at $1000 and $2000 - were struct sis_paintreq's four
 * fields, and the routine reads sis_lvlrec, the level word and the two
 * addi.l immediates $800E4 and $2BE18 instead. Staging at $100 would
 * now be staging where nothing reads.
 *
 * THE IMAGE HAS TO SPAN $2BE18 PLUS A TILE'S WORTH, which is why it
 * is $401000 rather than $8000: the pen base is past the level
 * directory in ROM and sis_lvlrec is in work RAM at $400474. */
#define PR_IMG 0x401000u
#define PR_HDRPTR SIS_LVLREC_ADDR
#define PR_HDR 0x200u
#define PR_TILES 0x400u
#define PR_PENS 0x600u
#define PR_STATEC SIS_LEVEL_ADDR
#define PR_TILEBASE 0x800E4u
#define PR_PENBASE 0x2BE18u
#define PR_SENT 0x1111u

static uint8_t *pr_mem;
static uint16_t pr_play[SIS_PLAY_WORDS];

static void pr_base(int32_t state, int32_t scroll)
{
    unsigned int k;

    memset(pr_mem, 0, PR_IMG);
    put32m(pr_mem, PR_HDRPTR, PR_HDR);
    put32m(pr_mem, PR_HDR + 4u, PR_TILES);
    put32m(pr_mem, PR_HDR + 0x2Au, PR_PENS);
    pr_mem[PR_HDR + 0x12u] = (uint8_t)((uint32_t)scroll >> 8);
    pr_mem[PR_HDR + 0x13u] = (uint8_t)scroll;
    pr_mem[PR_STATEC] = (uint8_t)((uint32_t)state >> 8);
    pr_mem[PR_STATEC + 1u] = (uint8_t)state;
    /* Non-zero stream bytes, so a painted row is never all
     * sentinel by accident. */
    for (k = 0; k < 0x1000u; k++) {
        pr_mem[PR_TILEBASE + k] = 0xA5;
        pr_mem[PR_PENBASE + k] = 0x5A;
    }
    for (k = 0; k < SIS_PLAY_WORDS; k++)
        pr_play[k] = (uint16_t)PR_SENT;
}

static void pr_run(void)
{
    struct sis_tilemem m;
    int d6 = 0;

    memset(&m, 0, sizeof m);
    sis_host_image = pr_mem;
    m.tilebit = PR_TILEBASE;
    m.penbase = PR_PENBASE;
    m.tA = tAbytes;
    m.tB = tBbytes;
    sis_16f6c(pr_play, &m, &d6);
}

/* How many 36-word rows left the sentinel behind, and where the
 * first of them starts. */
static unsigned int pr_rows(void)
{
    unsigned int k;
    unsigned int n = 0;

    for (k = 0; k < SIS_PLAY_WORDS; k += 64u) {
        if (pr_play[k + 3u] != PR_SENT)
            n++;
    }
    return n;
}

static unsigned int pr_first(void)
{
    unsigned int k;

    for (k = 0; k < SIS_PLAY_WORDS; k++) {
        if (pr_play[k] != PR_SENT)
            return k;
    }
    return SIS_PLAY_WORDS;
}

/* Every painted row holds the same 36 words as the row at
 * `first`, which is what says the run is uniform. */
static int pr_uniform(unsigned int first)
{
    unsigned int r;
    unsigned int k;

    for (r = 0; r < SIS_PLAY_WORDS; r += 64u) {
        if (pr_play[r + (first % 64u)] == PR_SENT)
            continue;
        for (k = 0; k < 36u; k++) {
            if (pr_play[r + (first % 64u) + k] !=
                pr_play[first + k])
                return 0;
        }
    }
    return 1;
}

int main(void)
{
    static uint16_t dest[64];
    static uint16_t play[SIS_PLAY_WORDS];
    struct sis_tilemem m;
    /* PAST $2BE18, because the uploader's $19 path reads the level
     * directory's last entry at $2BE14 where it used to be handed a
     * header base. 2048 bytes covered the fixture's own addresses. */
    uint8_t *mem = calloc(0x2C000u, 1u);
    int d6 = 0;
    int i;

    tz_mem = calloc(TZ_VID + TZ_WIN * 2u, 1u);
    pr_mem = calloc(PR_IMG, 1u);
    if (mem == NULL || tz_mem == NULL || pr_mem == NULL) {
        printf("no memory for image\n");
        free(mem);
        free(tz_mem);
        free(pr_mem);
        return 1;
    }

    /* Decoder: exact 36-word stream, all six paths. */
    memset(dest, 0, sizeof dest);
    sis_decode_tile(dest, tbits, tpens, tAbytes, tBbytes, &d6);
    for (i = 0; i < 36; ++i) {
        if (dest[i] != twant[i]) {
            printf("FAIL word %d: got %04x want %04x\n", i,
                   dest[i], twant[i]);
            failures++;
        }
    }
    if (failures == 0) {
        printf("ok decoder 36 words\n");
    }

    /* Decoder with the live ROM tables: model-pinned. */
    memset(dest, 0, sizeof dest);
    d6 = 0;
    sis_decode_tile(dest, tbits, tpens, tAlive, tBlive, &d6);
    for (i = 0; i < 36; ++i) {
        if (dest[i] != tlive[i]) {
            printf("FAIL live word %d: got %04x want %04x\n", i,
                   dest[i], tlive[i]);
            failures++;
        }
    }
    if (failures == 0) {
        printf("ok decoder live tables\n");
    }
    check(d6 == 7, "decoder live d6");

    /* Painter: tile offsets are byte valued and pen bytes are
     * stream offsets, so rows at tile 0 and 18 with pen byte 4
     * share the offset-4 vectors. */
    memset(&m, 0, sizeof m);
    sis_host_image = mem;
    m.tilebit = 0x100;
    m.penbase = 0x200;
    m.tA = tAbytes;
    m.tB = tBbytes;
    memcpy(mem + 0x100, tbits, sizeof tbits);
    memcpy(mem + 0x100 + 18, tbits, sizeof tbits);
    memcpy(mem + 0x200, tpens, sizeof tpens);
    {
        static const int16_t tiles[2] = { 0, 18 };
        static const uint8_t pens[2] = { 4, 4 };

        memset(play, 0, sizeof play);
        d6 = 0;
        sis_paint_rows(play, 3, tiles, pens, 2, 0, &m, &d6);
        for (i = 0; i < 36; ++i) {
            if (play[3 + i] != twant4[i] ||
                play[67 + i] != twant4[i]) {
                printf("FAIL paint row word %d\n", i);
                failures++;
                break;
            }
        }
        if (failures == 0) {
            printf("ok painter two rows\n");
        }
    }
    {
        static const int16_t tiles[2] = { 0, 0 };
        static const uint8_t pens[2] = { 0, 0 };

        memset(play, 0xAA, sizeof play);
        d6 = 0;
        sis_paint_rows(play, SIS_PLAY_WORDS - 64, tiles, pens, 2,
                       0, &m, &d6);
        for (i = 0; i < 36; ++i) {
            if (play[SIS_PLAY_WORDS - 64 + i] != twant[i] ||
                play[i] != twant[i]) {
                printf("FAIL paint wrap word %d\n", i);
                failures++;
                break;
            }
        }
        if (failures == 0) {
            printf("ok painter wrap\n");
        }
    }

    /* Uploader raw path, staged the way the ROM reads it: the
     * width and span are the first two BYTES of the request's
     * data block, and the payload words follow at +2, big-endian
     * like the rest of the image.
     *
     * The numbers are the same case
     * tests/phosphor/diff_1344c.rhai runs on the board, so the
     * two agree by construction. The old fixture here staged the
     * width and span as words and compensated by moving the
     * payload, which is how it certified the port's misreading
     * instead of catching it (project-sisyphus-y30z). */
    {
        static uint8_t rec[2 + 256 * 2];
        static const uint16_t tail[] = { 5, 3, 0x11, 0x22, 0x33 };
        static uint16_t copyp[16];
        struct sis_upreq q;
        int rows;

        memset(rec, 0, sizeof rec);
        memset(play, 0, sizeof play);
        memset(copyp, 0, sizeof copyp);
        rec[0] = 2;
        rec[1] = 0x21;
        for (i = 0; i < 256; ++i) {
            rec[2 + i * 2] = (uint8_t)((0x100u + (unsigned)i) >> 8);
            rec[2 + i * 2 + 1] = (uint8_t)(0x100u + (unsigned)i);
        }
        memset(&q, 0, sizeof q);
        q.rec = rec;
        q.recaddr = 0;
        q.tail = tail;
        q.gate = 1;
        q.path = 0;
        q.col = 1;
        q.rowoff = 0;
        q.scroll = 0x100;
        q.lvlscroll = 0x80;
        q.page = 0;
        q.copyp = copyp;
        d6 = 0;
        rows = sis_upload(play, &m, &q, &d6);
        check(rows == 18, "upload raw rows");
        /* The source starts 30 payload words in: width 2 times
         * the row offset 15. */
        check(play[0xFC4] == 0x11E && play[0xFC5] == 0x11F,
              "upload raw first row");
        check(play[0x4] == 0x120 && play[0x5] == 0x121,
              "upload raw wrapped row");
        check(play[0x404] == 0x11E + 34 &&
              play[0x404 + 1] == 0x11E + 35,
              "upload raw last row");
        check(copyp[5] == 0x11 && copyp[6] == 0x22 &&
              copyp[7] == 0x33, "upload tail copy");
    }

    /* Uploader $19 path: one shared stream across 30 rows. */
    {
        static const uint8_t rec[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
        struct sis_upreq q;
        int rows;
        int r;

        memset(play, 0, sizeof play);
        memset(mem + 0x600 + 0x4E, 4, 30);
        /* THE DIRECTORY'S LAST ENTRY NAMES THE HEADER, which is how
         * the routine finds it: $1353E is
         * `movea.l ($0002BE14).l,A0`. The header stays at $400 and
         * only the way in changed. */
        put32m(mem, SIS_LEVEL_DIR_ADDR + 5u * 4u, 0x400);
        put32m(mem, 0x400 + 4u, 0x500);
        put32m(mem, 0x400 + 0x2A, 0x600);
        memset(&q, 0, sizeof q);
        q.rec = rec;
        /* The $19 tile index is the low word of this block's own
         * emulated address, so zero keeps the run on table entry
         * zero as before. */
        q.recaddr = 0;
        q.tail = NULL;
        q.gate = 1;
        q.path = 0x19;
        q.col = 0;
        q.rowoff = 0;
        q.scroll = 0;
        q.lvlscroll = 0;
        q.page = 0;
        q.copyp = NULL;
        d6 = 0;
        rows = sis_upload(play, &m, &q, &d6);
        check(rows == 30, "upload tile rows");
        for (r = 0; r < 30; r += 7) {
            for (i = 0; i < 36; ++i) {
                if (play[3 + r * 64 + i] != twant4[i]) {
                    printf("FAIL tile row %d word %d\n", r, i);
                    failures++;
                    break;
                }
            }
        }
        if (failures == 0) {
            printf("ok upload tile rows\n");
        }
    }

    /* $16E8E: the row-table zeroer. Counts and bounds from
     * tests/models/tile_model.py. */
    {
        tz_base(0);
        tz_run(4);
        check((tz_cleared() == 936u), "tz m0 start4 count");
        check((tz_edge(0) == 0x0206u), "tz m0 start4 first");
        check((tz_edge(1) == 0x0ECCu), "tz m0 start4 last");
    }

    {
        tz_base(0);
        tz_run(0);
        check((tz_cleared() == 1080u), "tz m0 start0 count");
        check((tz_edge(0) == 0x0006u), "tz m0 start0 first");
        check((tz_edge(1) == 0x0ECCu), "tz m0 start0 last");
    }

    {
        tz_base(0);
        tz_run(29);
        check((tz_cleared() == 36u), "tz m0 start29 count");
        check((tz_edge(0) == 0x0E86u), "tz m0 start29 first");
        check((tz_edge(1) == 0x0ECCu), "tz m0 start29 last");
    }

    /* The loop tests before the body, so the boundary start
     * clears nothing at all. */
    {
        tz_base(0);
        tz_run(30);
        check((tz_cleared() == 0u), "tz m0 start30 count");
    }

    /* The rotated layout overlaps its runs between rows, so 26
     * rows of 36 words touch 61 distinct ones. */
    {
        tz_base(1);
        tz_run(4);
        check((tz_cleared() == 61u), "tz m1 start4 count");
        check((tz_edge(0) == 0x0198u), "tz m1 start4 first");
        check((tz_edge(1) == 0x0210u), "tz m1 start4 last");
    }

    /* $16F6C: the painter's wrapper. Row counts and starts match
     * tests/phosphor/diff_16f6c.rhai against the live ROM. */
    {
        pr_base(0, 0);
        pr_run();
        check((pr_rows() == 32u), "pr plain rows");
        check((pr_first() == 3u), "pr plain first");
        check((pr_uniform(3u)), "pr plain uniform");
    }

    /* State 4 grows the run to 33 and steps the first row back
     * one, which wraps to the end of the window. */
    {
        pr_base(4, 0);
        pr_run();
        check((pr_rows() == 33u), "pr state4 rows");
        check((pr_first() == 3u), "pr state4 first");
        check((pr_play[4035] != PR_SENT), "pr state4 wrapped row");
    }

    /* The scroll shifts which tile and pen each row takes, not
     * where the rows land, so the row set is unchanged. */
    {
        pr_base(4, 0x40);
        pr_run();
        check((pr_rows() == 33u), "pr scroll rows");
        check((pr_play[4035] != PR_SENT), "pr scroll wrapped row");
    }

    /* The state test is an equality, so 5 takes the plain run. */
    {
        pr_base(5, 0);
        pr_run();
        check((pr_rows() == 32u), "pr state5 rows");
        check((pr_first() == 3u), "pr state5 first");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        free(tz_mem);
        free(pr_mem);
        return 1;
    }
    printf("all tile tests pass\n");
    free(mem);
    free(tz_mem);
    free(pr_mem);
    return 0;
}
