/* $259B4: bring every live slot to its starting state for a level.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Written from the ROM rather than from the port that used to be here:
 * the disassembly at $259B4, the record layout in records.h, and the
 * cells in the generated map. The copy in old-ports/setup.c had the
 * ORDER right and three of its seven call arities wrong, which is what
 * reading the pushes rather than the previous C is for.
 *
 * IT TAKES NO ARGUMENTS BECAUSE ATARI'S DOES NOT. Its second
 * instruction is `movea.l #0x400018,A2`: the slot array was a variable
 * the linker placed, not a base somebody handed it. Everything it works
 * from is the same kind of thing, and the map now declares each as the
 * variable it is, so this reads as C rather than as a transcription:
 *
 *   sis_slots    $400018  `movea.l #0x400018,A2` at $259B8
 *   sis_nslots   $400396  `cmp.w ($400396).l,D2w` at $25B30
 *   sis_lvlrec   $400474  `movea.l ($400474).l,A0` at $259E2, a POINTER
 *   sis_level    $400394  `cmp.w ($400394).l,D0w` at $25AE4 and $25B02
 *   sis_tile_x   $400696  `move.w D0w,($400696).l` at $25A40
 *   sis_tile_y   $400698  `move.w D0w,($400698).l` at $25A3A
 *
 * The loop is `for (s = 0; s != sis_nslots; s++)` and not `<`, because
 * $25B36 is a `bne.w`. The record step is `addi.l #0xe2,D4` at $25B26,
 * which is sizeof(struct sis_player_rec), so indexing the array says
 * the same thing without naming the stride.
 */
/* NOT -O2: it makes this WORSE, 1.35x to 1.44x against the ROM's 259
 * cycles, measured with check-cycles-planted from the frame-370 warmup.
 * 351 cycles at -Os, 373 at -O2, so the attribute five routines in the
 * old slots.c carried would cost 22 cycles here rather than save any.
 *
 * 1.35x IS LEFT WHERE IT IS, and the reason is the call pattern rather
 * than indifference. $259B4 runs at LEVEL START - three times in 3471
 * frames of attract - so 92 cycles is 13 microseconds once a level. The
 * gap is the position split: the ROM reads `start[s]` as one word and
 * shifts the halves apart, while this reads the two bytes records.h
 * declares, which is the shape the data has and costs an extra load.
 * Trading that back for a shift would put the transcription's spelling
 * in for a saving nothing can measure.
 */
#include <stdint.h>

#include "setup.h"
#include "display_alpha.h"
#include "display_tiles.h"
#include "romcall.h"
#include "sndcue.h"
#include "upload.h"   /* sis_paint_rows, $16F6C */
#include "region.h"

/* level.h for the header this reads the start positions out of: the
 * map declares sis_lvlrec as a pointer to it, which needs only the tag,
 * and $259E2 DEREFERENCES it, which needs the definition. */
#include "heightfield.h"
#include "level.h"
#include "marble.h" /* sis_marble_despawn, for the impact's dead arm */
#include "membus.h"  /* rd_be16, for the level header's big-endian fields */
#include "orient.h"
#include "palette.h"
#include "players.h"
#include "proximity.h" /* sis_prox, the scan the fallback walk asks per point */
#include "recmap.h"   /* the typed cells: sis_slots, sis_nslots, sis_lvlrec */
#include "romcall.h"
#include "romdata.h" /* sis_respawntab and sis_respawn_pt, which sis_rfind walks */
#include "screenpos.h"
#include "sight.h"
#include "slapstic.h"  /* sis_bank_read and sis_bank_write */

/* $259E2 reads the level header's +$14 entry for this slot as ONE
 * WORD and splits it: `asr.w #0x8` then `andi.w #0xff` takes the high
 * byte for x, and a second read with `andi.w #0xff` alone takes the
 * low byte for y. records.h declares that pair as `start[2][2]`, so
 * the two array elements ARE the two halves and the shift goes away.
 *
 * The position is then `asl.l #0x13` on the sign-extended byte plus
 * $40000, which is the byte's pixel coordinate in the high word of a
 * 16.16 fixed point and a half tile in the low word. Written as the
 * shift the ROM does rather than a multiply by $80000: they are the
 * same number, and the shift is what the instruction says. */
static uint32_t start_coord(uint8_t tile)
{
    return (uint32_t)((int32_t)tile << 19) + 0x40000u;
}

/* $25B40, tagged for tools/audit.py (FUN_00025b40).
 *
 * Seed the wind rose and reset its phase: three groups of eight words
 * from +$74, the first two filled from eight-byte ROM tables and the
 * third zeroed, with the counter at +$CA cleared first.
 *
 * THE TABLES ARE ARRAYS, NOT ADDRESSES. $25B52 and $25B66 load $1D3F4
 * and $1D3FC with `movea.l #`, once per iteration, which is a compiler
 * addressing its own static data: the bytes are at those addresses
 * because an initializer put them there. They arrive here as
 * sis_windrose_x and sis_windrose_y, emitted by tools/romdata.py and
 * re-encoded against the image, so neither the addresses nor a literal
 * copy of the values appears in this file. They are not arguments
 * either, however naturally they would read as a pair of them: the
 * ROM's arity here is one.
 *
 * A WORD SHIFT ON A SIGN-EXTENDED BYTE. $25B5C sign extends the table
 * byte to a word and $25B60 shifts it left eleven with `asl.w`, so the
 * arithmetic is 16-bit and anything leaving the word is gone. The
 * tables hold $FE and $FC, which is what makes the entries negative,
 * and doing this in 32 bits would keep bits the 68010 drops. */
