/* $1C61E: the square root a marble's orientation needs.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE BECAUSE $1C014 FOLLOWS IT. This routine has exactly two
 * callers, $1C125 and $1C3AF, and both are inside $1C014: it is that
 * routine's private helper, not a general service, and Atari's source
 * would have had the two together. The file is named for the caller
 * rather than for the helper, so the next routine lands here without
 * renaming anything.
 */
#include <stdint.h>

#include "orient.h"

#include "cpuops.h"   /* divu_w and muls_w: this routine is all 16x16 */
#include "memmap.h"
#include "recmap.h"   /* sis_level, the word $1C08C and $1C1BC test */
#include "romdata.h"

/* $1C61E, tagged for tools/audit.py (FUN_0001c61e).
 *
 * WHAT THE TABLE MAKES IT. The code here is a plain piecewise-linear
 * interpolation and knows nothing about roots: the top six bits of the
 * argument pick an entry and the low ten blend toward the next one. It
 * is sis_sqrttab that makes the answer a square root, and the table
 * address is a long immediate at $1C626 rather than an argument, so the
 * routine is not a general interpolator even though its body is. That is
 * why this takes a value and nothing else.
 *
 * THREE THINGS HERE ARE EASY TO GET WRONG, and each is spelled out
 * rather than left to read naturally:
 *
 *   - THE SHIFT IS LOGICAL. $1C630 is `lsr.w`, so the argument is an
 *     UNSIGNED word: $8000 picks entry 20, near the top of the table,
 *     where an arithmetic shift would send it far below the bottom.
 *
 *   - THE INDEX IS THEN SIGNED. $1C63E sign-extends it before scaling,
 *     so an argument below $3000 indexes BACKWARD off the table. The
 *     subtraction of twelve is what can make it negative.
 *
 *   - THE DELTA AND THE BIAS ARE WORD ARITHMETIC. $1C652 is `sub.w` and
 *     $1C668 is `add.w`, so both wrap at sixteen bits. The blend in
 *     between is a signed long: `muls.w` into a full D0 at $1C658 and
 *     `asr.l` at $1C65E, so the product does not wrap and the shift
 *     keeps its sign.
 *
 * WHAT IT DOES OUTSIDE ITS DOMAIN IS NOT REPRODUCED, and that is said
 * plainly rather than left as an absence. MEASURED ON THE BOARD: an
 * argument of $2000 puts the index at -4 and returns $0288, which is
 * the word at $1EE66, eight bytes before the table. The ROM reads
 * there. C has no way to index off the front of an array, and a port
 * that clamped instead would be inventing an answer the ROM does not
 * give, so this does neither and says so here.
 *
 * THE TOP OF THE DOMAIN IS $8FFF AND NOT $9000, which cost a UBSan
 * failure to get right and is worth the three lines. Twenty-five
 * entries make TWENTY-FOUR intervals: entry 24 is the last one's upper
 * ENDPOINT, reached as the `idx + 1` read from index 23, and it is
 * never itself an index. An argument of exactly $9000 indexes it, and
 * the `idx + 1` read then goes past the table. The ROM does that and
 * gets away with it, because at $9000 the fraction is zero and the word
 * it reads is multiplied by nothing; this port cannot, so $9000 is
 * outside what it accepts rather than silently inside.
 *
 * NOTHING REACHES EITHER END ANYWAY, which is why both are acceptable
 * rather than gaps. Both call sites feed 1 + (min/max)^2 against the
 * LARGER magnitude, which cannot leave [1, 2] - that is [$4000, $8000],
 * indices 4 through 20, which is also what the map records the game's
 * own calls doing. Four entries of margin at the bottom and four at the
 * top are what an interpolation at either end has to spare.
 */
int32_t sis_sqrt(int32_t x)
{
    uint16_t v = (uint16_t)x;
    int16_t idx = (int16_t)((uint16_t)(v >> 10) - 12u);
    int16_t frac = (int16_t)(v & 0x3FFu);
    int16_t delta;
    int16_t blend;

    delta = (int16_t)(sis_sqrttab[idx + 1] - sis_sqrttab[idx]);
    blend = (int16_t)(((int32_t)frac * (int32_t)delta) >> 10);

    return (int16_t)(blend + sis_sqrttab[idx]);
}

/* THE MAP STILL PUTS THE TABLE WHERE THE GENERATOR CHECKED IT. The
 * formula's own linkage assert lives in build/romdata_sqrttab.h; this
 * one says the routine reading the array is reading the cell this file
 * claims it is. Change either address and the build stops. */
