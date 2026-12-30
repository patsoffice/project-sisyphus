/* $18E6C: add a motion object to the list, and $18F46: take one off.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "display_list.h"
#include "display_mob.h"

#include "cpuops.h"  /* SIS_REG, to pin the emitter's five pointers */

#include "membus.h"  /* at_u32 and SIS_AS_CONST, for the pointer tables */
#include "mobrec.h"  /* the per-kind record types $1B12A reads */
#include "pace.h"    /* sis_frame_wait, which $28CA6 ends on */
#include "players.h"
#include "recmap.h" /* the typed cells: sis_dlist, sis_olist */
#include "romcall.h"

/* The display list's last index, which is NOT its last byte. $18EA4 and
 * $18ED4 bound the scan at base + $1F, so the scan gives up at index 31
 * of a 32-byte list; $18F2A bounds the shift one lower, at base + $1E,
 * so a copy writes index 31 at the most and never runs off the end.
 * The two bounds differ by one ON PURPOSE and spelling them as one
 * number is how a port writes past the list. */
#define DLIST_SCAN_END 0x1F
#define DLIST_COPY_END 0x1E

/* $26D8A, tagged for tools/audit.py (FUN_00026d8a).
 *
 * SCROLL THE SCREEN AND CARRY THE SPRITES WITH IT. The vblank
 * service calls it once a frame: it advances sis_yscroll_live by a
 * step, publishes that to the hardware's scroll register, and then
 * adds the same step to the y field of every sprite in the live bank
 * so the two move together.
 *
 * THE STEP IS HALVED AND MAY BE NEGATED. $26D8E reads sis_scroll_step
 * as a SIGNED byte and $26D96 halves it with `asr.w`, so an odd
 * speed rounds toward minus infinity rather than toward zero.
 * sis_scroll_dir of $FF then flips the sign.
 *
 * ITS CALLER'S ARM ALREADY REQUIRES THAT BYTE TO BE 2 OR MORE, so a
 * step of zero does not arise on the live path. The halving and the
 * sign are still done as the ROM does them, because the entry is
 * also reachable from a plant and nothing here enforces the arm.
 *
 * THE SPRITE FIELD IS BITS 5 THROUGH 13. The step is shifted up five
 * to meet it, the sum is masked to $3FE0 and the other bits are put
 * back from the original word, so a y that overflows wraps INSIDE
 * its field and never carries into the flip bit at 15 or the low
 * five bits. A port that added to the whole word would corrupt both.
 *
 * IT STOPS AT THE SELF-REFERENCE, which is the terminator
 * sis_display_build seeds and the hardware stops on too: entry i
 * whose seq is i ends the list. The entry is written FIRST and the
 * test comes after, so the terminator's own y is updated before the
 * walk ends, and the walk is bounded at 60 whatever the stream says.
 *
 * ONE BANK OF THE EIGHT, chosen by bit 3 of sis_pageword_live, which
 * is the same selector sis_display_build uses. */
void sis_yscroll_pub(void)
{
    struct sis_mobbank *const banks =
        SIS_AS(struct sis_mobbank, SIS_MOBRAM_ADDR);
    struct sis_mobbank *page;
    int16_t step = (int16_t)((int8_t)sis_scroll_step[0] >> 1);
    uint16_t shifted;
    uint16_t i;

    if (sis_scroll_dir[0] == 0xFFu) {
        step = (int16_t)-step;
    }

    sis_yscroll_live = (uint16_t)(sis_yscroll_live + (uint16_t)step);
    at_put16(SIS_VREG_YSCROLL_ADDR, sis_yscroll_live);

    shifted = (uint16_t)((uint16_t)step << 5);
    page = &banks[(sis_pageword_live >> 3) & 1u];

    for (i = 0; i < 60u; i++) {
        const uint16_t w = page->y[i];

        page->y[i] = (uint16_t)(((uint16_t)(w + shifted) & 0x3FE0u)
                                | (w & 0xC01Fu));

        if (page->seq[i] == i) {
            break;
        }
    }
}

/* $1A80A, tagged for tools/audit.py (FUN_0001a80a).
 *
 * The painter's-order comparison: should `cand` be drawn before
 * `existing`? Both $18E6C, which inserts, and $1A7A8, which swaps, ask
 * this and nothing else does: those are its only two call sites.
 *
 * THE SORT KEY IS THE SUM OF THE THREE AXES. $1A816 through $1A86C
 * build four of them, `lo[0]+lo[1]+lo[2]` and `hi[0]+hi[1]+hi[2]` for
 * each record, and the first two comparisons are an overlap test on
 * that sum. For an isometric projection the sum of the three world axes
 * IS the distance along the view axis, which is why one add per corner
 * settles most pairs before any per-axis work happens.
 *
 * THE SUMS ARE 32-BIT AND ATARI MADE THEM SO. Every term arrives
 * through `ext.l` and every add is `add.l`, which is not the usual
 * narrowing this project wants: three signed words reach 98301 and a
 * word sum would wrap. There is no divide here, so `add.l` is native
 * and the width costs nothing.
 *
 * THEN THE SAME TEST PER AXIS, in the order 1, 0, 2. Each pair asks
 * whether one box lies wholly past the other on that axis and answers
 * at once if it does; falling through all three means the boxes
 * genuinely overlap, and $1A8C6 then answers 1.
 *
 * EVERY SUM IS BUILT BEFORE THE FIRST BRANCH, which is the ROM's own
 * shape: $1A86E is the first comparison and all four sums are complete
 * by then. Computing them lazily would be the cheaper C and a different
 * routine, the way precomputing past a `tst/beq` cost $1706C 208 cycles
 * a call in the other direction.
 */