void sis_rose_seed(struct sis_player_rec *rec)
{
    uint8_t i;

    rec->rose_phase = 0;

    for (i = 0; i != 8u; i++) {
        /* THE SIGN EXTENSION IS THE POINT, so the widening cast is
         * written out. clang-tidy's bugprone-signed-char-misuse asks
         * for an `unsigned char` cast first, which would read $FE as
         * 254 instead of -2 and leave every entry positive: the check
         * is right about the usual bug and wrong about `ext.w`. */
        int16_t a = (int16_t)sis_windrose_x[i];
        int16_t b = (int16_t)sis_windrose_y[i];

        rec->rose[0][i] = (int16_t)(uint16_t)((uint16_t)a << 11);
        rec->rose[1][i] = (int16_t)(uint16_t)((uint16_t)b << 11);
        rec->rose[2][i] = 0;
    }
}

/* $2637A: the nearest free spawn point of the record's group
 * (FUN_0002637a).
 *
 * THE FIRST OF THE TWO SEARCHES. It walks sis_respawntab forwards from
 * the base, keeps the nearest point whose attr equals the record's spawn
 * group and that no record is standing on, and writes the three answer
 * cells only when it improves on what it has. $262B2 clears the sentinel
 * before calling and reads it back after, so leaving the cells alone is
 * how this reports failure.
 *
 * $300 IS A RANGE LIMIT, NOT AN INITIAL VALUE. $263AA seeds the
 * best-so-far with it and $2645C keeps only a strictly smaller distance,
 * so a point farther than $300 in the metric is never taken however
 * empty the list is. On level 0 a marble asking for group 4 from tile
 * (0,0) probes all eight of that group's points and accepts none of
 * them: the whole group is out of range. THAT IS WHY $262B2 HAS A
 * FALLBACK AT ALL, and a port that treated $300 as a mere starting
 * sentinel would answer where the ROM declines to.
 *
 * THE SCAN IS ASKED BEFORE THE DISTANCE IS COMPARED. $2644E calls
 * $17CB8, $26454 tests its answer and $2645A skips the point, and only
 * then does $2645C compare the distance. So every attr match costs a
 * full three-array sweep even when it is farther than the best already
 * found, and each one that is near something leaves sis_prox_idx behind.
 * Testing the cheap comparison first would be faster and would both
 * change that cell and cut the routine's cost.
 *
 * THE DISTANCE IS IN TILES AND THE SCAN IS ASKED IN PIXELS. $263D2
 * subtracts the point's tile index from last_tile_x, while $2642C turns
 * the same index into a pixel with `asl.l #3` and `addq.w #4`. Both are
 * the same point; only the units differ, and the metric's $300 therefore
 * bounds a distance in tiles.
 *
 * THE GROUP IS NOT DECREMENTED HERE. $2639A sign-extends respawn_group
 * and $263BC compares it against the zero-extended attr as it stands.
 * $262B2's own walk subtracts one first, which is the off-by-one
 * recorded there; a port that shared one group value between the two
 * searches would break whichever it did not match. A negative group
 * matches no attr, since the compare is against a byte widened to a
 * word.
 */
void sis_rnear(const struct sis_player_rec *rec)
{
    const struct sis_respawn_pt *pt = sis_respawntab[sis_level];
    int16_t group = (int16_t)rec->respawn_group;
    uint32_t best = 0x300u;

    for (; pt->tile_x != 0xFFu; ++pt) {
        int16_t dx;
        int16_t dy;
        int16_t x;
        int16_t y;
        uint32_t d;

        if ((int16_t)pt->attr != group) {
            continue;
        }

        dx = (int16_t)(rec->last_tile_x - (int16_t)pt->tile_x);
        dy = (int16_t)(rec->last_tile_y - (int16_t)pt->tile_y);
        d = sis_prox_metric((uint16_t)(dx < 0 ? -dx : dx),
                            (uint16_t)(dy < 0 ? -dy : dy));

        x = (int16_t)(pt->tile_x * 8 + 4);
        y = (int16_t)(pt->tile_y * 8 + 4);

        if (sis_prox(rec, x, y, 0x180) != 0) {
            continue;
        }
        if (d >= best) {
            continue;
        }

        best = d;
        sis_respawn_x = (uint32_t)(int32_t)x;
        sis_respawn_y = (uint32_t)(int32_t)y;
        sis_respawn_attr = pt->attr;
    }
}