SIS_CT_ASSERT(SIS_INTERPTAB_ADDR == 0x1EE6Eu);

/* ===================================================================
 * $1C014: the orientation itself.
 * =================================================================== */

/* The eight directions of the rose, and the two the rest are built from.
 * $1C3FA's trip count is 2 and $1C442's is 3: the first two directions
 * are rotated and renormalized, then $1C402 derives the other six from
 * them as negations and sums. */
#define SIS_ROSE_DIRS 8
#define SIS_ROSE_BASIS 2
#define SIS_ROSE_AXES 3

/* The descriptors the eight directions become, two points to each.
 * $1C610's trip count is 4, which is the eight sorted points paired. */
#define SIS_ORI_DESCS 4

/* Unity, and the fractional bits a product is shifted back by. Every
 * `muls.w` in this routine is followed by `asr.l #14`, which is what
 * makes $4000 mean one. */
#define SIS_ONE 0x4000
#define SIS_FRAC 14

/* A quarter turn in the sine table's own units. The table steps by
 * 1/64 radian and the readers below carry six fraction bits, so an angle
 * here is in 1/4096 radian and $1922 is 6434, which is pi/2 to the digit
 * the units can hold. Atari wrote the quarter down rather than deriving
 * it, and $1C208 is where. */
#define SIS_QUARTER 0x1922

/* $1C1B4 divides the magnitude by seven to get the angle. Seven is the
 * whole of the tuning: it is what sets how far a marble turns per unit
 * of speed, and nothing else in the routine depends on it. */
#define SIS_TURN_DIV 7

/* The level whose still marbles are tilted anyway, and the tilt. $1C08C
 * and $1C1BC both compare the level word against 4, which is level 5
 * counting from zero; $1C1C4 then subtracts the angle from $600, so a
 * STOPPED marble leans by $600 (about 21 degrees) and a fast one does
 * not lean at all. The sense is inverted on purpose. */
#define SIS_TILT_LEVEL 4
#define SIS_TILT 0x600

/* What a still marble on that level is given for a direction, so that
 * there is an axis to tilt about at all. $1C096 stores $10 into both
 * halves, which points the lean along the diagonal. */
#define SIS_TILT_DIR 0x10

/* The renormalize window. $1C380 builds $80000, shifts it left six to
 * $2000000 and tests the squared length against that plus and minus the
 * first: the rose is rebuilt only when it has drifted more than about
 * four percent off length.
 *
 * $2000000 IS THE SEED'S OWN LENGTH, which is the check that this is a
 * tolerance and not a scale. sis_rose_seed writes `windrose << 11` and
 * the first direction's seed is (2, 2), so its squared length is
 * (2 * 2048)^2 * 2, which is exactly $2000000. */
#define SIS_ROSE_LEN2 0x2000000
#define SIS_ROSE_SLOP 0x80000

/* The two animations $1C014 recognizes, and what each does to the
 * marble's height. Addresses and not table offsets: $1C478 and $1C48A
 * load them as long immediates to compare against, so they are values
 * this routine tests rather than data it reads. See the note on
 * sis_player_rec's `anim` for what holds them. */
#define SIS_ANIM_SQUASH 0x215C6u
#define SIS_ANIM_STRETCH 0x215EAu

/* The clamps on a projected pair, which are also sis_oritab's shape.
 * $1C5A0 caps the run at 2 and $1C5BA the rise at $0C. The run needs no
 * floor because the sort guarantees it: the points come out in column
 * order, so the second of a pair is never left of the first. */
#define SIS_RUN_MAX 2
#define SIS_RISE_MAX 0x0C

/* $1C468 adds seven to the record's screen row before projecting, and
 * $1C5E8 backs a descending pair's column off by six. Both are bare
 * literals in the ROM with nothing to derive them from. */
#define SIS_ROW_BIAS 7
#define SIS_DESC_BACK 6

/* Interpolate sis_sine at an angle in 1/4096 radian.
 *
 * THE SAME SHAPE AS sis_sqrt AND NOT THE SAME ROUTINE. $1C014 has this
 * written out twice inline, at $1C1D0 and $1C210, while calling $1C61E
 * for the root: the fraction is six bits here against ten there, and the
 * table is the trig one. Atari did not factor it and neither does this,
 * because the two inline copies are the two calls the differential
 * compares.
 *
 * THE INDEX SHIFT IS ARITHMETIC, `asr.w #6` at $1C1D2, where sis_sqrt's
 * is logical. It can be: the angle reaching here is a magnitude over
 * seven, or $600 less that, and $1C1CE clamps the second at zero, so it
 * is never negative. */
