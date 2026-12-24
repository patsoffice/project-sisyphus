/* The particle pair: a ring and a trail, one frame at a time.
 *
 * WHAT IT LOOKS LIKE ON SCREEN, which is worth having written down
 * because nothing in the disassembly says it: on the patched cartridge,
 * driving the marble off an edge runs the RING and the effect is the
 * marble reassembling. src/respawn.c, the fall-recovery path, is the
 * caller that requests the short duration, so the code and the screen
 * agree. See SIS_PARTICLE_REQ_* in src/records.h for what the other two
 * durations are still missing.
 *
 * THE TRAIL IS A DIFFERENT EVENT AND THE DISPATCHER SAYS SO. It was
 * natural to read the pair as two halves of one effect; they are not.
 * $253EC reaches the ring from `case 4` and `case $0B` and the trail
 * only from `case $0A`, which src/collide.c alone sets, on contact with
 * a drive record of flavor $0B or $0D. So a fall runs the ring on its
 * own, and the trail runs when the marble is EATEN - after which the
 * dispatcher hands off to the ring with the short request, which is the
 * one place the two are a sequence. The note above sis_trail_step has
 * the call chain.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * TWO ROUTINES AND THE TWO HELPERS ONLY ONE OF THEM USES. $13ADE and
 * $13D38 are siblings: they share the offset pair at $1EF32, the
 * crossed output arrays, and the answer that is 1 only when the counter
 * at +$57 reaches zero. They came out of src/slots.c, which had grown
 * to 106 exported routines and was a bucket rather than a module, and
 * where these two sat 480 lines and a dozen unrelated routines apart
 * with the ring's helpers parked beside the trail that does not call
 * them.
 *
 * ring_fold AND ring_neg STAY static AND STAY HERE. They are not
 * general trigonometry, and a trig module would be the wrong home: the
 * fold points at $64, $C8, $12D and $191 encode this ring's 402-step
 * convention, and the pair comes back in the order and sign
 * sis_ring_step wants. phys.c's orient_tilt reads the same table and
 * does something unrelated to it, a lerp between adjacent entries on a
 * 6-bit fraction, so the two share a table and not an abstraction.
 * There is no -flto on either leg, so anything that stopped being
 * static here would become a real jsr eight times per ring step.
 *
 * SIS_PLACE IS A NO-OP UNDER SIS_ROM3 (see src/membus.h), so the
 * .text.setup placement these two carry only ever bound the cartridge
 * link, which f07d5be dropped. Moving them changes no ROM3 layout, and
 * the image is byte-identical across the move.
 */
#include <stddef.h>

#include "particles.h"

#include "membus.h"
#include "records.h"
#include "romdata.h"

/* The ring's geometry, from the code that walks it. 402 steps to the
 * circle is what ring_fold's four folds at $64, $C8, $12D and $191 add
 * up to; the angle moves ten of them per call and the eight particles
 * sit fifty apart, which is 400 of the 402 and why the ring creeps
 * round rather than standing still. */
#define RING_STEPS 0x192
#define RING_ADVANCE 0x0A
#define RING_SPACING 0x32

/* TWO RECORD FIELDS THE EFFECT BORROWS, which is worth saying because
 * reading the field names alone would mislead. scr_x/scr_y, countdown
 * and the output arrays all mean here what sis_player_rec says they
 * mean. anchor_x DOES NOT: the struct calls it a tile anchor and these
 * routines keep the ring's current angle in it. h.mode is the other,
 * named for the dispatcher's state rather than for anything particulate.
 * Which record the particle effect really overlays is still open; desc[]
 * at +$A4 appears in no other struct, and that is the whole of what pins
 * it to this one.
 *
 * THE REQUEST CODES AND TICK TOTALS ARE IN src/records.h, beside the
 * countdown they are written to, because three files share them:
 * src/slots.c writes one, src/respawn.c tests one and this file consumes
 * both. */

