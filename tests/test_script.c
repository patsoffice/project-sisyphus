/* Host tests for src/script.c: the $12896 slot script
 * interpreter (opcodes $00-$12) and the $13966 requester.
 * Fixture layout matches tests/models/script_model.py, and every
 * expected value below is a model vector from that file,
 * including the real $1D766 script head bytes read out of the
 * ROM (live Phosphor bytes match Ghidra there). Sound ids are
 * observed through the latch byte, reset to $FF before each
 * run; two-sound sequences are pinned across a full run plus
 * an entry-only run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "memmap.h"
#include "script.h"

#define SLOT 0x100u
/* THE SAME BYTES, TYPED. sis_script takes the record rather than its
 * offset now, so the calls hand it this while the staging and the
 * checks stay byte-level against `mem` at SLOT: a fixture that wrote
 * the struct instead would be confirming the port's own idea of the
 * layout rather than the offsets the ROM uses. Valid only after
 * sis_host_image is set, which main does before any vector runs. */
#define SREC SIS_AS(struct sis_drive_rec, SLOT)
#define SCRIPT 0x400u
#define BASE 0x800u
#define NSLOTS 0x60u
/* DIS is a WORD: $158B0 tests both bytes, so the latch cannot be
 * DIS+1 - an id written there reads back as "disabled". */
#define DIS 0x70u
#define LATCH 0x78u
#define CNT75C 0x72u
#define CLR75E 0x73u
#define W44A 0x280u
#define W456 0x284u
#define W44E 0x288u
#define W458 0x28Cu
#define W452 0x290u
#define W45A 0x294u
#define ROM0 0x600u
/* THE REAL CELLS, because sis_pubreq lost its context and reaches
 * them through SIS_AT. IMGSZ was already sized to SIS_PUBREQ_CELLS_ADDR
 * + 0x20 for exactly this, so only the names had to follow. */
#define REQ970 SIS_PUBREQ_CELLS_ADDR
#define REQ974 (SIS_PUBREQ_CELLS_ADDR + 4u)
#define H97E SIS_H97E_ADDR
#define STAB 0x680u
#define SCRATCH 0x700u
/* sis_dlist and its bound. $18E7C loads the queue as an operand
 * and $18EA4 computes the end with `lea (0x1f,A2)`, so QEND is
 * not a place the fixture gets to choose. These were $780 and
 * $790 - and $790 is sixteen past $780, where the machine's is
 * thirty-one. */
#define Q SIS_DLIST_ADDR
#define QEND (SIS_DLIST_ADDR + SIS_DLIST_LEN - 1u)
/* sis_olist, where $18E82 reads it. This was $7A0. */
#define SPAWN SIS_OLIST_ADDR
#define SEND 0x7C0u
/* sis_idmap, where $18EB8 reads it. This was $7E0. */
#define BTAB SIS_IDMAP_ADDR
/* sis_recctl's four cells, AT THEIR REAL ADDRESSES: the routine reads
 * them out of the map now rather than off a context. They used to sit
 * at 0x900-0x990 with the request and the queue deliberately sharing
 * one address and the queue overridden per case; the real cells are
 * distinct, which is the truer arrangement. All four lie past the
 * region fresh() clears, so clear_reccells() below does them. */
#define RECQ (SIS_PUBREQ_CELLS_ADDR + 4u)
#define RECT1 SIS_IDMAP_ADDR
#define RECCNT SIS_RECCOUNT_ADDR
#define RECU SIS_DLIST_ADDR
#define RSTATE 0xA00u
#define RFLAGS 0xA02u
#define RTIMER 0xA04u
#define RLVL 0xA06u
#define RREC 0xB00u
#define RSTAB 0xE00u
#define RSCR 0xE80u

/* The region fresh() clears. The IMAGE is larger, because sis_recctl's
 * cells live at their real addresses out past work RAM; clearing all
 * of that per case would touch every page the calloc leaves alone on
 * purpose, so the few cells past MEMSZ are cleared by name. */
#define MEMSZ 0x1E000u
#define IMGSZ (SIS_PUBREQ_CELLS_ADDR + 0x20u)

/* Heap image: an out-of-range offset meets an ASan redzone and
 * aborts instead of landing in .bss padding. calloc keeps the
 * old zeroed-array start state. */