int32_t sis_mob_precedes(const struct sis_mob *existing,
                         const struct sis_mob *cand)
{
    int32_t cand_near = cand->lo[0] + cand->lo[1] + cand->lo[2];
    int32_t cand_far = cand->hi[0] + cand->hi[1] + cand->hi[2];
    int32_t ex_near = existing->lo[0] + existing->lo[1] + existing->lo[2];
    int32_t ex_far = existing->hi[0] + existing->hi[1] + existing->hi[2];

    /* $1A86E `cmp.l D2,D3` with `bgt` OUT, so the equal case answers 0
     * and the strict case carries on. EVERY COMPARISON IN THIS ROUTINE
     * IS ON ITS BOUNDARY and each one is held by a vector built so that
     * loosening it answers the other way: group J of tests/test_setup.c,
     * J1 and J2 for these two sums and J3 to J7 for the axes. Three of
     * those vectors had to be rebuilt, because a first draft put boxes
     * one apart and the loosened code still reached the same answer by a
     * later branch. */
    if (ex_far <= cand_near)
        return 0;
    if (cand_far <= ex_near)
        return 1;

    if (cand->lo[1] >= existing->hi[1])
        return 0;
    if (existing->lo[1] >= cand->hi[1])
        return 1;
    if (cand->lo[0] >= existing->hi[0])
        return 0;
    if (existing->lo[0] >= cand->hi[0])
        return 1;
    if (cand->lo[2] >= existing->hi[2])
        return 0;
    return 1;
}

/* $1A7A8, tagged for tools/audit.py (FUN_0001a7a8).
 *
 * ONE PASS of a gapped exchange sort over the display list: walk a pair
 * of cursors `gap` apart and swap whenever the farther entry's object
 * draws before the nearer one's. $26FA4 through $26FBC call it three
 * times a frame with gaps of 1, 2 and 3, in THAT order, which is a
 * sequence that rises rather than falls and therefore does not finish
 * the job. It does not have to: $18E6C inserts in order, so the list
 * arrives nearly sorted and these three passes carry it the short
 * distance the objects moved.
 *
 * THE GAP IS A LONG READ AS A BYTE. $1A7AE is `move.b (0x17,SP),D0`,
 * which is the low byte of the first long argument past the sixteen
 * `movem.l` saved and the return address, and the three callers push
 * `pea (N).w`. Same shape as $18E6C's two arguments.
 *
 * TWO TERMINATOR TESTS, NOT ONE, and they are the loop's real bound:
 * $1A7C6 tests the near cursor and $1A7CC the far one, both before any
 * comparison. The list's $FF stops the pass wherever it sits.
 *
 * THE NEAR CURSOR'S BOUND CHECK IS DEAD FOR EVERY GAP THE GAME PASSES,
 * and it is here because the ROM has it. $1A7FA compares the near
 * cursor against base + $20 and $1A800 the far one; since the far
 * cursor is always `gap` ahead, it reaches the end first for any gap of
 * 1 or more, so only $1A800 ever fires. $1A7FA is what would stop a
 * call with a gap of 0, where the two cursors are the same byte.
 */
void sis_mob_sortpass(int32_t gap)
{
    uint8_t *at = &sis_dlist[0];
    uint8_t *ahead = &sis_dlist[(uint8_t)gap];
    const uint8_t *const end = &sis_dlist[SIS_DLIST_LEN];

    for (;;) {
        if (*at == 0xFF)
            break;
        if (*ahead == 0xFF)
            break;

        /* THE FAR ENTRY IS THE CANDIDATE. $1A7D8 pushes the far
         * record first and $1A7E2 the near one, and the last push is
         * the first argument, so the NEAR record is $1A80A's
         * `existing` and the far one its `cand`. Swapping these two
         * reverses the sort. */
        if (sis_mob_precedes(&sis_olist[*at], &sis_olist[*ahead]) != 0) {
            uint8_t t = *at;

            *at = *ahead;
            *ahead = t;
        }

        if (++at == end)
            break;
        if (++ahead == end)
            break;
    }
}

/* $18E6C, tagged for tools/audit.py (FUN_00018e6c).
 *
 * Take a free motion object, write the (type, index) pair into it,
 * and splice its index into the display list at the point the ordering
 * puts it.
 *
 * THE STAGED RECORD IS A WHOLE OBJECT, and its size is the proof.
 * $18E6C opens `link.w A6,#-$E`, which reserves FOURTEEN bytes, and
 * $18E90 passes the base of them to $1B12A. $18E88 and $18E8C fill in
 * only the first two, so the kind and index are what this routine
 * supplies and the other twelve are what $1B12A computes: the extents
 * it derives from the kind. A `uint8_t pair[2]` here is not a smaller
 * version of that, it is a buffer overrun - $1B12A wrote twelve bytes
 * past it and through this function's own return address, which the
 * effects oracle caught as an address error at the `rts`.
 *
 * SO THE $E IS SAID TWICE. The object list's stride gives 14 and this
 * frame gives 14, from different instructions, and struct sis_mob is
 * what both of them are describing.
 *
 * THE ROM'S TABLE AT $1F0E2 IS NOT CARRIED. $18EB8 indexes it by the
 * list entry after an `asl.l #2`, and every one of its 31 longs is
 * $4001DC + i * $E: the object list's own base and stride, which is to
 * say `&sis_olist[entry]`. Checked entry by entry, and entry 31 is
 * $400380, whose record ends exactly at the $1B2 bound. A table whose
 * contents are a base and a stride holds nothing the array does not, so
 * this computes the pointer rather than emitting the table.
 */