/* MODE $0B GROWS THE RING, and it is built for the MID duration. The
 * default arm takes the spread straight from the countdown, so the ring
 * starts wide and closes as the count falls. This arm subtracts it from
 * SIS_PARTICLE_TICKS_MID instead, so a ring seeded to that duration starts at a
 * spread of zero and opens out. Seeded to either other duration it
 * would begin part-grown, or negative, which is how the $24 here and
 * the $24 above are the same number rather than a coincidence. */
#define RING_MODE_GROW 0x0Bu

/* THE SPRITE TAG BOTH ROUTINES COUNT FROM. Particle i is drawn as
 * TAG_BASE + i, in both the ring and the trail, which is why the tag
 * identifies WHICH particle rather than which effect. */
#define PARTICLE_TAG_BASE 0x10B

/* THE TRAIL IS A DOGLEG, and these are its measurements. The path is
 * not a straight line from the record to its target: it goes by way of
 * a MIDPOINT that sits TRAIL_BEND_X to one side of the destination and
 * TRAIL_BEND_Y above it, so the particles arc in rather than sliding
 * along a diagonal. Which side is the only thing the flavor test
 * chooses.
 *
 * THE PHASE IS A CLOCK RUNNING BACKWARDS off the countdown, measured
 * from TRAIL_PHASE_ORIGIN. Each particle is TRAIL_LAG behind the one
 * before it, so the eight leave the source in turn rather than moving
 * as a block. A particle's own phase then selects where it is: below
 * zero it has not set off and waits at the source, at or past
 * TRAIL_SPAN it has arrived and is not drawn at all, and in between it
 * interpolates - the first TRAIL_HALF along the first leg, the rest
 * along the second.
 *
 * TRAIL_SHIFT IS NOT INDEPENDENT. Interpolating `phase/TRAIL_HALF` of
 * the way along a leg is a divide by four, written as a shift because
 * the ROM wrote it as one; the assert below is what keeps the two in
 * step if somebody retimes the effect. */
#define TRAIL_PHASE_ORIGIN 0x20
#define TRAIL_LAG 2
#define TRAIL_SPAN 8
#define TRAIL_HALF 4
#define TRAIL_SHIFT 2
SIS_CT_ASSERT((1 << TRAIL_SHIFT) == TRAIL_HALF);
SIS_CT_ASSERT(TRAIL_SPAN == 2 * TRAIL_HALF);
#define TRAIL_BEND_X 0x1C
#define TRAIL_BEND_Y 0x0E

/* WHERE THE TRAIL AIMS, a few pixels off the published point so the
 * particles land on the sprite rather than its top-left corner. The
 * flavor $0D records take a different x nudge AND bend the other way;
 * what that flavor is has not been read, so the name says which test
 * picks it rather than claiming to know. */
#define TRAIL_AIM_Y 5
#define TRAIL_AIM_X 3
#define TRAIL_AIM_X_FLAVOR_0D (-5)
#define TRAIL_FLAVOR_BENDS_LEFT 0x0Du

/* WHAT CALLS THIS, AND WHY NOTHING RECORDED DOES. One call site in the
 * cartridge: $25648, in the mode dispatcher $253EC, under `case $0A`.
 * src/collide.c is the only thing that sets that mode, on contact with a
 * drive record of flavor $0B or $0D, and it writes exactly the three
 * fields read here - mode $0A, countdown $20, the record's index into
 * cls. That is the marble being EATEN, and no session in
 * docs/reachability-census.md loses a marble that way, which is why this
 * routine sits on that file's list of eleven nothing reaches while its
 * sibling runs 48 times in attract. When the trail answers 1 the
 * dispatcher sets mode 4 and countdown SIS_PARTICLE_REQ_SHORT, so the
 * trail hands straight off to the ring: the marble streams into whatever
 * ate it, then re-forms.
 *
 * SO BOTH BOARD GATES ARM THE STATE. oracle_effects.rhai and
 * cycles_planted.rhai each poke the dispatcher's mode and the countdown
 * into a warmed machine and let Atari's own code reach the routine from
 * there; neither stages a field the routine reads as input beyond the
 * countdown collide.c itself writes. Their rows carry the reasoning and
 * what each one cannot cover.
 *
 * BOTH GATES STOP SHORT OF THE HANDOFF, DELIBERATELY. Arming the mode
 * without the rest of a real collision leaves `case $0A`'s TAIL unable
 * to finish: it plants an eater's animation script into the target drive
 * record and $1344C then walks it to a destination below the RAM base,
 * so the frame never reaches the watchdog pet and the board resets.
 * Atari's own unpatched ROM does this identically from the same pokes,
 * so it is the arming and not this port, and only the routine's TICKS
 * are safe to arm. oracle_effects.rhai's row has the full trace.
 *
 * TEETH: moving the `off += 2` below inside the `if (place)` - the slip
 * the comment there exists to prevent - fails 14 of the effects row's 24
 * probes, specifically probes 9 to 22. The earlier ones agree because
 * the phase starts at zero and no particle is past the span until it
 * reaches 8, so that run also reports where each of the three phase arms
 * begins.
 *
 * .text.setup: chunk B filled up when the two particle
 * routines landed, so sys1.ld deals them to region B1 with the
 * other overflow. Both are leaves, so nothing follows them
 * across the region boundary. */