static int16_t sis_trig(int16_t ang)
{
    int16_t idx = (int16_t)(ang >> 6);
    int16_t frac = (int16_t)(ang & 0x3F);
    int16_t delta = (int16_t)(sis_sine[idx + 1] - sis_sine[idx]);

    return (int16_t)(((int32_t)frac * (int32_t)delta >> 6) + sis_sine[idx]);
}

/* The magnitude of a word, as the ROM takes it: $1C054 negates a LONG
 * and keeps the low word, so $8000 comes back as $8000 rather than
 * saturating or trapping the way C's negation of INT16_MIN would. */
static uint16_t sis_magw(int16_t v)
{
    return v < 0 ? (uint16_t)(0u - (uint32_t)(uint16_t)v) : (uint16_t)v;
}

/* $1C014, tagged for tools/audit.py (FUN_0001c014).
 *
 * THREE PHASES, and the record is the only thing that crosses between
 * them: the velocity becomes a turn, the turn is applied to two of the
 * eight rose directions and the other six are rebuilt from those, and
 * then all eight are projected to the screen, sorted and paired into
 * four sprite descriptors. A STOPPED MARBLE SKIPS THE FIRST TWO
 * ENTIRELY, which is what the goto reaches: $1C092 branches straight to
 * the projection and the cursor does not move either.
 *
 * WHAT IT IS FOR. The eight directions are a frame of reference glued to
 * the marble's surface, so the pattern painted on it turns as it rolls.
 * Four of them sit at the seed's own length and four are their sums, and
 * the four descriptors are the four nearest pairs: segments drawn
 * between points on a turning ball. */