void sis_mob_add(int32_t type, int32_t index)
{
    struct sis_mob staged;
    uint8_t kind = (uint8_t)type;
    uint8_t which = (uint8_t)index;
    int16_t at;
    uint8_t i;

    /* THE OTHER TWELVE BYTES ARE LEFT ALONE, as the ROM leaves them:
     * $18E88 and $18E8C write the two and nothing clears the rest
     * before $1B12A fills it. Zeroing them here would be a write Atari
     * does not make, and the oracle compares every write. */
    staged.kind = kind;
    staged.index = which;
    sis_mob_box(&staged);

    /* WHERE IT BELONGS IN THE LIST. Three ways out, in the ROM's own
     * order: a terminator, the end of the list, or an entry the
     * comparison puts after this one. */
    for (at = 0;; at++) {
        if (sis_dlist[at] == 0xFF)
            break;
        if (at >= DLIST_SCAN_END)
            break;
        if (sis_mob_precedes(&sis_olist[sis_dlist[at]], &staged) != 0)
            break;
    }
    if (at >= DLIST_SCAN_END)
        return;

    /* A FREE ENTRY, or nothing to do. $18EE2 tests before it steps, so
     * the search covers 0 through 30 and gives up on the 31st. The ROM
     * reads one byte past the array on that last turn and then returns
     * whatever it finds; the read cannot change the answer, so it is
     * not reproduced. */
    for (i = 0; i < SIS_OLIST_COUNT && sis_olist[i].kind != 0; i++)
        ;
    if (i >= SIS_OLIST_COUNT)
        return;

    sis_olist[i].kind = kind;
    sis_olist[i].index = which;

    /* MAKE ROOM, FROM THE BACK. $18F06 skips the shift when the
     * insertion point is already the terminator, since there is nothing
     * above it to move. */
    if (sis_dlist[at] != 0xFF) {
        int16_t last;

        for (last = (int16_t)(at + 1); last < DLIST_SCAN_END; last++)
            if (sis_dlist[last] == 0xFF)
                break;
        for (last--; last >= at; last--)
            if (last < DLIST_COPY_END)
                sis_dlist[last + 1] = sis_dlist[last];
    }
    sis_dlist[at] = i;
}

/* $18F46, tagged for tools/audit.py (FUN_00018f46).
 *
 * THE LIST'S REMOVE, and the add's mirror in every structure it
 * touches: the same two longs read as bytes, the same walk over
 * sis_dlist bounded at 31, the same table at $1F0E2 that is
 * `&sis_olist[entry]`.
 *
 * WHAT IT FREES IS THE OBJECT, not the entry: $18F9C clears the kind
 * byte, which is what $18EEA's search for a free one tests. The list
 * entry is then closed over by shifting the rest down one, so the list
 * stays a run with a $FF after it.
 *
 * A PAIR THAT IS NOT THERE IS NOT AN ERROR. Both exits from the search
 * fall into the same two tests at $18F8A: off the end, or standing on
 * the terminator, and either returns having written nothing. Ten call
 * sites rely on that, including $15BD0's kill arm, which does not ask
 * whether the record was ever added.
 *
 * NO HOST GROUP, AS FOR $18E6C BESIDE IT. Linking this file into a host
 * test means stubbing the whole display chain it reaches, and what
 * would be left to check is a list walk the effects oracle watches
 * directly: its row plants the ROM's own call and compares every byte
 * of sis_dlist and sis_olist either run writes.
 */
void sis_mob_remove(int32_t type, int32_t index)
{
    uint8_t kind = (uint8_t)type;
    uint8_t which = (uint8_t)index;
    int16_t at;
    int16_t last;

    for (at = 0;; at++) {
        struct sis_mob *obj;

        /* THE ROM'S OWN ORDER, and the terminator comes first: $18F5A
         * reads the entry before $18F64 checks the bound. Both ways out
         * reach the same pair of tests and return. */
        if (sis_dlist[at] == 0xFF)
            return;
        if (at >= DLIST_SCAN_END)
            return;

        obj = &sis_olist[sis_dlist[at]];
        if (obj->kind == kind && obj->index == which) {
            obj->kind = 0;
            break;
        }
    }

    /* CLOSE THE GAP. $18FA4 walks forward to the terminator, steps back
     * one, and copies each entry down until the two meet. */
    for (last = (int16_t)(at + 1);; last++) {
        if (sis_dlist[last] == 0xFF)
            break;
        if (last >= DLIST_SCAN_END)
            break;
    }
    for (last--; at < last; at++)
        sis_dlist[at] = sis_dlist[at + 1];
    sis_dlist[at] = 0xFF;
}

/* THE FRAME-DRIVEN ARMS ALL READ THE SAME FOUR BYTES, which is why this
 * is a helper, and they do NOT all share a fallback, which is why the
 * -1 test stays in each arm. Kinds $04 and $0E fall back to (-4,-4) at
 * 8 by 8; kinds $0B, $0C and $0D fall back to (0,0) at 8 by 8 and also
 * override the height; kinds $03, $05, $06, $0A and the type $07 group
 * never test at all and follow the cursor unconditionally. Folding one
 * default in here would have given four arms a box they never take. */