SIS_PLACE(".text.setup")
int sis_trail_step(struct sis_player_rec *rec, const uint8_t *slot_table)
{
    /* TWO THINGS HERE ARE THE ROM'S AND NEITHER IS OBVIOUS, so the
     * cartridge is quoted rather than described:
     *
     *   13d44  moveq  #$20,D2          ; TRAIL_PHASE_ORIGIN
     *   13d46  move.b ($57,A0),D0      ; the countdown
     *   13d4a  ext.w  D0               ; SIGN-extends it
     *   13d4c  sub.w  D0,D2            ; $20 - countdown
     *   13d4e  subq.b #1,($57,A0)      ; and only NOW decrement
     *
     * THE (int8_t) IS THE ext.w. A plain uint8_t would read $80..$FF as
     * 128..255 where the ROM reads them as -128..-1, which is a phase
     * on the far side of TRAIL_PHASE_ORIGIN rather than before it. No
     * live call reaches that range - the durations are $18, $24 and
     * $30 - so nothing in the suite would catch dropping the cast, and
     * that is exactly why it is written down here.
     *
     * THE ORDER IS LOAD-BEARING. `sub.w` runs before `subq.b`, so the
     * phase is taken from the count BEFORE the decrement, and C's
     * declaration order is what keeps that true: this initializer runs
     * ahead of the decrement below. Swap the two statements and every
     * particle is one phase step further along than the ROM puts it. */
    int16_t phase =
        (int16_t)(TRAIL_PHASE_ORIGIN - (int16_t)(int8_t)rec->countdown);
    const struct sis_drive_rec *slot;
    /* The three points the path runs through, and the two legs
     * between them. */
    int16_t dst_x;
    int16_t dst_y;
    int16_t mid_x;
    int16_t mid_y;
    int16_t src_x;
    int16_t src_y;
    int16_t leg1_x;
    int16_t leg1_y;
    int16_t leg2_x;
    int16_t leg2_y;
    const int8_t *off;
    int idx = 0;
    int i;

    rec->countdown = (uint8_t)(rec->countdown - 1u);
    /* THE PRODUCT WIDENS BEFORE IT IS A POINTER OFFSET. A signed class
     * byte times four in `int`, then implicitly widened to ptrdiff_t,
     * is what bugprone-implicit-widening-of-multiplication-result
     * catches; doing the multiply at pointer width costs nothing on the
     * 68010, where ptrdiff_t is already 32 bits. */
    slot = SIS_AS_CONST(struct sis_drive_rec,
                        rd_be32(slot_table
                                + (ptrdiff_t)(int8_t)rec->cls * 4));
    /* TWO WORDS, NOT A LONG, and the ROM's own instructions say so:
     *
     *   13d6c  move.l ($4E,A1),D5      ; the pair, in one go
     *   13d74  asr.l  D1,D0   (D1=16)  ; ARITHMETIC shift -> signed hi
     *   13d7a  andi.w #$FFFF,D3        ; a no-op mask -> the low word
     *
     * An arithmetic shift down for one half and a mask that does
     * nothing for the other is a signed word PAIR being unpacked; a
     * routine using a real 32-bit quantity would do arithmetic on it.
     * sis_pubreq assembles the same long out of two int16_t locals on
     * the other side, so the long only ever existed between the two.
     * The field is a pair now and neither side shifts. */
    dst_x = slot->pub_x;
    dst_y = slot->pub_y;
    src_x = (int16_t)rec->scr_x;
    src_y = (int16_t)rec->scr_y;
    /* The aim nudge and the bend direction are chosen together. */
    if (slot->flavor == TRAIL_FLAVOR_BENDS_LEFT) {
        dst_x = (int16_t)(dst_x + TRAIL_AIM_X_FLAVOR_0D);
        dst_y = (int16_t)(dst_y + TRAIL_AIM_Y);
        mid_x = (int16_t)(dst_x - TRAIL_BEND_X);
    } else {
        dst_x = (int16_t)(dst_x + TRAIL_AIM_X);
        dst_y = (int16_t)(dst_y + TRAIL_AIM_Y);
        mid_x = (int16_t)(dst_x + TRAIL_BEND_X);
    }
    mid_y = (int16_t)(dst_y - TRAIL_BEND_Y);
    leg1_x = (int16_t)(mid_x - src_x);
    leg1_y = (int16_t)(mid_y - src_y);
    leg2_x = (int16_t)(dst_x - mid_x);
    leg2_y = (int16_t)(dst_y - mid_y);
    for (i = 0; i < 4; i++) {
        rec->sight[i].value = 0;
        rec->desc[i].angle = 0;
    }
    off = sis_partoffs;
    for (i = 0; i < 8; i++) {
        /* This particle's own place on the clock. */
        int16_t at = (int16_t)(phase - (int16_t)(i * TRAIL_LAG));
        int16_t px;
        int16_t py;
        int place = 1;

        if (at < 0) {
            /* Has not set off: waiting at the source. */
            px = src_x;
            py = src_y;
        } else if (at >= TRAIL_SPAN) {
            /* Arrived, and an arrived particle is not drawn. */
            place = 0;
            px = 0;
            py = 0;
        } else if (at < TRAIL_HALF) {
            px = (int16_t)((int16_t)(((int32_t)at * leg1_x) >> TRAIL_SHIFT)
                           + src_x);
            py = (int16_t)((int16_t)(((int32_t)at * leg1_y) >> TRAIL_SHIFT)
                           + src_y);
        } else {
            int16_t on2 = (int16_t)(at - TRAIL_HALF);

            px = (int16_t)((int16_t)(((int32_t)on2 * leg2_x) >> TRAIL_SHIFT)
                           + mid_x);
            py = (int16_t)((int16_t)(((int32_t)on2 * leg2_y) >> TRAIL_SHIFT)
                           + mid_y);
        }
        if (place) {
            /* The same crossed arrays and borrowed field names as the
             * ring: see sis_ring_step for why `.value` takes a tag. */
            if (idx < 4) {
                rec->desc[idx].angle = (uint16_t)(PARTICLE_TAG_BASE + i);
                rec->desc[idx].x = (uint16_t)(int16_t)(off[0] + px);
                rec->desc[idx].y = (uint16_t)(int16_t)(off[1] + py);
            } else {
                rec->sight[idx - 4].value = (uint16_t)(PARTICLE_TAG_BASE + i);
                rec->sight[idx - 4].row = (uint16_t)(int16_t)(off[0] + px);
                rec->sight[idx - 4].height = (uint16_t)(int16_t)(off[1] + py);
            }
            idx++;
        }
        /* The table advances whether or not the particle was
         * placed. */
        off += 2;
    }
    rec->unk_1C = 1;
    return rec->countdown == 0u ? 1 : 0;
}

