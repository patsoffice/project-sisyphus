/* Host tests for src/machine.c, the setup-machine leaves, and
 * for the two BIOS entries they lean on (FUN_00031d0 as
 * bios_vinit and FUN_000383a as bios_tpoke).
 *
 * These are all clears, copies and sequences, so the assertions
 * are direct: which cells changed, which did not, and how many
 * frames went by. $28CA6 and $11428 pace on $28DEA, so a feeder
 * thread supplies the ticks, the same trick test_frame.c uses.
 */
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
#define _POSIX_C_SOURCE 199309L
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "machine.h"
#include "membus.h"
#include "memmap.h"
#include "terrain.h"

/* The first 0x8000 is full to 0x7F00. $11452 is the integration
 * point for nine leaf fixtures at once, so its own live where there
 * is room: 0x8000 up belongs to t_11452 and t_1101e, 0xF000 to
 * t_counter, and 0x10000 up to t_1464a - whose arm-record arrays
 * alone want 0x1300. */
/* Heap image: an out-of-range offset meets an ASan redzone
 * and aborts instead of landing in .bss padding. calloc keeps
 * the old zeroed-array start state. */
/* $88000 AND NOT $18000, which is the Slapstic window's doing.
 * $2BC5C, $2FF28 and $2FF40 take their addresses as CONSTANTS now,
 * the way the ROM holds them as instruction literals, so the host
 * arm reaches $080000, $080080, $086984, $087A28 and $087A48
 * through SIS_AT - and the image has to be big enough to contain
 * them. The fixture used to relocate the window into a few hundred
 * bytes; that is what forced the port to pass a context, and the
 * context is what put register loads BETWEEN the window accesses
 * on the board. The image is calloc'd, so this costs address
 * space and a longer memset, not resident memory. */
/* PAST $400666, because $16EC6 and $1A444 reach the two access
 * argument cells where they live - sis_access_idx_arg and
 * sis_access_fixed_arg - rather than through a context field. It was
 * $88000, which covered the Slapstic window and nothing in work RAM. */
#define MEM_BYTES 0x401000u
static uint8_t *mem;
static int failures;

/* The playfield, the status bar, the text layer and the BIOS
 * cells, all placed where a 24 KB image can hold them. */
#define M_PLAY 0x0000u
#define M_SRC 0x2200u
#define M_DST 0x2400u
#define M_TEXT 0x3000u
#define M_TEXTEND 0x3F00u
#define M_CFG 0x4000u
#define M_SIG 0x4002u
#define M_MODE 0x4004u
#define M_CELLS 0x4010u
#define M_TAB 0x4020u
#define M_FLAGS 0x4030u
#define M_DESC 0x4040u
#define M_STR 0x4060u
#define M_RECS 0x4800u
#define M_QUEUE 0x4A00u
#define M_F3F0 0x4A40u
#define M_F39A 0x4A41u
#define M_SCRATCH 0x4B00u
/* The four stride-$60 foe slots the $10FCE walk ticks, clear of
 * everything above and of the 0x8000 block t_11452 owns. */
#define M_FOES 0x5000u
/* No M_ACIDS: sis_acidall reaches its seven stride-$42 records at
 * $401482 absolutely, and they are dead in a fresh image. */

/* $2A24's four registration slots. M_TAB and M_FLAGS above are
 * already the $401F04/$401F1C pair bios_vinit blanks and bios_dereg
 * scans - $2A24 fills the same table, so they are reused here and
 * only the four parallel arrays are new. */
#define M_RDEST 0x4A50u /* four words */
#define M_RATTR 0x4A58u /* four words */
#define M_RZERO 0x4A60u /* four words */
#define M_RLIVE 0x4A68u /* four bytes */

static volatile uint8_t tick;
static volatile uint8_t counter;
static int stop_feeder;

static void check(int ok, const char *label)
{
    if (ok) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
    (void)fflush(stdout);
}

/* Two hooks that stand in for the board's VBLANK handler, which
 * $1464A's two drains both wait on and neither can move itself.
 * Without them those loops cannot terminate on the host, which is
 * exactly the point src/machine.h makes about them. Zero disables.
 *
 * `drain_off` is a big-endian word counted down one per frame, as
 * the handler counts $4003B8 down; `flag_off` is a byte raised to
 * 1, standing in for whatever sets $4003AC's low bits. */
static volatile uint32_t drain_off;
static volatile uint32_t flag_off;

/* `frames_off` is a big-endian long bumped one per frame, as the
 * handler bumps $401FF8, so a wait for that long to CHANGE can end
 * here the way it ends on the board. `sw_off` is a switch byte and
 * `sw_hold` how many frames it stays set: $1A286 is bracketed by
 * the same bit read two ways, so getting through it needs the bit
 * set at the top and clear by the tail, which is an operator
 * letting go. */
static volatile uint32_t frames_off;
static volatile uint32_t sw_off;
static volatile unsigned int sw_hold;

static void *feeder(void *arg)
{
    struct timespec ts = {0, 50000};

    (void)arg;
    while (!stop_feeder) {
        nanosleep(&ts, 0);
        if (drain_off != 0) {
            uint32_t o = drain_off;
            uint16_t v = (uint16_t)(((uint16_t)mem[o] << 8) | mem[o + 1u]);

            if (v != 0) {
                v = (uint16_t)(v - 1u);
                mem[o] = (uint8_t)(v >> 8);
                mem[o + 1u] = (uint8_t)v;
            }
        }
        if (flag_off != 0)
            mem[flag_off] = 1;
        if (frames_off != 0) {
            uint32_t o = frames_off;
            uint32_t v = (((uint32_t)mem[o] << 24) |
                          ((uint32_t)mem[o + 1u] << 16) |
                          ((uint32_t)mem[o + 2u] << 8) | mem[o + 3u]) + 1u;

            mem[o] = (uint8_t)(v >> 24);
            mem[o + 1u] = (uint8_t)(v >> 16);
            mem[o + 2u] = (uint8_t)(v >> 8);
            mem[o + 3u] = (uint8_t)v;
        }
        if (sw_off != 0) {
            if (sw_hold != 0) {
                sw_hold--;
                mem[sw_off] = 1;
            } else {
                mem[sw_off] = 0;
            }
        }
        tick = 1;
    }
    return 0;
}

static uint16_t get16(uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void put16(uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

static uint32_t get32(uint32_t off)
{
    return ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off + 1u] << 16) |
        ((uint32_t)mem[off + 2u] << 8) | mem[off + 3u];
}

static void put32(uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
}

static void fill(uint32_t off, uint32_t n, uint8_t v)
{
    memset(mem + off, v, (size_t)n);
}

/* ---- $383A ------------------------------------------------- */

static void t_tpoke(void)
{
    fill(M_TEXT, 0x40, 0x5A);
    bios_tpoke(M_TEXT, 0, 0x1234);
    bios_tpoke(M_TEXT, 3, 0xABCD);
    check(get16(M_TEXT) == 0x1234, "tpoke index 0");
    check(get16(M_TEXT + 6u) == 0xABCD, "tpoke index 3 lands at +6");
    check(get16(M_TEXT + 2u) == 0x5A5Au, "tpoke touched nothing else");
    /* The index is signed, so a negative one reaches back. */
    bios_tpoke(M_TEXT + 0x20u, -4, 0x0F0F);
    check(get16(M_TEXT + 0x18u) == 0x0F0Fu, "tpoke index -4 reaches back");
}

/* ---- $31D0 ------------------------------------------------- */

static void base_vinit(uint8_t cfg, uint16_t sig)
{
    unsigned int i;

    fill(M_CFG, 0x100, 0x5A);
    fill(M_TEXT, 0x1000, 0x5A);
    mem[M_CFG] = cfg;
    put16(M_SIG, sig);
    put16(M_MODE, 0x5A5A);
    for (i = 0; i < 5u; i++)
        put16(M_CELLS + i * 2u, 0x5A5A);
    for (i = 0; i < 4u; i++) {
        put32(M_TAB + i * 4u, 0xA5A5A5A5u);
        mem[M_FLAGS + i] = 0x77;
    }
}

static void fill_vinit(struct bios_vinit *v)
{
    unsigned int i;

    memset(v, 0, sizeof *v);
    v->cfg = M_CFG;
    v->sig = M_SIG;
    v->mode = M_MODE;
    for (i = 0; i < 5u; i++)
        v->cells[i] = M_CELLS + i * 2u;
    v->tab = M_TAB;
    v->flags = M_FLAGS;
    v->vid = M_TEXT;
    v->vidend = M_TEXTEND;
}

static void t_vinit(void)
{
    struct bios_vinit v;
    unsigned int i;
    int clean = 1;

    fill_vinit(&v);

    /* A non-zero config byte with the signature in place is the
     * rotated layout. */
    base_vinit(1, 0x4EF9);
    bios_vinit(&v);
    check(get16(M_MODE) == 1, "vinit rotated mode");
    for (i = 0; i < 5u; i++)
        if (get16(M_CELLS + i * 2u) != 0)
            clean = 0;
    check(clean, "vinit cleared its five cells");
    clean = 1;
    for (i = 0; i < 4u; i++)
        if (get32(M_TAB + i * 4u) != 0 || mem[M_FLAGS + i] != 0)
            clean = 0;
    check(clean, "vinit cleared the four slots");
    check(get16(M_TEXT) == 0 && get16(M_TEXTEND - 2u) == 0,
          "vinit blanked the text layer");
    check(get16(M_TEXTEND) == 0x5A5Au,
          "vinit stopped before the end address");

    /* A zero config byte is the row-major layout. */
    base_vinit(0, 0x4EF9);
    bios_vinit(&v);
    check(get16(M_MODE) == 0, "vinit row-major mode");

    /* Without the cartridge signature the mode is forced to zero
     * whatever the config byte says. */
    base_vinit(1, 0x4EF8);
    bios_vinit(&v);
    check(get16(M_MODE) == 0, "vinit forces row-major with no signature");
}

/* ---- $12174 and $17044 ------------------------------------- */

static void t_clears(void)
{
    unsigned int i;
    int clean = 1;

    fill(M_PLAY, 0x2200, 0x5A);
    sis_12174(M_PLAY);
    for (i = 0; i < 2048u; i++)
        if (get32(M_PLAY + i * 4u) != 0)
            clean = 0;
    check(clean, "12174 cleared 2048 longs");
    check(get32(M_PLAY + 2048u * 4u) == 0x5A5A5A5Au,
          "12174 stopped at 2048");

    /* Six rows of twenty words, the destination stepping 64 words
     * a row while the source runs straight through. */
    fill(M_SRC, 0x200, 0);
    fill(M_DST, 0x400, 0x5A);
    for (i = 0; i < 120u; i++)
        put16(M_SRC + i * 2u, (uint16_t)(0x1000u + i));
    sis_17044(M_SRC, M_DST);
    clean = 1;
    for (i = 0; i < 6u; i++) {
        unsigned int k;

        for (k = 0; k < 20u; k++)
            if (get16(M_DST + i * 0x80u + k * 2u) !=
                (uint16_t)(0x1000u + i * 20u + k))
                clean = 0;
    }
    check(clean, "17044 copied six rows of twenty");
    check(get16(M_DST + 40u) == 0x5A5Au,
          "17044 left the gap after each row alone");
    check(get16(M_DST + 6u * 0x80u) == 0x5A5Au,
          "17044 stopped after six rows");
}

/* ---- $12186, the strided video clear ------------------------ */

/* Placed at 0xA006 rather than 0xA000 so the base is 2 mod 4 as it
 * is on the board, where it is $A00006. 8192 bytes of span. */
#define C_BASE 0xA006u

static void t_12186(void)
{
    unsigned int row;
    int cleared = 1;
    int gaps = 1;

    memset(mem + C_BASE, 0x5A, 0x2000 + 0x10);
    sis_12186(C_BASE);
    for (row = 0; row < 64u; row++) {
        unsigned int i;

        for (i = 0; i < 18u; i++)
            if (get32(C_BASE + row * 128u + i * 4u) != 0)
                cleared = 0;
        /* The 56 bytes after each cleared row are skipped. */
        for (i = 18u; i < 32u; i++)
            if (get32(C_BASE + row * 128u + i * 4u) != 0x5A5A5A5Au)
                gaps = 0;
    }
    check(cleared, "12186 cleared 18 longs in each of 64 rows");
    check(gaps, "12186 left the 56-byte gap in every row alone");
    check(get32(C_BASE + 64u * 128u) == 0x5A5A5A5Au,
          "12186 stopped after 64 rows");
}

/* ---- $28C7E ------------------------------------------------ */

static void t_textclear(void)
{
    unsigned int i;
    int clean = 1;

    fill(M_TEXT, 0x1000, 0x5A);
    sis_28c7e(M_TEXT, 0);
    for (i = 0; i < 1920u; i++)
        if (get16(M_TEXT + i * 2u) != 0)
            clean = 0;
    check(clean, "28c7e from row 0 clears 1920 cells");
    check(get16(M_TEXT + 1920u * 2u) == 0x5A5Au,
          "28c7e stopped at 1920");

    /* A row shifts the start by 64 cells and leaves what came
     * before it. */
    fill(M_TEXT, 0x1000, 0x5A);
    sis_28c7e(M_TEXT, 29);
    check(get16(M_TEXT + 29u * 64u * 2u) == 0,
          "28c7e from row 29 clears its own row");
    check(get16(M_TEXT + (29u * 64u - 1u) * 2u) == 0x5A5Au,
          "28c7e from row 29 left row 28 alone");
    check(get16(M_TEXT + 1919u * 2u) == 0,
          "28c7e from row 29 reached the last cell");
}

/* ---- $28580 ------------------------------------------------ */

static void t_desc(void)
{
    struct sis_28580 t;
    unsigned int i;
    int ok = 1;

    memset(&t, 0, sizeof t);
    fill_vinit(&t.v);
    for (i = 0; i < 4u; i++) {
        t.cells[i] = M_DESC + i * 4u;
        t.strings[i] = M_STR + i * 0x10u;
    }
    base_vinit(1, 0x4EF9);
    fill(M_DESC, 0x20, 0x5A);
    sis_28580(&t);
    for (i = 0; i < 4u; i++)
        if (get32(M_DESC + i * 4u) != M_STR + i * 0x10u)
            ok = 0;
    check(ok, "28580 pointed four descriptors at their strings");
    check(get16(M_MODE) == 1, "28580 ran the text-layer init first");
}

/* ---- $28CA6 and $11428 ------------------------------------- */

static struct sis_ext_tables xt;
static struct sis_btables bt;
static struct sis_bpage pg[2];
/* No `pal`: sis_palclear takes nothing. Note this fixture used to
   clear FOUR longs at a scratch address; the real routine clears 512
   at $B00000, so a host test of it needs an image that spans the
   colour RAM - tests/test_setup.c's base_pal does that. */
static struct sis_28580 desc;
static struct sis_28ca6 olist;
static uint8_t qlist[8];
static uint16_t bcount;
static uint16_t bfa[256];
static uint16_t bfe[256];
static uint16_t bf6[256];
static int16_t bix[64];
static int16_t bib[256];

/* The display builder with an all-terminator queue does only its
 * own structural writes, which is all this needs: the assertions
 * here are about $28CA6's own loop, not about the builder. */
static void fill_builder(void)
{
    memset(&bt, 0, sizeof bt);
    memset(&xt, 0, sizeof xt);
    memset(pg, 0, sizeof pg);
    memset(qlist, 0xFF, sizeof qlist);
    bt.b0 = M_SCRATCH;
    /* idmap went with the field: $1F0E2 is past MEM_BYTES and stays
     * calloc-zero, the same zeros M_SCRATCH gave it. */
    bt.eff6 = M_SCRATCH + 0x10u;
    bt.effe = M_SCRATCH + 0x10u;
    bt.f006 = M_SCRATCH + 0x10u;
    bt.f07a = M_SCRATCH + 0x10u;
    bt.f096 = M_SCRATCH + 0x10u;
    bt.f0ba = M_SCRATCH + 0x10u;
    bt.f016 = M_SCRATCH + 0x10u;
    bt.t1658 = M_SCRATCH + 0x10u;
    bt.t098c = M_SCRATCH + 0x10u;
    bt.t0996 = M_SCRATCH + 0x10u;
    bt.ta09c = M_SCRATCH + 0x10u;
    bt.r444a = M_SCRATCH + 0x10u;
    bt.r444e = M_SCRATCH + 0x10u;
    bt.r4452 = M_SCRATCH + 0x10u;
    xt.w1658 = M_SCRATCH + 0x10u;
    xt.w098c = M_SCRATCH + 0x10u;
    pg[0].fa = bfa;
    pg[0].fe = bfe;
    pg[0].f6 = bf6;
    pg[0].ix = bix;
    pg[0].ib = bib;
    pg[1] = pg[0];
}

static void fill_olist(void)
{
    fill_builder();
    memset(&olist, 0, sizeof olist);
    olist.recs = M_RECS;
    olist.queue = M_QUEUE;
    olist.f3f0 = M_F3F0;
    olist.f39a = M_F39A;
    olist.ext = &xt;
    olist.build = &bt;
    olist.pages = pg;
    olist.list = qlist;
    olist.count = &bcount;
    olist.opt_ae = 8;
    olist.tick = &tick;
    olist.counter = &counter;
}

static void base_olist(void)
{
    unsigned int i;

    fill(M_RECS, 0x200, 0x5A);
    fill(M_QUEUE, 0x40, 0x5A);
    fill(M_SCRATCH, 0x400, 0);
    mem[M_F3F0] = 0x10;
    mem[M_F39A] = 0x5A;
    for (i = 0; i < 31u; i++)
        mem[M_RECS + i * 14u] = (uint8_t)(0x20u + i);
    tick = 0;
    counter = 0;
}

static void t_olist(void)
{
    unsigned int i;
    int clean = 1;

    fill_olist();
    base_olist();
    sis_28ca6(&olist);
    for (i = 0; i < 31u; i++)
        if (mem[M_RECS + i * 14u] != 0)
            clean = 0;
    check(clean, "28ca6 cleared 31 type bytes at stride 14");
    check(mem[M_RECS + 31u * 14u] == 0x5A,
          "28ca6 stopped at 31 records");
    clean = 1;
    for (i = 0; i < 31u; i++)
        if (mem[M_QUEUE + i] != 0xFF)
            clean = 0;
    check(clean, "28ca6 wrote 31 queue terminators");
    check(mem[M_QUEUE + 31u] == 0x5A, "28ca6 stopped at 31 queue bytes");
    /* Two builds, each preceded by a bump, then the frame. */
    check(mem[M_F3F0] == 0x12, "28ca6 bumped the counter twice");
    check(mem[M_F39A] == 1, "28ca6 raised the frame request");
    check(counter == 1u, "28ca6 waited one frame");
}

/* The whole $11428 fixture, factored so t_11452 can stand the same
 * leaf up: both state 0 and state 2 call it. */
static void stage_11428(struct sis_11428 *t)
{
    unsigned int i;

    fill_olist();
    base_olist();
    base_vinit(1, 0x4EF9);
    fill(M_PLAY, 0x2200, 0x5A);
    fill(M_DESC, 0x20, 0x5A);
    memset(&desc, 0, sizeof desc);
    fill_vinit(&desc.v);
    for (i = 0; i < 4u; i++) {
        desc.cells[i] = M_DESC + i * 4u;
        desc.strings[i] = M_STR + i * 0x10u;
    }
    memset(t, 0, sizeof *t);
    t->play = M_PLAY;
    t->desc = &desc;
    t->text = M_TEXT;
    t->olist = &olist;
    t->tick = &tick;
    t->counter = &counter;
}

static void t_11428(void)
{
    struct sis_11428 t;
    unsigned int i;
    int clean = 1;

    stage_11428(&t);
    sis_11428(&t);
    check(get32(M_PLAY) == 0, "11428 cleared the playfield");
    check(get32(M_DESC) == M_STR, "11428 staged the descriptors");
    check(get16(M_TEXT) == 0, "11428 blanked the text from row 0");
    for (i = 0; i < 31u; i++)
        if (mem[M_QUEUE + i] != 0xFF)
            clean = 0;
    check(clean, "11428 reset the object list");
    /* Its own wait plus the one $28CA6 ends with. */
    check(counter == 2u, "11428 waited twice");
}

/* ---- $41C8, $18FD0 and $11FF8 ------------------------------ */

#define H_CTL 0x5000u
#define H_BLOCK 0x5010u
#define H_REC 0x5100u
/* AT ITS REAL ADDRESS: sis_18fd0 reads the level-record cell out of
 * the map rather than taking it, so the fixture stages it where the
 * board keeps it. The image here already spans the colour RAM. */
#define H_HDRCELL SIS_LVLREC_ADDR
#define H_HDR 0x5210u
#define H_RLE 0x5240u
#define H_DST SIS_REFS_ADDR
#define H_RECS 0x5400u
#define H_W390 0x5500u
#define H_HDROK 0x5510u
#define H_HDRNO 0x5520u
#define H_ROWCELL 0x5530u
#define H_ROWBUF 0x5540u
#define H_TDESC 0x5600u
#define H_TSTR 0x5620u

static struct bios_blit hblit;
/* Its own record, so a blitted header and a staged one can
 * be told apart. */
static struct bios_blit hstage;
static struct sis_textblit htext;

/* The five bytes $41C8 reads for entry i: a 24-bit score then the
 * base-40 initials, high byte first. */
static void stage_entry(unsigned int i, uint32_t score, uint16_t packed)
{
    uint32_t e = H_BLOCK + 30u + i * 5u;

    mem[e] = (uint8_t)(score >> 16);
    mem[e + 1u] = (uint8_t)(score >> 8);
    mem[e + 2u] = (uint8_t)score;
    mem[e + 3u] = (uint8_t)(packed >> 8);
    mem[e + 4u] = (uint8_t)packed;
}

static uint16_t pack3(unsigned int a, unsigned int b, unsigned int c)
{
    return (uint16_t)((a * 40u + b) * 40u + c);
}

static void t_hiscore(void)
{
    uint32_t got;

    fill(H_CTL, 0x200, 0);
    put32(H_CTL, H_BLOCK);
    /* 'A' is digit 1, so A B C is 1, 2, 3. */
    stage_entry(0, 0x123456u, pack3(1, 2, 3));
    mem[H_REC + 7u] = 0;
    got = bios_hiscore(H_CTL, H_REC, 0);
    check(got == H_REC, "41c8 answers the record address");
    check(get32(H_REC) == 0x123456u, "41c8 unpacked a 24-bit score");
    check(mem[H_REC + 4u] == 'A' && mem[H_REC + 5u] == 'B' &&
          mem[H_REC + 6u] == 'C', "41c8 unpacked ABC");

    /* Digit 0 is a space, and 27 up are digits: 27 is '0'. */
    stage_entry(1, 0, pack3(0, 27, 36));
    (void)bios_hiscore(H_CTL, H_REC, 1);
    check(mem[H_REC + 4u] == ' ', "41c8 digit 0 is a space");
    check(mem[H_REC + 5u] == '0' && mem[H_REC + 6u] == '9',
          "41c8 digits 27 and 36 are '0' and '9'");

    /* 26 is the last letter and 27 the first digit, which is
     * where the two offsets meet. */
    stage_entry(2, 0, pack3(26, 27, 1));
    (void)bios_hiscore(H_CTL, H_REC, 2);
    check(mem[H_REC + 4u] == 'Z', "41c8 digit 26 is 'Z'");
    check(mem[H_REC + 5u] == '0', "41c8 digit 27 is '0'");

    /* The index bound is unsigned, so 10 and -1 both fail it. */
    check(bios_hiscore(H_CTL, H_REC, 9) == H_REC,
          "41c8 index 9 is in range");
    check(bios_hiscore(H_CTL, H_REC, 10) == 0,
          "41c8 index 10 is out of range");
    check(bios_hiscore(H_CTL, H_REC, -1) == 0,
          "41c8 a negative index is out of range too");

    /* Byte 7 is never written - the caller owns the terminator. */
    mem[H_REC + 7u] = 0x5A;
    (void)bios_hiscore(H_CTL, H_REC, 0);
    check(mem[H_REC + 7u] == 0x5A, "41c8 leaves byte 7 alone");
}