/* $262B2: find a spawn point for one slot (FUN_000262b2).
 *
 * TWO SEARCHES, AND THIS IS THE SECOND. It clears the three answer cells,
 * puts $FF in sis_respawn_attr as the sentinel, and hands the record to
 * $2637A, which walks sis_respawntab FORWARDS for the nearest point of
 * the record's own group. If that found one the sentinel is gone and
 * this returns at once; the walk below is the fallback.
 *
 * THE FALLBACK WALKS BACKWARDS, AND IT STARTS ON THE TERMINATOR. $262FC
 * runs A3 forward to the $FF entry, and the loop at $26312 tests against
 * the entry BEFORE the base, so the first body it runs is the
 * terminator's own: x becomes $FF * 8 + 4 and $17CB8 is asked about a
 * point 2044 across. That probe is Atari's and it is kept, because the
 * scan is a call with its own effects and dropping it would be one call
 * short on a routine the cycle gate measures.
 *
 * THE GROUP IS OFF BY ONE BETWEEN THE TWO SEARCHES. $2638A matches
 * respawn_group as it stands; $26306 here subtracts one unless it is
 * zero, so the fallback looks for the group below the one $2637A wanted.
 * Both sign-extend the byte.
 *
 * $26318 AND $26322 ZERO-EXTEND, which is the other direction and the
 * instruction says so: `moveq #0,D0` then `move.b`, with no ext. So a
 * tile index of $FF is 255 here and the terminator's x is 2044, not -4.
 * The attr at +$2 is zero-extended the same way before the compare,
 * which is why that compare is against a word and not a byte.
 *
 * THE ANSWER CELLS ARE WRITTEN IN THE ROM'S ORDER, y before x at the top
 * ($262C2 then $262C8) and x before y at the match ($2635A then $26364).
 * Nothing reads them in between, so the order is not observable through
 * the cells; it is observable in the write log the effects oracle keeps,
 * which is the only reason to spell it the ROM's way. */
void sis_rfind(const struct sis_player_rec *rec)
{
    const struct sis_respawn_pt *pt;
    const struct sis_respawn_pt *before;
    int16_t group;

    sis_respawn_y = 0;
    sis_respawn_x = 0;
    sis_respawn_attr = 0xFFu;

    sis_rnear(rec);
    if (sis_respawn_attr != 0xFFu) {
        return;
    }

    pt = sis_respawntab[sis_level];
    before = pt - 1;
    while (pt->tile_x != 0xFFu) {
        ++pt;
    }

    /* THE CAST IS EXPLICIT TO SAY THE SIGN IS WANTED. clang-tidy's
     * bugprone-signed-char-misuse asks for an `unsigned char` cast first,
     * and that is the one edit group P8 exists to reject: $2630A is
     * `ext.w`, so $FF here is -1 and not 255. sis_rose_seed and
     * sis_publish_enemy carry the same cast for the same reason. */
    group = (int16_t)rec->respawn_group;
    if (group != 0) {
        --group;
    }

    for (; pt != before; --pt) {
        int16_t x = (int16_t)(pt->tile_x * 8 + 4);
        int16_t y = (int16_t)(pt->tile_y * 8 + 4);

        if (sis_prox(rec, x, y, 0x180) == 0
            && (int16_t)pt->attr == group) {
            sis_respawn_x = (uint32_t)(int32_t)x;
            sis_respawn_y = (uint32_t)(int32_t)y;
            sis_respawn_attr = pt->attr;
            return;
        }
    }
}

/* $2591A, tagged for tools/audit.py (FUN_0002591a).
 *
 * Put one slot back on the board at its respawn point. $25BAE's sub-op 4
 * arm calls it, once per placement, and it is branchless: forty-two
 * instructions straight through, so every call writes all of it.
 *
 * SEVEN CALLS AND THE ORDER IS THE ROUTINE. Four of them are ours now and
 * two are still the ROM's, but what makes this more than a list of stores
 * is that three of the writes feed a later call:
 *
 *   sis_rom_262b2   the search, answering through the three map cells
 *   pos_x, pos_y    read back from two of them
 *   tile cache      invalidated so the query below cannot reuse it
 *   sis_query_point publishes the new position
 *   sis_ground      answers from what that published
 *   ...the clears...
 *   sis_rose_seed   the surface frame, from scratch
 *   sis_screen_track the scroll, from the new position
 *   sis_region_entered  the region event, last
 *
 * Moving the tile invalidation after the query, or the position stores
 * after either, changes what sis_ground answers. The clears in the middle
 * are independent of all of it and sit where the ROM puts them.
 *
 * A LONG LOAD AND ONE LONG STORE, not a word pair. $25928 is `move.l`,
 * $2592E/$25930 shift left sixteen with `asl.l`, and $25932 stores the
 * whole long: writing this as `pos_x.w.whole = ...` with a separate
 * `frac = 0` would be two stores where the ROM makes one, and would say
 * the cell is a word when the instruction says it is a long.
 *
 * $FFFF IN BOTH TILE CELLS, y first. `moveq #-1,D0` then two `move.w`,
 * which is a sentinel and not a coordinate: sis_quantize overwrites both
 * from the published point, so this only has to be a value that cannot
 * be mistaken for a real tile.
 *
 * TRAIL[1] AND TRAIL[2], LEAVING TRAIL[0]. The two longs at +$22 and +$26
 * are the older two of the three screen positions players.h declares, so
 * clearing them drops the history without disturbing where the record
 * currently is. $25AA4 and $25AA8 do the same pair in the level-wide
 * sibling below, which is what established the reading. */