/* One sine-table word, negated the way the ROM negates it: ext
 * to a long, NEG.L, then keep the word, so $8000 answers
 * itself.
 *
 * TAKES AN INDEX NOW, NOT AN ADDRESS. sis_sine is our own array,
 * computed from round($4000 * cos(i / 64)) and checked against
 * $1EDA2 entry by entry - see src/romdata.h. */
static int16_t ring_neg(int16_t i)
{
    return (int16_t)(-(int32_t)sis_sine[i]);
}

/* The quadrant fold. `c` and `s` are the two table reads the
 * step needs, which quadrant decides the sign and order of.
 *
 * INDEXES OUR OWN sis_sine, so the table parameter went the way
 * the `mem` did. The four folds at $64, $C8, $12D and $191 are
 * what make the circle 402 steps, and no arm reaches past index
 * 100 - which is how the 102-entry table has room for
 * orient_tilt's idx+1 as well. */
static void ring_fold(int16_t d3, int16_t *c, int16_t *s)
{
    if (d3 <= 0x64) {
        *c = sis_sine[d3];
        *s = sis_sine[0x64 - d3];
    } else if (d3 < 0xC9) {
        *c = ring_neg((int16_t)(0xC8 - d3));
        *s = sis_sine[d3 - 0x64];
    } else if (d3 <= 0x12D) {
        *c = ring_neg((int16_t)(d3 - 0xC9));
        *s = ring_neg((int16_t)(0x12D - d3));
    } else {
        *c = sis_sine[0x191 - d3];
        *s = ring_neg((int16_t)(d3 - 0x12D));
    }
}

