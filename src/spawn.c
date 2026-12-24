/* Record spawners: arm a record with a program, ask whether one is
 * already armed with it, and clear it again, for drive records; and the
 * steelie placer with the two leaves only it calls. See src/spawn.h for
 * why they live together and what stayed in src/slots.c.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "spawn.h"

#include "membus.h"
#include "memmap.h"
#include "rand.h"
#include "records.h"
#include "respawn.h" /* sis_rbab2, sis_rground, sis_rscroll */
#include "slots.h"   /* sis_freescan, sis_unqueue, sis_killslot */

/* $12DFA's cells, named here rather than carried. The level word is the
 * map's, as all four sibling spawners read it; the free scan's pointer
 * table and the LFSR seed are the addresses rom3.c and board.c both
 * spelled. `mem` goes with the context - sis_freescan losing its own is
 * what made that possible, since this routine built one per iteration of
 * the walk. */
#define TRANS_PTAB 0x1F016u     /* $12D7C, the free scan's pointers */
#define TRANS_RAND 0x4003A6u    /* the LFSR seed, as $17346 has it */

/* NO `mem`, NO CONTEXT AND THE SUB-OP NARROWS INSIDE, which is what
 * makes rom3_12f44 one `jmp`. It pushed four longs and a struct pointer
 * - the base as a literal zero, the sub-op narrowed from a byte through
 * an address register - for a measured 149 cycles of wrapper on a
 * routine the ROM runs in 155. The gap was more wrapper than routine.
 *
 * IT IS A DRIVE RECORD, and the body says so rather than the callers:
 * +$3A, +$1E and +$1F are script_src, flag1e and flavor, which no other
 * kind declares. Both callers agree anyway - sis_freescan walks a
 * 25-long pointer table, and board.c wires sis_plantrec's own table to
 * the same $1F016 the transition planter uses - but per
 * docs/record-format.md the walker settles the kind, and here the fields
 * settle it independently.
 *
 * ONE CURSOR FOR THE RECORD, not an at_ call per field: the ROM keeps it
 * in an address register and reads the rest at displacements, and
 * src/membus.h's own note says an address recomputed per access is the
 * indexed-mode cost $18FD0 and $1ABD4 both measured. A struct pointer is
 * that cursor with names on it. The map cells either side are single
 * accesses and stay as at_ calls.
 *
 * WHAT WITNESSES WHAT, measured by breaking each. Moving the plant from
 * +$3A fails check-sub at once. MOVING THE COUNTER CELL DOES NOT, and the
 * row does witness sis_reccount both before and after: the decrement
 * needs the record's +$1F to read 6, and none of the nine live calls has
 * it, so that witness is VACUOUS for this path. The host test is what
 * holds the counter's address, and it does - the same break fails
 * `make check`. */
void sis_recctl(struct sis_drive_rec *rec, int32_t sub,
                const uint16_t *script)
{
    /* THE SUB-OP IS A BYTE, SIGN-EXTENDED, and the double cast is that
     * and not decoration. The caller pushes a long at (8,SP) but $12F48
     * reads `move.b (0xb,SP),D0b` - big-endian, so the LOW byte of it -
     * then `ext.w` and `ext.l` sign-extend it before the compares.
     *
     * It changes answers. A sub-op of $100 has a low byte of 0, so the
     * ROM PLANTS; comparing the long would match neither arm and
     * silently do nothing. $FF reads as -1 and returns, where the long
     * is 255. The vectors pass 5 and -1, which only reach the easy
     * half. */
    int s = (int)(int8_t)sub;

    if (s < 0)
        return;
    if (s == 0) {
        /* SUB 0 PLANTS THE SCRIPT AND WAKES THE RECORD, which the
         * field names now state: +$3A is where $13068's case 3 reloads
         * the program counter from, so this is what arms the bytecode
         * the record will run. */
        rec->script_src = (script != NULL) ? SIS_OFF(script) : 0u;
        rec->h.mode = 3;
        rec->h.status = 1;
    } else if (s == 1) {
        /* RETRACT THE DRAW REQUEST, but only this record's.
         * sis_draw_rec holds the record's own address, which is the one
         * place this routine still needs the number: sis_pubreq writes
         * SIS_OFF(slot) there, so the comparison is symmetric with how
         * it was filled.
         *
         * sis_drawn_frame GOES FIRST, which is the ROM's order at
         * $12F88 before $12F8E. Nothing here depends on it, but $1344C
         * and $13EE6 both run off a vblank and read the pair, so the
         * order is kept rather than reasoned about.
         *
         * THESE WERE +$4 AND +$8 off a 12-byte block until the map
         * split it into three. The offsets were never a layout: every
         * access in the ROM is absolutely addressed, so these are three
         * of Atari's global variables and the block was ours. */
        if (SIS_OFF(rec) == at_u32(SIS_DRAW_REC_ADDR)) {
            at_put32(SIS_DRAWN_FRAME_ADDR, 0);
            at_put32(SIS_DRAW_REC_ADDR, 0);
        }
        rec->h.status = 0;
        rec->h.mode = 0;
        if ((int8_t)rec->flavor == 6) {
            uint8_t *c = SIS_AT(SIS_RECCOUNT_ADDR);

            c[0] = (uint8_t)(c[0] - 1u);
        }
        if ((int8_t)rec->flag1e != 1)
            sis_unqueue((int)(int8_t)rec->flavor,
                        (int)(int8_t)rec->h.index);
    }
}