void sis_orient(struct sis_player_rec *rec)
{
    int16_t ax, ay;      /* the velocity halves, scaled down by 16 */
    uint16_t mx, my;     /* their magnitudes, which pick the branch  */
    int16_t dx, dy;      /* the turn axis, $4000 = one              */
    int16_t mag;         /* the speed along it                      */
    int16_t ang;         /* the turn, in 1/4096 radian              */
    int16_t s, c;        /* its sine and cosine                     */
    int16_t m00, m01, m02, m11, m12, m20, m21, m22;
    union sis_screenpos pt[SIS_ROSE_DIRS];
    int16_t col, row;
    uint8_t zmode;
    int i, j;

    /* $1C026: class $0A gets no turn at all, whatever it is doing. */
    if (rec->cls == 0x0A) {
        ax = 0;
        ay = 0;
    } else {
        /* `asr.l #4` ON THE WHOLE LONG, then the low word: the velocity
         * is a 16.16 fixed point and this is bits 4 through 19 of it,
         * which spans the binary point rather than reading either half.
         * Signed, so a leftward marble stays leftward. */
        ax = (int16_t)((int32_t)rec->vel_x.all >> 4);
        ay = (int16_t)((int32_t)rec->vel_y.all >> 4);
    }

    mx = sis_magw(ax);
    my = sis_magw(ay);

    if (mx == 0 && my == 0) {
        /* STOPPED. Every level but one leaves the rose exactly as it
         * stands and goes straight to drawing it, which is what makes a
         * resting marble hold its pattern. */
        if ((int16_t)sis_level != SIS_TILT_LEVEL)
            goto project;
        ax = SIS_TILT_DIR;
        ay = SIS_TILT_DIR;
        mx = SIS_TILT_DIR;
        my = SIS_TILT_DIR;
        dx = 0;
        dy = 0;
        mag = 0;
    } else if (mx == 0 || my == 0) {
        /* ON AN AXIS, so there is nothing to interpolate: the direction
         * is a unit vector along whichever half is moving and the
         * magnitude is that half. $1C0A4 through $1C0B6.
         *
         * THE SIGNS ARE NOT SYMMETRIC and this is the ROM's asymmetry,
         * not a transcription slip. $1C0C0 negates the x half when ax is
         * NOT negative, taking the `blt` as the skip; $1C0CE negates the
         * y half when ay IS negative. Inverting either one passes a
         * still-marble window and fails the moment a marble moves. */
        if (mx != 0) {
            dx = SIS_ONE;
            dy = 0;
            mag = (int16_t)mx;
        } else {
            dx = 0;
            dy = SIS_ONE;
            mag = (int16_t)my;
        }
        if (ax >= 0)
            dx = (int16_t)(0u - (uint32_t)(uint16_t)dx);
        if (ay < 0)
            dy = (int16_t)(0u - (uint32_t)(uint16_t)dy);
        goto have_dir;
    } else {
        dx = 0;
        dy = 0;
        mag = 0;
    }

    {
        /* BOTH HALVES MOVING: normalize by the larger one. `t` is the
         * smaller over the larger, so sqrt($4000 + t * t) is the
         * hypotenuse of a triangle whose long side is one - which is
         * exactly what puts sis_sqrt's domain at [$4000, $8000] and why
         * that table runs over [1, 2].
         *
         * UNSIGNED THROUGHOUT, as `divu.w`, `mulu.w` and `lsr.l` say:
         * the magnitudes went through sis_magw and the signs are put
         * back afterwards, below. */
        uint16_t t = mx > my ? divu_w((uint32_t)my << SIS_FRAC, mx)
                             : divu_w((uint32_t)mx << SIS_FRAC, my);
        uint16_t h = (uint16_t)sis_sqrt(
            (int32_t)((mulu_w(t, t) >> SIS_FRAC) + SIS_ONE));
        uint16_t recip = divu_w(0x10000000u, h);
        uint16_t along = (uint16_t)(mulu_w(t, recip) >> SIS_FRAC);

        if (mx > my) {
            dx = (int16_t)recip;
            dy = (int16_t)along;
        } else {
            dy = (int16_t)recip;
            dx = (int16_t)along;
        }
        if (ax >= 0)
            dx = (int16_t)(0u - (uint32_t)(uint16_t)dx);
        if (ay < 0)
            dy = (int16_t)(0u - (uint32_t)(uint16_t)dy);

        /* The speed, as the longer half times the hypotenuse. */
        mag = (int16_t)(mulu_w(mx > my ? mx : my, h) >> SIS_FRAC);
    }

have_dir:
    ang = (int16_t)divu_w((uint16_t)mag, SIS_TURN_DIV);
    if ((int16_t)sis_level == SIS_TILT_LEVEL) {
        ang = (int16_t)(SIS_TILT - ang);
        if (ang < 0)
            ang = 0;
    }

    /* COSINE AT THE ANGLE AND SINE AS THE QUARTER'S COMPLEMENT, because
     * sis_sine is a cosine table: entry 0 is $4000. */
    c = sis_trig(ang);
    s = sis_trig((int16_t)(SIS_QUARTER - ang));

    {
        /* THE ROTATION, about the horizontal axis the marble is rolling
         * around. Written out as Rodrigues' formula with x^2 + y^2 = 1
         * folded in: `c + (1 - c) * y * y` is `y * y + c * x * x` once
         * the two squares sum to one, and that second spelling is what
         * the ROM computes at $1C25E and $1C298.
         *
         * EACH PRODUCT IS SHIFTED BACK ON ITS OWN HERE, which the three
         * dot products below do NOT do: they add three full longs and
         * shift the sum once. Both are read off the `asr.l` placement
         * and the difference is a rounding one, so moving either changes
         * the answer in the low bits. */
        int16_t xx = (int16_t)(muls_w(dx, dx) >> SIS_FRAC);
        int16_t yy = (int16_t)(muls_w(dy, dy) >> SIS_FRAC);
        int16_t off =
            (int16_t)(muls_w(dy, (int16_t)(SIS_ONE - c)) >> SIS_FRAC);

        m00 = (int16_t)((muls_w(c, xx) >> SIS_FRAC) + yy);
        m11 = (int16_t)((muls_w(c, yy) >> SIS_FRAC) + xx);
        m01 = (int16_t)(muls_w(dx, off) >> SIS_FRAC);
        /* NEGATED BEFORE THE SHIFT, `neg.l` at $1C28A then `asr.l`.
         * Negating after would round the other way. */
        m02 = (int16_t)((-muls_w(s, dx)) >> SIS_FRAC);
        m12 = (int16_t)(muls_w(s, dy) >> SIS_FRAC);
        m20 = (int16_t)(0u - (uint32_t)(uint16_t)m02);
        m21 = (int16_t)(0u - (uint32_t)(uint16_t)m12);
        m22 = c;
    }

    /* TURN THE TWO BASIS DIRECTIONS, and renormalize whichever one the
     * cursor is pointing at. One in four calls does that work: the
     * cursor runs 0 through 7 and only 0 and 1 are basis directions, so
     * the drift is taken out of one vector at a time and the other six
     * are rebuilt from them regardless. */
    for (i = 0; i < SIS_ROSE_BASIS; i++) {
        int16_t vx = rec->rose[0][i];
        int16_t vy = rec->rose[1][i];
        int16_t vz = rec->rose[2][i];
        int16_t nx = (int16_t)((muls_w(m02, vz) + muls_w(m01, vy)
                                + muls_w(m00, vx)) >> SIS_FRAC);
        int16_t ny = (int16_t)((muls_w(m12, vz) + muls_w(m11, vy)
                                + muls_w(m01, vx)) >> SIS_FRAC);
        int16_t nz = (int16_t)((muls_w(m22, vz) + muls_w(m21, vy)
                                + muls_w(m20, vx)) >> SIS_FRAC);

        if (rec->rose_phase == (uint8_t)i) {
            /* THE SQUARED LENGTH IS A LONG and is compared UNSIGNED,
             * `cmpa.l` after `bcs`/`bls` at $1C38E and $1C398. */
            uint32_t len2 = (uint32_t)(muls_w(nx, nx) + muls_w(ny, ny)
                                       + muls_w(nz, nz));

            if (len2 < SIS_ROSE_LEN2 - SIS_ROSE_SLOP
                || len2 > SIS_ROSE_LEN2 + SIS_ROSE_SLOP) {
                /* The scale that puts it back: sqrt of the target over
                 * what it measures, in $4000 units. $1C3A4's `divu.w`
                 * takes the long $2000000 by the squared length shifted
                 * down 14, so the quotient is the ratio itself.
                 *
                 * THROUGH divu_w AND NOT `/`, because this divide can
                 * overflow and the two spellings disagree when it does.
                 * A squared length under 8,388,608 puts the quotient
                 * past a word, where `divu.w` sets V and LEAVES THE
                 * DESTINATION ALONE: the ROM carries on with the
                 * dividend's own low word, which is zero here, and
                 * sis_sqrt then indexes twelve entries off the front of
                 * its table. A truncating C divide hands back the real
                 * quotient instead and rescales the rose. cpuops.h
                 * reproduces the instruction on both arms, so the host
                 * and the board agree even there.
                 *
                 * IT CANNOT HAPPEN FROM HERE ANYWAY. A rotation keeps a
                 * vector's length to within the rounding of three
                 * products, so the drift this window catches is
                 * fractions of a percent, and halving a direction would
                 * take a rose nothing in the game builds. The seed sits
                 * on the target exactly. Said because the faithful
                 * spelling costs nothing and this reasoning is what
                 * would have to be redone if a caller ever collapsed
                 * one. */
                int16_t k = (int16_t)divu_w(SIS_ROSE_LEN2,
                                            (uint16_t)(len2 >> SIS_FRAC));

                k = (int16_t)sis_sqrt(k);
                nx = (int16_t)(muls_w(k, nx) >> SIS_FRAC);
                ny = (int16_t)(muls_w(k, ny) >> SIS_FRAC);
                nz = (int16_t)(muls_w(k, nz) >> SIS_FRAC);
            }
        }

        rec->rose[0][i] = nx;
        rec->rose[1][i] = ny;
        rec->rose[2][i] = nz;
    }

    /* THE OTHER SIX, one axis at a time: the four diagonals and the four
     * axis-aligned directions are the two basis vectors, their
     * negations, and their sum and difference both ways. $1C402's loop
     * walks the three axes with a post-incrementing pointer, so the
     * writes are in this order and a reader checking against the ROM
     * should expect index 2 to be the negation rather than the third
     * compass point. */
    for (i = 0; i < SIS_ROSE_AXES; i++) {
        uint16_t a = (uint16_t)rec->rose[i][0];
        uint16_t b = (uint16_t)rec->rose[i][1];

        rec->rose[i][2] = (int16_t)(uint16_t)(0u - a);
        rec->rose[i][3] = (int16_t)(uint16_t)(0u - b);
        rec->rose[i][4] = (int16_t)(uint16_t)(b + a);
        rec->rose[i][5] = (int16_t)(uint16_t)(0u - a - b);
        rec->rose[i][6] = (int16_t)(uint16_t)(a - b);
        rec->rose[i][7] = (int16_t)(uint16_t)(b - a);
    }

    /* $1C448: step the cursor, wrapping at eight. */
    rec->rose_phase = (uint8_t)(rec->rose_phase + 1);
    if (rec->rose_phase == SIS_ROSE_DIRS)
        rec->rose_phase = 0;

project:
    col = rec->trail[0].w.col;
    row = (int16_t)(rec->trail[0].w.row + SIS_ROW_BIAS);

    /* SQUASH OR STRETCH, on mode 8 and one of two animations. */
    zmode = 0;
    if (rec->mode == 8) {
        uint32_t cur = rd_be32(SIS_AT(rec->anim));

        if (cur == SIS_ANIM_SQUASH)
            zmode = 1;
        else if (cur == SIS_ANIM_STRETCH)
            zmode = 2;
    }

    /* PROJECT ALL EIGHT. The isometric screen puts the column at
     * y - x and the row at z - (x + y) / 2, both shifted down ten to
     * leave screen units.
     *
     * THE DOUBLE AND HALVE AROUND THE ADD IS NOT NOISE: `asl.l #1` on
     * the record's own position, then `asr.l #1` on the sum, keeps the
     * half-pixel the projection produces instead of dropping it before
     * the add. $1C4DE and $1C4F0. */
    for (i = 0; i < SIS_ROSE_DIRS; i++) {
        int32_t x = rec->rose[0][i];
        int32_t y = rec->rose[1][i];
        int32_t z = rec->rose[2][i];

        if (zmode == 1)
            z -= (int32_t)((int16_t)z >> 2);
        else if (zmode == 2)
            z += (int32_t)((int16_t)z >> 1);

        pt[i].w.col = (int16_t)((((int32_t)col << 1) + ((y - x) >> 10)) >> 1);
        pt[i].w.row = (int16_t)((((int32_t)row << 1)
                                 + ((z - ((y + x) >> 1)) >> 10)) >> 1);
    }

    /* SORT BY COLUMN, ascending, with an exchange sort that compares
     * every later point against the one it is placing. $1C552 masks both
     * longs to their high word and compares them SIGNED, which is the
     * same as comparing the columns, and swaps the WHOLE long so a
     * point's row travels with it. Equal columns are left alone. */
    for (i = 0; i < SIS_ROSE_DIRS - 1; i++)
        for (j = i + 1; j < SIS_ROSE_DIRS; j++)
            if (pt[i].w.col > pt[j].w.col) {
                union sis_screenpos tmp = pt[i];

                pt[i] = pt[j];
                pt[j] = tmp;
            }

    /* FOUR DESCRIPTORS FROM FOUR PAIRS. The sorted points are taken two
     * at a time and each pair becomes one segment sprite: the run and
     * rise between them choose it, and a descending pair is drawn from
     * its other end with bit 15 set. */
    for (i = 0, j = 0; j < SIS_ORI_DESCS; i += 2, j++) {
        int16_t x0 = pt[i].w.col;
        int16_t y0 = pt[i].w.row;
        int16_t run = (int16_t)(pt[i + 1].w.col - x0);
        int16_t rise = (int16_t)(pt[i + 1].w.row - y0);
        int16_t up = (int16_t)(rise < 0 ? 0u - (uint32_t)(uint16_t)rise
                                        : (uint32_t)(uint16_t)rise);
        int16_t code;

        if (run > SIS_RUN_MAX)
            run = SIS_RUN_MAX;
        if (up > SIS_RISE_MAX)
            up = SIS_RISE_MAX;

        code = sis_oritab[up][run];
        if (rise < 0) {
            /* `addi.w #$8000` AND NOT A SET BIT, which is the same thing
             * for one bit and is what the ROM wrote at $1C5E2. */
            code = (int16_t)(uint16_t)((uint16_t)code + 0x8000u);
            x0 = (int16_t)(x0 + run - SIS_DESC_BACK);
            y0 = (int16_t)(y0 + rise);
        }

        rec->ori[j].x = x0;
        rec->ori[j].y = (int16_t)(sis_oribias[up] + y0);
        rec->ori[j].code = code;
    }
}

/* THE TABLES STILL SIT WHERE THIS FILE READS THEM FROM. sis_oritab's
 * shape assert is in src/romdata.h and sis_oribias's bound comes from
 * the map; these two say the cells have not moved out from under the
 * generator that checked their formulas. */
SIS_CT_ASSERT(SIS_ORITAB_ADDR == 0x24ADEu);
SIS_CT_ASSERT(SIS_ORIBIAS_ADDR == 0x24B2Cu);