static uint8_t *mem;
static int failures = 0;

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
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

static void put32(uint8_t *p, uint32_t off, uint32_t v)
{
    p[off] = (uint8_t)(v >> 24);
    p[off + 1] = (uint8_t)(v >> 16);
    p[off + 2] = (uint8_t)(v >> 8);
    p[off + 3] = (uint8_t)v;
}

static uint32_t get32(const uint8_t *p, uint32_t off)
{
    return ((uint32_t)p[off] << 24) | ((uint32_t)p[off + 1] << 16) |
           ((uint32_t)p[off + 2] << 8) | p[off + 3];
}

static void wscript(uint32_t addr, const uint16_t *words, unsigned int n)
{
    unsigned int i;

    for (i = 0; i < n; i++)
        put16(mem, addr + i * 2u, words[i]);
}

static void base_script(struct sis_script *t)
{
    memset(t, 0, sizeof *t);
    t->rom0 = ROM0;
    t->dis = DIS;
    t->latch = LATCH;
    t->cnt75c = CNT75C;
    t->clr75e = CLR75E;
    t->base = BASE;
    t->nslots = NSLOTS;
    t->stab = STAB;
    t->w44a = W44A;
    t->w456 = W456;
    t->w44e = W44E;
    t->w458 = W458;
    t->w452 = W452;
    t->w45a = W45A;
    /* rec.req/cnt/q/t1 were wired here; sis_recctl reads all four out
     * of the map, so the fixture stages them instead of naming them. */
}

/* The cells past MEMSZ, cleared by name because the memset above
 * would otherwise touch every page the calloc leaves alone.
 *
 * THE QUEUE AND THE OLIST JOINED THE LIST when sis_spawnrec
 * stopped taking them as fields: $4003BC and $4001DC are its own
 * operands, and both are past MEMSZ, so a case would otherwise
 * inherit whatever the one before it planted. */
static void clear_reccells(void)
{
    memset(mem + RECQ, 0, 8);
    memset(mem + RECT1, 0, 8);
    mem[RECCNT] = 0;
    mem[RECU] = 0;
    memset(mem + SIS_DLIST_ADDR, 0, SIS_DLIST_LEN);
    memset(mem + SIS_OLIST_ADDR, 0, SIS_OLIST_LEN);
    memset(mem + SIS_IDMAP_ADDR, 0, 0x80u);
}

static void fresh(void)
{
    memset(mem, 0, MEMSZ);
    clear_reccells();
    mem[LATCH] = 0xFF;
    mem[Q] = 0xFF;
    put16(mem, NSLOTS, 1);
    put16(mem, H97E, 0x40);
}

static void base_req(struct sis_scriptereq *t)
{
    memset(t, 0, sizeof *t);
    base_script(&t->script);
    t->state = RSTATE;
    t->flags = RFLAGS;
    t->timer = RTIMER;
    t->rec = RREC;
    t->rstab = RSTAB;
    t->scr0b = 0x1D766u;
    t->scr0d = 0x1D7ACu;
    t->sp3.lvl = RLVL;
}

/* Opcode $00 flavor 1 then $03: position shifts, anim words,
 * staged publish request, then the stop. */
static void v_op0_flavor1(void)
{
    static const uint16_t prog[] = { 0x00, 2, 4, 8, 0x0001, 0x0005,
        0x1111, 0x2222, 0x0000, 0x1234, 0x03, 0xBE00 };
    struct sis_script t;

    fresh();
    base_script(&t);
    put32(mem, SLOT + 0x46, 0x00001234u);
    put32(mem, SLOT + 0x4A, 0x00005678u);
    wscript(SCRIPT, prog, 12);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x0C) == 0x00100000u, "v0 x");
    check(get32(mem, SLOT + 0x10) == 0x00200000u, "v0 y");
    check(get32(mem, SLOT + 0x14) == 0x00080000u, "v0 z");
    check(mem[SLOT + 0x1E] == 1, "v0 e");
    check(mem[SLOT + 0x1F] == 5, "v0 f");
    check(get32(mem, SLOT + 0x42) == ROM0, "v0 rom");
    check(get16(mem, SLOT + 0x26) == 0x1111u, "v0 a26");
    check(get16(mem, SLOT + 0x28) == 0x2222u, "v0 a28");
    check(get32(mem, SLOT + 0x46) == 0x00001234u, "v0 t46");
    check(get32(mem, SLOT + 0x3E) == 0x00001234u, "v0 t3e");
    check(get32(mem, REQ970) == 0x00001234u, "v0 req0");
    check(get32(mem, REQ974) == SLOT, "v0 req4");
    check(get16(mem, SLOT + 0x1C) == 0xBE00u, "v0 s1c");
    check(mem[SLOT + 0x1A] == 0, "v0 mode");
    check(get32(mem, SLOT + 0x36) == SCRIPT + 24u, "v0 end");
    check(mem[LATCH] == 0xFF, "v0 quiet");
}