SIS_PLACE(".text.setup")
/* NO `mem` AND NO CONTEXT, which is what makes rom3_13ade one `jmp`.
 * It pushed a struct pointer beside the record for 77 cycles of
 * wrapper, and the struct held a base and two ROM tables that were
 * already named in the map - the sine table $1EDA2 that sis_orient
 * also reads, and the ring offsets $1EF32.
 *
 * THE RECORD IS A CURSOR, as the ROM keeps it in an address register:
 * nineteen of this routine's accesses are to it, and src/membus.h's
 * note is that an address recomputed per access is the indexed-mode
 * cost. Only the two tables are reached by address.
 *
 * NO CALLER IN THE PORT AT ALL - the shim and the host fixture are the
 * whole set - so the signature change touches nothing else.
 *
 * 5843 CYCLES TO 4851, 0.91x to 0.76x, and only 65 of that is the
 * wrapper: the body went 5766 to 4839 because nineteen record accesses
 * stopped recomputing their address and the two table reads became
 * absolute. The largest body gain any of these collapses has given,
 * and a hundred of it came from the clang-tidy fix below - hoisting
 * the stride into one `off` dropped a redundant multiply per row.
 *
 * TEETH: changing RING_ADVANCE from $0A to $0B fails the host suite on
 * 13 assertions, and the suite can say so because the trigonometry is
 * real there now. It could not before: this comment used to record that
 * BOTH tables read as zero out of the staged fixture, which meant the
 * only thing a wrong table address could trip was ASan catching the
 * fold read $C8 past the end. sis_sine is our own computed array and no
 * fixture can zero it, so the vectors in tests/test_particles.c have
 * values to differ on. The live comparison in
 * tests/phosphor/diff_13ade.rhai is still what checks this against the
 * cartridge rather than against ourselves. */