static void t_rle(void)
{
    unsigned int i;
    int clean = 1;

    /* sis_18fd0 reaches its two cursors through SIS_AT now, for the
     * register pressure reason in its header, so the host image has to
     * be staged before it is called. A missing one is a SEGV under
     * ASan; a STALE one from another block is a quiet wrong answer. */
    sis_host_image = mem;

    fill(H_HDRCELL, 0x200, 0);
    fill(H_DST, 0x100, 0x5A);
    put32(H_HDRCELL, H_HDR);
    put32(H_HDR + 0x0Cu, H_RLE);
    /* Three of $1111, two of $2222, then the terminator. */
    put16(H_RLE, 3);
    put16(H_RLE + 2u, 0x1111);
    put16(H_RLE + 4u, 2);
    put16(H_RLE + 6u, 0x2222);
    put16(H_RLE + 8u, 0);
    sis_18fd0();
    for (i = 0; i < 3u; i++)
        if (get16(H_DST + i * 2u) != 0x1111u)
            clean = 0;
    for (i = 3; i < 5u; i++)
        if (get16(H_DST + i * 2u) != 0x2222u)
            clean = 0;
    check(clean, "18fd0 expanded both runs");
    check(get16(H_DST + 5u * 2u) == 0x5A5Au,
          "18fd0 stopped at the terminator");

    /* A negative count writes nothing but still costs its value
     * word, so the run after it lands at the start. */
    fill(H_DST, 0x100, 0x5A);
    put16(H_RLE, 0xFFFF);
    put16(H_RLE + 2u, 0x3333);
    put16(H_RLE + 4u, 1);
    put16(H_RLE + 6u, 0x4444);
    put16(H_RLE + 8u, 0);
    sis_18fd0();
    check(get16(H_DST) == 0x4444u,
          "18fd0 a negative count writes nothing");
    check(get16(H_DST + 2u) == 0x5A5Au, "18fd0 wrote just the one");
}

static struct sis_11ff8 hs;

static void base_hs(uint16_t master, uint32_t score0, uint16_t packed0)
{
    unsigned int i;

    fill(H_CTL, 0x800, 0);
    put32(H_CTL, H_BLOCK);
    put16(H_W390, master);
    /* On the board $40041E is BOTH the row buffer's pointer and
     * the score descriptor's string pointer - one cell named
     * twice - so $28E3C overwrites each row's text with the
     * formatted score. The fixture shares the cell the same way;
     * giving them separate buffers hid that. */
    put32(H_TDESC + 2u, H_ROWBUF);
    fill(H_ROWBUF, 0x40, 0x5A);
    for (i = 0; i < 10u; i++)
        stage_entry(i, 0x100000u + i, pack3(1, 1, (unsigned int)(i + 1u)));
    /* Local record 0 matches BIOS entry 0 only when the caller
     * stages it to. */
    put32(H_RECS, score0);
    mem[H_RECS + 4u] = (uint8_t)(packed0 >> 8);
    (void)bios_hiscore(H_CTL, H_REC, 0);
    mem[H_RECS + 4u] = mem[H_REC + 4u];
    mem[H_RECS + 5u] = mem[H_REC + 5u];
    mem[H_RECS + 6u] = mem[H_REC + 6u];
    if (score0 != 0x100000u)
        mem[H_RECS + 4u] = 0x5A;
    put32(H_RECS, score0);
    memset(&hblit, 0, sizeof hblit);
    memset(&hstage, 0, sizeof hstage);
    memset(&htext, 0, sizeof htext);
    htext.desc = H_TDESC;
    htext.stage = &hstage;
    memset(&hs, 0, sizeof hs);
    hs.w390 = H_W390;
    hs.recs = H_RECS;
    hs.hdr_ok = H_HDROK;
    hs.hdr_no = H_HDRNO;
    hs.rowbuf = H_TDESC + 2u;
    hs.bios_ctl = H_CTL;
    hs.bios_rec = H_REC;
    hs.blit = &hblit;
    hs.text = &htext;
}

/* What the buffer holds at the end is the last row's SCORE, since
 * $28E3C formats into the same cell the row text was built in.
 * That is the sharper witness anyway: each entry has its own
 * score, so the text says which entry the row came from. The
 * check is by equivalence - run the formatter directly on the
 * score the row should have used and compare. */
static int last_row_is(uint32_t score)
{
    uint8_t seen[0x20];

    memcpy(seen, mem + H_ROWBUF, sizeof seen);
    fill(H_ROWBUF, 0x40, 0x5A);
    sis_28e3c(&htext, (int32_t)score, 0, 0x14, 0, 7,
              (int16_t)0x1000);
    return memcmp(seen, mem + H_ROWBUF, sizeof seen) == 0;
}

static void t_hstable(void)
{
    /* A matching record 0 with a master word that is not 2 takes
     * the blitted header. */
    base_hs(1, 0x100000u, pack3(1, 1, 1));
    sis_11ff8(&hs, 0xFF);
    check(hblit.n == 1u && hblit.desc == H_HDROK,
          "11ff8 a matching record 0 blits the matched header");
    check(last_row_is(0x100000u + 9u),
          "11ff8 with no new entry the last row is entry 9");

    /* A mismatching record 0 takes the staged header instead, and
     * nothing the later nine entries do can bring the flag back -
     * which is the ROM's own quirk. */
    base_hs(1, 0x999999u, 0);
    sis_11ff8(&hs, 0xFF);
    check(hblit.n == 0u, "11ff8 a mismatch blits no header");
    /* The header, then two per row: $28F62 for the "# n AAA"
     * text and $28E3C for the score beside it. */
    check(hstage.n == 21u,
          "11ff8 staged the header and two requests a row");

    /* The last row is "#10 " and so has no leading space; the
     * others are "# n ". */
    base_hs(1, 0x999999u, 0);
    sis_11ff8(&hs, 0xFF);
    /* The "# n " text each row builds is blitted and then
     * overwritten by the score, so it cannot be read back after
     * the fact; what the row numbering is pinned by instead is
     * the entry each row drew its score from, below. */

    /* A rank shifts every row past it down one entry, which is
     * what leaves the gap for the player's own line. */
    base_hs(1, 0x999999u, 0);
    sis_11ff8(&hs, 3);
    check(last_row_is(0x100000u + 8u),
          "11ff8 a rank of 3 makes the last row entry 8");

    /* A rank of 9 is the boundary: row 9 is not PAST it, so it
     * still comes from entry 9. A shift that fired on equality
     * would take entry 8 instead. */
    base_hs(1, 0x999999u, 0);
    sis_11ff8(&hs, 9);
    check(last_row_is(0x100000u + 9u),
          "11ff8 a rank of 9 leaves row 9 on entry 9");

    /* $28F62 stages each row's position, so the last one says
     * where the rows started: 11 for most master words, 13 when
     * it holds 2, and ten rows later either way. */
    base_hs(1, 0x999999u, 0);
    sis_11ff8(&hs, 0xFF);
    /* $28E3C runs after $28F62 on each row, so what the
     * descriptor keeps is the SCORE's column, not the text's. */
    check(mem[H_TDESC] == 0x14u, "11ff8 the score column is $14");
    check(mem[H_TDESC + 1u] == 20u, "11ff8 rows start at 11");

    /* The master word being 2 takes the staged header even on a
     * match, and starts the rows two lines lower. */
    base_hs(2, 0x100000u, pack3(1, 1, 1));
    sis_11ff8(&hs, 0xFF);
    check(hblit.n == 0u, "11ff8 master 2 never blits the header");
    check(mem[H_TDESC + 1u] == 22u, "11ff8 master 2 starts at 13");
}

/* ---- $1A9CC ------------------------------------------------ */

#define P_SRC 0x1000u
#define P_DST 0x1800u

/* Taken off the board by tests/phosphor/diff_1a9cc.rhai with the
 * mixed source staged below, so these 54 bytes are the ROM's own
 * answer and not a second reading of the disassembly. */
static const uint8_t pack_want[54] = {
        0x8D, 0x25, 0xFA, 0x3A, 0xB5, 0xB8, 0x30, 0xFC, 0xDB,
        0x61, 0xD1, 0x77, 0x4E, 0x7F, 0xC6, 0xFC, 0x41, 0xD1,
        0x1C, 0x72, 0x15, 0xC8, 0x52, 0xB4, 0xD7, 0x40, 0xD2,
        0xD5, 0x75, 0x83, 0x59, 0xD9, 0x76, 0xF5, 0xED, 0x84,
        0xE3, 0xF9, 0xB6, 0x94, 0x9F, 0x6A, 0x7B, 0x3E, 0xFD,
        0xC9, 0x74, 0xFD, 0xFF, 0xA5, 0xE3, 0x7B, 0x5F, 0x7C
};

static void t_pack(void)
{
    unsigned int pass;
    unsigned int k;
    int same = 1;

    fill(P_SRC, 0x200, 0);
    fill(P_DST, 0x80, 0x5A);
    for (pass = 0; pass < 6u; pass++) {
        uint32_t b = P_SRC + pass * 0x40u;

        for (k = 0; k < 8u; k++)
            put16(b + k * 8u,
                  (uint16_t)(0x1234u + pass * 0x111u + k * 0x2Bu));
    }
    sis_1a9cc(P_DST, P_SRC);
    for (k = 0; k < 54u; k++)
        if (mem[P_DST + k] != pack_want[k])
            same = 0;
    check(same, "1a9cc matches the board's 54 bytes");
    /* The sixth round writes only its first long. */
    check(mem[P_DST + 54u] == 0x5A, "1a9cc wrote no more than 54");

    /* A single bit per source word, so a width or shift that is
     * off moves exactly one output bit. */
    fill(P_SRC, 0x200, 0);
    fill(P_DST, 0x80, 0x5A);
    for (pass = 0; pass < 6u; pass++)
        for (k = 0; k < 8u; k++)
            put16(P_SRC + pass * 0x40u + k * 8u, (uint16_t)(1u << k));
    sis_1a9cc(P_DST, P_SRC);
    /* Worked through for pass 0, where the eight source words
     * hold 1, 2, 4, ... 128:
     *   src[0] is 1, shifted left 6      -> $0040
     *   src[8] is 2, rotated right 4     -> $20000000
     *   OR.W those                       -> $20000040
     *   SWAP                             -> $00402000
     *   src[$10] is 4, shifted left 2    -> $0010, OR.W it
     *                                    -> $00402010
     *   src[$18] is the word 2, and $1A9F0 is an OR.B, so it
     *   takes the HIGH byte of that word - zero - and the value
     *   stands. That byte-against-word read is the easiest thing
     *   here to get wrong, which is why this case is worth
     *   keeping beside the board's own bytes. */
    check(get32(P_DST) == 0x00402010u,
          "1a9cc single-bit first long");
    check(mem[P_DST + 54u] == 0x5A, "1a9cc single-bit length");
}

/* ---------------- $1ABD4 ---------------- */

#define M_TSTAB 0x4200u

/* The bounds are no longer a context this test can place: they are
 * sis_tsearch_bounds, which the board fixes at $40065A and a host
 * build gives storage of its own. So the staging writes the cell
 * rather than two addresses of its choosing - the same cell the
 * routine reads, which is the point of naming it. */
static void tsearch_stage(unsigned int n, unsigned int mul)
{
    unsigned int i;

    memset(mem, 0, 0x18000u);
    for (i = 0; i < n; i++) {
        uint16_t v = (uint16_t)(i * mul);

        mem[M_TSTAB + i * 2u] = (uint8_t)(v >> 8);
        mem[M_TSTAB + i * 2u + 1u] = (uint8_t)v;
    }
    wr_be32(sis_tsearch_bounds, M_TSTAB);
    wr_be32(sis_tsearch_bounds + 4, M_TSTAB + (n - 1u) * 2u);
}

static void t_tsearch(void)
{
    /* Every vector searches for a key that IS present: an absent
     * one does not terminate, in the ROM or here. */
    tsearch_stage(512, 1);
    check(sis_1abd4(0) == 0, "1abd4 finds the first entry");
    check(sis_1abd4(1) == 1, "1abd4 finds the second");
    check(sis_1abd4(100) == 100, "1abd4 finds the middle");
    check(sis_1abd4(256) == 256, "1abd4 finds the halfway entry");
    check(sis_1abd4(510) == 510, "1abd4 finds the one before last");
    check(sis_1abd4(511) == 511, "1abd4 finds the last entry");

    /* The answer is a word index, not a byte offset. */
    check(sis_1abd4(300) == 300,
          "1abd4 answers an index, not a byte offset");

    /* Only the low word of the key is compared. */
    check(sis_1abd4(0x12340064) == 100,
          "1abd4 ignores the high half of the key");

    /* A table that is not a power of two: the clamping is what
     * keeps the cursor inside it. */
    tsearch_stage(300, 1);
    check(sis_1abd4(299) == 299,
          "1abd4 finds the last entry of an odd-sized table");
    check(sis_1abd4(7) == 7,
          "1abd4 finds a low entry of an odd-sized table");

    /* Values that are not their own index, so the answer cannot be
     * the value by accident. */
    tsearch_stage(64, 3);
    check(sis_1abd4(60) == 20,
          "1abd4 answers the position, not the value");
    check(sis_1abd4(0) == 0, "1abd4 spaced table, first entry");
    check(sis_1abd4(189) == 63, "1abd4 spaced table, last entry");
}

/* ---------------- $1AA38 ---------------- */

#define M_GROUPS 0x4800u
#define M_KEYPTR 0x4900u
#define M_KEYMID 0x4904u
#define M_KEYTAB 0x4910u
#define M_DIFF 0x4A00u

/* NOT const, and `difftab` is filled in the staging function below.
 * That field is a pointer now - a board names it as a linker symbol -
 * and `mem` here is a pointer variable, so `mem + M_DIFF` is not a
 * constant expression and cannot sit in a static initializer. */
static struct sis_tclass tcctx = {
    M_KEYPTR, NULL
};

/* As on the board: the search table holds 0 for the all-zero
 * groups and the code under test at index 1, so a right answer
 * writes a 1 and a wrong one would run sis_1abd4 off the end.
 * difftab[i] = i, so a difference maps to itself. */
static void tclass_stage(int16_t v0, int16_t v1, int16_t v2, int16_t v3,
                         uint16_t expected)
{
    unsigned int i;

    memset(mem, 0, 0x18000u);
    put16(M_GROUPS + 0u, (uint16_t)v0);
    put16(M_GROUPS + 2u, (uint16_t)v1);
    put16(M_GROUPS + 4u, (uint16_t)v2);
    put16(M_GROUPS + 6u, (uint16_t)v3);

    /* two loads deep, terminated at once */
    put32(M_KEYPTR, M_KEYMID);
    put32(M_KEYMID, M_KEYTAB);
    put32(M_KEYTAB, 0xFFFFFFFFu);

    tcctx.difftab = mem + M_DIFF;
    for (i = 0; i < 97u; i++)
        put16(M_DIFF + i * 2u, (uint16_t)i);

    put16(M_TSTAB, 0);
    put16(M_TSTAB + 2u, expected);
    wr_be32(sis_tsearch_bounds, M_TSTAB);
    wr_be32(sis_tsearch_bounds + 4, M_TSTAB + 2u);
}

static void t_tclass(void)
{
    /* The quick exit: corner 0 non-zero and under 4096 IS the
     * code, whatever else is there. */
    tclass_stage(100, 7000, 8000, 9000, 100);
    sis_1aa38(&tcctx, 0, 1000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 a corner 0 under 4096 is the code");

    tclass_stage(4095, 0, 0, 0, 4095);
    sis_1aa38(&tcctx, 0, 1000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 4095 still takes the quick exit");

    /* Four equal corners, above 4096 so the quick exit does not
     * take them first. */
    tclass_stage(5000, 5000, 5000, 5000, (uint16_t)-4032);
    sis_1aa38(&tcctx, 0, 5000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 four equal corners give v - ref - 4032");

    /* Four zeros are a code of 0, not a subtraction. */
    tclass_stage(0, 0, 0, 0, 1);
    sis_1aa38(&tcctx, 0, 1000, M_GROUPS);
    check(get16(M_GROUPS) == 0, "1aa38 four zero corners give a code of 0");

    /* ref + 64 is outside the band, ref - 64 inside it. */
    tclass_stage(5000, 5000, 5000, 5064, 4);
    sis_1aa38(&tcctx, 0, 5000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 ref + 64 is outside the band");

    tclass_stage(4936, 4936, 4936, 4936, (uint16_t)(4936 - 5000 - 4032));
    sis_1aa38(&tcctx, 0, 5000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 ref - 64 is inside the band");

    /* A zero corner is exempt from the band, and makes the
     * difference the special 4096 -> band index 31. */
    tclass_stage(5000, 0, 5000, 5000,
                 (uint16_t)(64 + 31 * 128 + 0x2000 + 0x4000 + 0x8000));
    sis_1aa38(&tcctx, 0, 5000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 a zero corner is exempt from the band");

    /* Two distinct values: difftab[10] is 10 here. */
    tclass_stage(5000, 5000, 5010, 5010,
                 (uint16_t)(74 + 10 * 128 + 0x2000 + 0x4000));
    sis_1aa38(&tcctx, 0, 5000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 two values build a band code");

    /* Reversed, the bits move to corners 0 and 1. */
    tclass_stage(5010, 5010, 5000, 5000,
                 (uint16_t)(74 + 10 * 128 + 0x1000 + 0x8000));
    sis_1aa38(&tcctx, 0, 5000, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 the bits follow the larger corners");

    /* A difference over 96 falls through to the general path. */
    tclass_stage(5000, 5000, 5100, 5100, 4);
    sis_1aa38(&tcctx, 0, 5050, M_GROUPS);
    check(get16(M_GROUPS) == 1, "1aa38 a difference over 96 goes general");

    /* The loop: every group's corner 0 is 50, so each takes the
     * quick exit and stores a 1. */
    {
        unsigned int g;

        tclass_stage(50, 0, 0, 0, 50);
        for (g = 0; g < 22u; g++)
            put16(M_GROUPS + g * 8u, 50);
        sis_1aa38(&tcctx, 0, 1000, M_GROUPS);
        check(get16(M_GROUPS + 0u) == 1, "1aa38 group 0 is written");
        check(get16(M_GROUPS + 20u * 8u) == 1, "1aa38 group 20 is written");
        check(get16(M_GROUPS + 21u * 8u) == 1,
              "1aa38 a clear flag classifies the last group too");

        tclass_stage(50, 0, 0, 0, 50);
        for (g = 0; g < 22u; g++)
            put16(M_GROUPS + g * 8u, 50);
        sis_1aa38(&tcctx, 1, 1000, M_GROUPS);
        check(get16(M_GROUPS + 20u * 8u) == 1, "1aa38 the flag spares group 20");
        check(get16(M_GROUPS + 21u * 8u) == 0,
              "1aa38 the flag zeroes the last group instead");
    }
}

/* ---------------- $1AD54 ---------------- */

#define M_HDR 0x5000u
#define M_LVL 0x5100u
#define M_REC 0x5110u
#define M_STRMTAB 0x5140u
#define M_STREAM 0x5160u
#define M_STEPS 0x5200u
#define M_PCELLS 0x5400u

static struct sis_accessreq paint_access;
/* NOT const, for the same reason as tcctx above: `steps` is a pointer
 * and `mem` is a variable, so it is filled at staging time. */
static struct sis_paint pnctx = {
    M_LVL, NULL, M_PCELLS, &paint_access
};

/* The eight direction pairs, as the board's $1ECEA holds them. */
static const int16_t PAINT_STEPS[8][2] = {
    {1, 1}, {1, -1}, {-1, 1}, {-1, -1},
    {1, 1}, {-1, 1}, {-1, -1}, {1, -1}
};

static void paint_stage(uint16_t w0, uint16_t w1, uint16_t w2, uint16_t w3,
                        int8_t sample)
{
    unsigned int i;

    memset(mem, 0, 0x18000u);
    memset(&paint_access, 0, sizeof paint_access);
    put16(M_HDR + 0u, w0);
    put16(M_HDR + 2u, w1);
    put16(M_HDR + 4u, w2);
    put16(M_HDR + 6u, w3);

    pnctx.steps = mem + M_STEPS;
    for (i = 0; i < 8u; i++) {
        put16(M_STEPS + i * 4u, (uint16_t)PAINT_STEPS[i][0]);
        put16(M_STEPS + i * 4u + 2u, (uint16_t)PAINT_STEPS[i][1]);
    }

    /* three loads: the cell holds the record, the record's +$20
     * holds the stream table, the table indexed by four holds the
     * stream */
    put32(M_LVL, M_REC);
    put32(M_REC + 0x20u, M_STRMTAB);
    put32(M_STRMTAB, M_STREAM);
    mem[M_STREAM] = (uint8_t)sample;
    mem[M_STREAM + 1u] = 0x80;
}

/* The strip record paint_stage stages, as the record it is. `mem` is
 * re-pointed between blocks in this file, so this is a call rather
 * than a constant. */
static const struct sis_level_strip *m_strip(void)
{
    return (const struct sis_level_strip *)(mem + M_HDR);
}

static void t_paint(void)
{
    /* The flag word handed to the staged bank request. */
    paint_stage(0x0400, 0, 0, 0, 0);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0, 0);
    check((paint_access.arg & 1u) == 1, "1ad54 an even start column sets bit 0");
    check(paint_access.n == 1, "1ad54 stages one bank request");

    paint_stage(0x0500, 0, 0, 0, 0);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0, 0);
    check((paint_access.arg & 1u) == 0, "1ad54 an odd start column clears it");

    paint_stage(0, 0x0200, 0, 0, 0);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0, 0);
    check((paint_access.arg & 2u) == 0, "1ad54 spans of 2 and 0 clear bit 1");

    paint_stage(0, 0x0202, 0, 0, 0);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0, 0);
    check((paint_access.arg & 2u) == 2, "1ad54 spans of 2 and 2 set bit 1");

    paint_stage(0, 0, 0x000E, 0, 0);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0, 0);
    check((paint_access.arg & 0x3Cu) == 0x1C,
          "1ad54 word 2 bit 1 brings in 10 with bits 2 and 3");

    paint_stage(0, 0, 0, 0x8000, 0);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0, 0);
    check((paint_access.arg & 0x80u) == 0x80, "1ad54 word 3 bit 15 sets 80");

    paint_stage(0, 0, 0, 0x6000, 0);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0, 0);
    check((paint_access.arg & 0x60u) == 0x60, "1ad54 bits 5 and 6 pass through");

    /* A zero last argument paints nothing. */
    paint_stage(0x0000, 0x0101, 0, 0, 7);
    put16(M_PCELLS + 4u, 0x5A5A);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0x40, 0);
    check(get16(M_PCELLS + 4u) == 0x5A5A,
          "1ad54 a zero last argument paints nothing");

    /* A single cell is at the start column AND row, so only +4. */
    paint_stage(0x0000, 0x0101, 0, 0, 7);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0x40, 1);
    check(get16(M_PCELLS + 4u) == 7, "1ad54 paints the start cell's word");
    check(get16(M_PCELLS + 0u) == 0, "1ad54 and leaves the word at +0");
    check(get16(M_PCELLS + 2u) == 0, "1ad54 and the one at +2");
    check(get16(M_PCELLS + 6u) == 0, "1ad54 and the one at +6");

    /* Word 2 is added, and bit 3 of word 3 negates first. */
    paint_stage(0x0000, 0x0101, 100, 0, 7);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0x40, 1);
    check(get16(M_PCELLS + 4u) == 107, "1ad54 adds word 2 to the sample");

    paint_stage(0x0000, 0x0101, 100, 0x0008, 7);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0x40, 1);
    check(get16(M_PCELLS + 4u) == 93, "1ad54 bit 3 negates the sample");

    /* A two-by-one run with a skew of 1, so both cells map into
     * range: the start corner takes +4 and the far column +2,
     * which is the quadrant rule actually being exercised. With a
     * skew of 0 the far cell maps to row -1 and is skipped. */
    paint_stage(0x0000, 0x0201, 0, 0, 7);
    sis_1ad54(&pnctx, m_strip(), 0, 1, 0x40, 1);
    check(get16(M_PCELLS + 8u + 4u) == 7,
          "1ad54 a 2x1 run paints the start corner at +4");
    check(get16(M_PCELLS + 176u + 2u) == 7,
          "1ad54 and the far column at +2");
    check(get16(M_PCELLS + 176u + 4u) == 0,
          "1ad54 and not the far column's +4");

    /* A skew of 0 sends the far cell out of range entirely. */
    paint_stage(0x0000, 0x0201, 0, 0, 7);
    sis_1ad54(&pnctx, m_strip(), 0, 0, 0x40, 1);
    check(get16(M_PCELLS + 176u + 2u) == 0,
          "1ad54 a skew of 0 drops the far cell");
}