/* Opcode $00 other flavor then $03: spawn queue claims slot
 * 0 for the (flavor, index) pair. */
static void v_op0_flavor5(void)
{
    static const uint16_t prog[] = { 0x00, 1, 1, 1, 0x0002, 0x0005,
        0x03, 0xBE01 };
    struct sis_script t;

    fresh();
    base_script(&t);
    mem[SLOT + 0x19] = 7;
    wscript(SCRIPT, prog, 8);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x3E) == ROM0, "v1 t3e");
    check(mem[SPAWN] == 5, "v1 spawn0");
    check(mem[SPAWN + 1] == 7, "v1 spawn1");
    check(mem[Q] == 0, "v1 q0");
    /* The two box checks that were here are gone with the address
     * they read. sis_spawnrec's box is a LOCAL now, the way $18E6C
     * keeps it on the stack, so nothing outside the call can see it -
     * which is also true of the ROM's. They asserted 5 and 7, the
     * same pair "v1 spawn0" and "v1 spawn1" above already take from
     * the real spawn record, so no coverage goes with them. */
    check(get16(mem, SLOT + 0x1C) == 0xBE01u, "v1 s1c");
    check(mem[LATCH] == 0xFF, "v1 quiet");
}

/* Opcode $00 flavor 6: counter and clear bytes. */
static void v_op0_flavor6(void)
{
    static const uint16_t prog[] = { 0x00, 0, 0, 0, 0x0002, 0x0006,
        0x03, 0xBE02 };
    struct sis_script t;

    fresh();
    base_script(&t);
    mem[CNT75C] = 0x41;
    mem[CLR75E] = 0xFF;
    wscript(SCRIPT, prog, 8);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x52) == 0, "v1b p52");
    check(get16(mem, SLOT + 0x54) == 0x0500u, "v1b p54");
    check(mem[CLR75E] == 0, "v1b clr");
    check(mem[CNT75C] == 0x42, "v1b cnt");
    check(mem[SLOT + 0x25] == 0, "v1b c25");
}

/* Opcode $00 flavor 3: display block fixup. */
static void v_op0_flavor3(void)
{
    static const uint16_t prog[] = { 0x00, 0, 0, 0, 0x0002, 0x0003,
        0x03, 0xBE03 };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, prog, 8);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x4E) == 0xFFFFFE00u, "v1c p4e");
    check(get32(mem, W44A) == 0x000211FEu, "v1c w44a");
    check(mem[W456] == 2, "v1c w456");
    check(get32(mem, W44E) == 0x0002126Eu, "v1c w44e");
    check(mem[W458] == 3, "v1c w458");
    check(get32(mem, W452) == 0x000212B2u, "v1c w452");
    check(mem[W45A] == 3, "v1c w45a");
}