/* Pointer matcher: report whether a live drive record holds the caller
 * pointer. Lands in .text.setup with the other setup leaves.
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN. $12DB0 takes the caller record
 * at (8,SP) behind one pushed D2 and that is the whole of its frame; the
 * table it walks is an INSTRUCTION LITERAL, `movea.l #0x400a9c,A1` at
 * $12DB6, which the map already names SIS_DRIVEREC_ADDR. The context
 * carried all three - a base, the record and the table - where the ROM
 * is handed one, so the struct is gone and rom3_12dae is a bare jump.
 *
 * THE TABLE GEOMETRY IS THE ROM'S TOO: 25 records of stride $56, which
 * $12DE4 counts with `cmpi.b #0x19,D1b` against a $56 added to A1 each
 * pass. The one caller left in src/ supplies nothing but the record.
 *
 * BOTH SIDES ARE TYPED, and they are DIFFERENT kinds, which is the whole
 * of what this routine does. What it scans is the drive array -
 * SIS_DRIVE_COUNT and the $56 stride are that record's own sizeof, so
 * the geometry above is asserted rather than restated.
 *
 * ITS A/B ROW NO LONGER PAIRS ON THE ARGUMENT. Atari's $12DAE is handed
 * an ENTRY and this is handed the SCRIPT, so routines.rhai carries
 * `nargs` 0 for it and the answer is the whole witness; see the note
 * there before widening it. */
SIS_PLACE(".text.setup")
int32_t sis_ptrmatch(const uint16_t *script)
{
    uint32_t want = (script != NULL) ? SIS_OFF(script) : 0u;
    const struct sis_drive_rec *tab =
        (const struct sis_drive_rec *)(const void *)SIS_AT(SIS_DRIVEREC_ADDR);
    unsigned int i;

    for (i = 0; i < SIS_DRIVE_COUNT; i++) {
        const struct sis_drive_rec *s = tab + i;

        if (s->h.status == 1 &&
            (s->script_src == want ||
             (script == NULL && s->flavor == 0x0Cu)))
            return 1;
    }
    return 0;
}

/* Record planter: scan for the first free record, then run sub 0 with
 * the caller pointer; a full table skips the call. Lands in .text.setup
 * with the other setup leaves. */
SIS_PLACE(".text.setup")
void sis_plantrec(const struct sis_plantrec *t)
{
    int32_t rec = sis_freescan(t->ftab_addr);

    if (rec != -1)
        sis_recctl(SIS_AS(struct sis_drive_rec, (uint32_t)rec), 0,
                   t->script);
}

/* Transition planter: plant every unheld straddling entry, then sweep
 * the stale drive records. A missed free scan ends planting early; the
 * BNE counter makes 25 the exact sweep trip total. Lands in .text.setup
 * with the other setup leaves.
 *
 * THE TABLES ARE PARAMETERS, and the two that were addresses are gone.
 * $12E0E reads `at_u32($1DEC0 + level * 4)`, which is what a compiler
 * emits for indexing an array of pointers, so both are declared as the
 * arrays they always were. See src/spawn.h for who passes what. */