void sis_rsetup(struct sis_player_rec *rec)
{
    sis_rfind(rec);

    rec->pos_x.all = sis_respawn_x << 16;
    rec->pos_y.all = sis_respawn_y << 16;

    sis_tile_y = 0xFFFFu;
    sis_tile_x = 0xFFFFu;

    sis_query_point(rec);
    rec->ground.all = sis_ground(0);

    rec->region = sis_respawn_attr;

    rec->unk_08.all = 0;
    rec->vel_y.all = 0;
    rec->vel_x.all = 0;

    rec->drag = 0;
    rec->support_state = 0;
    rec->cls = 0;

    rec->trail[2].all = 0;
    rec->trail[1].all = 0;

    sis_rose_seed(rec);
    sis_screen_track(rec, 0);
    sis_region_entered(rec);
}

/* $25BAE, tagged for tools/audit.py (FUN_00025bae).
 *
 * The spawn planter: clear the velocities, then run ONE of three arms
 * chosen by a sub-op. Fourteen call sites, so it is the common way a
 * slot is put into a state, and sis_rsetup above is what its sub-op 4
 * arm runs.
 *
 * THE SUB-OP IS A LONG ON THE STACK AND A BYTE IN THE ROUTINE. $25BB4 is
 * `move.b (0xf,SP),D0b`, the LOW byte of the second long argument, so
 * the parameter is int32_t here and only its bottom eight bits decide
 * anything. Passing 0x102 must take the sub-op 2 arm, which is what G7
 * in tests/test_setup.c holds this to.
 *
 * NO ARM IS THE DEFAULT. A sub-op that is none of 2, 9 and 4 still
 * clears the velocities and may still set status, then returns: $25C30's
 * `bne.b` falls to the epilogue. That is why the two clears sit above
 * the dispatch rather than inside each arm.
 *
 * $25BD4 AND $25BD8 ARE DEAD AND ARE NOT PORTED. They read +$20 into
 * D0w and `andi.w #-0x1` it, which is an AND against $FFFF: it cannot
 * change the value, nothing branches on the flags it sets, and the `pea`
 * two instructions later clobbers them. The read also destroys the
 * sub-op in D0, which is safe only because the arm is already chosen.
 * They write nothing, so the effects oracle cannot see their absence;
 * what would see it is an A/B row comparing READS, and there is none. */
void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    uint8_t op = (uint8_t)subop;

    rec->vel_y.all = 0;
    rec->vel_x.all = 0;

    if (rec->mode == 6) {
        rec->status = 3;
    }

    if (op == 2) {
        sis_sound_request(0x38);
        rec->anim_tick = 0;
        rec->anim_rate = 2;
        rec->script_5A = 0x20FDEu;
        rec->drag = 2;
        rec->mode = 2;
    } else if (op == 9) {
        rec->anim_tick = 0;
        rec->anim_rate = 4;
        rec->script_5A = 0x21062u;
        rec->mode = 9;
    } else if (op == 4) {
        sis_rsetup(rec);

        /* THE SOUND IS CHOSEN BEFORE THE STACK IS CLEANED, and the
         * order matters only to a reader: $25C3A compares +$57 against
         * $65 and $25C40 pops sis_rsetup's argument between the compare
         * and the branch, so the condition is read off the record as it
         * stands AFTER that call. countdown is not one of the fields
         * sis_rsetup writes, but a port that hoisted this compare above
         * the call would still be wrong the day one is added.
         *
         * THE CALLER IS WHAT MAKES IT $3C. $253EC's mode 4 and mode $B
         * arms both store $65 into countdown and then call this with
         * sub-op 4, so the lost-marble path arrives with the compare
         * already true; $3D is for a caller that did not stage it. */
        if (rec->countdown == 0x65) {
            sis_sound_request(0x3C);
        } else {
            sis_sound_request(0x3D);
        }

        rec->script_5A = 0;
        rec->mode = 4;
        rec->losses = (uint16_t)(rec->losses + 1u);
    }
}

/* $259B4, tagged for tools/audit.py (FUN_000259b4). The tag goes on the
 * function and not in the file header: audit attributes one to the next
 * declaration below it, so a header tag would claim whatever came
 * after. */