/* Opcodes $01 and $02: mode stops with the table refresh. */
static void v_op1_op2(void)
{
    static const uint16_t p1[] = { 0x01, 0x1234, 0x0056 };
    static const uint16_t p2[] = { 0x02, 0x2345, 0x0067 };
    struct sis_script t;

    fresh();
    base_script(&t);
    put32(mem, SLOT + 0x4A, 0x0000ABCDu);
    wscript(SCRIPT, p1, 3);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x1C) == 0x1234u, "v2 1c");
    check(mem[SLOT + 0x21] == 0x56, "v2 21");
    check(get32(mem, SLOT + 0x3E) == 0x0000ABCDu, "v2 3e");
    check(mem[SLOT + 0x20] == 0, "v2 20");
    check(mem[SLOT + 0x1A] == 1, "v2 1a");
    check(mem[LATCH] == 0xFF, "v2 quiet");

    fresh();
    base_script(&t);
    mem[SLOT + 0x1F] = 0x0A;
    put32(mem, SLOT + 0x46, 0x0000DCBAu);
    wscript(SCRIPT, p2, 3);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(mem[LATCH] == 0x60, "v2b sfx");
    check(get16(mem, SLOT + 0x1C) == 0x2345u, "v2b 1c");
    check(mem[SLOT + 0x23] == 0x67, "v2b 23");
    check(get32(mem, SLOT + 0x3E) == 0x0000DCBAu, "v2b 3e");
    check(mem[SLOT + 0x1A] == 2, "v2b 1a");
}

/* Opcodes $04/$05: two trips through the velocity body. */
static void v_op4_op5(void)
{
    static const uint16_t prog[] = { 0x04, 0x0002, 0x0E, 0x0010,
        0x0020, 0x05, 0x03, 0xBE04 };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, prog, 8);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(mem[SLOT + 0x24] == 0, "v3 cnt");
    check(get32(mem, SLOT + 0x2A) == SCRIPT + 4u, "v3 tgt");
    check(get32(mem, SLOT + 0x00) == 0x00001000u, "v3 v0");
    check(get32(mem, SLOT + 0x04) == 0x00002000u, "v3 v4");
    check(get16(mem, SLOT + 0x1C) == 0xBE04u, "v3 s1c");
}

/* Opcode $05 with a zero counter jumps at once. */
static void v_op5_zero(void)
{
    static const uint16_t head[] = { 0x05 };
    static const uint16_t tail[] = { 0x03, 0xBE05 };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, head, 1);
    wscript(SCRIPT + 2, tail, 2);
    put32(mem, SLOT + 0x24, 0);
    put32(mem, SLOT + 0x2A, SCRIPT + 2);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x1C) == 0xBE05u, "v3b 1c");
}

/* Opcodes $06/$07: the second counter loop. */
static void v_op6_op7(void)
{
    static const uint16_t prog[] = { 0x06, 0x0002, 0x0E, 0x0030,
        0x0040, 0x07, 0x03, 0xBE06 };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, prog, 8);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(mem[SLOT + 0x25] == 0, "v4 c25");
    check(get16(mem, SLOT + 0x1C) == 0xBE06u, "v4 s1c");
}

/* Opcodes $09, $0A, $0B: the jump and bookmark pair. */
static void v_jumps(void)
{
    static const uint16_t p9[] = { 0x09, 0, 0, 0, 0, 0, 0x03, 0xBE07 };
    static const uint16_t pa[] = { 0x0A, 0, 0, 0x03, 0xBE08 };
    static const uint16_t pb[] = { 0x0B };
    static const uint16_t pc[] = { 0x03, 0xBE09 };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, p9, 8);
    put32(mem, SCRIPT + 2, SCRIPT + 12);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x1C) == 0xBE07u, "v5 1c");
    check(get32(mem, SLOT + 0x36) == SCRIPT + 16u, "v5 end");

    fresh();
    base_script(&t);
    wscript(SCRIPT, pa, 5);
    put32(mem, SCRIPT + 2, SCRIPT + 6);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x32) == SCRIPT + 6u, "v5b s32");
    check(get16(mem, SLOT + 0x1C) == 0xBE08u, "v5b 1c");

    fresh();
    base_script(&t);
    wscript(SCRIPT, pb, 1);
    wscript(SCRIPT + 2, pc, 2);
    put32(mem, SLOT + 0x32, SCRIPT + 2);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x1C) == 0xBE09u, "v5c 1c");
}