static void sis_mob_frame(sis_ptr frame, int16_t *dx, int16_t *dy,
                          int16_t *ex, int16_t *ey)
{
    const struct sis_frame *f = SIS_AS_CONST(struct sis_frame, frame);

    /* THE SIGN EXTENSION IS THE POINT, so the widening casts are
     * written out, the way setup.c:108 writes the wind rose out.
     * $1B224 reads each byte with `move.b` and widens it with `ext.w`,
     * which is signed: a sprite hangs LEFT of and ABOVE its position
     * as often as not. clang-tidy's bugprone-signed-char-misuse asks
     * for an `unsigned char` cast first, which would read $FC as 252
     * rather than -4 and put every sprite down and to the right. */
    *dx = (int16_t)f->off_x;
    *dy = (int16_t)f->off_y;
    *ex = (int16_t)f->ext_x;
    *ey = (int16_t)f->ext_y;
}

/* ONE TABLE FETCH, as $1B170 through $1B178 spells it: sign-extend the
 * index byte, scale it by four, and read a long out of the kind's
 * pointer table. The sign extension is the ROM's (`ext.w` then `ext.l`)
 * and costs nothing here; it is written down because a negative index
 * would read BEFORE the table, which an unsigned index could not. */
static sis_ptr sis_mob_rec(uint32_t table, int8_t index)
{
    return at_u32(table + (uint32_t)((int32_t)index * 4));
}

/* $28CA6, tagged for tools/audit.py (FUN_00028ca6).
 *
 * THE RESET BOTH LISTS GET BETWEEN SCENES. Thirty-one object slots are
 * marked free and given a fresh box, thirty-one display-list bytes are
 * filled with the terminator, and the display is then driven twice
 * before a latch is asked for.
 *
 * NO ARGUMENTS AND NO ANSWER: every address in it is an immediate.
 *
 * THIRTY-ONE AND NOT THIRTY-TWO, which is the one count here worth
 * stating twice. $28CD0 loads $1F and $28CD4 branches while the counter
 * differs, so the body runs for 0 through 30. sis_olist has exactly 31
 * records, so the object walk ends on its last one; sis_dlist is 32
 * bytes, so its LAST BYTE IS NOT WRITTEN. That asymmetry is Atari's and
 * not a transcription slip: the two walks share one counter and the
 * list the terminator belongs to is one byte longer than the array
 * driving the loop.
 *
 * THE BOX IS FILLED AFTER THE SLOT IS FREED, in that order, and the
 * pointer handed over is the one from BEFORE the stride is added:
 * $28CBA saves it, $28CBE advances the register, and $28CC0 pushes the
 * saved copy. A port that passed the advanced pointer would box the
 * next slot and run one past the end on the last pass. */
void sis_mob_reset(void)
{
    int16_t i;

    for (i = 0; i != 31; i++) {
        /* $28CB8: kind zero IS free, as struct sis_mob's own note says. */
        sis_olist[i].kind = 0;
        sis_mob_box(&sis_olist[i]);
        sis_dlist[i] = 0xFFu;
    }

    /* $28CD6-$28CE8. TWICE, with a heartbeat bump before each: $26F3E
     * is the display driver and the counter at sis_heartbeat is what
     * $28788 watches to decide the machine is still running. Two passes
     * with the counter moving between them is what the ROM does, and
     * collapsing them to one call with two bumps would not be. */
    sis_heartbeat[0]++;
    sis_display_build();
    sis_heartbeat[0]++;
    sis_display_build();

    /* $28CEE-$28CF6. Ask for the staged display values to be latched on
     * the next frame, then hand off. */
    sis_frame_latch = 1;
    sis_frame_wait();
}

/* $1B12A, tagged for tools/audit.py (FUN_0001b12a).
 *
 * Work out a display-list entry's bounding box from the record behind
 * it, and write the box back into the entry.
 *
 * EVERY ARM PRODUCES A LOW CORNER AND AN EXTENT, and the tail at
 * $1B576 writes `lo` and then `lo + extent`. That shape is the whole
 * routine: the dispatch chooses six numbers and nothing else, which is
 * why the arms below set six locals rather than writing the record.
 *
 * THE TWO HALVES OF A BOX COME FROM DIFFERENT PLACES. The x and y lows
 * are a record position plus a sprite offset, and their extents are the
 * sprite's own width and height; the z low and extent are the KIND's,
 * chosen by the dispatch and never read from a frame. So a sprite moves
 * its box in two axes and the kind sets how tall it is.
 *
 * THIS IS WHAT NAMES THE AXES. Index 0 and 1 are the two world axes,
 * read from the position pair at +$0C and +$10, and index 2 is the
 * height from +$14 - the same triple $1BAB2's row witnesses as pos_x,
 * pos_y and ground. $1A80A's sort key sums all three, which is the
 * isometric depth, and its per-axis fallbacks test 1, then 0, then 2.
 *
 * ARM ORDER IS THE ROM'S, not tidied into a switch. $1B136 tests zero
 * first, then $01|$02, $04|$0E, $29, $2A, $2C, $07|$08|$09, $0F, and
 * only then falls into the drive-record group's own switch. GCC is free
 * to build whatever it likes from this; what the order preserves is
 * which test a kind meets first, and the drive group being LAST is why
 * an unhandled kind reaches a drive record at all.
 */