void sis_setup(void)
{
    uint16_t s;

    for (s = 0; s != sis_nslots; s++) {
        struct sis_player_rec *rec = &sis_slots[s];

        /* $259C4: anything but 3 is cleared to 0, and 0 is skipped. So
         * 3 means "joining this level" and survives as itself. */
        if (rec->status != 3)
            rec->status = 0;
        if (rec->status == 0)
            continue;

        /* $259DA, $259DE: two separate byte stores of $FF, in that
         * order, before anything else touches the record. */
        rec->pulse_fast = 0xFF;
        rec->pulse_slow = 0xFF;

        /* $259F2 reads the slot's word once per axis and masks it
         * down: $259F6 shifts eight for X, $25A10 masks for Y. */
        uint16_t sp = rd_be16(sis_lvlrec->start[s]);

        rec->pos_x.all = start_coord((uint8_t)(sp >> 8));
        rec->pos_y.all = start_coord((uint8_t)sp);

        /* $25A3A, $25A40: invalidate the cached tile, so the move
         * above is seen as a move. NOW DEMONSTRABLE rather than
         * asserted: sis_query_point compares these two across its call to
         * $1BB50, and $FFFF is tile -1 in both axes, which no start
         * position is near, so the comparison differs and the window
         * is rebuilt. See the note in heightfield.c, which records why
         * that is a fact about the level data and not an impossible
         * tile: a point in the eight pixels left of and above the
         * origin quantizes to $FFFF and would match.
         *
         * THE PLANTED ROW DOES NOT REACH THIS BODY, and the gate's own
         * numbers prove it: cycles_planted costs $1BAB2 at 523 and
         * $259B4 at 379, so whatever it measured never called
         * sis_query_point, which is the first thing the body does to a
         * live slot. A row for this routine is therefore timing the
         * prologue and the loop test.
         *
         * SO ITS 1.35x-TO-1.46x IS NOT A COST FOR THIS ROUTINE'S WORK,
         * and the 28 cycles the call below added to it are prologue:
         * reaching an external symbol instead of an absolute literal
         * costs one `lea` and pulls A3 into the saved set. That is why
         * the number moved at all for a body that never ran.
         *
         * NOT CHASED, BUT NOT TRUSTED EITHER. Checking sis_nslots and
         * slot 0's status on the STOCK machine at frame 370 says the
         * body runs there; it says nothing about the base snapshot the
         * planted gate restores, with its armed state gates, and
         * reading one for the other is how this note first claimed the
         * opposite. What covers this routine is check-effects, whose
         * probe does reach the body - the teeth test on the tenths
         * at $400084.
         */
        sis_tile_y = 0xFFFF;
        sis_tile_x = 0xFFFF;

        sis_query_point(rec);
        rec->ground.all = sis_ground(0);

        rec->score_acc = 0;
        rec->region = 0;
        rec->unk_08.all = 0;
        rec->vel_y.all = 0;
        rec->vel_x.all = 0;
        rec->countdown = 0;
        rec->drag = 0;
        rec->mode = 0;
        rec->status = 1;
        rec->script_5A = 0;
        rec->support_state = 0;
        rec->cls = 0;
        rec->unk_CB = 0;
        rec->flag_d8 = 0;
        rec->effect_on = 0;
        rec->unk_D1 = 0;
        /* $25AA4 and $25AA8 clear the two OLDER trail entries and leave
         * trail[0] standing, in that order. Spelled as the array now
         * that $1B9CC has shown it is one. */
        rec->trail[2].all = 0;
        rec->trail[1].all = 0;

        sis_rose_seed(rec);
        sis_screen_track(rec, 0);
        sis_orient(rec);
        sis_gate(rec);
        sis_mob_add(1, rec->index);

        /* THE WHOLE CLOCK IS SEEDED HERE, which is plainer now that the
         * three stores are one record's fields: $25AE4 clears the
         * seconds, $25AF4 reloads the tenths prescaler with the 9 that
         * countdown.h says it reloads, and $25AFA leaves the sixths at
         * the STOP value, so the clock is set up and not running.
         *
         * $25AE4 compares 2 against the level with a SIGNED `ble`, so
         * the clear happens below level 2 and the first two levels
         * carry no bonus units into play. */
        if ((int16_t)sis_level < 2)
            rec->timer.secs = 0;

        rec->timer.tenths = 9;    /* $25AF4 */
        rec->timer.sixths = -1;   /* $25AFA stores $FF: stopped */

        /* $25B02: level 3 only, and the two classes go by which player
         * this is. $25B0A tests the index, so slot 0 takes $17. */
        if (sis_level == 3) {
            rec->cls = rec->index == 0 ? 0x17 : 0x18;
            rec->unk_59 = 0xFF;
        }
    }
}