/* Opcodes $0C, $0D, $0E: table plants and velocity words. */
static void v_tables(void)
{
    static const uint16_t pcd[] = { 0x0C, 0x1111, 0x2222,
        0x0D, 0x3333, 0x4444, 0x03, 0xBE0A };
    static const uint16_t pe[] = { 0x0E, 0x0012, 0xFF34, 0x03, 0xBE0B };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, pcd, 8);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x46) == 0x11112222u, "v6 46");
    check(get32(mem, SLOT + 0x4A) == 0x33334444u, "v6 4a");
    check(get32(mem, SLOT + 0x3E) == 0x33334444u, "v6 3e");

    fresh();
    base_script(&t);
    wscript(SCRIPT, pe, 5);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x00) == 0x00001200u, "v6b v0");
    check(get32(mem, SLOT + 0x04) == 0xFFFF3400u, "v6b v4");
}

/* Opcode $0F: record control sub-op 1 clears a request that
 * names this record. */
static void v_op0f(void)
{
    static const uint16_t prog[] = { 0x0F };
    struct sis_script t;

    fresh();
    base_script(&t);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x1A] = 4;
    mem[SLOT + 0x1E] = 2;
    mem[SLOT + 0x1F] = 5;
    mem[SLOT + 0x19] = 9;
    put32(mem, RECQ, SLOT);
    mem[RECCNT] = 3;
    /* The queue head terminates the unqueue walk at once. It used to
     * be pointed at a spare cell per case; the queue is $4003BC now,
     * so the terminator goes there. */
    mem[RECU] = 0xFF;
    put32(mem, RECT1, 0xFFFFFFFFu);
    put32(mem, RECT1 + 4, 0xFFFFFFFFu);
    wscript(SCRIPT, prog, 1);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(mem[SLOT + 0x18] == 0, "v7 18");
    check(mem[SLOT + 0x1A] == 0, "v7 1a");
    check(get32(mem, RECQ) == 0 && get32(mem, RECQ + 4) == 0,
          "v7 reqz");
}

/* Opcode $10: fold the velocity longs into the position. */
static void v_op10(void)
{
    static const uint16_t prog[] = { 0x10, 0x03, 0xBE0C };
    struct sis_script t;

    fresh();
    base_script(&t);
    put32(mem, SLOT + 0x00, 0x00010000u);
    put32(mem, SLOT + 0x04, 0x00020000u);
    put32(mem, SLOT + 0x0C, 0x00100000u);
    put32(mem, SLOT + 0x10, 0x00200000u);
    wscript(SCRIPT, prog, 3);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x0C) == 0x00110000u, "v8 x");
    check(get32(mem, SLOT + 0x10) == 0x00220000u, "v8 y");
    check(get16(mem, SLOT + 0x1C) == 0xBE0Cu, "v8 s1c");
}

/* Opcode $11: bookmark the opcode and stamp the class. */
static void v_op11(void)
{
    static const uint16_t prog[] = { 0x11, 0x002E, 0x03, 0xBE0D };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, prog, 4);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x32) == SCRIPT, "v9 s32");
    check(mem[SLOT + 0x1A] == 4, "v9 mode");
    check(mem[SLOT + 0x1B] == 0x2E, "v9 cls");
}

/* Opcode $08 hit: a live slot within three tiles takes the
 * jump and rings $31. */
static void v_op8_hit(void)
{
    static const uint16_t prog[] = { 0x08, 0, 0, 0, 0x03, 0xBE0E };
    struct sis_script t;

    fresh();
    base_script(&t);
    put16(mem, NSLOTS, 2);
    put32(mem, SLOT + 0x0C, 0x00100000u);
    put32(mem, SLOT + 0x10, 0x00200000u);
    put32(mem, BASE + 0x0C, 0x00100000u);
    put32(mem, BASE + 0x10, 0x00200000u);
    mem[BASE + 0x18] = 1;
    put32(mem, BASE + 0xE2 + 0x0C, 0x00900000u);
    put32(mem, BASE + 0xE2 + 0x10, 0x00900000u);
    mem[BASE + 0xE2 + 0x18] = 1;
    wscript(SCRIPT, prog, 6);
    put32(mem, SCRIPT + 4, SCRIPT + 8);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(mem[LATCH] == 0x31, "v10 sfx");
    check(get16(mem, SLOT + 0x1C) == 0xBE0Eu, "v10 1c");
}