void sis_mob_box(struct sis_mob *e)
{
    const int8_t index = (int8_t)e->index;
    int16_t lo_x;
    int16_t lo_y;
    int16_t lo_z;
    int16_t ext_x = 0;
    int16_t ext_y = 0;
    int16_t ext_z = 0;

    if (e->kind == 0x00) {
        /* A FREE ENTRY IS PUSHED TO INFINITY. $1B13A loads $7FFF into
         * all three lows with a zero extent, so the box is a point at
         * the far corner and $1A80A sorts it behind everything. A zero
         * box at the origin would sort to the FRONT. */
        lo_x = 0x7FFF;
        lo_y = 0x7FFF;
        lo_z = 0x7FFF;
    } else if (e->kind == 0x01 || e->kind == 0x02) {
        /* The two player slots and the two marbles: no sprite, a fixed
         * six-cube, and the only arm that shrinks the low corner by
         * three on x and y while RAISING z by one.
         *
         * TWO RECORD TYPES, NOT ONE, even though both arms read the
         * same three fields at the same three offsets. Kind $01 indexes
         * the player slots on a $E2 stride and kind $02 the marbles on
         * $7C, so a single type here would be right about the fields
         * and wrong about the array - and nothing in this routine would
         * notice, because it never indexes past the record it is
         * handed. Writing both is what keeps the stride assertions in
         * mobrec.h attached to the kinds that use them. */
        if (e->kind == 0x01) {
            const struct sis_player_rec *r = SIS_AS_CONST(
                struct sis_player_rec,
                sis_mob_rec(SIS_EXTAB_T1_ADDR, index));

            lo_x = (int16_t)(r->pos_x.w.whole - 3);
            lo_y = (int16_t)(r->pos_y.w.whole - 3);
            lo_z = (int16_t)(r->ground.w.whole + 1);
        } else {
            const struct sis_marble_rec *r = SIS_AS_CONST(
                struct sis_marble_rec,
                sis_mob_rec(SIS_EXTAB_T2_ADDR, index));

            lo_x = (int16_t)(r->pos_x.w.whole - 3);
            lo_y = (int16_t)(r->pos_y.w.whole - 3);
            lo_z = (int16_t)(r->ground.w.whole + 1);
        }
        ext_x = 6;
        ext_y = 6;
        ext_z = 6;
    } else if (e->kind == 0x04 || e->kind == 0x0E) {
        /* The munchers and the acid pools. SAME SHAPE, DIFFERENT
         * CURSOR OFFSET AND DIFFERENT HEIGHT: $1B1E4 takes +$58 and
         * gives a box at the ground $10 tall, $1B208 takes +$3A and
         * gives one eight below the ground with no height at all.
         *
         * THE TWO RECORD TYPES ARE READ THROUGH THEIR OWN STRUCTS even
         * though only the position triple and the cursor are used,
         * because the cursor sits at a different offset in each and
         * that is exactly the fact a shared type would lose. */
        sis_ptr frame;

        if (e->kind == 0x04) {
            const struct sis_actor_rec *r = SIS_AS_CONST(
                struct sis_actor_rec,
                sis_mob_rec(SIS_EXTAB_T4_ADDR, index));

            frame = at_u32(r->anim);
            lo_x = r->pos_x.w.whole;
            lo_y = r->pos_y.w.whole;
            lo_z = r->ground.w.whole;
            ext_z = 0x10;
        } else {
            const struct sis_acid_rec *r = SIS_AS_CONST(
                struct sis_acid_rec,
                sis_mob_rec(SIS_EXTAB_T0E_ADDR, index));

            frame = at_u32(r->anim);
            lo_x = r->pos_x.w.whole;
            lo_y = r->pos_y.w.whole;
            lo_z = (int16_t)(r->ground.w.whole - 8);
        }

        if (frame == SIS_FRAME_NONE) {
            lo_x = (int16_t)(lo_x - 4);
            lo_y = (int16_t)(lo_y - 4);
            ext_x = 8;
            ext_y = 8;
        } else {
            int16_t dx;
            int16_t dy;

            sis_mob_frame(frame, &dx, &dy, &ext_x, &ext_y);
            lo_x = (int16_t)(lo_x + dx);
            lo_y = (int16_t)(lo_y + dy);
        }
    } else if (e->kind == 0x29) {
        /* The enemy records, and THE ONLY KIND WHOSE POSITION IS A TILE
         * PAIR. $1B272 reaches the array directly rather than through a
         * pointer table, and $1B27E scales two signed bytes by eight
         * and adds two, where every other arm adds a sprite offset to a
         * fixed-point position. The height is a plain word. */
        const struct sis_enemy_rec *enemies =
            SIS_AS_CONST(struct sis_enemy_rec, SIS_ENEMYREC_ADDR);
        const struct sis_enemy_rec *a = &enemies[index];

        lo_x = (int16_t)(a->tile_x * 8 + 2);
        lo_y = (int16_t)(a->tile_y * 8 + 2);
        lo_z = a->height;
        ext_x = 4;
        ext_y = 4;
        ext_z = 0x14;
    } else if (e->kind == 0x2A) {
        /* The two HUD records: three plain words, read at the base with
         * no displacement, and a box with NO EXTENT in any axis. */
        const struct sis_hud_rec *huds =
            SIS_AS_CONST(struct sis_hud_rec, SIS_HUDREC_ADDR);
        const struct sis_hud_rec *r = &huds[index];

        lo_x = r->x;
        lo_y = r->y;
        lo_z = (int16_t)(r->z - 8);
    } else if (e->kind == 0x2C) {
        /* A POINT AT THE ORIGIN, and not the same thing as kind 0 at
         * all: this box sorts to the FRONT of the display list where a
         * free entry sorts behind everything. */
        lo_x = 0;
        lo_y = 0;
        lo_z = 0;
    } else if (e->kind == 0x07 || e->kind == 0x08 || e->kind == 0x09) {
        /* Three kinds over one array, and the height comes from the
         * record rather than the kind: $1B33E tests +$1A against 2, so
         * one mode sits eight below the ground with no height and the
         * other sits at it six tall. The cursor is followed
         * unconditionally - this arm has no -1 test. */
        const struct sis_mini_rec *r = SIS_AS_CONST(
            struct sis_mini_rec,
            sis_mob_rec(SIS_EXTAB_MINI_ADDR, index));
        int16_t dx;
        int16_t dy;

        sis_mob_frame(at_u32(r->anim), &dx, &dy, &ext_x, &ext_y);
        lo_x = (int16_t)(r->pos_x.w.whole + dx);
        lo_y = (int16_t)(r->pos_y.w.whole + dy);
        if (r->mode == 2) {
            lo_z = (int16_t)(r->ground.w.whole - 8);
        } else {
            lo_z = r->ground.w.whole;
            ext_z = 6;
        }
    } else if (e->kind == 0x0F) {
        /* NO SPRITE AT ALL: both arms are fixed numbers, so this is the
         * one record type with a cursor offset nothing reads. Mode 2
         * collapses the box to a point at the record's position. */
        const struct sis_bird_rec *r = SIS_AS_CONST(
            struct sis_bird_rec,
            sis_mob_rec(SIS_EXTAB_T0F_ADDR, index));

        if (r->mode == 2) {
            lo_x = r->pos_x.w.whole;
            lo_y = r->pos_y.w.whole;
        } else {
            lo_x = (int16_t)(r->pos_x.w.whole - 4);
            lo_y = (int16_t)(r->pos_y.w.whole - 4);
            ext_x = 8;
            ext_y = 8;
            ext_z = 4;
        }
        lo_z = r->ground.w.whole;
    } else {
        /* THE DRIVE RECORDS, seven kinds over one twenty-five entry
         * array, each picking its own height from the same sprite.
         *
         * AND THE FALL-THROUGH FOR AN UNHANDLED KIND, which is not a
         * defensive branch but the shape of Atari's code: the table
         * read happens BEFORE the switch, so a kind outside the list
         * reaches a drive record, keeps a zero low corner, and takes
         * its extents from whatever the registers held. $1B57E's `move
         * .w D1w` is the index scaled by four, which is the leftover of
         * the table arithmetic, so ext_x at least is defined; D2 and D3
         * are the caller's.
         *
         * THAT LAST PART CANNOT BE WRITTEN IN C and is not pretended
         * otherwise: the two extents are zeroed above. No vector here
         * and no board probe can tell the difference, because reaching
         * it needs a kind nothing enqueues - which is an absence of
         * evidence, not a proof, and is why this says so rather than
         * claiming the arm is unreachable. */
        const struct sis_drive_rec *r = SIS_AS_CONST(
            struct sis_drive_rec,
            sis_mob_rec(SIS_DRIVETAB_ADDR, index));
        int16_t dx = 0;
        int16_t dy = 0;

        ext_x = (int16_t)(index * 4);
        lo_x = 0;
        lo_y = 0;
        lo_z = 0;

        switch (e->kind) {
        case 0x03:
            sis_mob_frame(at_u32(r->anim), &dx, &dy, &ext_x, &ext_y);
            lo_z = -0x10;
            ext_z = 0x10;
            break;
        case 0x05:
            sis_mob_frame(at_u32(r->anim), &dx, &dy, &ext_x, &ext_y);
            ext_z = 0x18;
            break;
        case 0x06:
            /* THE ODD ONE: it reads the frame's +$4 into the Y low and
             * its +$6 into the Y extent, where every other arm reads
             * +$4 into X. $1B4B2 and $1B4BE are the two `move.b`s and
             * the X pair is a literal 0 and $20. */
            {
                const struct sis_frame *f = SIS_AS_CONST(
                    struct sis_frame, at_u32(r->anim));

                /* Signed, for the reason sis_mob_frame spells out. */
                dy = (int16_t)f->off_x;
                ext_y = (int16_t)f->ext_x;
                ext_x = 0x20;
                ext_z = 0x28;
            }
            break;
        case 0x0A:
            sis_mob_frame(at_u32(r->anim), &dx, &dy, &ext_x, &ext_y);
            lo_z = -8;
            break;
        case 0x0B:
        case 0x0D:
        case 0x0C: {
            sis_ptr frame = at_u32(r->anim);

            if (frame == SIS_FRAME_NONE) {
                ext_x = 8;
                ext_y = 8;
                lo_z = -8;
            } else {
                sis_mob_frame(frame, &dx, &dy, &ext_x, &ext_y);
                if (e->kind == 0x0C) {
                    ext_z = 0x10;
                } else {
                    lo_z = -8;
                    ext_z = 0x18;
                }
            }
            break;
        }
        default:
            break;
        }

        lo_x = (int16_t)(lo_x + dx + r->pos_x.w.whole);
        lo_y = (int16_t)(lo_y + dy + r->pos_y.w.whole);
        lo_z = (int16_t)(lo_z + r->ground.w.whole);
    }

    e->lo[0] = lo_x;
    e->lo[1] = lo_y;
    e->lo[2] = lo_z;
    e->hi[0] = (int16_t)(lo_x + ext_x);
    e->hi[1] = (int16_t)(lo_y + ext_y);
    e->hi[2] = (int16_t)(lo_z + ext_z);
}