SIS_PLACE(".text.setup")
void sis_transplant_from(int c1, int c2,
                         const struct sis_script_entry *const *levels,
                         const uint16_t *const (*subs)[SIS_SCRIPT_SUBTAB_LEN])
{
    unsigned int lv = (unsigned int)at_u16(SIS_LEVEL_ADDR);
    const struct sis_script_entry *e;
    int done = 0;

    /* The ROM indexes six longs with whatever the level word holds; a C
     * array deserves a bound that says so, as rsp_points has. */
    if (lv >= SIS_SCRIPT_LEVELS)
        lv = 0;

    for (e = levels[lv]; e->lo != SIS_SCRIPT_END && !done; e++) {
        int b0 = (int)(int8_t)e->lo;
        int b1 = (int)(int8_t)e->hi;

        if (sis_ptrmatch(e->script) == 0 &&
            (c2 == b0 || c2 == b1) && (c1 < b0 || b1 < c1)) {
            if (e->script == NULL) {
                /* A NULL POINTER TAKES THE RANDOM ARM: the flip
                 * picks one of FOUR sub-tables and the loop plants
                 * all four of its entries, so one list entry arms
                 * four scripts at once. */
                uint16_t st = at_u16(TRANS_RAND);
                const uint16_t *const *sub = subs[sis_rand(&st, 4u)];
                unsigned int j;

                at_put16(TRANS_RAND, st);
                for (j = 0; j < SIS_SCRIPT_SUBTAB_LEN; j++) {
                    int32_t rec = sis_freescan(TRANS_PTAB);
                    struct sis_drive_rec *d;

                    if (rec == -1) {
                        done = 1;
                        break;
                    }
                    d = SIS_AS(struct sis_drive_rec, (uint32_t)rec);
                    d->span_lo = (uint16_t)(int16_t)b0;
                    d->span_hi = (uint16_t)(int16_t)b1;
                    sis_recctl(d, 0, sub[j]);
                }
            } else {
                int32_t rec = sis_freescan(TRANS_PTAB);

                if (rec == -1) {
                    done = 1;
                } else {
                    struct sis_drive_rec *d =
                        SIS_AS(struct sis_drive_rec, (uint32_t)rec);

                    d->span_lo = (uint16_t)(int16_t)b0;
                    d->span_hi = (uint16_t)(int16_t)b1;
                    sis_recctl(d, 0, e->script);
                }
            }
        }
    }
    /* The sweep: sub-op 1 unplants what the marble has left. The
     * `base + k * stride` this walked was the drive array, which is
     * the type the stride was standing in for. */
    {
        struct sis_drive_rec *tab =
            SIS_AS(struct sis_drive_rec, SIS_DRIVEREC_ADDR);
        uint32_t k;

        for (k = 0; k < SIS_DRIVE_COUNT; k++) {
            struct sis_drive_rec *d = tab + k;
            int lo = (int)(int16_t)d->span_lo;
            int hi = (int)(int16_t)d->span_hi;

            if (d->h.status == 1 &&
                ((c1 == lo && c2 < lo) || (c1 == hi && hi < c2)))
                sis_recctl(d, 1, NULL);
        }
    }
}

/* Steelie free-slot scan: 2 table longs, last clear +0x18
 * byte wins, -1 when none does. The BNE counter makes 2
 * the exact trip total. Lands in .text.setup with the
 * other setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_steeliefree(const struct sis_steeliefree *t)
{
    int32_t found = -1;
    unsigned int c;

    for (c = 0; c < SIS_MARBLE_COUNT; c++) {
        uint32_t rec = at_u32(t->tab_addr + c * 4u);

        if (at_b(rec + SIS_REC_AT(status)) == 0)
            found = (int32_t)rec;
    }
    return found;
}

/* Steelie holder check: 2 stride-$7C records, a live
 * record holding the caller long reports 1, else 0. The
 * BNE counter makes 2 the exact trip total, with an early
 * return on a hit. Lands in .text.setup with the other
 * setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_steeliematch(const struct sis_steeliematch *t)
{
    uint32_t want = at_u32(t->rec_addr + SIS_SPAWN_AT(def));
    unsigned int i;

    for (i = 0; i < SIS_MARBLE_COUNT; i++) {
        uint32_t s = t->base_addr + i * SIS_MARBLE_STRIDE;

        if (at_b(s + SIS_REC_AT(status)) != 0 &&
            at_u32(s + SIS_MARBLE_AT(def_base)) == want)
            return 1;
    }
    return 0;
}

/* Steelie placer: level-table straddle planting plus the
 * stale-record kill sweep. A spent free-slot scan ends
 * planting early; the BNE trip totals stay exact on both
 * the free scan and the sweep. Lands in .text.setup with
 * the other setup leaves. */