/* Opcode $08 miss and nonzero word: fall through. */
static void v_op8_miss(void)
{
    static const uint16_t pm[] = { 0x08, 0, 0, 0x03, 0xBE0F };
    static const uint16_t pz[] = { 0x08, 0x0007, 0, 0x03, 0xBE10 };
    struct sis_script t;

    fresh();
    base_script(&t);
    put16(mem, NSLOTS, 1);
    put32(mem, SLOT + 0x0C, 0x00100000u);
    put32(mem, SLOT + 0x10, 0x00200000u);
    put32(mem, BASE + 0x0C, 0x00900000u);
    put32(mem, BASE + 0x10, 0x00900000u);
    mem[BASE + 0x18] = 1;
    wscript(SCRIPT, pm, 5);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x1C) == 0xBE0Fu, "v10b 1c");
    check(mem[LATCH] == 0xFF, "v10b quiet");

    fresh();
    base_script(&t);
    wscript(SCRIPT, pz, 5);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x1C) == 0xBE10u, "v10c 1c");
}

/* Opcode $12 pass and block: the jump needs every live slot
 * to fail the class match. */
static void v_op12(void)
{
    static const uint16_t pp[] = { 0x12, 0, 0, 0x03, 0xBE11 };
    static const uint16_t pb[] = { 0x12, 0, 0, 0x03, 0xBE12 };
    struct sis_script t;

    fresh();
    base_script(&t);
    mem[SLOT + 0x1B] = 0x20;
    mem[SLOT + 0x18] = 1;
    put16(mem, NSLOTS, 1);
    mem[BASE + 0x18] = 1;
    mem[BASE + 0x1B] = 0x10;
    put32(mem, STAB + (0x20 - 0x1E) * 4u, 0x0000004Du);
    wscript(SCRIPT, pp, 5);
    put32(mem, SCRIPT + 2, SCRIPT + 6);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(mem[LATCH] == 0x4D, "v11 sfx");
    check(get16(mem, SLOT + 0x1C) == 0xBE11u, "v11 1c");

    fresh();
    base_script(&t);
    mem[SLOT + 0x1B] = 0x20;
    put16(mem, NSLOTS, 1);
    mem[BASE + 0x18] = 1;
    mem[BASE + 0x1B] = 0x20;
    put32(mem, STAB + (0x20 - 0x1E) * 4u, 0x0000004Du);
    wscript(SCRIPT, pb, 5);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get16(mem, SLOT + 0x1C) == 0xBE12u, "v11b 1c");
    check(mem[LATCH] == 0xFF, "v11b quiet");
}

/* Unknown opcode exits at once. */
static void v_unknown(void)
{
    static const uint16_t prog[] = { 0x0013 };
    struct sis_script t;

    fresh();
    base_script(&t);
    wscript(SCRIPT, prog, 1);
    put32(mem, SLOT + 0x36, SCRIPT);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x36) == SCRIPT + 2u, "v12 end");
}