/* ---- $1A444, the terrain build driver ---- */

/* The cell block is the real 4524 bytes, so it has to sit above
 * every other fixture in this file. Everything the driver reads
 * goes above the block in turn. */
#define M_BCELLS 0x6000u
#define M_BCEND 0x71ACu
#define M_BPLAY 0x7200u
#define M_BREC 0x7A80u
#define M_BLVL 0x7AC0u
#define M_BSTREAM 0x7AE0u
#define M_BHDRS 0x7B80u
#define M_BREFS 0x7C00u
#define M_BARMTAB 0x7C80u
#define M_BARMSEL 0x7CA0u
#define M_BROWTAB 0x7CC0u
#define M_BBEAT 0x7D00u
/* No M_BSBASE/M_BSEND: the search bounds are sis_tsearch_bounds, and
   the board fixes where they live. */
#define M_BSTAB 0x7D20u
#define M_BKEYTAB 0x7D60u
#define M_BPTAB 0x7D80u
#define M_BPSTRM 0x7DA0u

/* A SHORT end cell, for the vectors that need something to survive
 * the tail clear. The band clear's $420 longs are baked in and do
 * not follow it, which is itself a vector below. */
#define M_BSHORT (M_BCELLS + 0x400u)

static struct sis_accessreq build_access;
static struct sis_accessreq build_paint;
static struct sis_build bdctx;

static void build_stage(uint16_t height, uint16_t runs, uint16_t count,
                        const uint16_t *stream, unsigned int n,
                        uint32_t cellend)
{
    unsigned int i;

    memset(mem, 0, 0x18000u);
    memset(&build_access, 0, sizeof build_access);
    memset(&build_paint, 0, sizeof build_paint);

    bdctx.lvlrec = M_BLVL;
    bdctx.cells = M_BCELLS;
    bdctx.cellend = cellend;
    bdctx.refs = M_BREFS;
    bdctx.armtab = mem + M_BARMTAB;
    bdctx.armsel = M_BARMSEL;
    bdctx.rowtab = mem + M_BROWTAB;
    bdctx.playfield = M_BPLAY;
    bdctx.beat = M_BBEAT;
    bdctx.paint.lvlrec = M_BLVL;
    bdctx.paint.steps = mem + M_STEPS;
    bdctx.paint.cells = M_BCELLS;
    bdctx.paint.bank = &build_paint;
    bdctx.tclass.keyptr = M_BLVL;
    bdctx.tclass.difftab = mem + M_DIFF;
    /* The bounds are sis_tsearch_bounds now, not a context field - so
       the staging writes the cell rather than naming two addresses. */
    bdctx.bank = &build_access;

    put32(M_BLVL, M_BREC);
    /* the record's +$00 is the key table $1AA38 walks - on the
     * board that points into the bank window, which is why the
     * driver arms before classifying */
    put32(M_BREC + 0x00u, M_BKEYTAB);
    put32(M_BREC + 0x08u, M_BSTREAM);
    put16(M_BREC + 0x18u, height);
    put16(M_BREC + 0x1Au, runs);
    put32(M_BREC + 0x1Cu, M_BHDRS);
    put32(M_BREC + 0x20u, M_BPTAB);
    put16(M_BREC + 0x24u, count);

    put32(M_BKEYTAB, 0xFFFFFFFFu);
    put32(M_BPTAB, M_BPSTRM);
    mem[M_BPSTRM] = 7;
    mem[M_BPSTRM + 1u] = 0x80;

    /* sis_1abd4 does not terminate on a miss, so the table has to
     * hold every code the classifier can reach. The block is
     * cleared before the rows are classified, so a 0 is enough. */
    wr_be32(sis_tsearch_bounds, M_BSTAB);
    put16(M_BSTAB, 0);
    put16(M_BSTAB + 2u, 0);

    for (i = 0; i < 8u; i++) {
        put16(M_STEPS + i * 4u, (uint16_t)PAINT_STEPS[i][0]);
        put16(M_STEPS + i * 4u + 2u, (uint16_t)PAINT_STEPS[i][1]);
    }

    /* A span of zero walks off the end of the block, so every
     * staged header carries a real 1x1 one. */
    for (i = 0; i < 8u; i++)
        put16(M_BHDRS + i * 8u + 2u, 0x0101);

    for (i = 0; i < 32u; i++)
        put16(M_BROWTAB + i * 2u, (uint16_t)(i * 64u));

    for (i = 0; i < n; i++)
        put16(M_BSTREAM + i * 2u, stream[i]);
}

static void t_build(void)
{
    static const uint16_t s_stop[] = {0xFFFF};
    static const uint16_t s_band[] = {0xFFFE, 0xFFFF};
    static const uint16_t s_bits[] = {0x0000, 0xFFFF};
    static const uint16_t s_one[] = {0x0600, 0x1234, 0xFFFF};
    static const uint16_t s_two[] = {0x0600, 0x1111, 0x0700, 0x2222, 0xFFFF};
    static const uint16_t s_pos[] = {0x0702, 0x4321, 0xFFFF};
    unsigned int i;

    /* The search table's far end comes from the record's count. */
    build_stage(24, 0, 2, s_stop, 1, M_BCEND);
    sis_1a444(&bdctx);
    check(rd_be32(sis_tsearch_bounds + 4) == M_BSTAB + 2u,
          "1a444 sets the search end from the record's count");

    build_stage(24, 0, 8, s_stop, 1, M_BCEND);
    sis_1a444(&bdctx);
    check(rd_be32(sis_tsearch_bounds + 4) == M_BSTAB + 14u,
          "1a444 and it follows the count");

    /* The heartbeat is bumped once per run and once per row. */
    build_stage(24, 0, 2, s_stop, 1, M_BCEND);
    sis_1a444(&bdctx);
    check(mem[M_BBEAT] == 24, "1a444 bumps the beat once per row");

    build_stage(24, 3, 2, s_bits, 2, M_BCEND);
    sis_1a444(&bdctx);
    check(mem[M_BBEAT] == 27, "1a444 and once per run as well");

    /* $FFFE runs a second band, $FFFF stops. */
    build_stage(48, 0, 2, s_band, 2, M_BCEND);
    sis_1a444(&bdctx);
    check(mem[M_BBEAT] == 48, "1a444 FFFE runs a second band");

    build_stage(48, 0, 2, s_stop, 1, M_BCEND);
    sis_1a444(&bdctx);
    check(mem[M_BBEAT] == 24, "1a444 and FFFF stops after one");

    /* A band whose height comes out zero classifies nothing, and a
     * level shorter than a band gives the remainder. */
    build_stage(24, 0, 2, s_band, 2, M_BCEND);
    sis_1a444(&bdctx);
    check(mem[M_BBEAT] == 24, "1a444 a zero-height band classifies nothing");

    build_stage(30, 0, 2, s_band, 2, M_BCEND);
    sis_1a444(&bdctx);
    check(mem[M_BBEAT] == 30, "1a444 a 30-row level is a band plus six");

    /* The patch list. A position word is the row over the column,
     * 22 cells to a row, and the value lands in the cell's FIRST
     * word. These run with a height of zero so nothing classifies
     * over them, and a short end cell so the tail clear leaves
     * them alone. */
    build_stage(0, 0, 2, s_one, 3, M_BSHORT);
    sis_1a444(&bdctx);
    check(get16(M_BCELLS + 6u * 22u * 8u) == 0x1234,
          "1a444 patches the cell its position names");

    build_stage(0, 0, 2, s_pos, 3, M_BSHORT);
    sis_1a444(&bdctx);
    check(get16(M_BCELLS + (2u + 7u * 22u) * 8u) == 0x4321,
          "1a444 a position is row over column");

    build_stage(0, 0, 2, s_two, 5, M_BSHORT);
    sis_1a444(&bdctx);
    check(get16(M_BCELLS + 6u * 22u * 8u) == 0x1111,
          "1a444 consumes patch pairs in turn");
    check(get16(M_BCELLS + 7u * 22u * 8u) == 0x2222,
          "1a444 and then the next");

    /* The two clears are different sizes. The band clear is $420
     * longs whatever the end cell says; the tail clear is what the
     * two ends work out to. */
    build_stage(0, 0, 2, s_stop, 1, M_BSHORT);
    for (i = 0; i < 0x430u; i++)
        put32(M_BCELLS + i * 4u, 0x5A5A5A5Au);
    sis_1a444(&bdctx);
    check(get32(M_BCELLS + 0x41Fu * 4u) == 0,
          "1a444 the band clear reaches 41F");
    check(get32(M_BCELLS + 0x420u * 4u) == 0x5A5A5A5Au,
          "1a444 and stops short of 420");

    build_stage(0, 0, 2, s_stop, 1, M_BCEND);
    for (i = 0; i < 0x46Bu; i++)
        put32(M_BCELLS + i * 4u, 0x5A5A5A5Au);
    sis_1a444(&bdctx);
    check(get32(M_BCELLS + 0x46Au * 4u) == 0,
          "1a444 the tail clear reaches 46A");
    check(get32(M_BCELLS + 0x420u * 4u) == 0,
          "1a444 and covers what the band clear left");

    /* Two bank arms per band, both staged rather than performed.
     * The board differential pins each argument by breaking at
     * $2FFB8; what the host can see is the count and the one that
     * went last, which is the word at sis_access_idx_arg. */
    build_stage(24, 0, 2, s_stop, 1, M_BCEND);
    put16(SIS_ACCESS_IDX_ARG_ADDR, 0x0005);
    sis_1a444(&bdctx);
    check(build_access.n == 2, "1a444 arms the window twice a band");
    check(build_access.entry == SIS_ACCESS_IDX, "1a444 and names the arm entry");
    check(build_access.arg == 0x0005, "1a444 the last access takes the idx argument");

    build_stage(48, 0, 2, s_band, 2, M_BCEND);
    sis_1a444(&bdctx);
    check(build_access.n == 4, "1a444 two bands arm four times");

    /* One run is one paint, whether or not its bit is set: the
     * flags reach $2BC5C either way and only the painting is
     * gated. */
    build_stage(24, 5, 2, s_bits, 2, M_BCEND);
    sis_1a444(&bdctx);
    check(build_paint.n == 5, "1a444 paints once per run");

    build_stage(24, 0, 2, s_stop, 1, M_BCEND);
    sis_1a444(&bdctx);
    check(build_paint.n == 0, "1a444 and not at all without runs");

    printf("all build tests pass\n");
}

/* ---- $16EC6, the level setup that starts the chain ---- */

#define M_SLEVEL 0x7E00u
#define M_SRECTAB 0x7E10u
#define M_STAB662 0x7E40u
#define M_STAB664 0x7E60u
#define M_SBASE 0x7E88u
#define M_STOTAL 0x7E8Cu
#define M_SREC 0x7F00u

static struct sis_accessreq setup_access;
static struct sis_level lvctx;

/* One record serves both halves, the way $400474 does on the
 * board: the setup publishes it and sis_1a444 then reads its build
 * fields out of the same place. So M_SREC carries both sets, and
 * the build's own record cell is what the setup writes. */
static void setup_stage(uint16_t level, uint16_t w662, uint16_t w664,
                        uint16_t prev664, uint16_t f10, uint16_t f12,
                        uint32_t f26)
{
    static const uint16_t s_stop[] = {0xFFFF};

    /* build_stage clears mem, so it has to go first. A height of
     * zero keeps sis_1a444 to its clears, which is what lets the
     * staging above the block survive the call. */
    build_stage(0, 0, 2, s_stop, 1, M_BSHORT);
    memset(&setup_access, 0, sizeof setup_access);

    lvctx.level = M_SLEVEL;
    /* These three are pointers now, not mem offsets: a board supplies
     * them as linker symbols, so the host passes mem + offset. */
    lvctx.rectab = mem + M_SRECTAB;
    lvctx.tab662 = mem + M_STAB662;
    lvctx.tab664 = mem + M_STAB664;
    lvctx.lvlrec = M_BLVL;
    lvctx.srchbase = M_SBASE;
    lvctx.total = M_STOTAL;
    lvctx.bank = &setup_access;

    /* the build fields, so the record the setup publishes is one
     * sis_1a444 can also drive from */
    put32(M_SREC + 0x00u, M_BKEYTAB);
    put32(M_SREC + 0x08u, M_BSTREAM);
    put16(M_SREC + 0x18u, 0);
    put16(M_SREC + 0x1Au, 0);
    put32(M_SREC + 0x1Cu, M_BHDRS);
    put32(M_SREC + 0x20u, M_BPTAB);
    put16(M_SREC + 0x24u, 2);

    put16(M_SLEVEL, level);
    put32(M_SRECTAB + (uint32_t)level * 4u, M_SREC);
    put16(M_STAB662 + (uint32_t)level * 2u, w662);
    put16(M_STAB664 + (uint32_t)level * 2u, w664);
    put16(SIS_ACCESS_FIXED_ARG_ADDR, prev664);
    put16(M_SREC + 0x10u, f10);
    put16(M_SREC + 0x12u, f12);
    put32(M_SREC + 0x26u, f26);
}