/* $25C74, tagged for tools/audit.py (FUN_00025c74).
 *
 * THE IMPACT. $121B8 calls it where the inventory's note says the
 * marble "lands", and $2AB64 from the attract worker with an amount of
 * zero; what it does is add that amount to the countdown, work out
 * where the pair at +$56 and +$57 now stands, and start one of two
 * animations.
 *
 * THE RECORD IS A PLAYER SLOT AND THE ROUTINE ASKS. $25C8C and $25C96
 * compare the pointer against $400018 and $4000FA, which are
 * sis_slots[0] and sis_slots[1] on their $E2 stride, so the test is
 * "one of the two slots" rather than "a slot at all". BOTH CALL SITES
 * PASS A SLOT, so the other arm is dead in the game and reachable from
 * a host only: $121B8 holds a slot in A2 throughout, which the probes
 * for $1881C and $1924E show as arg $400018, and $29CCE's A2 is the
 * slot it has just set the mode of. The arm is ported because it is
 * there, and group N stages it.
 *
 * THE SAVED MODE IS READ BEFORE IT IS OVERWRITTEN. $25C86 takes +$1A
 * into D3 at the top, and the slot arm then stores 1 there, so every
 * later test of D3 is of the mode the record arrived with. A port that
 * read the field again would see 1 on every call and lose both arms
 * that ask about 5.
 *
 * THE CLAMP IS ONE-SIDED. $25CCC compares 127 against the sum and takes
 * 127 if the sum is larger; nothing checks the other end, so a negative
 * amount drives the countdown down without a floor. The sum is computed
 * on words from a sign-extended byte, and only the low byte is stored.
 *
 * THE MIDPOINT, WHICH IS WHAT DECIDES THE ARM. $25CDE through $25CFA
 * compute drag + (countdown - drag) / 2 on longs, with an arithmetic
 * shift rather than a divide, so it rounds toward minus infinity. The
 * test at $25CFE is `cmp.l` with `bge`, so a midpoint of exactly 31
 * takes the quiet arm and 32 is the first loud one.
 *
 * THE LOUD ARM, and what the mode gates inside it: a mode of 1 or 5 on
 * the way in adds $15884's cue pair and sets the drag to 1, where any
 * other mode goes straight to the animation. Either way the script at
 * $20FD2 is planted with the rate pair, and then the DISPLAY ROW decides
 * which sub-op the planter gets: $25D34 reads the low word of trail[0]
 * and $25D3A and $25D3E bracket it against -$10 and $F0 with signed
 * branches, which is the 240-row screen with a margin at each end. A
 * marble still on it gets sub-op 2; one past either edge has its
 * countdown forced to 100 and gets sub-op 4. $12824 asks the same
 * question of the same word against -$10 and $100, and is what
 * players.h cites for the row being the low half of the long.
 *
 * THE QUIET ARM IS NOT THE SAME SHAPE. It returns outright for a mode
 * of 1, and otherwise plants $20FAA with the same rate pair and asks
 * for cue $39. It does not touch the drag, and it does not reach the
 * planter at all.
 *
 * THE OTHER RECORD'S ARM is the one the game never takes: the mode goes
 * to $24, the amount is added to the DRAG as a byte rather than to the
 * countdown, and a drag past $50 or an amount past 31 kills the record
 * through $15BD0, sets its status to 2 and asks the planter for sub-op
 * 2. */
void sis_impact(struct sis_player_rec *rec, int32_t amount)
{
    int16_t amt = (int16_t)amount;
    uint8_t was = rec->mode;
    int is_slot = rec == &sis_slots[0] || rec == &sis_slots[1];
    int16_t sum;

    if (is_slot) {
        if (rec->mode == 6)
            rec->status = 3;
        rec->mode = 1;
    } else {
        rec->mode = 0x24;
    }

    sum = (int16_t)((int16_t)(int8_t)rec->countdown + amt);
    if (sum > 0x7F)
        sum = 0x7F;
    rec->countdown = (uint8_t)sum;

    if (!is_slot) {
        rec->drag = (uint8_t)(rec->drag + (uint8_t)amt);
        /* BOTH TESTS ARE SIGNED. $25DC6 is `bgt` after a `cmpi.b`, so a
         * drag of $90 is -112 and does not fire, and $25DCE is `bge`
         * after a `cmp.w`, which is the amount's whole word. */
        if ((int8_t)rec->drag > 0x50 || amt > 0x1F) {
            sis_marble_despawn((struct sis_marble_rec *)(void *)rec, 1, 0);
            rec->status = 2;
            sis_rspawn(rec, 2);
        }
        return;
    }

    if ((int32_t)(int8_t)rec->drag
            + (((int32_t)(int8_t)rec->countdown
                - (int32_t)(int8_t)rec->drag) >> 1) > 0x1F) {
        int16_t row = rec->trail[0].w.row;

        if (was == 1 || was == 5) {
            sis_15884();
            rec->anim_tick = 0;
            rec->drag = 1;
        }
        rec->anim_rate = 2;
        rec->script_5A = 0x20FD2u;
        if (row > -0x10 && row < 0xF0) {
            sis_rspawn(rec, 2);
        } else {
            rec->countdown = 0x64;
            sis_rspawn(rec, 4);
        }
    } else if (was != 1) {
        rec->anim_tick = 0;
        rec->anim_rate = 2;
        rec->script_5A = 0x20FAAu;
        sis_sound_request(0x39);
    }
}

