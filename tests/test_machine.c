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
#include <string.h>
#include <time.h>

#include "machine.h"

static uint8_t mem[0x6000];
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

static void *feeder(void *arg)
{
    struct timespec ts = {0, 50000};

    (void)arg;
    while (!stop_feeder) {
        nanosleep(&ts, 0);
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
    bios_tpoke(mem, M_TEXT, 0, 0x1234);
    bios_tpoke(mem, M_TEXT, 3, 0xABCD);
    check(get16(M_TEXT) == 0x1234, "tpoke index 0");
    check(get16(M_TEXT + 6u) == 0xABCD, "tpoke index 3 lands at +6");
    check(get16(M_TEXT + 2u) == 0x5A5Au, "tpoke touched nothing else");
    /* The index is signed, so a negative one reaches back. */
    bios_tpoke(mem, M_TEXT + 0x20u, -4, 0x0F0F);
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
    bios_vinit(mem, &v);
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
    bios_vinit(mem, &v);
    check(get16(M_MODE) == 0, "vinit row-major mode");

    /* Without the cartridge signature the mode is forced to zero
     * whatever the config byte says. */
    base_vinit(1, 0x4EF8);
    bios_vinit(mem, &v);
    check(get16(M_MODE) == 0, "vinit forces row-major with no signature");
}

/* ---- $12174 and $17044 ------------------------------------- */

static void t_clears(void)
{
    unsigned int i;
    int clean = 1;

    fill(M_PLAY, 0x2200, 0x5A);
    sis_12174(mem, M_PLAY);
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
    sis_17044(mem, M_SRC, M_DST);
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

/* ---- $28C7E ------------------------------------------------ */

static void t_textclear(void)
{
    unsigned int i;
    int clean = 1;

    fill(M_TEXT, 0x1000, 0x5A);
    sis_28c7e(mem, M_TEXT, 0);
    for (i = 0; i < 1920u; i++)
        if (get16(M_TEXT + i * 2u) != 0)
            clean = 0;
    check(clean, "28c7e from row 0 clears 1920 cells");
    check(get16(M_TEXT + 1920u * 2u) == 0x5A5Au,
          "28c7e stopped at 1920");

    /* A row shifts the start by 64 cells and leaves what came
     * before it. */
    fill(M_TEXT, 0x1000, 0x5A);
    sis_28c7e(mem, M_TEXT, 29);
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
    sis_28580(mem, &t);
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
static struct sis_palclear pal;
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
    bt.mem = mem;
    bt.b0 = M_SCRATCH;
    bt.idmap = M_SCRATCH + 0x10u;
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
    xt.w1658 = mem + M_SCRATCH + 0x10u;
    xt.w098c = mem + M_SCRATCH + 0x10u;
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
    olist.mem = mem;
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

static void t_11428(void)
{
    struct sis_11428 t;
    unsigned int i;
    int clean = 1;

    fill_olist();
    base_olist();
    base_vinit(1, 0x4EF9);
    fill(M_PLAY, 0x2200, 0x5A);
    fill(M_DESC, 0x20, 0x5A);
    memset(&pal, 0, sizeof pal);
    pal.mem = mem;
    pal.base_addr = M_SCRATCH + 0x100u;
    pal.longs = 4;
    memset(&desc, 0, sizeof desc);
    fill_vinit(&desc.v);
    for (i = 0; i < 4u; i++) {
        desc.cells[i] = M_DESC + i * 4u;
        desc.strings[i] = M_STR + i * 0x10u;
    }
    memset(&t, 0, sizeof t);
    t.mem = mem;
    t.pal = &pal;
    t.play = M_PLAY;
    t.desc = &desc;
    t.text = M_TEXT;
    t.olist = &olist;
    t.tick = &tick;
    t.counter = &counter;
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

int main(void)
{
    pthread_t th;

    stop_feeder = 0;
    if (pthread_create(&th, 0, feeder, 0) != 0) {
        printf("FAIL thread spawn\n");
        return 1;
    }
    t_tpoke();
    t_vinit();
    t_clears();
    t_textclear();
    t_desc();
    t_olist();
    t_11428();
    stop_feeder = 1;
    pthread_join(th, 0);
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all machine tests pass\n");
    return 0;
}