static void t_setup(void)
{
    /* The three published cells, and the search base out of the
     * record the level named. */
    setup_stage(0, 0x0011, 0x0022, 0x00FF, 7, 0, 0x00123456u);
    sis_16ec6(&lvctx, &bdctx);
    check(get32(M_BLVL) == M_SREC, "16ec6 publishes the record pointer");
    check(get16(SIS_ACCESS_IDX_ARG_ADDR) == 0x0011, "16ec6 publishes the idx argument from its table");
    check(get16(SIS_ACCESS_FIXED_ARG_ADDR) == 0x0022, "16ec6 publishes the fixed argument from its table");
    check(get32(M_SBASE) == 0x00123456u,
          "16ec6 sets the search base from +26");

    setup_stage(3, 0x0033, 0x0044, 0x00FF, 7, 0, 0x00654321u);
    sis_16ec6(&lvctx, &bdctx);
    check(get16(SIS_ACCESS_IDX_ARG_ADDR) == 0x0033, "16ec6 the level indexes the idx table");
    check(get16(SIS_ACCESS_FIXED_ARG_ADDR) == 0x0044, "16ec6 and the fixed table");
    check(get32(M_SBASE) == 0x00654321u, "16ec6 and the record table");

    /* Two window requests, and the FIXED one goes last - carrying
     * the value cell664 held on the way in, not the one this call
     * just wrote. The board differential pins the arm's own
     * argument by breaking at $2FFB8; what a staged record shows
     * is the count, the order, and that one-behind value. */
    setup_stage(0, 0x0011, 0x0022, 0x0099, 7, 0, 0);
    sis_16ec6(&lvctx, &bdctx);
    check(setup_access.n == 2, "16ec6 stages two window requests");
    check(setup_access.entry == SIS_ACCESS_FIXED,
          "16ec6 and the fixed switch goes last");
    check(setup_access.arg == 0x0099, "16ec6 which takes the OLD fixed argument");
    check(get16(SIS_ACCESS_FIXED_ARG_ADDR) == 0x0022, "16ec6 having rewritten it afterwards");

    /* The total, from a sign-extended word. */
    setup_stage(0, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
    sis_16ec6(&lvctx, &bdctx);
    check(get32(M_STOTAL) == 100, "16ec6 the total takes the word at +10");

    setup_stage(0, 0x0011, 0x0022, 0x00FF, 0xFFFB, 0, 0);
    sis_16ec6(&lvctx, &bdctx);
    check(get32(M_STOTAL) == 0xFFFFFFFBu, "16ec6 and sign-extends it");

    /* Level 4 alone carries the word at +$12. */
    setup_stage(4, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
    sis_16ec6(&lvctx, &bdctx);
    check(get32(M_STOTAL) == 107, "16ec6 level 4 adds the word at +12");

    setup_stage(3, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
    sis_16ec6(&lvctx, &bdctx);
    check(get32(M_STOTAL) == 100, "16ec6 level 3 does not");

    setup_stage(5, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
    sis_16ec6(&lvctx, &bdctx);
    check(get32(M_STOTAL) == 100, "16ec6 nor level 5");

    setup_stage(4, 0x0011, 0x0022, 0x00FF, 100, 0xFFF9, 0);
    sis_16ec6(&lvctx, &bdctx);
    check(get32(M_STOTAL) == 93, "16ec6 and the +12 add is signed");

    printf("all setup tests pass\n");
}

/* ---- $4790, the audit fold both machines stage -------------- */

/* $4790 is witnessed rather than performed, so the whole of the C
 * side is the record: there is no arithmetic here to compare. What
 * these assert is that the record carries what diff_4790.rhai
 * proved the board reads off the stack - seven longs at fp+$08
 * through fp+$20, in push order - and that it counts calls.
 *
 * The two live call sites are the reason the order is asserted
 * rather than taken on trust. $11272 pushes a value and a row for
 * each player and then three tallies; $11476 pushes seven zeros.
 * Getting the pairs the wrong way round would put a player index
 * where the board wants a high-water value, and nothing on the
 * host side would notice. */
static void t_audit(void)
{
    static const uint32_t live[BIOS_AUDIT_ARGS] = {0x1234u, 0u, 0x5678u,
                                                   1u,      1u, 2u,
                                                   3u};
    static const uint32_t zeros[BIOS_AUDIT_ARGS] = {0u, 0u, 0u, 0u,
                                                    0u, 0u, 0u};
    struct bios_audit stage;
    unsigned int i;
    int ok;

    memset(&stage, 0, sizeof stage);
    bios_stage_audit(&stage, live);
    check(stage.n == 1, "4790 stages one audit request");
    check(stage.entry == BIOS_AUDIT, "4790 stages the $4790 entry");

    ok = 1;
    for (i = 0; i < BIOS_AUDIT_ARGS; i++) {
        if (stage.arg[i] != live[i]) {
            ok = 0;
        }
    }
    check(ok, "4790 stages the seven longs in fp order");

    /* The row arguments are kept exactly as passed. The board
     * clamps them against $1006F & 7 and writes the clamped value
     * back to its own frame, which is not the caller's cell. */
    check(stage.arg[1] == 0 && stage.arg[3] == 1,
          "4790 keeps both row arguments unclamped");
    check(stage.arg[4] == 1 && stage.arg[5] == 2 && stage.arg[6] == 3,
          "4790 keeps the three tallies distinct and in order");

    /* The setup machine's all-zero call is inert on the board, but
     * it is still a request the port made, so the record counts it
     * and takes its arguments like any other. */
    bios_stage_audit(&stage, zeros);
    check(stage.n == 2, "4790 counts the all-zero setup-machine call");
    ok = 1;
    for (i = 0; i < BIOS_AUDIT_ARGS; i++) {
        if (stage.arg[i] != 0u) {
            ok = 0;
        }
    }
    check(ok, "4790 replaces the record with the zero request");
}

/* ---- $2A24, blit and register ------------------------------- */

/* Half staged, half modelled, so both halves are asserted: the
 * staged blit request and the four-slot registration. Every
 * expectation was pinned on the board first by diff_2a24.rhai. */
static const struct bios_reg rctx = {M_TAB,  M_FLAGS, M_RDEST,
                                     M_RATTR, M_RZERO, M_RLIVE};

/* Clear the whole slot table and the staged record. */
static void base_reg(struct bios_blit *stage)
{
    memset(mem + M_TAB, 0, 16);
    memset(mem + M_FLAGS, 0, 4);
    memset(mem + M_RDEST, 0, 8);
    memset(mem + M_RATTR, 0, 8);
    memset(mem + M_RZERO, 0, 8);
    memset(mem + M_RLIVE, 0, 4);
    memset(stage, 0, sizeof *stage);
}

static void t_register(void)
{
    struct bios_blit stage;
    int32_t got;

    /* An empty table takes slot 0, and the blit is staged. */
    base_reg(&stage);
    got = bios_register(&rctx, &stage, 0x00401E00u, 0x1800, 0x001E);
    check(got == 1, "2a24 answers 1 when a slot was free");
    check(get32(M_TAB) == 0x00401E00u, "2a24 slot 0 holds the descriptor");
    check(mem[M_FLAGS] == 2, "2a24 slot 0 taken flag is 2");
    check(get16(M_RDEST) == 0x1800, "2a24 slot 0 holds the destination");
    check(get16(M_RATTR) == 0x001E, "2a24 slot 0 holds the attribute");
    check(mem[M_RLIVE] == 1, "2a24 slot 0 second flag is 1");
    check(get16(M_RZERO) == 0, "2a24 slot 0 clears its word");
    check(stage.n == 1 && stage.entry == BIOS_BLIT_WORDS,
          "2a24 stages one 2572 request");
    check(stage.desc == 0x00401E00u && stage.arg == 0x1800,
          "2a24 stages the descriptor and the destination word");

    /* Any non-zero flag busies a slot, not only the 2 it writes,
     * and the busy slot is left exactly as it was. */
    base_reg(&stage);
    mem[M_FLAGS] = 0x5A;
    got = bios_register(&rctx, &stage, 0x00401E40u, 0x3000, 0x0021);
    check(got == 1, "2a24 still answers 1 from slot 1");
    check(mem[M_FLAGS] == 0x5A, "2a24 leaves the busy flag alone");
    check(get32(M_TAB) == 0, "2a24 leaves the busy slot's long alone");
    check(get32(M_TAB + 4u) == 0x00401E40u, "2a24 registers in slot 1");
    check(mem[M_FLAGS + 1u] == 2, "2a24 slot 1 taken flag is 2");
    check(get16(M_RDEST + 2u) == 0x3000, "2a24 slot 1 destination");
    check(get16(M_RATTR + 2u) == 0x0021, "2a24 slot 1 attribute");
    check(mem[M_RLIVE + 1u] == 1, "2a24 slot 1 second flag");

    /* The fourth slot is reachable. */
    base_reg(&stage);
    mem[M_FLAGS] = 1;
    mem[M_FLAGS + 1u] = 1;
    mem[M_FLAGS + 2u] = 1;
    got = bios_register(&rctx, &stage, 0x00401E80u, 0x3C00, 0x001E);
    check(got == 1, "2a24 answers 1 from the fourth slot");
    check(get32(M_TAB + 12u) == 0x00401E80u, "2a24 registers in slot 3");
    check(mem[M_FLAGS + 3u] == 2, "2a24 slot 3 taken flag");

    /* A full table registers nothing and answers 0 - but the blit
     * was already asked for, because $2A3C runs before the search.
     * This is the one that a free-slot-first port would fail. */
    base_reg(&stage);
    mem[M_FLAGS] = 1;
    mem[M_FLAGS + 1u] = 1;
    mem[M_FLAGS + 2u] = 1;
    mem[M_FLAGS + 3u] = 1;
    got = bios_register(&rctx, &stage, 0x00401EC0u, 0x2000, 0x001E);
    check(got == 0, "2a24 answers 0 when every slot is taken");
    check(get32(M_TAB) == 0 && get32(M_TAB + 4u) == 0 &&
              get32(M_TAB + 8u) == 0 && get32(M_TAB + 12u) == 0,
          "2a24 a full table registers nothing");
    check(mem[M_RLIVE] == 0, "2a24 a full table sets no second flag");
    check(stage.n == 1 && stage.desc == 0x00401EC0u,
          "2a24 a full table still stages the blit");

    /* A destination with bit 15 set: the slot keeps the bare word.
     * On the board $2572 gets its sign extension, which the staged
     * word determines, so the record needs only the word. */
    base_reg(&stage);
    got = bios_register(&rctx, &stage, 0x00401E00u, 0xFFFF, 0x001E);
    check(got == 1, "2a24 answers 1 for the high-bit destination");
    check(get16(M_RDEST) == 0xFFFF, "2a24 stores the destination bare");
    check(stage.arg == 0xFFFF, "2a24 stages the destination word");
}

/* ---- $11654, the loader tail -------------------------------- */

/* The state and flavour cells, and the master word sis_delay
 * watches. Kept at 0 so the delay runs its full ten frames. */
#define M_STATE 0x4A70u
#define M_EA 0x4A72u
#define M_EE 0x4A74u
#define M_W390 0x4A76u

/* The eight descriptors, at their board addresses. Nothing
 * dereferences them - the staged blit records one and
 * bios_register stores one in a slot - so they are carried as the
 * values the ROM passes, which keeps these vectors readable
 * against diff_11654.rhai. */
/* The leading 0 was `mem`; sis_11654 reads its addresses absolutely
 * now, so the positional list starts at the state word. */
static const struct sis_11654 lctx_init = {
    M_STATE,   M_EA,      M_EE,
    M_W390,    0x00022A26u, 0x00022A32u,
    {0x00022A7Au, 0x00022A86u, 0x00022A92u},
    {0x00022A56u, 0x00022A62u, 0x00022A6Eu},
    0,         0,         0,         0};

static struct sis_11654 lctx;
static struct bios_blit lstage;

/* Stage the state word, the flavour word and a sentinel in the
 * byte, and clear the slot table the three registrations land in. */
static void base_11654(uint16_t state, uint16_t ea)
{
    lctx = lctx_init;
    lctx.blit = &lstage;
    lctx.reg = &rctx;
    lctx.tick = &tick;
    lctx.counter = &counter;
    base_reg(&lstage);
    put16(M_STATE, state);
    put16(M_EA, ea);
    put16(M_W390, 0);
    mem[M_EE] = 0x5A;
}

/* Assert the three registered descriptors and their destinations,
 * which is what makes each of the three calls separately visible:
 * the staged blit record keeps only the last request, but the slot
 * table keeps all three in the order they were made. */
static void check_flavour(const uint32_t *descs, uint16_t shift,
                          const char *tag)
{
    static const uint16_t dst[3] = {0x3800u, 0x3000u, 0x3C00u};
    unsigned int i;
    int ok = 1;

    for (i = 0; i < 3u; i++) {
        if (get32(M_TAB + i * 4u) != descs[i]) {
            ok = 0;
        }
        if (get16(M_RDEST + i * 2u) != (uint16_t)(dst[i] - shift)) {
            ok = 0;
        }
        if (mem[M_FLAGS + i] != 2) {
            ok = 0;
        }
    }
    check(ok, tag);
}

static void t_11654(void)
{
    uint8_t before;

    /* Flavour A with no shift: both leading copies, then three
     * registrations and two ten-frame paces. */
    base_11654(0, 0xFFFF);
    before = counter;
    sis_11654(&lctx);
    check(lstage.n == 5, "11654 flavour A stages five blits");
    check(lstage.desc == 0x00022A92u && lstage.arg == 0x3C00,
          "11654 flavour A ends on the third descriptor");
    check_flavour(lctx.fa, 0, "11654 flavour A registers its three");
    check(mem[M_EE] == 2, "11654 flavour A leaves 2 at 4003EE");
    check((uint8_t)(counter - before) == 20,
          "11654 paces ten frames twice, not three times");

    /* State 2 SKIPS the first copy rather than shifting it, so one
     * blit fewer, and every destination drops by $2000. */
    base_11654(2, 0xFFFF);
    sis_11654(&lctx);
    check(lstage.n == 4, "11654 state 2 skips the first copy");
    check(lstage.desc == 0x00022A92u && lstage.arg == 0x1C00,
          "11654 state 2 shifts the last destination");
    check_flavour(lctx.fa, 0x2000, "11654 state 2 shifts all three");
    check(mem[M_EE] == 2, "11654 state 2 still takes flavour A");

    /* State 3 stops after the two copies. */
    base_11654(3, 0xFFFF);
    before = counter;
    sis_11654(&lctx);
    check(lstage.n == 2, "11654 state 3 stages only the two copies");
    check(mem[M_EE] == 0x5A, "11654 state 3 writes no flavour byte");
    check(mem[M_FLAGS] == 0, "11654 state 3 registers nothing");
    check(counter == before, "11654 state 3 paces no frames");

    /* Flavour B, and its two boundaries. */
    base_11654(0, 0x0C);
    sis_11654(&lctx);
    check_flavour(lctx.fb, 0, "11654 flavour B registers its three");
    check(mem[M_EE] == 1, "11654 flavour B leaves 1 at 4003EE");

    base_11654(0, 0x17);
    sis_11654(&lctx);
    check_flavour(lctx.fb, 0, "11654 17 is still flavour B");
    check(mem[M_EE] == 1, "11654 17 leaves 1 at 4003EE");

    base_11654(0, 0x18);
    sis_11654(&lctx);
    check_flavour(lctx.fa, 0, "11654 18 is flavour A");
    check(mem[M_EE] == 2, "11654 18 leaves 2 at 4003EE");

    /* $0B is one short of flavour B, so neither runs. */
    base_11654(0, 0x0B);
    before = counter;
    sis_11654(&lctx);
    check(lstage.n == 2, "11654 0B stages only the two copies");
    check(mem[M_EE] == 0x5A, "11654 0B takes neither flavour");
    check(mem[M_FLAGS] == 0, "11654 0B registers nothing");
    check(counter == before, "11654 0B paces no frames");

    base_11654(0, 0);
    sis_11654(&lctx);
    check(mem[M_EE] == 0x5A, "11654 zero takes neither flavour");

    /* -1 is singled out before the range test, so it is flavour A
     * while every other negative is neither. */
    base_11654(0, 0xFFFE);
    sis_11654(&lctx);
    check(mem[M_EE] == 0x5A, "11654 -2 takes neither flavour");
    check(mem[M_FLAGS] == 0, "11654 -2 registers nothing");

    base_11654(0, 0x8000);
    sis_11654(&lctx);
    check(mem[M_EE] == 0x5A,
          "11654 the most negative word takes neither flavour");
}

/* ---- $11452, the setup state machine ------------------------ */

/* Nine leaves at once, so every address here is above 0x8000 where
 * the image has room. Every expectation was pinned on the board
 * first by diff_11452.rhai, 178 vectors.
 *
 * TWO DELIBERATE FIXTURE CHOICES, both stated because they differ
 * from the board:
 *
 *   The loader gets its OWN staged-blit record, separate from the
 *   one $11452 stages into. On the board there is one BIOS and one
 *   ordering, which diff_11452.rhai pins; here two records make
 *   $11452's own two requests separately observable, since a
 *   struct bios_blit keeps only the latest.
 *   The loader's own flavour word is parked at 0 so it takes
 *   neither flavour - two copies and out. $11654 has its own
 *   vectors in t_11654.
 *
 * ONE GAP, and it is the only one: the state-0 under path runs
 * $10504 when the master word is 1, and that leaf's fixture is
 * test_setup.c's, not this file's. The vectors below drive the
 * under path with a master of 2, which is the arm that SKIPS
 * $10504 - $011552's gate itself is asserted on the board. */

/* THE REAL TABLES, because sis_lvltable takes only the level now and
 * reads both from the map. These were host-local $8000 and $8400, and
 * staging there would simply never be read. Q_LDST stays local: the
 * destinations are whatever the pointer table names. */
#define Q_PTAB SIS_LVLTAB_ADDR
#define Q_LSLICE SIS_LVLSLICE_ADDR
#define Q_LDST 0x8600u   /* every pointer in the table aims here */
#define Q_TTD 0x8610u    /* sis_tabtail's 32-word destination */
#define Q_TTS 0x8660u    /* and its source */
#define Q_SLOTS 0x8700u  /* two stride-$E2 slots; also the $41 fill */
#define Q_RESET 0x8A00u  /* sis_slotreset's twelve tail cells */
#define Q_AREC 0x8B00u   /* sis_18cd2's tables follow */
#define Q_PAL 0x8C00u
#define Q_PTB0 0x8D00u
#define Q_PTB1 0x8D60u
#define Q_RNDS 0x8E00u
#define Q_QTAB 0x8E20u
#define Q_QEND 0x8E3Cu
#define Q_BTAB 0x8E40u
#define Q_SPWN 0x8E80u
#define Q_SEND 0x8F80u
#define Q_SCRB 0x9000u
#define Q_CNT 0x9100u

/* $11452's own cells, in the same shape the board has them. */
#define Q_STATE 0x9200u
#define Q_TIMER 0x9204u
#define Q_COUNT 0x9208u
#define Q_JINGLE 0x920Au
#define Q_E2 0x920Cu
#define Q_F460 0x920Eu
#define Q_TOGGLE 0x9210u
#define Q_PTRCELL 0x9214u
#define Q_F396 0x9218u
#define Q_MASTER 0x921Cu
#define Q_OPT 0x9220u
#define Q_W0 0x9230u  /* +0 and +2 words, +6 +8 +A bytes */
#define Q_SNDDIS 0x9240u
#define Q_SNDLAT 0x9244u
#define Q_QC 0x9250u
#define Q_QCAP 0x9260u
#define Q_RNG 0x9270u
#define Q_ROWSRC 0x9300u
/* $17044 advances its destination by $80 a row for six rows, so the
 * two tables below have to start past 0x9800 - they were at 0x9700
 * and the row copy zeroed the sound table out from under the
 * jingle. */
#define Q_ROWDST 0x9500u
#define Q_PTRTAB 0x9A00u /* the $1D364 analogue, two longs */
#define Q_SNDTAB 0x9A10u /* the $1EFAA analogue, three longs */
#define Q_COPY0 0x00022D26u
#define Q_COPY1 0x00022D32u

static struct sis_11452 qctx;
static struct bios_audit qaudit;
static struct bios_blit qblit;
static struct bios_blit qloadblit;
/* qlvl is gone with sis_lvltable's context; stage_lvltable below still
 * stages the memory the routine walks. */
/* qreset is gone with sis_slotreset's context. */
static struct sis_18cd2 qscat;
static struct sis_11428 qclear;
static struct sis_11654 qloader;
static uint16_t qrng;

/* Point all $C3 destination pointers at one scratch word, so the
 * copy is bounded and lands somewhere harmless. */
static void stage_lvltable(void)
{
    unsigned int i;

    for (i = 0; i < 0xC3u; i++)
        put32(Q_PTAB + i * 4u, Q_LDST);
    /* No context to fill: sis_lvltable takes the level and reads both
     * tables from the map, and its callee sis_tabtail reads $B00000
     * and $1FBD0 the same way. The pointer table above is still staged
     * because the routine walks it. */
    /* No `.tail`: sis_tabtail reads $B00000 and $1FBD0 from the map,
     * which is where $26B10 has them as immediates. Q_TTD and Q_TTS
     * were this file's stand-ins for that pair. */
}

static void stage_scatter(void)
{
    memset(&qscat, 0, sizeof qscat);
    qscat.randst = Q_RNDS;
    qscat.arec = Q_AREC;
    qscat.pal = Q_PAL;
    qscat.ptab0 = Q_PTB0;
    qscat.ptab1 = Q_PTB1;
    qscat.count = Q_CNT;
    qscat.spawn.q = Q_QTAB;
    qscat.spawn.qend = Q_QEND;
    qscat.spawn.spawn = Q_SPWN;
    qscat.spawn.send = Q_SEND;
    qscat.spawn.btab = Q_BTAB;
}

/* Nothing to stage: sis_slotreset takes no context and reads all
 * thirteen of its cells from the map. Q_RESET's twelve tail cells
 * were this file's stand-ins for them. */

/* The loader, parked so it takes neither flavour. */
static void stage_loader(void)
{
    memset(&qloader, 0, sizeof qloader);
    qloader.state = Q_STATE;
    qloader.ea = Q_RESET + 0x60u;
    qloader.ee = Q_RESET + 0x64u;
    qloader.w390 = Q_MASTER;
    qloader.lead0 = 0x00022A26u;
    qloader.lead1 = 0x00022A32u;
    qloader.fa[0] = 0x00022A7Au;
    qloader.fa[1] = 0x00022A86u;
    qloader.fa[2] = 0x00022A92u;
    qloader.fb[0] = 0x00022A56u;
    qloader.fb[1] = 0x00022A62u;
    qloader.fb[2] = 0x00022A6Eu;
    qloader.blit = &qloadblit;
    qloader.reg = &rctx;
    qloader.tick = &tick;
    qloader.counter = &counter;
    put16(qloader.ea, 0);
}

/* Stage everything and the dispatch word, with sentinels in each
 * cell an arm may or may not write. */
static void base_11452(uint16_t state, uint8_t count, uint8_t jingle,
                       uint16_t master, uint16_t opt)
{
    /* The state-0 under path runs $16EC6, so borrow t_setup's own
     * fixture for it rather than standing a second one up. */
    setup_stage(0, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
    stage_11428(&qclear);
    stage_lvltable();
    stage_scatter();
    stage_loader();
    base_reg(&qblit);
    memset(&qloadblit, 0, sizeof qloadblit);
    memset(&qaudit, 0, sizeof qaudit);
    qrng = 0x1234;

    memset(mem + Q_SLOTS, 0x5A, 0x290);
    put16(Q_STATE, state);
    mem[Q_COUNT] = count;
    mem[Q_JINGLE] = jingle;
    put16(Q_MASTER, master);
    put16(Q_OPT, opt);
    put16(Q_TIMER, 0x5A5A);
    mem[Q_E2] = 0x5A;
    mem[Q_F460] = 0x5A;
    put16(Q_TOGGLE, 0);
    put32(Q_PTRCELL, 0x5A5A5A5Au);
    put16(Q_F396, 0x5A5A);
    put16(Q_W0, 0x5A5A);
    put16(Q_W0 + 2u, 0x5A5A);
    mem[Q_W0 + 6u] = 0x5A;
    mem[Q_W0 + 8u] = 0x5A;
    mem[Q_W0 + 0x0Au] = 0x5A;
    put16(Q_SNDDIS, 0);
    mem[Q_SNDLAT] = 0;
    put32(Q_QC, Q_QTAB);
    put32(Q_QCAP, Q_QEND);
    /* Two toggled pointers and three jingle ids. */
    put32(Q_PTRTAB, 0x11112222u);
    put32(Q_PTRTAB + 4u, 0x33334444u);
    put32(Q_SNDTAB, 0x000000A1u);
    put32(Q_SNDTAB + 4u, 0x000000A2u);
    put32(Q_SNDTAB + 8u, 0x000000A3u);

    memset(&qctx, 0, sizeof qctx);
    qctx.state = Q_STATE;
    qctx.timer = Q_TIMER;
    qctx.count = Q_COUNT;
    qctx.jingle = Q_JINGLE;
    qctx.e2 = Q_E2;
    qctx.f460 = Q_F460;
    qctx.toggle = Q_TOGGLE;
    qctx.ptrcell = Q_PTRCELL;
    qctx.f396 = Q_F396;
    qctx.master = Q_MASTER;
    qctx.opt = Q_OPT;
    qctx.slots = Q_SLOTS;
    qctx.w0 = Q_W0;
    qctx.ptrtab = Q_PTRTAB;
    qctx.sndtab = Q_SNDTAB;
    qctx.copy0 = Q_COPY0;
    qctx.copy1 = Q_COPY1;
    qctx.snd_dis = Q_SNDDIS;
    qctx.snd_latch = Q_SNDLAT;
    qctx.qc = Q_QC;
    qctx.qcap = Q_QCAP;
    qctx.rng = &qrng;
    qctx.audit = &qaudit;
    qctx.blit = &qblit;
    qctx.clear = &qclear;
    qctx.scatter = &qscat;
    qctx.hs = &hs;
    qctx.level = &lvctx;
    qctx.build = &bdctx;
    qctx.prep = 0;
    qctx.loader = &qloader;
    qctx.row_src = Q_ROWSRC;
    qctx.row_dst = Q_ROWDST;
    qctx.tick = &tick;
    qctx.counter = &counter;
}

static void t_11452(void)
{
    /* Out of range: the prologue still runs and the tail still
     * does, but no arm touches a cell. */
    base_11452(0xFFFF, 0, 0, 1, 0);
    sis_11452(&qctx);
    check(qaudit.n == 1 && qaudit.entry == BIOS_AUDIT,
          "11452 the prologue stages one audit fold");
    check(qaudit.arg[0] == 0 && qaudit.arg[6] == 0,
          "11452 the prologue folds seven zeros");
    check(mem[Q_F460] == 0xFF, "11452 the prologue sets 400460 to FF");
    check(get16(Q_TIMER) == 0x5A5A,
          "11452 a negative state writes no timer");
    check(mem[Q_E2] == 0x5A, "11452 a negative state writes no 4003E2");
    check(qloadblit.n == 2, "11452 a negative state still runs the tail");

    base_11452(4, 0, 0, 1, 0);
    sis_11452(&qctx);
    check(get16(Q_TIMER) == 0x5A5A, "11452 state 4 writes no timer");
    check(qloadblit.n == 2, "11452 state 4 still runs the tail");

    /* State 1 is one cell. */
    base_11452(1, 0, 0, 1, 0);
    sis_11452(&qctx);
    check(get16(Q_TIMER) == 1, "11452 state 1 arms the timer at 1");
    check(mem[Q_E2] == 0x5A, "11452 state 1 writes nothing else");
    check(qblit.n == 0, "11452 state 1 stages no copies");

    /* State 3: two copies, timer 200, and bit 14 of the option
     * word left clear. */
    base_11452(3, 0, 0, 1, 0);
    sis_11452(&qctx);
    check(qblit.n == 2, "11452 state 3 stages two copies");
    check(qblit.desc == Q_COPY1 && qblit.arg == 0x3400,
          "11452 state 3's second copy is 22D32 at 3400");
    check(get16(Q_TIMER) == 200, "11452 state 3 arms the timer at 200");
    check(mem[Q_JINGLE] == 0,
          "11452 state 3 with bit 14 clear sets no flag");

    base_11452(3, 0, 0, 1, 0x4000);
    sis_11452(&qctx);
    check(mem[Q_JINGLE] == 1, "11452 bit 14 of 4003DC raises the flag");

    base_11452(3, 0, 0, 1, 0xBFFF);
    sis_11452(&qctx);
    check(mem[Q_JINGLE] == 0, "11452 only bit 14 of 4003DC counts");

    /* State 2: the five cells, the timer, and no jingle when the
     * flag is already clear. */
    base_11452(2, 0, 0, 1, 0);
    sis_11452(&qctx);
    check(get16(Q_W0) == 0 && get16(Q_W0 + 2u) == 0,
          "11452 state 2 clears the two words");
    check(mem[Q_W0 + 6u] == 0 && mem[Q_W0 + 8u] == 0 &&
              mem[Q_W0 + 0x0Au] == 0,
          "11452 state 2 clears the three bytes");
    check(get16(Q_TIMER) == 300, "11452 state 2 arms the timer at 300");
    check(mem[Q_JINGLE] == 0, "11452 state 2 leaves a clear flag clear");
    check(mem[Q_SNDLAT] == 0, "11452 state 2 stages no jingle");
    check(mem[Q_QTAB] == 0x13, "11452 state 2 pushes 13 on the queue");

    /* With the flag set, the jingle id is the LOW BYTE of the long
     * the table holds for the index $13A98 picked, and the flag is
     * cleared afterwards. */
    base_11452(2, 0, 1, 1, 0);
    sis_11452(&qctx);
    check(mem[Q_JINGLE] == 0, "11452 the jingle clears its own flag");
    check(mem[Q_SNDLAT] == 0xA1 || mem[Q_SNDLAT] == 0xA2 ||
              mem[Q_SNDLAT] == 0xA3,
          "11452 the jingle id comes from the three-entry table");
    check(get16(Q_TIMER) == 300, "11452 the jingle path still arms 300");

    /* State 0 under the limit, with a master of 2 so $10504 is the
     * arm that is skipped. A count of 6 becomes 7, which is still
     * under because the test is inclusive. */
    base_11452(0, 6, 0, 2, 0);
    sis_11452(&qctx);
    check(mem[Q_COUNT] == 7, "11452 state 0 bumps the pass count");
    check(mem[Q_E2] == 0, "11452 state 0 clears 4003E2");
    check(mem[Q_SNDLAT] == 1, "11452 state 0 stages sound 1");
    check(get16(Q_TIMER) == 0, "11452 the under path clears the timer");
    check(get16(Q_TOGGLE) == 1, "11452 the under path toggles 400394");
    check(get16(Q_F396) == 1, "11452 the under path sets 400396 to 1");
    check(get32(Q_PTRCELL) == 0x33334444u,
          "11452 the under path pulls the toggled pointer");
    check(get16(Q_STATE) == 0, "11452 the under path leaves the state");

    /* The toggle flips back and selects the other pointer. */
    base_11452(0, 0, 0, 2, 0);
    put16(Q_TOGGLE, 1);
    sis_11452(&qctx);
    check(get16(Q_TOGGLE) == 0, "11452 the toggle flips back to 0");
    check(get32(Q_PTRCELL) == 0x11112222u,
          "11452 a toggle of 0 pulls the first pointer");
    check(mem[Q_COUNT] == 1, "11452 the pass count still bumped");

    /* Over the limit: a count of 7 becomes 8 and tips it. The fill
     * runs, the state is forced to 3, the count clears, and the
     * dispatch is re-entered - so state 3's arm runs too. */
    base_11452(0, 7, 0, 1, 0x4000);
    sis_11452(&qctx);
    check(get16(Q_STATE) == 3, "11452 the over path forces state 3");
    check(mem[Q_COUNT] == 0, "11452 the over path clears the pass count");
    check(get16(Q_TIMER) == 200, "11452 the re-dispatch armed state 3");
    check(mem[Q_JINGLE] == 1, "11452 the re-dispatch saw bit 14 too");
    check(qblit.n == 2, "11452 the re-dispatch staged state 3's copies");
    check(get16(Q_F396) == 0x5A5A,
          "11452 the over path does not run the under arm");
    check(mem[Q_SLOTS + 0xC0u] == 0x41 && mem[Q_SLOTS + 0xC1u] == 0x41 &&
              mem[Q_SLOTS + 0xC2u] == 0x41,
          "11452 the fill writes slot 0's three bytes");
    check(mem[Q_SLOTS + 0xBFu] == 0x5A && mem[Q_SLOTS + 0xC3u] == 0x5A,
          "11452 the fill touches nothing either side");
    check(mem[Q_SLOTS + 0xE2u + 0xC0u] == 0x41 &&
              mem[Q_SLOTS + 0xE2u + 0xC1u] == 0x41 &&
              mem[Q_SLOTS + 0xE2u + 0xC2u] == 0x41,
          "11452 the fill writes slot 1's three bytes");
    check(mem[Q_SLOTS + 2u * 0xE2u + 0xC0u] == 0x5A,
          "11452 there is no third slot");
}

/* ---- $40D8, the audit counter read -------------------------- */

/* Modelled rather than staged, unlike $4790: the cold-boot init
 * reads counters $B and $C back into cartridge cells. Every
 * expectation was pinned on the board first by diff_40d8.rhai. */

#define K_CTL 0xF000u /* the long chased for the block */
#define K_BLK 0xF010u /* $60 bytes of block */
#define K_TAB 0xF080u /* thirteen descriptor pairs */
#define K_CFG 0xF0A0u /* what counter $D answers */
#define K_BLK2 0xF200u /* a second block, to prove ctl is chased */

/* The $795A descriptors, two bytes a counter. Byte 0's low five
 * bits are the block offset and its top three pick the packing;
 * byte 1 is the secondary index, and $40 means "none". */
static const uint8_t k_desc[13][2] = {
    {0x00, 0x00}, {0x01, 0x01}, {0x02, 0x02},
    {0x43, 0x03}, /* 12 bits high, offset 3 */
    {0x24, 0x04}, /* 12 bits low, offset 4 */
    {0x46, 0x05}, {0x27, 0x06},
    {0x0E, 0x07}, /* no packing bits: a single byte */
    {0x0F, 0x08}, {0x10, 0x09},
    {0x91, 0x40}, /* 16 bits, and no appended byte */
    {0x8A, 0x40}, /* the credit counter, shifted back down */
    {0x8C, 0x40}
};

static const struct bios_counter kctx = {K_CTL, K_TAB, K_CFG};

/* Fill the block so every byte is distinguishable: ctl[i] = i+$10,
 * which turns a wrong offset into a wrong value rather than a
 * coincidence. */
static void base_counter(void)
{
    unsigned int i;

    for (i = 0; i < 0x60u; i++)
        mem[K_BLK + i] = (uint8_t)(i + 0x10u);
    put32(K_CTL, K_BLK);
    for (i = 0; i < 13u; i++) {
        mem[K_TAB + i * 2u] = k_desc[i][0];
        mem[K_TAB + i * 2u + 1u] = k_desc[i][1];
    }
    /* $E3 is the Marble config byte, and it is negative. */
    mem[K_CFG] = 0xE3;
}

static void t_counter(void)
{
    base_counter();

    /* One per packing. */
    check(bios_counter(&kctx, 10) == 0x2122,
          "40d8 counter A is a bare 16-bit pair");
    check(bios_counter(&kctx, 3) == 0x13127,
          "40d8 counter 3 packs 12 bits high");
    check(bios_counter(&kctx, 4) == 0x41528,
          "40d8 counter 4 packs 12 bits low");
    check(bios_counter(&kctx, 7) == 0x1E2B,
          "40d8 counter 7 is a single byte plus one");

    /* Counter $B is shifted back down, so only ctl[$0A] survives
     * and the check byte beside it is ignored. */
    check(bios_counter(&kctx, 11) == 0x1A,
          "40d8 counter B answers just ctl[0A]");
    mem[K_BLK + 0x0Bu] = 0x99;
    check(bios_counter(&kctx, 11) == 0x1A,
          "40d8 counter B ignores the check byte");
    mem[K_BLK + 0x0Au] = 0x77;
    check(bios_counter(&kctx, 11) == 0x77,
          "40d8 counter B follows ctl[0A]");

    /* Its neighbour is not shifted and keeps both bytes. */
    base_counter();
    check(bios_counter(&kctx, 12) == 0x1C1D,
          "40d8 counter C keeps both of its bytes");

    /* Counter $D is the config byte, sign-extended and NEGATIVE,
     * and it reads no block at all. */
    check(bios_counter(&kctx, 13) == -29,
          "40d8 counter D answers the sign-extended config");
    memset(mem + K_BLK, 0, 0x60);
    check(bios_counter(&kctx, 13) == -29,
          "40d8 counter D does not read the block");

    /* The bound is unsigned, so a negative request is past it. */
    base_counter();
    check(bios_counter(&kctx, 14) == -1, "40d8 counter E answers -1");
    check(bios_counter(&kctx, 0xFF) == -1,
          "40d8 a large request answers -1");
    check(bios_counter(&kctx, -1) == -1,
          "40d8 a negative request is unsigned, so also -1");

    /* The control long is chased, which is why it is a field. The
     * second block goes well clear of the descriptor table at
     * K_TAB rather than just above the first one. */
    {
        unsigned int i;

        for (i = 0; i < 0x60u; i++)
            mem[K_BLK2 + i] = (uint8_t)(i + 0x50u);
        put32(K_CTL, K_BLK2);
        check(bios_counter(&kctx, 10) == 0x6162,
              "40d8 follows the control long to a new block");
    }
}

/* ---- $1101E, the master state machine ----------------------- */

/* Every expectation was pinned on the board first by
 * diff_1101e.rhai, 156 vectors.
 *
 * ONE GAP, stated rather than left implicit: state 5 calls $10504
 * unconditionally and state 3 calls it on its lower tail, and that
 * leaf's fixture is five nested contexts living in test_setup.c,
 * not this file. So state 5 is board-only here, and state 3 is
 * tested on its UPPER tail - a $400394 that passes 5, which goes
 * to state 6 without the prep call. diff_1101e.rhai covers state 5
 * twice and state 3 three ways.
 *
 * The clears want 8 KB each and the image has one 8 KB region
 * left, so $12174's base and $12186's base share it: the two arms
 * that use them are different vectors and each re-stages. */

/* The $400390 run, at the board's own displacements. The context
 * carries `master` alone and the port reaches the rest by
 * displacement, so these are derived: a fixture that spread them
 * would be describing a layout no board has. A wrong displacement in
 * the port still fails here - it writes a cell no assertion below
 * expects, and the one that should have changed did not. */
/* R_MASTER STAYS A FIXTURE ADDRESS, AND THAT WAS MEASURED. Pointing
 * it at SIS_MASTER_ADDR so R_F394 would be the real level word made
 * test_machine HANG - it ran past 90 seconds, stopping after the
 * $1A236 block, where it had taken about fifteen. Fifteen uses move
 * at once that way and one of them lands on a cell some routine reads
 * as a loop bound. Worth doing, but as its own change with the hang
 * diagnosed rather than as a rider on the sis_diesound conversion. */
#define R_MASTER 0xC100u
#define R_SETUP (R_MASTER + 2u)
#define R_TIMER 0xC108u
/* The $4003E2 run, likewise. Placed clear of R_MASTER's, which now
 * reaches to +$1C: at the old 0xC10C the two overlapped and
 * R_F3EA landed on R_F3A4's cell. On the board they are $36 apart. */
#define R_F3E2 0xC150u
#define R_F3E4 (R_F3E2 + 2u)
#define R_F3E8 (R_F3E2 + 6u)
#define R_F3EA (R_F3E2 + 8u)
#define R_F3EE (R_F3E2 + 0xCu)
#define R_F3F0 (R_F3E2 + 0xEu)
#define R_F3A4 (R_MASTER + 0x14u)
#define R_F3AC (R_MASTER + 0x1Cu)
#define R_F394 (R_MASTER + 4u)
#define R_F396 (R_MASTER + 6u)
#define R_F460 0xC124u
#define R_F39A (R_MASTER + 0xAu)
#define R_F768 0xC128u
/* $400006's run is a SYMBOL now - src/ramcells.h - so the fixture
 * does not place it and these name offsets into sis_ram_006 rather
 * than addresses in `mem`. Kept as names so the assertions below
 * still read as the cells they are.
 *
 * The old note, still true of any run that is a base rather than a
 * symbol: the context carries one address and reaches the others by
 * displacement, so these are derived rather than restated - a
 * fixture that moved one of them independently
 * would be describing a layout no board has. */
#define R_W6 0u
#define R_W8 2u
#define R_WA 4u
#define R_T54 0xC132u
#define R_T56 0xC134u
#define R_T58 0xC136u
#define R_SEED 0xC138u
#define R_LVL3 0xC13Au
/* The sound pair likewise: sis_diesound reaches both absolutely. */
#define R_SNDDIS SIS_SND_DISABLE_ADDR
#define R_SNDLAT SIS_SND_LATCH_ADDR
#define R_SNDT 0xC144u
#define R_SLOTS 0xC200u /* +$6E, +$BC and +$19E all live here */
#define R_DEREG 0xC400u /* three descriptors, $20 apart */
#define R_DSTR 0xC480u  /* their strings, each an empty one */
#define R_EBASE 0xC4A0u /* bios_erase's video base */
#define R_EMODE 0xC4C0u
#define R_ESHTAB 0xC4C4u
#define R_EADV 0xC4C8u
#define R_ELIMIT 0xC4CCu
#define R_BCTL 0xC500u  /* the long bios_classify chases */
#define R_BBLOCK 0xC520u
#define R_CRED 0xC560u
#define R_SPARE 0xC562u
#define R_TICKS 0xC564u
#define R_STAMP 0xC568u
#define R_BFLAGS 0xC56Cu
#define R_CLEARS 0xD000u /* 8 KB, shared by $12174 and $12186 */

static struct sis_1101e mctx;
static struct sis_10fce mframe;
static struct sis_pending mpend;
static struct bios_audit maudit;
static struct bios_dereg mdreg;
static struct bios_state mbios;
static struct sis_sndpick msnd;
static struct bios_blit mblit;

static void base_1101e(uint16_t state)
{
    unsigned int i;

    /* The leaves $1101E shares with $11452 are staged the same
     * way, which also gives it a loader and a setup machine. The
     * master word there is 2, not 1, for the same reason t_11452
     * uses 2: it is the arm that skips $10504, whose fixture this
     * file does not have. */
    base_11452(0, 0, 0, 2, 0);

    memset(&mpend, 0, sizeof mpend);
    memset(&maudit, 0, sizeof maudit);
    memset(&mblit, 0, sizeof mblit);
    memset(mem + R_SLOTS, 0, 0x1A8);
    memset(mem + R_DEREG, 0, 0x80);
    memset(mem + R_DSTR, 0, 0x20);
    memset(mem + R_CLEARS, 0x5A, 0x2000);

    /* Three descriptors whose strings are empty and whose +6 byte
     * and limit word are zero, so bios_erase clears no video word
     * and follows no link. */
    for (i = 0; i < 3u; i++)
        put32(R_DEREG + i * 0x20u + 2u, R_DSTR + i * 8u);
    put16(R_ELIMIT, 0);
    put16(R_EMODE, 0);
    put16(R_ESHTAB, 0);
    put16(R_ESHTAB + 2u, 0);
    put16(R_EADV, 0);
    put16(R_EADV + 2u, 0);

    memset(&mdreg, 0, sizeof mdreg);
    mdreg.tab = M_TAB;
    mdreg.flags = M_FLAGS;
    /* .v is gone: bios_vaddr names the three video cells itself, so
     * R_EBASE, R_EMODE and R_ESHTAB are the map's addresses. */
    mdreg.er.adv = R_EADV;
    mdreg.er.limit = R_ELIMIT;

    /* bios_classify wants the +$0A byte and its one's complement
     * at +$0B; 0 and $FF give a cost of 1. With no credits the
     * budget answers 0, which is all this needs to be definite. */
    memset(mem + R_BBLOCK, 0, 0x20);
    put32(R_BCTL, R_BBLOCK);
    mem[R_BBLOCK + 0x0Au] = 0;
    mem[R_BBLOCK + 0x0Bu] = 0xFF;
    mem[R_CRED] = 0;
    mem[R_SPARE] = 0;
    memset(&mbios, 0, sizeof mbios);
    mbios.ctl = R_BCTL;
    mbios.cred = R_CRED;
    mbios.spare = R_SPARE;
    mbios.ticks = R_TICKS;
    mbios.stamp = R_STAMP;
    mbios.flags = R_BFLAGS;

    memset(&msnd, 0, sizeof msnd);
    msnd.timer = R_SNDT;
    msnd.snd_dis = R_SNDDIS;
    msnd.snd_latch = R_SNDLAT;
    put16(R_SNDT, 0);

    /* Sentinels everywhere an arm may or may not write. */
    put16(R_MASTER, state);
    put16(R_SETUP, 0x5A5A);
    put16(R_TIMER, 0x5A5A);
    mem[R_F3E2] = 0x5A;
    mem[R_F3E4] = 0x5A;
    mem[R_F3E8] = 0x5A;
    put16(R_F3EA, 0x5A5A);
    mem[R_F3EE] = 0x5A;
    mem[R_F3F0] = 0x10;
    mem[R_F3A4] = 0x5A;
    mem[R_F3AC] = 0x5A;
    put16(R_F394, 0x5A5A);
    put16(R_F396, 0x5A5A);
    mem[R_F460] = 0x5A;
    mem[R_F39A] = 0x5A;
    put16(R_F768, 0x5A5A);
    sis_ram_006[R_W6] = 0x5A;
    sis_ram_006[R_W8] = 0x5A;
    sis_ram_006[R_WA] = 0x5A;
    mem[R_T54] = 0;
    mem[R_T56] = 0;
    mem[R_T58] = 0;
    mem[R_SEED] = 0;
    mem[R_LVL3] = 0;
    put16(R_SNDDIS, 0);
    mem[R_SNDLAT] = 0;

    memset(&mctx, 0, sizeof mctx);
    /* Two bases, not fifteen fields: the rest of each run is reached
     * by displacement. */
    mctx.master = R_MASTER;
    mctx.timer = R_TIMER;
    mctx.slots = R_SLOTS;
    /* $400006 is not wired: src/ramcells.h names it and this binary
     * links src/ramcells.c's definition, so the assertions read
     * sis_ram_006 directly. $4003E2 is still a field. */
    mctx.f3e2 = R_F3E2;
    mctx.f460 = R_F460;
    mctx.f768 = R_F768;
    mctx.t54 = R_T54;
    mctx.t56 = R_T56;
    mctx.t58 = R_T58;
    mctx.seed = R_SEED;
    mctx.dereg[0] = R_DEREG;
    mctx.dereg[1] = R_DEREG + 0x20u;
    mctx.dereg[2] = R_DEREG + 0x40u;
    mctx.snd_dis = R_SNDDIS;
    mctx.snd_latch = R_SNDLAT;
    mctx.lvl3 = R_LVL3;
    mctx.play = R_CLEARS;
    mctx.vclear = R_CLEARS;
    mctx.text = M_TEXT;
    mctx.pend = &mpend;
    mctx.audit = &maudit;
    mctx.dreg = &mdreg;
    mctx.bios = &mbios;
    mctx.clear = &qclear;
    mctx.desc = &desc;
    mctx.olist = &olist;
    mctx.level = &lvctx;
    mctx.build = &bdctx;
    mctx.prep = 0;
    mctx.setupm = &qctx;
    mctx.loader = &qloader;
    mctx.sndpick = &msnd;
    /* Arm 0 calls $10FCE now. The driver's own sub-contexts stay
     * null here, so each records its entry address rather than
     * running: what arm 0 is being tested for is that it reaches
     * the driver at all, and t_10fce covers the driver itself. */
    memset(&mframe, 0, sizeof mframe);
    mframe.heart = R_F3F0;
    mframe.pend = &mpend;
    mctx.frame = &mframe;
    mctx.tick = &tick;
    mctx.counter = &counter;
}

/* Did the pending record hold exactly this one entry? */
static int pended_only(uint32_t entry)
{
    return mpend.n == 1u && mpend.entry[0] == entry;
}

static void t_1101e(void)
{
    /* Out of range: the table is bounded signed and the tail is a
     * bare return, so nothing at all happens. */
    base_1101e(0xFFFF);
    sis_1101e(&mctx);
    check(mpend.n == 0, "1101e a negative state reaches no leaf");
    check(get16(R_SETUP) == 0x5A5Au, "1101e a negative state writes nothing");
    check(mem[R_F3F0] == 0x10, "1101e nor bumps the frame byte");

    base_1101e(7);
    sis_1101e(&mctx);
    check(mpend.n == 0, "1101e state 7 reaches no leaf");

    /* State 0 is the frame driver and nothing else, and it RUNS
     * it now. None of the driver's ported callees is wired in
     * this fixture, so every declinable one records itself: the
     * record holds the first eight and n counts every attempt.
     * The two heartbeat bumps are the unambiguous witness that
     * the body ran rather than just the first pend.
     *
     * NINE, DOWN FROM TEN, and down from eleven before that. The
     * same thing has now happened twice: $189E2 stopped being
     * declinable because its three cells are all map cells, and
     * $1912C has for the same reason - struct sis_1912c's one field
     * was a struct sis_foe * for sis_facing, and every one of struct
     * sis_foe's eight turned out to be a callee's own operand or an
     * already-named cell. A routine with no context cannot be
     * declined, so it runs here rather than recording itself. */
    base_1101e(0);
    mem[R_F3F0] = 0x10;
    sis_1101e(&mctx);
    check(mpend.n == 8u && mpend.entry[0] == SIS_PEND_13EE6,
          "1101e state 0 runs the frame driver");
    check(mem[R_F3F0] == 0x12, "1101e state 0 bumps the heartbeat twice");
    check(get16(R_MASTER) == 0, "1101e state 0 leaves the master word");

    /* State 1, the dereg-and-kick path: flavour 1 with the
     * threshold at or above $18, and a setup word of 2 taking the
     * loader branch. */
    base_1101e(1);
    mem[R_F3EE] = 1;
    put16(R_F3EA, 0x18);
    put16(R_SETUP, 2);
    sis_1101e(&mctx);
    check(get16(R_TIMER) == 0, "1101e state 1 clears the timer after a kick");
    check(get16(R_SETUP) == 2, "1101e the loader branch leaves 400392 at 2");
    check(mem[R_SLOTS + 0x6Eu] == 0,
          "1101e the loader branch stamps no 400086");
    check(pended_only(SIS_PEND_28232), "1101e state 1 records 28232");
    check(qloadblit.n == 2, "1101e the loader branch ran the loader");

    /* A setup word other than 2 takes the setup-machine branch,
     * which stamps the slot byte and forces the word to 2. */
    base_1101e(1);
    mem[R_F3EE] = 1;
    put16(R_F3EA, 0x18);
    put16(R_SETUP, 0);
    sis_1101e(&mctx);
    check(mem[R_SLOTS + 0x6Eu] == 0xFF,
          "1101e the setup branch stamps 400086");
    check(get16(R_SETUP) == 2, "1101e and forces 400392 to 2");

    /* $17 is one short of the bound, so no kick and the timer just
     * counts down. */
    base_1101e(1);
    mem[R_F3EE] = 1;
    put16(R_F3EA, 0x17);
    put16(R_TIMER, 5);
    put16(R_SETUP, 1);
    sis_1101e(&mctx);
    check(get16(R_TIMER) == 4, "1101e 17 does not kick, so the timer counts");

    /* Flavour 0 kicks from $0C. */
    base_1101e(1);
    mem[R_F3EE] = 0;
    put16(R_F3EA, 0x0C);
    put16(R_SETUP, 2);
    sis_1101e(&mctx);
    check(get16(R_TIMER) == 0, "1101e the flavour-0 path also kicks");

    base_1101e(1);
    mem[R_F3EE] = 0;
    put16(R_F3EA, 0x0B);
    put16(R_TIMER, 5);
    put16(R_SETUP, 1);
    sis_1101e(&mctx);
    check(get16(R_TIMER) == 4, "1101e 0B does not kick");

    /* The rotation: a timer of 1 reaches zero, and the wrap only
     * happens once the setup word has PASSED 2. */
    base_1101e(1);
    mem[R_F3EE] = 0x5A;
    put16(R_F3EA, 0);
    put16(R_TIMER, 1);
    put16(R_SETUP, 2);
    sis_1101e(&mctx);
    check(get16(R_SETUP) == 0, "1101e a setup word of 2 rotates to 0");
    /* With the word back at 0 and the master word still 1, the
     * frame driver is reached as well. Ten, down from eleven and
     * twelve before that, for the same reason the state-0 count
     * fell twice: $189E2 and now $1912C are no longer declinable. */
    check(mpend.n == 9u && mpend.entry[1] == SIS_PEND_13EE6,
          "1101e the rotation to 0 reaches the frame driver");

    base_1101e(1);
    mem[R_F3EE] = 0x5A;
    put16(R_F3EA, 0);
    put16(R_TIMER, 1);
    put16(R_SETUP, 1);
    sis_1101e(&mctx);
    check(get16(R_SETUP) == 2, "1101e a setup word of 1 rotates to 2 and stays");
    check(pended_only(SIS_PEND_28232),
          "1101e and does not reach the frame driver");

    /* State 2: the seven audit arguments, and the dead block. */
    base_1101e(2);
    mem[R_F3A4] = 1;
    put16(R_F396, 2);
    put32(R_SLOTS + 0xBCu, 0x11112222u);
    put32(R_SLOTS + 0x19Eu, 0x33334444u);
    mem[R_T54] = 1;
    mem[R_T56] = 2;
    mem[R_T58] = 0x80;
    put16(R_F3EA, 0x100);
    sis_1101e(&mctx);
    check(maudit.n == 1 && maudit.entry == BIOS_AUDIT,
          "1101e state 2 stages one audit fold");
    check(maudit.arg[0] == 0x11112222u, "1101e audit arg0 is the first ball");
    check(maudit.arg[1] == 2, "1101e audit arg1 is the first index");
    check(maudit.arg[2] == 0x33334444u, "1101e audit arg2 is the second ball");
    check(maudit.arg[3] == 1, "1101e audit arg3 is 3 minus the first");
    check(maudit.arg[4] == 1 && maudit.arg[5] == 2,
          "1101e audit args 4 and 5 are the tally bytes");
    check(maudit.arg[6] == 0xFFFFFF80u,
          "1101e audit arg6 sign-extends its tally byte");
    /* The dead block would have zeroed the smaller ball. */
    check(get32(R_SLOTS + 0xBCu) == 0x11112222u &&
              get32(R_SLOTS + 0x19Eu) == 0x33334444u,
          "1101e the dead block zeroes neither ball");
    check(mem[R_F3AC] == 0, "1101e state 2 clears 4003AC");
    check(get16(R_MASTER) == 1, "1101e state 2 falls to state 1");
    check(get16(R_F394) == 1, "1101e state 2 sets 400394 to 1");
    check(get16(R_SETUP) == 2, "1101e state 2 sets 400392 to 2");
    check(get16(R_TIMER) == 0x96, "1101e state 2 arms the timer at 96");
    check(mem[R_F3E4] == 0, "1101e state 2 clears 4003E4");
    check(get16(R_F3EA) == 0,
          "1101e state 2 replaces the threshold with the budget");
    /* Two $4686 records then two $11B18 records, in that order. */
    check(mpend.n == 4 && mpend.entry[0] == SIS_PEND_4686 &&
              mpend.entry[1] == SIS_PEND_4686 &&
              mpend.entry[2] == SIS_PEND_11B18 &&
              mpend.entry[3] == SIS_PEND_11B18,
          "1101e state 2 records both classifies then both checks");

    /* $400396 of 1 collapses both indices to zero. */
    base_1101e(2);
    mem[R_F3A4] = 1;
    put16(R_F396, 1);
    put16(R_F3EA, 0x100);
    sis_1101e(&mctx);
    check(maudit.arg[1] == 0 && maudit.arg[3] == 0,
          "1101e a 400396 of 1 zeroes both audit indices");

    /* A non-1 $4003A4 gives indices of 1 and 2. */
    base_1101e(2);
    mem[R_F3A4] = 0;
    put16(R_F396, 2);
    put16(R_F3EA, 0x100);
    sis_1101e(&mctx);
    check(maudit.arg[1] == 1 && maudit.arg[3] == 2,
          "1101e a non-1 4003A4 gives indices of 1 and 2");

    /* A threshold of -1 is left alone, with no budget call. */
    base_1101e(2);
    mem[R_F3A4] = 0;
    put16(R_F396, 2);
    put16(R_F3EA, 0xFFFF);
    sis_1101e(&mctx);
    check(get16(R_F3EA) == 0xFFFFu,
          "1101e a threshold of -1 skips the budget call");

    /* State 3's upper tail: a $400394 that passes 5 goes to state
     * 6 and never reaches $10504. */
    base_1101e(3);
    put16(R_F394, 5);
    sis_1101e(&mctx);
    check(get16(R_F394) == 6, "1101e a 400394 of 5 becomes 6");
    check(get16(R_MASTER) == 6, "1101e which sends state 3 to state 6");
    check(get16(R_F768) == 0xFFFFu, "1101e state 3 sets 400768 to -1");
    check(mem[R_F39A] == 1, "1101e state 3 raises 40039A");
    check(mem[R_F3F0] == 0x11, "1101e state 3 bumps the frame byte");
    check(mem[R_F460] == 0xFF, "1101e state 3 stamps 400460");
    check(sis_ram_006[R_W6] == 0 && sis_ram_006[R_W8] == 0 &&
              sis_ram_006[R_WA] == 0,
          "1101e state 3 clears the three bytes");
    check(pended_only(SIS_PEND_118D2), "1101e state 3 records 118D2");
    /* $12186 ran: 18 longs of the first row, and the gap after. */
    check(get32(R_CLEARS) == 0 && get32(R_CLEARS + 17u * 4u) == 0,
          "1101e state 3 ran the strided clear");
    check(get32(R_CLEARS + 18u * 4u) == 0x5A5A5A5Au,
          "1101e and left its gap alone");

    /* The arm opens with sis_diesound, which always asks for $3A
     * then $3B, so the latch is never idle here. A $400394 that is
     * not 3 adds no jingle on top, leaving $3B standing.
     *
     * The jingle case itself needs $400394 == 3, which becomes 4
     * and so takes the LOWER tail and $10504 - board-only, and
     * diff_1101e.rhai pins it. */
    base_1101e(3);
    put16(R_F394, 6);
    mem[R_SNDLAT] = 0;
    sis_1101e(&mctx);
    check(mem[R_SNDLAT] == 0x3B,
          "1101e a 400394 of 6 adds no jingle over the death sound");

    /* State 4: the two writes and the wait happen, then the record.
     * The master word is left at 4, which is the documented dead
     * end until $16A20 lands. */
    base_1101e(4);
    sis_ram_006[R_W8] = 0x77;
    sis_1101e(&mctx);
    check(sis_ram_006[R_W8] == 0, "1101e state 4 clears 400008");
    check(mem[R_F39A] == 1, "1101e state 4 raises 40039A");
    check(pended_only(SIS_PEND_16A20), "1101e state 4 records 16A20");
    check(get16(R_MASTER) == 4,
          "1101e state 4 cannot advance without 16A20");

    /* State 6. */
    base_1101e(6);
    sis_1101e(&mctx);
    check(sis_ram_006[R_W6] == 0 && sis_ram_006[R_W8] == 0 &&
              sis_ram_006[R_WA] == 0,
          "1101e state 6 clears the three bytes");
    check(mem[R_F3E8] == 0, "1101e state 6 clears 4003E8");
    check(mem[R_F3E2] == 0, "1101e state 6 clears 4003E2");
    check(mem[R_SNDLAT] == 0x1B, "1101e state 6 stages sound 1B");
    check(pended_only(SIS_PEND_18A88), "1101e state 6 records 18A88");
    check(get16(R_MASTER) == 2, "1101e state 6 goes to state 2");
    /* $12174 cleared 2048 longs of the shared region. */
    check(get32(R_CLEARS) == 0 && get32(R_CLEARS + 2047u * 4u) == 0,
          "1101e state 6 ran the playfield clear");
}

/* ---- $1464A, the cold-boot init ----------------------------- */

/* Every expectation was pinned on the board first by
 * diff_1464a.rhai, 65 vectors.
 *
 * The two drains need the feeder hooks above: neither loop can
 * move its own exit condition, so without a stand-in for the
 * VBLANK handler they do not return. That is faithful, not a
 * workaround - see src/machine.h. */

#define J_CELLS 0x10000u /* the singleton cells, spaced 4 apart */
#define J_SLOTS 0x10100u /* two $E2 records plus slack */
#define J_MARB 0x10400u  /* two $7C records plus slack */
#define J_HW 0x10580u    /* the two mirrors and the watchdog */
#define J_HICTL 0x10590u /* bios_hiscore's control long */
#define J_HIBLK 0x105A0u /* the block it chases */
#define J_HIREC 0x10600u /* and its scratch record */
#define J_ARMS 0x10800u  /* the six arm-record arrays */
/* The two descriptors. bios_dereg runs bios_erase on whichever it
 * is handed, and that DEREFERENCES it - the +2 long is a string
 * pointer - so unlike the board's $22A1A and $228E2 these have to
 * be real in-image records. */
#define J_DESC0 0x10700u
#define J_DESC1 0x10720u
#define J_DSTR 0x10740u

#define J_W0 (J_CELLS + 0x00u)
#define J_W2 (J_CELLS + 0x04u)
#define J_W6 (J_CELLS + 0x08u)
#define J_W8 (J_CELLS + 0x0Cu)
#define J_WA (J_CELLS + 0x10u)
#define J_WE (J_CELLS + 0x14u)
#define J_MASTER (J_CELLS + 0x18u)
#define J_F396 (J_CELLS + 0x1Cu)
#define J_F39C (J_CELLS + 0x20u)
#define J_F39E (J_CELLS + 0x24u) /* +2 and +4 are used too */
#define J_F3A8 (J_CELLS + 0x30u)
#define J_F3AA (J_CELLS + 0x34u)
#define J_F3AC (J_CELLS + 0x38u)
#define J_F3B2 (J_CELLS + 0x3Cu)
#define J_F3B4 (J_CELLS + 0x40u)
#define J_F3B8 (J_CELLS + 0x44u)
#define J_F3DC (J_CELLS + 0x48u)
#define J_F3DE (J_CELLS + 0x4Cu)
#define J_F3E2 (J_CELLS + 0x50u)
#define J_F3E6 (J_CELLS + 0x54u)
#define J_F3EA (J_CELLS + 0x58u)
#define J_F3EE (J_CELLS + 0x5Cu)
#define J_F3F0 (J_CELLS + 0x60u)
#define J_F408 (J_CELLS + 0x64u)
#define J_F45C (J_CELLS + 0x68u)
#define J_F45E (J_CELLS + 0x6Cu)
#define J_F460 (J_CELLS + 0x70u)
#define J_SNDDIS (J_CELLS + 0x74u)
#define J_SNDLAT (J_CELLS + 0x78u)

static struct sis_1464a jctx;
static struct sis_armreset jarms;
static struct bios_vmode jvmode;
static struct sis_boot jboot;

static void base_1464a(uint8_t we, uint16_t b8, int firstheld)
{
    memset(&mpend, 0, sizeof mpend);
    memset(&mblit, 0, sizeof mblit);
    memset(&jvmode, 0, sizeof jvmode);
    base_reg(&qblit);
    stage_lvltable();
    base_counter();

    memset(mem + J_CELLS, 0x5A, 0x80);
    memset(mem + J_SLOTS, 0x5A, 0x300);
    memset(mem + J_MARB, 0x5A, 0x180);
    memset(mem + J_HW, 0, 0x10);
    memset(mem + J_ARMS, 0, 0x1400);
    memset(mem + J_HIBLK, 0, 0x60);
    memset(mem + J_HIREC, 0, 0x20);
    /* Two descriptors with empty strings, a zero +6 byte and a
     * zero limit, so bios_erase clears no video word and follows
     * no link. */
    memset(mem + J_DESC0, 0, 0x60);
    put32(J_DESC0 + 2u, J_DSTR);
    put32(J_DESC1 + 2u, J_DSTR + 8u);

    mem[J_WE] = we;
    put16(J_F3B8, b8);
    mem[J_F3F0] = 0x10;
    mem[J_SNDDIS] = 0;
    mem[J_SNDDIS + 1u] = 0;
    mem[J_SNDLAT] = 0;

    /* bios_hiscore reads five bytes an entry, thirty into the
     * block the control long points at. Entry 0's score bytes
     * decide whether the first record comes back occupied. */
    put32(J_HICTL, J_HIBLK);
    mem[J_HIBLK + 30u] = firstheld != 0 ? 0x11 : 0;

    memset(&jarms, 0, sizeof jarms);
    sis_host_image = mem;
    jarms.f0ba = J_ARMS;
    jarms.f096 = J_ARMS + 0x300u;
    jarms.f07a = J_ARMS + 0x500u;
    jarms.f006 = J_ARMS + 0x700u;
    jarms.effe = J_ARMS + 0x900u;
    jarms.f016 = J_ARMS + 0xA00u;

    memset(&jboot, 0, sizeof jboot);
    jboot.opt = J_CELLS + 0x7Cu;
    jboot.flag = J_CELLS + 0x7Eu;
    jboot.count = J_CELLS + 0x7Fu;
    jboot.tick = J_SLOTS + 0x2F0u;
    jboot.timer = J_F3B8;
    jboot.slice.base = J_MARB + 0x160u;

    memset(&jctx, 0, sizeof jctx);
    jctx.w0 = J_W0;
    jctx.w2 = J_W2;
    jctx.w6 = J_W6;
    jctx.w8 = J_W8;
    jctx.wa = J_WA;
    jctx.we = J_WE;
    jctx.mirror0 = J_HW;
    jctx.mirror1 = J_HW + 4u;
    jctx.wdog = J_HW + 8u;
    jctx.slots = J_SLOTS;
    jctx.marb = J_MARB;
    jctx.master = J_MASTER;
    jctx.f396 = J_F396;
    jctx.f39c = J_F39C;
    jctx.f39e = J_F39E;
    jctx.f3a8 = J_F3A8;
    jctx.f3aa = J_F3AA;
    jctx.f3ac = J_F3AC;
    jctx.f3b2 = J_F3B2;
    jctx.f3b4 = J_F3B4;
    jctx.f3b8 = J_F3B8;
    jctx.f3dc = J_F3DC;
    jctx.f3de = J_F3DE;
    jctx.f3e2 = J_F3E2;
    jctx.f3e6 = J_F3E6;
    jctx.f3ea = J_F3EA;
    jctx.f3ee = J_F3EE;
    jctx.f3f0 = J_F3F0;
    jctx.f408 = J_F408;
    jctx.f408val = 0x0040040Cu;
    jctx.f45c = J_F45C;
    jctx.f45e = J_F45E;
    jctx.f460 = J_F460;
    jctx.desc0 = J_DESC0;
    jctx.desc1 = J_DESC1;
    jctx.snd_dis = J_SNDDIS;
    jctx.snd_latch = J_SNDLAT;
    jctx.bios_ctl = J_HICTL;
    jctx.bios_rec = J_HIREC;
    jctx.pend = &mpend;
    jctx.blit = &qblit;
    jctx.vstage = &jvmode;
    jctx.reg = &rctx;
    jctx.dreg = &mdreg;
    jctx.ctr = &kctx;
    jctx.arms = &jarms;
    jctx.desc = &desc;
    jctx.boot = &jboot;
    jctx.tick = &tick;
    jctx.counter = &counter;
}

/* $10FCE is a straight line of eleven calls with two heartbeat
 * bumps among them, so what the host can assert is exactly what the
 * routine owns: the ORDER of the seven callees that are not ported
 * yet, and that the bumps land in the right places among them.
 *
 * The four ported callees are staged inert - a zeroed image makes
 * sis_158cc's two slots status-0, which slots.h says the dispatcher
 * skips - because their own behaviour belongs to their own tests.
 * diff_10fce.rhai covers the same order on the board including
 * those four, by breaking at each callee rather than running it. */
/* The round reset: the two cases diff_1a236.rhai runs on the
 * board. The four callees run for real here, so each gets a
 * region of its own well clear of the cells under test. */
#define A_TEXT 0x6000u
#define A_PLAY 0x8000u
#define A_PLAYW 0xB000u
#define A_CTAB 0xD000u
#define A_CBASE 0xD100u
/* TWO REAL HEADERS, because $16F6C FOLLOWS the pointer this routine
 * publishes. The two directory entries used to be $11223344 and
 * $55667788 - values chosen to be distinguishable, which was enough
 * while the painter was handed a separate header cell. It reads
 * sis_lvlrec now, so entry 0 has to be an address inside the image;
 * the second entry stays different so "picks entry 0" still means
 * something. */
#define A_LVLHDR 0xE000u
#define A_LVLHDR2 0xE100u

static void t_1a236(void)
{
    static const uint8_t ta[4] = { 0, 0, 0, 0 };
    static const uint8_t tb[4] = { 0, 0, 0, 0 };
    /* Its own buffer rather than a slice of the image: $16F6C
     * takes words, and casting the byte image through void is
     * what the linter objects to. */
    static uint16_t a_play[SIS_PLAY_WORDS];
    struct sis_1a236 a;
    struct sis_tilemem tm;
    struct sis_tablecopy cp;

    memset(mem, 0, MEM_BYTES);
    memset(&tm, 0, sizeof tm);
    sis_host_image = mem;
    tm.tA = ta;
    tm.tB = tb;
    /* No paint request: sis_16f6c reads sis_lvlrec, the level word and
     * its two immediates itself. */
    memset(&cp, 0, sizeof cp);
    sis_host_image = mem;
    cp.tab_addr = A_CTAB;
    cp.base_addr = A_CBASE;
    /* No `.tail`: its callee reads both addresses from the map now, so
     * there is no sub-context to hand a mem pointer to. */

    memset(&a, 0, sizeof a);
    a.textbase = A_TEXT;
    a.play = A_PLAY;
    a.playw = a_play;
    a.tiles = &tm;
    a.copy = &cp;

    put32(SIS_LEVEL_DIR_ADDR, A_LVLHDR);
    put32(SIS_LEVEL_DIR_ADDR + 4u, A_LVLHDR2);
    put16(SIS_LEVEL_ADDR, 0x5A5A);
    put16(SIS_ACCESS_IDX_ARG_ADDR, 0x5A5A);
    put16(SIS_ACCESS_FIXED_ARG_ADDR, 0x5A5A);
    put32(SIS_LVLREC_ADDR, 0x5A5A5A5Au);
    sis_1a236(&a);
    check(get16(SIS_LEVEL_ADDR) == 0, "1a236 the level word clears");
    check(get16(SIS_ACCESS_IDX_ARG_ADDR) == 0, "1a236 the idx access argument clears");
    check(get16(SIS_ACCESS_FIXED_ARG_ADDR) == 1, "1a236 the fixed access argument takes 1");
    check(get32(SIS_LVLREC_ADDR) == A_LVLHDR, "1a236 sis_lvlrec takes directory entry 0");

    /* A nonzero level word still picks entry 0: the clear comes
     * before the read the index is scaled from. */
    put16(SIS_LEVEL_ADDR, 3);
    put32(SIS_LVLREC_ADDR, 0x5A5A5A5Au);
    sis_1a236(&a);
    check(get32(SIS_LVLREC_ADDR) == A_LVLHDR,
          "1a236 a nonzero level word still picks entry 0");
}

/* The table hand-off: the four cases diff_11ad8.rhai runs on
 * the board. $428E is not ported, so the calls are witnessed
 * rather than performed and the fixture reads the witness. */
static void t_11ad8(void)
{
    struct sis_428e_calls st;
    unsigned int k;

    /* j0: from 0, all ten entries in order. */
    memset(&st, 0, sizeof st);
    sis_11ad8(0x1EEA0u, 0, &st);
    check(st.n == 10u, "11ad8 from 0 hands over ten");
    for (k = 0; k < 10u; k++) {
        check(st.idx[k] == k, "11ad8 the index counts up");
        check(st.ptr[k] == 0x1EEA0u + k * 8u, "11ad8 the pointer strides 8");
    }

    /* j1: from 7, only the last three. */
    memset(&st, 0, sizeof st);
    sis_11ad8(0x1EEA0u, 7, &st);
    check(st.n == 3u, "11ad8 from 7 hands over three");
    check(st.idx[0] == 7u, "11ad8 starting at the argument");
    check(st.ptr[0] == 0x1EEA0u + 7u * 8u, "11ad8 and its own entry");

    /* j2: from 9, the single-entry case. */
    memset(&st, 0, sizeof st);
    sis_11ad8(0x1EEA0u, 9, &st);
    check(st.n == 1u, "11ad8 from 9 hands over one");

    /* j3: from 10 it hands over nothing, the test coming before
     * the body. */
    memset(&st, 0, sizeof st);
    sis_11ad8(0x1EEA0u, 10, &st);
    check(st.n == 0u, "11ad8 from 10 hands over nothing");
}

static void t_10fce(void)
{
    static struct sis_10fce fce;
    static struct sis_158cc marb;
    static struct sis_19baa pub;
    static struct sis_12fd0 helper;
    /* A zeroed context is NOT inert where a routine reads through
     * its own pointers: sis_12fd0 loads through helper.mem, which
     * is a null load under UBSan until it is set. */
    static struct sis_13068 drive;
    static struct bios_blit blit;
    /* The foe walk is called rather than pended now. Its own
     * context may stay bare: a zeroed image leaves all four
     * stride-$60 slots dead at +0x18, so every tick returns
     * before it reads anything else. `step` cannot be null
     * though, since sis_foetick loads mem through it first. */
    static struct sis_foestep fstep;
    static struct sis_foetick ftick;

    memset(mem, 0, MEM_BYTES);
    memset(&fstep, 0, sizeof fstep);
    memset(&ftick, 0, sizeof ftick);
    sis_host_image = mem;
    ftick.step = &fstep;
    memset(&mpend, 0, sizeof mpend);
    memset(&marb, 0, sizeof marb);
    memset(&pub, 0, sizeof pub);
    memset(&helper, 0, sizeof helper);

    memset(&drive, 0, sizeof drive);
    memset(&blit, 0, sizeof blit);
    helper.drive = &drive;
    /* marb's four leaf contexts stay null on purpose: a zeroed
     * image makes both slots status-0, which slots.h says the
     * dispatcher skips before it reads any of them. */

    fce.heart = R_F3F0;
    fce.pend = &mpend;
    /* .mem IS NOT OPTIONAL ANY MORE. The dispatcher takes the slot
     * first now, so the base rides in the context and is read
     * before the status byte that lets it skip. */
    sis_host_image = mem;
    fce.marb = &marb;
    fce.pub = &pub;
    fce.helper = &helper;
    /* $28624 reads its addresses in place now, so the frame hands
     * it the blit witness rather than a context. */
    fce.score = &blit;
    fce.foes = M_FOES;
    fce.foe = &ftick;

    mem[R_F3F0] = 0x10;
    sis_10fce(&fce);

    /* FOUR, and the count is the assertion. The list keeps shrinking
     * as contexts empty out, which is the shape of this whole effort:
     * seven when call 5 became sis_foeall, six until $189E2 stopped
     * being declinable, five until $1912C did the same. A routine with
     * no context has no state in which it can be declined, so its call
     * is simply made - and $1912C's last field was a struct sis_foe *
     * for sis_facing, which needs none now. */
    check(mpend.n == 3u, "10fce records three unported callees");
    check(mpend.entry[0] == SIS_PEND_13EE6, "10fce call 1 is 13EE6");
    check(mpend.entry[1] == SIS_PEND_251DE, "10fce call 2 is 251DE");
    check(mpend.entry[2] == SIS_PEND_1844A, "10fce call 9 is 1844A");
    /* Two bumps, not one and not three: the deadman reads this cell
     * and a dropped bump is a reboot twenty-one frames later. */
    check(mem[R_F3F0] == 0x12, "10fce bumps the heartbeat twice");

    /* A second call keeps bumping, so the cadence is per call and
     * not a one-shot. */
    mpend.n = 0;
    sis_10fce(&fce);
    check(mem[R_F3F0] == 0x14, "10fce bumps twice again on the next call");

    /* And with the text walk and the acid walk wired, those two
     * stop being recorded and the list shrinks to four - the same
     * thing check-ourboot sees as a smaller pending count.
     *
     * Both leaf contexts need their mem set even though a zeroed
     * image makes them no-ops: the text walk loads through its own
     * pointer before it reads the gate, and the acid mover does
     * the same. The walks themselves do nothing here - a zeroed
     * count word ends the text walk at once, and seven records
     * dead at +0x18 end every acid tick early. */
    {
        /* `recs` AND `acid` ARE BOTH GONE, and for one reason twice
         * over: struct sis_1912c held a struct sis_foe * and struct
         * sis_1725a held a struct sis_acidmove, and both of those
         * emptied out when their callees stopped taking tables. A
         * routine with no context is neither wired nor declined -
         * sis_10fce calls these the way it calls sis_palclear. */
        static struct sis_1844a wave;

        /* No `text`: sis_189e2 takes nothing and is no longer
         * declinable, so there is no context to stage. The zeroed
         * count word still ends its walk at once. */
        /* No `fce.acids`: sis_acidall reaches the array absolutely
         * now. The seven records there are zero in a fresh image, so
         * every tick returns on the status byte, which is the same
         * nothing this staged at M_ACIDS. */

        mpend.n = 0;
        sis_10fce(&fce);
        check(mpend.n == 3u, "10fce wiring two callees leaves three records");
        check(mpend.entry[0] == SIS_PEND_13EE6 &&
                  mpend.entry[1] == SIS_PEND_251DE &&
                  mpend.entry[2] == SIS_PEND_1844A,
              "10fce and the three left are the ones still unwired");
        check(mem[R_F3F0] == 0x16, "10fce still bumps twice");

        /* And two more. Both of these are gated on the same word
         * the text walk reads, wanting 4 and 3 where that one
         * wants zero, so a zeroed fixture runs none of the three
         * bodies - which is the point here: what is under test is
         * which calls are MADE, not what they do. */
        memset(&wave, 0, sizeof wave);
        /* sis_1912c reaches the level word, the player array, its
         * count and the record base absolutely, and its last field -
         * the `foe` pointer - went when sis_facing stopped needing a
         * context. So there is nothing to stage and no `.recs`. */
        sis_host_image = mem;
        fce.wave = &wave;

        mpend.n = 0;
        sis_10fce(&fce);
        check(mpend.n == 2u, "10fce wiring four leaves only two records");
        check(mpend.entry[0] == SIS_PEND_13EE6 &&
                  mpend.entry[1] == SIS_PEND_251DE,
              "10fce and those two are 13EE6 and 251DE");

        /* The board's reachable flag word is 1, not 0: cold boot
         * writes $400394 = 1 and nothing reachable rewrites it.
         * Stage that value on the test pub's flag cell and prove
         * the worker still declines nothing and records nothing -
         * the early return the board relies on, on the live value
         * rather than the zeroed fixture. */
        put16(0, 1);
        mpend.n = 0;
        sis_10fce(&fce);
        check(mpend.n == 2u, "10fce with flag 1 still leaves two records");
        check(mpend.entry[0] == SIS_PEND_13EE6 &&
                  mpend.entry[1] == SIS_PEND_251DE,
              "10fce flag 1 records only 13EE6 and 251DE");
        put16(0, 0);
    }
}

static void t_1464a(void)
{
    unsigned int before;

    /* A negative $40000E skips the state-0 block, so the master
     * word keeps its sentinel and $4003A2 keeps the $FF stamped
     * early - the clear that would undo it is inside the block. */
    base_1464a(0xFF, 0, 0);
    before = sis_irq_unmask_count;
    sis_1464a(&jctx);
    check(get16(J_MASTER) == 0x5A5Au,
          "1464a a negative 40000E leaves the master word");
    check(mem[J_F39E + 4u] == 0xFF,
          "1464a and leaves 4003A2 stamped");
    check(sis_irq_unmask_count == before + 1u, "1464a unmasks once");
    /* The prologue, which every path runs. */
    check(get16(J_W0) == 0 && get16(J_W2) == 0,
          "1464a clears the two scroll words");
    check(get16(J_F396) == 1, "1464a sets 400396 to 1");
    check(mem[J_F3A8] == 0xFF && mem[J_F3AA] == 0xFF,
          "1464a stamps 4003A8 and 4003AA");
    check(mem[J_F460] == 0xFF, "1464a stamps 400460");
    check(get32(J_F408) == 0x0040040Cu, "1464a points 400408 at 40040C");
    check(mem[J_F39C] == 0 && mem[J_F45E] == 0 && mem[J_F3E2] == 0 &&
              mem[J_F3E6] == 0 && mem[J_F3EE] == 0 &&
              mem[J_F3B2] == 0 && mem[J_F3B4] == 0,
          "1464a clears its seven singleton bytes");
    check(get16(J_F45C) == 0, "1464a clears 40045C");
    check(mem[J_F3F0] == 0x13, "1464a bumps the frame byte three times");
    check(mem[J_SNDLAT] == 0x61, "1464a ends on sound 61");
    /* The slot pass, both record sets. */
    check(mem[J_SLOTS + 0x18u] == 0 && mem[J_SLOTS + 0x6Eu] == 0xFF &&
              mem[J_SLOTS + 0x70u] == 0xFF &&
              mem[J_SLOTS + 0x71u] == 0xFF,
          "1464a resets slot 0's status and stamps");
    check(mem[J_SLOTS + 0xC0u] == 0x41 && mem[J_SLOTS + 0xC1u] == 0x41 &&
              mem[J_SLOTS + 0xC2u] == 0x41,
          "1464a fills slot 0's three bytes");
    check(mem[J_SLOTS + 0xE2u + 0x18u] == 0 &&
              mem[J_SLOTS + 0xE2u + 0xC0u] == 0x41,
          "1464a resets slot 1 as well");
    check(mem[J_SLOTS + 2u * 0xE2u + 0x18u] == 0x5A,
          "1464a there is no third slot");
    check(mem[J_MARB + 0x18u] == 0 && mem[J_MARB + 0x7Cu + 0x18u] == 0,
          "1464a clears both marble statuses");
    check(mem[J_MARB + 2u * 0x7Cu + 0x18u] == 0x5A,
          "1464a there is no third marble record");
    /* An empty first high-score record ends the check there. */
    check(mpend.n == 1 && mpend.entry[0] == SIS_PEND_11AD8,
          "1464a an empty first record records one 11AD8");

    /* $40000E of zero takes the full path. The first drain needs
     * the flag hook to let it out. */
    flag_off = J_F3AC;
    base_1464a(0, 0, 0);
    sis_1464a(&jctx);
    flag_off = 0;
    check(get16(J_MASTER) == 0, "1464a a zero 40000E clears the master word");
    check(mem[J_F39E + 4u] == 0,
          "1464a the state-0 block clears 4003A2 again");
    check(get16(J_F39E) == 0x1E, "1464a arms 40039E at 1E");
    /* The registration is asserted through the staged blit rather
     * than the slot table, because the deregistration later in the
     * same arm clears the very slot the registration filled. */
    check(qblit.n == 1 && qblit.desc == J_DESC0,
          "1464a registers the first descriptor on the full path");

    /* A positive $40000E clears the master word but skips both the
     * registration and the deregistration. */
    flag_off = J_F3AC;
    base_1464a(1, 0, 0);
    sis_1464a(&jctx);
    flag_off = 0;
    check(get16(J_MASTER) == 0,
          "1464a a positive 40000E still clears the master word");
    check(qblit.n == 0, "1464a and registers nothing");

    /* The second drain. An ODD count terminates: the handler
     * stand-in lands the cell on zero before the loop's own
     * decrement can, which is the only exit. An even one would
     * reach $100E0 and be re-armed - the hazard the header
     * describes - so this uses 3. */
    flag_off = J_F3AC;
    drain_off = J_F3B8;
    base_1464a(0xFF, 3, 0);
    sis_1464a(&jctx);
    drain_off = 0;
    flag_off = 0;
    check(get16(J_F3B8) == 0, "1464a the drain ran down to zero");
    check(qblit.n == 1 && qblit.desc == J_DESC1,
          "1464a the drain registers the second descriptor");

    /* The two counter answers. base_counter leaves the block so
     * that counter $B reads $1A and $C reads $1C1D. */
    base_1464a(0xFF, 0, 0);
    sis_1464a(&jctx);
    check(get16(J_F3DE) == (0x1A & 3),
          "1464a a credit under E0 keeps its low two bits");
    check(get16(J_F3EA) == 0, "1464a and leaves 4003EA cleared");
    check(get16(J_F3DC) == 0x1C1D, "1464a stores the option word whole");

    /* Force counter $B to $E0 or over. */
    base_1464a(0xFF, 0, 0);
    mem[K_BLK + 0x0Au] = 0xE5;
    sis_1464a(&jctx);
    check(get16(J_F3EA) == 0xFFFFu, "1464a an E5 credit forces 4003EA to -1");
    check(get16(J_F3DE) == 0xFFFFu, "1464a and 4003DE with it");

    /* Force counter $C's bit 15, which strips it and makes the two
     * staged calls. */
    base_1464a(0xFF, 0, 0);
    mem[K_BLK + 0x0Cu] = 0x81;
    mem[K_BLK + 0x0Du] = 0x23;
    sis_1464a(&jctx);
    check(get16(J_F3DC) == 0x0123, "1464a bit 15 is stripped from 4003DC");
    check(mpend.n == 3 && mpend.entry[0] == SIS_PEND_4420 &&
              mpend.entry[1] == SIS_PEND_428E,
          "1464a bit 15 records the counter write and the insert");

    /* An OCCUPIED first record leads to the second check instead.
     * Entry 4's score bytes are zero, so that one records. */
    base_1464a(0xFF, 0, 1);
    sis_1464a(&jctx);
    check(mpend.n == 1 && mpend.entry[0] == SIS_PEND_11AD8,
          "1464a an occupied first record checks the second");
}

/* The scroll driver. The accumulator's inversion on state 4,
 * the step ramp, the dead band, the slot gates and both early
 * returns, with the same numbers the board script uses: step
 * bytes 1, 2 and 4 and thresholds 72, 168, 16 and 48. */
#define SD_STEP 0x0A00u
#define SD_DIR 0x0A02u
#define SD_PEND 0x0A04u
#define SD_SCROLL 0x0A06u
#define SD_TOTAL 0x0A08u
/* The low half of the long, exactly as the board has it. */
#define SD_H97E 0x0A0Au
#define SD_GATE 0x0A0Cu
#define SD_ARMED 0x0A10u
#define SD_ROWREQ 0x0A11u
#define SD_STATE 0x0A12u
#define SD_NPLAY 0x0A14u
#define SD_PIB 0x0A16u
#define SD_TAB 0x0A20u
#define SD_SLOTS 0x6000u
#define SD_REC 0x0A40u

static struct sis_13ee6_calls sdcalls;
static struct sis_13ee6 sdctx;

static void sd_stage(uint8_t st0, uint16_t w0, uint8_t md0, uint8_t st1,
                     uint16_t w1, uint8_t md1, uint16_t nplay,
                     uint16_t state, uint32_t gate, uint8_t armed)
{
    memset(mem + SD_SLOTS, 0, (size_t)2u * 0xE2u);
    mem[SD_SLOTS + 0x18u] = st0;
    mem[SD_SLOTS + 0x1Au] = md0;
    put16(SD_SLOTS + 0x20u, w0);
    mem[SD_SLOTS + 0xE2u + 0x18u] = st1;
    mem[SD_SLOTS + 0xE2u + 0x1Au] = md1;
    put16(SD_SLOTS + 0xE2u + 0x20u, w1);
    put16(SD_NPLAY, nplay);
    put16(SD_STATE, state);
    put32(SD_GATE, gate);
    mem[SD_ARMED] = armed;
    mem[SD_ROWREQ] = 0;
    put32(SD_PIB, SD_REC);
    put16(SD_REC + 0x10u, 0);
    put16(SD_REC + 0x12u, 0x1000);
    put16(SD_SCROLL, 0x100);
    /* One cell: the long and the word below it. */
    put32(SD_TOTAL, 0x80);
    mem[SD_STEP] = 0;
    mem[SD_DIR] = 0;
    put16(SD_PEND, 0);
    memset(&sdcalls, 0, sizeof sdcalls);
}

static void t_13ee6(void)
{
    memset(&sdctx, 0, sizeof sdctx);
    sdctx.step = SD_STEP;
    sdctx.dir = SD_DIR;
    sdctx.pendw = SD_PEND;
    sdctx.scroll = SD_SCROLL;
    sdctx.total = SD_TOTAL;
    sdctx.h97e = SD_H97E;
    sdctx.gate = SD_GATE;
    sdctx.armed = SD_ARMED;
    sdctx.rowreq = SD_ROWREQ;
    sdctx.state = SD_STATE;
    sdctx.nplay = SD_NPLAY;
    sdctx.slots = SD_SLOTS;
    sdctx.pib = SD_PIB;
    sdctx.tab = SD_TAB;
    sdctx.trans = NULL;
    sdctx.tiles = NULL;
    sdctx.calls = &sdcalls;

    /* The ROM table, in its own order: three step bytes then
     * four thresholds. */
    mem[SD_TAB] = 1;
    mem[SD_TAB + 2u] = 2;
    mem[SD_TAB + 4u] = 4;
    put16(SD_TAB + 6u, 72);
    put16(SD_TAB + 8u, 168);
    put16(SD_TAB + 0xAu, 16);
    put16(SD_TAB + 0xCu, 48);

    /* A gated frame returns at once when nothing is armed, and
     * runs anyway when something is. Two tests, not one. */
    sd_stage(1, 100, 0, 1, 50, 0, 2, 0, 1, 0);
    sis_13ee6(&sdctx);
    check(get16(SD_SCROLL) == 0x100 && mem[SD_ARMED] == 0,
          "13ee6 a gated frame leaves the camera");
    sd_stage(1, 100, 0, 1, 50, 0, 2, 0, 1, 1);
    sis_13ee6(&sdctx);
    check(get16(SD_SCROLL) != 0x100,
          "13ee6 and an armed one scrolls anyway");

    /* State 0 keeps the smallest word, state 4 the largest, and
     * the two scroll opposite ways off the same slots. */
    sd_stage(1, 100, 0, 1, 50, 0, 2, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_STEP] == 2 && get16(SD_SCROLL) == 0x102,
          "13ee6 state 0 keeps the smaller word and climbs");
    check(mem[SD_DIR] == 1 && mem[SD_ARMED] == 1,
          "13ee6 arming and setting the direction");

    sd_stage(1, 200, 0, 1, 50, 0, 2, 4, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_STEP] == 2 && get16(SD_SCROLL) == 0xFE,
          "13ee6 state 4 keeps the larger word and falls");
    check(mem[SD_DIR] == 0xFF, "13ee6 with the direction at -1");

    /* The ends of the ramp. */
    sd_stage(1, 10, 0, 0, 0, 0, 1, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_STEP] == 4 && get16(SD_SCROLL) == 0x104,
          "13ee6 a distance under 72-48 steps by 4");
    sd_stage(1, 220, 0, 0, 0, 0, 1, 4, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_STEP] == 4 && get16(SD_SCROLL) == 0xFC,
          "13ee6 and past 48+168 steps by 4 the other way");

    /* THE DEAD BAND. An unarmed accumulator inside 72 to 168
     * picks no step and the camera holds - and that is not the
     * early return, because the scan did run. */
    sd_stage(1, 100, 0, 0, 0, 0, 1, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_STEP] == 0 && get16(SD_SCROLL) == 0x100,
          "13ee6 inside the band nothing moves");

    /* The three slot gates, read off the direction: slot 0 at
     * 10 climbs, slot 1 at 220 falls, so a skipped slot 0 shows
     * as a fall. */
    sd_stage(0, 10, 0, 1, 220, 0, 2, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_DIR] == 0xFF, "13ee6 a dead slot is skipped");
    sd_stage(1, 10, 0, 1, 220, 0, 2, 0, 0, 0);
    mem[SD_SLOTS + 0x36u] = 2;
    put32(SD_SLOTS + 8u, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_DIR] == 0xFF, "13ee6 a spent +0x36 of 2 is skipped");
    sd_stage(1, 10, 2, 1, 220, 0, 2, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_DIR] == 0xFF, "13ee6 and mode 2 is not listed");
    sd_stage(1, 10, 0, 1, 220, 0, 2, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(mem[SD_DIR] == 1, "13ee6 while an ungated slot 0 is kept");

    /* No live slot leaves the seed, and an unarmed frame then
     * returns without touching anything. */
    sd_stage(0, 0, 0, 0, 0, 0, 2, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(get16(SD_SCROLL) == 0x100 && mem[SD_ARMED] == 0,
          "13ee6 an unmoved scan leaves the camera");

    /* The transition is declined rather than called, since this
     * fixture carries no context for it. */
    sd_stage(1, 10, 0, 0, 0, 0, 1, 0, 0, 0);
    sis_13ee6(&sdctx);
    check(sdcalls.trans == 1, "13ee6 the transition is declined once");
}

/* The bonus tally. The two clamps, the attribute swap, the
 * heartbeat bumps and the drain are all here; the scatter and
 * the formatter run for real, since both are ported and neither
 * needs more than an address. */
#define BT_SLOTS 0x1200u
#define BT_NPLAY 0x0970u
#define BT_HEART 0x0972u
#define BT_ROUNDS 0x0973u
#define BT_STRTAB 0x0974u
#define BT_ACC 0x097Cu
/* The text descriptor, its string buffer and the layer $28C7E
 * blanks all sit well clear of the slots: that blank is nearly
 * two kilobytes wide, and a layer placed under the slot block
 * wipes the very bytes this is reading. */
#define BT_TEXT 0x4000u
#define BT_STRBUF 0x4800u
#define BT_LAYER 0x5000u

static struct bios_blit btblit;
static struct sis_textblit bttext;
static struct sis_18cd2 btscat;
static struct sis_18a88 btctx;
static volatile uint8_t bttick;
static volatile uint8_t btcount;
static volatile uint8_t btmaster[2];

static void *btfeed(void *arg)
{
    struct timespec ts = {0, 50000};

    (void)arg;
    while (!stop_feeder) {
        nanosleep(&ts, 0);
        bttick = 1;
    }
    return 0;
}

static void bt_stage(uint8_t st, uint16_t score, uint16_t plays, uint8_t flip,
                     uint16_t nplay)
{
    memset(mem + BT_SLOTS, 0, (size_t)2u * 0xE2u);
    mem[BT_SLOTS + 0x18u] = st;
    mem[BT_SLOTS + 0x19u] = flip;
    put16(BT_SLOTS + 0x6Au, score);
    put16(BT_SLOTS + 0xD2u, plays);
    put16(BT_NPLAY, nplay);
    mem[BT_HEART] = 0;
    mem[BT_ROUNDS] = 0;
    memset(&btblit, 0, sizeof btblit);
}

static void t_18a88(void)
{
    pthread_t th;

    memset(&bttext, 0, sizeof bttext);
    bttext.desc = BT_TEXT;
    bttext.stage = &btblit;
    memset(&btscat, 0, sizeof btscat);
    memset(&btctx, 0, sizeof btctx);
    btctx.slots = BT_SLOTS;
    btctx.nplay = BT_NPLAY;
    btctx.heart = BT_HEART;
    btctx.rounds = BT_ROUNDS;
    btctx.strtab = BT_STRTAB;
    btctx.desc_a = 0x22B0Au;
    btctx.desc_b = 0x22AAAu;
    btctx.desc_c = 0x22AF2u;
    btctx.desc_d = 0x22AFEu;
    btctx.textbase = BT_LAYER;
    btctx.accflag = BT_ACC;
    /* The formatter writes through the descriptor's own +2 string
     * pointer, so it needs somewhere to write. */
    put32(BT_TEXT + 2u, BT_STRBUF);
    btctx.scatter = &btscat;
    btctx.text = &bttext;
    btctx.blit = &btblit;
    btctx.tick = &bttick;
    btctx.counter = &btcount;
    btctx.master = btmaster;

    stop_feeder = 0;
    if (pthread_create(&th, 0, btfeed, 0) != 0) {
        printf("FAIL bonus-tally thread spawn\n");
        failures++;
        return;
    }

    /* An unfinished player tallies nothing, but the heartbeat is
     * still bumped once before the walk. */
    bt_stage(0, 0, 0, 0, 1);
    sis_18a88(&btctx);
    check(mem[BT_HEART] == 1 && mem[BT_ROUNDS] == 0,
          "18a88 an unfinished player tallies nothing");

    /* A finished player with twenty plays and no score: the two
     * thousands cancel, the bonus is zero, nothing drains, and
     * the heartbeat is bumped four times in all. */
    bt_stage(3, 0, 20, 0, 1);
    sis_18a88(&btctx);
    check(mem[BT_ROUNDS] == 1, "18a88 a finished player bumps the counter");
    check(mem[BT_HEART] == 4, "18a88 four heartbeats in all");
    check(get32(BT_SLOTS + 0xBCu) == 0,
          "18a88 a bonus of zero credits nothing");

    /* Nineteen plays leave $3E8, which drains in four steps of
     * 250 - and the total lands exactly on it. */
    bt_stage(3, 0, 19, 0, 1);
    sis_18a88(&btctx);
    check(get32(BT_SLOTS + 0xBCu) == 1000u,
          "18a88 a bonus of $3E8 credits 1000 in four steps");

    /* The clamps. A score of $64 counts as $63 and a play count
     * of $15 as $14, so both bonuses match their clamped twins. */
    bt_stage(3, 0x64, 20, 0, 1);
    sis_18a88(&btctx);
    {
        uint32_t clamped = get32(BT_SLOTS + 0xBCu);

        bt_stage(3, 0x63, 20, 0, 1);
        sis_18a88(&btctx);
        check(get32(BT_SLOTS + 0xBCu) == clamped,
              "18a88 a score of $64 credits the same as $63");
    }
    bt_stage(3, 0, 0x15, 0, 1);
    sis_18a88(&btctx);
    {
        uint32_t clamped = get32(BT_SLOTS + 0xBCu);

        bt_stage(3, 0, 0x14, 0, 1);
        sis_18a88(&btctx);
        check(get32(BT_SLOTS + 0xBCu) == clamped,
              "18a88 and a count of $15 the same as $14");
    }

    /* The attribute swap: with +0x19 clear the glyph blit takes
     * $1000, and with it set the same blit takes $1400. The
     * record keeps the last blit, which is always desc_d with the
     * first attribute. */
    bt_stage(3, 0, 20, 0, 1);
    sis_18a88(&btctx);
    check(btblit.desc == 0x22AFEu && btblit.arg == 0x1000u,
          "18a88 a clear +0x19 makes the first attribute $1000");
    bt_stage(3, 0, 20, 1, 1);
    sis_18a88(&btctx);
    check(btblit.desc == 0x22AFEu && btblit.arg == 0x1400u,
          "18a88 and a set one makes it $1400");

    stop_feeder = 1;
    pthread_join(th, 0);
    stop_feeder = 0;
}

/* The final score display. The two color passes, the clamp, the
 * per-player constants and the score carried between the walks
 * are all here; the terrain rebuild is recorded rather than run,
 * since staging it is a fixture of its own. */
#define FS_CRAM 0x1000u
#define FS_SLOTS 0x1100u
#define FS_NPLAY 0x0940u
#define FS_LEVEL 0x0942u
#define FS_COLTAB 0x0944u
#define FS_SNDTAB 0x0948u
#define FS_DIS 0x0950u
#define FS_LATCH 0x0952u
#define FS_ACCFLAG 0x0954u
#define FS_TDESC 0x0960u

static struct bios_blit fsblit;
static struct sis_textblit fstext;
static struct sis_pending fspend;
static struct sis_118d2 fsctx;
static volatile uint8_t fstick;
static volatile uint8_t fscount;
static volatile uint8_t fsmaster[2];

static void *fsfeed(void *arg)
{
    struct timespec ts = {0, 50000};

    (void)arg;
    while (!stop_feeder) {
        nanosleep(&ts, 0);
        fstick = 1;
    }
    return 0;
}

static void fs_stage(uint8_t st0, uint16_t sc0, uint8_t st1, uint16_t sc1,
                     uint16_t nplay, uint16_t level)
{
    memset(mem + FS_SLOTS, 0, (size_t)2u * 0xE2u);
    mem[FS_SLOTS + 0x18u] = st0;
    mem[FS_SLOTS + 0xE2u + 0x18u] = st1;
    put16(FS_SLOTS + 0x6Au, sc0);
    put16(FS_SLOTS + 0xE2u + 0x6Au, sc1);
    put16(FS_NPLAY, nplay);
    put16(FS_LEVEL, level);
    put16(FS_DIS, 0);
    mem[FS_LATCH] = 0;
    memset(&fsblit, 0, sizeof fsblit);
    fspend.n = 0;
    memset(mem + FS_CRAM, 0x5A, 0x40u);
}

static void t_118d2(void)
{
    pthread_t th;

    memset(&fstext, 0, sizeof fstext);
    fstext.desc = FS_TDESC;
    fstext.stage = &fsblit;
    memset(&fsctx, 0, sizeof fsctx);
    fsctx.cram = FS_CRAM;
    fsctx.slots = FS_SLOTS;
    fsctx.nplay = FS_NPLAY;
    fsctx.level = FS_LEVEL;
    fsctx.coltab = FS_COLTAB;
    fsctx.sndtab = FS_SNDTAB;
    fsctx.desc0 = 0x22B82u;
    fsctx.desc1 = 0x22B9Au;
    fsctx.snd_dis = FS_DIS;
    fsctx.snd_latch = FS_LATCH;
    fsctx.accflag = FS_ACCFLAG;
    fsctx.blit = &fsblit;
    fsctx.text = &fstext;
    fsctx.pend = &fspend;
    fsctx.tick = &fstick;
    fsctx.counter = &fscount;
    fsctx.master = fsmaster;

    mem[FS_COLTAB] = 0x14;
    mem[FS_COLTAB + 1u] = 0x28;
    put32(FS_SNDTAB, 0x11);
    put32(FS_SNDTAB + 4u, 0x22);

    stop_feeder = 0;
    if (pthread_create(&th, 0, fsfeed, 0) != 0) {
        printf("FAIL score-display thread spawn\n");
        failures++;
        return;
    }

    /* Nobody finished: both walks do nothing, and what is left is
     * the second color pass on top of the first. */
    fs_stage(0, 0, 0, 0, 2, 1);
    sis_118d2(&fsctx);
    check(get16(FS_CRAM + 0x00) == 0xAFFFu &&
              get16(FS_CRAM + 0x08) == 0xAFFFu &&
              get16(FS_CRAM + 0x3A) == 0xAFFFu &&
              get16(FS_CRAM + 0x10) == 0xAFFFu &&
              get16(FS_CRAM + 0x18) == 0xAFFFu,
          "118d2 the second pass sets the five the first cleared");
    check(get16(FS_CRAM + 0x06) == 0xF00Fu &&
              get16(FS_CRAM + 0x0E) == 0xAF00u,
          "118d2 and its own two");
    check(get16(FS_CRAM + 0x12) == 0 && get16(FS_CRAM + 0x1A) == 0,
          "118d2 and clears the two the first set");
    check(get16(FS_CRAM + 0x16) == 0xF00Fu &&
              get16(FS_CRAM + 0x1E) == 0xAF00u,
          "118d2 leaving the first pass's own two standing");
    check(fsblit.n == 0, "118d2 an unfinished table blits nothing");
    check(mem[FS_LATCH] == 0x11,
          "118d2 the sound id is the level's own table long");
    check(fspend.n == 1 && fspend.entry[0] == SIS_PEND_16EC6,
          "118d2 and a level under 6 reaches the terrain rebuild");

    /* A finished player 0: the three bytes, the clamp, and the
     * per-player descriptor. The second walk stamps +0x70 back to
     * $FF after the first cleared it. */
    fs_stage(3, 0x64, 2, 0, 2, 6);
    mem[FS_SLOTS + 0xD8u] = 0x5A;
    sis_118d2(&fsctx);
    check(mem[FS_SLOTS + 0xD8u] == 0 && mem[FS_SLOTS + 0x71u] == 0xFF,
          "118d2 a finished player's bytes are stamped");
    check(mem[FS_SLOTS + 0x70u] == 0xFF,
          "118d2 and the second walk puts +0x70 back");
    /* TWO blits per finished player: the player's own descriptor
     * and then the formatter's. The record keeps only the last,
     * so the identity of the first is the board's to pin. */
    check(fsblit.n == 2 && fsblit.desc == FS_TDESC,
          "118d2 the player descriptor blits, then the formatter");
    check(fspend.n == 0, "118d2 and a level of 6 skips the rebuild");

    /* The score is carried between the walks: changing +0x6A
     * cannot be observed, so the banked value is the clamped one.
     * $63 * $64 is 9900, which lands in the slot's +0xBC long. */
    check(get32(FS_SLOTS + 0xBCu) == 0x63u * 0x64u,
          "118d2 the clamped score is what gets banked");

    /* Player 1 alone, with its own smaller score. */
    fs_stage(2, 0, 3, 5, 2, 6);
    sis_118d2(&fsctx);
    check(get32(FS_SLOTS + 0xE2u + 0xBCu) == 5u * 0x64u,
          "118d2 player 1 banks its own score");
    check(mem[FS_SLOTS + 0x71u] == 0,
          "118d2 and an unfinished player is skipped whole");

    /* A count of zero walks nothing at all, the compare being
     * against the count and not a bound. */
    fs_stage(3, 5, 3, 5, 0, 6);
    sis_118d2(&fsctx);
    check(mem[FS_SLOTS + 0x71u] == 0 && fsblit.n == 0,
          "118d2 a count of zero walks nothing");

    stop_feeder = 1;
    pthread_join(th, 0);
    stop_feeder = 0;
}

/* The main loop's body. Every sub-context is null, so each call
 * it would make is recorded instead: what is under test here is
 * the loop's own arithmetic, which is all of it that is not a
 * call. The board differential steps the same calls over. */
#define ML_HEART 0x0900u
#define ML_C16 0x0901u
#define ML_C14 0x0902u
#define ML_F39A 0x0903u
#define ML_FLAGS 0x0904u
#define ML_SND 0x0906u
#define ML_DIS 0x0908u
#define ML_LATCH 0x090Au
#define ML_COIN 0x090Cu
#define ML_FLAG 0x0910u
#define ML_COUNT 0x0911u
#define ML_TIMER 0x0912u
#define ML_OPT 0x0914u
#define ML_BUILDB 0x0916u
#define ML_ATTRACT 0x0918u
#define ML_ROUND 0x091Au
#define ML_F392 0x091Cu
#define ML_F3E4 0x091Eu
#define ML_F3F4 0x091Fu
#define ML_F3F2 0x0920u

static struct sis_pending mlpend;
static struct sis_boot mlboot;
static struct sis_117b2 mlctx;
static uint16_t mlrand;
static volatile uint8_t mltick;
static volatile uint8_t mlcounter;

/* The feeder sets the real tick byte; this loop's waits pace on
 * their own, so a helper thread is not needed: the port clears
 * the tick and spins for it, and nothing here asserts the wait
 * itself, which sis_frame_wait's own vectors already do. */
static void *mlfeed(void *arg)
{
    struct timespec ts = {0, 50000};

    (void)arg;
    while (!stop_feeder) {
        nanosleep(&ts, 0);
        mltick = 1;
    }
    return 0;
}

static void ml_stage(uint16_t snd, uint8_t flag, uint8_t count,
                     uint16_t timer, uint32_t coin)
{
    put16(ML_SND, snd);
    mem[ML_FLAG] = flag;
    mem[ML_COUNT] = count;
    put16(ML_TIMER, timer);
    put32(ML_COIN, coin);
    put16(ML_DIS, 0);
    mem[ML_LATCH] = 0;
    mlpend.n = 0;
}

static void t_117b2(void)
{
    pthread_t th;

    memset(&mlboot, 0, sizeof mlboot);
    mlboot.flag = ML_FLAG;
    mlboot.count = ML_COUNT;
    mlboot.timer = ML_TIMER;
    memset(&mlctx, 0, sizeof mlctx);
    mlctx.f3f4 = ML_F3F4;
    mlctx.f3f2 = ML_F3F2;
    mlctx.heart = ML_HEART;
    mlctx.attract = ML_ATTRACT;
    mlctx.f3e4 = ML_F3E4;
    mlctx.round = ML_ROUND;
    mlctx.f392 = ML_F392;
    mlctx.c16 = ML_C16;
    mlctx.c14 = ML_C14;
    mlctx.snd = ML_SND;
    mlctx.flags = ML_FLAGS;
    mlctx.coin = ML_COIN;
    mlctx.f39a = ML_F39A;
    mlctx.snd_dis = ML_DIS;
    mlctx.snd_latch = ML_LATCH;
    mlctx.opt = ML_OPT;
    mlctx.buildb = ML_BUILDB;
    mlctx.boot = &mlboot;
    mlctx.rand_state = &mlrand;
    mlctx.pend = &mlpend;
    mlctx.tick = &mltick;
    mlctx.counter = &mlcounter;

    stop_feeder = 0;
    if (pthread_create(&th, 0, mlfeed, 0) != 0) {
        printf("FAIL main-loop thread spawn\n");
        failures++;
        return;
    }

    /* The prologue clears its three bytes, arms both state words
     * and records the two calls it cannot make. */
    mem[ML_F3F4] = 0x5A;
    mem[ML_F3F2] = 0x5A;
    mem[ML_HEART] = 0x5A;
    mem[ML_F3E4] = 0x5A;
    put16(ML_ATTRACT, 0x5A5A);
    put16(ML_ROUND, 0x5A5A);
    put16(ML_F392, 0x5A5A);
    mlpend.n = 0;
    sis_117b2_boot(&mlctx);
    check(mem[ML_F3F4] == 0 && mem[ML_F3F2] == 0 && mem[ML_HEART] == 0,
          "117b2 the prologue clears its three bytes");
    check(get16(ML_ATTRACT) == 1 && get16(ML_ROUND) == 1,
          "117b2 and arms both state words");
    check(get16(ML_F392) == 0 && mem[ML_F3E4] == 0,
          "117b2 and clears the two beside them");
    check(mlpend.n == 2 && mlpend.entry[0] == SIS_PEND_1464A &&
              mlpend.entry[1] == SIS_PEND_11452,
          "117b2 and records the cold boot and the setup");

    /* The body bumps the heartbeat, clears the handler's two
     * counters, and leaves an already-negative sound word alone. */
    mem[ML_HEART] = 0x10;
    mem[ML_C16] = 0x5A;
    mem[ML_C14] = 0x5A;
    ml_stage(0xFFFF, 1, 0, 0, 7);
    sis_117b2_frame(&mlctx);
    check(mem[ML_HEART] == 0x11, "117b2 the body bumps the heartbeat");
    check(mem[ML_C16] == 0 && mem[ML_C14] == 0,
          "117b2 and clears the handler's two counters");
    check(get16(ML_SND) == 0xFFFF,
          "117b2 a negative sound word is left alone");
    check(mem[ML_LATCH] == 0, "117b2 and fires nothing");

    /* A word of 1 only decrements; the step onto -1 fires sound
     * $13 and sets bit 2 of the flag byte. */
    ml_stage(1, 2, 0, 0, 7);
    mem[ML_FLAGS] = 0;
    sis_117b2_frame(&mlctx);
    check(get16(ML_SND) == 0 && mem[ML_FLAGS] == 0,
          "117b2 a word of 1 just decrements");
    ml_stage(0, 2, 0, 0, 7);
    mem[ML_FLAGS] = 0;
    sis_117b2_frame(&mlctx);
    check(get16(ML_SND) == 0xFFFF && mem[ML_LATCH] == 0x13,
          "117b2 stepping onto -1 fires sound $13");
    check(mem[ML_FLAGS] == 4, "117b2 and sets bit 2 of the flag byte");

    /* The flag byte counts down, and the step onto zero is what
     * bumps the count. */
    ml_stage(0xFFFF, 2, 0, 0, 7);
    sis_117b2_frame(&mlctx);
    check(mem[ML_FLAG] == 1 && mem[ML_COUNT] == 0,
          "117b2 the flag byte counts down without bumping");
    ml_stage(0xFFFF, 1, 0, 0, 7);
    sis_117b2_frame(&mlctx);
    check(mem[ML_FLAG] == 0 && mem[ML_COUNT] == 1,
          "117b2 and the step onto zero bumps the count");

    /* With the flag already zero the coin path runs, gated on the
     * low three bits. A LATCHED request sets the flag to 4; a
     * suppressed one bumps the count instead. */
    ml_stage(0xFFFF, 0, 0, 0, 0);
    sis_117b2_frame(&mlctx);
    check(mem[ML_FLAG] == 4 && mem[ML_COUNT] == 0 && mem[ML_LATCH] == 7,
          "117b2 a latched coin request sets the flag to 4");
    ml_stage(0xFFFF, 0, 0, 0, 0);
    put16(ML_DIS, 1);
    sis_117b2_frame(&mlctx);
    check(mem[ML_FLAG] == 0 && mem[ML_COUNT] == 1,
          "117b2 a suppressed one bumps the count");
    ml_stage(0xFFFF, 0, 0, 0, 7);
    sis_117b2_frame(&mlctx);
    check(mem[ML_FLAG] == 0 && mem[ML_COUNT] == 0 && mem[ML_LATCH] == 0,
          "117b2 and a set gate bit skips the path entirely");

    /* The count is compared SIGNED against 8 with a ble, so 8
     * holds and 9 trips, clearing both bytes. */
    ml_stage(0xFFFF, 2, 8, 0, 7);
    sis_117b2_frame(&mlctx);
    check(mem[ML_COUNT] == 8 && mlpend.n == 2,
          "117b2 a count of 8 does not trip");
    ml_stage(0xFFFF, 2, 9, 0, 7);
    sis_117b2_frame(&mlctx);
    check(mem[ML_COUNT] == 0 && mem[ML_FLAG] == 0,
          "117b2 a count of 9 trips and clears both");
    check(mlpend.n == 3 && mlpend.entry[1] == SIS_PEND_100E0,
          "117b2 and records the video service");

    /* The timer calls it only on the step that lands on zero. */
    ml_stage(0xFFFF, 2, 0, 2, 7);
    sis_117b2_frame(&mlctx);
    check(get16(ML_TIMER) == 1 && mlpend.n == 2,
          "117b2 a timer of 2 steps to 1 and calls nothing");
    ml_stage(0xFFFF, 2, 0, 1, 7);
    sis_117b2_frame(&mlctx);
    check(get16(ML_TIMER) == 0 && mlpend.n == 3,
          "117b2 and the step onto zero calls the video service");

    /* And the tail sets its byte between the two waits. */
    mem[ML_F39A] = 0;
    ml_stage(0xFFFF, 2, 0, 0, 7);
    sis_117b2_frame(&mlctx);
    check(mem[ML_F39A] == 1, "117b2 the tail sets $40039A");

    stop_feeder = 1;
    pthread_join(th, 0);
    stop_feeder = 0;
}

/* The motion-object reset. The feeder holds the switch bit for a
 * few frames and then drops it, which is what carries the routine
 * through its two spins; the frame counter it waits on is bumped
 * the same way. */
#define R_SW 0x0A00u
#define R_FRAMES 0x0A04u
#define R_CELL8 0x0A10u
#define R_CELLC 0x0A14u
#define MR_W8 0x0A20u
#define MR_WC 0x0A22u
#define R_LATCH 0x0A30u
#define R_MOB 0x0B00u
#define R_MOBX 0x0B20u
#define R_MOBC 0x0B40u
#define R_MOBY 0x0B60u
#define R_SLIP 0x0B80u
#define R_TEXT 0x0C00u

static void t_1a286(void)
{
    struct sis_1a286 rs;
    struct bios_blit rblit;
    struct sis_tablecopy rcopy;
    unsigned int i;
    int ok;

    memset(&rblit, 0, sizeof rblit);
    memset(&rcopy, 0, sizeof rcopy);
    sis_host_image = mem;
    rcopy.tab_addr = 0x0D00u;
    rcopy.base_addr = 0x0E00u;

    memset(&rs, 0, sizeof rs);
    rs.sw = &mem[R_SW];
    rs.frames = &mem[R_FRAMES];
    rs.cell1d8 = R_CELL8;
    rs.cell1dc = R_CELLC;
    rs.latch = R_LATCH;
    rs.mob = R_MOB;
    rs.mobx = R_MOBX;
    rs.mobc = R_MOBC;
    rs.moby = R_MOBY;
    rs.slip = R_SLIP;
    rs.textbase = R_TEXT;
    rs.desc0 = 0x22A9Eu;
    rs.desc1 = 0x22906u;
    rs.blit = &rblit;
    rs.copy = &rcopy;

    /* The two cells are reached THROUGH the pointers, so the
     * pointers hold addresses and the words behind them carry a
     * value the routine must clear. */
    put32(R_CELL8, MR_W8);
    put32(R_CELLC, MR_WC);
    put16(MR_W8, 0x5A5A);
    put16(MR_WC, 0x5A5A);
    for (i = 0; i < 8u; i++) {
        put16(R_MOBX + i * 2u, 0x5A5A);
        put16(R_MOB + i * 2u, 0x5A5A);
        put16(R_MOBC + i * 2u, 0x5A5A);
        put16(R_MOBY + i * 2u, 0x5A5A);
    }
    for (i = 0; i < 4u; i++)
        put16(R_SLIP + i * 8u, 0x5A5A);

    mem[R_SW] = 1;
    sw_off = R_SW;
    sw_hold = 3;
    frames_off = R_FRAMES;
    sis_1a286(&rs);
    sw_off = 0;
    frames_off = 0;

    check(get16(MR_W8) == 0 && get16(MR_WC) == 0,
          "1a286 clears the two cells behind the pointers");
    check(rblit.n == 2 && rblit.desc == 0x22906u && rblit.arg == 0x2000u,
          "1a286 blits both descriptors, the second one last");

    ok = 1;
    for (i = 0; i < 8u; i++) {
        if (get16(R_MOBX + i * 2u) != (uint16_t)(0x400u + 0x200u * i) ||
            get16(R_MOB + i * 2u) != 0x1401u ||
            get16(R_MOBC + i * 2u) != (uint16_t)(0x800u * i + 1u))
            ok = 0;
    }
    check(ok, "1a286 the three clean progressions");
    ok = 1;
    for (i = 0; i < 4u; i++) {
        if (get16(R_SLIP + i * 8u) != (uint16_t)(0x1000u * i + 0x10u))
            ok = 0;
    }
    check(ok, "1a286 and the stride-8 one");

    /* 1 through 7, and then 7 AGAIN rather than 8. */
    ok = 1;
    for (i = 0; i < 7u; i++) {
        if (get16(R_MOBY + i * 2u) != (uint16_t)(i + 1u))
            ok = 0;
    }
    check(ok, "1a286 the fourth counts up to 7");
    check(get16(R_MOBY + 14u) == 7, "1a286 and its last entry repeats 7");
}

/* The three bank switchers. On the board they exist for their
 * addresses and the data goes nowhere, so the board script can
 * only pin the shape; the arithmetic is pinned here, where the
 * window is ours and the words land. */
#define L_SRC 0x200u
#define L_DST 0x300u
#define L_WIN 0x400u
/* High enough that the negative half of the index wrap is still
 * inside the image: $10000 less $8000 is $8000. */
#define L_TAB 0x10000u

static void t_banks(void)
{
    struct sis_accessword bw;

    memset(mem, 0, MEM_BYTES);
    sis_host_image = mem;
    bw.window = L_WIN;
    bw.table = L_TAB;

    /* THE REAL ADDRESSES, not relocated ones. $2FF28 and $2FF40
     * hold $87A28 and $87A48 as literals, so the fixture must meet
     * them where they are. */
    put16(SIS_SLAP_SRC, 0xBEEF);
    sis_2ff28();
    check(get16(SIS_SLAP_DST) == 0xBEEF, "2ff28 copies the one word");

    /* The argument moves the destination by TWO per step, and
     * only the destination: zero lands where $2FF28 does. */
    put16(SIS_SLAP_DST, 0);
    sis_2ff40(0);
    check(get16(SIS_SLAP_DST) == 0xBEEF, "2ff40 with zero copies in place");
    sis_2ff40(3);
    check(get16(SIS_SLAP_DST + 6) == 0xBEEF,
          "2ff40 steps the destination by two");
    check(get16(SIS_SLAP_DST + 2) == 0 && get16(SIS_SLAP_DST + 4) == 0,
          "2ff40 and writes nothing in between");

    /* A negative argument reaches backwards, the index being a
     * plain signed word. */
    sis_2ff40(-2);
    check(get16(SIS_SLAP_DST - 4) == 0xBEEF,
          "2ff40 a negative argument reaches back");

    /* $2FFB8 answers the table word 32 bytes per argument. */
    put16(L_TAB, 0x1111);
    put16(L_TAB + 32, 0x2222);
    put16(L_TAB + 64, 0x3333);
    check(sis_2ffb8(&bw, 0) == 0x1111, "2ffb8 answers the table's own word");
    check(sis_2ffb8(&bw, 1) == 0x2222, "2ffb8 steps by 32");
    check(sis_2ffb8(&bw, 2) == 0x3333, "2ffb8 and keeps stepping");

    /* THE INDEX IS A WORD. $800 arguments is $10000 bytes, which
     * truncates to zero, so the table wraps rather than running
     * off; $400 lands on -$8000, the far side of the same wrap. */
    check(sis_2ffb8(&bw, 0x800) == 0x1111,
          "2ffb8 the index wraps every $800 arguments");
    put16(L_TAB - 0x8000u, 0x4444);
    check(sis_2ffb8(&bw, 0x400) == 0x4444,
          "2ffb8 and $400 lands on the negative half");

    /* The sequencer that drives $2FF40. Bits 0, 1 and 7 only add
     * window reads and cannot be witnessed from here either, so
     * what this pins is the rest: the mask pair, the answer's
     * index, and which bits reach $2FF40. */
    {
        /* NO CONTEXT ANY MORE. The window, the alternate address and
         * the answer table are constants, so the fixture meets them
         * at $080000, $086984 and $080080 rather than relocating
         * them. The discarded reads at $080000 and $086984 still
         * cannot be witnessed from a host, which is what the
         * disassembly check in rom3.c is for. */
        put16(SIS_SLAP_TABLE, 0x1111);
        put16(SIS_SLAP_TABLE + 0x60, 0x5555);
        put16(SIS_SLAP_TABLE + 0x20, 0x6666);
        sis_irq_mask_count = 0;
        sis_irq_unmask_count = 0;
        check(sis_2bc5c(0) == 0x1111,
              "2bc5c with no flags answers the table's own word");
        check(sis_irq_mask_count == 1 && sis_irq_unmask_count == 1,
              "2bc5c masks once and unmasks once");

        /* Bits 5 and 6 are the index, used WHERE THEY SIT: $60
         * means $60 bytes along, not six words. */
        check(sis_2bc5c(0x60) == 0x5555,
              "2bc5c bits 5 and 6 index by their own value");
        check(sis_2bc5c(0x20) == 0x6666,
              "2bc5c and bit 5 alone is $20 along");

        /* Bit 4 is the only one that reaches $2FF40, and the
         * argument is bits 2 and 3 shifted down. */
        put16(SIS_SLAP_SRC, 0xBEEF);
        memset(mem + SIS_SLAP_DST, 0, 0x10u);
        (void)sis_2bc5c(0x0C);
        check(get16(SIS_SLAP_DST) == 0 && get16(SIS_SLAP_DST + 6) == 0,
              "2bc5c without bit 4 nothing is copied");
        (void)sis_2bc5c(0x1C);
        check(get16(SIS_SLAP_DST + 6) == 0xBEEF,
              "2bc5c bit 4 copies, bits 2 and 3 shifted down");
        memset(mem + SIS_SLAP_DST, 0, 0x10u);
        (void)sis_2bc5c(0x14);
        check(get16(SIS_SLAP_DST + 2) == 0xBEEF, "2bc5c bit 2 alone is 1");
    }
}

int main(void)
{
    pthread_t th;

    stop_feeder = 0;
    if (pthread_create(&th, 0, feeder, 0) != 0) {
        printf("FAIL thread spawn\n");
        return 1;
    }
    /* SPANS THE COLOUR RAM at $B00000: sis_palclear takes no base any
       more, and the paths here reach it. About 11MB, demand-paged, so
       the untouched middle costs nothing and the per-stage memsets
       still cover only MEM_BYTES. */
    mem = calloc(SIS_PALETTE_ADDR + SIS_PALETTE_LEN + 8u, 1u);
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    /* The base SIS_AT adds for a routine that takes no `mem`. On the
       board an address is a pointer and this does not exist; here it
       is the same heap image every other routine is handed, so ASan's
       redzones still cover an offset that runs off the end. */
    sis_host_image = mem;
    t_tpoke();
    t_vinit();
    t_clears();
    t_12186();
    t_textclear();
    t_desc();
    t_olist();
    t_11428();
    t_hiscore();
    t_rle();
    t_hstable();
    t_pack();
    t_tsearch();
    t_tclass();
    t_paint();
    /* Inside the feeder's lifetime: sis_delay and the state-2 and
     * clear-down waits all pace real frames. */
    t_11654();
    t_11452();
    t_1101e();
    t_11ad8();
    t_1a236();
    t_10fce();
    t_1464a();
    t_1a286();
    t_117b2();
    t_118d2();
    t_18a88();
    t_13ee6();
    stop_feeder = 1;
    pthread_join(th, 0);
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    t_build();
    t_setup();
    t_audit();
    t_register();
    t_counter();
    t_banks();
    /* The check above runs before these three, so without this one
     * a failure in any of them would still exit 0. */
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        return 1;
    }
    printf("all machine tests pass\n");
    free(mem);
    return 0;
}