SIS_PLACE(".text.setup")
void sis_steelieplace(int p1, int p2, const struct sis_steelieplace *t)
{
    uint16_t idx = at_u16(t->lvl_idx);
    uint32_t e = at_u32(t->lvl_tab + (uint32_t)idx * 4u);
    int8_t c1 = (int8_t)p1;
    int8_t c2 = (int8_t)p2;
    struct sis_steeliefree find;
    struct sis_steeliematch held;
    unsigned int k;

    find.tab_addr = t->free_tab;
    held.base_addr = t->steelie_base;
    while ((int8_t)at_b(e) != -1) {
        int32_t rec = sis_steeliefree(&find);

        if (rec == -1)
            break;
        held.rec_addr = e;
        if (sis_steeliematch(&held) == 0) {
            int8_t b0 = (int8_t)at_b(e);
            int8_t b1 = (int8_t)at_b(e + 1u);

            if ((c2 == b0 || c2 == b1) && (c1 < b0 || b1 < c1)) {
                uint32_t s = (uint32_t)rec;
                uint32_t ptr = at_u32(e + SIS_SPAWN_AT(def));
                int8_t px = (int8_t)at_b(ptr + SIS_NODE_AT(x));
                int8_t py = (int8_t)at_b(ptr + SIS_NODE_AT(y));
                int32_t g;
                unsigned int j;

                at_put32(s + SIS_MARBLE_AT(def_cur), ptr);
                at_put32(s + SIS_MARBLE_AT(def_base), ptr);
                *SIS_AT(s + SIS_REC_AT(spawn_attr)) = at_b(e + SIS_SPAWN_AT(attr));
                at_put16(s + SIS_MARBLE_AT(span_lo), (uint16_t)(int16_t)b0);
                at_put16(s + SIS_MARBLE_AT(span_hi), (uint16_t)(int16_t)b1);
                /* ONE GRAPH IS SPECIAL-CASED BY ADDRESS at $15A9A,
                 * level 2's first entry and no other. */
                if (at_u32(s + SIS_MARBLE_AT(def_base)) == 0x2276Eu) {
                    int16_t w78 =
                        (int16_t)((int)at_u16(s + SIS_MARBLE_AT(span_hi)) -
                                  0x10);

                    at_put16(s + SIS_MARBLE_AT(span_hi), (uint16_t)w78);
                }
                /* `<< $13` plus $40000 at $15AAC: the node's tile
                 * becomes a position centered in its cell. */
                at_put32(s + SIS_REC_AT(pos_x), (uint32_t)((int32_t)px * 0x80000 + 0x40000));
                at_put32(s + SIS_REC_AT(pos_y), (uint32_t)((int32_t)py * 0x80000 + 0x40000));
                /* The same tile pair, and the same two literals: this
                 * routine's `hi_addr` and `lo_addr` named $400696 and
                 * $400698 through a host base while calling the three
                 * routines that reach them absolutely. */
                at_put16(SIS_TILE_Y_ADDR,
                         0xFFFF);
                at_put16(SIS_TILE_X_ADDR,
                         0xFFFF);
                sis_rbab2(&((const struct sis_marble_rec *)(const void *)(SIS_AT(s)))->h);
                g = sis_rground(0);
                at_put32(s + SIS_REC_AT(ground), (uint32_t)g);
                at_put16(s + SIS_MARBLE_AT(word6C), 0xFFFFu);
                at_put32(s + SIS_REC_AT(vel_y), 0);
                at_put32(s + SIS_REC_AT(vel_x), 0);
                *SIS_AT(s + SIS_REC_AT(status)) = 1;
                *SIS_AT(s + SIS_MARBLE_AT(flag36)) = 0;
                *SIS_AT(s + SIS_REC_AT(mode)) = 0x20;
                at_put32(s + SIS_MARBLE_AT(clear_22), 0);
                at_put32(s + SIS_MARBLE_AT(clear_1E), 0);
                *SIS_AT(s + SIS_MARBLE_AT(flag67)) = 0;
                *SIS_AT(s + SIS_MARBLE_AT(flag56)) = 0;
                *SIS_AT(s + SIS_MARBLE_AT(cls)) = 0;
                /* THE SIGHT RUN'S LEADING WORDS, which is what `mulu
                 * #6` at $15B32 clears - and the array says so now
                 * where `trail + j * 6` only implied it. */
                for (j = 0; j < 5u; j++)
                    at_put16(s + SIS_MARBLE_AT(sight[j].value), 0);
                sis_rscroll((struct sis_scroll_rec *)(void *)(SIS_AT(s)), 0);
                sis_spawnrec(2, (int)(int8_t)at_b(s + SIS_REC_AT(index)));
            }
        }
        e += SIS_SPAWN_STRIDE;
    }
    /* $15B72: the span is a QUERY KEY, not a position - sweep the
     * live records and kill the one the marble has walked out of. */
    for (k = 0; k < SIS_MARBLE_COUNT; k++) {
        uint32_t s = t->steelie_base + k * SIS_MARBLE_STRIDE;

        if (at_b(s + SIS_REC_AT(status)) != 0) {
            int16_t w76 =
                (int16_t)at_u16(s + SIS_MARBLE_AT(span_lo));
            int16_t w78 =
                (int16_t)at_u16(s + SIS_MARBLE_AT(span_hi));
            int16_t q1 = (int16_t)c1;
            int16_t q2 = (int16_t)c2;

            if ((q1 == w76 && q2 < w76) || (q1 == w78 && w78 < q2))
                /* 1, 0 from $15BAC's `pea $0001` / `clr.l`. This site
                 * used the wiring's fields untweaked, so it inherited
                 * whatever the board happened to set - which was 0, 0 -
                 * and never modeled its own modes at all. The host
                 * fixture set clear = 1, grant = 0 and was right. */
                sis_killslot((struct sis_rec_head *)(void *)(SIS_AT(s)), 1, 0);
        }
    }
}