/* $1A8D2, tagged for tools/audit.py (FUN_0001a8d2).
 *
 * THE SPRITE EMITTER. One frame descriptor in, and a run of motion
 * object entries out, appended through the four cursors of sis_mobcur
 * and numbered from sis_mobseq. $26F3E calls it twenty-three times,
 * always through A4, which $26F46 loads with this entry once.
 *
 * FOUR PARALLEL STREAMS, ONE ENTRY EACH PER PART, and which cursor
 * takes what is the thing to get right: sis_mobcur[1] (at $4003FA)
 * takes the picture word ored with the caller's attribute,
 * sis_mobcur[2] ($4003FE) the encoded x, sis_mobcur[0] ($4003F6) the
 * encoded y ored with the flip bit, and sis_mobcur[3] ($400402) the
 * sequence number. All four advance by one word together.
 *
 * THE POSITION ENCODING IS SHIFT FIVE AND MASK $3FE0, applied to a sum
 * that has already been made: the caller's delta, plus the frame's
 * signed base, plus the part's signed offset. The mask is applied
 * AFTER the shift, so a sum outside nine bits wraps into the field
 * rather than clamping, and that is the ROM's arithmetic.
 *
 * TWO LIST FORMATS, CHOSEN BY THE FIRST BYTE. A count there is format
 * A: one x offset, one attribute byte and one y offset follow, then
 * that many picture words, so every part of the run shares a row and a
 * palette and differs only in x. A $FF there is format B: a byte is
 * skipped, a count and one x offset follow, and then each part carries
 * its OWN attribute byte and y offset before its word. B resets the
 * attribute byte each time round ($1A982 ands $8000 back down to the
 * flip bit alone) where A ors it in once.
 *
 * THE FLIP IS BIT 0 OF THE PART POINTER and it does two things at
 * once: it ors $8000 into every y word and it turns the x step from
 * +$100 to -$100, so a mirrored group is laid out right to left. The
 * bit is cleared out of the address before it is followed.
 *
 * A FRAME OF -1 EMITS NOTHING AND MOVES NOTHING. $1A906 tests it and
 * jumps to $1A9A8, the epilogue rather than the `rts`, so all four
 * cursors and the counter are stored back with the values just loaded.
 * This code keeps that shape because it is free, NOT because anything
 * checks it: the stored values are the loaded ones, so an early
 * `return` leaves memory byte for byte identical and no vector and no
 * state-comparing oracle can tell the two apart. The teeth run carries
 * that mutation in a known-equivalent list for exactly that reason. */