int sis_ring_step(struct sis_player_rec *rec)
{
    int16_t ticks = (int16_t)(int8_t)rec->countdown;
    /* SPREAD DOES DOUBLE DUTY, which the ROM's register did too: half
     * of it is the ring's radius, and the whole of it lifts the ring up
     * the screen as the effect runs. */
    int16_t spread;
    int16_t radius;
    int16_t angle;
    int16_t cx = (int16_t)rec->scr_x;
    int16_t cy = (int16_t)rec->scr_y;
    int placed = 0;
    int i;

    /* A request rather than a count. */
    if (ticks == SIS_PARTICLE_REQ_LONG || ticks == SIS_PARTICLE_REQ_SHORT ||
        ticks == SIS_PARTICLE_REQ_MID) {
        rec->countdown =
            ticks == SIS_PARTICLE_REQ_LONG
                ? SIS_PARTICLE_TICKS_LONG
                : (ticks == SIS_PARTICLE_REQ_SHORT ? SIS_PARTICLE_TICKS_SHORT
                                                   : SIS_PARTICLE_TICKS_MID);
        rec->anchor_x = 0;
    }
    ticks = (int16_t)(int8_t)rec->countdown;
    rec->countdown = (uint8_t)(rec->countdown - 1u);
    /* Split rather than a ternary: the two arms have different
     * widths and the conditional would promote both. */
    if (rec->h.mode == RING_MODE_GROW)
        /* SIGNED, and the cast says so: the tick totals carry a `u`
         * suffix because they are assigned to the uint8_t countdown,
         * but this subtraction is the ROM's signed one and unsigned
         * arithmetic here would wrap instead of going negative. */
        spread = (int16_t)((int)SIS_PARTICLE_TICKS_MID - ticks);
    else
        spread = ticks;
    radius = (int16_t)(spread >> 1);
    angle = (int16_t)((int16_t)rec->anchor_x + RING_ADVANCE);
    if (angle >= RING_STEPS)
        angle = (int16_t)(angle - RING_STEPS);
    rec->anchor_x = (uint16_t)angle;
    /* THE FIRST WORD OF EACH ENTRY, which is the one the display walk
     * stops on. The stride arithmetic went with the offsets: an index
     * into a typed array is the whole of it now, and
     * bugprone-implicit-widening-of-multiplication-result has nothing
     * left to catch here. */
    for (i = 0; i < 4; i++) {
        rec->sight[i].value = 0;
        rec->desc[i].angle = 0;
    }
    for (i = 0; i < 8; i++) {
        int16_t cos_a;
        int16_t sin_a;
        int16_t rcos;
        int16_t rsin;
        int16_t x;
        int16_t y;

        ring_fold(angle, &cos_a, &sin_a);
        rcos = (int16_t)(((int32_t)radius * cos_a) >> 12);
        rsin = (int16_t)(((int32_t)radius * sin_a) >> 12);
        /* A 2:1 ISOMETRIC PROJECTION, which the register names hid: x
         * takes sin minus cos and y takes their sum halved, so a circle
         * in the ring's own plane lands on screen as the squashed
         * diamond the rest of this game draws in. The per-particle
         * nudge is added on top, out of OUR OWN transcribed copy of the
         * pairs rather than through the cartridge: signed bytes, so
         * there is no byte order to get wrong and a host test reads the
         * same array with nothing staged. */
        x = (int16_t)(sis_partoffs[(ptrdiff_t)i * 2]
                      + (int16_t)(rsin + cx - rcos));
        y = (int16_t)(sis_partoffs[(ptrdiff_t)i * 2 + 1]
                      + (int16_t)(spread + cy
                                  - (int16_t)(((int32_t)rsin + rcos) >> 1)));
        if (x > -8 && x < 0x120 && y > -8 && y < 0xF0) {
            /* CROSSED, and the two arrays belong to other tenants. The
             * first four accepted particles go to desc[] and the rest
             * to sight[], which is the reverse of the order the arrays
             * appear in. Both are six-byte triples and the effect
             * writes the same shape into each - a sprite tag, then a
             * screen x and y - but the field names come from the
             * tenants that are not this one: desc is $1C014's
             * orientation descriptors (angle, x, y) and sight is
             * sis_height's answers (value, row, height). So `.value`
             * takes a tag and `.row`/`.height` take coordinates. Ugly
             * to read and the truth; a cast to a particle-shaped struct
             * would read better and invite an aliasing bug. */
            if (placed < 4) {
                rec->desc[placed].angle = (uint16_t)(PARTICLE_TAG_BASE + i);
                rec->desc[placed].x = (uint16_t)x;
                rec->desc[placed].y = (uint16_t)y;
            } else {
                rec->sight[placed - 4].value = (uint16_t)(PARTICLE_TAG_BASE + i);
                rec->sight[placed - 4].row = (uint16_t)x;
                rec->sight[placed - 4].height = (uint16_t)y;
            }
            placed++;
        }
        angle = (int16_t)(angle + RING_SPACING);
        if (angle >= RING_STEPS)
            angle = (int16_t)(angle - RING_STEPS);
    }
    rec->unk_1C = 1;
    return rec->countdown == 0u ? 1 : 0;
}
