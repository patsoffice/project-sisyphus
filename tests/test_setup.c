// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
#define _POSIX_C_SOURCE 199309L
/* Host parity tests for the setup pair and everything it leans
 * on: sis_setup (FUN_000259b4), sis_slotreset (FUN_00010456),
 * and the three ported halves of $10504 - sis_round_prep,
 * sis_round_continue and sis_round_tail - plus the leaves they
 * call, which is why this file carries so many fixtures.
 *
 * Run A (state 1) pins the full wiring on three live slots and
 * one skipped slot: level-table positions, accumulator words,
 * field clearing, windrose, scroll, orientation triplets from
 * the independent model in tests/models/setup_model.py, gate
 * skip, spawn claims, and the under-2 timer clear. Run B (state
 * 3) pins the +$58 flavor bytes. Triplets use small synthetic
 * ade/b2c tables; the algorithm itself is pinned by
 * test_orient.c against live ROM bytes.
 *
 * The $10504 cases are the RP, RC and RT groups at the end. They
 * stage the leaves as cheaply as each one safely allows and
 * assert only what the driver halves do themselves, since every
 * leaf is pinned on its own above. The fill_* helpers exist so a
 * context is built in one place and shared by the leaf's own
 * runner and the driver fixture.
 *
 * A VBLANK feeder thread drives $28DEA, the same trick
 * test_frame.c and test_delay.c use. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dchain.h"
#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "memmap.h"
#include "respawn.h"
#include "round.h"
#include "records.h"
/* struct sis_script_entry and the table widths: the d-vectors declare
 * their own spawn lists now rather than writing longs over $1DEC0. */
#include "scriptdata.h"
#include "spawn.h"
#include "slots.h"

#define SLOT_BASE 0x100u
#define POS_BASE 0x400u
#define STATE_ADDR 0x600u
#define COUNT_ADDR 0x602u
/* `HI_ADDR` AND `LO_ADDR` STOOD HERE as $604 and $606, this fixture's
 * stand-ins for the display block's tile pair. $259B4 writes $400698
 * and $400696 as instruction literals and the publish it calls reads
 * them there, so the two host addresses only ever held a marker nothing
 * else could see. */
/* The orientation tables sis_setup's own sis_orient call walks. REAL
 * ADDRESSES, since the routine reads them out of the map rather than
 * off a context; the image here already spans the colour RAM, so they
 * are inside it. Both are above MEM_IMAGE_SIZE and survive base_mem's
 * clear, which is why base_mem restages them every time. */
#define ADE_OFF SIS_ORITAB_ADDR
#define B2C_OFF SIS_ORIBIAS_ADDR

static int failures = 0;

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
    /* Flushed per line: the $10504 cases pace on a feeder thread,
     * and a hang there would otherwise lose the buffer. */
    (void)fflush(stdout);
}

static unsigned hexval(char c)
{
    if (c >= '0' && c <= '9')
        return (unsigned)(c - '0');
    return (unsigned)(c - 'a' + 10);
}

static void unpack(uint8_t *dst, const char *hex, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        dst[i] = (uint8_t)((hexval(hex[i * 2]) << 4) | hexval(hex[i * 2 + 1]));
}

static void put16(uint8_t *p, uint32_t off, uint16_t v)
{
    p[off] = (uint8_t)(v >> 8);
    p[off + 1] = (uint8_t)v;
}

static uint16_t get16(const uint8_t *p, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)p[off] << 8) | p[off + 1]);
}

static uint32_t get32(const uint8_t *p, uint32_t off)
{
    return ((uint32_t)p[off] << 24) | ((uint32_t)p[off + 1] << 16) |
           ((uint32_t)p[off + 2] << 8) | p[off + 3];
}

static void put32(uint8_t *p, uint32_t off, uint32_t v)
{
    p[off] = (uint8_t)(v >> 24);
    p[off + 1] = (uint8_t)(v >> 16);
    p[off + 2] = (uint8_t)(v >> 8);
    p[off + 3] = (uint8_t)v;
}

static const int8_t d4[8] = { 2, 2, 0, -2, -4, -2, 0, 4 };
static const int8_t d5[8] = { 2, -2, -4, -2, 0, 2, 4, 0 };

/* Type-1 fixture record, same shape as the olist tests. */
static const uint8_t near_rec[24] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x00, 0x03, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00
};

/* THE TABLE IS STAGED IN THE IMAGE, not a pointer array beside it: an
 * entry is an address sis_extents reads through SIS_AT.
 *
 * ABOVE MEM_IMAGE_SIZE ON PURPOSE. base_mem clears only the low
 * $8000 and every other fixture here lives inside it, so staging up
 * here survives every clear and collides with nothing. The first
 * attempt put this at $7000, which is RP_W394 exactly - the round
 * fixture wrote straight through the table and sis_extents chased
 * $FFFF0000 out of the image. */
#define T_NEAR 0x9100u

/* SEVEN ENTRIES, NOT NINE: $1EFF6 led the list and is a map
 * table sis_extents reads itself. */

/* Heap image, so an out-of-range offset meets an ASan
 * redzone and aborts instead of landing in .bss padding and
 * passing silently on some link layouts. calloc keeps the old
 * zeroed-array start state. */
#define MEM_IMAGE_SIZE 0x8000u
static uint8_t *mem_image;
static struct sis_extent_head slots[SIS_OLIST_NSLOTS];
static uint8_t list[SIS_OLIST_LISTLEN];
/* `pst` AND `wt` STOOD HERE, the pstate and the eleven table bases
 * $259B4's port threaded into the four retired physics ports. `sums`
 * stays: struct sis_sight still carries it. */
static int16_t sums[128];

/* THE GATE'S SIGHT TABLES, AND THIS FIXTURE USED TO PASS NULL. It could,
 * because the window $1281C tests is on the record's +$20 - the low half
 * of the history long $1B9CC writes - and the retired sis_scroll put
 * $250 there: `scroll_ref` was staged at $200, an invented height
 * reference, and $200 + $54 - 4 clears $100 and shuts the gate. The ROM
 * reads $40097E, which is 0 in this image, so the real low half is $50,
 * the window is open and $259B4 reaches $264AA through $1281C the way
 * the cartridge does. A zeroed table is the quiet walk the sight note
 * above describes: `lvl` of 0 takes the bound from a cleared image and
 * no row is emitted. */
static struct sis_sight setup_sight;

/* Restage the extent table and the record it names. A cleared image
 * loses them, so this runs after every clear. */
static void stage_ext(void)
{
    unsigned int i;

    memcpy(mem_image + T_NEAR, near_rec, sizeof near_rec);
    for (i = 0; i < 8u; i++)
        put32(mem_image, SIS_EXTAB_T1_ADDR + i * 4u, T_NEAR);
}

static void base_mem(uint16_t state)
{
    unsigned int i;

    memset(mem_image, 0, MEM_IMAGE_SIZE);
    stage_ext();
    memset(slots, 0, sizeof slots);
    memset(list, 0, sizeof list);
    memset(sums, 0, sizeof sums);
    for (i = 0; i < 8; i++) {
        put16(mem_image, ADE_OFF + i * 2u, (uint16_t)(0x100 + i));
        mem_image[B2C_OFF + i] = (uint8_t)(i + 1);
    }
    put16(mem_image, POS_BASE + 0x14u, 0x0000);
    put16(mem_image, POS_BASE + 0x16u, 0x0101);
    put16(mem_image, POS_BASE + 0x18u, 0x0202);
    mem_image[SLOT_BASE + 0x18] = 3;
    mem_image[SLOT_BASE + 0x19] = 0;
    mem_image[SLOT_BASE + 0xE2 + 0x18] = 3;
    mem_image[SLOT_BASE + 0xE2 + 0x19] = 5;
    mem_image[SLOT_BASE + 2u * 0xE2 + 0x18] = 3;
    mem_image[SLOT_BASE + 2u * 0xE2 + 0x19] = 7;
    mem_image[SLOT_BASE + 3u * 0xE2 + 0x18] = 1;
    mem_image[SLOT_BASE + 3u * 0xE2 + 0x19] = 9;
    put16(mem_image, STATE_ADDR, state);
    put16(mem_image, COUNT_ADDR, 4);
    /* THE EXTENT BOUND IS $400474 + $18 NOW, which `wt.bound = 0` stood
     * in for here. The pointer is zero in this image, so sis_rcaba takes
     * the word at image + $18 - zero on a cleared image - and every
     * group falls to the zero-fill arm exactly as a bound of 0 did. */
    /* sis_orient takes no context any more, so the level word it used
     * to be handed goes where the ROM keeps it. $400394 is above
     * MEM_IMAGE_SIZE and so survives base_mem's clear, which is why it
     * is written here on every staging rather than once. */
    put16(mem_image, SIS_LEVEL_ADDR, state);
    /* The globals sis_recctl reaches, also past MEM_IMAGE_SIZE and so
     * also survivors of the clear above. The first memset spans all
     * three draw globals and the slack after them. */
    memset(mem_image + SIS_DRAW_FRAME_ADDR, 0, 0x20u);
    memset(mem_image + SIS_IDMAP_ADDR, 0, 0x80u);
    mem_image[SIS_RECCOUNT_ADDR] = 0;
    /* THE WHOLE QUEUE AND THE WHOLE OLIST, both past
     * MEM_IMAGE_SIZE. sis_spawnrec reaches them at their own
     * addresses now, so a case would otherwise inherit whatever
     * the one before it planted - and the queue was being cleared
     * for $10 of its 32 bytes. */
    memset(mem_image + SIS_DLIST_ADDR, 0, SIS_DLIST_LEN);
    memset(mem_image + SIS_OLIST_ADDR, 0, SIS_OLIST_LEN);
    sis_list_reset(slots, list);
}

static void fill_setup(struct sis_setup *tp)
{
    struct sis_setup t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.slot_base = SLOT_BASE;
    t.pos_base = POS_BASE;
    t.state_addr = STATE_ADDR;
    t.count_addr = COUNT_ADDR;
    t.d4 = d4;
    t.d5 = d5;
    memset(&setup_sight, 0, sizeof setup_sight);
    t.sight = &setup_sight;
    t.slots = slots;
    t.list = list;
    *tp = t;
}

static void run_setup(void)
{
    struct sis_setup t;

    /* THE HEIGHT REFERENCE, WHICH `scroll_ref` CARRIED AS $200. $1B9CC
     * reads $40097E ($1BA40), so this fixture's own value goes to the
     * cell the ROM reads and every expectation below holds unchanged -
     * the four descriptor words sis_orient copies out of scr_y, and the
     * closed gate at +$1C, which stays closed only because $200 + $54
     * clears $1281C's window.
     *
     * HERE AND NOT IN base_mem, for two reasons. base_mem clears
     * $400970 for $20 bytes and $40097E is inside that range, so an
     * earlier write is erased; and the other fixtures in this file
     * reach $1B9CC's neighbours with the cell at 0, so staging it for
     * all of them moves their packs. */
    put16(mem_image, SIS_H97E_ADDR, 0x200);
    fill_setup(&t);
    sis_setup(&t);
}

/* $10456 fixture map, mirroring tests/models/setup_model.py
 * one to one: two slots at stride $E2 plus the count word,
 * the per-index table, and the tail cells, all in free
 * space at 0x800+. */
/* THE REAL CELLS, every one of them, because sis_slotreset takes no
 * context: $10456 carries all thirteen as instruction literals and the
 * port reads them from the map. These were host-local $800 and the
 * $9Dx/$9Ex block.
 *
 * R_TAB IS THE HUD RECORD BASE AND THE WRITES ARE AT +$A. $104AA is
 * `move.b #-1,(0xa,A0,D0.l)`, so the bytes are $400996 and $4009A2 -
 * the assertions below say +$A explicitly, because staging and
 * asserting at the base is what let the port's missing displacement
 * sit here undetected. */
#define R_SLOT SIS_SLOTS_ADDR
#define R_COUNT SIS_NSLOTS_ADDR
#define R_TAB SIS_HUDREC_ADDR
#define R_A4 SIS_RAM_3A4_ADDR
#define R_BA SIS_RAM_3BA_ADDR
#define R_E0 (SIS_RAM_3DC_ADDR + 4u)
#define R_E8 SIS_RAM_3E8_ADDR
#define R_OPT SIS_RAM_3DC_ADDR
#define R_MODE SIS_RAM_398_ADDR
#define R_C54 SIS_RAM_654_ADDR
#define R_C56 (SIS_RAM_654_ADDR + 2u)
#define R_C58 (SIS_RAM_654_ADDR + 4u)
#define R_W10 SIS_RAM_010_ADDR

/* $11AC2 fixture map, mirroring tests/models/setup_model.py:
 * source and destination in free space with guard words. */
#define W_SRC 0xB00u
#define W_DST 0xC00u
#define W_N 66u

/* $121A6 fixture map, mirroring tests/models/setup_model.py:
 * the $200-long clear with guard longs. */
#define P_BASE 0xD00u
#define P_N 0x200u

/* $12FD0 fixture map, mirroring tests/models/setup_model.py:
 * scan cells, copy areas, and the 25 drive slots. */
/* THE REAL CELLS, as H_BASE below already was. These were $23C0 to
 * $23C5, chosen when the context carried them; $12FD0 reaches all four
 * absolutely now. H_F75C is sis_reccount rather than a new name - the
 * generator's overlap check refused a second one for $40075C. The
 * names stay so the four staging blocks read unchanged. */
#define H_STATE SIS_LEVEL_ADDR
#define H_COUNT SIS_NSLOTS_ADDR
#define H_F75E SIS_RAM_75E_ADDR
#define H_F75C SIS_RECCOUNT_ADDR
/* The slot the scan walks is the REAL base too, where this file's
 * SLOT_BASE at $100 is still sis_armreset's. */
#define H_SLOT SIS_SLOTS_ADDR
/* THE REAL RECORD BLOCK, because sis_transplant lost its context
 * and reaches the 25 drive records through SIS_AT. H_N and
 * H_STRIDE still describe it - 25 at a $56 stride - and every
 * fixture here that stages a record through H_BASE follows along,
 * which keeps the base and the routines reading it in step. */
#define H_BASE SIS_DRIVEREC_ADDR
#define H_N 25u
#define H_STRIDE 0x56u
#define H_COPY_DST 0x22A0u
#define H_COPY_SRC 0x2330u

/* ---- the one display queue ----
 *
 * THIS FILE USED TO STAGE FOUR. A cycle block would set P_KQ, Z_KQ,
 * Q_GQ and N_Q each to a queue holding index 0, and point each one's
 * table slot 0 at its own entry record. The machine has ONE queue at
 * sis_dlist and ONE entry table at sis_idmap, and every routine in a
 * cycle splices that same one; four private copies only worked while
 * sis_unqueue took the queue as an argument and each caller could be
 * handed its own. Dropping that argument - $18F52 and $18F70 load both
 * addresses as immediates - made the four collide, which is how the
 * modelling error surfaced at all.
 *
 * SO THE QUEUE IS BUILT ONCE AND SHARED. Each routine gets its own
 * index and its own table slot. Removal order does not matter: every
 * lookup re-walks the queue and matches through the table by (bank,
 * id), never by position, so after the last removal the head is $FF -
 * which is what each block's "queue" assertion checks.
 *
 * THE (bank, id) PAIRS ARE MEASURED, NOT GUESSED. A fixture staged on
 * a guessed pair passes while proving nothing, which is the failure
 * this whole change exists to end. The method is a temporary printf in
 * sis_unqueue against build/test_setup. */
static unsigned int qcy_n;

static void qcy_queue_reset(void)
{
    qcy_n = 0;
    mem_image[SIS_DLIST_ADDR] = 0xFF;
}

static void qcy_entry(uint32_t entry, uint8_t bank, uint8_t id)
{
    mem_image[SIS_DLIST_ADDR + qcy_n] = (uint8_t)qcy_n;
    mem_image[SIS_DLIST_ADDR + qcy_n + 1u] = 0xFF;
    put32(mem_image, SIS_IDMAP_ADDR + qcy_n * 4u, entry);
    mem_image[entry] = bank;
    mem_image[entry + 1u] = id;
    qcy_n++;
}

static void base_drive(int live)
{
    unsigned int k;

    for (k = 0; k < H_N; k++)
        mem_image[H_BASE + k * 0x56u + 0x18u] = 0;
    if (live >= 0) {
        uint32_t s = H_BASE + (unsigned int)live * 0x56u;

        mem_image[s + 0x18u] = 1;
        mem_image[s + 0x1Fu] = 0;
        mem_image[s + 0x1Au] = 0;
        put16(mem_image, s + 0x1Cu, 5);
        mem_image[s + 0x1Eu] = 1;
    }
}

/* $12D6E fixture map, mirroring tests/models/setup_model.py:
 * pointer table plus three records. */
#define F_TAB 0x1940u
#define F_REC 0x19B0u
#define F_REC2 0x19D0
#define F_N 25u

static void base_scan(uint8_t s0, uint8_t s1, uint8_t s2)
{
    unsigned int c;

    for (c = 0; c < F_N; c++)
        put32(mem_image, F_TAB + c * 4u, F_REC + (c % 3u) * 0x10u);
    mem_image[F_REC + 0x18u] = s0;
    mem_image[F_REC + 0x10u + 0x18u] = s1;
    mem_image[F_REC + 0x20u + 0x18u] = s2;
}

static int32_t run_scan(void)
{
    /* sis_freescan takes the table base and nothing else now; the
     * image it reads through is sis_host_image, which this file arms
     * once. */
    return sis_freescan(F_TAB);
}

/* $1599A fixture map, mirroring tests/models/setup_model.py:
 * two-long pointer table plus two marble records a $7C
 * stride apart. */
#define V_TAB 0x3620u
#define V_BASE 0x3630u
#define V_STRIDE 0x7Cu
#define V_N 2u

/* $159D8 fixture map, mirroring tests/models/setup_model.py:
 * caller entry plus the V marble pair. */
#define M_REC 0x9F4u
#define M_WANT 0x1E000u

static void base_marb(uint8_t s0, uint8_t s1)
{
    put32(mem_image, V_TAB, V_BASE);
    put32(mem_image, V_TAB + 4u, V_BASE + V_STRIDE);
    mem_image[V_BASE + 0x18u] = s0;
    mem_image[V_BASE + V_STRIDE + 0x18u] = s1;
}

static int32_t run_marb(void)
{
    struct sis_marbfree t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.tab_addr = V_TAB;
    return sis_marbfree(&t);
}

static void base_mmatch(uint32_t want)
{
    unsigned int k;

    put32(mem_image, M_REC + 2u, want);
    for (k = 0; k < V_N; k++) {
        uint32_t s = V_BASE + k * V_STRIDE;

        mem_image[s + 0x18u] = 0;
        put32(mem_image, s + 0x72u, 0);
    }
}

static void live_mheld(unsigned int k, uint32_t ptr)
{
    mem_image[V_BASE + k * V_STRIDE + 0x18u] = 1;
    put32(mem_image, V_BASE + k * V_STRIDE + 0x72u, ptr);
}

static int32_t run_mmatch(void)
{
    struct sis_marbmatch t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.rec_addr = M_REC;
    t.base_addr = V_BASE;
    return sis_marbmatch(&t);
}

/* $14BCE fixture map, mirroring tests/models/setup_model.py:
 * four-long pointer table plus four stride-$60 foe
 * records. */
#define J_TAB 0x3860u
#define J_BASE 0x3870u
#define J_STRIDE 0x60u
#define J_N 4u
#define J_REC 0x39F0u
#define J_WANT 0x1F000u

static void base_foe(uint8_t s0, uint8_t s1, uint8_t s2, uint8_t s3)
{
    uint8_t s[4];
    unsigned int c;

    s[0] = s0;
    s[1] = s1;
    s[2] = s2;
    s[3] = s3;
    for (c = 0; c < J_N; c++) {
        uint32_t rec = J_BASE + c * J_STRIDE;

        put32(mem_image, J_TAB + c * 4u, rec);
        mem_image[rec + 0x18u] = s[c];
    }
}

static int32_t run_foefree(void)
{
    struct sis_foefree t;

    memset(&t, 0, sizeof t);
    t.tab_addr = J_TAB;
    return sis_foefree(&t);
}

/* $14C46 fixture map, mirroring tests/models/setup_model.py:
 * level table plus an entry list with room for two
 * entries, the pointer record, the publish/ground/pack
 * cells, the rcaba zero-fill tables, the flavor-4 spawn
 * insert tables, the kill queue pair, the sight sequence
 * record, and the sight address cells. The quiet sight
 * walk only reads the sequence record, so the sight tables
 * stay unpointed. The foe slots reuse the J records. */
#define Z_LVL 0x39F8u
#define Z_LV0 0x3A00u
#define Z_LIDX 0x3A18u
#define Z_PTR 0x3A1Au
/* THE REAL PUBLISH BASE, which was $3A1E. sis_pubsplit's seven cells
 * are instruction literals, so the quantize writes $400690 through
 * $4006A2 whatever a fixture stages; pointing the readers at a block
 * of our own would split the publish from the routines that read it.
 * The +$10, +$16 and +$22 displacements below are unchanged - they
 * are offsets from the publish base either way. */
#define Z_DISP (SIS_DISPBLOCK_ADDR + 0x16u)
#define Z_C38 0x3A46u
#define Z_C42 0x3A48u
#define Z_C36 0x3A4Au
#define Z_C2C 0x3A4Cu
#define Z_M69E 0x3A4Eu
#define Z_H97E 0x3A52u
#define Z_PIB 0x3A54u
#define Z_PI 0x3A58u
#define Z_STP 0x3A72u
#define Z_OUT 0x3A8Au
#define Z_SPX 0x3AA6u
#define Z_M10 0x3AB4u
#define Z_M10R 0x3ABCu
#define Z_M10C 0x3B18u
/* sis_dlist and sis_idmap, where $18E7C and $18EB8 read them.
 * These were $3B1C and $3B2A. */
#define Z_SQ SIS_DLIST_ADDR
/* sis_olist, where $18E82 reads it. This was $3B1E. */
#define Z_SSP SIS_OLIST_ADDR
#define Z_BT SIS_IDMAP_ADDR
/* Everything from Z_KE down is EVEN. 225d6b0 moved Z_KT1 off an odd
 * address but the chain after it kept its old offsets, and the port
 * reads several of these as longs - Z_SEQ is stored into a record at
 * +0x58 and read back through - so an odd one models an access the
 * 68010 would fault on. Each moved up by one, which keeps every gap
 * between them unchanged. check-membus is what proves it. */
/* THE REAL QUEUE AND ENTRY TABLE, and the same two cells P_KQ, Q_GQ
 * and N_Q name. THIS FILE USED TO DESCRIBE ONE QUEUE FOUR WAYS: N_Q and
 * N_T1 were already spelled with the map names while these, P_KQ and
 * Q_GQ were invented addresses, and every cycle staged its own private
 * copy. That only worked while sis_unqueue took the queue as an
 * argument - the tautology dropping a base removes. See qcy_queue(). */
#define Z_KQ SIS_DLIST_ADDR
#define Z_KT1 SIS_IDMAP_ADDR
#define Z_KE 0x3B3Au
#define Z_SEQ 0x3B3Cu
#define Z_SEQREC 0x3B40u
#define Z_EABA 0x3B44u
#define Z_EABF 0x3B46u
#define Z_EAC4 0x3B48u
#define Z_SLVL 0x3B4Au
#define Z_VAR 0x3B4Eu
#define Z_PTR2 0x3B52u

/* `pub1bb` STOOD HERE. sis_1bb08 takes a record and nothing else. */
static struct sis_150d0 pack150;
static struct sis_sight sight;
static struct sis_respawn rsp;

static void base_foeplace(void)
{
    base_mem(1);
    memset(&rsp, 0, sizeof rsp);
    memset(&pack150, 0, sizeof pack150);
    memset(&sight, 0, sizeof sight);
    rsp.g690 = Z_DISP + 0x10u;
    rsp.g692 = Z_DISP + 0x12u;
    rsp.g694 = Z_DISP + 0x14u;
    rsp.g696 = Z_DISP + 0x16u;
    rsp.g698 = Z_DISP + 0x18u;
    rsp.h97e = Z_H97E;
    /* No `mem`, and no Z_EABF/Z_EAC4: the ROM holds one step table
     * and indexes it, so those two spellings are gone. */
    sight.steps = Z_EABA;
    /* The row table's two halves are cells now ($266DC, $266E4), and
     * `sums` went with sis_walk. */
    put32(mem_image, SIS_LVLREC_ADDR, Z_SLVL);
    put16(mem_image, SIS_RAM_45C_ADDR, Z_VAR);
    /* No publish cells: dchain_pkpack reaches all three absolutely. */
    pack150.sight = &sight;
    put32(mem_image, Z_LVL, Z_LV0);
    mem_image[Z_PTR] = 0x11;
    mem_image[Z_PTR + 1u] = 0x00;
    put32(mem_image, Z_PIB, Z_PI);
    put32(mem_image, Z_SEQ, Z_SEQREC);
    mem_image[Z_SEQREC] = 0xFF;
    mem_image[Z_SEQREC + 1u] = 0;
    mem_image[Z_SEQREC + 2u] = 0;
    mem_image[Z_SEQREC + 3u] = 0;
    put32(mem_image, Z_M10, Z_M10R);
    put32(mem_image, Z_M10 + 4u, Z_M10R);
    put16(mem_image, Z_M10R + 0x0Cu, 0x20);
    put16(mem_image, Z_M10R + 0x10u, 0x30);
    put16(mem_image, Z_M10R + 0x14u, 0x40);
    put32(mem_image, Z_M10R + 0x58u, Z_M10C);
    put32(mem_image, Z_M10C, 0xFFFFFFFFul);
    mem_image[Z_SQ] = 0xFF;
}

static void put_foe_entry(uint32_t e, unsigned int b0, unsigned int b1,
                          uint32_t ptr, unsigned int b6)
{
    mem_image[e] = (uint8_t)b0;
    mem_image[e + 1u] = (uint8_t)b1;
    put32(mem_image, e + 2u, ptr);
    mem_image[e + 6u] = (uint8_t)b6;
    mem_image[e + 8u] = 0xFF;
}

static void run_foeplace(int c1, int c2)
{
    struct sis_foeplace t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.lvl_tab = Z_LVL;
    t.lvl_idx = Z_LIDX;
    t.free_tab = J_TAB;
    t.foe_base = J_BASE;
    t.seq_addr = Z_SEQ;
    t.rsp = &rsp;
    t.pack = &pack150;
    t.unq = Z_KQ;
    t.unt1 = Z_KT1;
    sis_foeplace(c1, c2, &t);
}

static void base_fheld(uint32_t want)
{
    unsigned int k;

    put32(mem_image, J_REC + 2u, want);
    for (k = 0; k < J_N; k++) {
        uint32_t s = J_BASE + k * J_STRIDE;

        mem_image[s + 0x18u] = 0;
        put32(mem_image, s + 0x4Eu, 0);
    }
}

static void live_fheld(unsigned int k, uint32_t ptr)
{
    mem_image[J_BASE + k * J_STRIDE + 0x18u] = 1;
    put32(mem_image, J_BASE + k * J_STRIDE + 0x4Eu, ptr);
}

static int32_t run_fheld(void)
{
    struct sis_foeheld t;

    memset(&t, 0, sizeof t);
    t.rec_addr = J_REC;
    t.base_addr = J_BASE;
    return sis_foeheld(&t);
}

/* $1730C fixture map, mirroring tests/models/setup_model.py:
 * caller entry plus seven stride-$42 acid records. */
#define Y_BASE 0x3B5Cu
#define Y_STRIDE 0x42u
#define Y_N 7u
#define Y_REC 0x3D24u
#define Y_WANT 0x1F000u

static void base_acid(uint32_t want)
{
    unsigned int k;

    put32(mem_image, Y_REC + 2u, want);
    for (k = 0; k < Y_N; k++) {
        uint32_t s = Y_BASE + k * Y_STRIDE;

        mem_image[s + 0x18u] = 0;
        put32(mem_image, s + 0x30u, 0);
    }
}

static void live_acid(unsigned int k, uint32_t ptr)
{
    mem_image[Y_BASE + k * Y_STRIDE + 0x18u] = 1;
    put32(mem_image, Y_BASE + k * Y_STRIDE + 0x30u, ptr);
}

static int32_t run_acidheld(void)
{
    struct sis_acidheld t;

    memset(&t, 0, sizeof t);
    t.rec_addr = Y_REC;
    t.base_addr = Y_BASE;
    return sis_acidheld(&t);
}

static void base_acidfree(uint8_t s0, uint8_t s1, uint8_t s2, uint8_t s3,
                          uint8_t s4, uint8_t s5, uint8_t s6)
{
    uint8_t s[7];
    unsigned int c;

    s[0] = s0;
    s[1] = s1;
    s[2] = s2;
    s[3] = s3;
    s[4] = s4;
    s[5] = s5;
    s[6] = s6;
    for (c = 0; c < Y_N; c++) {
        uint32_t rec = Y_BASE + c * Y_STRIDE;

        mem_image[rec + 0x18u] = s[c];
    }
}

static int32_t run_acidfree(void)
{
    struct sis_acidfree t;

    memset(&t, 0, sizeof t);
    t.base_addr = Y_BASE;
    return sis_acidfree(&t);
}

/* $1D242 fixture map, mirroring tests/models/setup_model.py:
 * stepper slot plus target record; the player scan reuses
 * the R slots with the R count cell, which every vector
 * re-stages. */
#define A_SLOT 0x3D60u
#define A_REC 0x3DA8u
#define A_V8 0x00080000ul
#define A_VN8 0xFFF80000ul
#define A_FEA4 0x20EA4u
#define A_FEC4 0x20EC4u
#define A_FEE4 0x20EE4u
#define A_FF24 0x20F24u
#define A_TBL 0x3DB0u
#define A_REC2 0x3DC8u
#define A_TBL2 0x3DD8u
#define A_REC3 0x3DD0u

/* NO CONTEXTS. struct sis_acidstep and struct sis_acidmove held the
 * same four fields and every one was a callee's own: `mem` was ours,
 * `slot` is the record the ROM reads off the stack, and `base` and
 * `cnt_addr` were R_SLOT and R_COUNT - which this file ALREADY spelled
 * as SIS_SLOTS_ADDR and SIS_NSLOTS_ADDR, because the Ghidra decompile
 * of $1D242 shows them as `&DAT_00400018` and `_DAT_00400396`,
 * absolutes inside the routine. So the fixture was staging the right
 * addresses into fields nothing needed. */
static void base_gstep(void)
{
}

static void run_gstep(void)
{
    sis_acidstep((struct sis_acid_rec *)(mem_image + A_SLOT));
}

static void base_gmove(void)
{
}

static void run_gmove(void)
{
    sis_acidmove((struct sis_acid_rec *)(mem_image + A_SLOT));
}

/* $1778E fixture map, mirroring tests/models/setup_model.py:
 * scratch slot plus the shared publish cells. */
#define Q_SLOT 0x3D2Au

/* THE REAL CELLS, because sis_1778e lost its context: the display pair
 * and the height word were Z_DISP+$10, Z_DISP+$12 and Z_H97E while a
 * closure could choose them, and every shipped closure chose the same
 * three anyway. */
#define P1778_G690 (SIS_DISPBLOCK_ADDR + 0x26u)
#define P1778_G692 (SIS_DISPBLOCK_ADDR + 0x28u)
#define P1778_H97E SIS_H97E_ADDR

static void base_1778(unsigned int gx, unsigned int gy, uint32_t ground,
                      unsigned int h)
{
    put16(mem_image, Q_SLOT + 0x0Cu, (uint16_t)gx);
    put16(mem_image, Q_SLOT + 0x10u, (uint16_t)gy);
    put32(mem_image, Q_SLOT + 0x14u, ground);
    put16(mem_image, P1778_H97E, (uint16_t)h);
}

static void run_1778(void)
{
    sis_1778e((struct sis_rec_head *)(mem_image + Q_SLOT));
}

/* $15A12 fixture map, mirroring tests/models/setup_model.py:
 * level table plus entry lists, the pointer records, the
 * publish/ground/scroll cells, the rcaba zero-fill tables,
 * the spawn insert tables, and the kill queue pair. The
 * marble pair above ends at 0x3724, so the block starts
 * at 0x3728; the tail past 0x3800 grows the image to
 * 0x3900. */
#define P_LVL 0x3728u
#define P_LV0 0x3730u
#define P_LIDX 0x3758u
#define P_PTR 0x375Au
#define P_PTR2 0x375Eu
/* The real publish base again; see Z_DISP. This was $3762. */
#define P_DISP (SIS_DISPBLOCK_ADDR + 0x16u)
#define P_C38 0x378Au
#define P_C42 0x378Cu
#define P_C36 0x378Eu
#define P_C2C 0x3790u
#define P_M69E 0x3792u
#define P_H97E 0x3796u
#define P_PIB 0x3798u
#define P_PI 0x379Cu
#define P_STP 0x37B6u
#define P_OUT 0x37CEu
#define P_SPX 0x37EEu
#define P_M8 0x37FCu
#define P_M8R 0x3800u
/* sis_dlist and sis_idmap, where $18E7C and $18EB8 read them.
 * These were $381A and $383A. */
#define P_SQ SIS_DLIST_ADDR
/* sis_olist, where $18E82 reads it. This was $381E. */
#define P_SSP SIS_OLIST_ADDR
#define P_BT SIS_IDMAP_ADDR
/* A record base: the box occupies +2 through +$D, so this must
 * leave $0E bytes before P_KQ. */
#define P_BX 0x3844u
#define P_KQ SIS_DLIST_ADDR
#define P_KT1 SIS_IDMAP_ADDR
#define P_KE 0x385Eu

static struct sis_respawn rsp;

static void base_place(void)
{
    base_mem(1);
    memset(&rsp, 0, sizeof rsp);
    rsp.g690 = P_DISP + 0x10u;
    rsp.g692 = P_DISP + 0x12u;
    rsp.g694 = P_DISP + 0x14u;
    rsp.g696 = P_DISP + 0x16u;
    rsp.g698 = P_DISP + 0x18u;
    rsp.h97e = P_H97E;
    /* THE KILL CONTEXT IS GONE ENTIRELY. `.clear = 1; .grant = 0`
     * stood here and WAS RIGHT - it is what $15BAC pushes - and they
     * became arguments, which is where the board had been losing them.
     * `.q` and `.t1` followed when sis_unqueue reached its own
     * immediates, and `.cnt` and `.base` when sis_killslot reached
     * $400396 and $400018. Nothing is left to wire. */
    put32(mem_image, P_LVL, P_LV0);
    put32(mem_image, P_LVL + 4u, P_LV0);
    put32(mem_image, P_PIB, P_PI);
    /* sis_extab_t2's two entries, which `hbox.effe` pointed at
     * P_M8 for. sis_extents reads the table from the map. */
    put32(mem_image, SIS_EXTAB_T2_ADDR, P_M8R);
    put32(mem_image, SIS_EXTAB_T2_ADDR + 4u, P_M8R);
    put16(mem_image, P_M8R + 0x0Cu, 0x20);
    put16(mem_image, P_M8R + 0x10u, 0x30);
    put16(mem_image, P_M8R + 0x14u, 0x40);
}

static void put_place(uint32_t e, unsigned int b0, unsigned int b1,
                      uint32_t ptr, unsigned int b6)
{
    mem_image[e] = (uint8_t)b0;
    mem_image[e + 1u] = (uint8_t)b1;
    put32(mem_image, e + 2u, ptr);
    mem_image[e + 6u] = (uint8_t)b6;
    mem_image[e + 8u] = 0xFF;
}

static void base_overlap(void)
{
    /* A btab entry is a RECORD base and its box lives at +2,
     * which is what $1A80A reads (A1 and A0 both at +2 through
     * +$C) and where sis_hitbox writes. */
    put32(mem_image, P_BT, P_BX);
    put32(mem_image, P_BT + 4u, P_BX);
    put16(mem_image, P_BX + 2u, 0x1D);
    put16(mem_image, P_BX + 4u, 0x2D);
    put16(mem_image, P_BX + 6u, 0x41);
    put16(mem_image, P_BX + 8u, 0x23);
    put16(mem_image, P_BX + 10u, 0x33);
    put16(mem_image, P_BX + 12u, 0x47);
}

static void run_place(int c1, int c2)
{
    struct sis_marbplace t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.lvl_tab = P_LVL;
    t.lvl_idx = P_LIDX;
    t.free_tab = V_TAB;
    t.marb_base = V_BASE;
    /* `hi_addr` AND `lo_addr` STAGED THE TILE PAIR AT P_DISP + $16 AND
     * + $18 while the routine's own publish, ground and scroll calls
     * read $400696 and $400698. The two bases never had to agree for
     * this fixture to pass, which is the point: the fields are gone and
     * the writes are the ROM's literals. */
    t.rsp = &rsp;
    sis_marbplace(c1, c2, &t);
}

/* $26B10 fixture map, mirroring tests/models/setup_model.py:
 * fixed 32-word copy with guard words. */
/* THE REAL PALETTE AND ITS TABLE, because sis_tabtail takes no context
 * now: $26B10 and $26B16 carry $B00000 and $1FBD0 as immediates and
 * the port reads them from the map. These were a host-local $A00/$A80
 * pair; the image is calloc'd to SIS_PALETTE_ADDR + SIS_PALETTE_LEN,
 * so both are already in range. */
#define TB_SRC SIS_PALTAB_ADDR
#define TB_DST SIS_PALETTE_ADDR
#define TB_N 32u

/* $26B2A fixture map, mirroring tests/models/setup_model.py:
 * pointer table, two level slices a $186 stride apart,
 * and a distinct destination block. */
#define L_TAB SIS_LVLTAB_ADDR
#define L_BASE SIS_LVLSLICE_ADDR
/* ABOVE MEM_IMAGE_SIZE, AND THAT IS THE WHOLE POINT. base_mem clears
 * only the first $8000 of an 11MB image, so anything staged above it
 * PERSISTS for the rest of the process - including the pointer table
 * this fixture now puts at the real $20534. Every later sis_lvltable
 * call therefore copies $C3 words through it, and with the
 * destination at the old $2A20 those words landed in live fixture
 * memory inside that first $8000: the round driver then read an
 * offset of $30300000 - ASCII "00" - and sis_16f6c faulted on it,
 * three routines from the cause. A destination above the clear bound
 * makes the persistent copies as harmless as they were when the table
 * was zeroed. */
#define L_DST 0x00300000u
#define L_N 0xC3u
#define L_ST 0x186u

/* $28F28 fixture map, mirroring tests/models/setup_model.py:
 * scratch string with a sentinel past the end. */
#define ST_STR 0x80u
#define ST_LEN 12u

/* $1A41E fixture map, mirroring tests/models/setup_model.py:
 * pointer table, fixed source block, and a distinct
 * destination block. */
#define M_TAB 0x2C00u
#define M_SRC 0x2F00u
#define M_DST 0x3080u
#define M_N 0xC0u

/* $190EE fixture map, mirroring tests/models/setup_model.py:
 * nine stride-$28 records, a one-entry queue, and a
 * one-long entry table. */
/* THE REAL ARRAY. sis_foe_overlap dropped `mem` and `rec`: $193E8
 * loads $401890 as an immediate, and that base falls inside sis_cells,
 * so it is spelled cells-relative. The stride comes off the record
 * rather than from a literal, which is the point of having the type. */
#define N_REC (SIS_T789REC_ADDR)
#define N_STRIDE SIS_T789_STRIDE
#define N_N 9u
/* sis_recctl's queue and compare table, AT THEIR REAL ADDRESSES: the
 * routine reads them out of the map rather than off a context. All
 * four of its cells are past MEM_IMAGE_SIZE, so base_mem clears them
 * by name. */
#define N_Q SIS_DLIST_ADDR
#define N_T1 SIS_IDMAP_ADDR
#define N_ENTRY 0x3320u
#define Q_REQ SIS_DRAW_REC_ADDR
#define Q_CNT SIS_RECCOUNT_ADDR

/* $12DAE fixture map, mirroring tests/models/setup_model.py:
 * caller record plus the shared drive table (same ROM
 * table as the H fixtures, re-poked per case). */
#define O_REC 0x9F4u
#define O_WANT 0x1D000u

/* $12DFA fixture map, mirroring tests/models/setup_model.py:
 * pointer table, four plant records, two-level table,
 * two entry tables, and the rand-indexed sub-table. */
#define D_PTAB 0x1F016u    /* $12D7C free-scan pointers */
#define D_REC 0x3464u
#define D_STRIDE 0x56u
#define D_N 4u
#define D_RCELL 0x4003A6u  /* the LFSR seed */
/* The level word $12E06 reads. It used to ride in the context as a
 * uint16_t; the routine takes an ADDRESS now, like its four sibling
 * spawners, so the fixture needs a cell to put it in. First free
 * word past D_RCELL. */
#define D_LVIDX 0x3614u
#define D_SEED 0x1234u
#define D_E0PTR 0x1E000u

/* $12DFA fixture map, mirroring tests/models/setup_model.py:
 * pointer table, four plant records, two-level table,
 * two entry tables, and the rand-indexed sub-table. */
#define D_PTAB 0x1F016u    /* $12D7C free-scan pointers */
#define D_REC 0x3464u
#define D_STRIDE 0x56u
#define D_N 4u
#define D_RCELL 0x4003A6u  /* the LFSR seed */
#define D_SEED 0x1234u
#define D_E0PTR 0x1E000u

/* $12D46 fixture: the pointer value planted through sub 0. */
#define G_PTR 0x1D854u

static void run_plant(uint32_t ptr)
{
    struct sis_plantrec t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    /* THE SCRIPT IS A POINTER NOW, and the fixture's address becomes one
     * through SIS_AT, which SIS_OFF inverts: sis_recctl stores
     * SIS_OFF(script) and the vectors still assert the address they
     * passed. Zero stays null rather than becoming a pointer to the
     * start of the image. */
    t.script = ptr ? (const uint16_t *)(const void *)SIS_AT(ptr) : NULL;
    t.ftab_addr = F_TAB;
    /* req/cnt/q/t1 were wired here; sis_recctl reads all four out of
     * the map now. The image already spans them. */
    sis_plantrec(&t);
}

static void base_tabcopy(int down)
{
    unsigned int k;

    base_mem(1);
    for (k = 0; k < TB_N; k++) {
        uint16_t v;

        if (down)
            v = (uint16_t)(0x2000u + (TB_N - 1u - k) * 0x101u);
        else
            v = (uint16_t)(0x1000u + k * 0x101u);
        put16(mem_image, TB_SRC + k * 2u, v);
    }
    put16(mem_image, TB_DST - 2u, 0x5A5Au);
    put16(mem_image, TB_DST + TB_N * 2u, 0x5A5Au);
    for (k = 0; k < TB_N * 2u; k++)
        mem_image[TB_DST + k] = (uint8_t)k;
}

static void run_tabcopy(void)
{
    sis_tabtail();
}

static void base_lvl(unsigned int level)
{
    unsigned int k;

    base_tabcopy(level != 0);
    for (k = 0; k < L_N; k++) {
        put32(mem_image, L_TAB + k * 4u, L_DST + k * 2u);
        put16(mem_image, L_BASE + k * 2u,
              (uint16_t)(0x1000u + k * 0x101u));
        put16(mem_image, L_BASE + L_ST + k * 2u,
              (uint16_t)(0x2000u + (L_N - 1u - k) * 0x101u));
    }
}

static void run_lvl(uint16_t level)
{
    sis_lvltable((int32_t)level);
}

static void base_str(const uint8_t *text)
{
    unsigned int k;

    base_mem(1);
    for (k = 0; k < ST_LEN; k++)
        mem_image[ST_STR + k] = text[k];
    mem_image[ST_STR + ST_LEN] = 0x5A;
}

static void run_spcterm(int32_t n)
{
    sis_spcterm(ST_STR, n);
}

/* BIOS-seam fixture map, mirroring tests/models/setup_model.py:
 * a sentinel-filled format field, and a text descriptor with its
 * string pointer staged. BF_SENT is the byte neither routine may
 * write over. */
#define BF_BUF 0x4200u
#define BF_SENT 0x7Eu
#define TB_DESC 0x4240u
#define TB_STR 0x4250u

static struct bios_blit tb_stage;

static void base_fmt(void)
{
    memset(mem_image, 0, MEM_IMAGE_SIZE);
    stage_ext();
    memset(mem_image + BF_BUF, BF_SENT, 24);
}

static void run_fmt(int32_t value, uint8_t flags, uint8_t width)
{
    bios_fmt_dec(BF_BUF, value, flags, width);
}

static void base_tb(void)
{
    memset(mem_image, 0, MEM_IMAGE_SIZE);
    stage_ext();
    memset(mem_image + TB_DESC, BF_SENT, 12);
    put32(mem_image, TB_DESC + 2u, TB_STR);
    memset(&tb_stage, 0, sizeof tb_stage);
}

static void tb_call(uint32_t entry, int16_t x, int16_t y, int16_t attr)
{
    struct sis_textblit t;

    memset(&t, 0, sizeof t);
    t.desc = TB_DESC;
    t.stage = &tb_stage;
    if (entry == BIOS_BLIT_WORDS)
        sis_28f62(&t, x, y, attr);
    else
        sis_28fa0(&t, x, y, attr);
}

static void run_28f62(int32_t x, int32_t y, int32_t attr)
{
    tb_call(BIOS_BLIT_WORDS, (int16_t)x, (int16_t)y, (int16_t)attr);
}

static void run_28fa0(int32_t x, int32_t y, int32_t attr)
{
    tb_call(BIOS_BLIT_GLYPH, (int16_t)x, (int16_t)y, (int16_t)attr);
}

/* $28E3C fixture: the field the descriptor's +2 pointer names.
 * The ROM calls that cell $40041E; it is the same cell as the
 * descriptor's string pointer, so the fixture stages it once. */
#define TB_FIELD 0x4260u

static void base_tf(void)
{
    base_tb();
    put32(mem_image, TB_DESC + 2u, TB_FIELD);
    memset(mem_image + TB_FIELD, BF_SENT, 24);
}

static void tf_call(uint32_t entry, int32_t value, int32_t flags, int32_t x,
                    int32_t y, int32_t width, int32_t attr)
{
    struct sis_textblit t;

    memset(&t, 0, sizeof t);
    t.desc = TB_DESC;
    t.stage = &tb_stage;
    if (entry == BIOS_BLIT_WORDS)
        sis_28e3c(&t, value, (int16_t)flags, (int16_t)x, (int16_t)y,
                  (int16_t)width, (int16_t)attr);
    else
        sis_28eb2(&t, value, (int16_t)flags, (int16_t)x, (int16_t)y,
                  (int16_t)width, (int16_t)attr);
}

static void run_28e3c(int32_t value, int32_t flags, int32_t x, int32_t y,
                      int32_t width, int32_t attr)
{
    tf_call(BIOS_BLIT_WORDS, value, flags, x, y, width, attr);
}

static void run_28eb2(int32_t value, int32_t flags, int32_t x, int32_t y,
                      int32_t width, int32_t attr)
{
    tf_call(BIOS_BLIT_GLYPH, value, flags, x, y, width, attr);
}

/* $286B0/$286EE/$28624 fixture map, mirroring
 * tests/models/setup_model.py: a source-pointer cell and string
 * for the stager, the two live ROM column tables staged into the
 * image, and two stride-$E2 slots with the shared count and
 * request cells. */
#define SG_PTR 0x4280u
#define SG_SRC 0x4290u
#define SW_XTAB 0x42B0u
/* THE REAL ADDRESSES, not fixture ones. $28624 reads every address
 * in place from the map now, so a vector cannot point it at a
 * convenient corner of the image the way it used to. The 11MB
 * mem_image already spans them; what does NOT reach them is
 * base_mem's clear, which covers only the low MEM_IMAGE_SIZE - so
 * base_su below zeroes each region itself, or a block would read
 * what the previous one left. */
#define SU_XTAB SIS_SCOREX_ADDR
#define SU_COUNT SIS_NSLOTS_ADDR
#define SU_FLAG SIS_SCORE_REQUEST_ADDR
#define SU_SLOTS SIS_SLOTS_ADDR
#define SU_STRIDE SIS_PLAYER_STRIDE
/* The descriptor $28624 fills is the map's, not TB_DESC: the two
 * are different cells and only the text-blit vectors own TB_DESC. */
#define SU_DESC SIS_TEXTDESC_ADDR

static const uint8_t sw_tab[4] = { 0x13, 0x0D, 0x19, 0x13 };
static const uint8_t su_tab[2] = { 0x03, 0x20 };

static void base_sg(const uint8_t *text, unsigned int n)
{
    base_tf();
    put32(mem_image, SG_PTR, SG_SRC);
    if (n != 0)
        memcpy(mem_image + SG_SRC, text, n);
    mem_image[SG_SRC + n] = 0;
}

static void run_286b0(int32_t x, int32_t y, int32_t attr)
{
    struct sis_textblit t;

    memset(&t, 0, sizeof t);
    t.desc = TB_DESC;
    t.stage = &tb_stage;
    sis_286b0(&t, SG_PTR, (int16_t)x, (int16_t)y, (int16_t)attr);
}

static void base_sw(int32_t v)
{
    base_tf();
    put16(mem_image, SG_PTR, (uint16_t)v);
    memcpy(mem_image + SW_XTAB, sw_tab, sizeof sw_tab);
}

static void run_286ee(int32_t idx)
{
    struct sis_slotword t;

    memset(&t, 0, sizeof t);
    t.desc = TB_DESC;
    t.xtab = SW_XTAB;
    t.stage = &tb_stage;
    sis_286ee(&t, SG_PTR, (int8_t)idx);
}

static void base_su(int32_t count, int32_t flag, int32_t s0, int32_t s1)
{
    base_tf();
    /* Every region below sits ABOVE MEM_IMAGE_SIZE, so base_mem's
     * clear does not touch it and this block would otherwise
     * inherit the last one's state. Cleared in full, then staged. */
    memset(mem_image + SU_SLOTS, 0, (size_t)2u * SU_STRIDE);
    memset(mem_image + SU_DESC, 0, SIS_TEXTDESC_LEN);
    memset(mem_image + SU_XTAB, 0, SIS_SCOREX_LEN);
    put16(mem_image, SU_COUNT, 0);
    mem_image[SU_FLAG] = 0;

    /* The descriptor's string pointer reaches the fixture field, so
     * the assertions can keep reading TB_FIELD. */
    put32(mem_image, SU_DESC + 2u, TB_FIELD);
    memcpy(mem_image + SU_XTAB, su_tab, sizeof su_tab);
    put16(mem_image, SU_COUNT, (uint16_t)count);
    mem_image[SU_FLAG] = (uint8_t)flag;
    put32(mem_image, SU_SLOTS + 0xBCu, (uint32_t)s0);
    put32(mem_image, SU_SLOTS + SU_STRIDE + 0xBCu, (uint32_t)s1);
}

static void run_28624(void)
{
    sis_28624(&tb_stage);
}

/* $283C2 fixture map, mirroring tests/models/setup_model.py: a
 * video window wide enough for the row-major layout's furthest
 * blank (row 29 word $29, at offset $ED2), the two BIOS cells,
 * and the three position tables. Columns stay under 16 so the
 * rotated layout lands inside the window too. */
/* THE REAL CELLS. sis_283c2 names its four tables and the three
 * video cells itself, so the fixture stages at the map's
 * addresses rather than wherever a context used to point. */
#define PN_VID BIOS_VBASE
#define PN_WORDS 2048u
#define PN_SENT 0x1111u
#define PN_MODE BIOS_VMODE_CELL
#define PN_SHTAB BIOS_VSHTAB
#define PN_COUNT SIS_NSLOTS_ADDR
#define PN_C1 0x23C2Cu   /* $2841A */
#define PN_C2 0x23CA4u   /* $28424 */
#define PN_R 0x23C44u    /* $28404 */
#define PN_V 0x23C74u    /* $2840A */

/* One expected video word, as an offset from the window base. */
struct pn_word {
    uint16_t at;
    uint16_t w;
};

static void base_pn(int32_t mode, int32_t count)
{
    unsigned int k;

    memset(mem_image, 0, MEM_IMAGE_SIZE);
    stage_ext();
    for (k = 0; k < PN_WORDS; k++)
        put16(mem_image, PN_VID + k * 2u, (uint16_t)PN_SENT);
    put16(mem_image, PN_MODE, (uint16_t)mode);
    mem_image[PN_SHTAB] = 0;
    mem_image[PN_SHTAB + 2u] = 6;
    put16(mem_image, PN_COUNT, (uint16_t)count);
    for (k = 0; k < 12u; k++)
        put16(mem_image, PN_C1 + k * 2u, (uint16_t)(3 + k));
    for (k = 0; k < 24u; k++) {
        put16(mem_image, PN_C2 + k * 2u, (uint16_t)(1 + k % 15u));
        put16(mem_image, PN_R + k * 2u, (uint16_t)(k % 0x1Eu));
        put16(mem_image, PN_V + k * 2u, (uint16_t)(0x40 + k));
    }
}

static void run_283c2(void)
{
    /* NOTHING TO WIRE. sis_283c2 names its four tables and the three
     * video cells itself, so PN_VID through PN_V are the map's
     * addresses and the staging below puts the data where the
     * routine reads it. */
    sis_283c2();
}

/* Every expected word is where the model put it. */
static int pn_verify(const struct pn_word *want, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (get16(mem_image, PN_VID + want[i].at) != want[i].w)
            return 0;
    }
    return 1;
}

/* How many words in the window are no longer the sentinel, so a
 * case can say the routine wrote nothing else. */
static unsigned int pn_written(void)
{
    unsigned int k;
    unsigned int n = 0;

    for (k = 0; k < PN_WORDS; k++) {
        if (get16(mem_image, PN_VID + k * 2u) != PN_SENT)
            n++;
    }
    return n;
}

static void base_mtbl(void)
{
    unsigned int k;

    base_tabcopy(0);
    for (k = 0; k < M_N; k++) {
        put32(mem_image, M_TAB + k * 4u, M_DST + k * 2u);
        put16(mem_image, M_SRC + k * 2u,
              (uint16_t)(0x3000u + k * 0x101u));
    }
}

static void run_mtbl(void)
{
    struct sis_tablecopy t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.tab_addr = M_TAB;
    t.base_addr = M_SRC;
    /* No `.tail`: its callee reads both addresses from the map. */
    sis_tablecopy(&t);
}

static void base_recclr(int hit)
{
    unsigned int k;

    base_mem(1);
    for (k = 0; k < N_N; k++) {
        mem_image[N_REC + k * N_STRIDE + 0x18u] = 1;
        mem_image[N_REC + k * N_STRIDE + 0x19u] = (uint8_t)(0x10u + k);
        mem_image[N_REC + k * N_STRIDE + 0x25u] = (uint8_t)(0x20u + k);
    }
    if (hit)
        mem_image[N_Q] = 0;
    else
        mem_image[N_Q] = 0xFF;
    mem_image[N_Q + 1u] = 0xFF;
    put32(mem_image, N_T1, N_ENTRY);
    mem_image[N_ENTRY] = 0x20;
    mem_image[N_ENTRY + 1u] = 0x10;
}

static void run_recclr(void)
{
    struct sis_recclr t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.base_addr = N_REC;
    /* `.q_addr` and `.t1_addr` left struct sis_recclr with
     * sis_unqueue's arguments; it reaches both cells itself. */
    sis_recclr(&t);
}

/* THE MATCHER'S TABLE IS AT ITS REAL ADDRESS, and only the matcher's.
 * sis_ptrmatch reads sis_cells out of the map now instead of taking a
 * `tab_addr`, so these vectors stage where $12DB6's literal points
 * while every other drive fixture here keeps its host-local H_BASE.
 *
 * THAT SPLIT IS DELIBERATE AND IT COST A TRY TO GET RIGHT. Defining
 * H_BASE as SIS_DRIVEREC_ADDR instead - one table, the way the board has
 * one, since board_helper wires base9c to exactly that - is the
 * tidier-looking change and it broke six vectors in the d0 and d1
 * blocks that rest on where the drive records sit. The matcher is the
 * only reader that moved; moving the whole fixture to follow it is a
 * separate piece of work, and sis_transplant's own sweep still reads
 * base9c. */
#define PTR_BASE SIS_DRIVEREC_ADDR

static void base_ptr(uint32_t want)
{
    unsigned int k;

    base_mem(1);
    put32(mem_image, O_REC + 2u, want);
    for (k = 0; k < H_N; k++) {
        mem_image[PTR_BASE + k * H_STRIDE + 0x18u] = 0;
        mem_image[PTR_BASE + k * H_STRIDE + 0x1Fu] = 0;
        put32(mem_image, PTR_BASE + k * H_STRIDE + 0x3Au, 0);
    }
}

static void live_ptr(unsigned int k, uint32_t ptr)
{
    mem_image[PTR_BASE + k * H_STRIDE + 0x18u] = 1;
    put32(mem_image, PTR_BASE + k * H_STRIDE + 0x3Au, ptr);
}

/* THE ENTRY STAYS STAGED BYTES, and the long is read before the call.
 * struct sis_script_entry cannot be overlaid on the image here: on a
 * host its `script` member is an eight-byte native pointer, so the four
 * big-endian bytes this fixture writes at +$2 are not what that field
 * would read. The cartridge shim CAN overlay it, because there a
 * pointer is those same four bytes; that asymmetry is why the read is
 * spelled out on this side. */
static int32_t run_ptr(void)
{
    uint32_t p = get32(mem_image, O_REC + 2u);

    return sis_ptrmatch(p ? (const uint16_t *)(const void *)SIS_AT(p)
                           : NULL);
}

static void base_near(void)
{
    unsigned int k;

    base_mem(1);
    for (k = 0; k < N_N; k++)
        mem_image[N_REC + k * N_STRIDE + 0x18u] = 0;
}

static void live_near(unsigned int k, uint16_t x, uint16_t y)
{
    mem_image[N_REC + k * N_STRIDE + 0x18u] = 1;
    put16(mem_image, N_REC + k * N_STRIDE + 0x0Cu, x);
    put16(mem_image, N_REC + k * N_STRIDE + 0x10u, y);
}

/* ON sis_foe_overlap NOW, which is the one port of $193D8. This
 * called sis_nearscan, the second one, and the arguments say the
 * same thing: the caller is skipped by POINTER there and by address
 * here, which match when the base does. */
static int32_t run_near(uint32_t rec, int x, int y)
{
    return sis_foe_overlap((const struct sis_t789_rec *)(mem_image + rec),
                           (int16_t)x, (int16_t)y);
}

static void base_dfa(void)
{
    unsigned int k;

    base_mem(1);
    /* THE MATCHER'S TABLE IS CLEARED HERE TOO, because sis_transplant
     * calls sis_ptrmatch and that reads sis_cells from the map rather
     * than base9c. Without this, a record armed by an earlier `o`
     * vector is still live at $400A9C when a `d` vector runs, and the
     * plant it suppresses is suppressed for no reason the vector
     * names. Independent of base9c's own records below. */
    for (k = 0; k < H_N; k++)
        mem_image[PTR_BASE + k * H_STRIDE + 0x18u] = 0;
    for (k = 0; k < H_N; k++)
        put32(mem_image, D_PTAB + k * 4u,
              D_REC + (k % D_N) * D_STRIDE);
    /* THE TWO TABLES ARE GONE FROM HERE. They were a six-long directory
     * at $1DEC0 and a four-by-four at $1DED8, staged so the walk would
     * find them by address. run_dfa declares both as C arrays and hands
     * them over, so staging them here would be writing bytes nothing
     * reads. The scripts they point at are still image addresses,
     * because a record stores an offset and the fixture is what owns
     * that end. */
    put16(mem_image, D_RCELL, 0);
}

/* $10392's six arm-record arrays, AT THEIR OWN ADDRESSES. Every one
 * is a `movea.l #literal,A1` in the routine, so sis_armreset takes no
 * context and there is nothing to place: these six bases were $5600,
 * $5868, $59F8, $5BA8, $5D48 and $5EBC, which is six addresses the
 * machine never reads. Mirrors ARM_PASSES in
 * tests/models/setup_model.py one to one.
 *
 * FOUR OF THE SIX ABUT, which the old bases hid by leaving a stride of
 * slack after each: $4009A4 + 2 * $7C is $400A9C, $400A9C + 25 * $56
 * is $401302, $401302 + 4 * $60 is $401482, and $401890 + 9 * $28 is
 * $4019F8. So "the record just past the end" is the NEXT array's first
 * for those four, and the model reads its simulated value there rather
 * than asserting the garbage byte. */
#define ARM_T0F_RECS 0x4019F8u
#define ARM_T789_RECS 0x401890u
#define ARM_T0E_RECS 0x401482u
#define ARM_T4_RECS 0x401302u
#define ARM_MARB_RECS 0x4009A4u
#define ARM_DRIVE_RECS 0x400A9Cu

static const struct {
    uint32_t base;
    uint32_t stride;
    unsigned int n;
} arm_pass[6] = {
    {ARM_T0F_RECS, 0x38u, 10}, {ARM_T789_RECS, 0x28u, 9},
    {ARM_T0E_RECS, 0x42u, 7},  {ARM_T4_RECS, 0x60u, 4},
    {ARM_MARB_RECS, 0x7Cu, 2}, {ARM_DRIVE_RECS, 0x56u, 25}
};

/* Garbage in every cell the routine writes, plus the record one
 * past each array so an overrun shows up. */
static void base_arms(void)
{
    unsigned int p;

    for (p = 0; p < 6u; p++) {
        unsigned int i;

        for (i = 0; i <= arm_pass[p].n; i++) {
            uint32_t r = arm_pass[p].base + i * arm_pass[p].stride;

            mem_image[r + 0x18u] = 0x5A;
            mem_image[r + 0x19u] = 0x5A;
            mem_image[r + 0x1Fu] = 0x5A;
            put32(mem_image, r + 0x0Cu, 0xA5A5A5A5u);
            put32(mem_image, r + 0x10u, 0xA5A5A5A5u);
        }
    }
}

static void run_armreset(void)
{
    /* NOTHING TO BUILD: sis_armreset takes no context, so the image
     * base is the whole of the wiring. */
    sis_host_image = mem_image;
    sis_armreset();
}

/* $3F3E/$4008/$43D6 fixture: the BIOS-owned cells, above every
 * other fixture. Mirrors the BS_ names in setup_model.py one to
 * one; on the board they are $401FFC, $401FF7, $401FF5, $401FF8,
 * $401F82 and $401F81. */
#define BS_CTL 0x6800u
#define BS_REC 0x6810u
#define BS_CRED 0x6820u
#define BS_SPARE 0x6821u
#define BS_TICKS 0x6824u
#define BS_STAMP 0x6830u
#define BS_FLAGS 0x6840u

static const struct bios_state bs_tabs = {
    BS_CTL, BS_CRED, BS_SPARE, BS_TICKS, BS_STAMP, BS_FLAGS
};
static int32_t bs_ret;
static uint32_t bs_addr;

static void base_bs(uint8_t v, uint8_t chk)
{
    put32(mem_image, BS_CTL, BS_REC);
    mem_image[BS_REC + 0x0Au] = v;
    mem_image[BS_REC + 0x0Bu] = chk;
}

static void base_ac(uint32_t now, uint32_t prev, uint8_t old,
                    uint32_t c1, uint32_t c2, uint32_t c3)
{
    put32(mem_image, BS_TICKS, now);
    put32(mem_image, BS_STAMP, prev);
    put32(mem_image, BS_STAMP + 4u, c1);
    put32(mem_image, BS_STAMP + 8u, c2);
    put32(mem_image, BS_STAMP + 12u, c3);
    mem_image[BS_FLAGS] = old;
}

static void run_3f3e(void)
{
    bs_ret = bios_classify(&bs_tabs);
}

static void run_4008(int32_t n)
{
    bs_ret = bios_spend(&bs_tabs, n);
}

static void run_43d6(uint8_t f)
{
    bs_addr = bios_account(&bs_tabs, f);
}

static void run_3f78(void)
{
    bs_ret = bios_budget(&bs_tabs);
}

static void run_3fc6(int32_t n)
{
    bs_ret = bios_afford(&bs_tabs, n);
}

static void run_472a(int32_t n)
{
    bs_ret = bios_startgame(&bs_tabs, n);
}

/* The descriptor byte that makes bios_classify answer `cost`:
 * 1..4 come from 0..3, and 0 needs $E0 or more. The check byte is
 * the one's complement, which is what $3F3E demands. */
static void base_cost(uint8_t cost, uint8_t cred, uint8_t spare)
{
    uint8_t v = cost > 0u ? (uint8_t)(cost - 1u) : 0xE0u;

    base_bs(v, (uint8_t)~v);
    mem_image[BS_CRED] = cred;
    mem_image[BS_SPARE] = spare;
}

/* $2ABC/$2678 fixture: the two BIOS tables staged with the ROM's
 * own values ($72A0's advance words and $72A5's shift bytes), a
 * two-link descriptor chain, the four-slot registration table,
 * and a window standing in for video RAM. Mirrors the BE_ names
 * in setup_model.py one to one. */
#define BE_MODE BIOS_VMODE_CELL
#define BE_SHTAB BIOS_VSHTAB
#define BE_ADV 0x6888u
#define BE_LIMIT 0x6890u
#define BE_D0 0x6894u
#define BE_D1 0x68A4u
#define BE_STR0 0x68B4u
#define BE_STR1 0x68C4u
#define BE_TAB 0x68D0u
#define BE_FLAGS 0x68E0u
#define BE_VID BIOS_VBASE
#define BE_SENT 0x3333u

static struct bios_erase be_tabs;
static struct bios_dereg bd_tabs;
static uint8_t be_col;
static uint8_t be_row;

static void base_be(unsigned int mode, int col, int row)
{
    unsigned int k;

    for (k = 0; k < 0x200u; k++)
        put16(mem_image, BE_VID + k * 2u, BE_SENT);
    put16(mem_image, BE_MODE, (uint16_t)mode);
    put16(mem_image, BE_SHTAB, 0x0000);
    put16(mem_image, BE_SHTAB + 2u, 0x0600);
    put16(mem_image, BE_ADV, 0x0001);
    put16(mem_image, BE_ADV + 2u, 0x0040);
    /* .v is gone: bios_vaddr names the three video cells itself, so
     * BE_VID, BE_MODE and BE_SHTAB are the map's and the staging
     * above lands where it reads. */
    be_tabs.adv = BE_ADV;
    be_tabs.limit = BE_LIMIT;
    bd_tabs.tab = BE_TAB;
    bd_tabs.flags = BE_FLAGS;
    bd_tabs.er = be_tabs;
    /* Held for stage_be, which clears a range covering BE_D1 and
     * so has to write both descriptors' column and row itself -
     * the order stage_erase uses in setup_model.py. */
    be_col = (uint8_t)col;
    be_row = (uint8_t)row;
}

static void stage_be(unsigned int nchar, uint8_t tail, unsigned int limit)
{
    unsigned int k;

    put16(mem_image, BE_LIMIT, (uint16_t)limit);
    for (k = 0; k < 0x20u; k++) {
        mem_image[BE_STR0 + k] = 0;
        mem_image[BE_D0 + 2u + k] = 0;
    }
    mem_image[BE_D0] = be_col;
    mem_image[BE_D0 + 1u] = be_row;
    put32(mem_image, BE_D0 + 2u, BE_STR0);
    mem_image[BE_D0 + 6u] = tail;
    put32(mem_image, BE_D0 + 8u, BE_D1);
    for (k = 0; k < nchar; k++)
        mem_image[BE_STR0 + k] = (uint8_t)(0x41u + k);
    mem_image[BE_D1] = be_col;
    mem_image[BE_D1 + 1u] = (uint8_t)(be_row + 3u);
    put32(mem_image, BE_D1 + 2u, BE_STR1);
    /* The limit is global, so the second link's tail makes its own
     * sum exactly 1 and the walk always stops there. */
    mem_image[BE_D1 + 6u] = (uint8_t)(1u - limit);
    put32(mem_image, BE_D1 + 8u, BE_D1);
    mem_image[BE_STR1] = 0x5A;
}

static void stage_tab(int s0, int s1, int s2, int s3)
{
    const int hit[4] = {s0, s1, s2, s3};
    unsigned int i;

    for (i = 0; i < 4u; i++) {
        put32(mem_image, BE_TAB + i * 4u,
              hit[i] ? BE_D0 : BE_D0 + 0x200u + i);
        mem_image[BE_FLAGS + i] = 0x77;
    }
}

static void run_2abc(void)
{
    bios_erase(&be_tabs, BE_D0);
}

static void run_2678(void)
{
    bs_ret = bios_dereg(&bd_tabs, BE_D0);
}

/* THE TABLES ARE THE FIXTURE'S, AND THEY ARE C NOW. base_dfa used to
 * build them by writing big-endian longs over $1DEC0 and $1DED8 in the
 * staged image, which is where the game's own directory lives; this
 * declares them instead and hands them to the inner form.
 *
 * sis_transplant itself is NOT called here on purpose: it forwards the
 * generated sis_script_levels, whose scripts point at our own C object
 * rather than into sis_host_image, so SIS_OFF of them is meaningless on
 * a host. The scripts below are staged addresses, which round-trip.
 *
 * The entries mirror what base_dfa wrote: level 0 straddling $10-$15
 * with a script, then $20-$25 with none to take the random arm, and
 * level 1 empty. */
/* The d-vectors' spawn lists, as C. File scope, not locals, so the
 * assertions can name the entry a plant is supposed to have copied:
 * they used to read it back out of the fixture's own staged $1DED8,
 * which stopped existing when the table became a parameter. */
static struct sis_script_entry d_lv0[3];
static struct sis_script_entry d_lv1[1];
static const struct sis_script_entry *d_levels[SIS_SCRIPT_LEVELS];
static const uint16_t *d_subs[SIS_SCRIPT_SUBTABS][SIS_SCRIPT_SUBTAB_LEN];

static void run_dfa(unsigned int level, int c1, int c2)
{
    /* FILLED AT RUN TIME, not a static initializer: every script below
     * is a staged address and SIS_AT reads sis_host_image. */
    struct sis_script_entry *lv0 = d_lv0;
    struct sis_script_entry *lv1 = d_lv1;
    const struct sis_script_entry **levels = d_levels;
    unsigned int s;
    unsigned int j;

    sis_host_image = mem_image;
    lv0[0].lo = 0x10;
    lv0[0].hi = 0x15;
    lv0[0].script = (const uint16_t *)(const void *)SIS_AT(D_E0PTR);
    lv0[1].lo = 0x20;
    lv0[1].hi = 0x25;
    lv0[1].script = NULL;      /* takes the random arm */
    lv0[2].lo = SIS_SCRIPT_END;
    lv0[2].hi = SIS_SCRIPT_END;
    lv0[2].script = NULL;
    lv1[0].lo = SIS_SCRIPT_END;
    lv1[0].hi = SIS_SCRIPT_END;
    lv1[0].script = NULL;

    levels[0] = lv0;
    for (s = 1; s < SIS_SCRIPT_LEVELS; s++)
        levels[s] = lv1;

    /* The same four-by-four the fixture wrote at $1DED8, so the vectors
     * that assert a planted sub-table entry keep their values. */
    for (s = 0; s < SIS_SCRIPT_SUBTABS; s++)
        for (j = 0; j < SIS_SCRIPT_SUBTAB_LEN; j++)
            d_subs[s][j] = (const uint16_t *)(const void *)SIS_AT(
                0x6000u + s * 0x100u + j);

    /* The level word still has to go where the routine reads it: the
     * map's cell, like the four sibling spawners. */
    put16(mem_image, SIS_LEVEL_ADDR, (uint16_t)level);
    /* The cast is the inner `const` only: the parameter is
     * `const uint16_t *const (*)[N]` so it can take the generated
     * sis_script_subtabs, and C does not add that qualifier through a
     * pointer to array on its own. */
    sis_transplant_from(
        c1, c2, levels,
        (const uint16_t *const (*)[SIS_SCRIPT_SUBTAB_LEN])d_subs);
}

/* What a planted record's script_src should read for sub-table entry
 * (s, j). The four random-arm vectors used to compare against the long
 * the fixture had staged at $1DED8 + s * 16 + j * 4; the table is C
 * now, so the expectation comes from the table itself. SIS_OFF inverts
 * the SIS_AT run_dfa built it with, so this is the staged address
 * again - and it still fails if the walk picks the wrong row. */
static uint32_t d_sub_off(unsigned int s, unsigned int j)
{
    return SIS_OFF(d_subs[s][j]);
}

/* The $12FD0 context, shared by run_helper and the round-prep
 * fixture. Its drive pointer has to outlive the call, so the
 * caller owns that too. */
static void fill_12fd0(struct sis_12fd0 *t2, struct sis_13068 *drive)
{
    struct sis_12fd0 t;

    memset(&t, 0, sizeof t);
    memset(drive, 0, sizeof *drive);
    /* The six cells went with `mem`: the routine reaches the level
     * word, the slot base and count, the drive base and the two flags
     * absolutely. Only the port structs are staged here now. */
    sis_host_image = mem_image;
    t.plant.script = (const uint16_t *)(const void *)SIS_AT(G_PTR);
    t.plant.ftab_addr = F_TAB;
    /* plant's four recctl cells were wired here; the routine reads
     * them out of the map now. */
    t.copy.dst_addr = H_COPY_DST;
    t.copy.src_addr = H_COPY_SRC;
    t.copy.count = 66u;
    t.drive = drive;
    *t2 = t;
}

static void run_helper(void)
{
    struct sis_12fd0 t;
    struct sis_13068 drive;

    fill_12fd0(&t, &drive);
    sis_12fd0(&t);
}

/* The same helper with no drive context: the plant and the word
 * copy above it still run, and the 25 records the drive loop
 * would have walked are counted instead of dereferenced through
 * a null. That is what a board with the first two thirds of this
 * routine's addresses and not the third looks like. */
static void t_12fd0_declined(void)
{
    struct sis_12fd0 t;
    struct sis_13068 drive;
    struct sis_13068_decline d;

    memset(&d, 0, sizeof d);
    fill_12fd0(&t, &drive);
    t.drive = NULL;
    t.declined = &d;
    sis_12fd0(&t);
    check(d.n == 25u, "12fd0 a null drive declines all 25 records");
}

/* $26E14 fixture map, mirroring tests/models/setup_model.py:
 * cursor cells plus two display pages of stride-$80 streams. */
#define E_B0 0x1500u
#define E_AE 0x1502u
#define E_C402 0x1504u
#define E_CF6 0x1508u
#define E_CFE 0x150Cu
#define E_CFA 0x1510u
#define E_PLAY 0x1520u
#define E_N 60u

static void dirty_cursors(void)
{
    put16(mem_image, E_B0, 0x5A5A);
    put32(mem_image, E_C402, 0xA5A5A5A5u);
    put32(mem_image, E_CF6, 0xA5A5A5A5u);
    put32(mem_image, E_CFE, 0xA5A5A5A5u);
    put32(mem_image, E_CFA, 0xA5A5A5A5u);
}

static void run_seed(int32_t param)
{
    struct sis_curseed t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.b0_addr = E_B0;
    t.ae_addr = E_AE;
    t.c402_addr = E_C402;
    t.cf6_addr = E_CF6;
    t.cfe_addr = E_CFE;
    t.cfa_addr = E_CFA;
    t.play_addr = E_PLAY;
    t.param = param;
    sis_curseed(&t);
}

/* THE PALETTE HAS A REAL ADDRESS NOW, $B00000, so this test cannot
 * place it at 0xD00 the way it used to: sis_palclear takes no base.
 * The image spans the real colour RAM instead - see main() - and this
 * stages the region plus a guard long either side. The guards are the
 * point of the test and are kept: they are what catches a clear that
 * runs long or short. */
static void base_pal(void)
{
    unsigned int i;

    base_mem(1);
    for (i = 0; i < P_N * 2u; i++)
        put16(mem_image, SIS_PALETTE_ADDR + i * 2u,
              (uint16_t)((0x33u + i * 0x101u) & 0xFFFFu));
    put32(mem_image, SIS_PALETTE_ADDR - 4u, 0x5A5A5A5Au);
    put32(mem_image, SIS_PALETTE_ADDR + SIS_PALETTE_LEN, 0x5A5A5A5Au);
}

/* sis_palclear takes nothing now: the base and the count are
   sis_palette in the generated map. The fixture's job is to be the
   image SIS_AT adds to, which main() already arranges. */
static void run_pal(void)
{
    sis_palclear();
}

static void base_copy(void)
{
    unsigned int i;

    base_mem(1);
    for (i = 0; i < W_N; i++)
        put16(mem_image, W_SRC + i * 2u,
              (uint16_t)((0x100u + i * 0x101u) & 0xFFFFu));
    put16(mem_image, W_DST - 2u, 0x5A5Au);
    put16(mem_image, W_DST + W_N * 2u, 0x5A5Au);
    for (i = 0; i < W_N * 2u; i++)
        mem_image[W_DST + i] = (uint8_t)i;
}

static void run_copy(void)
{
    struct sis_wordcopy t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.dst_addr = W_DST;
    t.src_addr = W_SRC;
    t.count = W_N;
    sis_wordcopy(&t);
}

static void base_reset(uint16_t count, uint8_t opt)
{
    unsigned int c;

    base_mem(1);
    for (c = 0; c < 2; c++) {
        uint32_t s = R_SLOT + c * 0xE2u;

        put32(mem_image, s + 0xBC, 0xA5A5A5A5u);
        put16(mem_image, s + 0xD2, 0x5A5Au);
        mem_image[s + 0x18] = 0x5A;
        mem_image[s + 0x19] = 0x5A;
        mem_image[s + 0x1A] = 0x5A;
        mem_image[R_TAB + 0xAu + c * 12u] = 0x5A;
    }
    put16(mem_image, R_COUNT, count);
    mem_image[R_OPT] = opt;
    mem_image[R_A4] = 0x5A;
    mem_image[R_BA] = 0x5A;
    mem_image[R_E0] = 0x5A;
    put32(mem_image, R_W10, 0xA5A5A5A5u);
    mem_image[R_E8] = 0x5A;
    mem_image[R_MODE] = 0x5A;
    mem_image[R_C54] = 0x5A;
    mem_image[R_C56] = 0x5A;
    mem_image[R_C58] = 0x5A;
}

static void run_reset(void)
{
    sis_slotreset();
}

static void check_region(const char *label, uint32_t base,
                         const char *want_hex, size_t n)
{
    static uint8_t want[0x48];
    const uint8_t *slot = mem_image + base;

    unpack(want, want_hex, n);
    if (memcmp(slot + 0x74, want, n) != 0) {
        size_t i;

        /* NAME THE BYTE. A region check that prints only its label
         * says a 72-byte block moved and nothing about which word,
         * which is a bisect by hand every time one of these fails. */
        for (i = 0; i < n; i++) {
            if (slot[0x74 + i] != want[i]) {
                printf("  %s: +$%02X got %02x want %02x\n", label,
                       (unsigned)(0x74u + i), slot[0x74 + i], want[i]);
            }
        }
    }
    check(memcmp(slot + 0x74, want, n) == 0, label);
}

/* $144E4 fixture map, mirroring tests/models/setup_model.py:
 * acid tables, $18FFA records, shared queue and spawn,
 * $26B66 cells, level/pointer/flag cells, and the vector
 * entry blocks clear of the per-arm tables. The image
 * grows to 0x4500 for the Q_ block ending at 0x41D3. */
#define Q_GTAB 0x3E00u
#define Q_GTERM 0x3E20u
#define Q_GRAND 0x4003A6u  /* the LFSR seed, shared */
/* The real array, as N_REC above: $193E8 loads $401890 and the walkers
 * no longer take a base. The stride comes off struct sis_t789_rec. */
#define Q_18R (SIS_T789REC_ADDR)
#define Q_18STRIDE SIS_T789_STRIDE
/* The real grid and step tables: sis_bitmap and sis_stepvel load
 * $24496, $244B6 and $244D6 as immediates now, so a copy staged here
 * would be read by nothing. See N_REC above. */
#define Q_18T0 SIS_SOLIDMAP_ADDR
#define Q_18T1 SIS_STEPX_ADDR
#define Q_18T2 SIS_STEPY_ADDR
#define Q_18M 0x3FECu
#define Q_18H 0x4010u
#define Q_18BP 0x4050u
#define Q_18BOX 0x4058u
#define Q_18BT SIS_IDMAP_ADDR
/* sis_olist, where $18E82 reads it. This was $4088. */
#define Q_SPAWN SIS_OLIST_ADDR
#define Q_SEND 0x4168u
/* sis_dlist and sis_idmap, where $18E7C and $18EB8 read them.
 * These were $4176 and $4064. */
#define Q_Q SIS_DLIST_ADDR
#define Q_QPUSH 0x4186u
#define Q_QPUSHQ 0x418Au
#define Q_PTR474 0x4192u
#define Q_PIB 0x4196u
#define Q_LVL 0x41B6u
#define Q_FLAG 0x41B8u
#define Q_GQ SIS_DLIST_ADDR
#define Q_GT1 SIS_IDMAP_ADDR
#define Q_GE 0x41C0u
#define Q_MLV 0x41C2u
#define Q_SEED 0x1234u
#define Q_BANK 0x0Eu
#define Q_ID 7u

static struct sis_respawn q_rsp_m;
/* `q_pub_f` and `q_pub_g` STOOD HERE, both struct sis_1bb08. */
static struct sis_respawn q_rsp_f;
static struct sis_sight q_sight_f;
static struct sis_150d0 q_pk_f;
static struct sis_respawn q_rsp_g;
/* `q_mv_g` IS GONE with struct sis_acidmove - all four of its fields
 * were callees' own, and the player base and count it staged were
 * already the real cells. */
/* No q_foe_s: sis_18ffa never read the `foe` member it filled, so the
 * eight addresses it staged went nowhere. The three TABLES it named are
 * still staged below at Q_18T0/Q_18T1/Q_18T2 - which are the real
 * SIS_SOLIDMAP/STEPX/STEPY cells - because the callees that own them
 * read them absolutely. Staging the bytes is the part that mattered;
 * handing over their addresses never was. */
/* No q_pub_s: sis_199d6 reaches the display pair and the height word
 * absolutely, so struct sis_199d6 is gone and there is nothing to
 * stage. The height word is staged at SIS_H97E_ADDR with the rest. */

static void base_qcy(void)
{
    static const uint16_t grid[16] = {0xFFFFu, 0xC739u, 0xC399u,
                                      0xC389u, 0xC08Fu, 0xC00Fu, 0xC70Fu, 0xC301u,
                                      0xC171u, 0xC031u, 0xC7F1u, 0xC3F1u,
                                      0xC011u, 0xC001u, 0xFFFFu, 0xFFFFu};
    static const uint16_t st1[16] = {0x0400u, 0x03B3u, 0x02CDu, 0x0188u,
                                     0x0000u, 0xFE78u, 0xFD33u, 0xFC4Du,
                                     0xFC00u, 0xFC4Du, 0xFD33u, 0xFE78u,
                                     0x0000u, 0x0188u, 0x02CDu, 0x03B3u};
    static const uint16_t st2[16] = {0x0000u, 0x0188u, 0x02CDu, 0x03B3u,
                                     0x0400u, 0x03B3u, 0x02CDu, 0x0188u,
                                     0x0000u, 0xFE78u, 0xFD33u, 0xFC4Du,
                                     0xFC00u, 0xFC4Du, 0xFD33u, 0xFE78u};
    unsigned int i;
    unsigned int k;

    base_mem(1);
    memset(&q_rsp_m, 0, sizeof q_rsp_m);
    memset(&q_rsp_f, 0, sizeof q_rsp_f);
    memset(&q_sight_f, 0, sizeof q_sight_f);
    memset(&q_pk_f, 0, sizeof q_pk_f);
    memset(&q_rsp_g, 0, sizeof q_rsp_g);
    q_rsp_m.g690 = P_DISP + 0x10u;
    q_rsp_m.g692 = P_DISP + 0x12u;
    q_rsp_m.g694 = P_DISP + 0x14u;
    q_rsp_m.g696 = P_DISP + 0x16u;
    q_rsp_m.g698 = P_DISP + 0x18u;
    q_rsp_m.h97e = P_H97E;
    /* Same as the P-image above: 1, 0 moved to the call, and the rest
     * of struct sis_kill followed it out of existence. */
    q_rsp_f.g690 = Z_DISP + 0x10u;
    q_rsp_f.g692 = Z_DISP + 0x12u;
    q_rsp_f.g694 = Z_DISP + 0x14u;
    q_rsp_f.g696 = Z_DISP + 0x16u;
    q_rsp_f.g698 = Z_DISP + 0x18u;
    q_rsp_f.h97e = Z_H97E;
    q_sight_f.steps = Z_EABA;
    /* Same two cells, same reason as the sight block above. */
    put32(mem_image, SIS_LVLREC_ADDR, Z_SLVL);
    put16(mem_image, SIS_RAM_45C_ADDR, Z_VAR);
    /* No publish cells: dchain_pkpack reaches all three absolutely. */
    q_pk_f.sight = &q_sight_f;
    q_rsp_g = q_rsp_f;
    /* No pack: sis_1778e reaches its three cells absolutely now. */
    put32(mem_image, P_LVL, P_LV0);
    put32(mem_image, P_LVL + 4u, P_LV0);
    put32(mem_image, P_PIB, P_PI);
    /* sis_extab_t2's two entries, which `hbox.effe` pointed at
     * P_M8 for. sis_extents reads the table from the map. */
    put32(mem_image, SIS_EXTAB_T2_ADDR, P_M8R);
    put32(mem_image, SIS_EXTAB_T2_ADDR + 4u, P_M8R);
    put16(mem_image, P_M8R + 0x0Cu, 0x20);
    put16(mem_image, P_M8R + 0x10u, 0x30);
    put16(mem_image, P_M8R + 0x14u, 0x40);
    put32(mem_image, Z_LVL, Z_LV0);
    mem_image[Z_PTR] = 0x11;
    mem_image[Z_PTR + 1u] = 0x00;
    put32(mem_image, Z_PIB, Z_PI);
    put32(mem_image, Z_SEQ, Z_SEQREC);
    mem_image[Z_SEQREC] = 0xFF;
    mem_image[Z_SEQREC + 1u] = 0;
    mem_image[Z_SEQREC + 2u] = 0;
    mem_image[Z_SEQREC + 3u] = 0;
    put32(mem_image, Z_M10, Z_M10R);
    put32(mem_image, Z_M10 + 4u, Z_M10R);
    put16(mem_image, Z_M10R + 0x0Cu, 0x20);
    put16(mem_image, Z_M10R + 0x10u, 0x30);
    put16(mem_image, Z_M10R + 0x14u, 0x40);
    put32(mem_image, Z_M10R + 0x58u, Z_M10C);
    put32(mem_image, Z_M10C, 0xFFFFFFFFul);
    mem_image[Z_SQ] = 0xFF;
    for (k = 0; k < H_N; k++)
        put32(mem_image,
              D_PTAB + (uint32_t)k * 4u,
              D_REC + (uint32_t)(k % D_N) * D_STRIDE);
    /* The two transition tables are gone from here for the same reason
     * they left base_dfa: fill_qtables declares them and fill_144e4
     * hands them over, so staging them would write bytes nothing reads.
     * Each q vector still names its one entry, through put_qdrive. */
    for (i = 0; i < 16; i++) {
        put16(mem_image, Q_18T0 + i * 2u, grid[i]);
        put16(mem_image, Q_18T1 + i * 2u, st1[i]);
        put16(mem_image, Q_18T2 + i * 2u, st2[i]);
    }
    /* CLEAR THE ARRAY FIRST. N_REC and Q_18R are the SAME nine records
     * now - both are $401890, which is what they always stood for - so
     * whichever block stages second used to be writing a private copy
     * and is now writing over the other's. The same shape as the four
     * display queues: a fixture cannot own an array the routine
     * reaches by itself. Each block stages the whole array it needs. */
    memset(mem_image + Q_18R, 0, (size_t)9u * Q_18STRIDE);
    for (k = 0; k < 9; k++) {
        uint32_t r = Q_18R + (uint32_t)k * Q_18STRIDE;

        mem_image[r + 0x19u] = Q_ID;
        put32(mem_image, Q_18M + (uint32_t)k * 4u, Q_18H);
        put32(mem_image, Q_18BT + (uint32_t)k * 4u, Q_18BOX);
    }
    put16(mem_image, Q_18H + 0x0Cu, 0x0010u);
    put16(mem_image, Q_18H + 0x10u, 0x0020u);
    put16(mem_image, Q_18H + 0x14u, 0x0030u);
    put32(mem_image, Q_18H + 0x3Au, Q_18BP);
    put32(mem_image, Q_18BP, Q_18BP);
    mem_image[Q_18BP + 4u] = 2;
    mem_image[Q_18BP + 5u] = 3;
    mem_image[Q_18BP + 6u] = 4;
    mem_image[Q_18BP + 7u] = 5;
    put16(mem_image, Q_18BOX, 0xFC18u);
    put16(mem_image, Q_18BOX + 2u, 0xFC18u);
    put16(mem_image, Q_18BOX + 4u, 0xFC18u);
    put16(mem_image, Q_18BOX + 6u, 0x03E8u);
    put16(mem_image, Q_18BOX + 8u, 0x03E8u);
    put16(mem_image, Q_18BOX + 10u, 0x03E8u);
    for (i = 0; i < 0x10u; i++)
        mem_image[Q_Q + i] = 0xFFu;
    for (i = 0; i < 0xE0u; i++)
        mem_image[Q_SPAWN + i] = 0;
    put32(mem_image, Q_GTAB, Q_GTERM);
    put32(mem_image, Q_GTAB + 4u, Q_GTERM);
    put32(mem_image, Q_GTAB + 8u, Q_GTERM);
    put32(mem_image, Q_GTAB + 12u, Q_GTERM);
    put32(mem_image, Q_GTAB + 16u, Q_GTERM);
    put32(mem_image, Q_GTAB + 20u, Q_GTERM);
    put32(mem_image, Q_GTAB + 24u, Q_GTERM);
    put32(mem_image, Q_GTAB + 28u, Q_GTERM);
    mem_image[Q_GTERM] = 0xFF;
    put16(mem_image, Q_GRAND, Q_SEED);
    put32(mem_image, Q_PTR474, Q_PIB);
    put16(mem_image, Q_PIB + 0x10u, 0);
    put16(mem_image, Q_PIB + 0x18u, 0);
    put16(mem_image, Q_LVL, 0);
    mem_image[Q_FLAG] = 0;
    mem_image[Q_GQ] = 0xFF;
    put32(mem_image, Q_GT1, 0);
    put32(mem_image, Q_QPUSH, Q_QPUSHQ);
    for (i = 0; i < 8; i++)
        mem_image[Q_QPUSHQ + i] = 0xFF;
}

/* THE FIXTURE'S OWN SPAWN LISTS, AS C. These were six staged bytes at
 * Q_DLV plus a long written over $1DEC0 + 3 * 4; the walk takes its
 * tables as parameters now, so the fixture declares them instead.
 *
 * File scope because fill_144e4 copies its context out by value: a local
 * would be gone before sis_144e4 read it. One list is all any q vector
 * arms, and it goes at the level fill_144e4 was handed - the vectors
 * that used to write $1DEC0 + 12 run level 3 and the ones that wrote
 * $1DEC0 + 16 run level 4. Every other level gets a terminator.
 *
 * THIS ALSO KILLED AN ORDER DEPENDENCY. One of the vectors never wrote
 * the directory entry itself and ran on the one a previous vector had
 * left at $1DEC0 + 12. fill_144e4 wires the list at the level it was
 * given, so each vector now stands alone. */
static struct sis_script_entry q_list[2];
static struct sis_script_entry q_lvx[1];
static const struct sis_script_entry *q_levels[SIS_SCRIPT_LEVELS];
static const uint16_t *q_subs[SIS_SCRIPT_SUBTABS][SIS_SCRIPT_SUBTAB_LEN];

static void put_qdrive(unsigned int b0, unsigned int b1, uint32_t ptr)
{
    /* SIS_AT reads sis_host_image, and a vector may call this before
     * fill_144e4 has pointed it at the staged image. */
    sis_host_image = mem_image;
    q_list[0].lo = (uint8_t)b0;
    q_list[0].hi = (uint8_t)b1;
    q_list[0].script =
        ptr ? (const uint16_t *)(const void *)SIS_AT(ptr) : NULL;
    q_list[1].lo = SIS_SCRIPT_END;
    q_list[1].hi = SIS_SCRIPT_END;
    q_list[1].script = NULL;
}

/* The four-by-four the base used to write at $1DED8, and the six-entry
 * directory, both as C. Called from fill_144e4 so every run_qcy and
 * every round-prep run gets them. */
static void fill_qtables(unsigned int level)
{
    unsigned int s;
    unsigned int j;

    sis_host_image = mem_image;
    q_lvx[0].lo = SIS_SCRIPT_END;
    q_lvx[0].hi = SIS_SCRIPT_END;
    q_lvx[0].script = NULL;
    for (s = 0; s < SIS_SCRIPT_LEVELS; s++)
        q_levels[s] = q_lvx;
    if (level < SIS_SCRIPT_LEVELS)
        q_levels[level] = q_list;
    for (s = 0; s < SIS_SCRIPT_SUBTABS; s++)
        for (j = 0; j < SIS_SCRIPT_SUBTAB_LEN; j++)
            q_subs[s][j] = (const uint16_t *)(const void *)SIS_AT(
                0x6000u + s * 0x100u + j);
}

/* The $144E4 context, shared by run_qcy and the round-prep
 * fixture below. $144E4 chases every one of these, so neither
 * caller can get away with a zeroed struct. */
/* NO CLASS PAIR ANY MORE: all three sub-contexts take it as an
 * argument now, so there is nothing here to put it in. */
static void fill_144e4(struct sis_144e4 *tp, unsigned int level)
{
    struct sis_144e4 t;

    memset(&t, 0, sizeof t);
    sis_host_image = mem_image;
    t.marb.lvl_tab = P_LVL;
    t.marb.lvl_idx = Q_LVL;
    t.marb.free_tab = V_TAB;
    t.marb.marb_base = V_BASE;
    /* NO c1/c2 HERE ANY MORE. Setting them was what hid the bug:
     * sis_144e4 computes the pair and now passes it, where before
     * only this fixture ever filled the context fields. */
    t.marb.rsp = &q_rsp_m;
    t.foe.lvl_tab = Z_LVL;
    t.foe.lvl_idx = Q_LVL;
    t.foe.free_tab = J_TAB;
    t.foe.foe_base = J_BASE;
    t.foe.seq_addr = Z_SEQ;
    t.foe.rsp = &q_rsp_f;
    t.foe.pack = &q_pk_f;
    t.foe.unq = Z_KQ;
    t.foe.unt1 = Z_KT1;
    t.acid.rec = Y_BASE;
    t.acid.lvl_tab = Q_GTAB;
    t.acid.lvl_idx = Q_LVL;
    t.acid.randcell = Q_GRAND;
    t.acid.t62 = Q_GTERM;
    t.acid.t66 = Q_GTERM;
    t.acid.t6a = Q_GTERM;
    t.acid.t82 = Q_GTERM;
    t.acid.ground = &q_rsp_g;
    t.acid.unq = Q_GQ;
    t.acid.unt1 = Q_GT1;
    /* .drive is gone with sis_transplant's context; only the level
     * still needs placing, and it goes in the map's cell. drive's
     * four recctl cells went the same way earlier. */
    put16(mem_image, SIS_LEVEL_ADDR, (uint16_t)level);
    /* The spawn lists the transition planter walks, which used to be
     * two staged tables it found by address. */
    fill_qtables(level);
    t.levels = q_levels;
    t.subs = (const uint16_t *const (*)[SIS_SCRIPT_SUBTAB_LEN])q_subs;
    t.seed.rec = Q_18R;
    t.seed.randcell = Q_GRAND;
    /* No `.foe`: sis_18ffa never read that member. */
    sis_host_image = mem_image;
    t.clear.base_addr = N_REC;
    t.qpush_qc = Q_QPUSH;
    t.qpush_cap = Q_QPUSHQ + 7u;
    t.ptr474 = Q_PTR474;
    t.lvl = Q_LVL;
    t.flag762 = Q_FLAG;
    *tp = t;
}

/* THE CLASS PAIR IS GONE FROM HERE TOO. It used to be passed
 * alongside p1 and p2, which is what sis_144e4 DERIVES it from, so
 * the caller was stating the same fact twice. Only the derivation
 * reaches the spawners now. */
static void run_qcy(int p1, int p2, unsigned int level)
{
    struct sis_144e4 t;

    fill_144e4(&t, level);
    sis_144e4(p1, p2, &t);
}

/* ----------------------------------------------------------------
 * $10504's first half, src/round.c.
 *
 * The leaves are each tested above, so they are staged as cheaply
 * as they can safely be - $144E4 needs the full context, which
 * fill_144e4 supplies, and the rest get valid addresses over the
 * zeroed region at RP_SCRATCH. The assertions cover only what
 * $1050C to $1079C does itself, through the four things visible
 * from outside: the cells it writes, the staged blit record, the
 * leaf contexts this fixture owns (sis_curseed's param and
 * sis_lvltable's level, which the driver fills before each call),
 * and the frame counter, which counts every $28DEA.
 *
 * The frame count is the sharpest. A quiet round waits four times
 * before the scroll-in and then once per step, and the schedule is
 * fixed: from -$F0, four pixels a frame while the word is under
 * -$20 and two from there on - 52 steps then 16. So 72 waits, and
 * any change to the schedule moves that number.
 */
#define RP_W394 0x7000u
#define RP_W396 0x7002u
#define RP_W390 0x7004u
#define RP_F39A 0x7006u
#define RP_F39C 0x7007u
#define RP_W000 0x7008u
#define RP_W002 0x700Au
#define RP_F006 0x700Cu
#define RP_F008 0x700Du
#define RP_F00A 0x700Eu
#define RP_F75C 0x700Fu
#define RP_F75E 0x7010u
#define RP_F760 0x7011u
#define RP_F762 0x7012u
#define RP_F76A 0x7013u
#define RP_W768 0x7014u
#define RP_L970 0x7018u
#define RP_L974 0x701Cu
#define RP_L978 0x7020u
#define RP_L408 0x7024u
#define RP_L40C 0x7028u
#define RP_W45C 0x702Cu
#define RP_F45E 0x702Eu
#define RP_F460 0x702Fu
#define RP_L97C 0x7030u
#define RP_SND7A 0x7034u
#define RP_SLOTS 0x7040u
#define RP_STRIDE 0xE2u
#define RP_B0 0x7260u
#define RP_B1 0x7268u
#define RP_B2 0x7270u
#define RP_B3 0x7278u
#define RP_SCRATCH 0x7300u
#define RP_SWDESC 0x73A0u
#define RP_SWXTAB 0x73C0u
#define RP_SNDDIS 0x73F0u
#define RP_SNDLATCH 0x73F2u

static volatile uint8_t r_tick;
static volatile uint8_t r_counter;
static int r_stop;

static struct bios_blit r_blit;
static struct bios_blit r_swblit;
static struct bios_blit r_scblit;
static struct sis_curseed r_cur;
/* r_lvl is gone with sis_lvltable's context. The level the driver
 * passes is witnessed by which slice gets copied - see run_round. */
/* No r_pal: sis_palclear takes nothing. */
static struct sis_wordcopy r_wcopy;
static struct sis_144e4 r_trans;
static struct sis_12fd0 r_helper;
static struct sis_13068 r_drive;
static struct sis_tilemem r_tiles;
static struct sis_upreq r_upreq;
static struct sis_setup r_setup;
static struct sis_bpage r_pages[2];
static struct sis_slotword r_sword;
static uint8_t r_qlist[8];
static uint16_t r_bcount;
static int r_d6;
static uint16_t r_play[0x800];
static uint16_t r_fa[256];
static uint16_t r_fe[256];
static uint16_t r_f6[256];
static int16_t r_ix[64];
static int16_t r_ib[256];


static void base_round(uint16_t menu, uint16_t count, uint16_t master)
{
    static const uint32_t bytes[] = {
        RP_F39A, RP_F39C, RP_F006, RP_F008, RP_F00A, RP_F75C, RP_F75E,
        RP_F760, RP_F762, RP_F76A, RP_F45E, RP_F460
    };
    static const uint32_t longs[] = {RP_L970, RP_L974, RP_L978, RP_L408};
    unsigned int i;

    /* Zeroed, not garbage-filled: the leaf contexts below point
     * into this region and would chase 0x5A5A5A5A as a pointer. */
    memset(mem_image + 0x7000, 0, 0x1000);
    for (i = 0; i < sizeof bytes / sizeof bytes[0]; i++)
        mem_image[bytes[i]] = 0x5A;
    for (i = 0; i < sizeof longs / sizeof longs[0]; i++)
        put32(mem_image, longs[i], 0xA5A5A5A5u);
    put16(mem_image, RP_W000, 0x5A5A);
    put16(mem_image, RP_W002, 0x5A5A);
    put16(mem_image, RP_W768, 0x5A5A);
    put16(mem_image, RP_W45C, 0x5A5A);
    put16(mem_image, RP_W394, menu);
    put16(mem_image, RP_W396, count);
    put16(mem_image, RP_W390, master);
    put32(mem_image, RP_L97C, 0x1000u);
    put32(mem_image, RP_SND7A, 0x00000008u);
    memset(&r_blit, 0, sizeof r_blit);
    memset(&r_swblit, 0, sizeof r_swblit);
    memset(&r_scblit, 0, sizeof r_scblit);
    r_tick = 0;
    r_counter = 0;
}

static void base_rleaves(void)
{
    memset(&r_wcopy, 0, sizeof r_wcopy);
    memset(&r_helper, 0, sizeof r_helper);
    memset(&r_tiles, 0, sizeof r_tiles);
    memset(&r_upreq, 0, sizeof r_upreq);
    memset(&r_setup, 0, sizeof r_setup);
    memset(&r_sword, 0, sizeof r_sword);
    memset(&r_cur, 0, sizeof r_cur);
    memset(r_pages, 0, sizeof r_pages);
    memset(r_qlist, 0xFF, sizeof r_qlist);
    memset(r_play, 0, sizeof r_play);
    fill_144e4(&r_trans, 1);
    fill_12fd0(&r_helper, &r_drive);
    fill_setup(&r_setup);
    sis_host_image = mem_image;
    r_wcopy.dst_addr = RP_SCRATCH;
    r_wcopy.src_addr = RP_SCRATCH;
    r_cur.b0_addr = RP_SCRATCH;
    r_cur.ae_addr = RP_SCRATCH + 2u;
    r_cur.c402_addr = RP_SCRATCH + 4u;
    r_cur.cf6_addr = RP_SCRATCH + 8u;
    r_cur.cfe_addr = RP_SCRATCH + 0x0Cu;
    r_cur.cfa_addr = RP_SCRATCH + 0x10u;
    r_cur.play_addr = RP_SCRATCH + 0x40u;
    /* $26B2A and $28624 get the same addresses run_lvl and
     * run_28624 use above, so they work on memory those fixtures
     * already stage. The driver's own assertions read neither. */
    /* $28624 reads its addresses in place, so the driver hands it
     * only the witness - its own record, so the slot-word count
     * stays clean. */
    r_tiles.tA = mem_image + RP_SCRATCH;
    r_tiles.tB = mem_image + RP_SCRATCH;
    r_upreq.rec = mem_image + RP_SCRATCH;
    r_upreq.recaddr = RP_SCRATCH;
    r_upreq.tail = r_play;
    /* $26F3E with an all-$FF queue ends its walk at once, so only
     * its own structural writes happen: the page word, the four
     * cursors and the index fill. Every table address still has to
     * be real for those. */
    /* idmap went with the field; the builder reads $1F0E2, which is
     * past the region base_mem clears and so stays calloc-zero - the
     * same zeros RP_SCRATCH gave it. */
    /* $286EE stages its own request and writes a descriptor, so
     * the slot loop is visible: one per player. */
    r_sword.desc = RP_SWDESC;
    r_sword.xtab = RP_SWXTAB;
    r_sword.stage = &r_swblit;
    r_pages[0].fa = r_fa;
    r_pages[0].fe = r_fe;
    r_pages[0].f6 = r_f6;
    r_pages[0].ix = r_ix;
    r_pages[0].ib = r_ib;
    r_pages[1] = r_pages[0];
}

/* File scope so the $10504 entry fixture can hand the same
 * context to it. */
static struct sis_round_prep rp_ctx;

static void run_round(uint16_t menu, uint16_t count, uint16_t master)
{
    struct sis_round_prep *tp = &rp_ctx;
    unsigned int k;

    /* $144E4 reads the records base_qcy stages, all of them below
     * $1000, so it goes first and the round cells at $7000 follow
     * untouched. */
    base_qcy();
    base_rleaves();
    base_round(menu, count, master);
    /* ZERO THE LEVEL POINTER TABLE, because base_mem cannot. It clears
     * only the first $8000 of an 11MB image, and the table sits at the
     * real $20534 - so a table staged by an earlier run_lvl PERSISTS
     * into this driver, and every sis_lvltable call here then copies
     * $C3 words through it. The round fixtures have always run with it
     * zeroed; this keeps that true no matter what ran before. */
    memset(mem_image + L_TAB, 0, (size_t)L_N * 4u);
    /* THEN ONE ENTRY AND A MARKER PER SLICE, which is the witness that
     * replaces `r_lvl.level`: that was a context FIELD and the level is
     * an argument now, so the only way to see which level the driver
     * passed is which SLICE got copied. Entry 0 alone is pointed at a
     * cell above the clear bound, so exactly one word lands somewhere
     * readable and the remaining $C2 go through the zeroed entries to
     * mem_image[0] - which is what this driver has always done with an
     * unstaged table. */
    put32(mem_image, L_TAB, L_DST);
    for (k = 0; k < 6u; k++)
        put16(mem_image, L_BASE + k * L_ST, (uint16_t)(0xA000u + k));
    memset(tp, 0, sizeof *tp);
    sis_host_image = mem_image;
    tp->at.w394 = RP_W394;
    tp->at.w396 = RP_W396;
    tp->at.w390 = RP_W390;
    tp->at.f39a = RP_F39A;
    tp->at.f39c = RP_F39C;
    tp->at.w000 = RP_W000;
    tp->at.w002 = RP_W002;
    tp->at.f006 = RP_F006;
    tp->at.f008 = RP_F008;
    tp->at.f00a = RP_F00A;
    tp->at.f75c = RP_F75C;
    tp->at.f75e = RP_F75E;
    tp->at.f760 = RP_F760;
    tp->at.f762 = RP_F762;
    tp->at.f76a = RP_F76A;
    tp->at.w768 = RP_W768;
    tp->at.l970 = RP_L970;
    tp->at.l974 = RP_L974;
    tp->at.l978 = RP_L978;
    tp->at.l408 = RP_L408;
    tp->at.l40c = RP_L40C;
    tp->at.w45c = RP_W45C;
    tp->at.f45e = RP_F45E;
    tp->at.f460 = RP_F460;
    tp->at.l97c = RP_L97C;
    tp->at.slots = RP_SLOTS;
    tp->at.snd7a = RP_SND7A;
    tp->banner.desc[0] = RP_B0;
    tp->banner.desc[1] = RP_B1;
    tp->banner.desc[2] = RP_B2;
    tp->banner.desc[3] = RP_B3;
    tp->banner.attr[0] = 0x1C00;
    tp->banner.attr[1] = 0x2000;
    tp->banner.attr[2] = 0x1C00;
    tp->banner.attr[3] = 0x2400;
    tp->tick = &r_tick;
    tp->counter = &r_counter;
    tp->blit = &r_blit;
    tp->wcopy = &r_wcopy;
    tp->trans = &r_trans;
    tp->helper = &r_helper;
    tp->play = r_play;
    tp->tiles = &r_tiles;
    tp->upreq = &r_upreq;
    tp->d6 = &r_d6;
    tp->setup = &r_setup;
    tp->pages = r_pages;
    tp->list = r_qlist;
    tp->count = &r_bcount;
    tp->opt_ae = 8;
    tp->cur = &r_cur;
    tp->score = &r_scblit;
    tp->sword = &r_sword;
    tp->snd_dis = RP_SNDDIS;
    tp->snd_latch = RP_SNDLATCH;
    sis_round_prep(tp);
}


/* $1079C to $10928, the continue countdown. The ROM's strings and
 * pens live in ROM, so the fixture places its own and checks the
 * side index picks the right pair. */
#define RC_E0 0x7280u
#define RC_A4 0x7281u
#define RC_S0 0x7284u
#define RC_S1 0x728Cu
#define RC_XTAB 0x7294u
/* THE REAL TABLE. $1EFF6 is sis_extab_t1 and all thirteen of its
 * references are instruction operands, so there is no field to
 * point anywhere - staging at $7298 tested the port against
 * itself. */
#define RC_REC0 0x72A0u
#define RC_REC1 0x7320u

static struct sis_textblit r_text;
static struct bios_dereg r_dereg;
static struct bios_blit r_tblit;

static void base_cont(uint16_t count, uint8_t e0, uint8_t a4)
{
    unsigned int i;

    /* base_tf wipes the whole image through base_tb, so it has to
     * go before anything this function stages. */
    base_tf();
    memset(mem_image + 0x7280, 0, 0x140);
    put16(mem_image, RP_W396, count);
    put16(mem_image, RP_W390, 0);
    mem_image[RC_E0] = e0;
    mem_image[RC_A4] = a4;
    /* One column byte per side, and one record pointer per side. */
    mem_image[RC_XTAB] = 0x11;
    mem_image[RC_XTAB + 1u] = 0x22;
    put32(mem_image, SIS_EXTAB_T1_ADDR, RC_REC0);
    put32(mem_image, SIS_EXTAB_T1_ADDR + 4u, RC_REC1);
    /* The four table slots $2678 scans, with the two strings in
     * two of them so the erase is visible. */
    for (i = 0; i < 4u; i++) {
        put32(mem_image, BE_TAB + i * 4u, BE_D0 + 0x400u + i);
        mem_image[BE_FLAGS + i] = 0x77;
    }
    put32(mem_image, BE_TAB, RC_S0);
    put32(mem_image, BE_TAB + 4u, RC_S1);
    /* Both strings are one character, so the erase clears one
     * word and stops. */
    put32(mem_image, RC_S0 + 2u, BE_STR0);
    put32(mem_image, RC_S1 + 2u, BE_STR0);
    mem_image[BE_STR0] = 0x41;
    mem_image[BE_STR0 + 1u] = 0;
    memset(&r_tblit, 0, sizeof r_tblit);
    memset(&r_blit, 0, sizeof r_blit);
    memset(&r_swblit, 0, sizeof r_swblit);
    r_tick = 0;
    r_counter = 0;
}

static struct sis_round_cont rc_ctx;

static int run_cont(uint16_t count, uint8_t e0, uint8_t a4)
{
    struct sis_round_cont *tp = &rc_ctx;

    base_rleaves();
    base_cont(count, e0, a4);
    /* After base_cont, since base_be only fills $68xx and $69xx. */
    base_be(0, 4, 2);
    memset(&r_text, 0, sizeof r_text);
    r_text.desc = TB_DESC;
    r_text.stage = &r_tblit;
    memset(&r_dereg, 0, sizeof r_dereg);
    r_dereg.tab = BE_TAB;
    r_dereg.flags = BE_FLAGS;
    r_dereg.er.adv = BE_ADV;
    r_dereg.er.limit = BE_LIMIT;
    memset(tp, 0, sizeof *tp);
    sis_host_image = mem_image;
    tp->w396 = RP_W396;
    tp->w390 = RP_W390;
    tp->e0 = RC_E0;
    tp->a4 = RC_A4;
    tp->strings[0] = RC_S0;
    tp->strings[1] = RC_S1;
    tp->pens[0] = 0x2800;
    tp->pens[1] = 0x2C00;
    tp->xtab = RC_XTAB;
    tp->tick = &r_tick;
    tp->counter = &r_counter;
    tp->blit = &r_blit;
    tp->text = &r_text;
    tp->sword = &r_sword;
    tp->dereg = &r_dereg;
    return sis_round_continue(tp);
}


/* $10F00 to $10FCC, the tail. */
#define RT_F3F0 0x7400u
#define RT_E0 0x7401u
#define RT_A4 0x7402u
#define RT_F460 0x7403u
#define RT_F76C 0x7404u
#define RT_F444 0x7405u
/* RT_DIS is a WORD: $158B0 tests both bytes, so the latch cannot
 * be RT_DIS+1 the way it once was here. */
#define RT_DIS 0x7406u
#define RT_LATCH 0x7408u
#define RT_SNDTAB 0x7410u

static uint16_t r_rstate;

static void base_tail(uint16_t menu, uint16_t count, uint8_t live0,
                      uint8_t live1)
{
    unsigned int i;

    base_tf();
    memset(mem_image + 0x7400, 0, 0x100);
    put16(mem_image, RP_W394, menu);
    put16(mem_image, RP_W396, count);
    mem_image[RT_F3F0] = 0x10;
    mem_image[RT_E0] = 0x5A;
    mem_image[RT_A4] = 0x5A;
    mem_image[RT_F460] = 0x5A;
    mem_image[RT_F76C] = 0x5A;
    mem_image[RT_F444] = 0x5A;
    mem_image[RT_LATCH] = 0x5A;
    /* A distinguishable id per level, low byte only. */
    for (i = 0; i < 8u; i++)
        put32(mem_image, RT_SNDTAB + i * 4u, 0xAA00u + i);
    memset(mem_image + RP_SLOTS, 0, (size_t)(2u * RP_STRIDE));
    mem_image[RP_SLOTS + 0x18u] = live0;
    mem_image[RP_SLOTS + RP_STRIDE + 0x18u] = live1;
    /* Garbage in every cell a live slot gets cleared. */
    for (i = 0; i < 2u; i++) {
        uint32_t s = RP_SLOTS + i * RP_STRIDE;

        mem_image[s + 0x6Eu] = 0x5A;
        mem_image[s + 0x1Au] = 0x5A;
        put32(mem_image, s, 0xA5A5A5A5u);
        put32(mem_image, s + 4u, 0xA5A5A5A5u);
    }
    memset(&r_swblit, 0, sizeof r_swblit);
    r_rstate = 0x1234;
}

static struct sis_round_tail rt_ctx;

static void run_tail(uint16_t menu, uint16_t count, uint8_t live0,
                     uint8_t live1)
{
    struct sis_round_tail *tp = &rt_ctx;

    base_rleaves();
    base_tail(menu, count, live0, live1);
    memset(tp, 0, sizeof *tp);
    sis_host_image = mem_image;
    tp->w394 = RP_W394;
    tp->w396 = RP_W396;
    tp->f3f0 = RT_F3F0;
    tp->e0 = RT_E0;
    tp->a4 = RT_A4;
    tp->f460 = RT_F460;
    tp->f76c = RT_F76C;
    tp->f444 = RT_F444;
    tp->sndtab = RT_SNDTAB;
    tp->slots = RP_SLOTS;
    tp->state = &r_rstate;
    tp->sword = &r_sword;
    tp->snd_dis = RT_DIS;
    tp->snd_latch = RT_LATCH;
    sis_round_tail(tp);
}


/* $10928 to $10AC0, the level banner and the bonus hand-out. The
 * three strings go into three of the four slots $2678 scans, so
 * the erase at the end says which three were blitted. */
#define RX_DC 0x7500u
#define RX_B0 0x7504u
#define RX_B1 0x750Cu
#define RX_T11E 0x7520u
#define RX_T136 0x7540u
#define RX_T16C 0x7560u
#define RX_T174 0x7570u
#define RX_S11E 0x7590u
#define RX_S136 0x7598u
#define RX_BONUS 0x75A0u
#define RX_BONUS2 0x75B0u
/* THE REAL TABLE. $1EFF6 is sis_extab_t1 and all thirteen of its
 * references are instruction operands, so there is no field to
 * point anywhere - staging at $75C0 tested the port against
 * itself. */
#define RX_REC0 0x75E0u
#define RX_REC1 0x7660u

static struct sis_round_text rx;

/* The text string links for one menu: its entry in each string
 * table, the four banner descriptors' string links, and the two
 * strings' own links. Every string is one character, so each erase
 * clears one word and stops. Split out of base_text so run_10504
 * can re-stage exactly these after run_round wipes the region,
 * without duplicating the addresses in two places. */
static void base_text_links(uint16_t menu)
{
    unsigned int i;

    /* One string per level in each table, at the menu word. */
    put32(mem_image, RX_T11E + (uint32_t)menu * 4u, RX_S11E);
    put32(mem_image, RX_T136 + (uint32_t)menu * 4u, RX_S136);
    for (i = 0; i < 4u; i++) {
        uint32_t s = RX_B0 + i * 8u;

        put32(mem_image, s + 2u, BE_STR0);
    }
    put32(mem_image, RX_S11E + 2u, BE_STR0);
    put32(mem_image, RX_S136 + 2u, BE_STR0);
}

static void base_text(uint16_t menu, uint16_t count, int8_t bonus,
                      uint8_t live1, uint16_t dc)
{
    unsigned int i;

    base_tf();
    memset(mem_image + 0x7500, 0, 0x280);
    put16(mem_image, RP_W394, menu);
    put16(mem_image, RP_W396, count);
    put16(mem_image, RP_W390, 0);
    /* The difficulty's low three bits pick a table byte, which
     * picks the long that points at the bonus row. Slot 1 of the
     * second table holds a DIFFERENT row, so a mask narrower than
     * three bits reads the wrong bonus and shows up. */
    put16(mem_image, RX_DC, dc);
    mem_image[RX_T16C + (dc & 7u)] = 1;
    mem_image[RX_T16C + 1u] = 2;
    put32(mem_image, RX_T174 + 4u, RX_BONUS);
    put32(mem_image, RX_T174 + 8u, RX_BONUS2);
    mem_image[RX_BONUS + menu] = (uint8_t)bonus;
    mem_image[RX_BONUS2 + menu] = 0;
    base_text_links(menu);
    put32(mem_image, SIS_EXTAB_T1_ADDR, RX_REC0);
    put32(mem_image, SIS_EXTAB_T1_ADDR + 4u, RX_REC1);
    mem_image[RX_REC0 + 0x18u] = 1;
    mem_image[RX_REC1 + 0x18u] = live1;
    mem_image[BE_STR0] = 0x41;
    mem_image[BE_STR0 + 1u] = 0;
    /* The four slots, with the three strings this case should
     * erase in the first three. */
    put32(mem_image, BE_TAB, menu >= 2u ? RX_B1 : RX_B0);
    put32(mem_image, BE_TAB + 4u, RX_S11E);
    put32(mem_image, BE_TAB + 8u, RX_S136);
    put32(mem_image, BE_TAB + 12u, BE_D0 + 0x600u);
    for (i = 0; i < 4u; i++)
        mem_image[BE_FLAGS + i] = 0x77;
    memset(&r_tblit, 0, sizeof r_tblit);
    memset(&r_blit, 0, sizeof r_blit);
    memset(&r_swblit, 0, sizeof r_swblit);
    r_tick = 0;
    r_counter = 0;
}

static void run_text(uint16_t menu, uint16_t count, int8_t bonus,
                     uint8_t live1, uint16_t dc)
{
    base_rleaves();
    base_text(menu, count, bonus, live1, dc);
    base_be(0, 4, 2);
    memset(&r_text, 0, sizeof r_text);
    r_text.desc = TB_DESC;
    r_text.stage = &r_tblit;
    memset(&r_dereg, 0, sizeof r_dereg);
    r_dereg.tab = BE_TAB;
    r_dereg.flags = BE_FLAGS;
    r_dereg.er.adv = BE_ADV;
    r_dereg.er.limit = BE_LIMIT;
    memset(&rx, 0, sizeof rx);
    sis_host_image = mem_image;
    rx.w394 = RP_W394;
    rx.w396 = RP_W396;
    rx.w390 = RP_W390;
    rx.dc = RX_DC;
    rx.banners[0] = RX_B0;
    rx.banners[1] = RX_B1;
    rx.battr = 0x3000;
    rx.tab11e = RX_T11E;
    rx.tab136 = RX_T136;
    rx.tab16c = RX_T16C;
    rx.tab174 = RX_T174;
    rx.tick = &r_tick;
    rx.counter = &r_counter;
    rx.blit = &r_blit;
    rx.text = &r_text;
    rx.sword = &r_sword;
    rx.dereg = &r_dereg;
    sis_round_text(&rx);
}


/* $10AC0 to $10F00, the two-player continue offer. */
#define RO_F398 0x7700u
#define RO_W39E 0x7702u
#define RO_F3A0 0x7704u
#define RO_F3A2 0x7705u
#define RO_F3AC 0x7706u
#define RO_W3EA 0x7708u
#define RO_DC 0x770Au
#define RO_W082 0x770Cu
/* THE REAL TABLE. $1EFF6 is sis_extab_t1 and all thirteen of its
 * references are instruction operands, so there is no field to
 * point anywhere - staging at $7710 tested the port against
 * itself. */
#define RO_REC0 0x7720u
#define RO_REC1 0x7760u
#define RO_BANNER 0x77A0u
#define RO_ROWS 0x77B0u
#define RO_SETS 0x7800u

static struct sis_round_offer ro;
static struct bios_state ro_bios;
/* $10D30 clears $4003AC before the wait, so a request bit can
 * only arrive DURING it - which on the board means an interrupt
 * and here means the feeder. ro_arm says after how many frames to
 * raise ro_bit; both survive base_offer, which clears the live
 * pair itself. */
static unsigned int ro_exit_at;
static unsigned int ro_arm;
static uint8_t ro_bit;
static uint8_t ro_live_bit;
/* The credit byte, applied inside base_offer: base_tf wipes
 * the whole image, so a case cannot stage it beforehand. */
static uint8_t ro_cred;
static uint16_t ro_score;
static int ro_raised;

/* The one feeder for every $10504 case. It supplies the VBLANK
 * ticks $28DEA spins on, and when a case has armed ro_exit_at it
 * also raises $4003AC bit 0 once enough frames have passed -
 * which is the offer loop's own way out, so a blink test can run
 * past frame 80 and still end deterministically. */
static void *ro_feeder(void *arg)
{
    struct timespec ts = {0, 50000};

    (void)arg;
    while (!r_stop) {
        nanosleep(&ts, 0);
        /* Once, not every tick. Re-raising bit 1 each frame would
         * mean the loop never reaches its bit-0 check. */
        if (!ro_raised && ro_exit_at != 0u && r_counter >= ro_exit_at) {
            mem_image[RO_F3AC] =
                (uint8_t)(mem_image[RO_F3AC] | ro_live_bit);
            ro_raised = 1;
        }
        r_tick = 1;
    }
    return 0;
}

/* live is a mask: bit 0 is the first slot, bit 1 the second. The
 * offer needs exactly one of them dead, so a mask of 3 is what
 * shuts that gate. */
static void base_offer(uint16_t menu, uint16_t count, uint8_t f398,
                       uint8_t live, uint8_t idx)
{
    unsigned int i;

    base_tf();
    memset(mem_image + 0x7700, 0, 0x200);
    put16(mem_image, RP_W394, menu);
    put16(mem_image, RP_W396, count);
    put16(mem_image, RP_W390, 0);
    mem_image[RO_F398] = f398;
    put16(mem_image, RO_W082, 0x5A5A);
    put16(mem_image, RO_W39E, 0x5A5A);
    mem_image[RO_F3A0] = 0x5A;
    mem_image[RO_F3A2] = 0x5A;
    put16(mem_image, RO_W3EA, 12);
    put16(mem_image, RO_DC, 0);
    memset(mem_image + RP_SLOTS, 0, (size_t)(2u * RP_STRIDE));
    mem_image[RP_SLOTS + 0x18u] = (uint8_t)(live & 1u);
    mem_image[RP_SLOTS + RP_STRIDE + 0x18u] =
        (uint8_t)((live >> 1) & 1u);
    mem_image[RP_SLOTS + 0x19u] = idx;
    mem_image[RP_SLOTS + RP_STRIDE + 0x19u] = idx;
    put32(mem_image, SIS_EXTAB_T1_ADDR, RO_REC0);
    put32(mem_image, SIS_EXTAB_T1_ADDR + 4u, RO_REC1);
    /* Nine row strings and two sets of five, every one of them a
     * single character so each erase clears one word. */
    for (i = 0; i < 9u; i++) {
        put32(mem_image, RO_ROWS + i * 8u + 2u, BE_STR0);
        mem_image[RO_ROWS + i * 8u] = 0;
    }
    for (i = 0; i < 10u; i++)
        put32(mem_image, RO_SETS + i * 8u + 2u, BE_STR0);
    put32(mem_image, RO_BANNER + 2u, BE_STR0);
    mem_image[BE_STR0] = 0x41;
    mem_image[BE_STR0 + 1u] = 0;
    /* The classifier's descriptor: a valid pair under the bound
     * answers (v & 3) + 1, so 2 units. */
    put32(mem_image, BS_CTL, BS_REC);
    mem_image[BS_REC + 0x0Au] = 0x01;
    mem_image[BS_REC + 0x0Bu] = 0xFE;
    mem_image[BS_CRED] = ro_cred;
    mem_image[BS_SPARE] = 0;
    put16(mem_image, RO_REC1 + 0x6Au, ro_score);
    put16(mem_image, RO_REC0 + 0x6Au, ro_score);
    memset(&r_blit, 0, sizeof r_blit);
    memset(&r_tblit, 0, sizeof r_tblit);
    r_tick = 0;
    r_counter = 0;
    ro_exit_at = 0;
    ro_live_bit = 0;
    ro_raised = 1;
}

static int run_offer(uint16_t menu, uint16_t count, uint8_t f398,
                     uint8_t live, uint8_t idx, uint8_t ac)
{
    unsigned int i;

    base_rleaves();
    base_offer(menu, count, f398, live, idx);
    base_be(0, 4, 2);
    /* base_be refills the video window, so the offer's own cells
     * go in after it. */
    /* ac is what the feeder will raise, not a pre-set value:
     * $10D30 would clear anything staged here. */
    mem_image[RO_F3AC] = 0;
    ro_bit = ac;
    ro_live_bit = ac;
    ro_exit_at = ro_arm != 0u ? ro_arm : 1u;
    ro_raised = 0;
    memset(&r_text, 0, sizeof r_text);
    r_text.desc = TB_DESC;
    r_text.stage = &r_tblit;
    memset(&r_dereg, 0, sizeof r_dereg);
    r_dereg.tab = BE_TAB;
    r_dereg.flags = BE_FLAGS;
    r_dereg.er.adv = BE_ADV;
    r_dereg.er.limit = BE_LIMIT;
    memset(&ro_bios, 0, sizeof ro_bios);
    ro_bios.ctl = BS_CTL;
    ro_bios.cred = BS_CRED;
    ro_bios.spare = BS_SPARE;
    ro_bios.ticks = BS_TICKS;
    ro_bios.stamp = BS_STAMP;
    ro_bios.flags = BS_FLAGS;
    memset(&ro, 0, sizeof ro);
    sis_host_image = mem_image;
    ro.w394 = RP_W394;
    ro.w396 = RP_W396;
    ro.w390 = RP_W390;
    ro.f398 = RO_F398;
    ro.w39e = RO_W39E;
    ro.f3a0 = RO_F3A0;
    ro.f3a2 = RO_F3A2;
    ro.f3ac = RO_F3AC;
    ro.w3ea = RO_W3EA;
    ro.dc = RO_DC;
    ro.slots = RP_SLOTS;
    ro.banner = RO_BANNER;
    for (i = 0; i < 9u; i++)
        ro.rows[i] = RO_ROWS + i * 8u;
    ro.cols[0] = 6;
    ro.cols[1] = 0x12;
    for (i = 0; i < 2u; i++) {
        uint32_t b = RO_SETS + i * 40u;

        ro.sets[i].prompt = b;
        ro.sets[i].afford = b + 8u;
        ro.sets[i].last = b + 16u;
        ro.sets[i].over = b + 24u;
        ro.sets[i].blank = b + 32u;
    }
    ro.tick = &r_tick;
    ro.counter = &r_counter;
    ro.blit = &r_blit;
    ro.text = &r_text;
    ro.dereg = &r_dereg;
    ro.bios = &ro_bios;
    ro.setup = &r_setup;
    ro.snd_dis = RT_DIS;
    ro.snd_latch = RT_LATCH;
    mem_image[RT_LATCH] = 0x5A;
    return sis_round_offer(&ro);
}


/* $10504 whole.
 *
 * This fixture pins the DISPATCH and nothing else, which is its
 * whole job: each phase is tested on its own above. The staging
 * helpers wipe as they go - base_mem and base_tb clear the whole
 * image, base_round clears 0x7000-0x7FFF - so the final run sees
 * their cumulative state with run_round's wipe landing last. The
 * text links would not survive that wipe, which is why run_10504
 * re-stages them above. That is enough to tell the two paths
 * apart, since the level text alone costs over a hundred frames
 * whatever it is handed, and the tail's own writes land last and
 * so survive. */
static struct sis_10504 re;

static void run_10504(uint16_t master)
{
    /* Each phase's own staging, in call order, so the later ones
     * win where the regions overlap. */
    ro_cred = 50;
    ro_arm = 0;
    run_offer(2, 2, 1, 2, 0, 2);
    run_text(2, 2, 0, 0, 3);
    run_cont(2, 2, 0);
    run_tail(2, 2, 1, 1);
    run_round(2, 2, master);
    /* run_round zeroes 0x7000-0x7FFF, which wipes the text tables
     * run_text staged above. Without them the level text reads
     * entry 0 and deregisters descriptor 0, whose erase walks
     * whatever stale byte sits at mem[0] and writes past the
     * image - a silent scribble or a fault depending on the link
     * layout, so old passes were luck. Re-stage the same links
     * base_text put there for this menu; everything else stays as
     * base_round left it, matching every run that passed before. */
    base_text_links(2);
    /* run_round left the prep's own cells staged; the fork reads
     * the same master word it did. */
    put16(mem_image, RP_W390, master);
    put16(mem_image, RO_W082, 0x5A5A);
    r_counter = 0;
    memset(&r_blit, 0, sizeof r_blit);
    ro_raised = 0;
    ro_live_bit = 2;
    ro_exit_at = 1;
    memset(&re, 0, sizeof re);
    sis_host_image = mem_image;
    re.w390 = RP_W390;
    re.w082 = RO_W082;
    re.prep = &rp_ctx;
    re.cont = &rc_ctx;
    re.text = &rx;
    re.offer = &ro;
    re.tail = &rt_ctx;
    sis_10504(&re);
}


int main(void)
{
    /* SPANS THE COLOUR RAM at $B00000, because sis_palclear takes no
       base any more and several paths here reach it. About 11MB,
       demand-paged, so the untouched middle costs nothing - and
       base_mem still zeroes only the low MEM_IMAGE_SIZE, so the
       per-test cost is what it always was. */
    mem_image = calloc(SIS_PALETTE_ADDR + SIS_PALETTE_LEN + 8u, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem_image;
    if (mem_image == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    base_mem(1);
    run_setup();
    /* THE TILE PAIR AT THE ADDRESSES THE ROM WRITES, AND THE ASSERTION
     * HAD TO CHANGE WITH THEM. These two read $604 and $606 - the
     * fixture's own HI_ADDR and LO_ADDR - and asserted 0xFFFF, the
     * invalidation $25A3A and $25A40 write. That held only because the
     * -1 went to the fixture's pair while the publish that follows it
     * went to $400696 and $400698: two addresses for one block, so the
     * marker was never overwritten and the check could not see the
     * republish it was standing guard over.
     *
     * With one address space the pair holds the LAST live slot's tile.
     * s2 sits at $14 on both axes and $14 >> 3 is 2, so this is the
     * $1BAB2 call landing where the ROM puts it - which is what the
     * invalidation was for. */
    check(get16(mem_image, SIS_DISPBLOCK_ADDR +
                           SIS_DISP_AT(pub.tile_y)) == 2,
          "A accumulators");
    check(get16(mem_image, SIS_DISPBLOCK_ADDR +
                           SIS_DISP_AT(pub.tile_x)) == 2,
          "A accumulators-lo");
    check(memcmp(mem_image + SLOT_BASE + 0x0C,
                 "\x00\x04\x00\x00", 4) == 0, "A s0 position");
    check(memcmp(mem_image + SLOT_BASE + 0xE2 + 0x0C,
                 "\x00\x0C\x00\x00", 4) == 0, "A s1 position");
    check(memcmp(mem_image + SLOT_BASE + (size_t)(2u * 0xE2) + 0x0C,
                 "\x00\x14\x00\x00", 4) == 0, "A s2 position");
    check_region("A s0 basis-triplets", SLOT_BASE,
                 "100010000000f000e000f00000002000"
                 "1000f000e000f0000000100020000000"
                 "00000000000000000000000000000000"
                 "01060084025a00000084025a00000088"
                 "02580000008c025a", 0x48);
    check_region("A s1 triplets", SLOT_BASE + 0xE2,
                 "100010000000f000e000f00000002000"
                 "1000f000e000f0000000100020000000"
                 "00000000000000000000000000000000"
                 "01060084025200000084025200000088"
                 "02500000008c0252", 0x48);
    check_region("A s2 triplets", SLOT_BASE + 2u * 0xE2,
                 "100010000000f000e000f00000002000"
                 "1000f000e000f0000000100020000000"
                 "00000000000000000000000000000000"
                 "01060084024a00000084024a00000088"
                 "02480000008c024a", 0x48);
    check(mem_image[SLOT_BASE + 0x18] == 1, "A s0 live");
    check(mem_image[SLOT_BASE + 0x1C] == 0, "A s0 gate-skip");
    check(get16(mem_image + SLOT_BASE + 0x6A, 0) == 0, "A s0 timer");
    check(mem_image[SLOT_BASE + 0x6C] == 9, "A s0 mode9");
    check(mem_image[SLOT_BASE + 0x6E] == 0xFF, "A s0 mode-ff");
    check(mem_image[SLOT_BASE + 2u * 0xE2 + 0x18] == 1,
          "A s2 keep-path");
    check(mem_image[SLOT_BASE + 3u * 0xE2 + 0x18] == 0,
          "A s3 cleared");
    check(mem_image[SLOT_BASE + 3u * 0xE2 + 0x19] == 9,
          "A s3 untouched");
    check(slots[0].type == 1 && slots[0].index == 0, "A spawn0");
    check(slots[1].type == 1 && slots[1].index == 5, "A spawn1");
    check(slots[2].type == 1 && slots[2].index == 7, "A spawn2");
    /* Identical extents overlap, so each later spawn sorts to the
     * front; slot claims still go 0, 1, 2 in call order. */
    check(list[0] == 2 && list[1] == 1 && list[2] == 0 &&
          list[3] == SIS_OLIST_END, "A spawn order");

    base_mem(3);
    run_setup();
    check(mem_image[SLOT_BASE + 0x58] == 0x17, "B s0 flavor");
    check(mem_image[SLOT_BASE + 0x59] == 0xFF, "B s0 flavor-ff");
    check(mem_image[SLOT_BASE + 0xE2 + 0x58] == 0x18, "B s1 flavor");
    check(mem_image[SLOT_BASE + 2u * 0xE2 + 0x58] == 0x18,
          "B s2 flavor");

    /* $10456 slot reset, vectors from
     * tests/models/setup_model.py; mem aliases the image. */
    {
        const uint8_t *mem = mem_image;

        /* generated by tests/models/setup_model.py */
        /* R0: count 0, opt 0 */
        base_reset(0, 0);
        run_reset();
        check((get32(mem, R_SLOT + 0xBC) == 0), "r0 s0 bc");
        check((get16(mem, R_SLOT + 0xD2) == 0), "r0 s0 d2");
        check((mem[R_SLOT + 0x19] == 0), "r0 s0 idx");
        check((mem[R_SLOT + 0x18] == 0), "r0 s0 st");
        check((mem[R_SLOT + 0x1A] == 0x5A), "r0 s0 mode");
        check((get32(mem, R_SLOT + 0xE2u + 0xBC) == 0), "r0 s1 bc");
        check((get16(mem, R_SLOT + 0xE2u + 0xD2) == 0), "r0 s1 d2");
        check((mem[R_SLOT + 0xE2u + 0x19] == 1), "r0 s1 idx");
        check((mem[R_SLOT + 0xE2u + 0x18] == 0), "r0 s1 st");
        check((mem[R_SLOT + 0xE2u + 0x1A] == 0x5A), "r0 s1 mode");
        check((mem[R_MODE] == 0), "r0 mode");
        check((mem[R_A4] == 0xFF), "r0 a4");
        check((mem[R_BA] == 0), "r0 ba");
        check((mem[R_E0] == 0), "r0 e0");
        check((get32(mem, R_W10) == 0), "r0 w10");
        check((mem[R_E8] == 1), "r0 e8");
        check((mem[R_C54] == 0), "r0 c54");
        check((mem[R_C56] == 0), "r0 c56");
        check((mem[R_C58] == 0), "r0 c58");
        check((mem[R_TAB + 0xA] == 0xFF), "r0 tab0");
        check((mem[R_TAB + 0xA + 12] == 0xFF), "r0 tab1");
        /* R1: count 2, opt 0x30 */
        base_reset(2, 0x30);
        run_reset();
        check((get32(mem, R_SLOT + 0xBC) == 0), "r1 s0 bc");
        check((get16(mem, R_SLOT + 0xD2) == 0), "r1 s0 d2");
        check((mem[R_SLOT + 0x19] == 0), "r1 s0 idx");
        check((mem[R_SLOT + 0x18] == 3), "r1 s0 st");
        check((mem[R_SLOT + 0x1A] == 6), "r1 s0 mode");
        check((get32(mem, R_SLOT + 0xE2u + 0xBC) == 0), "r1 s1 bc");
        check((get16(mem, R_SLOT + 0xE2u + 0xD2) == 0), "r1 s1 d2");
        check((mem[R_SLOT + 0xE2u + 0x19] == 1), "r1 s1 idx");
        check((mem[R_SLOT + 0xE2u + 0x18] == 3), "r1 s1 st");
        check((mem[R_SLOT + 0xE2u + 0x1A] == 6), "r1 s1 mode");
        check((mem[R_MODE] == 0x30), "r1 mode");
        check((mem[R_A4] == 0xFF), "r1 a4");
        check((mem[R_BA] == 0), "r1 ba");
        check((mem[R_E0] == 0), "r1 e0");
        check((get32(mem, R_W10) == 0), "r1 w10");
        check((mem[R_E8] == 1), "r1 e8");
        check((mem[R_C54] == 0), "r1 c54");
        check((mem[R_C56] == 0), "r1 c56");
        check((mem[R_C58] == 0), "r1 c58");
        check((mem[R_TAB + 0xA] == 0xFF), "r1 tab0");
        check((mem[R_TAB + 0xA + 12] == 0xFF), "r1 tab1");
        /* R2: count 1, opt 0xFF */
        base_reset(1, 0xFF);
        run_reset();
        check((get32(mem, R_SLOT + 0xBC) == 0), "r2 s0 bc");
        check((get16(mem, R_SLOT + 0xD2) == 0), "r2 s0 d2");
        check((mem[R_SLOT + 0x19] == 0), "r2 s0 idx");
        check((mem[R_SLOT + 0x18] == 3), "r2 s0 st");
        check((mem[R_SLOT + 0x1A] == 6), "r2 s0 mode");
        check((get32(mem, R_SLOT + 0xE2u + 0xBC) == 0), "r2 s1 bc");
        check((get16(mem, R_SLOT + 0xE2u + 0xD2) == 0), "r2 s1 d2");
        check((mem[R_SLOT + 0xE2u + 0x19] == 1), "r2 s1 idx");
        check((mem[R_SLOT + 0xE2u + 0x18] == 0), "r2 s1 st");
        check((mem[R_SLOT + 0xE2u + 0x1A] == 0x5A), "r2 s1 mode");
        check((mem[R_MODE] == 0x30), "r2 mode");
        check((mem[R_A4] == 0xFF), "r2 a4");
        check((mem[R_BA] == 0), "r2 ba");
        check((mem[R_E0] == 0), "r2 e0");
        check((get32(mem, R_W10) == 0), "r2 w10");
        check((mem[R_E8] == 1), "r2 e8");
        check((mem[R_C54] == 0), "r2 c54");
        check((mem[R_C56] == 0), "r2 c56");
        check((mem[R_C58] == 0), "r2 c58");
        check((mem[R_TAB + 0xA] == 0xFF), "r2 tab0");
        check((mem[R_TAB + 0xA + 12] == 0xFF), "r2 tab1");
        /* R3: count -1, opt 0xC0 */
        base_reset(0xFFFF, 0xC0);
        run_reset();
        check((get32(mem, R_SLOT + 0xBC) == 0), "r3 s0 bc");
        check((get16(mem, R_SLOT + 0xD2) == 0), "r3 s0 d2");
        check((mem[R_SLOT + 0x19] == 0), "r3 s0 idx");
        check((mem[R_SLOT + 0x18] == 0), "r3 s0 st");
        check((mem[R_SLOT + 0x1A] == 0x5A), "r3 s0 mode");
        check((get32(mem, R_SLOT + 0xE2u + 0xBC) == 0), "r3 s1 bc");
        check((get16(mem, R_SLOT + 0xE2u + 0xD2) == 0), "r3 s1 d2");
        check((mem[R_SLOT + 0xE2u + 0x19] == 1), "r3 s1 idx");
        check((mem[R_SLOT + 0xE2u + 0x18] == 0), "r3 s1 st");
        check((mem[R_SLOT + 0xE2u + 0x1A] == 0x5A), "r3 s1 mode");
        check((mem[R_MODE] == 0), "r3 mode");
        check((mem[R_A4] == 0xFF), "r3 a4");
        check((mem[R_BA] == 0), "r3 ba");
        check((mem[R_E0] == 0), "r3 e0");
        check((get32(mem, R_W10) == 0), "r3 w10");
        check((mem[R_E8] == 1), "r3 e8");
        check((mem[R_C54] == 0), "r3 c54");
        check((mem[R_C56] == 0), "r3 c56");
        check((mem[R_C58] == 0), "r3 c58");
        check((mem[R_TAB + 0xA] == 0xFF), "r3 tab0");
        check((mem[R_TAB + 0xA + 12] == 0xFF), "r3 tab1");
    }

    {
        const uint8_t *mem = mem_image;
        unsigned int i;
        unsigned int bad = 0;

        /* W0: 66-word copy */
        base_copy();
        run_copy();
        check((get16(mem, W_DST) == get16(mem, W_SRC)), "w0 first");
        check((get16(mem, W_DST + 65u * 2u) ==
               get16(mem, W_SRC + 65u * 2u)), "w0 last");
        for (i = 0; i < W_N; i++)
            if (get16(mem, W_DST + i * 2u) !=
                get16(mem, W_SRC + i * 2u))
                bad++;
        check((bad == 0), "w0 words");
        check((get16(mem, W_DST - 2u) == 0x5A5Au), "w0 lo-guard");
        check((get16(mem, W_DST + 66u * 2u) == 0x5A5Au),
              "w0 hi-guard");
    }

    {
        const uint8_t *mem = mem_image;
        unsigned int i;
        unsigned int bad = 0;

        /* P0: $200-long palette clear, at its real address */
        base_pal();
        run_pal();
        check((get32(mem, SIS_PALETTE_ADDR) == 0), "p0 first");
        check((get32(mem, SIS_PALETTE_ADDR + 256u * 4u) == 0), "p0 mid");
        check((get32(mem, SIS_PALETTE_ADDR + 511u * 4u) == 0), "p0 last");
        for (i = 0; i < P_N; i++)
            if (get32(mem, SIS_PALETTE_ADDR + i * 4u) != 0)
                bad++;
        check((bad == 0), "p0 longs");
        check((get32(mem, SIS_PALETTE_ADDR - 4u) == 0x5A5A5A5Au),
              "p0 lo-guard");
        check((get32(mem, SIS_PALETTE_ADDR + SIS_PALETTE_LEN) ==
               0x5A5A5A5Au),
              "p0 hi-guard");
    }

    /* F0: first free record */
    base_mem(1);
    base_scan(1, 2, 0);
    check((run_scan() == F_REC2), "f0 rec");

    /* F1: none free */
    base_mem(1);
    base_scan(1, 2, 3);
    check((run_scan() == -1), "f1 miss");

    /* G0: free record plants through sub 0 */
    base_mem(1);
    base_scan(1, 2, 0);
    run_plant(G_PTR);
    check((get32(mem_image, F_REC2 + 0x3Au) == G_PTR), "g0 ptr");
    check((mem_image[F_REC2 + 0x1A] == 3), "g0 mode");
    check((mem_image[F_REC2 + 0x18] == 1), "g0 status");

    /* G1: none free leaves the records alone */
    base_mem(1);
    base_scan(1, 2, 3);
    run_plant(G_PTR);
    check((get32(mem_image, F_REC + 0x3Au) == 0), "g1 ptr");
    check((mem_image[F_REC + 0x1A] == 0), "g1 mode");
    check((mem_image[F_REC + 0x18] == 1), "g1 status");

    /* V0: both clear, the later entry wins */
    base_mem(1);
    base_marb(0, 0);
    check((run_marb() == (int32_t)(V_BASE + V_STRIDE)), "v0 second");

    /* V1: first clear only */
    base_mem(1);
    base_marb(0, 1);
    check((run_marb() == (int32_t)V_BASE), "v1 first");

    /* V2: second clear only */
    base_mem(1);
    base_marb(1, 0);
    check((run_marb() == (int32_t)(V_BASE + V_STRIDE)), "v2 second");

    /* V3: none clear */
    base_mem(1);
    base_marb(1, 2);
    check((run_marb() == -1), "v3 miss");

    /* M0: first holder reports 1 */
    base_mem(1);
    base_mmatch(M_WANT);
    live_mheld(0, M_WANT);
    check((run_mmatch() == 1), "m0 hit");

    /* M1: second holder reports 1 */
    base_mem(1);
    base_mmatch(M_WANT);
    live_mheld(1, M_WANT);
    check((run_mmatch() == 1), "m1 hit");

    /* M2: live miss reports 0 */
    base_mem(1);
    base_mmatch(M_WANT);
    live_mheld(0, M_WANT + 1u);
    live_mheld(1, M_WANT + 2u);
    check((run_mmatch() == 0), "m2 miss");

    /* M3: dead match reports 0 */
    base_mem(1);
    base_mmatch(M_WANT);
    put32(mem_image, V_BASE + 0x72u, M_WANT);
    check((run_mmatch() == 0), "m3 dead");

    /* P0: plant and insert */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x10, 0x15, P_PTR, 0x07);
    mem_image[P_PTR] = 0x04;
    mem_image[P_PTR + 1u] = 0x05;
    base_marb(0, 0);
    mem_image[V_BASE + 0x19u] = 0;
    mem_image[V_BASE + V_STRIDE + 0x19u] = 1;
    mem_image[P_SQ] = 0xFF;
    run_place(0x16, 0x10);
    check((get32(mem_image, V_BASE + V_STRIDE + 0x6Eu) == P_PTR), "p0 hold");
    check((get16(mem_image, V_BASE + V_STRIDE + 0x76u) == 0x10), "p0 class");
    check((get32(mem_image, V_BASE + V_STRIDE + 0x0Cu) == 0x240000ul), "p0 pos");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 1), "p0 live");
    check((mem_image[V_BASE + V_STRIDE + 0x1Au] == 0x20), "p0 mode");
    check((get16(mem_image, V_BASE + V_STRIDE + 0x6Cu) == 0xFFFF), "p0 timer");
    check((get32(mem_image, V_BASE + V_STRIDE + 0x1Eu) == 0x90002Cul), "p0 pack");
    /* "p0 box" read the scratch box at P_SPX + 2 and is gone with the
     * address: the box is sis_spawnrec's own local now, unobservable
     * from outside exactly as the ROM's stack frame is. The extent it
     * computed still decides which queue slot wins, which "p0 spawn"
     * and "p0 queue" below assert. */
    check((mem_image[P_SSP] == 2), "p0 spawn");
    check((mem_image[P_SQ] == 0), "p0 queue");
    check((mem_image[V_BASE + 0x18] == 0), "p0 kept");
    check((get16(mem_image, P_DISP + 0x16u) == 4), "p0 tiles");

    /* P1: empty list, nothing planted */
    base_place();
    put16(mem_image, P_LIDX, 0);
    mem_image[P_LV0] = 0xFF;
    base_marb(0, 0);
    mem_image[P_SQ] = 0xFF;
    run_place(0x16, 0x10);
    check((mem_image[V_BASE + 0x18] == 0), "p1 dead0");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 0), "p1 dead1");
    check((mem_image[P_SSP] == 0), "p1 spawn");
    check((mem_image[P_SQ] == 0xFF), "p1 queue");

    /* P2: full table, sweep kills */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x10, 0x15, P_PTR, 0x07);
    base_marb(1, 1);
    put16(mem_image, V_BASE + 0x76u, 0x16);
    mem_image[V_BASE + 0x19u] = 5;
    put16(mem_image, V_BASE + V_STRIDE + 0x76u, 0x77);
    mem_image[V_BASE + V_STRIDE + 0x19u] = 6;
    mem_image[P_KQ] = 0;
    mem_image[P_KQ + 1u] = 0xFF;
    put32(mem_image, P_KT1, P_KE);
    mem_image[P_KE] = 2;
    mem_image[P_KE + 1u] = 5;
    run_place(0x16, 0x10);
    check((mem_image[V_BASE + 0x18] == 0), "p2 cleared");
    check((mem_image[P_KE] == 0), "p2 entry");
    check((mem_image[P_KQ] == 0xFF), "p2 queue");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 1), "p2 kept");
    check((mem_image[P_SSP] == 0), "p2 noplant");

    /* P3: held pointer, no plant */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x10, 0x15, P_PTR, 0x07);
    base_marb(1, 0);
    put32(mem_image, V_BASE + 0x72u, P_PTR);
    put16(mem_image, V_BASE + 0x76u, 0x77);
    put16(mem_image, V_BASE + V_STRIDE + 0x76u, 0x77);
    mem_image[P_SQ] = 0xFF;
    run_place(0x16, 0x10);
    check((mem_image[V_BASE + 0x18] == 1), "p3 kept");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 0), "p3 free");
    check((mem_image[P_SSP] == 0), "p3 noplant");

    /* P4: class miss, no plant */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x10, 0x15, P_PTR, 0x07);
    base_marb(0, 0);
    mem_image[P_SQ] = 0xFF;
    run_place(0x7F, 0x7E);
    check((mem_image[V_BASE + 0x18] == 0), "p4 dead0");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 0), "p4 dead1");
    check((mem_image[P_SSP] == 0), "p4 noplant");

    /* P5: held entry skipped, later plants */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x30, 0x31, P_PTR, 0x07);
    put_place(P_LV0 + 8u, 0x10, 0x15, P_PTR2, 0x07);
    mem_image[P_PTR2] = 0x06;
    mem_image[P_PTR2 + 1u] = 0x07;
    base_marb(1, 0);
    put32(mem_image, V_BASE + 0x72u, P_PTR);
    put16(mem_image, V_BASE + 0x76u, 0x77);
    put16(mem_image, V_BASE + V_STRIDE + 0x76u, 0x77);
    mem_image[V_BASE + V_STRIDE + 0x19u] = 1;
    mem_image[P_SQ] = 0xFF;
    run_place(0x16, 0x10);
    check((get32(mem_image, V_BASE + V_STRIDE + 0x6Eu) == P_PTR2), "p5 hold");
    check((get32(mem_image, V_BASE + V_STRIDE + 0x0Cu) == 0x340000ul), "p5 pos");
    check((get16(mem_image, V_BASE + V_STRIDE + 0x78u) == 0x15), "p5 bound");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 1), "p5 live");
    check((mem_image[V_BASE + 0x18] == 1), "p5 kept");
    check((get32(mem_image, V_BASE + 0x6Eu) == 0), "p5 noplant");

    /* P6: spawn full, plant stands */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x10, 0x15, P_PTR, 0x07);
    mem_image[P_PTR] = 0x04;
    mem_image[P_PTR + 1u] = 0x05;
    base_marb(0, 0);
    mem_image[V_BASE + 0x19u] = 0;
    mem_image[V_BASE + V_STRIDE + 0x19u] = 1;
    mem_image[P_SQ] = 0xFF;
    /* A FULL OLIST, which is what this case is about. It used to be
     * expressed by setting `spawn.send` to the base so the array had
     * no entries at all - a bound the ROM COMPUTES with `lea
     * (0x1b2,A4)`, so no machine can have it. All 31 records carry a
     * type byte here, which is the only way the scan runs out. */
    {
        unsigned int k;

        for (k = 0; k < SIS_OLIST_LEN / 0x0Eu; k++)
            mem_image[SIS_OLIST_ADDR + k * 0x0Eu] = 0x2C;
    }
    run_place(0x16, 0x10);
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 1), "p6 live");
    /* UNCHANGED, not zero: a dropped spawn leaves the record the
     * fill put there. */
    check((mem_image[P_SSP] == 0x2C), "p6 spawn");
    check((mem_image[P_SQ] == 0xFF), "p6 queue");

    /* P7: overlap stops, insert shifts */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x10, 0x15, P_PTR, 0x07);
    mem_image[P_PTR] = 0x04;
    mem_image[P_PTR + 1u] = 0x05;
    base_marb(0, 0);
    mem_image[V_BASE + 0x19u] = 0;
    mem_image[V_BASE + V_STRIDE + 0x19u] = 1;
    mem_image[P_SQ] = 0;
    mem_image[P_SQ + 1u] = 0xFF;
    base_overlap();
    mem_image[P_SSP] = 9;
    /* NO SECOND QUEUE WRITE. P_KQ is SIS_DLIST_ADDR and so is
     * P_SQ now, so `mem_image[P_KQ] = 0xFF` stood here setting the
     * byte the two lines above had just staged. */
    run_place(0x16, 0x10);
    check((mem_image[P_SQ] == 1), "p7 slot");
    check((mem_image[P_SQ + 1u] == 0), "p7 kept");
    check((mem_image[P_SSP] == 9), "p7 held");
    check((mem_image[P_SSP + 0x0Eu] == 2), "p7 spawn");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 1), "p7 live");

    /* P8: no overlap, no insert */
    base_place();
    put16(mem_image, P_LIDX, 0);
    put_place(P_LV0, 0x10, 0x15, P_PTR, 0x07);
    mem_image[P_PTR] = 0x04;
    mem_image[P_PTR + 1u] = 0x05;
    base_marb(0, 0);
    mem_image[V_BASE + 0x19u] = 0;
    mem_image[V_BASE + V_STRIDE + 0x19u] = 1;
    mem_image[P_SQ] = 0;
    mem_image[P_SQ + 1u] = 1;
    put32(mem_image, P_BT, P_M8R);
    put32(mem_image, P_BT + 4u, P_M8R);
    /* No second queue write: see P7. */
    run_place(0x16, 0x10);
    check((mem_image[P_SQ] == 0), "p8 q0");
    check((mem_image[P_SQ + 1u] == 1), "p8 q1");
    check((mem_image[P_SSP] == 0), "p8 spawn");
    check((mem_image[V_BASE + V_STRIDE + 0x18u] == 1), "p8 live");

    /* J0: all clear, the later entry wins */
    base_mem(1);
    base_foe(0, 0, 0, 0);
    check((run_foefree() == (int32_t)(J_BASE + 3u * J_STRIDE)), "j0 last");

    /* J1: first clear only */
    base_mem(1);
    base_foe(0, 1, 2, 3);
    check((run_foefree() == (int32_t)J_BASE), "j1 first");

    /* J2: none clear */
    base_mem(1);
    base_foe(1, 2, 3, 4);
    check((run_foefree() == -1), "j2 miss");

    /* J3: scattered clears, the last one wins */
    base_mem(1);
    base_foe(1, 0, 1, 0);
    check((run_foefree() == (int32_t)(J_BASE + 3u * J_STRIDE)), "j3 last");

    /* K0: first holder reports 1 */
    base_mem(1);
    base_fheld(J_WANT);
    live_fheld(0, J_WANT);
    check((run_fheld() == 1), "k0 hit");

    /* K1: last holder reports 1 */
    base_mem(1);
    base_fheld(J_WANT);
    live_fheld(3, J_WANT);
    check((run_fheld() == 1), "k1 hit");

    /* K2: live miss reports 0 */
    base_mem(1);
    base_fheld(J_WANT);
    live_fheld(0, J_WANT + 1u);
    live_fheld(1, J_WANT + 2u);
    live_fheld(2, J_WANT + 3u);
    live_fheld(3, J_WANT + 4u);
    check((run_fheld() == 0), "k2 miss");

    /* K3: dead match reports 0 */
    base_mem(1);
    base_fheld(J_WANT);
    put32(mem_image, J_BASE + 0x4Eu, J_WANT);
    live_fheld(2, J_WANT + 1u);
    check((run_fheld() == 0), "k3 dead");

    /* L0: first holder reports 1 */
    base_mem(1);
    base_acid(Y_WANT);
    live_acid(0, Y_WANT);
    check((run_acidheld() == 1), "l0 hit");

    /* L1: last holder reports 1 */
    base_mem(1);
    base_acid(Y_WANT);
    live_acid(6, Y_WANT);
    check((run_acidheld() == 1), "l1 hit");

    /* L2: live miss reports 0 */
    base_mem(1);
    base_acid(Y_WANT);
    live_acid(0, Y_WANT + 1u);
    live_acid(1, Y_WANT + 2u);
    live_acid(2, Y_WANT + 3u);
    live_acid(3, Y_WANT + 4u);
    live_acid(4, Y_WANT + 5u);
    live_acid(5, Y_WANT + 6u);
    live_acid(6, Y_WANT + 7u);
    check((run_acidheld() == 0), "l2 miss");

    /* L3: dead match reports 0 */
    base_mem(1);
    base_acid(Y_WANT);
    put32(mem_image, Y_BASE + 0x30u, Y_WANT);
    live_acid(3, Y_WANT + 1u);
    check((run_acidheld() == 0), "l3 dead");

    /* X0: all clear, the later entry wins */
    base_mem(1);
    base_acidfree(0, 0, 0, 0, 0, 0, 0);
    check((run_acidfree() == (int32_t)(Y_BASE + 6u * Y_STRIDE)), "x0 last");

    /* X1: first clear only */
    base_mem(1);
    base_acidfree(0, 1, 2, 3, 4, 5, 6);
    check((run_acidfree() == (int32_t)Y_BASE), "x1 first");

    /* X2: none clear */
    base_mem(1);
    base_acidfree(1, 2, 3, 4, 5, 6, 7);
    check((run_acidfree() == -1), "x2 miss");

    /* X3: scattered clears, the last one wins */
    base_mem(1);
    base_acidfree(1, 0, 1, 0, 1, 0, 1);
    check((run_acidfree() == (int32_t)(Y_BASE + 5u * Y_STRIDE)), "x3 last");

    /* A0: x-first step toward +x */
    base_mem(1);
    base_gstep();
    put32(mem_image, A_SLOT + 0x2Cu, A_REC);
    mem_image[A_REC] = 5;
    mem_image[A_REC + 1u] = 7;
    put16(mem_image, R_COUNT, 2);
    run_gstep();
    check((get32(mem_image, A_SLOT) == A_V8), "a0 vel");
    check((get32(mem_image, A_SLOT + 0x04u) == 0), "a0 still");
    check((get32(mem_image, A_SLOT + 0x3Eu) == A_FEA4), "a0 frame");
    check((get32(mem_image, A_SLOT + 0x3Au) == A_FEA4), "a0 link");
    check((mem_image[A_SLOT + 0x25u] == 2), "a0 kept");

    /* A1: y-first step toward +y with a player match */
    base_mem(1);
    base_gstep();
    put32(mem_image, A_SLOT, 1);
    put32(mem_image, A_SLOT + 0x2Cu, A_REC);
    mem_image[A_REC] = 3;
    mem_image[A_REC + 1u] = 9;
    mem_image[A_SLOT + 0x1Bu] = 6;
    put16(mem_image, R_COUNT, 2);
    mem_image[R_SLOT + 0x18u] = 1;
    mem_image[R_SLOT + 0x1Bu] = 6;
    run_gstep();
    check((get32(mem_image, A_SLOT) == 0), "a1 still");
    check((get32(mem_image, A_SLOT + 0x04u) == A_V8), "a1 vel");
    check((get32(mem_image, A_SLOT + 0x3Eu) == A_FEC4), "a1 frame");
    check((mem_image[A_SLOT + 0x25u] == 1), "a1 flag");

    /* A2: y-first step toward -y */
    base_mem(1);
    base_gstep();
    put32(mem_image, A_SLOT, 1);
    put32(mem_image, A_SLOT + 0x10u, 0x00480000ul);
    put32(mem_image, A_SLOT + 0x2Cu, A_REC);
    mem_image[A_REC] = 0;
    mem_image[A_REC + 1u] = 3;
    put16(mem_image, R_COUNT, 0);
    run_gstep();
    check((get32(mem_image, A_SLOT) == 0), "a2 still");
    check((get32(mem_image, A_SLOT + 0x04u) == A_VN8), "a2 vel");
    check((get32(mem_image, A_SLOT + 0x3Eu) == A_FEE4), "a2 frame");
    check((mem_image[A_SLOT + 0x25u] == 2), "a2 kept");

    /* A3: arrival steps nothing */
    base_mem(1);
    base_gstep();
    put32(mem_image, A_SLOT + 0x2Cu, A_REC);
    mem_image[A_SLOT + 0x1Bu] = 7;
    put16(mem_image, R_COUNT, 2);
    mem_image[R_SLOT + 0x18u] = 1;
    mem_image[R_SLOT + 0x1Bu] = 6;
    run_gstep();
    check((get32(mem_image, A_SLOT) == 0), "a3 zero");
    check((get32(mem_image, A_SLOT + 0x04u) == 0), "a3 still");
    check((get32(mem_image, A_SLOT + 0x3Eu) == A_FF24), "a3 frame");
    check((mem_image[A_SLOT + 0x25u] == 2), "a3 kept");

    /* GM0: arrival matches, advance fires, x-first step */
    base_mem(1);
    base_gmove();
    put32(mem_image, A_SLOT + 0x0Cu, 0x00C00000ul);
    put32(mem_image, A_SLOT + 0x10u, 0xFD600000ul);
    put32(mem_image, A_SLOT + 0x2Cu, A_REC);
    put32(mem_image, A_SLOT + 0x30u, A_TBL);
    mem_image[A_REC] = 24;
    mem_image[A_REC + 1u] = 0xAC;
    mem_image[A_REC + 2u] = 6;
    mem_image[A_REC2] = 3;
    mem_image[A_REC2 + 1u] = 4;
    put16(mem_image, R_COUNT, 0);
    run_gmove();
    check((get32(mem_image, A_SLOT + 0x2Cu) == A_REC2), "gm0 next");
    check((get32(mem_image, A_SLOT) == 0xFFF80000ul), "gm0 vel");
    check((get32(mem_image, A_SLOT + 0x04u) == 0), "gm0 still");
    check((get32(mem_image, A_SLOT + 0x3Eu) == 0x20F24u), "gm0 frame");
    check((get32(mem_image, A_SLOT + 0x3Au) == 0x20F24u), "gm0 link");

    /* GM1: x mismatch, no advance, x-first step at same record */
    base_mem(1);
    base_gmove();
    put32(mem_image, A_SLOT + 0x0Cu, 0x00C00000ul);
    put32(mem_image, A_SLOT + 0x10u, 0xFD600000ul);
    put32(mem_image, A_SLOT + 0x2Cu, A_REC);
    put32(mem_image, A_SLOT + 0x30u, A_TBL);
    mem_image[A_REC] = 25;
    mem_image[A_REC + 1u] = 0xAC;
    mem_image[A_REC + 2u] = 6;
    put16(mem_image, R_COUNT, 0);
    run_gmove();
    check((get32(mem_image, A_SLOT + 0x2Cu) == A_REC), "gm1 kept");
    check((get32(mem_image, A_SLOT) == 0x80000), "gm1 vel");
    check((get32(mem_image, A_SLOT + 0x04u) == 0), "gm1 still");
    check((get32(mem_image, A_SLOT + 0x3Eu) == 0x20EA4u), "gm1 frame");

    /* GM2: arrival matches with negative stride, y-first step */
    base_mem(1);
    base_gmove();
    put32(mem_image, A_SLOT, 1);
    put32(mem_image, A_SLOT + 0x0Cu, 0x00500000ul);
    put32(mem_image, A_SLOT + 0x10u, 0x00A00000ul);
    put32(mem_image, A_SLOT + 0x2Cu, A_REC);
    put32(mem_image, A_SLOT + 0x30u, A_TBL2);
    mem_image[A_REC] = 10;
    mem_image[A_REC + 1u] = 20;
    mem_image[A_REC + 2u] = 0xFE;
    mem_image[A_REC3] = 10;
    mem_image[A_REC3 + 1u] = 30;
    put16(mem_image, R_COUNT, 0);
    run_gmove();
    check((get32(mem_image, A_SLOT + 0x2Cu) == A_REC3), "gm2 next");
    check((get32(mem_image, A_SLOT) == 0), "gm2 still");
    check((get32(mem_image, A_SLOT + 0x04u) == 0x80000), "gm2 vel");
    check((get32(mem_image, A_SLOT + 0x3Eu) == 0x20EC4u), "gm2 frame");

    /* W0: zero-ground pack */
    base_mem(1);
    base_1778(0x24, 0x2C, 0, 0);
    run_1778();
    check((get32(mem_image, Q_SLOT + 0x28u) == 0x90002Cul), "w0 pack");
    /* The display pair is absolute now - $400690, which is DISPBLOCK
     * +$26 and the address every shipped closure's `g690` held. */
    check((get16(mem_image, SIS_DISPBLOCK_ADDR + 0x26u) == 0x24), "w0 pub");

    /* W1: wrapped hi pack */
    base_mem(1);
    base_1778(0x3FC, 0x04, 0, 0);
    run_1778();
    check((get32(mem_image, Q_SLOT + 0x28u) == 0xFC90FE54ul), "w1 pack");
    check((get16(mem_image, SIS_DISPBLOCK_ADDR + 0x26u) == 0x3FC), "w1 pub");

    /* W2: ground-fed pack */
    base_mem(1);
    base_1778(0x24, 0x2C, 0x00010000ul, 0x10);
    run_1778();
    check((get32(mem_image, Q_SLOT + 0x28u) == 0x90003Dul), "w2 pack");

    /* Z0: plant and insert */
    base_foeplace();
    put16(mem_image, Z_LIDX, 0);
    put_foe_entry(Z_LV0, 0x10, 0x15, Z_PTR, 0x07);
    base_foe(0, 0, 0, 0);
    mem_image[J_BASE + 3u * J_STRIDE + 0x19u] = 1;
    run_foeplace(0x16, 0x10);
    check((get32(mem_image, J_BASE + 3u * J_STRIDE + 0x4Au) == Z_PTR), "z0 hold");
    check((get16(mem_image, J_BASE + 3u * J_STRIDE + 0x52u) == 0x10), "z0 class");
    check((get32(mem_image, J_BASE + 3u * J_STRIDE + 0x0Cu) == 0x8C0000ul), "z0 pos");
    check((get16(mem_image, J_BASE + 3u * J_STRIDE + 0x54u) == 0x15), "z0 bound");
    check((mem_image[J_BASE + 3u * J_STRIDE + 0x18u] == 1), "z0 live");
    check((mem_image[J_BASE + 3u * J_STRIDE + 0x26u] == 1), "z0 cell");
    check((get32(mem_image, J_BASE + 3u * J_STRIDE + 0x58u) == Z_SEQ), "z0 seq");
    check((get32(mem_image, J_BASE + 3u * J_STRIDE + 0x28u) == 0xC), "z0 pack");
    /* "z0 box" is gone for "p0 box"'s reason: the scratch box is a
     * local now and no address observes it. "z0 spawn" and "z0 queue"
     * below still take the decision its extent drove. */
    check((mem_image[Z_SSP] == 4), "z0 spawn");
    check((mem_image[Z_SQ] == 0), "z0 queue");
    check((mem_image[J_BASE + 0x18] == 0), "z0 kept");
    check((get16(mem_image, Z_DISP + 0x16u) == 17), "z0 tiles");

    /* Z1: empty list, nothing planted */
    base_foeplace();
    put16(mem_image, Z_LIDX, 0);
    mem_image[Z_LV0] = 0xFF;
    base_foe(0, 0, 0, 0);
    run_foeplace(0x16, 0x10);
    check((mem_image[J_BASE + 0x18] == 0), "z1 dead0");
    check((mem_image[J_BASE + 3u * J_STRIDE + 0x18u] == 0), "z1 dead1");
    check((mem_image[Z_SSP] == 0), "z1 spawn");
    check((mem_image[Z_SQ] == 0xFF), "z1 queue");

    /* Z2: full table, sweep kills */
    base_foeplace();
    put16(mem_image, Z_LIDX, 0);
    put_foe_entry(Z_LV0, 0x10, 0x15, Z_PTR, 0x07);
    base_foe(1, 1, 1, 1);
    put16(mem_image, J_BASE + 0x52u, 0x16);
    mem_image[J_BASE + 0x19u] = 5;
    put16(mem_image, J_BASE + 3u * J_STRIDE + 0x52u, 0x77);
    mem_image[Z_KQ] = 0;
    mem_image[Z_KQ + 1u] = 0xFF;
    put32(mem_image, Z_KT1, Z_KE);
    mem_image[Z_KE] = 4;
    mem_image[Z_KE + 1u] = 5;
    run_foeplace(0x16, 0x10);
    check((mem_image[J_BASE + 0x18] == 0), "z2 cleared");
    check((mem_image[Z_KE] == 0), "z2 entry");
    check((mem_image[Z_KQ] == 0xFF), "z2 queue");
    check((mem_image[J_BASE + 3u * J_STRIDE + 0x18u] == 1), "z2 kept");
    check((mem_image[Z_SSP] == 0), "z2 noplant");

    /* Z3: held pointer, no plant */
    base_foeplace();
    put16(mem_image, Z_LIDX, 0);
    put_foe_entry(Z_LV0, 0x10, 0x15, Z_PTR, 0x07);
    base_foe(1, 0, 0, 0);
    put32(mem_image, J_BASE + 0x4Eu, Z_PTR);
    put16(mem_image, J_BASE + 0x52u, 0x77);
    run_foeplace(0x16, 0x10);
    check((mem_image[J_BASE + 0x18] == 1), "z3 kept");
    check((mem_image[J_BASE + 3u * J_STRIDE + 0x18u] == 0), "z3 free");
    check((mem_image[Z_SSP] == 0), "z3 noplant");

    /* Z4: class miss, no plant */
    base_foeplace();
    put16(mem_image, Z_LIDX, 0);
    put_foe_entry(Z_LV0, 0x10, 0x15, Z_PTR, 0x07);
    base_foe(0, 0, 0, 0);
    run_foeplace(0x7F, 0x7E);
    check((mem_image[J_BASE + 0x18] == 0), "z4 dead0");
    check((mem_image[J_BASE + 3u * J_STRIDE + 0x18u] == 0), "z4 dead1");
    check((mem_image[Z_SSP] == 0), "z4 noplant");

    /* Z5: held entry skipped, later plants */
    base_foeplace();
    put16(mem_image, Z_LIDX, 0);
    put_foe_entry(Z_LV0, 0x30, 0x31, Z_PTR, 0x07);
    put_foe_entry(Z_LV0 + 8u, 0x10, 0x15, Z_PTR2, 0x07);
    mem_image[Z_PTR2] = 0x11;
    mem_image[Z_PTR2 + 1u] = 0x00;
    base_foe(1, 0, 0, 0);
    put32(mem_image, J_BASE + 0x4Eu, Z_PTR);
    put16(mem_image, J_BASE + 0x52u, 0x77);
    mem_image[J_BASE + 3u * J_STRIDE + 0x19u] = 1;
    run_foeplace(0x16, 0x10);
    check((get32(mem_image, J_BASE + 3u * J_STRIDE + 0x4Eu) == Z_PTR2), "z5 hold");
    check((get32(mem_image, J_BASE + 3u * J_STRIDE + 0x0Cu) == 0x8C0000ul), "z5 pos");
    check((get16(mem_image, J_BASE + 3u * J_STRIDE + 0x52u) == 0x10), "z5 low");
    check((get16(mem_image, J_BASE + 3u * J_STRIDE + 0x54u) == 0x15), "z5 bound");
    check((mem_image[J_BASE + 3u * J_STRIDE + 0x18u] == 1), "z5 live");
    check((mem_image[J_BASE + 0x18] == 1), "z5 kept");
    check((get32(mem_image, J_BASE + 0x4Au) == 0), "z5 noplant");

    /* H0: state 0 skips the scan; drives still run */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        base_mem(1);
        base_drive(24);
        put16(mem_image, H_STATE, 0);
        put16(mem_image, H_COUNT, 2);
        mem_image[H_F75C] = 0;
        for (k = 0; k < 66u; k++)
            put16(mem_image, H_COPY_DST + k * 2u, 0xBBBB);
        run_helper();
        check((get16(mem, H_BASE + 24u * 0x56u + 0x1C) == 4),
              "h0 drive");
        check((mem[H_BASE + 0x18] == 0), "h0 dead");
        check((get32(mem, F_REC2 + 0x3Au) == 0), "h0 noplant");
        check((get16(mem, H_COPY_DST) == 0xBBBBu), "h0 nocopy");
    }

    /* H1: qualifying slot plants, copy runs, drives run */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        base_mem(1);
        base_drive(24);
        put16(mem_image, H_STATE, 2);
        put16(mem_image, H_COUNT, 2);
        mem_image[H_SLOT + 0x18] = 1;
        mem_image[H_SLOT + 0x1B] = 10;
        mem_image[H_F75E] = 1;
        mem_image[H_F75C] = 1;
        base_scan(1, 2, 0);
        for (k = 0; k < 66u; k++)
            put16(mem_image, H_COPY_SRC + k * 2u,
                  (uint16_t)(0x1000u + k));
        run_helper();
        check((get32(mem, F_REC2 + 0x3Au) == 0x1D854u), "h1 plant");
        check((get16(mem, H_COPY_DST) == 0x1000u), "h1 copy");
        check((get16(mem, H_BASE + 24u * 0x56u + 0x1C) == 4),
              "h1 drive");
    }

    /* H2: wrong class skips the plant, flag clear skips copy */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        base_mem(1);
        base_drive(24);
        put16(mem_image, H_STATE, 2);
        put16(mem_image, H_COUNT, 2);
        mem_image[H_SLOT + 0x18] = 1;
        mem_image[H_SLOT + 0x1B] = 5;
        mem_image[H_F75E] = 1;
        mem_image[H_F75C] = 0;
        base_scan(1, 2, 0);
        for (k = 0; k < 66u; k++)
            put16(mem_image, H_COPY_DST + k * 2u, 0xBBBB);
        run_helper();
        check((get32(mem, F_REC2 + 0x3Au) == 0), "h2 noplant");
        check((get16(mem, H_COPY_DST) == 0xBBBBu), "h2 nocopy");
        check((get16(mem, H_BASE + 24u * 0x56u + 0x1C) == 4),
              "h2 drive");
        t_12fd0_declined();
    }

    /* T0: ascending pattern copies all 32 words */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_tabcopy(0);
        run_tabcopy();
        for (k = 0; k < TB_N; k++)
            if (get16(mem, TB_DST + k * 2u) !=
                get16(mem, TB_SRC + k * 2u))
                bad++;
        check((bad == 0), "t0 words");
        check((get16(mem, TB_DST) == get16(mem, TB_SRC)), "t0 first");
        check((get16(mem, TB_DST + 31u * 2u) ==
               get16(mem, TB_SRC + 31u * 2u)),
              "t0 last");
        check((get16(mem, TB_DST - 2u) == 0x5A5Au), "t0 lo-guard");
        check((get16(mem, TB_DST + 32u * 2u) == 0x5A5Au),
              "t0 hi-guard");
    }

    /* T1: descending pattern catches a reversed copy */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_tabcopy(1);
        run_tabcopy();
        for (k = 0; k < TB_N; k++)
            if (get16(mem, TB_DST + k * 2u) !=
                get16(mem, TB_SRC + k * 2u))
                bad++;
        check((bad == 0), "t1 words");
        check((get16(mem, TB_DST) == get16(mem, TB_SRC)), "t1 first");
        check((get16(mem, TB_DST + 31u * 2u) ==
               get16(mem, TB_SRC + 31u * 2u)),
              "t1 last");
        check((get16(mem, TB_DST - 2u) == 0x5A5Au), "t1 lo-guard");
        check((get16(mem, TB_DST + 32u * 2u) == 0x5A5Au),
              "t1 hi-guard");
    }

    /* L0: level 0 slice copies through the table, tail runs */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_lvl(0);
        run_lvl(0);
        for (k = 0; k < L_N; k++)
            if (get16(mem, L_DST + k * 2u) !=
                get16(mem, L_BASE + k * 2u))
                bad++;
        check((bad == 0), "l0 words");
        check((get16(mem, L_DST) == get16(mem, L_BASE)), "l0 first");
        check((get16(mem, L_DST + 194u * 2u) ==
               get16(mem, L_BASE + 194u * 2u)),
              "l0 last");
        check((get16(mem, TB_DST) == get16(mem, TB_SRC)), "l0 tail");
        check((get16(mem, TB_DST - 2u) == 0x5A5Au), "l0 tail-lo");
        check((get16(mem, TB_DST + 32u * 2u) == 0x5A5Au),
              "l0 tail-hi");
    }

    /* L1: level 1 slice copies through the table, tail runs */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_lvl(1);
        run_lvl(1);
        for (k = 0; k < L_N; k++)
            if (get16(mem, L_DST + k * 2u) !=
                get16(mem, L_BASE + L_ST + k * 2u))
                bad++;
        check((bad == 0), "l1 words");
        check((get16(mem, L_DST) == get16(mem, L_BASE + L_ST)),
              "l1 first");
        check((get16(mem, L_DST + 194u * 2u) ==
               get16(mem, L_BASE + L_ST + 194u * 2u)),
              "l1 last");
        check((get16(mem, TB_DST) == get16(mem, TB_SRC)), "l1 tail");
        check((get16(mem, TB_DST - 2u) == 0x5A5Au), "l1 tail-lo");
        check((get16(mem, TB_DST + 32u * 2u) == 0x5A5Au),
              "l1 tail-hi");
    }

    /* S0: space at 2 terminates with n=8 */
    {
        static const uint8_t text[ST_LEN] = {
            0x41, 0x42, 0x20, 0x43, 0x44, 0x45,
            0x41, 0x41, 0x41, 0x41, 0x41, 0x41
        };
        const uint8_t *mem = mem_image;

        base_str(text);
        run_spcterm(8);
        check((mem[ST_STR + 2u] == 0), "s0 term");
        check((mem[ST_STR] == 0x41), "s0 head");
        check((mem[ST_STR + 3u] == 0x43), "s0 tail");
        check((mem[ST_STR + ST_LEN] == 0x5A), "s0 sent");
    }

    /* S1: no space in the window leaves the string alone */
    {
        static const uint8_t text[ST_LEN] = {
            0x41, 0x42, 0x43, 0x44, 0x45, 0x46,
            0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C
        };
        const uint8_t *mem = mem_image;

        base_str(text);
        run_spcterm(8);
        check((mem[ST_STR] == 0x41), "s1 head");
        check((mem[ST_STR + 7u] == 0x48), "s1 edge");
        check((mem[ST_STR + ST_LEN] == 0x5A), "s1 sent");
    }

    /* S2: n=0 keeps even a leading space */
    {
        static const uint8_t text[ST_LEN] = {
            0x20, 0x42, 0x43, 0x41, 0x41, 0x41,
            0x41, 0x41, 0x41, 0x41, 0x41, 0x41
        };
        const uint8_t *mem = mem_image;

        base_str(text);
        run_spcterm(0);
        check((mem[ST_STR] == 0x20), "s2 space");
        check((mem[ST_STR + 1u] == 0x42), "s2 next");
        check((mem[ST_STR + ST_LEN] == 0x5A), "s2 sent");
    }

    /* S3: space exactly at n stays */
    {
        static const uint8_t text[ST_LEN] = {
            0x41, 0x42, 0x43, 0x20, 0x41, 0x41,
            0x41, 0x41, 0x41, 0x41, 0x41, 0x41
        };
        const uint8_t *mem = mem_image;

        base_str(text);
        run_spcterm(3);
        check((mem[ST_STR + 3u] == 0x20), "s3 space");
        check((mem[ST_STR + 2u] == 0x43), "s3 prev");
        check((mem[ST_STR + ST_LEN] == 0x5A), "s3 sent");
    }

    /* M0: fixed block copies through the table, tail runs */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_mtbl();
        run_mtbl();
        for (k = 0; k < M_N; k++)
            if (get16(mem, M_DST + k * 2u) !=
                get16(mem, M_SRC + k * 2u))
                bad++;
        check((bad == 0), "m0 words");
        check((get16(mem, M_DST) == get16(mem, M_SRC)), "m0 first");
        check((get16(mem, M_DST + 191u * 2u) ==
               get16(mem, M_SRC + 191u * 2u)),
              "m0 last");
        check((get16(mem, TB_DST) == get16(mem, TB_SRC)), "m0 tail");
        check((get16(mem, TB_DST - 2u) == 0x5A5Au), "m0 tail-lo");
        check((get16(mem, TB_DST + 32u * 2u) == 0x5A5Au),
              "m0 tail-hi");
    }

    /* N0: record 0 unqueues, every status clears */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_recclr(1);
        run_recclr();
        for (k = 0; k < N_N; k++)
            if (mem[N_REC + k * N_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "n0 cleared");
        check((mem[N_ENTRY] == 0), "n0 entry");
        check((mem[N_Q] == 0xFF), "n0 queue");
        check((mem[N_REC + 0x18u] == 0), "n0 status");
    }

    /* N1: empty queue leaves entries alone, statuses clear */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_recclr(0);
        run_recclr();
        for (k = 0; k < N_N; k++)
            if (mem[N_REC + k * N_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "n1 cleared");
        check((mem[N_ENTRY] == 0x20), "n1 entry");
        check((mem[N_Q] == 0xFF), "n1 queue");
        check((mem[N_REC + 0x18u] == 0), "n1 status");
    }

    /* O0: late match at entry 20 reports 1 */
    base_ptr(O_WANT);
    live_ptr(7, O_WANT + 1u);
    live_ptr(20, O_WANT);
    check((run_ptr() == 1), "o0 hit");

    /* O1: null pointer with the flag byte reports 1 */
    base_ptr(0);
    live_ptr(2, O_WANT + 2u);
    live_ptr(5, O_WANT + 3u);
    mem_image[PTR_BASE + 5u * H_STRIDE + 0x1Fu] = 0x0C;
    check((run_ptr() == 1), "o1 hit");

    /* O2: full miss reports 0 */
    {
        unsigned int k;

        base_ptr(O_WANT);
        for (k = 0; k < H_N; k += 2) {
            mem_image[PTR_BASE + k * H_STRIDE + 0x18u] = 1;
            put32(mem_image, PTR_BASE + k * H_STRIDE + 0x3Au,
                  O_WANT + k + 1u);
        }
        check((run_ptr() == 0), "o2 miss");
    }

    /* O3: matching but dead record reports 0 */
    base_ptr(O_WANT);
    put32(mem_image, PTR_BASE + 20u * H_STRIDE + 0x3Au, O_WANT);
    check((run_ptr() == 0), "o3 dead");

    /* O4: null pointer without the flag reports 0 */
    base_ptr(0);
    live_ptr(5, O_WANT + 3u);
    check((run_ptr() == 0), "o4 noflag");

    /* U0: neighbor within 12 reports 1 */
    base_near();
    live_near(3, 0x105u, 0x1FAu);
    check((run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 1),
          "u0 hit");

    /* U1: empty table reports 0 */
    base_near();
    check((run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 0),
          "u1 miss");

    /* U2: self and mode-2 records do not count */
    base_near();
    live_near(5, 0x100u, 0x200u);
    live_near(2, 0x100u, 0x200u);
    mem_image[N_REC + 2u * N_STRIDE + 0x1Au] = 2;
    check((run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 0),
          "u2 skip");

    /* U3: exactly 12 away is not near */
    base_near();
    live_near(3, 0x10Cu, 0x200u);
    check((run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 0),
          "u3 edge");

    /* U4: eleven away on the far axis reports 1 */
    base_near();
    live_near(3, 0x10Bu, 0x200u);
    check((run_near(N_REC + 5u * N_STRIDE, 0x100, 0x200) == 1),
          "u4 edge");

    /* D0: entry E0 plants one record, sweep hits */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_dfa();
        put32(mem_image, Q_REQ, 0x999u);
        mem_image[Q_CNT] = 5;
        mem_image[N_Q] = 0;
        mem_image[N_Q + 1u] = 0xFF;
        put32(mem_image, N_T1, N_ENTRY);
        mem_image[N_ENTRY] = 6;
        mem_image[N_ENTRY + 1u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x52u, 0x16u);
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x54u, 0x10u);
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Eu] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x19u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Fu] = 6;
        run_dfa(0, 0x16, 0x10);
        check((get32(mem, D_REC + 0x3Au) == 0x1E000u), "d0 ptr");
        check((get16(mem, D_REC + 0x52u) == 0x10u), "d0 pos");
        check((mem[D_REC + 0x1Au] == 3), "d0 wake");
        check((mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0),
              "d0 swept");
        check((mem[Q_CNT] == 4), "d0 count");
        for (k = 1; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d0 one");
    }

    /* D1: null entry plants four through rand slot 2 */
    {
        const uint8_t *mem = mem_image;
        unsigned int k;
        unsigned int bad = 0;

        base_dfa();
        put16(mem_image, D_RCELL, D_SEED);
        run_dfa(0, 0x26, 0x20);
        check((get32(mem, D_REC + 0u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 0)),
              "d1 plant0");
        check((get32(mem, D_REC + 1u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 1)),
              "d1 plant1");
        check((get32(mem, D_REC + 2u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 2)),
              "d1 plant2");
        check((get32(mem, D_REC + 3u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 3)),
              "d1 plant3");
        check((mem[D_REC + 0x1Au] == 3), "d1 wake");
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 1)
                bad++;
        check((bad == 0), "d1 four");
    }

    /* D2: held pointer skips the plant, sweep misses */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        mem_image[H_BASE + 5u * H_STRIDE + 0x18u] = 1;
        put32(mem_image, H_BASE + 5u * H_STRIDE + 0x3Au, D_E0PTR);
        put16(mem_image, H_BASE + 5u * H_STRIDE + 0x52u, 0x30u);
        put16(mem_image, H_BASE + 5u * H_STRIDE + 0x54u, 0x40u);
        /* The same record where the MATCHER looks, which is what makes
         * this a no-plant: sis_ptrmatch reads sis_cells out of the map,
         * while the +$52/+$54 pair above is read by sis_transplant's
         * own sweep through base9c. One record on the board, two stores
         * here, deliberately - see PTR_BASE. */
        mem_image[PTR_BASE + 5u * H_STRIDE + 0x18u] = 1;
        put32(mem_image, PTR_BASE + 5u * H_STRIDE + 0x3Au, D_E0PTR);
        run_dfa(0, 0x16, 0x10);
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d2 noplant");
        check((mem[H_BASE + 5u * H_STRIDE + 0x18u] == 1), "d2 kept");
    }

    /* D3: class miss plants nothing */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        mem_image[H_BASE + 7u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x52u, 0x30u);
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x54u, 0x40u);
        run_dfa(0, -1, -2);
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d3 noplant");
        check((mem[H_BASE + 7u * H_STRIDE + 0x18u] == 1), "d3 kept");
    }

    /* D4: empty level plants nothing */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        mem_image[H_BASE + 7u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x52u, 0x30u);
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x54u, 0x40u);
        run_dfa(1, 0x16, 0x10);
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d4 noplant");
        check((mem[H_BASE + 7u * H_STRIDE + 0x18u] == 1), "d4 kept");
    }

    /* D0: entry E0 plants one record, sweep hits */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        put32(mem_image, Q_REQ, 0x999u);
        mem_image[Q_CNT] = 5;
        mem_image[N_Q] = 0;
        mem_image[N_Q + 1u] = 0xFF;
        put32(mem_image, N_T1, N_ENTRY);
        mem_image[N_ENTRY] = 6;
        mem_image[N_ENTRY + 1u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x52u, 0x16u);
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x54u, 0x10u);
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Eu] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x19u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Fu] = 6;
        run_dfa(0, 0x16, 0x10);
        check((get32(mem, D_REC + 0x3Au) == 0x1E000u), "d0 ptr");
        check((get16(mem, D_REC + 0x52u) == 0x10u), "d0 pos");
        check((mem[D_REC + 0x1Au] == 3), "d0 wake");
        check((mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0),
              "d0 swept");
        check((mem[Q_CNT] == 4), "d0 count");
        for (k = 0; k < D_N; k++)
            if (k != 0 && mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d0 one");
    }

    /* D1: null entry plants four through rand slot 2 */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        put16(mem_image, D_RCELL, D_SEED);
        run_dfa(0, 0x26, 0x20);
        check((get32(mem, D_REC + 0u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 0)),
              "d1 plant0");
        check((get32(mem, D_REC + 1u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 1)),
              "d1 plant1");
        check((get32(mem, D_REC + 2u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 2)),
              "d1 plant2");
        check((get32(mem, D_REC + 3u * D_STRIDE + 0x3Au) ==
               d_sub_off(2, 3)),
              "d1 plant3");
        check((mem[D_REC + 0x1Au] == 3), "d1 wake");
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 1)
                bad++;
        check((bad == 0), "d1 four");
    }

    /* D2: held pointer skips the plant, sweep misses */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        mem_image[H_BASE + 5u * H_STRIDE + 0x18u] = 1;
        put32(mem_image, H_BASE + 5u * H_STRIDE + 0x3Au, D_E0PTR);
        put16(mem_image, H_BASE + 5u * H_STRIDE + 0x52u, 0x30u);
        put16(mem_image, H_BASE + 5u * H_STRIDE + 0x54u, 0x40u);
        /* The same record where the MATCHER looks, which is what makes
         * this a no-plant: sis_ptrmatch reads sis_cells out of the map,
         * while the +$52/+$54 pair above is read by sis_transplant's
         * own sweep through base9c. One record on the board, two stores
         * here, deliberately - see PTR_BASE. */
        mem_image[PTR_BASE + 5u * H_STRIDE + 0x18u] = 1;
        put32(mem_image, PTR_BASE + 5u * H_STRIDE + 0x3Au, D_E0PTR);
        run_dfa(0, 0x16, 0x10);
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d2 noplant");
        check((mem[H_BASE + 5u * H_STRIDE + 0x18u] == 1), "d2 kept");
    }

    /* D3: class miss plants nothing */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        mem_image[H_BASE + 7u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x52u, 0x30u);
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x54u, 0x40u);
        run_dfa(0, -1, -2);
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d3 noplant");
        check((mem[H_BASE + 7u * H_STRIDE + 0x18u] == 1), "d3 kept");
    }

    /* D4: empty level plants nothing */
    {
        const uint8_t *mem = mem_image;
        unsigned int bad = 0;
        unsigned int k;

        base_dfa();
        mem_image[H_BASE + 7u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x52u, 0x30u);
        put16(mem_image, H_BASE + 7u * H_STRIDE + 0x54u, 0x40u);
        run_dfa(1, 0x16, 0x10);
        for (k = 0; k < D_N; k++)
            if (mem[D_REC + k * D_STRIDE + 0x18u] != 0)
                bad++;
        check((bad == 0), "d4 noplant");
        check((mem[H_BASE + 7u * H_STRIDE + 0x18u] == 1), "d4 kept");
    }

    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        /* E0: ae 0, param 0, match at k=3 */
        base_mem(1);
        dirty_cursors();
        put16(mem_image, E_AE, 0);
        for (k = 0; k < E_N; k++) {
            put16(mem_image, E_PLAY + k * 2u, (uint16_t)(0x2000u + k));
            put16(mem_image, E_PLAY + 0x80u + k * 2u,
                  (uint16_t)(0x3000u + k));
            put16(mem_image, E_PLAY + 0x100u + k * 2u,
                  (uint16_t)(0x4000u + k));
            put16(mem_image, E_PLAY + 0x180u + k * 2u, 3);
            put16(mem_image, E_PLAY + 0x200u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x200u + 0x80u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x200u + 0x100u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x200u + 0x180u + k * 2u, 0xAAAA);
        }
        run_seed(0);
        check((get16(mem, E_B0) == 8), "e0 b0");
        check((get32(mem, E_C402) == E_PLAY + 0x200u + 0x180u + 8u),
              "e0 c402");
        check((get32(mem, E_CF6) == E_PLAY + 0x200u + 8u), "e0 cf6");
        check((get16(mem, E_PLAY + 0x200u) == 0x2000u), "e0 first");
        check((get16(mem, E_PLAY + 0x200u + 3u * 2u) == 0x2003u),
              "e0 third");
        check((get16(mem, E_PLAY + 0x200u + 0x180u + 3u * 2u) == 3),
              "e0 s3");
    }

    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        /* E1: ae 8, param 2, full 60 */
        base_mem(1);
        dirty_cursors();
        put16(mem_image, E_AE, 8);
        for (k = 0; k < E_N; k++) {
            put16(mem_image, E_PLAY + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x80u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x100u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x180u + k * 2u, 0xAAAA);
            if (k == 5)
                put16(mem_image, E_PLAY + 0x200u + k * 2u, 0xC123);
            else
                put16(mem_image, E_PLAY + 0x200u + k * 2u,
                      (uint16_t)(0x1000u + k));
            put16(mem_image, E_PLAY + 0x200u + 0x80u + k * 2u,
                  (uint16_t)(0x3000u + k));
            put16(mem_image, E_PLAY + 0x200u + 0x100u + k * 2u,
                  (uint16_t)(0x4000u + k));
            put16(mem_image, E_PLAY + 0x200u + 0x180u + k * 2u, 0x7FFF);
        }
        run_seed(2);
        check((get16(mem, E_B0) == 0), "e1 b0");
        check((get32(mem, E_CF6) == E_PLAY + 120u), "e1 cf6");
        check((get16(mem, E_PLAY) == 0x1040u), "e1 first");
        check((get16(mem, E_PLAY + 5u * 2u) == 0xC163u), "e1 hipen");
        check((get16(mem, E_PLAY + 59u * 2u) == 0x107Bu), "e1 last");
    }

    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        /* E2: ae 8, param -4, match at k=0 */
        base_mem(1);
        dirty_cursors();
        put16(mem_image, E_AE, 8);
        for (k = 0; k < E_N; k++) {
            put16(mem_image, E_PLAY + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x80u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x100u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x180u + k * 2u, 0xAAAA);
            put16(mem_image, E_PLAY + 0x200u + k * 2u, 0x1000);
            put16(mem_image, E_PLAY + 0x200u + 0x80u + k * 2u,
                  (uint16_t)(0x3000u + k));
            put16(mem_image, E_PLAY + 0x200u + 0x100u + k * 2u,
                  (uint16_t)(0x4000u + k));
            put16(mem_image, E_PLAY + 0x200u + 0x180u + k * 2u, 0);
        }
        run_seed(-4);
        check((get16(mem, E_PLAY) == 0x0F80u), "e2 first");
        check((get32(mem, E_CF6) == E_PLAY + 2u), "e2 cf6");
    }

    {
        const uint8_t *mem = mem_image;

        /* Q0: level 3, pair (0x29, 0x23): marble plants,
         * four sweeps hit, push 8. Vectors from
         * tests/models/setup_model.py. */
        base_qcy();
        put16(mem_image, Q_LVL, 3);
        put32(mem_image, P_LVL + 3u * 4u, Q_MLV);
        put_place(Q_MLV, 0x23, 0x10, P_PTR, 0x07);
        mem_image[P_PTR] = 0x04;
        mem_image[P_PTR + 1u] = 0x05;
        put32(mem_image, V_TAB, V_BASE);
        put32(mem_image, V_TAB + 4u, V_BASE + V_STRIDE);
        mem_image[V_BASE + 0x18u] = 1;
        mem_image[V_BASE + V_STRIDE + 0x18u] = 0;
        put16(mem_image, V_BASE + 0x76u, 0x29);
        put16(mem_image, V_BASE + 0x78u, 0x29);
        mem_image[V_BASE + 0x19u] = 5;
        mem_image[V_BASE + V_STRIDE + 0x19u] = 1;
        mem_image[P_SQ] = 0xFF;
        /* ONE QUEUE, FOUR ENTRIES. The four pairs this cycle removes
         * were measured, not guessed: (2,5), (4,6), ($E,7) and (6,0),
         * in that order. See qcy_entry's note. */
        qcy_queue_reset();
        qcy_entry(P_KE, 2, 5);
        put32(mem_image, Z_LVL + 3u * 4u, Q_GTERM);
        put32(mem_image, J_TAB, J_BASE);
        put32(mem_image, J_TAB + 4u, J_BASE + J_STRIDE);
        put32(mem_image, J_TAB + 8u, J_BASE + 2u * J_STRIDE);
        put32(mem_image, J_TAB + 12u, J_BASE + 3u * J_STRIDE);
        mem_image[J_BASE + 0x18u] = 1;
        mem_image[J_BASE + J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 2u * J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 3u * J_STRIDE + 0x18u] = 0;
        put16(mem_image, J_BASE + 0x52u, 0x29);
        put16(mem_image, J_BASE + 0x54u, 0x29);
        mem_image[J_BASE + 0x19u] = 6;
        qcy_entry(Z_KE, 4, 6);
        mem_image[Y_BASE + 0x18u] = 1;
        put16(mem_image, Y_BASE + 0x34u, 0x29);
        put16(mem_image, Y_BASE + 0x36u, 0x29);
        mem_image[Y_BASE + 0x19u] = 7;
        qcy_entry(Q_GE, Q_BANK, 7);
        put_qdrive(0x23, 0x10, 0x1E000u);
        put32(mem_image, Q_REQ, 0x999u);
        mem_image[Q_CNT] = 5;
        qcy_entry(N_ENTRY, 6, 0);
        mem_image[H_BASE + 3u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x52u, 0x29);
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x54u, 0x29);
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Eu] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x19u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Fu] = 6;
        run_qcy(0x290, 0x230, 3);
        check((get32(mem, V_BASE + V_STRIDE + 0x6Eu) == P_PTR), "q0 hold");
        check((get16(mem, V_BASE + V_STRIDE + 0x76u) == 0x23), "q0 class");
        check((get32(mem, V_BASE + V_STRIDE + 0x0Cu) == 0x240000ul), "q0 pos");
        check((mem[V_BASE + V_STRIDE + 0x18u] == 1), "q0 live");
        check((mem[V_BASE + 0x18] == 0), "q0 swept");
        check((mem[P_KE] == 0), "q0 kentry");
        /* THE PLANTED SLOT, not the terminator. P_KQ and P_SQ are
         * one cell - the kill sweep reads the queue absolutely and
         * sis_spawnrec no longer takes it as a field - so the byte
         * this case staged as $FF is the byte $18F3C writes the
         * slot index into, `move.b D1b,(A3)`. The marble plants at
         * record 0, so the index is 0. It read $FF while the two
         * queues were two addresses. */
        check((mem[P_KQ] == 0), "q0 kqueue");
        check((mem[P_SSP] == 2), "q0 spawn");
        check((mem[P_SSP + 1u] == 1), "q0 spawn slot");
        check((mem[J_BASE + 0x18] == 0), "q0 foe");
        check((mem[Z_KE] == 0), "q0 fentry");
        check((mem[Y_BASE + 0x18] == 0), "q0 acid");
        check((mem[Q_GE] == 0), "q0 gentry");
        check((get32(mem, D_REC + 0x3Au) == 0x1E000u), "q0 drive");
        check((mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0), "q0 dswept");
        check((mem[Q_QPUSHQ] == 8), "q0 push");
        check((get32(mem, Q_QPUSH) == Q_QPUSHQ + 1u), "q0 cursor");
        check((mem[Q_FLAG] == 0), "q0 flag");
        check((get16(mem, Q_GRAND) == 0x1234u), "q0 seed");
    }
    {
        const uint8_t *mem = mem_image;

        /* Q1: level 3, pair (0, 0x29): marble plants past
         * a sweep miss, the foe sweep hits around acid
         * and drive misses, push 9. */
        base_qcy();
        put16(mem_image, Q_LVL, 3);
        put32(mem_image, P_LVL + 3u * 4u, Q_MLV);
        put_place(Q_MLV, 0x29, 0x10, P_PTR, 0x07);
        mem_image[P_PTR] = 0x04;
        mem_image[P_PTR + 1u] = 0x05;
        put32(mem_image, V_TAB, V_BASE);
        put32(mem_image, V_TAB + 4u, V_BASE + V_STRIDE);
        mem_image[V_BASE + 0x18u] = 1;
        mem_image[V_BASE + V_STRIDE + 0x18u] = 0;
        put16(mem_image, V_BASE + 0x76u, 0x10);
        put16(mem_image, V_BASE + 0x78u, 0x10);
        mem_image[V_BASE + 0x19u] = 5;
        mem_image[V_BASE + V_STRIDE + 0x19u] = 1;
        mem_image[P_SQ] = 0xFF;
        put32(mem_image, Z_LVL + 3u * 4u, Q_GTERM);
        put32(mem_image, J_TAB, J_BASE);
        put32(mem_image, J_TAB + 4u, J_BASE + J_STRIDE);
        put32(mem_image, J_TAB + 8u, J_BASE + 2u * J_STRIDE);
        put32(mem_image, J_TAB + 12u, J_BASE + 3u * J_STRIDE);
        mem_image[J_BASE + 0x18u] = 1;
        mem_image[J_BASE + J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 2u * J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 3u * J_STRIDE + 0x18u] = 0;
        put16(mem_image, J_BASE + 0x52u, 0x77);
        put16(mem_image, J_BASE + 0x54u, 0x00);
        mem_image[J_BASE + 0x19u] = 6;
        /* ONE QUEUE. This cycle removes exactly one pair - (4,6),
         * measured - so the ground entry is queued alongside and must
         * come back untouched, which is a stronger claim than the old
         * "the private ground queue stayed empty". */
        qcy_queue_reset();
        qcy_entry(Z_KE, 4, 6);
        qcy_entry(Q_GE, Q_BANK, 7);
        mem_image[Y_BASE + 0x18u] = 1;
        put16(mem_image, Y_BASE + 0x34u, 0x29);
        put16(mem_image, Y_BASE + 0x36u, 0x29);
        mem_image[Y_BASE + 0x19u] = 7;
        put_qdrive(0x29, 0x05, 0x1E000u);
        put32(mem_image, Q_REQ, 0x999u);
        mem_image[Q_CNT] = 5;
        qcy_entry(N_ENTRY, 6, 0);
        mem_image[H_BASE + 3u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x52u, 0x77);
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x54u, 0x78);
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Eu] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x19u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Fu] = 6;
        run_qcy(0, 0x290, 3);
        check((get16(mem, V_BASE + V_STRIDE + 0x76u) == 0x29), "q1 class");
        check((mem[V_BASE + V_STRIDE + 0x18u] == 1), "q1 live");
        check((mem[V_BASE + 0x18] == 1), "q1 miss");
        check((mem[P_SSP] == 2), "q1 spawn");
        check((mem[P_SSP + 1u] == 1), "q1 spawn slot");
        check((mem[J_BASE + 0x18] == 0), "q1 foe");
        check((mem[Z_KE] == 0), "q1 fentry");
        check((mem[Y_BASE + 0x18] == 1), "q1 acid");
        /* The ground entry SURVIVES: this cycle unqueues only (4,6),
         * so a ground path that spliced anything would clear it. */
        check((mem[Q_GE] == Q_BANK), "q1 gqueue");
        check((get32(mem, D_REC + 0x3Au) == 0x1E000u), "q1 drive");
        check((mem[H_BASE + 3u * H_STRIDE + 0x18u] == 1), "q1 dmiss");
        check((mem[Q_QPUSHQ] == 9), "q1 push");
        check((get32(mem, Q_QPUSH) == Q_QPUSHQ + 1u), "q1 cursor");
    }
    {
        const uint8_t *mem = mem_image;
        static const uint16_t qx[9] = {0x02DEu, 0x02EEu, 0x0322u,
                                       0x02DAu, 0x02E6u, 0x02F2u,
                                       0x0332u, 0x031Au, 0x0336u};
        static const uint16_t qy[9] = {0x033Eu, 0x030Eu, 0x02E2u,
                                       0x02EAu, 0x032Au, 0x02F6u,
                                       0x02FAu, 0x02FEu, 0x02EEu};
        static const uint8_t qkind[9] = {7, 7, 7, 8, 8, 8, 9, 9, 9};
        static const uint8_t qface[9] = {0x0Eu, 0x0Fu, 0x02u, 0x08u,
                                         0x08u, 0x08u, 0x00u, 0x00u,
                                         0x10u};
        static const uint32_t qvel0[9] = {
            0xB340ul, 0xECC0ul, 0xB340ul, 0xFFFC0000ul, 0xFFFC0000ul,
            0xFFFC0000ul, 0x40000ul, 0x40000ul, 0ul};
        static const uint32_t qvel1[9] = {
            0xFFFF4CC0ul, 0xFFFF9E00ul, 0xB340ul, 0ul, 0ul, 0ul, 0ul,
            0ul, 0ul};
        static const uint32_t qanim[9] = {
            0x21F72ul, 0x21F72ul, 0x21F72ul, 0x219EAul, 0x219EAul,
            0x219EAul, 0x21D4Eul, 0x21D4Eul, 0x21F06ul};
        static const uint32_t qpack[9] = {
            0xE83CB4ul, 0xA83CC4ul, 0x483CC0ul, 0x983CE0ul, 0xCC3CBAul,
            0x8C3CCEul, 0x503CACul, 0x6C3CB6ul, 0x403CB0ul};
        unsigned int k;

        /* Q2: level 4, pair (0x10, 0x33): drive plants and
         * sweeps, the seeder seeds all nine records, the
         * staged flag clears. Every seed value below is a
         * tests/models/setup_model.py vector. */
        base_qcy();
        put16(mem_image, Q_LVL, 4);
        mem_image[Q_FLAG] = 1;
        put32(mem_image, P_LVL + 4u * 4u, Q_GTERM);
        put32(mem_image, V_TAB, V_BASE);
        put32(mem_image, V_TAB + 4u, V_BASE + V_STRIDE);
        mem_image[V_BASE + 0x18u] = 0;
        mem_image[V_BASE + V_STRIDE + 0x18u] = 0;
        mem_image[P_SQ] = 0xFF;
        put32(mem_image, Z_LVL + 4u * 4u, Q_GTERM);
        put32(mem_image, J_TAB, J_BASE);
        put32(mem_image, J_TAB + 4u, J_BASE + J_STRIDE);
        put32(mem_image, J_TAB + 8u, J_BASE + 2u * J_STRIDE);
        put32(mem_image, J_TAB + 12u, J_BASE + 3u * J_STRIDE);
        mem_image[J_BASE + 0x18u] = 0;
        mem_image[J_BASE + J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 2u * J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 3u * J_STRIDE + 0x18u] = 0;
        put_qdrive(0x33, 0x05, 0x1E000u);
        put32(mem_image, Q_REQ, 0x999u);
        mem_image[Q_CNT] = 5;
        mem_image[N_Q] = 0;
        mem_image[N_Q + 1u] = 0xFF;
        put32(mem_image, N_T1, N_ENTRY);
        mem_image[N_ENTRY] = 6;
        mem_image[N_ENTRY + 1u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x52u, 0x10);
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x54u, 0x10);
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Eu] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x19u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Fu] = 6;
        run_qcy(0x100, 0x330, 4);
        check((get32(mem, D_REC + 0x3Au) == 0x1E000u), "q2 drive");
        check((mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0), "q2 dswept");
        check((mem[Q_18R + 0x25u] == 7), "q2 kind0");
        check((mem[Q_18R + 3u * Q_18STRIDE + 0x25u] == 8), "q2 kind3");
        check((mem[Q_18R + 6u * Q_18STRIDE + 0x25u] == 9), "q2 kind6");
        check((mem[Q_18R + 0x18u] == 1), "q2 live");
        check((mem[Q_18R + 0x1Au] == 0), "q2 mode");
        check((get32(mem, Q_18R + 0x14u) == 0x3F6E0000ul), "q2 fixed");
        check((mem[Q_18R + 0x19u] == 7), "q2 id");
        check((get16(mem, Q_GRAND) != 0x1234u), "q2 rand");
        check((get16(mem, Q_GRAND) == 0xDCE4u), "q2 stepped");
        for (k = 0; k < 9; k++) {
            uint32_t r = Q_18R + (uint32_t)k * Q_18STRIDE;

            check((get16(mem, r + 0x0Cu) == qx[k]), "q2 x");
            check((get16(mem, r + 0x10u) == qy[k]), "q2 y");
            check((get32(mem, r) == qvel0[k]), "q2 vel0");
            check((get32(mem, r + 4u) == qvel1[k]), "q2 vel1");
            check((get32(mem, r + 0x1Cu) == qanim[k]), "q2 anim");
            check((get32(mem, r + 0x20u) == qpack[k]), "q2 pack");
            check((mem[r + 0x26u] == qface[k]), "q2 facing");
            check((mem[Q_SPAWN + (uint32_t)k * 0x0Eu] == qkind[k]),
                  "q2 spawn kind");
            check((mem[Q_SPAWN + (uint32_t)k * 0x0Eu + 1u] == 7),
                  "q2 spawn id");
        }
        /* The queue comes out in index order. $18E6C splices
         * each new record at the first queued entry whose box is
         * NOT strictly before the new one, and this fixture
         * leaves the spawn records' boxes zeroed, so every
         * comparison answers "strictly before" and each record
         * appends at the end.
         *
         * This expectation changed when sis_boxover was fixed to
         * read both boxes at +2, as $1A80A does. Before that it
         * read a record's flavour and index BYTES as the box's
         * first word, and the garbage that produced ordered the
         * queue 8, 7, ... instead. */
        check((mem[Q_Q] == 0), "q2 queue head");
        check((mem[Q_Q + 1u] == 1), "q2 queue next");
        check((mem[Q_Q + 2u] == 2), "q2 queue third");
        /* sis_199d6 publishes the pair absolutely now - $400690 and
         * $400692, DISPBLOCK +$26 and +$28, which is where the three
         * routines that build this pack all write. */
        check((get16(mem, SIS_DISPBLOCK_ADDR + 0x26u) == 0x0336u),
              "q2 g690");
        check((get16(mem, SIS_DISPBLOCK_ADDR + 0x28u) == 0x02EEu),
              "q2 g692");
        check((mem[Q_FLAG] == 0), "q2 flag");
        check((mem[Q_QPUSHQ] == 0xFF), "q2 push");
    }
    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        /* Q3: level 4, pair (0x35, 0x14): drive plants and
         * sweeps, the clearer clears all nine records, the
         * staged flag sets. */
        base_qcy();
        put16(mem_image, Q_LVL, 4);
        put32(mem_image, P_LVL + 4u * 4u, Q_GTERM);
        put32(mem_image, V_TAB, V_BASE);
        put32(mem_image, V_TAB + 4u, V_BASE + V_STRIDE);
        mem_image[V_BASE + 0x18u] = 0;
        mem_image[V_BASE + V_STRIDE + 0x18u] = 0;
        mem_image[P_SQ] = 0xFF;
        put32(mem_image, Z_LVL + 4u * 4u, Q_GTERM);
        put32(mem_image, J_TAB, J_BASE);
        put32(mem_image, J_TAB + 4u, J_BASE + J_STRIDE);
        put32(mem_image, J_TAB + 8u, J_BASE + 2u * J_STRIDE);
        put32(mem_image, J_TAB + 12u, J_BASE + 3u * J_STRIDE);
        mem_image[J_BASE + 0x18u] = 0;
        mem_image[J_BASE + J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 2u * J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 3u * J_STRIDE + 0x18u] = 0;
        put_qdrive(0x14, 0x30, 0x1E000u);
        put32(mem_image, Q_REQ, 0x999u);
        mem_image[Q_CNT] = 5;
        mem_image[N_Q] = 0;
        mem_image[N_Q + 1u] = 0xFF;
        put32(mem_image, N_T1, N_ENTRY);
        mem_image[N_ENTRY] = 6;
        mem_image[N_ENTRY + 1u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x18u] = 1;
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x52u, 0x35);
        put16(mem_image, H_BASE + 3u * H_STRIDE + 0x54u, 0x35);
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Eu] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x19u] = 0;
        mem_image[H_BASE + 3u * H_STRIDE + 0x1Fu] = 6;
        for (k = 0; k < 9; k++) {
            uint32_t r = N_REC + (uint32_t)k * N_STRIDE;

            mem_image[r + 0x18u] = 1;
            mem_image[r + 0x19u] = (uint8_t)(0x10u + k);
            mem_image[r + 0x25u] = (uint8_t)(0x20u + k);
        }
        mem_image[N_Q] = 0;
        mem_image[N_Q + 1u] = 0xFF;
        put32(mem_image, N_T1, N_ENTRY);
        mem_image[N_ENTRY] = 0x20;
        mem_image[N_ENTRY + 1u] = 0x10;
        run_qcy(0x350, 0x140, 4);
        check((get32(mem, D_REC + 0x3Au) == 0x1E000u), "q3 drive");
        check((mem[H_BASE + 3u * H_STRIDE + 0x18u] == 0), "q3 dswept");
        check((mem[Q_CNT] == 4), "q3 count");
        check((mem[N_ENTRY] == 0), "q3 entry");
        check((mem[N_Q] == 0xFF), "q3 queue");
        check((mem[N_REC + 0x18] == 0), "q3 status");
        check((mem[Q_FLAG] == 1), "q3 flag");
        check((get16(mem, Q_GRAND) == 0x1234u), "q3 seed");
    }
    {
        const uint8_t *mem = mem_image;
        unsigned int k;

        /* Q4: level 3, equal pair (0x10, 0x10): nothing
         * runs, every staged live record, queue, flag,
         * and seed keeps its staged value. */
        base_qcy();
        put16(mem_image, Q_LVL, 3);
        mem_image[Q_FLAG] = 1;
        put32(mem_image, P_LVL + 3u * 4u, Q_MLV);
        put_place(Q_MLV, 0x23, 0x10, P_PTR, 0x07);
        put32(mem_image, V_TAB, V_BASE);
        put32(mem_image, V_TAB + 4u, V_BASE + V_STRIDE);
        mem_image[V_BASE + 0x18u] = 1;
        mem_image[V_BASE + V_STRIDE + 0x18u] = 0;
        mem_image[P_SQ] = 0xFF;
        put32(mem_image, Z_LVL + 3u * 4u, Q_GTERM);
        put32(mem_image, J_TAB, J_BASE);
        put32(mem_image, J_TAB + 4u, J_BASE + J_STRIDE);
        put32(mem_image, J_TAB + 8u, J_BASE + 2u * J_STRIDE);
        put32(mem_image, J_TAB + 12u, J_BASE + 3u * J_STRIDE);
        mem_image[J_BASE + 0x18u] = 1;
        mem_image[J_BASE + J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 2u * J_STRIDE + 0x18u] = 0;
        mem_image[J_BASE + 3u * J_STRIDE + 0x18u] = 0;
        mem_image[Y_BASE + 0x18u] = 1;
        mem_image[H_BASE + 3u * H_STRIDE + 0x18u] = 1;
        put_qdrive(0x23, 0x10, 0x1E000u);
        put32(mem_image, Q_REQ, 0x999u);
        mem_image[Q_CNT] = 5;
        mem_image[N_Q] = 0;
        mem_image[N_Q + 1u] = 0xFF;
        put32(mem_image, N_T1, N_ENTRY);
        mem_image[N_ENTRY] = 6;
        mem_image[N_ENTRY + 1u] = 0;
        for (k = 0; k < 9; k++)
            mem_image[N_REC + (uint32_t)k * N_STRIDE + 0x18u] = 1;
        run_qcy(0x100, 0x100, 3);
        check((mem[V_BASE + 0x18] == 1), "q4 marble");
        check((mem[J_BASE + 0x18] == 1), "q4 foe");
        check((mem[Y_BASE + 0x18] == 1), "q4 acid");
        check((mem[H_BASE + 3u * H_STRIDE + 0x18u] == 1), "q4 drive");
        check((mem[N_REC + 0x18] == 1), "q4 record");
        check((mem[N_Q] == 0), "q4 queue");
        check((get32(mem, Q_QPUSH) == Q_QPUSHQ), "q4 cursor");
        check((mem[Q_FLAG] == 1), "q4 flag");
        check((get16(mem, Q_GRAND) == 0x1234u), "q4 seed");
    }

    /* BIOS seam: the $3874 decimal field and the
     * $28F62/$28FA0 descriptor pair. */
    /* BF0: 5 as zeros, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(5, 1, 2);
        check((mem[BF_BUF + 0u] == 0x30u), "bf0 byte 0");
        check((mem[BF_BUF + 1u] == 0x35u), "bf0 byte 1");
        check((mem[BF_BUF + 2u] == 0), "bf0 nul");
        check((mem[BF_BUF + 3u] == BF_SENT), "bf0 sent");
    }

    /* BF1: 99 as zeros, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(99, 1, 2);
        check((mem[BF_BUF + 0u] == 0x39u), "bf1 byte 0");
        check((mem[BF_BUF + 1u] == 0x39u), "bf1 byte 1");
        check((mem[BF_BUF + 2u] == 0), "bf1 nul");
        check((mem[BF_BUF + 3u] == BF_SENT), "bf1 sent");
    }

    /* BF2: 0 as zeros, width 4 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(0, 1, 4);
        check((mem[BF_BUF + 0u] == 0x30u), "bf2 byte 0");
        check((mem[BF_BUF + 1u] == 0x30u), "bf2 byte 1");
        check((mem[BF_BUF + 2u] == 0x30u), "bf2 byte 2");
        check((mem[BF_BUF + 3u] == 0x30u), "bf2 byte 3");
        check((mem[BF_BUF + 4u] == 0), "bf2 nul");
        check((mem[BF_BUF + 5u] == BF_SENT), "bf2 sent");
    }

    /* BF3: 1234567 as zeros, width 10 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(1234567, 1, 10);
        check((mem[BF_BUF + 0u] == 0x30u), "bf3 byte 0");
        check((mem[BF_BUF + 1u] == 0x30u), "bf3 byte 1");
        check((mem[BF_BUF + 2u] == 0x30u), "bf3 byte 2");
        check((mem[BF_BUF + 3u] == 0x31u), "bf3 byte 3");
        check((mem[BF_BUF + 4u] == 0x32u), "bf3 byte 4");
        check((mem[BF_BUF + 5u] == 0x33u), "bf3 byte 5");
        check((mem[BF_BUF + 6u] == 0x34u), "bf3 byte 6");
        check((mem[BF_BUF + 7u] == 0x35u), "bf3 byte 7");
        check((mem[BF_BUF + 8u] == 0x36u), "bf3 byte 8");
        check((mem[BF_BUF + 9u] == 0x37u), "bf3 byte 9");
        check((mem[BF_BUF + 10u] == 0), "bf3 nul");
        check((mem[BF_BUF + 11u] == BF_SENT), "bf3 sent");
    }

    /* BF4: 7 as blank, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(7, 0, 2);
        check((mem[BF_BUF + 0u] == 0x20u), "bf4 byte 0");
        check((mem[BF_BUF + 1u] == 0x37u), "bf4 byte 1");
        check((mem[BF_BUF + 2u] == 0), "bf4 nul");
        check((mem[BF_BUF + 3u] == BF_SENT), "bf4 sent");
    }

    /* BF5: 0 as blank, width 4 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(0, 0, 4);
        check((mem[BF_BUF + 0u] == 0x20u), "bf5 byte 0");
        check((mem[BF_BUF + 1u] == 0x20u), "bf5 byte 1");
        check((mem[BF_BUF + 2u] == 0x20u), "bf5 byte 2");
        check((mem[BF_BUF + 3u] == 0x20u), "bf5 byte 3");
        check((mem[BF_BUF + 4u] == 0x30u), "bf5 byte 4");
        check((mem[BF_BUF + 5u] == 0), "bf5 nul");
        check((mem[BF_BUF + 6u] == BF_SENT), "bf5 sent");
    }

    /* BF6: 12 as blank, width 4 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(12, 0, 4);
        check((mem[BF_BUF + 0u] == 0x20u), "bf6 byte 0");
        check((mem[BF_BUF + 1u] == 0x20u), "bf6 byte 1");
        check((mem[BF_BUF + 2u] == 0x20u), "bf6 byte 2");
        check((mem[BF_BUF + 3u] == 0x31u), "bf6 byte 3");
        check((mem[BF_BUF + 4u] == 0x32u), "bf6 byte 4");
        check((mem[BF_BUF + 5u] == 0), "bf6 nul");
        check((mem[BF_BUF + 6u] == BF_SENT), "bf6 sent");
    }

    /* BF7: 7 as blank, width 10 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(7, 0, 10);
        check((mem[BF_BUF + 0u] == 0x20u), "bf7 byte 0");
        check((mem[BF_BUF + 1u] == 0x20u), "bf7 byte 1");
        check((mem[BF_BUF + 2u] == 0x20u), "bf7 byte 2");
        check((mem[BF_BUF + 3u] == 0x20u), "bf7 byte 3");
        check((mem[BF_BUF + 4u] == 0x20u), "bf7 byte 4");
        check((mem[BF_BUF + 5u] == 0x20u), "bf7 byte 5");
        check((mem[BF_BUF + 6u] == 0x20u), "bf7 byte 6");
        check((mem[BF_BUF + 7u] == 0x20u), "bf7 byte 7");
        check((mem[BF_BUF + 8u] == 0x20u), "bf7 byte 8");
        check((mem[BF_BUF + 9u] == 0x20u), "bf7 byte 9");
        check((mem[BF_BUF + 10u] == 0x20u), "bf7 byte 10");
        check((mem[BF_BUF + 11u] == 0x20u), "bf7 byte 11");
        check((mem[BF_BUF + 12u] == 0x37u), "bf7 byte 12");
        check((mem[BF_BUF + 13u] == 0), "bf7 nul");
        check((mem[BF_BUF + 14u] == BF_SENT), "bf7 sent");
    }

    /* BF8: 1234567 as blank, width 10 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(1234567, 0, 10);
        check((mem[BF_BUF + 0u] == 0x20u), "bf8 byte 0");
        check((mem[BF_BUF + 1u] == 0x20u), "bf8 byte 1");
        check((mem[BF_BUF + 2u] == 0x20u), "bf8 byte 2");
        check((mem[BF_BUF + 3u] == 0x20u), "bf8 byte 3");
        check((mem[BF_BUF + 4u] == 0x31u), "bf8 byte 4");
        check((mem[BF_BUF + 5u] == 0x2Cu), "bf8 byte 5");
        check((mem[BF_BUF + 6u] == 0x32u), "bf8 byte 6");
        check((mem[BF_BUF + 7u] == 0x33u), "bf8 byte 7");
        check((mem[BF_BUF + 8u] == 0x34u), "bf8 byte 8");
        check((mem[BF_BUF + 9u] == 0x2Cu), "bf8 byte 9");
        check((mem[BF_BUF + 10u] == 0x35u), "bf8 byte 10");
        check((mem[BF_BUF + 11u] == 0x36u), "bf8 byte 11");
        check((mem[BF_BUF + 12u] == 0x37u), "bf8 byte 12");
        check((mem[BF_BUF + 13u] == 0), "bf8 nul");
        check((mem[BF_BUF + 14u] == BF_SENT), "bf8 sent");
    }

    /* BF9: 1234567890 as blank, width 10 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(1234567890, 0, 10);
        check((mem[BF_BUF + 0u] == 0x31u), "bf9 byte 0");
        check((mem[BF_BUF + 1u] == 0x2Cu), "bf9 byte 1");
        check((mem[BF_BUF + 2u] == 0x32u), "bf9 byte 2");
        check((mem[BF_BUF + 3u] == 0x33u), "bf9 byte 3");
        check((mem[BF_BUF + 4u] == 0x34u), "bf9 byte 4");
        check((mem[BF_BUF + 5u] == 0x2Cu), "bf9 byte 5");
        check((mem[BF_BUF + 6u] == 0x35u), "bf9 byte 6");
        check((mem[BF_BUF + 7u] == 0x36u), "bf9 byte 7");
        check((mem[BF_BUF + 8u] == 0x37u), "bf9 byte 8");
        check((mem[BF_BUF + 9u] == 0x2Cu), "bf9 byte 9");
        check((mem[BF_BUF + 10u] == 0x38u), "bf9 byte 10");
        check((mem[BF_BUF + 11u] == 0x39u), "bf9 byte 11");
        check((mem[BF_BUF + 12u] == 0x30u), "bf9 byte 12");
        check((mem[BF_BUF + 13u] == 0), "bf9 nul");
        check((mem[BF_BUF + 14u] == BF_SENT), "bf9 sent");
    }

    /* BFA: 7 as left, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(7, 2, 2);
        check((mem[BF_BUF + 0u] == 0x37u), "bfa byte 0");
        check((mem[BF_BUF + 1u] == 0x20u), "bfa byte 1");
        check((mem[BF_BUF + 2u] == 0), "bfa nul");
        check((mem[BF_BUF + 3u] == BF_SENT), "bfa sent");
    }

    /* BFB: 0 as left, width 4 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(0, 2, 4);
        check((mem[BF_BUF + 0u] == 0x30u), "bfb byte 0");
        check((mem[BF_BUF + 1u] == 0x20u), "bfb byte 1");
        check((mem[BF_BUF + 2u] == 0x20u), "bfb byte 2");
        check((mem[BF_BUF + 3u] == 0x20u), "bfb byte 3");
        check((mem[BF_BUF + 4u] == 0x20u), "bfb byte 4");
        check((mem[BF_BUF + 5u] == 0), "bfb nul");
        check((mem[BF_BUF + 6u] == BF_SENT), "bfb sent");
    }

    /* BFC: 12 as left, width 4 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(12, 2, 4);
        check((mem[BF_BUF + 0u] == 0x31u), "bfc byte 0");
        check((mem[BF_BUF + 1u] == 0x32u), "bfc byte 1");
        check((mem[BF_BUF + 2u] == 0x20u), "bfc byte 2");
        check((mem[BF_BUF + 3u] == 0x20u), "bfc byte 3");
        check((mem[BF_BUF + 4u] == 0x20u), "bfc byte 4");
        check((mem[BF_BUF + 5u] == 0), "bfc nul");
        check((mem[BF_BUF + 6u] == BF_SENT), "bfc sent");
    }

    /* BFD: 7 as left, width 10 */
    {
        const uint8_t *mem = mem_image;

        base_fmt();
        run_fmt(7, 2, 10);
        check((mem[BF_BUF + 0u] == 0x37u), "bfd byte 0");
        check((mem[BF_BUF + 1u] == 0x20u), "bfd byte 1");
        check((mem[BF_BUF + 2u] == 0x20u), "bfd byte 2");
        check((mem[BF_BUF + 3u] == 0x20u), "bfd byte 3");
        check((mem[BF_BUF + 4u] == 0x20u), "bfd byte 4");
        check((mem[BF_BUF + 5u] == 0x20u), "bfd byte 5");
        check((mem[BF_BUF + 6u] == 0x20u), "bfd byte 6");
        check((mem[BF_BUF + 7u] == 0x20u), "bfd byte 7");
        check((mem[BF_BUF + 8u] == 0x20u), "bfd byte 8");
        check((mem[BF_BUF + 9u] == 0x20u), "bfd byte 9");
        check((mem[BF_BUF + 10u] == 0x20u), "bfd byte 10");
        check((mem[BF_BUF + 11u] == 0x20u), "bfd byte 11");
        check((mem[BF_BUF + 12u] == 0x20u), "bfd byte 12");
        check((mem[BF_BUF + 13u] == 0), "bfd nul");
        check((mem[BF_BUF + 14u] == BF_SENT), "bfd sent");
    }

    /* TB0: $28F62 with x 0x5, y 0x7 */
    {
        const uint8_t *mem = mem_image;

        base_tb();
        run_28f62(5, 7, 0x2800);
        check((mem[TB_DESC] == 0x05u), "tb0 x");
        check((mem[TB_DESC + 1u] == 0x07u), "tb0 y");
        check((mem[TB_DESC + 6u] == 0), "tb0 link");
        check((get32(mem, TB_DESC + 2u) == 0x4250u), "tb0 str");
        check((mem[TB_DESC + 7u] == BF_SENT), "tb0 untouched");
        check((tb_stage.entry == 0x2572u), "tb0 entry");
        check((tb_stage.desc == TB_DESC), "tb0 desc");
        check((tb_stage.arg == 0x2800u), "tb0 arg");
        check((tb_stage.n == 1u), "tb0 once");
    }

    /* TB0B: $28FDE is $28F62 with the attribute fixed at $3400,
     * which is the only thing it adds over the call above. */
    {
        const uint8_t *mem = mem_image;
        struct sis_textblit t;

        base_tb();
        memset(&t, 0, sizeof t);
        t.desc = TB_DESC;
        t.stage = &tb_stage;
        sis_28fde(&t, 5, 7);
        check((mem[TB_DESC] == 0x05u), "tb0b x");
        check((mem[TB_DESC + 1u] == 0x07u), "tb0b y");
        check((tb_stage.entry == 0x2572u), "tb0b entry");
        check((tb_stage.desc == TB_DESC), "tb0b desc");
        check((tb_stage.arg == 0x3400u), "tb0b the fixed attribute");
        check((tb_stage.n == 1u), "tb0b once");

        /* A negative position reaches the descriptor as the
         * byte the stage narrows it to, the same as $28F62. */
        base_tb();
        memset(&t, 0, sizeof t);
        t.desc = TB_DESC;
        t.stage = &tb_stage;
        sis_28fde(&t, -5, 7);
        check((mem[TB_DESC] == 0xFBu), "tb0b a negative x narrows");
        check((tb_stage.arg == 0x3400u), "tb0b and still $3400");
    }

    /* TB0C: $28E00 witnesses the $010C service and then blits.
     * The first argument goes on whole, the second is sign
     * extended, and the last two reach $28FDE. */
    {
        const uint8_t *mem = mem_image;
        struct sis_textblit t;
        struct sis_3a08_call svc;
        struct sis_28e00 e;

        base_tb();
        memset(&t, 0, sizeof t);
        t.desc = TB_DESC;
        t.stage = &tb_stage;
        memset(&svc, 0, sizeof svc);
        memset(&e, 0, sizeof e);
        sis_host_image = mem_image;
        e.cell = TB_DESC + 8u;
        e.tb = &t;
        e.svc = &svc;
        put32(mem_image, TB_DESC + 8u, 0x12345678u);
        sis_28e00(&e, 0x11112222u, 7, 5, 9);
        check((svc.n == 1u), "tb0c the service is witnessed once");
        check((svc.a == 0x11112222u), "tb0c argument one goes on whole");
        check((svc.b == 0x12345678u), "tb0c and the cell");
        check((svc.c == 7u), "tb0c and argument two");
        check((mem[TB_DESC] == 0x05u), "tb0c the blit took argument three");
        check((mem[TB_DESC + 1u] == 0x09u), "tb0c and argument four");
        check((tb_stage.arg == 0x3400u), "tb0c through $28FDE");

        /* A negative second argument sign extends to a long. */
        base_tb();
        memset(&svc, 0, sizeof svc);
        put32(mem_image, TB_DESC + 8u, 0);
        sis_28e00(&e, 0, -7, 5, 9);
        check((svc.c == 0xFFFFFFF9u), "tb0c argument two sign-extends");
    }

    /* TB1: $28FA0 with x 0x9, y 0xb */
    {
        const uint8_t *mem = mem_image;

        base_tb();
        run_28fa0(9, 11, 0x2800);
        check((mem[TB_DESC] == 0x09u), "tb1 x");
        check((mem[TB_DESC + 1u] == 0x0Bu), "tb1 y");
        check((mem[TB_DESC + 6u] == 0), "tb1 link");
        check((get32(mem, TB_DESC + 2u) == 0x4250u), "tb1 str");
        check((mem[TB_DESC + 7u] == BF_SENT), "tb1 untouched");
        check((tb_stage.entry == 0x3520u), "tb1 entry");
        check((tb_stage.desc == TB_DESC), "tb1 desc");
        check((tb_stage.arg == 0x2800u), "tb1 arg");
        check((tb_stage.n == 1u), "tb1 once");
    }

    /* TB2: $28F62 with x 0x11223344, y 0x55667788 */
    {
        const uint8_t *mem = mem_image;

        base_tb();
        run_28f62(287454020, 1432778632, 0x2800);
        check((mem[TB_DESC] == 0x44u), "tb2 x");
        check((mem[TB_DESC + 1u] == 0x88u), "tb2 y");
        check((mem[TB_DESC + 6u] == 0), "tb2 link");
        check((get32(mem, TB_DESC + 2u) == 0x4250u), "tb2 str");
        check((mem[TB_DESC + 7u] == BF_SENT), "tb2 untouched");
        check((tb_stage.entry == 0x2572u), "tb2 entry");
        check((tb_stage.desc == TB_DESC), "tb2 desc");
        check((tb_stage.arg == 0x2800u), "tb2 arg");
        check((tb_stage.n == 1u), "tb2 once");
    }

    /* TB3: $28FA0 with x 0x11223344, y 0x55667788 */
    {
        const uint8_t *mem = mem_image;

        base_tb();
        run_28fa0(287454020, 1432778632, 0x2800);
        check((mem[TB_DESC] == 0x44u), "tb3 x");
        check((mem[TB_DESC + 1u] == 0x88u), "tb3 y");
        check((mem[TB_DESC + 6u] == 0), "tb3 link");
        check((get32(mem, TB_DESC + 2u) == 0x4250u), "tb3 str");
        check((mem[TB_DESC + 7u] == BF_SENT), "tb3 untouched");
        check((tb_stage.entry == 0x3520u), "tb3 entry");
        check((tb_stage.desc == TB_DESC), "tb3 desc");
        check((tb_stage.arg == 0x2800u), "tb3 arg");
        check((tb_stage.n == 1u), "tb3 once");
    }

    /* TB4: $28F62 with x 0xff, y 0x80 */
    {
        const uint8_t *mem = mem_image;

        base_tb();
        run_28f62(255, 128, 0x2800);
        check((mem[TB_DESC] == 0xFFu), "tb4 x");
        check((mem[TB_DESC + 1u] == 0x80u), "tb4 y");
        check((mem[TB_DESC + 6u] == 0), "tb4 link");
        check((get32(mem, TB_DESC + 2u) == 0x4250u), "tb4 str");
        check((mem[TB_DESC + 7u] == BF_SENT), "tb4 untouched");
        check((tb_stage.entry == 0x2572u), "tb4 entry");
        check((tb_stage.desc == TB_DESC), "tb4 desc");
        check((tb_stage.arg == 0x2800u), "tb4 arg");
        check((tb_stage.n == 1u), "tb4 once");
    }

    /* BIOS seam: the $28E3C/$28EB2 format-and-blit pair. */
    /* TF0: $28E3C 7, flags 0x1, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_tf();
        run_28e3c(7, 1, 5, 9, 2, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x30u), "tf0 byte 0");
        check((mem[TB_FIELD + 1u] == 0x37u), "tf0 byte 1");
        check((mem[TB_FIELD + 2u] == 0), "tf0 nul");
        check((mem[TB_DESC] == 0x05u), "tf0 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "tf0 desc y");
        check((mem[TB_DESC + 6u] == 0), "tf0 link");
        check((tb_stage.entry == 0x2572u), "tf0 entry");
        check((tb_stage.n == 1u), "tf0 once");
    }

    /* TF1: $28EB2 7, flags 0x1, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_tf();
        run_28eb2(7, 1, 5, 9, 2, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x30u), "tf1 byte 0");
        check((mem[TB_FIELD + 1u] == 0x37u), "tf1 byte 1");
        check((mem[TB_FIELD + 2u] == 0), "tf1 nul");
        check((mem[TB_DESC] == 0x05u), "tf1 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "tf1 desc y");
        check((mem[TB_DESC + 6u] == 0), "tf1 link");
        check((tb_stage.entry == 0x3520u), "tf1 entry");
        check((tb_stage.n == 1u), "tf1 once");
    }

    /* TF2: $28E3C 7, flags 0x0, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_tf();
        run_28e3c(7, 0, 5, 9, 2, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x20u), "tf2 byte 0");
        check((mem[TB_FIELD + 1u] == 0x37u), "tf2 byte 1");
        check((mem[TB_FIELD + 2u] == 0), "tf2 nul");
        check((mem[TB_DESC] == 0x05u), "tf2 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "tf2 desc y");
        check((mem[TB_DESC + 6u] == 0), "tf2 link");
        check((tb_stage.entry == 0x2572u), "tf2 entry");
        check((tb_stage.n == 1u), "tf2 once");
    }

    /* TF3: $28E3C 7, flags 0x2, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_tf();
        run_28e3c(7, 2, 5, 9, 2, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x37u), "tf3 byte 0");
        check((mem[TB_FIELD + 1u] == 0), "tf3 nul");
        check((mem[TB_DESC] == 0x05u), "tf3 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "tf3 desc y");
        check((mem[TB_DESC + 6u] == 0), "tf3 link");
        check((tb_stage.entry == 0x2572u), "tf3 entry");
        check((tb_stage.n == 1u), "tf3 once");
    }

    /* TF4: $28E3C 7, flags 0x102, width 2 */
    {
        const uint8_t *mem = mem_image;

        base_tf();
        run_28e3c(7, 258, 5, 9, 2, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x37u), "tf4 byte 0");
        check((mem[TB_FIELD + 1u] == 0x20u), "tf4 byte 1");
        check((mem[TB_FIELD + 2u] == 0), "tf4 nul");
        check((mem[TB_DESC] == 0x05u), "tf4 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "tf4 desc y");
        check((mem[TB_DESC + 6u] == 0), "tf4 link");
        check((tb_stage.entry == 0x2572u), "tf4 entry");
        check((tb_stage.n == 1u), "tf4 once");
    }

    /* TF5: $28EB2 12, flags 0x2, width 4 */
    {
        const uint8_t *mem = mem_image;

        base_tf();
        run_28eb2(12, 2, 5, 9, 4, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x31u), "tf5 byte 0");
        check((mem[TB_FIELD + 1u] == 0x32u), "tf5 byte 1");
        check((mem[TB_FIELD + 2u] == 0), "tf5 nul");
        check((mem[TB_DESC] == 0x05u), "tf5 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "tf5 desc y");
        check((mem[TB_DESC + 6u] == 0), "tf5 link");
        check((tb_stage.entry == 0x3520u), "tf5 entry");
        check((tb_stage.n == 1u), "tf5 once");
    }

    /* TF6: $28E3C 1234, flags 0x0, width 4 */
    {
        const uint8_t *mem = mem_image;

        base_tf();
        run_28e3c(1234, 0, 5, 9, 4, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x31u), "tf6 byte 0");
        check((mem[TB_FIELD + 1u] == 0x2Cu), "tf6 byte 1");
        check((mem[TB_FIELD + 2u] == 0x32u), "tf6 byte 2");
        check((mem[TB_FIELD + 3u] == 0x33u), "tf6 byte 3");
        check((mem[TB_FIELD + 4u] == 0x34u), "tf6 byte 4");
        check((mem[TB_FIELD + 5u] == 0), "tf6 nul");
        check((mem[TB_DESC] == 0x05u), "tf6 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "tf6 desc y");
        check((mem[TB_DESC + 6u] == 0), "tf6 link");
        check((tb_stage.entry == 0x2572u), "tf6 entry");
        check((tb_stage.n == 1u), "tf6 once");
    }

    /* $286B0: the string stager. */
    /* SG0: $286B0 3 bytes at x 0x5 */
    {
        static const uint8_t src[] = { 0x41, 0x42, 0x43 };
        const uint8_t *mem = mem_image;

        base_sg(src, sizeof src);
        run_286b0(5, 9, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x41u), "sg0 byte 0");
        check((mem[TB_FIELD + 1u] == 0x42u), "sg0 byte 1");
        check((mem[TB_FIELD + 2u] == 0x43u), "sg0 byte 2");
        check((mem[TB_FIELD + 3u] == 0), "sg0 nul");
        check((mem[TB_FIELD + 4u] == BF_SENT), "sg0 stop");
        check((mem[TB_DESC] == 0x05u), "sg0 desc x");
        check((mem[TB_DESC + 1u] == 0x09u), "sg0 desc y");
        check((mem[TB_DESC + 6u] == 0), "sg0 link");
        check((tb_stage.entry == 0x2572u), "sg0 entry");
    }

    /* SG1: $286B0 0 bytes at x 0x3 */
    {
        const uint8_t *mem = mem_image;

        base_sg(NULL, 0);
        run_286b0(3, 4, 0x2800);
        check((mem[TB_FIELD + 0u] == 0), "sg1 nul");
        check((mem[TB_FIELD + 1u] == BF_SENT), "sg1 stop");
        check((mem[TB_DESC] == 0x03u), "sg1 desc x");
        check((mem[TB_DESC + 1u] == 0x04u), "sg1 desc y");
        check((mem[TB_DESC + 6u] == 0), "sg1 link");
        check((tb_stage.entry == 0x2572u), "sg1 entry");
    }

    /* SG2: $286B0 1 bytes at x 0x11223344 */
    {
        static const uint8_t src[] = { 0x5A };
        const uint8_t *mem = mem_image;

        base_sg(src, sizeof src);
        run_286b0(287454020, 1432778632, 0x2800);
        check((mem[TB_FIELD + 0u] == 0x5Au), "sg2 byte 0");
        check((mem[TB_FIELD + 1u] == 0), "sg2 nul");
        check((mem[TB_FIELD + 2u] == BF_SENT), "sg2 stop");
        check((mem[TB_DESC] == 0x44u), "sg2 desc x");
        check((mem[TB_DESC + 1u] == 0x88u), "sg2 desc y");
        check((mem[TB_DESC + 6u] == 0), "sg2 link");
        check((tb_stage.entry == 0x2572u), "sg2 entry");
    }

    /* SG3: $286B0 3 bytes at x 0xff */
    {
        static const uint8_t src[] = { 0xFF, 0x80, 0x7F };
        const uint8_t *mem = mem_image;

        base_sg(src, sizeof src);
        run_286b0(255, 128, 0x2800);
        check((mem[TB_FIELD + 0u] == 0xFFu), "sg3 byte 0");
        check((mem[TB_FIELD + 1u] == 0x80u), "sg3 byte 1");
        check((mem[TB_FIELD + 2u] == 0x7Fu), "sg3 byte 2");
        check((mem[TB_FIELD + 3u] == 0), "sg3 nul");
        check((mem[TB_FIELD + 4u] == BF_SENT), "sg3 stop");
        check((mem[TB_DESC] == 0xFFu), "sg3 desc x");
        check((mem[TB_DESC + 1u] == 0x80u), "sg3 desc y");
        check((mem[TB_DESC + 6u] == 0), "sg3 link");
        check((tb_stage.entry == 0x2572u), "sg3 entry");
    }

    /* $286EE: the slot-word uploader. */
    /* SW0: $286EE 7 at index 0 */
    {
        const uint8_t *mem = mem_image;

        base_sw(7);
        run_286ee(0);
        check((mem[TB_FIELD] == 0x30u), "sw0 digit 0");
        check((mem[TB_FIELD + 1u] == 0x37u), "sw0 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw0 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw0 stop");
        check((mem[TB_DESC] == 0x13u), "sw0 column");
        check((mem[TB_DESC + 1u] == 0x01u), "sw0 row");
        check((mem[TB_DESC + 6u] == 0), "sw0 link");
        check((tb_stage.entry == 0x3520u), "sw0 entry");
    }

    /* SW1: $286EE 7 at index 1 */
    {
        const uint8_t *mem = mem_image;

        base_sw(7);
        run_286ee(1);
        check((mem[TB_FIELD] == 0x30u), "sw1 digit 0");
        check((mem[TB_FIELD + 1u] == 0x37u), "sw1 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw1 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw1 stop");
        check((mem[TB_DESC] == 0x0Du), "sw1 column");
        check((mem[TB_DESC + 1u] == 0x01u), "sw1 row");
        check((mem[TB_DESC + 6u] == 0), "sw1 link");
        check((tb_stage.entry == 0x3520u), "sw1 entry");
    }

    /* SW2: $286EE 7 at index 2 */
    {
        const uint8_t *mem = mem_image;

        base_sw(7);
        run_286ee(2);
        check((mem[TB_FIELD] == 0x30u), "sw2 digit 0");
        check((mem[TB_FIELD + 1u] == 0x37u), "sw2 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw2 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw2 stop");
        check((mem[TB_DESC] == 0x19u), "sw2 column");
        check((mem[TB_DESC + 1u] == 0x01u), "sw2 row");
        check((mem[TB_DESC + 6u] == 0), "sw2 link");
        check((tb_stage.entry == 0x3520u), "sw2 entry");
    }

    /* SW3: $286EE 7 at index 3 */
    {
        const uint8_t *mem = mem_image;

        base_sw(7);
        run_286ee(3);
        check((mem[TB_FIELD] == 0x30u), "sw3 digit 0");
        check((mem[TB_FIELD + 1u] == 0x37u), "sw3 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw3 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw3 stop");
        check((mem[TB_DESC] == 0x13u), "sw3 column");
        check((mem[TB_DESC + 1u] == 0x00u), "sw3 row");
        check((mem[TB_DESC + 6u] == 0), "sw3 link");
        check((tb_stage.entry == 0x3520u), "sw3 entry");
    }

    /* SW4: $286EE 99 at index 0 */
    {
        const uint8_t *mem = mem_image;

        base_sw(99);
        run_286ee(0);
        check((mem[TB_FIELD] == 0x39u), "sw4 digit 0");
        check((mem[TB_FIELD + 1u] == 0x39u), "sw4 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw4 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw4 stop");
        check((mem[TB_DESC] == 0x13u), "sw4 column");
        check((mem[TB_DESC + 1u] == 0x01u), "sw4 row");
        check((mem[TB_DESC + 6u] == 0), "sw4 link");
        check((tb_stage.entry == 0x3520u), "sw4 entry");
    }

    /* SW5: $286EE 1234 at index 0 */
    {
        const uint8_t *mem = mem_image;

        base_sw(1234);
        run_286ee(0);
        check((mem[TB_FIELD] == 0x39u), "sw5 digit 0");
        check((mem[TB_FIELD + 1u] == 0x39u), "sw5 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw5 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw5 stop");
        check((mem[TB_DESC] == 0x13u), "sw5 column");
        check((mem[TB_DESC + 1u] == 0x01u), "sw5 row");
        check((mem[TB_DESC + 6u] == 0), "sw5 link");
        check((tb_stage.entry == 0x3520u), "sw5 entry");
    }

    /* SW6: $286EE 100 at index 0 */
    {
        const uint8_t *mem = mem_image;

        base_sw(100);
        run_286ee(0);
        check((mem[TB_FIELD] == 0x39u), "sw6 digit 0");
        check((mem[TB_FIELD + 1u] == 0x39u), "sw6 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw6 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw6 stop");
        check((mem[TB_DESC] == 0x13u), "sw6 column");
        check((mem[TB_DESC + 1u] == 0x01u), "sw6 row");
        check((mem[TB_DESC + 6u] == 0), "sw6 link");
        check((tb_stage.entry == 0x3520u), "sw6 entry");
    }

    /* SW7: $286EE 0 at index 0 */
    {
        const uint8_t *mem = mem_image;

        base_sw(0);
        run_286ee(0);
        check((mem[TB_FIELD] == 0x30u), "sw7 digit 0");
        check((mem[TB_FIELD + 1u] == 0x30u), "sw7 digit 1");
        check((mem[TB_FIELD + 2u] == 0), "sw7 nul");
        check((mem[TB_FIELD + 3u] == BF_SENT), "sw7 stop");
        check((mem[TB_DESC] == 0x13u), "sw7 column");
        check((mem[TB_DESC + 1u] == 0x01u), "sw7 row");
        check((mem[TB_DESC + 6u] == 0), "sw7 link");
        check((tb_stage.entry == 0x3520u), "sw7 entry");
    }

    /* $28624: the score uploader. */
    /* SU0: $28624 count 2, flag 0x1 */
    {
        const uint8_t *mem = mem_image;

        base_su(2, 1, 1234, 9999);
        run_28624();
        check((mem[TB_FIELD + 0u] == 0x31u), "su0 byte 0");
        check((mem[TB_FIELD + 1u] == 0x2Cu), "su0 byte 1");
        check((mem[TB_FIELD + 2u] == 0x32u), "su0 byte 2");
        check((mem[TB_FIELD + 3u] == 0x33u), "su0 byte 3");
        check((mem[TB_FIELD + 4u] == 0x34u), "su0 byte 4");
        check((mem[TB_FIELD + 5u] == 0), "su0 nul");
        check((mem[SU_DESC] == 0x03u), "su0 column");
        check((mem[SU_DESC + 1u] == 0x02u), "su0 row");
        check((mem[SU_FLAG] == 0), "su0 cleared");
    }

    /* SU1: $28624 count 2, flag 0x2 */
    {
        const uint8_t *mem = mem_image;

        base_su(2, 2, 1234, 9999);
        run_28624();
        check((mem[TB_FIELD + 0u] == 0x39u), "su1 byte 0");
        check((mem[TB_FIELD + 1u] == 0x2Cu), "su1 byte 1");
        check((mem[TB_FIELD + 2u] == 0x39u), "su1 byte 2");
        check((mem[TB_FIELD + 3u] == 0x39u), "su1 byte 3");
        check((mem[TB_FIELD + 4u] == 0x39u), "su1 byte 4");
        check((mem[TB_FIELD + 5u] == 0), "su1 nul");
        check((mem[SU_DESC] == 0x20u), "su1 column");
        check((mem[SU_DESC + 1u] == 0x02u), "su1 row");
        check((mem[SU_FLAG] == 0), "su1 cleared");
    }

    /* SU2: $28624 count 2, flag 0x3 */
    {
        const uint8_t *mem = mem_image;

        base_su(2, 3, 1234, 9999);
        run_28624();
        check((mem[TB_FIELD + 0u] == 0x39u), "su2 byte 0");
        check((mem[TB_FIELD + 1u] == 0x2Cu), "su2 byte 1");
        check((mem[TB_FIELD + 2u] == 0x39u), "su2 byte 2");
        check((mem[TB_FIELD + 3u] == 0x39u), "su2 byte 3");
        check((mem[TB_FIELD + 4u] == 0x39u), "su2 byte 4");
        check((mem[TB_FIELD + 5u] == 0), "su2 nul");
        check((mem[SU_DESC] == 0x20u), "su2 column");
        check((mem[SU_DESC + 1u] == 0x02u), "su2 row");
        check((mem[SU_FLAG] == 0), "su2 cleared");
    }

    /* SU3: $28624 count 0, flag 0x3 */
    {
        const uint8_t *mem = mem_image;

        base_su(0, 3, 1234, 9999);
        run_28624();
        check((mem[TB_FIELD] == BF_SENT), "su3 untouched");
        check((mem[SU_FLAG] == 0), "su3 cleared");
    }

    /* SU4: $28624 count 1, flag 0x80 */
    {
        const uint8_t *mem = mem_image;

        base_su(1, 128, 1234, 9999);
        run_28624();
        check((mem[TB_FIELD] == BF_SENT), "su4 untouched");
        check((mem[SU_FLAG] == 0), "su4 cleared");
    }

    /* SU5: $28624 count 1, flag 0x1 */
    {
        const uint8_t *mem = mem_image;

        base_su(1, 1, 1234567, 0);
        run_28624();
        check((mem[TB_FIELD + 0u] == 0x31u), "su5 byte 0");
        check((mem[TB_FIELD + 1u] == 0x2Cu), "su5 byte 1");
        check((mem[TB_FIELD + 2u] == 0x32u), "su5 byte 2");
        check((mem[TB_FIELD + 3u] == 0x33u), "su5 byte 3");
        check((mem[TB_FIELD + 4u] == 0x34u), "su5 byte 4");
        check((mem[TB_FIELD + 5u] == 0x2Cu), "su5 byte 5");
        check((mem[TB_FIELD + 6u] == 0x35u), "su5 byte 6");
        check((mem[TB_FIELD + 7u] == 0x36u), "su5 byte 7");
        check((mem[TB_FIELD + 8u] == 0x37u), "su5 byte 8");
        check((mem[TB_FIELD + 9u] == 0), "su5 nul");
        check((mem[SU_DESC] == 0x03u), "su5 column");
        check((mem[SU_DESC + 1u] == 0x02u), "su5 row");
        check((mem[SU_FLAG] == 0), "su5 cleared");
    }

    /* $283C2: the pen-table init. */
    /* PN0: $283C2 mode 0, count 1: 192 words */
    {
        static const struct pn_word want[] = {
            {0x0000u, 0x3400u}, {0x0002u, 0x3400u}, {0x0004u, 0x3400u},
            {0x0006u, 0x1C40u}, {0x004Eu, 0x3400u}, {0x0050u, 0x3400u},
            {0x0052u, 0x3400u}, {0x0080u, 0x3400u}, {0x0082u, 0x3400u},
            {0x0084u, 0x3400u}, {0x0088u, 0x1C41u}, {0x00CEu, 0x3400u},
            {0x00D0u, 0x3400u}, {0x00D2u, 0x3400u}, {0x0100u, 0x3400u},
            {0x0102u, 0x3400u}, {0x0104u, 0x3400u}, {0x010Au, 0x1C42u},
            {0x014Eu, 0x3400u}, {0x0150u, 0x3400u}, {0x0152u, 0x3400u},
            {0x0180u, 0x3400u}, {0x0182u, 0x3400u}, {0x0184u, 0x3400u},
            {0x018Cu, 0x1C43u}, {0x01CEu, 0x3400u}, {0x01D0u, 0x3400u},
            {0x01D2u, 0x3400u}, {0x0200u, 0x3400u}, {0x0202u, 0x3400u},
            {0x0204u, 0x3400u}, {0x020Eu, 0x1C44u}, {0x024Eu, 0x3400u},
            {0x0250u, 0x3400u}, {0x0252u, 0x3400u}, {0x0280u, 0x3400u},
            {0x0282u, 0x3400u}, {0x0284u, 0x3400u}, {0x0290u, 0x1C45u},
            {0x02CEu, 0x3400u}, {0x02D0u, 0x3400u}, {0x02D2u, 0x3400u},
            {0x0300u, 0x3400u}, {0x0302u, 0x3400u}, {0x0304u, 0x3400u},
            {0x0312u, 0x1C46u}, {0x034Eu, 0x3400u}, {0x0350u, 0x3400u},
            {0x0352u, 0x3400u}, {0x0380u, 0x3400u}, {0x0382u, 0x3400u},
            {0x0384u, 0x3400u}, {0x0394u, 0x1C47u}, {0x03CEu, 0x3400u},
            {0x03D0u, 0x3400u}, {0x03D2u, 0x3400u}, {0x0400u, 0x3400u},
            {0x0402u, 0x3400u}, {0x0404u, 0x3400u}, {0x0416u, 0x1C48u},
            {0x044Eu, 0x3400u}, {0x0450u, 0x3400u}, {0x0452u, 0x3400u},
            {0x0480u, 0x3400u}, {0x0482u, 0x3400u}, {0x0484u, 0x3400u},
            {0x0498u, 0x1C49u}, {0x04CEu, 0x3400u}, {0x04D0u, 0x3400u},
            {0x04D2u, 0x3400u}, {0x0500u, 0x3400u}, {0x0502u, 0x3400u},
            {0x0504u, 0x3400u}, {0x051Au, 0x1C4Au}, {0x054Eu, 0x3400u},
            {0x0550u, 0x3400u}, {0x0552u, 0x3400u}, {0x0580u, 0x3400u},
            {0x0582u, 0x3400u}, {0x0584u, 0x3400u}, {0x059Cu, 0x1C4Bu},
            {0x05CEu, 0x3400u}, {0x05D0u, 0x3400u}, {0x05D2u, 0x3400u},
            {0x0600u, 0x3400u}, {0x0602u, 0x3400u}, {0x0604u, 0x3400u},
            {0x064Eu, 0x3400u}, {0x0650u, 0x3400u}, {0x0652u, 0x3400u},
            {0x0680u, 0x3400u}, {0x0682u, 0x3400u}, {0x0684u, 0x3400u},
            {0x06CEu, 0x3400u}, {0x06D0u, 0x3400u}, {0x06D2u, 0x3400u},
            {0x0700u, 0x3400u}, {0x0702u, 0x3400u}, {0x0704u, 0x3400u},
            {0x074Eu, 0x3400u}, {0x0750u, 0x3400u}, {0x0752u, 0x3400u},
            {0x0780u, 0x3400u}, {0x0782u, 0x3400u}, {0x0784u, 0x3400u},
            {0x07CEu, 0x3400u}, {0x07D0u, 0x3400u}, {0x07D2u, 0x3400u},
            {0x0800u, 0x3400u}, {0x0802u, 0x3400u}, {0x0804u, 0x3400u},
            {0x084Eu, 0x3400u}, {0x0850u, 0x3400u}, {0x0852u, 0x3400u},
            {0x0880u, 0x3400u}, {0x0882u, 0x3400u}, {0x0884u, 0x3400u},
            {0x08CEu, 0x3400u}, {0x08D0u, 0x3400u}, {0x08D2u, 0x3400u},
            {0x0900u, 0x3400u}, {0x0902u, 0x3400u}, {0x0904u, 0x3400u},
            {0x094Eu, 0x3400u}, {0x0950u, 0x3400u}, {0x0952u, 0x3400u},
            {0x0980u, 0x3400u}, {0x0982u, 0x3400u}, {0x0984u, 0x3400u},
            {0x09CEu, 0x3400u}, {0x09D0u, 0x3400u}, {0x09D2u, 0x3400u},
            {0x0A00u, 0x3400u}, {0x0A02u, 0x3400u}, {0x0A04u, 0x3400u},
            {0x0A4Eu, 0x3400u}, {0x0A50u, 0x3400u}, {0x0A52u, 0x3400u},
            {0x0A80u, 0x3400u}, {0x0A82u, 0x3400u}, {0x0A84u, 0x3400u},
            {0x0ACEu, 0x3400u}, {0x0AD0u, 0x3400u}, {0x0AD2u, 0x3400u},
            {0x0B00u, 0x3400u}, {0x0B02u, 0x3400u}, {0x0B04u, 0x3400u},
            {0x0B4Eu, 0x3400u}, {0x0B50u, 0x3400u}, {0x0B52u, 0x3400u},
            {0x0B80u, 0x3400u}, {0x0B82u, 0x3400u}, {0x0B84u, 0x3400u},
            {0x0BCEu, 0x3400u}, {0x0BD0u, 0x3400u}, {0x0BD2u, 0x3400u},
            {0x0C00u, 0x3400u}, {0x0C02u, 0x3400u}, {0x0C04u, 0x3400u},
            {0x0C4Eu, 0x3400u}, {0x0C50u, 0x3400u}, {0x0C52u, 0x3400u},
            {0x0C80u, 0x3400u}, {0x0C82u, 0x3400u}, {0x0C84u, 0x3400u},
            {0x0CCEu, 0x3400u}, {0x0CD0u, 0x3400u}, {0x0CD2u, 0x3400u},
            {0x0D00u, 0x3400u}, {0x0D02u, 0x3400u}, {0x0D04u, 0x3400u},
            {0x0D4Eu, 0x3400u}, {0x0D50u, 0x3400u}, {0x0D52u, 0x3400u},
            {0x0D80u, 0x3400u}, {0x0D82u, 0x3400u}, {0x0D84u, 0x3400u},
            {0x0DCEu, 0x3400u}, {0x0DD0u, 0x3400u}, {0x0DD2u, 0x3400u},
            {0x0E00u, 0x3400u}, {0x0E02u, 0x3400u}, {0x0E04u, 0x3400u},
            {0x0E4Eu, 0x3400u}, {0x0E50u, 0x3400u}, {0x0E52u, 0x3400u},
            {0x0E80u, 0x3400u}, {0x0E82u, 0x3400u}, {0x0E84u, 0x3400u},
            {0x0ECEu, 0x3400u}, {0x0ED0u, 0x3400u}, {0x0ED2u, 0x3400u},
        };

        base_pn(0, 1);
        run_283c2();
        check((pn_verify(want, sizeof want / sizeof want[0])), "pn0 words");
        check((pn_written() == 192u), "pn0 count");
    }

    /* PN1: $283C2 mode 0, count 2: 200 words */
    {
        static const struct pn_word want[] = {
            {0x0000u, 0x3400u}, {0x0002u, 0x1C40u}, {0x0004u, 0x3400u},
            {0x004Eu, 0x3400u}, {0x0050u, 0x3400u}, {0x0052u, 0x3400u},
            {0x0080u, 0x3400u}, {0x0082u, 0x3400u}, {0x0084u, 0x1C41u},
            {0x00CEu, 0x3400u}, {0x00D0u, 0x3400u}, {0x00D2u, 0x3400u},
            {0x0100u, 0x3400u}, {0x0102u, 0x3400u}, {0x0104u, 0x3400u},
            {0x0106u, 0x1C42u}, {0x014Eu, 0x3400u}, {0x0150u, 0x3400u},
            {0x0152u, 0x3400u}, {0x0180u, 0x3400u}, {0x0182u, 0x3400u},
            {0x0184u, 0x3400u}, {0x0188u, 0x1C43u}, {0x01CEu, 0x3400u},
            {0x01D0u, 0x3400u}, {0x01D2u, 0x3400u}, {0x0200u, 0x3400u},
            {0x0202u, 0x3400u}, {0x0204u, 0x3400u}, {0x020Au, 0x1C44u},
            {0x024Eu, 0x3400u}, {0x0250u, 0x3400u}, {0x0252u, 0x3400u},
            {0x0280u, 0x3400u}, {0x0282u, 0x3400u}, {0x0284u, 0x3400u},
            {0x028Cu, 0x1C45u}, {0x02CEu, 0x3400u}, {0x02D0u, 0x3400u},
            {0x02D2u, 0x3400u}, {0x0300u, 0x3400u}, {0x0302u, 0x3400u},
            {0x0304u, 0x3400u}, {0x030Eu, 0x1C46u}, {0x034Eu, 0x3400u},
            {0x0350u, 0x3400u}, {0x0352u, 0x3400u}, {0x0380u, 0x3400u},
            {0x0382u, 0x3400u}, {0x0384u, 0x3400u}, {0x0390u, 0x1C47u},
            {0x03CEu, 0x3400u}, {0x03D0u, 0x3400u}, {0x03D2u, 0x3400u},
            {0x0400u, 0x3400u}, {0x0402u, 0x3400u}, {0x0404u, 0x3400u},
            {0x0412u, 0x1C48u}, {0x044Eu, 0x3400u}, {0x0450u, 0x3400u},
            {0x0452u, 0x3400u}, {0x0480u, 0x3400u}, {0x0482u, 0x3400u},
            {0x0484u, 0x3400u}, {0x0494u, 0x1C49u}, {0x04CEu, 0x3400u},
            {0x04D0u, 0x3400u}, {0x04D2u, 0x3400u}, {0x0500u, 0x3400u},
            {0x0502u, 0x3400u}, {0x0504u, 0x3400u}, {0x0516u, 0x1C4Au},
            {0x054Eu, 0x3400u}, {0x0550u, 0x3400u}, {0x0552u, 0x3400u},
            {0x0580u, 0x3400u}, {0x0582u, 0x3400u}, {0x0584u, 0x3400u},
            {0x0598u, 0x1C4Bu}, {0x05CEu, 0x3400u}, {0x05D0u, 0x3400u},
            {0x05D2u, 0x3400u}, {0x0600u, 0x3400u}, {0x0602u, 0x3400u},
            {0x0604u, 0x3400u}, {0x061Au, 0x1C4Cu}, {0x064Eu, 0x3400u},
            {0x0650u, 0x3400u}, {0x0652u, 0x3400u}, {0x0680u, 0x3400u},
            {0x0682u, 0x3400u}, {0x0684u, 0x3400u}, {0x069Cu, 0x1C4Du},
            {0x06CEu, 0x3400u}, {0x06D0u, 0x3400u}, {0x06D2u, 0x3400u},
            {0x0700u, 0x3400u}, {0x0702u, 0x3400u}, {0x0704u, 0x3400u},
            {0x071Eu, 0x1C4Eu}, {0x074Eu, 0x3400u}, {0x0750u, 0x3400u},
            {0x0752u, 0x3400u}, {0x0780u, 0x3400u}, {0x0782u, 0x1C4Fu},
            {0x0784u, 0x3400u}, {0x07CEu, 0x3400u}, {0x07D0u, 0x3400u},
            {0x07D2u, 0x3400u}, {0x0800u, 0x3400u}, {0x0802u, 0x3400u},
            {0x0804u, 0x1C50u}, {0x084Eu, 0x3400u}, {0x0850u, 0x3400u},
            {0x0852u, 0x3400u}, {0x0880u, 0x3400u}, {0x0882u, 0x3400u},
            {0x0884u, 0x3400u}, {0x0886u, 0x1C51u}, {0x08CEu, 0x3400u},
            {0x08D0u, 0x3400u}, {0x08D2u, 0x3400u}, {0x0900u, 0x3400u},
            {0x0902u, 0x3400u}, {0x0904u, 0x3400u}, {0x0908u, 0x1C52u},
            {0x094Eu, 0x3400u}, {0x0950u, 0x3400u}, {0x0952u, 0x3400u},
            {0x0980u, 0x3400u}, {0x0982u, 0x3400u}, {0x0984u, 0x3400u},
            {0x098Au, 0x1C53u}, {0x09CEu, 0x3400u}, {0x09D0u, 0x3400u},
            {0x09D2u, 0x3400u}, {0x0A00u, 0x3400u}, {0x0A02u, 0x3400u},
            {0x0A04u, 0x3400u}, {0x0A0Cu, 0x1C54u}, {0x0A4Eu, 0x3400u},
            {0x0A50u, 0x3400u}, {0x0A52u, 0x3400u}, {0x0A80u, 0x3400u},
            {0x0A82u, 0x3400u}, {0x0A84u, 0x3400u}, {0x0A8Eu, 0x1C55u},
            {0x0ACEu, 0x3400u}, {0x0AD0u, 0x3400u}, {0x0AD2u, 0x3400u},
            {0x0B00u, 0x3400u}, {0x0B02u, 0x3400u}, {0x0B04u, 0x3400u},
            {0x0B10u, 0x1C56u}, {0x0B4Eu, 0x3400u}, {0x0B50u, 0x3400u},
            {0x0B52u, 0x3400u}, {0x0B80u, 0x3400u}, {0x0B82u, 0x3400u},
            {0x0B84u, 0x3400u}, {0x0B92u, 0x1C57u}, {0x0BCEu, 0x3400u},
            {0x0BD0u, 0x3400u}, {0x0BD2u, 0x3400u}, {0x0C00u, 0x3400u},
            {0x0C02u, 0x3400u}, {0x0C04u, 0x3400u}, {0x0C4Eu, 0x3400u},
            {0x0C50u, 0x3400u}, {0x0C52u, 0x3400u}, {0x0C80u, 0x3400u},
            {0x0C82u, 0x3400u}, {0x0C84u, 0x3400u}, {0x0CCEu, 0x3400u},
            {0x0CD0u, 0x3400u}, {0x0CD2u, 0x3400u}, {0x0D00u, 0x3400u},
            {0x0D02u, 0x3400u}, {0x0D04u, 0x3400u}, {0x0D4Eu, 0x3400u},
            {0x0D50u, 0x3400u}, {0x0D52u, 0x3400u}, {0x0D80u, 0x3400u},
            {0x0D82u, 0x3400u}, {0x0D84u, 0x3400u}, {0x0DCEu, 0x3400u},
            {0x0DD0u, 0x3400u}, {0x0DD2u, 0x3400u}, {0x0E00u, 0x3400u},
            {0x0E02u, 0x3400u}, {0x0E04u, 0x3400u}, {0x0E4Eu, 0x3400u},
            {0x0E50u, 0x3400u}, {0x0E52u, 0x3400u}, {0x0E80u, 0x3400u},
            {0x0E82u, 0x3400u}, {0x0E84u, 0x3400u}, {0x0ECEu, 0x3400u},
            {0x0ED0u, 0x3400u}, {0x0ED2u, 0x3400u},
        };

        base_pn(0, 2);
        run_283c2();
        check((pn_verify(want, sizeof want / sizeof want[0])), "pn1 words");
        check((pn_written() == 200u), "pn1 count");
    }

    /* PN2: $283C2 mode 0, count 0: 200 words */
    {
        static const struct pn_word want[] = {
            {0x0000u, 0x3400u}, {0x0002u, 0x1C40u}, {0x0004u, 0x3400u},
            {0x004Eu, 0x3400u}, {0x0050u, 0x3400u}, {0x0052u, 0x3400u},
            {0x0080u, 0x3400u}, {0x0082u, 0x3400u}, {0x0084u, 0x1C41u},
            {0x00CEu, 0x3400u}, {0x00D0u, 0x3400u}, {0x00D2u, 0x3400u},
            {0x0100u, 0x3400u}, {0x0102u, 0x3400u}, {0x0104u, 0x3400u},
            {0x0106u, 0x1C42u}, {0x014Eu, 0x3400u}, {0x0150u, 0x3400u},
            {0x0152u, 0x3400u}, {0x0180u, 0x3400u}, {0x0182u, 0x3400u},
            {0x0184u, 0x3400u}, {0x0188u, 0x1C43u}, {0x01CEu, 0x3400u},
            {0x01D0u, 0x3400u}, {0x01D2u, 0x3400u}, {0x0200u, 0x3400u},
            {0x0202u, 0x3400u}, {0x0204u, 0x3400u}, {0x020Au, 0x1C44u},
            {0x024Eu, 0x3400u}, {0x0250u, 0x3400u}, {0x0252u, 0x3400u},
            {0x0280u, 0x3400u}, {0x0282u, 0x3400u}, {0x0284u, 0x3400u},
            {0x028Cu, 0x1C45u}, {0x02CEu, 0x3400u}, {0x02D0u, 0x3400u},
            {0x02D2u, 0x3400u}, {0x0300u, 0x3400u}, {0x0302u, 0x3400u},
            {0x0304u, 0x3400u}, {0x030Eu, 0x1C46u}, {0x034Eu, 0x3400u},
            {0x0350u, 0x3400u}, {0x0352u, 0x3400u}, {0x0380u, 0x3400u},
            {0x0382u, 0x3400u}, {0x0384u, 0x3400u}, {0x0390u, 0x1C47u},
            {0x03CEu, 0x3400u}, {0x03D0u, 0x3400u}, {0x03D2u, 0x3400u},
            {0x0400u, 0x3400u}, {0x0402u, 0x3400u}, {0x0404u, 0x3400u},
            {0x0412u, 0x1C48u}, {0x044Eu, 0x3400u}, {0x0450u, 0x3400u},
            {0x0452u, 0x3400u}, {0x0480u, 0x3400u}, {0x0482u, 0x3400u},
            {0x0484u, 0x3400u}, {0x0494u, 0x1C49u}, {0x04CEu, 0x3400u},
            {0x04D0u, 0x3400u}, {0x04D2u, 0x3400u}, {0x0500u, 0x3400u},
            {0x0502u, 0x3400u}, {0x0504u, 0x3400u}, {0x0516u, 0x1C4Au},
            {0x054Eu, 0x3400u}, {0x0550u, 0x3400u}, {0x0552u, 0x3400u},
            {0x0580u, 0x3400u}, {0x0582u, 0x3400u}, {0x0584u, 0x3400u},
            {0x0598u, 0x1C4Bu}, {0x05CEu, 0x3400u}, {0x05D0u, 0x3400u},
            {0x05D2u, 0x3400u}, {0x0600u, 0x3400u}, {0x0602u, 0x3400u},
            {0x0604u, 0x3400u}, {0x061Au, 0x1C4Cu}, {0x064Eu, 0x3400u},
            {0x0650u, 0x3400u}, {0x0652u, 0x3400u}, {0x0680u, 0x3400u},
            {0x0682u, 0x3400u}, {0x0684u, 0x3400u}, {0x069Cu, 0x1C4Du},
            {0x06CEu, 0x3400u}, {0x06D0u, 0x3400u}, {0x06D2u, 0x3400u},
            {0x0700u, 0x3400u}, {0x0702u, 0x3400u}, {0x0704u, 0x3400u},
            {0x071Eu, 0x1C4Eu}, {0x074Eu, 0x3400u}, {0x0750u, 0x3400u},
            {0x0752u, 0x3400u}, {0x0780u, 0x3400u}, {0x0782u, 0x1C4Fu},
            {0x0784u, 0x3400u}, {0x07CEu, 0x3400u}, {0x07D0u, 0x3400u},
            {0x07D2u, 0x3400u}, {0x0800u, 0x3400u}, {0x0802u, 0x3400u},
            {0x0804u, 0x1C50u}, {0x084Eu, 0x3400u}, {0x0850u, 0x3400u},
            {0x0852u, 0x3400u}, {0x0880u, 0x3400u}, {0x0882u, 0x3400u},
            {0x0884u, 0x3400u}, {0x0886u, 0x1C51u}, {0x08CEu, 0x3400u},
            {0x08D0u, 0x3400u}, {0x08D2u, 0x3400u}, {0x0900u, 0x3400u},
            {0x0902u, 0x3400u}, {0x0904u, 0x3400u}, {0x0908u, 0x1C52u},
            {0x094Eu, 0x3400u}, {0x0950u, 0x3400u}, {0x0952u, 0x3400u},
            {0x0980u, 0x3400u}, {0x0982u, 0x3400u}, {0x0984u, 0x3400u},
            {0x098Au, 0x1C53u}, {0x09CEu, 0x3400u}, {0x09D0u, 0x3400u},
            {0x09D2u, 0x3400u}, {0x0A00u, 0x3400u}, {0x0A02u, 0x3400u},
            {0x0A04u, 0x3400u}, {0x0A0Cu, 0x1C54u}, {0x0A4Eu, 0x3400u},
            {0x0A50u, 0x3400u}, {0x0A52u, 0x3400u}, {0x0A80u, 0x3400u},
            {0x0A82u, 0x3400u}, {0x0A84u, 0x3400u}, {0x0A8Eu, 0x1C55u},
            {0x0ACEu, 0x3400u}, {0x0AD0u, 0x3400u}, {0x0AD2u, 0x3400u},
            {0x0B00u, 0x3400u}, {0x0B02u, 0x3400u}, {0x0B04u, 0x3400u},
            {0x0B10u, 0x1C56u}, {0x0B4Eu, 0x3400u}, {0x0B50u, 0x3400u},
            {0x0B52u, 0x3400u}, {0x0B80u, 0x3400u}, {0x0B82u, 0x3400u},
            {0x0B84u, 0x3400u}, {0x0B92u, 0x1C57u}, {0x0BCEu, 0x3400u},
            {0x0BD0u, 0x3400u}, {0x0BD2u, 0x3400u}, {0x0C00u, 0x3400u},
            {0x0C02u, 0x3400u}, {0x0C04u, 0x3400u}, {0x0C4Eu, 0x3400u},
            {0x0C50u, 0x3400u}, {0x0C52u, 0x3400u}, {0x0C80u, 0x3400u},
            {0x0C82u, 0x3400u}, {0x0C84u, 0x3400u}, {0x0CCEu, 0x3400u},
            {0x0CD0u, 0x3400u}, {0x0CD2u, 0x3400u}, {0x0D00u, 0x3400u},
            {0x0D02u, 0x3400u}, {0x0D04u, 0x3400u}, {0x0D4Eu, 0x3400u},
            {0x0D50u, 0x3400u}, {0x0D52u, 0x3400u}, {0x0D80u, 0x3400u},
            {0x0D82u, 0x3400u}, {0x0D84u, 0x3400u}, {0x0DCEu, 0x3400u},
            {0x0DD0u, 0x3400u}, {0x0DD2u, 0x3400u}, {0x0E00u, 0x3400u},
            {0x0E02u, 0x3400u}, {0x0E04u, 0x3400u}, {0x0E4Eu, 0x3400u},
            {0x0E50u, 0x3400u}, {0x0E52u, 0x3400u}, {0x0E80u, 0x3400u},
            {0x0E82u, 0x3400u}, {0x0E84u, 0x3400u}, {0x0ECEu, 0x3400u},
            {0x0ED0u, 0x3400u}, {0x0ED2u, 0x3400u},
        };

        base_pn(0, 0);
        run_283c2();
        check((pn_verify(want, sizeof want / sizeof want[0])), "pn2 words");
        check((pn_written() == 200u), "pn2 count");
    }

    /* PN3: $283C2 mode 1, count 1: 76 words */
    {
        static const struct pn_word want[] = {
            {0x0018u, 0x3400u}, {0x001Au, 0x3400u}, {0x001Cu, 0x3400u},
            {0x001Eu, 0x3400u}, {0x0020u, 0x3400u}, {0x0022u, 0x3400u},
            {0x0024u, 0x3400u}, {0x0026u, 0x3400u}, {0x0028u, 0x3400u},
            {0x002Au, 0x3400u}, {0x002Cu, 0x3400u}, {0x002Eu, 0x3400u},
            {0x0030u, 0x3400u}, {0x0032u, 0x3400u}, {0x0034u, 0x3400u},
            {0x0036u, 0x3400u}, {0x0038u, 0x3400u}, {0x003Au, 0x3400u},
            {0x003Cu, 0x3400u}, {0x003Eu, 0x3400u}, {0x0040u, 0x3400u},
            {0x0042u, 0x3400u}, {0x0044u, 0x3400u}, {0x0046u, 0x3400u},
            {0x0048u, 0x3400u}, {0x004Au, 0x3400u}, {0x004Cu, 0x3400u},
            {0x004Eu, 0x3400u}, {0x0050u, 0x3400u}, {0x0052u, 0x3400u},
            {0x0054u, 0x3400u}, {0x0056u, 0x3400u}, {0x0066u, 0x3400u},
            {0x0068u, 0x3400u}, {0x006Au, 0x3400u}, {0x006Cu, 0x3400u},
            {0x006Eu, 0x3400u}, {0x0070u, 0x3400u}, {0x0072u, 0x3400u},
            {0x0074u, 0x3400u}, {0x0076u, 0x3400u}, {0x0078u, 0x3400u},
            {0x007Au, 0x3400u}, {0x007Cu, 0x3400u}, {0x007Eu, 0x3400u},
            {0x0080u, 0x3400u}, {0x0082u, 0x3400u}, {0x0084u, 0x3400u},
            {0x0086u, 0x3400u}, {0x0088u, 0x3400u}, {0x008Au, 0x3400u},
            {0x008Cu, 0x3400u}, {0x008Eu, 0x3400u}, {0x0090u, 0x3400u},
            {0x0092u, 0x3400u}, {0x0094u, 0x3400u}, {0x0096u, 0x3400u},
            {0x0098u, 0x3400u}, {0x009Au, 0x3400u}, {0x009Cu, 0x3400u},
            {0x009Eu, 0x3400u}, {0x00A0u, 0x3400u}, {0x00A2u, 0x3400u},
            {0x00A4u, 0x3400u}, {0x01D2u, 0x1C40u}, {0x0250u, 0x1C41u},
            {0x02CEu, 0x1C42u}, {0x034Cu, 0x1C43u}, {0x03CAu, 0x1C44u},
            {0x0448u, 0x1C45u}, {0x04C6u, 0x1C46u}, {0x0544u, 0x1C47u},
            {0x05C2u, 0x1C48u}, {0x0640u, 0x1C49u}, {0x06BEu, 0x1C4Au},
            {0x073Cu, 0x1C4Bu},
        };

        base_pn(1, 1);
        run_283c2();
        check((pn_verify(want, sizeof want / sizeof want[0])), "pn3 words");
        check((pn_written() == 76u), "pn3 count");
    }

    {
        const uint8_t *mem = mem_image;

        base_arms();
        run_armreset();
        /* generated by tests/models/setup_model.py */
    /* AR: all six arm-record arrays reset */
    check((mem[0x401A10] == 0), "ar t0f0 st");
    check((mem[0x401A11] == 0), "ar t0f0 idx");
    check((mem[0x401A48] == 0), "ar t0f1 st");
    check((mem[0x401A49] == 1), "ar t0f1 idx");
    check((mem[0x401A80] == 0), "ar t0f2 st");
    check((mem[0x401A81] == 2), "ar t0f2 idx");
    check((mem[0x401AB8] == 0), "ar t0f3 st");
    check((mem[0x401AB9] == 3), "ar t0f3 idx");
    check((mem[0x401AF0] == 0), "ar t0f4 st");
    check((mem[0x401AF1] == 4), "ar t0f4 idx");
    check((mem[0x401B28] == 0), "ar t0f5 st");
    check((mem[0x401B29] == 5), "ar t0f5 idx");
    check((mem[0x401B60] == 0), "ar t0f6 st");
    check((mem[0x401B61] == 6), "ar t0f6 idx");
    check((mem[0x401B98] == 0), "ar t0f7 st");
    check((mem[0x401B99] == 7), "ar t0f7 idx");
    check((mem[0x401BD0] == 0), "ar t0f8 st");
    check((mem[0x401BD1] == 8), "ar t0f8 idx");
    check((mem[0x401C08] == 0), "ar t0f9 st");
    check((mem[0x401C09] == 9), "ar t0f9 idx");
    check((mem[0x401C40] == 0x5A), "ar t0f past st");
    check((mem[0x401C41] == 0x5A), "ar t0f past idx");
    check((mem[0x401A17] == 0x5A), "ar t0f0 1f kept");
    check((get32(mem, 0x401A04) == 0xA5A5A5A5u), "ar t0f0 c kept");
    check((mem[0x4018A8] == 0), "ar t7890 st");
    check((mem[0x4018A9] == 0), "ar t7890 idx");
    check((mem[0x4018D0] == 0), "ar t7891 st");
    check((mem[0x4018D1] == 1), "ar t7891 idx");
    check((mem[0x4018F8] == 0), "ar t7892 st");
    check((mem[0x4018F9] == 2), "ar t7892 idx");
    check((mem[0x401920] == 0), "ar t7893 st");
    check((mem[0x401921] == 3), "ar t7893 idx");
    check((mem[0x401948] == 0), "ar t7894 st");
    check((mem[0x401949] == 4), "ar t7894 idx");
    check((mem[0x401970] == 0), "ar t7895 st");
    check((mem[0x401971] == 5), "ar t7895 idx");
    check((mem[0x401998] == 0), "ar t7896 st");
    check((mem[0x401999] == 6), "ar t7896 idx");
    check((mem[0x4019C0] == 0), "ar t7897 st");
    check((mem[0x4019C1] == 7), "ar t7897 idx");
    check((mem[0x4019E8] == 0), "ar t7898 st");
    check((mem[0x4019E9] == 8), "ar t7898 idx");
    check((mem[0x401A10] == 0x00), "ar t789 past st");
    check((mem[0x401A11] == 0x00), "ar t789 past idx");
    check((mem[0x4018AF] == 0x5A), "ar t7890 1f kept");
    check((get32(mem, 0x40189C) == 0xA5A5A5A5u), "ar t7890 c kept");
    check((mem[0x40149A] == 0), "ar t0e0 st");
    check((mem[0x40149B] == 0), "ar t0e0 idx");
    check((mem[0x4014DC] == 0), "ar t0e1 st");
    check((mem[0x4014DD] == 1), "ar t0e1 idx");
    check((mem[0x40151E] == 0), "ar t0e2 st");
    check((mem[0x40151F] == 2), "ar t0e2 idx");
    check((mem[0x401560] == 0), "ar t0e3 st");
    check((mem[0x401561] == 3), "ar t0e3 idx");
    check((mem[0x4015A2] == 0), "ar t0e4 st");
    check((mem[0x4015A3] == 4), "ar t0e4 idx");
    check((mem[0x4015E4] == 0), "ar t0e5 st");
    check((mem[0x4015E5] == 5), "ar t0e5 idx");
    check((mem[0x401626] == 0), "ar t0e6 st");
    check((mem[0x401627] == 6), "ar t0e6 idx");
    check((mem[0x401668] == 0x5A), "ar t0e past st");
    check((mem[0x401669] == 0x5A), "ar t0e past idx");
    check((mem[0x4014A1] == 0x5A), "ar t0e0 1f kept");
    check((get32(mem, 0x40148E) == 0xA5A5A5A5u), "ar t0e0 c kept");
    check((mem[0x40131A] == 0), "ar t40 st");
    check((mem[0x40131B] == 0), "ar t40 idx");
    check((mem[0x40137A] == 0), "ar t41 st");
    check((mem[0x40137B] == 1), "ar t41 idx");
    check((mem[0x4013DA] == 0), "ar t42 st");
    check((mem[0x4013DB] == 2), "ar t42 idx");
    check((mem[0x40143A] == 0), "ar t43 st");
    check((mem[0x40143B] == 3), "ar t43 idx");
    check((mem[0x40149A] == 0x00), "ar t4 past st");
    check((mem[0x40149B] == 0x00), "ar t4 past idx");
    check((mem[0x401321] == 0x5A), "ar t40 1f kept");
    check((get32(mem, 0x40130E) == 0xA5A5A5A5u), "ar t40 c kept");
    check((mem[0x4009BC] == 0), "ar marb0 st");
    check((mem[0x4009BD] == 0), "ar marb0 idx");
    check((mem[0x400A38] == 0), "ar marb1 st");
    check((mem[0x400A39] == 1), "ar marb1 idx");
    check((mem[0x400AB4] == 0x00), "ar marb past st");
    check((mem[0x400AB5] == 0x00), "ar marb past idx");
    check((mem[0x4009C3] == 0x5A), "ar marb0 1f kept");
    check((get32(mem, 0x4009B0) == 0xA5A5A5A5u), "ar marb0 c kept");
    check((mem[0x400AB4] == 0), "ar drive0 st");
    check((mem[0x400AB5] == 0), "ar drive0 idx");
    check((get32(mem, 0x400AA8) == 0), "ar drive0 c");
    check((get32(mem, 0x400AAC) == 0), "ar drive0 10");
    check((mem[0x400ABB] == 0), "ar drive0 1f");
    check((mem[0x400B0A] == 0), "ar drive1 st");
    check((mem[0x400B0B] == 1), "ar drive1 idx");
    check((get32(mem, 0x400AFE) == 0), "ar drive1 c");
    check((get32(mem, 0x400B02) == 0), "ar drive1 10");
    check((mem[0x400B11] == 0), "ar drive1 1f");
    check((mem[0x400B60] == 0), "ar drive2 st");
    check((mem[0x400B61] == 2), "ar drive2 idx");
    check((get32(mem, 0x400B54) == 0), "ar drive2 c");
    check((get32(mem, 0x400B58) == 0), "ar drive2 10");
    check((mem[0x400B67] == 0), "ar drive2 1f");
    check((mem[0x400BB6] == 0), "ar drive3 st");
    check((mem[0x400BB7] == 3), "ar drive3 idx");
    check((get32(mem, 0x400BAA) == 0), "ar drive3 c");
    check((get32(mem, 0x400BAE) == 0), "ar drive3 10");
    check((mem[0x400BBD] == 0), "ar drive3 1f");
    check((mem[0x400C0C] == 0), "ar drive4 st");
    check((mem[0x400C0D] == 4), "ar drive4 idx");
    check((get32(mem, 0x400C00) == 0), "ar drive4 c");
    check((get32(mem, 0x400C04) == 0), "ar drive4 10");
    check((mem[0x400C13] == 0), "ar drive4 1f");
    check((mem[0x400C62] == 0), "ar drive5 st");
    check((mem[0x400C63] == 5), "ar drive5 idx");
    check((get32(mem, 0x400C56) == 0), "ar drive5 c");
    check((get32(mem, 0x400C5A) == 0), "ar drive5 10");
    check((mem[0x400C69] == 0), "ar drive5 1f");
    check((mem[0x400CB8] == 0), "ar drive6 st");
    check((mem[0x400CB9] == 6), "ar drive6 idx");
    check((get32(mem, 0x400CAC) == 0), "ar drive6 c");
    check((get32(mem, 0x400CB0) == 0), "ar drive6 10");
    check((mem[0x400CBF] == 0), "ar drive6 1f");
    check((mem[0x400D0E] == 0), "ar drive7 st");
    check((mem[0x400D0F] == 7), "ar drive7 idx");
    check((get32(mem, 0x400D02) == 0), "ar drive7 c");
    check((get32(mem, 0x400D06) == 0), "ar drive7 10");
    check((mem[0x400D15] == 0), "ar drive7 1f");
    check((mem[0x400D64] == 0), "ar drive8 st");
    check((mem[0x400D65] == 8), "ar drive8 idx");
    check((get32(mem, 0x400D58) == 0), "ar drive8 c");
    check((get32(mem, 0x400D5C) == 0), "ar drive8 10");
    check((mem[0x400D6B] == 0), "ar drive8 1f");
    check((mem[0x400DBA] == 0), "ar drive9 st");
    check((mem[0x400DBB] == 9), "ar drive9 idx");
    check((get32(mem, 0x400DAE) == 0), "ar drive9 c");
    check((get32(mem, 0x400DB2) == 0), "ar drive9 10");
    check((mem[0x400DC1] == 0), "ar drive9 1f");
    check((mem[0x400E10] == 0), "ar drive10 st");
    check((mem[0x400E11] == 10), "ar drive10 idx");
    check((get32(mem, 0x400E04) == 0), "ar drive10 c");
    check((get32(mem, 0x400E08) == 0), "ar drive10 10");
    check((mem[0x400E17] == 0), "ar drive10 1f");
    check((mem[0x400E66] == 0), "ar drive11 st");
    check((mem[0x400E67] == 11), "ar drive11 idx");
    check((get32(mem, 0x400E5A) == 0), "ar drive11 c");
    check((get32(mem, 0x400E5E) == 0), "ar drive11 10");
    check((mem[0x400E6D] == 0), "ar drive11 1f");
    check((mem[0x400EBC] == 0), "ar drive12 st");
    check((mem[0x400EBD] == 12), "ar drive12 idx");
    check((get32(mem, 0x400EB0) == 0), "ar drive12 c");
    check((get32(mem, 0x400EB4) == 0), "ar drive12 10");
    check((mem[0x400EC3] == 0), "ar drive12 1f");
    check((mem[0x400F12] == 0), "ar drive13 st");
    check((mem[0x400F13] == 13), "ar drive13 idx");
    check((get32(mem, 0x400F06) == 0), "ar drive13 c");
    check((get32(mem, 0x400F0A) == 0), "ar drive13 10");
    check((mem[0x400F19] == 0), "ar drive13 1f");
    check((mem[0x400F68] == 0), "ar drive14 st");
    check((mem[0x400F69] == 14), "ar drive14 idx");
    check((get32(mem, 0x400F5C) == 0), "ar drive14 c");
    check((get32(mem, 0x400F60) == 0), "ar drive14 10");
    check((mem[0x400F6F] == 0), "ar drive14 1f");
    check((mem[0x400FBE] == 0), "ar drive15 st");
    check((mem[0x400FBF] == 15), "ar drive15 idx");
    check((get32(mem, 0x400FB2) == 0), "ar drive15 c");
    check((get32(mem, 0x400FB6) == 0), "ar drive15 10");
    check((mem[0x400FC5] == 0), "ar drive15 1f");
    check((mem[0x401014] == 0), "ar drive16 st");
    check((mem[0x401015] == 16), "ar drive16 idx");
    check((get32(mem, 0x401008) == 0), "ar drive16 c");
    check((get32(mem, 0x40100C) == 0), "ar drive16 10");
    check((mem[0x40101B] == 0), "ar drive16 1f");
    check((mem[0x40106A] == 0), "ar drive17 st");
    check((mem[0x40106B] == 17), "ar drive17 idx");
    check((get32(mem, 0x40105E) == 0), "ar drive17 c");
    check((get32(mem, 0x401062) == 0), "ar drive17 10");
    check((mem[0x401071] == 0), "ar drive17 1f");
    check((mem[0x4010C0] == 0), "ar drive18 st");
    check((mem[0x4010C1] == 18), "ar drive18 idx");
    check((get32(mem, 0x4010B4) == 0), "ar drive18 c");
    check((get32(mem, 0x4010B8) == 0), "ar drive18 10");
    check((mem[0x4010C7] == 0), "ar drive18 1f");
    check((mem[0x401116] == 0), "ar drive19 st");
    check((mem[0x401117] == 19), "ar drive19 idx");
    check((get32(mem, 0x40110A) == 0), "ar drive19 c");
    check((get32(mem, 0x40110E) == 0), "ar drive19 10");
    check((mem[0x40111D] == 0), "ar drive19 1f");
    check((mem[0x40116C] == 0), "ar drive20 st");
    check((mem[0x40116D] == 20), "ar drive20 idx");
    check((get32(mem, 0x401160) == 0), "ar drive20 c");
    check((get32(mem, 0x401164) == 0), "ar drive20 10");
    check((mem[0x401173] == 0), "ar drive20 1f");
    check((mem[0x4011C2] == 0), "ar drive21 st");
    check((mem[0x4011C3] == 21), "ar drive21 idx");
    check((get32(mem, 0x4011B6) == 0), "ar drive21 c");
    check((get32(mem, 0x4011BA) == 0), "ar drive21 10");
    check((mem[0x4011C9] == 0), "ar drive21 1f");
    check((mem[0x401218] == 0), "ar drive22 st");
    check((mem[0x401219] == 22), "ar drive22 idx");
    check((get32(mem, 0x40120C) == 0), "ar drive22 c");
    check((get32(mem, 0x401210) == 0), "ar drive22 10");
    check((mem[0x40121F] == 0), "ar drive22 1f");
    check((mem[0x40126E] == 0), "ar drive23 st");
    check((mem[0x40126F] == 23), "ar drive23 idx");
    check((get32(mem, 0x401262) == 0), "ar drive23 c");
    check((get32(mem, 0x401266) == 0), "ar drive23 10");
    check((mem[0x401275] == 0), "ar drive23 1f");
    check((mem[0x4012C4] == 0), "ar drive24 st");
    check((mem[0x4012C5] == 24), "ar drive24 idx");
    check((get32(mem, 0x4012B8) == 0), "ar drive24 c");
    check((get32(mem, 0x4012BC) == 0), "ar drive24 10");
    check((mem[0x4012CB] == 0), "ar drive24 1f");
    check((mem[0x40131A] == 0x00), "ar drive past st");
    check((mem[0x40131B] == 0x00), "ar drive past idx");
    }

    /* BC0: $3F3E with +$0A 0x00, +$0B 0xff */
    {
        base_bs(0x00u, 0xffu);
        run_3f3e();
        check((bs_ret == 1), "bc0 ret");
    }
    /* BC1: $3F3E with +$0A 0x01, +$0B 0xfe */
    {
        base_bs(0x01u, 0xfeu);
        run_3f3e();
        check((bs_ret == 2), "bc1 ret");
    }
    /* BC2: $3F3E with +$0A 0x02, +$0B 0xfd */
    {
        base_bs(0x02u, 0xfdu);
        run_3f3e();
        check((bs_ret == 3), "bc2 ret");
    }
    /* BC3: $3F3E with +$0A 0x03, +$0B 0xfc */
    {
        base_bs(0x03u, 0xfcu);
        run_3f3e();
        check((bs_ret == 4), "bc3 ret");
    }
    /* BC4: $3F3E with +$0A 0xdf, +$0B 0x20 */
    {
        base_bs(0xdfu, 0x20u);
        run_3f3e();
        check((bs_ret == 4), "bc4 ret");
    }
    /* BC5: $3F3E with +$0A 0xe0, +$0B 0x1f */
    {
        base_bs(0xe0u, 0x1fu);
        run_3f3e();
        check((bs_ret == 0), "bc5 ret");
    }
    /* BC6: $3F3E with +$0A 0xff, +$0B 0x00 */
    {
        base_bs(0xffu, 0x00u);
        run_3f3e();
        check((bs_ret == 0), "bc6 ret");
    }
    /* BC7: $3F3E with +$0A 0xe3, +$0B 0x00 */
    {
        base_bs(0xe3u, 0x00u);
        run_3f3e();
        check((bs_ret == 1), "bc7 ret");
    }
    /* BS0: $4008 spend 3 from 0x05/0x05 */
    {
        const uint8_t *mem = mem_image;

        base_bs(0xe0u, 0x1fu);
        mem_image[BS_CRED] = 0x05u;
        mem_image[BS_SPARE] = 0x05u;
        run_4008(3);
        check((bs_ret == 1), "bs0 ret");
        check((mem[BS_CRED] == 0x05u), "bs0 cred");
        check((mem[BS_SPARE] == 0x05u), "bs0 spare");
    }
    /* BS1: $4008 spend 3 from 0x05/0x00 */
    {
        const uint8_t *mem = mem_image;

        base_bs(0x00u, 0xffu);
        mem_image[BS_CRED] = 0x05u;
        mem_image[BS_SPARE] = 0x00u;
        run_4008(3);
        check((bs_ret == 1), "bs1 ret");
        check((mem[BS_CRED] == 0x02u), "bs1 cred");
        check((mem[BS_SPARE] == 0x00u), "bs1 spare");
    }
    /* BG1: $3F78 a cost of 0 answers 24 and moves nothing */
    {
        const uint8_t *mem = mem_image;

        base_cost(0u, 7u, 3u);
        run_3f78();
        check((bs_ret == 24), "bg1 ret");
        check((mem[BS_CRED] == 7u), "bg1 cred");
        check((mem[BS_SPARE] == 3u), "bg1 spare");
    }
    /* BG2: $3F78 cost 1 drains the credits into the spare */
    {
        const uint8_t *mem = mem_image;

        base_cost(1u, 5u, 0u);
        run_3f78();
        check((mem[BS_CRED] == 0u), "bg2 cred");
        check((mem[BS_SPARE] == 5u), "bg2 spare");
        check((bs_ret == 60), "bg2 ret");
    }
    /* BG3: $3F78 cost 2 leaves the odd credit behind */
    {
        const uint8_t *mem = mem_image;

        base_cost(2u, 5u, 0u);
        run_3f78();
        check((mem[BS_CRED] == 1u), "bg3 cred");
        check((mem[BS_SPARE] == 4u), "bg3 spare");
        check((bs_ret == 24), "bg3 ret");
    }
    /* BG4: $3F78 clamps the spare at 25, and leaves 25 alone */
    {
        const uint8_t *mem = mem_image;

        base_cost(1u, 30u, 0u);
        run_3f78();
        check((mem[BS_SPARE] == 25u), "bg4 clamp");
        check((bs_ret == 300), "bg4 ret");

        base_cost(1u, 25u, 0u);
        run_3f78();
        check((mem[BS_SPARE] == 25u), "bg4 edge");
    }
    /* BG5: $3FC6 n of 0 is free; one credit covers one player but
     * not two */
    {
        const uint8_t *mem = mem_image;

        base_cost(1u, 4u, 0u);
        run_3fc6(0);
        check((bs_ret == 1), "bg5 zero ret");
        check((mem[BS_CRED] == 4u), "bg5 zero cred");

        base_cost(1u, 1u, 0u);
        run_3fc6(1);
        check((bs_ret == 1), "bg5 one ret");
        check((mem[BS_SPARE] == 0u), "bg5 one spare");

        base_cost(1u, 1u, 0u);
        run_3fc6(2);
        check((bs_ret == 0), "bg5 two ret");
        check((mem[BS_SPARE] == 1u), "bg5 two spare");
    }
    /* BG6: $472A refuses above two, and hands 0 to $3F78 */
    {
        base_cost(1u, 9u, 0u);
        run_472a(3);
        check((bs_ret == 0), "bg6 three");

        base_cost(1u, 5u, 0u);
        run_472a(0);
        check((bs_ret == 60), "bg6 zero");
    }
    /* BG7: $472A writes the ticks at stamp and zeroes the two
     * longs above it - through the address $43D6 answered MINUS
     * four, not at that address */
    {
        const uint8_t *mem = mem_image;

        base_cost(1u, 4u, 0u);
        base_ac(0x11223344u, 0u, 0u, 0u, 0u, 0u);
        run_472a(1);
        check((bs_ret == 1), "bg7 ret");
        check((get32(mem, BS_STAMP) == 0x11223344u), "bg7 stamp");
        check((get32(mem, BS_STAMP + 4u) == 0u), "bg7 acc1");
        check((get32(mem, BS_STAMP + 8u) == 0u), "bg7 acc2");
    }
    /* BG8: a refusal writes nothing */
    {
        const uint8_t *mem = mem_image;

        base_cost(4u, 1u, 0u);
        base_ac(0u, 0x99999999u, 0u, 0u, 0u, 0u);
        run_472a(2);
        check((bs_ret == 0), "bg8 ret");
        check((get32(mem, BS_STAMP) == 0x99999999u), "bg8 stamp");
    }
    /* BS2: $4008 spend 4 from 0x02/0x05 */
    {
        const uint8_t *mem = mem_image;

        base_bs(0x00u, 0xffu);
        mem_image[BS_CRED] = 0x02u;
        mem_image[BS_SPARE] = 0x05u;
        run_4008(4);
        check((bs_ret == 1), "bs2 ret");
        check((mem[BS_CRED] == 0x00u), "bs2 cred");
        check((mem[BS_SPARE] == 0x03u), "bs2 spare");
    }
    /* BS3: $4008 spend 5 from 0x01/0x01 */
    {
        const uint8_t *mem = mem_image;

        base_bs(0x00u, 0xffu);
        mem_image[BS_CRED] = 0x01u;
        mem_image[BS_SPARE] = 0x01u;
        run_4008(5);
        check((bs_ret == 0), "bs3 ret");
        check((mem[BS_CRED] == 0x01u), "bs3 cred");
        check((mem[BS_SPARE] == 0x01u), "bs3 spare");
    }
    /* BS4: $4008 spend 3 from 0x80/0x7f */
    {
        const uint8_t *mem = mem_image;

        base_bs(0x00u, 0xffu);
        mem_image[BS_CRED] = 0x80u;
        mem_image[BS_SPARE] = 0x7fu;
        run_4008(3);
        check((bs_ret == 1), "bs4 ret");
        check((mem[BS_CRED] == 0x7du), "bs4 cred");
        check((mem[BS_SPARE] == 0x7fu), "bs4 spare");
    }
    /* BS5: $4008 spend -1 from 0x05/0x05 */
    {
        const uint8_t *mem = mem_image;

        base_bs(0x00u, 0xffu);
        mem_image[BS_CRED] = 0x05u;
        mem_image[BS_SPARE] = 0x05u;
        run_4008(-1);
        check((bs_ret == 0), "bs5 ret");
        check((mem[BS_CRED] == 0x05u), "bs5 cred");
        check((mem[BS_SPARE] == 0x05u), "bs5 spare");
    }
    /* BA0: $43D6 ticks 0x100 stamp 0x40 flags 0x00 -> 0x03 */
    {
        const uint8_t *mem = mem_image;

        base_ac(0x100u, 0x40u, 0x00u, 0x7u, 0x8u, 0x9u);
        run_43d6(0x03u);
        check((bs_addr == 0x6834u), "ba0 ret");
        check((get32(mem, BS_STAMP) == 0x100u), "ba0 stamp");
        check((get32(mem, BS_STAMP + 4u) == 0x7u), "ba0 c1");
        check((get32(mem, BS_STAMP + 8u) == 0x8u), "ba0 c2");
        check((get32(mem, BS_STAMP + 12u) == 0xc9u), "ba0 c3");
        check((mem[BS_FLAGS] == 0x03u), "ba0 flags");
    }
    /* BA1: $43D6 ticks 0x100 stamp 0x40 flags 0x01 -> 0x00 */
    {
        const uint8_t *mem = mem_image;

        base_ac(0x100u, 0x40u, 0x01u, 0x7u, 0x8u, 0x9u);
        run_43d6(0x00u);
        check((bs_addr == 0x6834u), "ba1 ret");
        check((get32(mem, BS_STAMP) == 0x100u), "ba1 stamp");
        check((get32(mem, BS_STAMP + 4u) == 0xc7u), "ba1 c1");
        check((get32(mem, BS_STAMP + 8u) == 0x8u), "ba1 c2");
        check((get32(mem, BS_STAMP + 12u) == 0xc9u), "ba1 c3");
        check((mem[BS_FLAGS] == 0x00u), "ba1 flags");
    }
    /* BA2: $43D6 ticks 0x100 stamp 0x40 flags 0x02 -> 0x00 */
    {
        const uint8_t *mem = mem_image;

        base_ac(0x100u, 0x40u, 0x02u, 0x7u, 0x8u, 0x9u);
        run_43d6(0x00u);
        check((bs_addr == 0x6834u), "ba2 ret");
        check((get32(mem, BS_STAMP) == 0x100u), "ba2 stamp");
        check((get32(mem, BS_STAMP + 4u) == 0x7u), "ba2 c1");
        check((get32(mem, BS_STAMP + 8u) == 0xc8u), "ba2 c2");
        check((get32(mem, BS_STAMP + 12u) == 0xc9u), "ba2 c3");
        check((mem[BS_FLAGS] == 0x00u), "ba2 flags");
    }
    /* BA3: $43D6 ticks 0x100 stamp 0x40 flags 0x03 -> 0x00 */
    {
        const uint8_t *mem = mem_image;

        base_ac(0x100u, 0x40u, 0x03u, 0x7u, 0x8u, 0x9u);
        run_43d6(0x00u);
        check((bs_addr == 0x6834u), "ba3 ret");
        check((get32(mem, BS_STAMP) == 0x100u), "ba3 stamp");
        check((get32(mem, BS_STAMP + 4u) == 0xc7u), "ba3 c1");
        check((get32(mem, BS_STAMP + 8u) == 0xc8u), "ba3 c2");
        check((get32(mem, BS_STAMP + 12u) == 0xc9u), "ba3 c3");
        check((mem[BS_FLAGS] == 0x00u), "ba3 flags");
    }
    /* BA4: $43D6 ticks 0x10 stamp 0xfffffff0 flags 0x03 -> 0x00 */
    {
        const uint8_t *mem = mem_image;

        base_ac(0x10u, 0xfffffff0u, 0x03u, 0x7u, 0x8u, 0x9u);
        run_43d6(0x00u);
        check((bs_addr == 0x6834u), "ba4 ret");
        check((get32(mem, BS_STAMP) == 0x10u), "ba4 stamp");
        check((get32(mem, BS_STAMP + 4u) == 0x27u), "ba4 c1");
        check((get32(mem, BS_STAMP + 8u) == 0x28u), "ba4 c2");
        check((get32(mem, BS_STAMP + 12u) == 0x29u), "ba4 c3");
        check((mem[BS_FLAGS] == 0x00u), "ba4 flags");
    }
    /* BE1: $2ABC mode 0 at 4,2, 1 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(1, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "be1 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == BE_SENT), "be1 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "be1 chain");
    }
    /* BF1: $2ABC mode 1 at 1,2, 1 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(1, 1, 2);
        stage_be(1, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x0CEu)) == 0), "bf1 w0");
        check((get16(mem, (BE_VID + 0x14Eu)) == BE_SENT), "bf1 past");
        check(((0) == (get16(mem, (BE_VID + 0x0C8u)) == 0)), "bf1 chain");
    }
    /* BE2: $2ABC mode 0 at 4,2, 2 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "be2 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "be2 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "be2 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "be2 chain");
    }
    /* BF2: $2ABC mode 1 at 1,2, 2 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(1, 1, 2);
        stage_be(2, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x0CEu)) == 0), "bf2 w0");
        check((get16(mem, (BE_VID + 0x14Eu)) == 0), "bf2 w1");
        check((get16(mem, (BE_VID + 0x1CEu)) == BE_SENT), "bf2 past");
        check(((0) == (get16(mem, (BE_VID + 0x0C8u)) == 0)), "bf2 chain");
    }
    /* BE3: $2ABC mode 0 at 4,2, 3 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(3, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "be3 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "be3 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == 0), "be3 w2");
        check((get16(mem, (BE_VID + 0x10Eu)) == BE_SENT), "be3 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "be3 chain");
    }
    /* BF3: $2ABC mode 1 at 1,2, 3 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(1, 1, 2);
        stage_be(3, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x0CEu)) == 0), "bf3 w0");
        check((get16(mem, (BE_VID + 0x14Eu)) == 0), "bf3 w1");
        check((get16(mem, (BE_VID + 0x1CEu)) == 0), "bf3 w2");
        check((get16(mem, (BE_VID + 0x24Eu)) == BE_SENT), "bf3 past");
        check(((0) == (get16(mem, (BE_VID + 0x0C8u)) == 0)), "bf3 chain");
    }
    /* BE5: $2ABC mode 0 at 4,2, 5 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(5, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "be5 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "be5 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == 0), "be5 w2");
        check((get16(mem, (BE_VID + 0x10Eu)) == 0), "be5 w3");
        check((get16(mem, (BE_VID + 0x110u)) == 0), "be5 w4");
        check((get16(mem, (BE_VID + 0x112u)) == BE_SENT), "be5 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "be5 chain");
    }
    /* BF5: $2ABC mode 1 at 1,2, 5 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(1, 1, 2);
        stage_be(5, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x0CEu)) == 0), "bf5 w0");
        check((get16(mem, (BE_VID + 0x14Eu)) == 0), "bf5 w1");
        check((get16(mem, (BE_VID + 0x1CEu)) == 0), "bf5 w2");
        check((get16(mem, (BE_VID + 0x24Eu)) == 0), "bf5 w3");
        check((get16(mem, (BE_VID + 0x2CEu)) == 0), "bf5 w4");
        check((get16(mem, (BE_VID + 0x34Eu)) == BE_SENT), "bf5 past");
        check(((0) == (get16(mem, (BE_VID + 0x0C8u)) == 0)), "bf5 chain");
    }
    /* BG0: $2ABC mode 0 at 4,2, 2 chars, tail 0x00 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0x00u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg0 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg0 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg0 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg0 chain");
    }
    /* BG1: $2ABC mode 0 at 4,2, 2 chars, tail 0x01 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0x01u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg1 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg1 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg1 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg1 chain");
    }
    /* BG2: $2ABC mode 0 at 4,2, 2 chars, tail 0x02 limit 0 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0x02u, 0u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg2 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg2 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg2 past");
        check(((1) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg2 chain");
    }
    /* BG3: $2ABC mode 0 at 4,2, 2 chars, tail 0x00 limit 1 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0x00u, 1u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg3 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg3 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg3 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg3 chain");
    }
    /* BG4: $2ABC mode 0 at 4,2, 2 chars, tail 0x00 limit 2 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0x00u, 2u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg4 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg4 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg4 past");
        check(((1) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg4 chain");
    }
    /* BG5: $2ABC mode 0 at 4,2, 2 chars, tail 0xff limit 3 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0xffu, 3u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg5 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg5 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg5 past");
        check(((1) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg5 chain");
    }
    /* BG6: $2ABC mode 0 at 4,2, 2 chars, tail 0xff limit 2 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0xffu, 2u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg6 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg6 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg6 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg6 chain");
    }
    /* BG7: $2ABC mode 0 at 4,2, 2 chars, tail 0xfe limit 3 */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(2, 0xfeu, 3u);
        run_2abc();
        check((get16(mem, (BE_VID + 0x108u)) == 0), "bg7 w0");
        check((get16(mem, (BE_VID + 0x10Au)) == 0), "bg7 w1");
        check((get16(mem, (BE_VID + 0x10Cu)) == BE_SENT), "bg7 past");
        check(((0) == (get16(mem, (BE_VID + 0x288u)) == 0)), "bg7 chain");
    }
    /* BH0: $2678 with the descriptor in slots [2] */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(3, 0x00u, 0u);
        stage_tab(0, 0, 1, 0);
        run_2678();
        check((bs_ret == 1), "bh0 ret");
        check((get32(mem, BE_TAB + 0u) == (BE_D0 + 0x200u)), "bh0 slot0");
        check((mem[BE_FLAGS + 0u] == 0x77u), "bh0 flag0");
        check((get32(mem, BE_TAB + 4u) == (BE_D0 + 0x201u)), "bh0 slot1");
        check((mem[BE_FLAGS + 1u] == 0x77u), "bh0 flag1");
        check((get32(mem, BE_TAB + 8u) == 0x0u), "bh0 slot2");
        check((mem[BE_FLAGS + 2u] == 0x00u), "bh0 flag2");
        check((get32(mem, BE_TAB + 12u) == (BE_D0 + 0x203u)), "bh0 slot3");
        check((mem[BE_FLAGS + 3u] == 0x77u), "bh0 flag3");
    }
    /* BH1: $2678 with the descriptor in slots [1, 3] */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(3, 0x00u, 0u);
        stage_tab(0, 1, 0, 1);
        run_2678();
        check((bs_ret == 1), "bh1 ret");
        check((get32(mem, BE_TAB + 0u) == (BE_D0 + 0x200u)), "bh1 slot0");
        check((mem[BE_FLAGS + 0u] == 0x77u), "bh1 flag0");
        check((get32(mem, BE_TAB + 4u) == 0x0u), "bh1 slot1");
        check((mem[BE_FLAGS + 1u] == 0x00u), "bh1 flag1");
        check((get32(mem, BE_TAB + 8u) == (BE_D0 + 0x202u)), "bh1 slot2");
        check((mem[BE_FLAGS + 2u] == 0x77u), "bh1 flag2");
        check((get32(mem, BE_TAB + 12u) == 0x0u), "bh1 slot3");
        check((mem[BE_FLAGS + 3u] == 0x00u), "bh1 flag3");
    }
    /* BH2: $2678 with the descriptor in slots [0, 1, 2, 3] */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(3, 0x00u, 0u);
        stage_tab(1, 1, 1, 1);
        run_2678();
        check((bs_ret == 1), "bh2 ret");
        check((get32(mem, BE_TAB + 0u) == 0x0u), "bh2 slot0");
        check((mem[BE_FLAGS + 0u] == 0x00u), "bh2 flag0");
        check((get32(mem, BE_TAB + 4u) == 0x0u), "bh2 slot1");
        check((mem[BE_FLAGS + 1u] == 0x00u), "bh2 flag1");
        check((get32(mem, BE_TAB + 8u) == 0x0u), "bh2 slot2");
        check((mem[BE_FLAGS + 2u] == 0x00u), "bh2 flag2");
        check((get32(mem, BE_TAB + 12u) == 0x0u), "bh2 slot3");
        check((mem[BE_FLAGS + 3u] == 0x00u), "bh2 flag3");
    }
    /* BH3: $2678 with the descriptor in slots [] */
    {
        const uint8_t *mem = mem_image;

        base_be(0, 4, 2);
        stage_be(3, 0x00u, 0u);
        stage_tab(0, 0, 0, 0);
        run_2678();
        check((bs_ret == 1), "bh3 ret");
        check((get32(mem, BE_TAB + 0u) == (BE_D0 + 0x200u)), "bh3 slot0");
        check((mem[BE_FLAGS + 0u] == 0x77u), "bh3 flag0");
        check((get32(mem, BE_TAB + 4u) == (BE_D0 + 0x201u)), "bh3 slot1");
        check((mem[BE_FLAGS + 1u] == 0x77u), "bh3 flag1");
        check((get32(mem, BE_TAB + 8u) == (BE_D0 + 0x202u)), "bh3 slot2");
        check((mem[BE_FLAGS + 2u] == 0x77u), "bh3 flag2");
        check((get32(mem, BE_TAB + 12u) == (BE_D0 + 0x203u)), "bh3 slot3");
        check((mem[BE_FLAGS + 3u] == 0x77u), "bh3 flag3");
    }

    {
        pthread_t th;

        r_stop = 0;
        if (pthread_create(&th, 0, ro_feeder, 0) != 0) {
            printf("FAIL round feeder spawn\n");
            failures++;
        } else {
            /* RP0: a quiet round - menu 0 and master not 1 - so
             * the playfield starts off-screen and scrolls in. */
            run_round(0, 1, 0);
            check((mem_image[RP_F75C] == 0), "rp0 f75c");
            check((mem_image[RP_F006] == 0), "rp0 f006");
            check((mem_image[RP_F008] == 0), "rp0 f008");
            check((mem_image[RP_F00A] == 0), "rp0 f00a");
            check((mem_image[RP_F75E] == 1), "rp0 f75e set");
            check((mem_image[RP_F760] == 0), "rp0 f760");
            check((mem_image[RP_F762] == 0), "rp0 f762");
            check((mem_image[RP_F76A] == 0), "rp0 f76a");
            check((mem_image[RP_F45E] == 0), "rp0 f45e");
            check((mem_image[RP_F460] == 0xFF), "rp0 f460 set");
            check((get16(mem_image, RP_W45C) == 0), "rp0 w45c");
            check((get16(mem_image, RP_W768) == 0xFFFF), "rp0 w768 set");
            check((get32(mem_image, RP_L970) == 0), "rp0 l970");
            check((get32(mem_image, RP_L974) == 0), "rp0 l974");
            check((get32(mem_image, RP_L978) == 0), "rp0 l978");
            check((get32(mem_image, RP_L408) == RP_L40C),
                  "rp0 l408 points at l40c");
            check((mem_image[RP_F39A] == 1), "rp0 f39a left set");
            check((mem_image[RP_F39C] == 1), "rp0 f39c");
            check((r_blit.n == 2u), "rp0 two banners");
            check((r_blit.desc == RP_B1 && r_blit.arg == 0x2000),
                  "rp0 second banner");
            check((get16(mem_image, L_DST) == 0xA000u),
                  "rp0 level word passed");
            check((get16(mem_image, RP_W000) == 0), "rp0 scrolled home");
            check((r_cur.param == 2), "rp0 last scroll step");
            check((r_counter == 72u), "rp0 frame count");
            check((r_swblit.n == 1u), "rp0 one slot word");

            /* RP1: two players - the second banner pair goes, the
             * count byte carries both bits, two slot words. */
            run_round(0, 2, 0);
            check((r_blit.n == 4u), "rp1 four banners");
            check((r_blit.desc == RP_B3 && r_blit.arg == 0x2400),
                  "rp1 fourth banner");
            check((mem_image[RP_F39C] == 3), "rp1 f39c");
            check((r_swblit.n == 2u), "rp1 two slot words");
            check((r_counter == 72u), "rp1 frame count");

            /* RP2: master state 1 is not a quiet round. */
            run_round(0, 1, 1);
            check((get16(mem_image, RP_W000) == 0),
                  "rp2 no off-screen start");
            check((r_counter == 4u), "rp2 frame count");

            /* RP3: a non-zero menu word is not quiet either, and 2
             * is the value that runs the word copy. */
            run_round(2, 1, 0);
            check((get16(mem_image, RP_W000) == 0),
                  "rp3 no off-screen start");
            check((r_counter == 4u), "rp3 frame count");
            check((get16(mem_image, L_DST) == 0xA002u),
                  "rp3 level word passed");

            /* RP4: menu 4 frames $144E4 from the other side. */
            run_round(4, 1, 0);
            check((r_counter == 4u), "rp4 frame count");
            check((get16(mem_image, L_DST) == 0xA004u),
                  "rp4 level word passed");

            /* RC0: the gate. Two players, the byte at 2, and an
             * index that is not $FF - all three or nothing. */
            check((run_cont(1, 2, 0) == 0), "rc0 one player shut out");
            check((run_cont(2, 0, 0) == 0), "rc0 byte not 2 shut out");
            check((run_cont(2, 2, 0xFF) == 0), "rc0 index $FF shut out");

            /* RC1: side 0 takes the first string and pen. The
             * countdown renders 5 then 4, 3, 2, 1 and 0, bumping
             * the record's +$6A each time, so five bumps and five
             * slot-word uploads. The waits are 60, five of 20, and
             * 30: 190 frames. */
            check((run_cont(2, 2, 0) == 1), "rc1 ran");
            check((r_blit.n == 1u && r_blit.desc == RC_S0 &&
                   r_blit.arg == 0x2800), "rc1 side 0 banner");
            check((get16(mem_image, RC_REC0 + 0x6Au) == 5),
                  "rc1 five bumps");
            check((get16(mem_image, RC_REC1 + 0x6Au) == 0),
                  "rc1 other side untouched");
            check((r_swblit.n == 5u), "rc1 five slot words");
            check((r_tblit.n == 6u), "rc1 six renders");
            check((r_counter == 190u), "rc1 frame count");
            check((get32(mem_image, BE_TAB) == 0),
                  "rc1 string released from its slot");
            check((get32(mem_image, BE_TAB + 4u) == RC_S1),
                  "rc1 the other string kept");

            /* RC2: a non-zero index takes the second string, pen
             * and record - one byte picks all three. */
            check((run_cont(2, 2, 1) == 1), "rc2 ran");
            check((r_blit.desc == RC_S1 && r_blit.arg == 0x2C00),
                  "rc2 side 1 banner");
            check((get16(mem_image, RC_REC1 + 0x6Au) == 5),
                  "rc2 five bumps on the other record");
            check((get16(mem_image, RC_REC0 + 0x6Au) == 0),
                  "rc2 first record untouched");
            check((get32(mem_image, BE_TAB + 4u) == 0),
                  "rc2 second string released");

            /* RC3: any non-zero index is side 1, not just 1. */
            check((run_cont(2, 2, 0x7F) == 1), "rc3 ran");
            check((r_blit.desc == RC_S1), "rc3 side 1 banner");

            /* RT0: two slots, both live. Every live slot is
             * cleared and counted, and the frame counter goes up
             * once. */
            run_tail(2, 2, 1, 1);
            check((mem_image[RT_F3F0] == 0x11), "rt0 frame counter");
            check((mem_image[RT_E0] == 2), "rt0 two live counted");
            check((mem_image[RP_SLOTS + 0x6Eu] == 5), "rt0 s0 +$6E");
            check((mem_image[RP_SLOTS + 0x1Au] == 0), "rt0 s0 +$1A");
            check((get32(mem_image, RP_SLOTS) == 0), "rt0 s0 long 0");
            check((get32(mem_image, RP_SLOTS + 4u) == 0),
                  "rt0 s0 long 4");
            check((mem_image[RP_SLOTS + RP_STRIDE + 0x6Eu] == 5),
                  "rt0 s1 +$6E");
            check((r_swblit.n == 2u), "rt0 two slot words");
            check((mem_image[RT_A4] == 0xFF), "rt0 index parked");
            check((mem_image[RT_F76C] == 1), "rt0 f76c raised");
            check((mem_image[RT_F444] != 0x5A), "rt0 random byte");
            check((mem_image[RT_LATCH] == 0x02), "rt0 level jingle");
            check((mem_image[RT_F460] == 0x5A),
                  "rt0 f460 kept off level 5");

            /* RT1: a dead slot keeps its fields and is not
             * counted - but it STILL gets a slot word, because
             * $10F38 jumps past only the clears. */
            run_tail(2, 2, 1, 0);
            check((mem_image[RT_E0] == 1), "rt1 one live counted");
            check((mem_image[RP_SLOTS + RP_STRIDE + 0x6Eu] == 0x5A),
                  "rt1 dead slot keeps +$6E");
            check((get32(mem_image, RP_SLOTS + RP_STRIDE) ==
                   0xA5A5A5A5u), "rt1 dead slot keeps its long");
            check((r_swblit.n == 2u),
                  "rt1 a dead slot still gets a slot word");

            /* RT2: menu 0 asks for no level jingle at all. */
            run_tail(0, 1, 1, 0);
            check((mem_image[RT_LATCH] == 0x5A), "rt2 no jingle");

            /* RT3: level 3 adds jingle $43 after the level one. */
            run_tail(3, 1, 1, 0);
            check((mem_image[RT_LATCH] == 0x43), "rt3 level-3 jingle");

            /* RT4: level 5 clears $400460. */
            run_tail(5, 1, 1, 0);
            check((mem_image[RT_F460] == 0), "rt4 f460 cleared");
            check((mem_image[RT_LATCH] == 0x05), "rt4 level jingle");

            /* RX0: menu 1, so the low banner, and a bonus of 10 -
             * two ticks of five. The three strings blitted are the
             * three released, which is how all three descriptors
             * get pinned; the fourth slot keeps its own. */
            run_text(1, 2, 10, 1, 3);
            check((r_blit.n == 3u), "rx0 three strings blitted");
            check((r_blit.desc == RX_S136 && r_blit.arg == 0x3400),
                  "rx0 last string and attribute");
            check((get32(mem_image, BE_TAB) == 0), "rx0 banner erased");
            check((get32(mem_image, BE_TAB + 4u) == 0),
                  "rx0 first table string erased");
            check((get32(mem_image, BE_TAB + 8u) == 0),
                  "rx0 second table string erased");
            check((get32(mem_image, BE_TAB + 12u) != 0),
                  "rx0 the fourth slot kept");
            check((r_tblit.n == 3u), "rx0 three bonus renders");
            check((get16(mem_image, RX_REC0 + 0x6Au) == 10),
                  "rx0 first player took ten");
            check((get16(mem_image, RX_REC1 + 0x6Au) == 10),
                  "rx0 second player took ten");
            check((r_swblit.n == 4u), "rx0 four slot words");
            /* 60, then two ticks of 10, then 60 less the bonus. */
            check((r_counter == 130u), "rx0 frame count");

            /* RX1: menu 2 reaches the high banner. */
            run_text(2, 1, 0, 0, 3);
            check((get32(mem_image, BE_TAB) == 0),
                  "rx1 high banner erased");
            check((r_tblit.n == 1u), "rx1 a zero bonus renders once");
            check((get16(mem_image, RX_REC0 + 0x6Au) == 0),
                  "rx1 nothing handed out");
            check((r_counter == 120u), "rx1 frame count");

            /* RX2: a bonus that is not a multiple of five ends
             * BELOW zero - 12 goes 7, 2, then -3 - so it takes
             * three ticks and hands out fifteen. */
            run_text(1, 1, 12, 0, 3);
            check((r_tblit.n == 4u), "rx2 four renders");
            check((get16(mem_image, RX_REC0 + 0x6Au) == 15),
                  "rx2 fifteen handed out");
            check((r_counter == 138u), "rx2 frame count");

            /* RX3: the hand-out gate is a compare against 1, not a
             * test for non-zero, so a record holding 2 takes
             * nothing - and gets no slot word either. */
            run_text(1, 2, 10, 2, 3);
            check((get16(mem_image, RX_REC0 + 0x6Au) == 10),
                  "rx3 the live record took ten");
            check((get16(mem_image, RX_REC1 + 0x6Au) == 0),
                  "rx3 a record holding 2 took nothing");
            check((r_swblit.n == 2u), "rx3 two slot words");

            /* RX4: the difficulty mask is three bits wide. A value
             * of 5 picks table byte 5; a narrower mask would pick
             * byte 1, whose row holds a bonus of zero, so the
             * render count tells them apart. */
            run_text(1, 1, 10, 0, 5);
            check((r_tblit.n == 3u), "rx4 the mask is three bits");
            check((get16(mem_image, RX_REC0 + 0x6Au) == 10),
                  "rx4 ten handed out");

            /* RO0: the four gate conditions. $400082 goes to 60
             * on the way in whatever the gate decides, because
             * $10AC0 runs before any of the tests. */
            check((run_offer(2, 1, 1, 2, 0, 0) == 0),
                  "ro0 one player shut out");
            /* $400082 is the ENTRY's store, not this phase's:
             * $10ABE branches past $10AC0, so only the
             * master-state path reaches it. The entry cases below
             * cover it. */
            check((run_offer(2, 2, 0, 2, 0, 0) == 0),
                  "ro0 no request shut out");
            check((run_offer(1, 2, 1, 2, 0, 0) == 0),
                  "ro0 menu 1 shut out");
            check((run_offer(2, 2, 1, 3, 0, 0) == 0),
                  "ro0 both slots live shut out");

            /* RO1: bit 0 is the way out, and it is looked at only
             * when bit 1 is clear and the coin word has not moved
             * - so this exits after a single frame, having staged
             * the whole prompt and blinked it on at frame 40.
             * blink starts at 39, which is why one frame is
             * enough. */
            ro_cred = 0;
            check((run_offer(2, 2, 1, 2, 0, 1) == 0), "ro1 declined");
            check((mem_image[RO_F398] == 0), "ro1 request cleared");
            check((get16(mem_image, RO_W39E) == 15), "ro1 w39e set");
            check((mem_image[RO_F3A0] == 9), "ro1 f3a0 set");
            check((mem_image[RO_F3A2] == 5), "ro1 f3a2 set");
            check((mem_image[RO_F3AC] == 0), "ro1 bit 0 consumed");
            /* The request bit arrives from the feeder, so the
             * exact frame it lands on is not fixed - only that it
             * ends promptly once it does. */
            check((r_counter >= 1u && r_counter < 30u),
                  "ro1 ended promptly");
            /* blink starts at 39, so the prompt goes up on the
             * FIRST frame and then every 40th. The feeder decides
             * which frame the exit lands on, so the count is
             * asserted as an invariant on it: the banner, the
             * set's prompt, and one blink per forty frames.
             *
             * What that pins is the PERIOD. It does not pin the
             * phase: a port that blinked on 41 and reset on 81
             * has the same period and passes this, because the
             * exit frame is not ours to choose and the counts
             * coincide everywhere except frame 1. Both constants
             * are straight transcriptions - $10CEC sets the
             * counter to 39 and $10DD2 and $10DE8 compare against
             * 40 and 80 - and pinning them needs a frame-exact
             * exit, which an externally-driven wait cannot give.
             * The board cannot reach here either; see
             * project-sisyphus-fjs6. */
            check((r_blit.n == 3u + (unsigned int)(r_counter - 1u) / 40u),
                  "ro1 one blink per forty frames");
            /* Nine stager rows plus the score render. */
            check((r_tblit.n == 10u), "ro1 ten glyph stages");
            check((mem_image[RT_LATCH] == 0x62), "ro1 decline jingle");
            check((mem_image[RP_SLOTS + 0x18u] == 0),
                  "ro1 the dead slot stays dead");
            check((mem_image[TB_DESC] == 6u ||
                   mem_image[TB_DESC + 1u] == 6u),
                  "ro1 the near column was staged");

            /* RO2: a successful charge. Two units at twelve coins
             * is affordable, and the credit bytes cover the price,
             * so bit 1 buys the continue: both slots go live, the
             * dead one takes the other's score, and the accept
             * jingle plays. */
            ro_cred = 50;
            ro_score = 42;
            check((run_offer(2, 2, 1, 2, 0, 2) == 1), "ro2 bought");
            check((mem_image[RT_LATCH] == 0x63), "ro2 accept jingle");
            check((mem_image[RP_SLOTS + 0x18u] == 3), "ro2 s0 live");
            check((mem_image[RP_SLOTS + 0x1Au] == 6), "ro2 s0 mode");
            check((mem_image[RP_SLOTS + RP_STRIDE + 0x18u] == 3),
                  "ro2 s1 live");
            check((mem_image[RO_F3AC] == 0), "ro2 bit 1 consumed");

            /* RO3: the score shown is the OTHER record's, clamped
             * at 99 - $10B38 is a bge, so 99 is the ceiling. */
            ro_cred = 50;
            ro_score = 500;
            check((run_offer(2, 2, 1, 2, 0, 2) == 1), "ro3 bought");
            check((get16(mem_image, RP_SLOTS + 0x6Au) == 99),
                  "ro3 score clamped to 99");

            /* RO3b: exactly 100 is over the ceiling, which is
             * what separates a bge on 99 from one on 100. */
            ro_cred = 50;
            ro_score = 100;
            check((run_offer(2, 2, 1, 2, 0, 2) == 1), "ro3b bought");
            check((get16(mem_image, RP_SLOTS + 0x6Au) == 99),
                  "ro3b a score of exactly 100 clamps");
            ro_score = 0;

            /* RO4: a charge that fails leaves bit 1 cleared, so
             * the next frame reaches bit 0 and declines. */
            ro_cred = 0;
            check((run_offer(2, 2, 1, 2, 0, 3) == 0),
                  "ro4 a failed charge declines");
            check((r_counter >= 2u && r_counter < 30u),
                  "ro4 ended promptly after the failed charge");
            check((mem_image[RO_F3AC] == 0), "ro4 both bits consumed");

            /* RO5: the blink hides the prompt again at frame 80
             * and restarts, so letting it run past there costs two
             * more word blits than RO1 did. The feeder raises bit
             * 0 once the counter passes 85. */
            ro_cred = 0;
            ro_arm = 85;
            check((run_offer(2, 2, 1, 2, 0, 1) == 0),
                  "ro5 declined after the blink");
            ro_arm = 0;
            check((r_counter >= 85u), "ro5 ran past frame 80");
            /* blink starts at 39, so the prompt goes up on the
             * first frame and the blank replaces it on the 41st,
             * after which it cycles - so by frame 85 there are at
             * least four word blits and the exact number depends
             * on which frame the feeder's bit lands on. */
            check((r_blit.n == 3u + (unsigned int)(r_counter - 1u) / 40u),
                  "ro5 the blink kept its cadence past 80");
            check((r_blit.n >= 4u),
                  "ro5 the blank replaced the prompt at 80");

            /* RO6: ANY non-zero index is the far side - $10B4A is
             * a tst.b, so $7F counts the same as 1. */
            ro_cred = 50;
            check((run_offer(2, 2, 1, 2, 0x7F, 2) == 1), "ro6 bought");
            /* The last word blit is whichever line the blink was
             * showing, so the side is read off the staged
             * descriptor instead: $286B0 writes the position pair,
             * and the column is the side's own. */
            check((mem_image[TB_DESC] == 0x12u ||
                   mem_image[TB_DESC + 1u] == 0x12u),
                  "ro6 the far column was staged");

            /* RE0: a master state of 1 forks at $107A4 straight
             * to the offer, entering it at $10AC0 where $400082
             * is stamped, and skips both the countdown and the
             * level text. The level text alone costs over a
             * hundred frames, so the frame count is what shows
             * they were skipped. */
            run_10504(1);
            check((get16(mem_image, RO_W082) == 60),
                  "re0 w082 stamped on the state-1 path");
            check((r_counter < 60u),
                  "re0 the countdown and the text were skipped");
            check((mem_image[RT_A4] == 0xFF),
                  "re0 the tail ran on this path too");

            /* RE1: any other state runs them both, and falls into
             * the offer at $10AC8 - past that store, which keeps
             * the garbage it was staged with. */
            run_10504(0);
            check((get16(mem_image, RO_W082) == 0x5A5Au),
                  "re1 w082 untouched on the other path");
            check((r_counter > 120u),
                  "re1 the level text ran");
            /* The tail runs on both paths and its writes are the
             * last to land, so these two pin that it ran at all. */
            check((mem_image[RT_A4] == 0xFF),
                  "re1 the tail parked the continue index");
            check((mem_image[RT_F76C] == 1), "re1 the tail ran");

            r_stop = 1;
            pthread_join(th, 0);
        }
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem_image);
        return 1;
    }
    printf("all setup tests pass\n");
    free(mem_image);
    return 0;
}