/* THE FIVE POINTERS ARE PINNED and this is why. There are exactly five
 * live addresses in the loop - the part cursor and the four streams -
 * which is exactly how many address registers the 68010 ABI leaves
 * free, and Atari's code holds them in A0 through A4. Left to itself
 * GCC spilled one to the stack and round-tripped three more through
 * A6 every iteration:
 *
 *   moveal %d5,%fp ; movew %a5@+,%d7 ; orw %sp@(74),%d7
 *   movew %d7,%fp@+ ; movel %fp,%d5          <- and again for d4, d3
 *   moveal %sp@(46),%fp ; addql #2,%sp@(46)  <- the fourth, in memory
 *
 * which measured 2201 cycles against the ROM's 1179, a ratio of 1.86x
 * for arithmetic that is instruction for instruction the same.
 *
 * THE DATA REGISTERS MATTER AS MUCH AS THE ADDRESS ONES. Pinning the
 * five pointers alone took it to 1.50x and no further: GCC then spent
 * d7 on a precomputed loop limit, which pushed the sequence counter
 * onto the stack and put a4 back to round-tripping through a5. Atari's
 * loop holds x, y, the attribute, the step, the count and the sequence
 * in six fixed data registers with d0 as the only scratch, and binding
 * the same six took it to 1.12x. The store-then-bump below took it to
 * 1.09x, which is where this stopped: 110 cycles over eight parts, in a
 * routine whose prologue is a third of its work.
 *
 * REWRITING THE C IS WHAT DID NOT HELP, at any point in that sequence.
 * The arithmetic was the ROM's from the first version. */