/* $10456, tagged for tools/audit.py (FUN_00010456).
 *
 * THE START OF A GAME, as $259B4 is the start of a level: it brings
 * both player slots to a playable state and clears the nine cells the
 * rest of the game reads as "a game is beginning".
 *
 * WHICH SLOTS ARE LIVE COMES FROM sis_nslots. $10472 compares the loop
 * counter against it as a WORD after sign-extending the byte, and a
 * slot below the count gets status 3 and mode 6 while the rest get
 * status 0. With two slots and a count of 1 or 2 that is one branch
 * each way, which is what the game asks for; the comparison is signed,
 * so a negative count would make every slot dead.
 *
 * THE HUD STYLE IS SET PER SLOT, not per HUD record: $104AA writes $FF
 * at $40098C plus $0A plus twelve times the counter, which is the
 * `style` byte of each of the two HUD records. The stride is built with
 * three adds from a shift rather than a multiply, and the port indexes
 * the typed array instead.
 *
 * THE NINE CELLS AFTER THE LOOP are bytes but for sis_ram_010, which
 * $104CC clears as a LONG. sis_ram_654 holds three of them two apart,
 * which is why they are written through one cell at 0, 2 and 4. */
void sis_game_start(void)
{
    struct sis_player_rec *rec = &sis_slots[0];
    struct sis_hud_rec *hud = SIS_AS(struct sis_hud_rec, SIS_HUDREC_ADDR);
    int8_t i;

    for (i = 0; i != (int8_t)SIS_SLOTS_COUNT; i++, rec++) {
        rec->score = 0;
        rec->losses = 0;
        rec->index = (uint8_t)i;

        if ((int16_t)i < (int16_t)sis_nslots) {
            rec->status = 3;
            rec->mode = 6;
        } else {
            rec->status = 0;
        }

        hud[i].style = 0xFF;
    }

    sis_ram_3a4[0] = 0xFF;
    sis_ram_3ba[0] = 0;
    sis_ram_3e0[0] = 0;
    sis_ram_010 = 0;
    sis_ram_3e8[0] = 1;
    sis_ram_398[0] = (uint8_t)(sis_ram_3dc[0] & 0x30u);
    sis_ram_654[0] = 0;
    sis_ram_654[2] = 0;
    sis_ram_654[4] = 0;
}

/* $1A236, tagged for tools/audit.py (FUN_0001A236).
 *
 * THE ROUND RESET: it puts the level back to the first, points
 * sis_lvlrec at that level's header and takes the screen down, then
 * hands off to the two routines that build the new one.
 *
 * THE TABLE INDEX IS ALWAYS ZERO AND THE ROM COMPUTES IT ANYWAY.
 * $1A24C re-reads sis_level, which $1A238 cleared six bytes earlier,
 * sign-extends the word, scales it by four and adds $2BE00. The read
 * is kept here rather than folded to a constant, because folding it
 * would be transcribing the ROM's RESULT instead of the ROM: a
 * reader comparing this against the disassembly should find the same
 * instructions. GCC folds it anyway, which is its business.
 *
 * THE EXTENSION IS SIGNED, from the ext.l at $1A252, and that is
 * unreachable: a level above $7FFF would index below the directory,
 * and the only value the cell can hold here is the zero just stored.
 *
 * ONE PUSHED ARGUMENT SERVES FOUR CALLS ON THE BOARD. $1A266 pushes
 * a single zero and $1A280 pops it once, so the three calls after
 * the alpha clear find that same long at their own sp+4 and none of
 * them reads it. In C the zero belongs to sis_alpha_clear alone, as
 * it does in $11428.
 *
 * NO ROW IN routines.rhai, AND NOT FOR WANT OF A WITNESS: ATTRACT
 * NEVER ENTERS IT. Measured, with a breakpoint at $1A236 over 4000
 * frames of the stock set, which is past the point every other row
 * in this batch fires. Both call sites are in the round machinery at
 * $1A00A and $1A1E0, behind a coin. ab_sub is barred from a played
 * game, so there is no pairing to be had and a row would report
 * nothing rather than fail.
 *
 * WHAT COVERS IT IS tests/phosphor/diff_1a236.rhai, which runs the
 * sequence on BOTH images and compares the four cells and the call
 * order between them. */
void sis_round_reset(void)
{
    const sis_level_dir *dir = SIS_AS_CONST(sis_level_dir,
                                            SIS_LEVEL_DIR_ADDR);

    sis_level = 0;
    sis_access_idx_arg = 0;
    sis_access_fixed_arg = 1;

    sis_lvlrec = SIS_AS(struct sis_level_header,
                        rd_be32((*dir)[(int32_t)(int16_t)sis_level]));

    sis_alpha_clear(0);
    sis_tiles_clear();
    sis_paint_rows();
    sis_palette_scatter();
}

/* $10392, tagged for tools/audit.py (FUN_00010392).
 *
 * EVERY MOB RECORD FREED AND NUMBERED. Six arrays, one pass each, and
 * every pass does the same two writes: clear the status byte and
 * stamp the record's own index beside it. The sixth pass, over the
 * drive records, clears three more fields.
 *
 * THE SIX ARRAYS ARE THE SIX $26F3E DISPATCHES, which is where their
 * strides come from and why there are six. On the board they are
 * CONTIGUOUS and each count is exactly what fits before the next
 * base: $4009A4 + 2 x $7C is $400A9C, + 25 x $56 is $401302, + 4 x
 * $60 is $401482, + 7 x $42 is $401650. That is independent
 * confirmation of all twelve constants, and the port takes them from
 * the map's COUNT macros rather than restating them.
 *
 * THE INDEX IS STAMPED BEFORE THE POINTER ADVANCES, $10448 against
 * $10446, which is what makes record i carry i rather than i-1. The
 * loops below write through the subscript, so the order cannot be
 * got wrong the way a pointer walk can.
 *
 * THE PASS ORDER IS THE ROM'S, and it is not the arrays' address
 * order: birds, minis, acids, actors, marbles, drives. It shows
 * nowhere in the final state, since the arrays do not overlap, but
 * the differential reads it off the record one past each array's end
 * and a reordered port fails there. */