/* Requester in state 4: class 5 sounds $15 once. */
static void r_state4(void)
{
    struct sis_scriptereq t;

    fresh();
    base_req(&t);
    put16(mem, RSTATE, 4);
    mem[SLOT + 0x1B] = 5;
    sis_scriptereq((const struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[LATCH] == 0x15, "r0 sfx");
    check(mem[RFLAGS] == 1, "r0 flag");
    mem[LATCH] = 0xFF;
    sis_scriptereq((const struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[LATCH] == 0xFF, "r0 once");
}

/* Requester in state 3 for class 7: entry sound, timer, one
 * matching flavor-$0B record planted and run. */
static void r_state3(void)
{
    static const uint16_t body[] = { 0x03, 0xBE13 };
    struct sis_scriptereq t;
    uint32_t r0 = RREC + 3u * 0x56u;

    fresh();
    base_req(&t);
    put16(mem, RSTATE, 3);
    mem[SLOT + 0x1B] = 7;
    mem[r0 + 0x18] = 1;
    mem[r0 + 0x1A] = 4;
    mem[r0 + 0x1B] = 7;
    mem[r0 + 0x1F] = 0x0B;
    put32(mem, RSTAB + (7u - 0x1E) * 4u, 0x0000004Au);
    wscript(0x1D766u, body, 2);
    sis_scriptereq((const struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[LATCH] == 0x4A, "r1 last");
    check(mem[RFLAGS] == 2, "r1 flag");
    check(get16(mem, RTIMER) == 0x003Cu, "r1 timer");
    check(get16(mem, r0 + 0x1C) == 0xBE13u, "r1 rec1c");
    check(mem[r0 + 0x1A] == 0, "r1 recmode");
    check(get32(mem, r0 + 0x36) == 0x1D766u + 4u, "r1 recend");

    /* Entry sound alone with no matching record. */
    fresh();
    base_req(&t);
    put16(mem, RSTATE, 3);
    mem[SLOT + 0x1B] = 7;
    sis_scriptereq((const struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[LATCH] == 0x12, "r1 entry");

    /* $13A60 reads the class with move.b then ext.w and ext.l,
     * so the sound index is (int8_t)class - $1E as a SIGNED
     * long. A class of $80 is -128, which reads 632 bytes BELOW
     * the table; read unsigned it would have read 392 above it.
     * A class under $1E needs no row of its own because the
     * unsigned subtraction wraps to the same negative offset. */
    fresh();
    base_req(&t);
    put16(mem, RSTATE, 3);
    mem[SLOT + 0x1B] = 0x80;
    mem[r0 + 0x18] = 1;
    mem[r0 + 0x1A] = 4;
    mem[r0 + 0x1B] = 0x80;
    mem[r0 + 0x1F] = 0;
    put32(mem, RSTAB - 632u, 0x0000005Du);
    put32(mem, RSTAB + 392u, 0x0000006Eu);
    put32(mem, r0 + 0x36, 0x1D766u);
    wscript(0x1D766u, body, 2);
    sis_scriptereq((const struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[LATCH] == 0x5D, "r1 signed index");
}

/* Requester in state 3 for class $14: sound $0F. */
static void r_class14(void)
{
    struct sis_scriptereq t;

    fresh();
    base_req(&t);
    put16(mem, RSTATE, 3);
    mem[SLOT + 0x1B] = 0x14;
    sis_scriptereq((const struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[LATCH] == 0x0F, "r2 sfx");
    check(mem[RFLAGS] == 1, "r2 flag");
}

/* Requester in another state does nothing. */
static void r_idle(void)
{
    struct sis_scriptereq t;

    fresh();
    base_req(&t);
    put16(mem, RSTATE, 2);
    mem[SLOT + 0x1B] = 5;
    sis_scriptereq((const struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[LATCH] == 0xFF, "r3 quiet");
    check(mem[RFLAGS] == 0, "r3 flag");
}

/* Real $1D766 script head bytes, read out of the ROM. */
static void r_real(void)
{
    static const uint8_t head[16] = {
        0x00, 0x0C, 0x00, 0x02, 0x1F, 0xC2, 0x00, 0x02,
        0x00, 0x01, 0x00, 0x02, 0x00, 0x04, 0x00, 0x00
    };
    struct sis_script t;
    unsigned int i;

    fresh();
    base_script(&t);
    for (i = 0; i < 16; i++)
        mem[RSCR + i] = head[i];
    put32(mem, SLOT + 0x46, 0x00007777u);
    put32(mem, SLOT + 0x4A, 0x00008888u);
    put32(mem, SLOT + 0x36, RSCR);
    sis_script(SREC, &t);
    check(get32(mem, SLOT + 0x46) == 0x00021FC2u, "r4 t46");
    check(get32(mem, SLOT + 0x3E) == 0x00021FC2u, "r4 t3e");
    check(get16(mem, SLOT + 0x1C) == 0x0001u, "r4 s1c");
    check(mem[SLOT + 0x1A] == 2, "r4 mode");
}

int main(void)
{
    mem = calloc(IMGSZ, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem;
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    v_op0_flavor1();
    v_op0_flavor5();
    v_op0_flavor6();
    v_op0_flavor3();
    v_op1_op2();
    v_op4_op5();
    v_op5_zero();
    v_op6_op7();
    v_jumps();
    v_tables();
    v_op0f();
    v_op10();
    v_op11();
    v_op8_hit();
    v_op8_miss();
    v_op12();
    v_unknown();
    r_state4();
    r_state3();
    r_class14();
    r_idle();
    r_real();
    if (failures == 0)
        printf("all script checks passed\n");
    free(mem);
    return failures != 0;
}