void sis_mob_emit(sis_ptr frame, int32_t dx, int32_t dy, int32_t attr)
{
    SIS_REG(uint16_t *, s_attr, "a1") = sis_mobcur[1];
    SIS_REG(uint16_t *, s_x, "a2") = sis_mobcur[2];
    SIS_REG(uint16_t *, s_y, "a3") = sis_mobcur[0];
    SIS_REG(uint16_t *, s_seq, "a4") = sis_mobcur[3];
    SIS_REG(uint16_t, seq, "d7") = sis_mobseq;

    if (frame != 0xFFFFFFFFu) {
        const struct sis_frame *const f =
            SIS_AS_CONST(struct sis_frame, frame);
        SIS_REG(int16_t, x, "d1") = (int16_t)((int16_t)dx + (int16_t)f->base_x);
        SIS_REG(int16_t, y, "d2") = (int16_t)((int16_t)dy + (int16_t)f->base_y);
        SIS_REG(uint16_t, a, "d3") = (uint16_t)attr;
        const uint32_t raw = f->parts;
        SIS_REG(uint16_t, hi, "d4") = (raw & 1u) != 0u ? 0x8000u : 0u;
        SIS_REG(int16_t, step, "d5") = (raw & 1u) != 0u ? (int16_t)-0x100
                                                        : 0x100;
        SIS_REG(const uint8_t *, p, "a0") = SIS_AT(raw & ~(uint32_t)1u);
        SIS_REG(uint8_t, left, "d6") = *p++;

        if (left != 0xFFu) {
            x = (int16_t)(x + (int16_t)(int8_t)*p++);
            x = (int16_t)((uint16_t)((uint16_t)x << 5) & 0x3FE0u);
            hi = (uint16_t)(hi | (uint16_t)((uint16_t)*p++ & 0xFFu));
            y = (int16_t)(y + (int16_t)(int8_t)*p++);
            y = (int16_t)((uint16_t)((uint16_t)y << 5) & 0x3FE0u);
            y = (int16_t)((uint16_t)y | hi);

            do {
                *s_attr++ = (uint16_t)(rd_be16(p) | a);
                p += 2;
                *s_x++ = (uint16_t)x;
                *s_y++ = (uint16_t)y;
                /* STORE THEN BUMP, in that order and as two statements.
                 * `*s_seq++ = seq++` is the same thing to C and costs
                 * an extra `movew %d7,%d4`, because GCC takes a copy of
                 * the old value before incrementing rather than storing
                 * from the register it already has. $1A964 is
                 * `move.w D7,(A4)+` then `addq.w #1,D7`. */
                *s_seq++ = seq;
                seq++;
                x = (int16_t)(x + step);
                left--;
            } while (left != 0u);
        } else {
            p++;
            left = *p++;
            x = (int16_t)(x + (int16_t)(int8_t)*p++);
            x = (int16_t)((uint16_t)((uint16_t)x << 5) & 0x3FE0u);

            do {
                uint16_t ey;

                *s_x++ = (uint16_t)x;
                /* THE RESET IS THE ROM'S `andi.w #$8000,D4`, which keeps
                 * the flip and drops the previous part's attribute byte
                 * before oring this one in. Format A ors once; this does
                 * it every time round. */
                hi = (uint16_t)((hi & 0x8000u)
                                | (uint16_t)((uint16_t)*p++ & 0xFFu));
                ey = (uint16_t)((uint16_t)((uint16_t)(y + (int16_t)(int8_t)*p++)
                                           << 5)
                                & 0x3FE0u);
                *s_y++ = (uint16_t)(ey | hi);
                *s_attr++ = (uint16_t)(rd_be16(p) | a);
                p += 2;
                *s_seq++ = seq;
                seq++;
                x = (int16_t)(x + step);
                left--;
            } while (left != 0u);
        }
    }

    sis_mobcur[1] = s_attr;
    sis_mobcur[2] = s_x;
    sis_mobcur[0] = s_y;
    sis_mobcur[3] = s_seq;
    sis_mobseq = seq;
}

/* $26E14, tagged for tools/audit.py (FUN_00026e14).
 *
 * Start a new motion-object page and carry the old list into it.
 *
 * The page word's bit 3 is the bank select the board reads out of
 * $860000, so flipping it is the whole of the page flip: the STAGED word
 * gets the flipped value and names the bank this fills, while the LIVE
 * word still names the bank the beam is reading, which is the one the
 * list is replayed FROM. Both reads are of sis_pageword_live, and the
 * routine reads it twice rather than reusing the flip.
 *
 * THE ROM GOES THROUGH sis_mobcur IN MEMORY, not through registers. Each
 * of the four fields is a load of the cursor, a store through it and a
 * store of the cursor plus two, every iteration, and that is kept here:
 * sis_mob_emit holds its cursors in registers across its loop because it
 * is the hot path, and this one runs once a flip.
 *
 * ONLY y IS TRANSFORMED. `(y + shift * 32) & $3FFF` carries the position
 * and `y & $C000` carries the two top bits back in unchanged, so a wrap
 * past $3FFF stays inside the position field instead of corrupting them.
 * The other three streams are copied word for word.
 *
 * THE TERMINATOR IS A SELF-REFERENCE. The loop stops after the entry
 * whose sequence word equals its own index, which is the same marker
 * $26E14 writes through sis_mobseq; the entry is copied FIRST and the
 * test comes after, so the terminator itself is carried over. 60 is the
 * cap, from `moveq #$3C`, and the ROM tests it against the already
 * incremented counter. */
void sis_mob_pageflip(int32_t shift)
{
    struct sis_mobbank *const banks =
        SIS_AS(struct sis_mobbank, SIS_MOBRAM_ADDR);
    const uint16_t live = sis_pageword_live;
    const uint16_t staged = (uint16_t)(live ^ 0x8u);
    struct sis_mobbank *const wr = &banks[(staged >> 3) & 1u];
    const struct sis_mobbank *const rd = &banks[(live >> 3) & 1u];
    /* The argument is a long and only its low word survives: the ROM
     * does `asl.l #5` then keeps D0's low half, and the low 16 bits of
     * a left shift depend only on the low 16 bits of the input, so this
     * narrows to the 68010's word shift without changing the result. */
    const uint16_t delta = (uint16_t)((uint16_t)shift << 5);
    uint16_t k = 0;

    sis_pageword = staged;

    sis_mobcur[3] = wr->seq;
    sis_mobcur[0] = wr->y;
    sis_mobcur[2] = wr->x;
    sis_mobcur[1] = wr->attr;

    do {
        const uint16_t y = rd->y[k];

        *sis_mobcur[0]++ = (uint16_t)((uint16_t)((uint16_t)(y + delta)
                                                 & 0x3FFFu)
                                      | (uint16_t)(y & 0xC000u));
        *sis_mobcur[1]++ = rd->attr[k];
        *sis_mobcur[2]++ = rd->x[k];
        *sis_mobcur[3]++ = rd->seq[k];

        if (rd->seq[k] == k) {
            break;
        }

        k++;
    } while (k < 60u);
}