void sis_records_free(void)
{
    uint8_t i;

    for (i = 0; i != (uint8_t)SIS_BIRDREC_COUNT; i++) {
        sis_birdrec[i].status = 0;
        sis_birdrec[i].index = i;
    }

    for (i = 0; i != (uint8_t)SIS_MINIREC_COUNT; i++) {
        sis_minirec[i].status = 0;
        sis_minirec[i].index = i;
    }

    for (i = 0; i != (uint8_t)SIS_ACIDREC_COUNT; i++) {
        sis_acidrec[i].status = 0;
        sis_acidrec[i].index = i;
    }

    for (i = 0; i != (uint8_t)SIS_ACTORREC_COUNT; i++) {
        sis_actorrec[i].status = 0;
        sis_actorrec[i].index = i;
    }

    for (i = 0; i != (uint8_t)SIS_MARBREC_COUNT; i++) {
        sis_marbrec[i].status = 0;
        sis_marbrec[i].index = i;
    }

    /* The drive pass alone clears the position pair and the flavor,
     * in the ROM's own order: status, pos_y, pos_x, flavor, index. */
    for (i = 0; i != (uint8_t)SIS_DRIVEREC_COUNT; i++) {
        sis_driverec[i].status = 0;
        sis_driverec[i].pos_y.all = 0;
        sis_driverec[i].pos_x.all = 0;
        sis_driverec[i].flavor = 0;
        sis_driverec[i].index = i;
    }
}

/* $16EC6, tagged for tools/audit.py (FUN_00016EC6).
 *
 * THE LEVEL ENTRY. From the level word it publishes the header
 * pointer, asks the bank window for the level's two banks, expands the
 * reference-word stream, publishes the terrain search's near end and
 * the camera total, and hands off to the terrain build.
 *
 * TWO CELLS ARE READ ON THE WAY PAST BEFORE THEY ARE REWRITTEN, and
 * that is the shape of the routine rather than an accident:
 *
 *   sis_access_idx_arg   is written, then handed to $2FFB8
 *   sis_access_fixed_arg is handed to $2FF28, then written
 *
 * So the fixed request runs ONE ENTRY BEHIND, carrying whatever the
 * previous level left there. $2FF28 ignores its argument, which is
 * why nothing has ever noticed; diff_16ec6.rhai pins it anyway,
 * because a port that reordered the pair would look right.
 *
 * THE CAMERA TOTAL IS PUBLISHED LAST, after $1A444 has run, and the
 * level-4 extra is added on top of it rather than to the origin word
 * before the store: $16F4A writes the long and $16F60 adds to it.
 *
 * ONE PUSHED LONG EACH FOR THE TWO REQUESTS AND BOTH POPPED TOGETHER.
 * $16F54's `addq.l #8,SP` runs after $18FD0 and $1A444, so on the
 * board those two see eight bytes of dead stack below them. Nothing
 * reads it and the port does not reproduce it. */
void sis_level_enter(void)
{
    const sis_level_dir *dir = SIS_AS_CONST(sis_level_dir,
                                            SIS_LEVEL_DIR_ADDR);
    const uint8_t *idxtab = SIS_AT(SIS_ACCESSTAB_IDX_ADDR);
    const uint8_t *fixedtab = SIS_AT(SIS_ACCESSTAB_FIXED_ADDR);
    int16_t level = (int16_t)sis_level;
    const struct sis_level_header *hdr;
    int32_t total;

    sis_lvlrec = SIS_AS(struct sis_level_header,
                        rd_be32((*dir)[level]));

    sis_access_idx_arg = rd_be16(idxtab + (int16_t)(level * 2));
    sis_bank_read((int32_t)(int16_t)sis_access_idx_arg);

    /* THE OLD VALUE, read before the store below replaces it. */
    sis_bank_write((int32_t)(int16_t)sis_access_fixed_arg);
    sis_access_fixed_arg = rd_be16(fixedtab + (int16_t)(level * 2));

    sis_refs_expand();

    hdr = sis_lvlrec;
    sis_tsearch_bounds[0] =
        SIS_AS_CONST(uint16_t, rd_be32(hdr->classtab_ptr));

    sis_terrain_build();

    hdr = sis_lvlrec;
    total = (int16_t)rd_be16(hdr->origin);
    sis_camtotal = total;

    if (level == 4)
        sis_camtotal += (int16_t)rd_be16(hdr->extra);
}
