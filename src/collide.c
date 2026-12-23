/* Sisyphus $29CCE worker: the marble proximity worker
 * and its $1BC88 slot swap, $1CD00 plane projection,
 * $2648C publish, and $13A98 bounded RNG leaves, plus
 * the $29CCE dispatcher entry over the record table
 * and the $121B8 per-frame marble worker shell.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 */
#include "collide.h"

#include "cpuops.h"  /* divu_w, for $25F5A and $25F74 */
#include "memmap.h"
#include "rand.h"   /* sis_rand, which replaced this file's sis_randb */
#include "records.h"
#include "slots.h"

/* THE SEVEN CELLS struct sis_rsp_fwd CARRIED, REACHED ABSOLUTELY. Every
 * one was a ROM immediate or an already-named cell, which $1BC88's
 * prologue states outright: `move.l #0x400018,D4` at $1BC94,
 * `movea.l #0x24AD6,A4` at $1BC9A, `movea.l #0x400394,A0` at $1BCA0,
 * and `movea.l #0x24AC6,A0` at $1BCE6. None was a caller's choice.
 *
 * THE BOARD WAS PASSING ZEROS FOR ALL OF THEM. board_foefold stages a
 * struct sis_121b8 with `.eef8` and nothing else, so the embedded
 * sis_rsp_fwd was zero-initialized and every display-block read on the
 * board read address 0. Collapsing the struct does not just remove
 * indirection - it replaces a zero with the address the ROM uses.
 *
 * NOT ONE OF THEM IS A LOOSE CELL. Every cell this file was handed is
 * a field of the DISPLAY BLOCK, which records.h declares in full with
 * each field named and asserted, so the file holds the block and reads
 * fields off it rather than adding an offsetof to a base. The cells
 * map to outer offsets: $400684, $400688 and $40068C are +$1A, +$1E
 * and +$22, named save_x, save_y and unk_0C; $400690, $400692 and
 * $400694 are +$26, +$28 and +$2A, named pub_x, pub_y and norm, and
 * $1BC88 reads that triple as absolutes at $1BC8A..$1BC96, so they
 * were its own reads. $400697 and $400699 are the LOW BYTES of tile_x
 * and tile_y: $1881C reads them as bytes, which is what a tile index
 * fits in, where $29CCE reads the same two cells as whole words, so
 * the `g697` and `g699` the port was handed were those two fields at
 * the narrow width. $4006A4 and $4006A6 are sis_gdelta_0 and
 * sis_gdelta_1, which memmap.py already placed in this group when it
 * described $28468's accumulators, and the `g6a4` and `g6a6` the port
 * was handed were named variables all along.
 *
 * A CL_DISP STOOD HERE, a struct sis_dispblock pointer at $40066A
 * that every access in this file went through. The struct is gone:
 * the access widths say Atari declared twenty-two separate globals
 * across $400666 to $4006A7, so each is its own map cell and each
 * access below names the one it reaches. records.h carries the
 * reconstruction. */

/* THE SEVEN TYPE-$0E RECORDS, which $175C8 holds as the flat literal
 * $401482 and strides by $42. They are NOT their own map cell and
 * cannot be: they live inside sis_cells, which memmap.py says at
 * length - $56 x 25 of drive records from the base, then the four
 * Marble Munchers on a $60 stride at +$866, and $866 + 4 * $60 is
 * $9E6. rom3.c already spells $401302 as SIS_DRIVEREC_ADDR + $866 for
 * exactly this reason.
 *
 * sis_extab_t0e, the ROM pointer table at $1F07A, is the independent
 * witness for both ends: seven pointers, "$401482 through $40160E on
 * a $42 stride". $42 is sizeof(struct sis_acid_rec), which records.h
 * asserts, so this is an array and not a stride. */
#define CL_ACIDREC (SIS_ACIDREC_ADDR)
#define CL_NACIDREC 7u

/* THE $10 ROW RECORDS, inside the same block at +$BB4 - memmap.py
 * names that offset where it lists the seven arrays - and $1881C
 * holds $401650 as a flat literal and strides by $10, which is
 * sizeof(struct sis_row_rec). The count is $24. */
#define CL_ROWREC (SIS_ROWREC_ADDR)
#define CL_NROWREC 0x24u

void sis_republish(struct sis_rec_head *rec)
{
    rec->pos_x.all = at_u32(SIS_SAVE_X_ADDR);
    rec->pos_y.all = at_u32(SIS_SAVE_Y_ADDR);
    rec->ground.all = at_u32(SIS_SAVE_GND_ADDR);
}

/* `sis_randb` STOOD HERE AND WAS A SECOND PORT OF $13A98, which
 * src/rand.h already claimed for sis_rand. The two differed in exactly
 * the two places rand.h listed as unreachable divergences: a zero
 * bound, and whether the reduction compares signed.
 *
 * ONE OF THOSE CORNERS IS REACHED RIGHT HERE. The call below passes
 * n = $A000, which is negative as a word, so the signed compare is
 * not a corner at all on this path - it is the behaviour. sis_rand
 * carries both now and this copy is gone; see src/rand.c. */

/* Proximity metric shared with the $17CB8 scan: max +
 * 3 * (min >> 3) on the word-wrapped (|d| << 4) values. */
static uint16_t cl_metric(uint16_t ax, uint16_t ay)
{
    uint16_t x = (uint16_t)(ax << 4);
    uint16_t y = (uint16_t)(ay << 4);

    if (x <= y)
        return (uint16_t)(y + 3u * (uint16_t)(x >> 3));
    return (uint16_t)(x + 3u * (uint16_t)(y >> 3));
}

/* Velocity step through the sis_proxvel byte table, which $1BD5C
 * reaches as `#$00024AD6` - the table is the routine's, not an
 * argument, and `ad6t` carried it here.
 *
 * THE SIGN COMES FROM THE SLOT PAIR AND NOT FROM `vel`. All four
 * calls compare the SAME two position fields, the slot's against the
 * candidate's, whichever record's velocity is being stepped: $1BD72
 * and $1BDA6 both test the candidate's below the slot's. Passing the two
 * positions separately from the velocity is what makes that visible;
 * a single record argument would have hidden it. */
static int32_t cl_step(const union sis_fixed *vel,
                        const union sis_fixed *a_pos,
                        const union sis_fixed *b_pos, int differ)
{
    /* THE TABLE IS INDEXED BY THE VELOCITY'S WHOLE PART, folded about
     * zero, so a negative speed reads the same magnitude as its
     * positive twin. The cast keeps the raw word the ROM compared. */
    uint16_t w = (uint16_t)vel->w.whole;
    int32_t mag;

    w = (uint16_t)(w >= 0x8000u ? 0x10000u - w : w);
    mag = (int32_t)(int8_t)*SIS_AT(SIS_PROXVEL_ADDR + w) << 12;
    if (differ)
        mag *= 4;
    if ((int32_t)a_pos->all > (int32_t)b_pos->all)
        return -mag;
    return mag;
}

/* Is this one of the two PLAYER records? $1BD24 and $1BD36 compare
 * against `#$00400018` and `#$004000FA` as immediates - the player
 * base and the base plus one $E2 record - which is what the port's
 * `base0` carried. */
static int cl_isplayer(const struct sis_marble_rec *rec)
{
    const uint8_t *p = (const uint8_t *)rec;

    return p == SIS_AT(SIS_SLOTS_ADDR) ||
           p == SIS_AT(SIS_SLOTS_ADDR + sizeof(struct sis_player_rec));
}

/* -O2 HERE, as five routines in slots.c already do. 1.12x to 1.01x,
 * 805 cycles to 727 against the ROM's 713, measured by cycles_planted
 * at frame 9040 on player slot 0. The win is the candidate loop: -Os
 * reloads the published triple and the two player bases inside it,
 * and -O2 keeps them in registers across all four iterations. ROM3
 * grows to 38,878 bytes of 128K. */
__attribute__((optimize("O2")))
int sis_pairswap(struct sis_marble_rec *rec,
             const struct sis_respawn *rsp)
{
    uint16_t lvl = at_u16(SIS_LEVEL_ADDR);
    unsigned int n = (lvl == 1 || lvl == 3 || lvl == 5) ? 4u : 2u;
    int16_t pub_x = (int16_t)at_u16(SIS_PUB_X_ADDR);
    int16_t pub_y = (int16_t)at_u16(SIS_PUB_Y_ADDR);
    int16_t norm = (int16_t)at_u16(SIS_NORM_ADDR);
    int rec_is_player = cl_isplayer(rec);
    /* A POINTER TABLE, NOT A STRIDE. $24AC6 holds exactly four longs:
     * $400018, $4000FA, $4009A4 and $400A20, so the two player records
     * and the two marble records, read off the ROM. That mix is why
     * the routine tests identity against the player bases rather than
     * carrying a kind flag. An array of longs is what a long's
     * representation here is an array of, so indexing it is
     * `cands[i]` and the i * 4 is the compiler's business. */
    const uint8_t (*cands)[4] =
        (const uint8_t (*)[4])SIS_AT(SIS_PROXRECS_ADDR);
    int found = 0;
    unsigned int i;

    for (i = 0; i < n; i++) {
        struct sis_marble_rec *cnd =
            SIS_AS(struct sis_marble_rec, rd_be32(cands[i]));
        int16_t dx;
        int16_t dy;
        int16_t dz;
        int cnd_is_player;
        int32_t step_x;
        int32_t step_y;

        if (cnd == rec)
            continue;
        if (cnd->h.status != 1)
            continue;
        dx = cl_wrap((int)pub_x - (int)(int16_t)cnd->h.pos_x.w.whole);
        dy = cl_wrap((int)pub_y - (int)(int16_t)cnd->h.pos_y.w.whole);
        dz = cl_wrap((int)norm - (int)(int16_t)cnd->h.ground.w.whole);
        if (dx < -7 || dx > 7)
            continue;
        if (dy < -7 || dy > 7)
            continue;
        if (dz < -14 || dz > 14)
            continue;
        if (cnd->h.mode == 4 || cnd->h.mode == 2 || cnd->h.mode == 0xBu)
            continue;
        if (rec->cls == 0xAu)
            continue;
        if (cl_metric((uint16_t)(dx < 0 ? -dx : dx),
                       (uint16_t)(dy < 0 ? -dy : dy)) >= 0x70u)
            continue;
        found = 1;
        cnd_is_player = cl_isplayer(cnd);
        rec->h.pos_x.all = at_u32(SIS_SAVE_X_ADDR);
        rec->h.pos_y.all = at_u32(SIS_SAVE_Y_ADDR);
        rec->h.ground.all = at_u32(SIS_SAVE_GND_ADDR);
        {
            uint32_t save_vx = rec->h.vel_x.all;
            uint32_t save_vy = rec->h.vel_y.all;

            rec->h.vel_x.all = cnd->h.vel_x.all;
            rec->h.vel_y.all = cnd->h.vel_y.all;
            cnd->h.vel_x.all = save_vx;
            cnd->h.vel_y.all = save_vy;
        }
        step_x = cl_step(&rec->h.vel_x, &rec->h.pos_x, &cnd->h.pos_x, rec_is_player != cnd_is_player);
        rec->h.vel_x.all -= (uint32_t)step_x;
        step_y = cl_step(&rec->h.vel_y, &rec->h.pos_y, &cnd->h.pos_y, rec_is_player != cnd_is_player);
        rec->h.vel_y.all -= (uint32_t)step_y;
        step_x = cl_step(&cnd->h.vel_x, &rec->h.pos_x, &cnd->h.pos_x, rec_is_player != cnd_is_player);
        cnd->h.vel_x.all += (uint32_t)step_x;
        step_y = cl_step(&cnd->h.vel_y, &rec->h.pos_y, &cnd->h.pos_y, rec_is_player != cnd_is_player);
        cnd->h.vel_y.all += (uint32_t)step_y;
        if (!rec_is_player) {
            if ((int16_t)rec->word6C == -1)
                rec->word6C = 0x96u;
            rec->h.mode = 0x24u;
            rec->flag56 = (uint8_t)(rec->flag56 + 0x14u);
            sis_retarget(rec);
        }
        if (!cnd_is_player) {
            if ((int16_t)cnd->word6C == -1)
                cnd->word6C = 0x96u;
            cnd->h.mode = 0x24u;
            cnd->flag56 = (uint8_t)(cnd->flag56 + 0x14u);
            sis_retarget(cnd);
        }
        if (!rec_is_player || !cnd_is_player)
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x32u);
        else
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x37u);
        /* THE CACHED Z DELTA, which is what the ROM tests. $1BC96
         * reads $400694 once and $1BD0C keeps the difference in a
         * register across the swap, the retargets and the sound, then
         * $1BE3C tests that register. The port re-read both cells
         * here instead; it agreed, because nothing between writes
         * either - sis_retarget writes only h.mode and unk_68 - but
         * agreeing by inspection is not the same as reading what the
         * ROM reads. */
        if (dz < 0)
            continue;
        if (!rec->flag36)
            continue;
        if (!cnd_is_player) {
            sis_killslot(&cnd->h, 0, 1);
            cnd->h.status = 2;
        } else {
            sis_diesound();
        }
        /* `mem` AND `rsp` ARE $25BAE's, NOT THIS ROUTINE'S, and they
         * are the only two arguments left. The ROM's tail passes the
         * CANDIDATE and the literal 2 to $25BAE - a record and a
         * sub-op, which is all $25BAE takes on the machine - so
         * sis_rspawn's `mem` was a port invention. $25BAE IS CONVERTED
         * NOW and `mem` went with it, so this hands over the candidate
         * record and the sub-op, which is what the ROM's tail pushes.
         * `rsp` is still $25BAE's rather than this routine's: it
         * forwards to sis_rsetup, which keeps it for sis_scriptereq's
         * sub-context alone. */
        sis_rspawn((struct sis_player_rec *)cnd, 2, rsp);
    }
    return found;
}

/* $29CCE reaches $1CD00 from six of its cases, always with its own
 * record and the drive record the walk is on. The drive record now
 * arrives AS the record, so its head is a member rather than a cast,
 * and so does the marble: neither side is an address any more and the
 * macro is a call with the two records it was always about. */
#define CL_CD00(mar, drv, idx) \
    sis_planehit((mar), &(drv)->h, (idx), d->t.rsp)

/* $1CD00 bound window: lo <= v <= hi, signed bytes. */
static int cl_win(int v, int lo, int hi)
{
    return lo <= v && v <= hi;
}

/* muls.w: the signed product of two words, taken as the low
 * long. A 16-by-16 product always fits, so the multiply itself
 * is plain int; the result comes back unsigned because the sums
 * built from it wrap like add.l instead of overflowing. */
static uint32_t cl_muls(int16_t a, int16_t b)
{
    return (uint32_t)((int32_t)a * (int32_t)b);
}

/* The magnitude of a metric input, through unsigned so the
 * negation is defined at every value rather than only away
 * from the end of the range. */
static uint16_t cl_absw(int v)
{
    return (uint16_t)(v < 0 ? 0u - (unsigned int)v : (unsigned int)v);
}

/* THE POSITION TRIPLE $1CD00 WRITES BACK, three times in the ROM and
 * once more under the bounce below: pos, from the save cells. This is
 * the de-penetration - the routine restores the pre-move position
 * after deciding the move hit a plane. */
static void planehit_republish(struct sis_marble_rec *rec)
{
    rec->h.pos_x.all = at_u32(SIS_SAVE_X_ADDR);
    rec->h.pos_y.all = at_u32(SIS_SAVE_Y_ADDR);
    rec->h.ground.all = at_u32(SIS_SAVE_GND_ADDR);
}

/* Negate the velocity triple, then republish. Both of $1CD00's
 * reflect arms do exactly this and then return 0. */
static void planehit_bounce(struct sis_marble_rec *rec)
{
    rec->h.vel_x.all = 0u - rec->h.vel_x.all;
    rec->h.vel_y.all = 0u - rec->h.vel_y.all;
    rec->h.unk_08.all = 0u - rec->h.unk_08.all;
    planehit_republish(rec);
}

/* `mem` IS GONE HERE TOO, and for the same one reason sis_pairswap's did:
 * it was a forward to sis_rspawn and nothing else in the body touched
 * it. $25BAE takes the record now. */
int sis_planehit(struct sis_marble_rec *rec, const struct sis_rec_head *drv,
             uint32_t flag, const struct sis_respawn *rsp)
{
    int16_t mid_x = cl_wrap((int)(int16_t)drv->pos_x.w.whole + 8);
    int16_t mid_y = cl_wrap((int)(int16_t)drv->pos_y.w.whole + 8);
    int16_t x1 = cl_wrap((int)mid_x - (int)(int16_t)at_u16(SIS_PUB_X_ADDR));
    int16_t y1 = cl_wrap((int)mid_y - (int)(int16_t)at_u16(SIS_PUB_Y_ADDR));
    int16_t z1 = cl_wrap((int)(int16_t)drv->ground.w.whole -
                          (int)(int16_t)at_u16(SIS_NORM_ADDR));
    int16_t x2 = cl_wrap((int)mid_x - (int)(int16_t)at_u16(SIS_SAVE_X_ADDR));
    int16_t y2 = cl_wrap((int)mid_y - (int)(int16_t)at_u16(SIS_SAVE_Y_ADDR));
    int16_t z2 = cl_wrap((int)(int16_t)drv->ground.w.whole -
                          (int)(int16_t)at_u16(SIS_SAVE_GND_ADDR));
    /* ONE POINTER PER GROUP, so the flag byte is an index into an
     * array of longs rather than a number to multiply by 4. $FF is
     * the no-group answer and returns before the read. */
    const uint8_t (*planetab)[4] =
        (const uint8_t (*)[4])SIS_AT(SIS_PLANETAB_ADDR);
    uint32_t plane_cur;

    if ((flag & 0xFFu) == 0xFFu)
        return 0;
    plane_cur = rd_be32(planetab[flag & 0xFFu]);
    for (;;) {
        const struct sis_plane_rec *p =
            (const struct sis_plane_rec *)(const void *)SIS_AT(plane_cur);
        int16_t word = (int16_t)p->nx;
        int e6 = 0;
        int in1;
        int in2;

        if (word > 0x800) {
            word = cl_wrap(word - 0x1000);
            e6 = 1;
        }
        in1 = cl_win(x1, (int8_t)p->x_lo, (int8_t)p->x_hi) &&
              cl_win(y1, (int8_t)p->y_lo, (int8_t)p->y_hi) &&
              cl_win(z1, (int8_t)p->z_lo, (int8_t)p->z_hi);
        in2 = cl_win(x2, (int8_t)p->x_lo, (int8_t)p->x_hi) &&
              cl_win(y2, (int8_t)p->y_lo, (int8_t)p->y_hi) &&
              cl_win(z2, (int8_t)p->z_lo, (int8_t)p->z_hi);
        if (in1 || in2) {
            /* Every factor is a 16-bit muls.w operand;
             * the sum wraps the low 32 bits like add.l. */
            int32_t side1 = cl_wrap32(
                cl_muls((int16_t)p->nz,
                         cl_wrap(z1 - (int)(int8_t)p->oz)) +
                cl_muls((int16_t)p->ny,
                         cl_wrap(y1 - (int)(int8_t)p->oy)) +
                cl_muls(word,
                         cl_wrap(x1 - (int)(int8_t)p->ox)));
            int32_t side2 = cl_wrap32(
                cl_muls((int16_t)p->nz,
                         cl_wrap(z2 - (int)(int8_t)p->oz)) +
                cl_muls((int16_t)p->ny,
                         cl_wrap(y2 - (int)(int8_t)p->oy)) +
                cl_muls(word,
                         cl_wrap(x2 - (int)(int8_t)p->ox)));
            int32_t mag1 = sis_abs32(side1);
            int32_t mag2 = sis_abs32(side2);

            if (mag1 < 0x400 || mag2 < 0x400 ||
                (((uint32_t)side1 ^ (uint32_t)side2) & 0x80000000u) != 0u) {
                if (mag2 >= 0x400) {
                    /* muls.w reads the low word of the
                     * shifted long. */
                    int16_t vx = (int16_t)(uint16_t)(uint32_t)
                        ((int32_t)rec->h.vel_x.all >> 7);
                    int16_t vy = (int16_t)(uint16_t)(uint32_t)
                        ((int32_t)rec->h.vel_y.all >> 7);
                    int16_t vz = (int16_t)(uint16_t)(uint32_t)
                        ((int32_t)rec->h.unk_08.all >> 7);
                    int32_t s = cl_wrap32(
                        cl_muls(vx, word) +
                        cl_muls(vy, (int16_t)p->ny) +
                        cl_muls(vz, (int16_t)p->nz));
                    int16_t sw;

                    sw = (int16_t)(uint16_t)(uint32_t)(s >> 8);
                    planehit_republish(rec);
                    rec->h.vel_x.all -= cl_muls(word, sw);
                    rec->h.vel_y.all = rec->h.vel_y.all -
                                cl_muls((int16_t)p->ny, sw);
                    rec->h.unk_08.all = rec->h.unk_08.all -
                                cl_muls((int16_t)p->nz, sw);
                } else if (rec->flag36 != 2) {
                    planehit_bounce(rec);
                    return 0;
                } else {
                    int32_t dd = sis_abs32(
                        cl_wrap32(rec->h.ground.all -
                                   rec->unk_2A.all));

                    if (dd <= 0x100000) {
                        planehit_bounce(rec);
                        return 0;
                    }
                    sis_diesound();
                    sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR,
                              0x46u);
                    if (cl_isplayer(rec)) {
                        rec->countdown = 0x64u;
                        /* `rsp` is $25BAE's; see sis_pairswap. */
                        sis_rspawn((struct sis_player_rec *)rec, 4,
                                   rsp);
                        return 1;
                    } else {
                        /* $15BD0 takes the live slot, not
                         * the $400684 velocity source. */
                        sis_killslot(&rec->h, 1, 1);
                        return 1;
                    }
                }
            }
        }
        plane_cur += 0x10u;
        if (e6)
            return 0;
    }
}

/* $29CCE continue set: slot +0x58 values that keep the
 * record loop going instead of breaking to the sound
 * tail and flag fold. */
static int prox_cont(uint8_t c)
{
    switch (c) {
    case 0x00:
    case 0x10:
    case 0x3B:
    case 0x17:
    case 0x18:
    case 0x32:
    case 0x33:
    case 0x34:
    case 0x35:
    case 0x36:
    case 0x37:
    case 0x2D:
    case 0x2E:
    case 0x38:
    case 0x39:
    case 0x3A:
    case 0x2F:
    case 0x30:
    case 0x31:
        return 1;
    default:
        return 0;
    }
}

/* $29CCE sound set: slot +0x58 values compared for the
 * $43/$44 tail sounds. */
static int prox_sndset(uint8_t c)
{
    switch (c) {
    case 0x10:
    case 0x17:
    case 0x18:
    case 0x32:
    case 0x33:
    case 0x34:
    case 0x35:
    case 0x36:
    case 0x37:
        return 1;
    default:
        return 0;
    }
}

/* $29CCE steering fold over adjusted words, matching
 * the $1BC88 metric and the divs.w quotients. The
 * divisor is never zero here (every site skips the
 * zero metric) and the quotients always fit: the
 * metric is at least 16 times the largest input
 * magnitude, so plain division matches the ROM. */
static void prox_steer(struct sis_marble_rec *marble, int dx,
                      int dy, int neg, int sh)
{
    uint16_t dist = cl_metric(cl_absw(dx), cl_absw(dy));
    int16_t step_x = 0;
    int16_t step_y = 0;

    if (dist != 0) {
        int32_t dvd0 =
            (int32_t)((uint32_t)(uint16_t)dx << 16u);
        int32_t dvd1 =
            (int32_t)((uint32_t)(uint16_t)dy << 16u);
        int32_t dvs = (int32_t)(int16_t)dist;

        if (neg) {
            dvd0 = (int32_t)(0u - (uint32_t)dvd0);
            dvd1 = (int32_t)(0u - (uint32_t)dvd1);
        }
        /* divs_w, NOT `/`. These are `divs.w` on the machine - a
         * 32-bit dividend over a 16-bit divisor, answering the low
         * word - and a C `/` on int32_t compiles to __udivsi3, which
         * `make audit` rejects outright and the cartridge has no libc
         * for. cpuops.h also carries the overflow contract: divs.w
         * leaves the destination ALONE when the quotient will not fit
         * a word, where `/` truncates. */
        step_x = divs_w(dvd0, (int16_t)dvs);
        step_y = divs_w(dvd1, (int16_t)dvs);
    }
    marble->h.vel_x.all += ((uint32_t)(int32_t)step_x << sh);
    marble->h.vel_y.all += ((uint32_t)(int32_t)step_y << sh);
}

/* $29CCE spawn-4 gate shared by the $0B/$0D inner arms:
 * plant $65 and run the full setup through $25BAE. */
static void prox_spawn4(struct sis_marble_rec *marble,
                       const struct sis_respawn *t)
{
    marble->countdown = 0x65u;
    sis_rspawn((struct sis_player_rec *)marble, 4, t);
}

void sis_proxwalk(struct sis_marble_rec *marble,
               const struct sis_proxwalk *d)
{
    /* `r` IS A FORWARD, NOT WIRING. Nothing in this routine reads a
     * field of it any more - the five display-block words, the two
     * reflect flags, the record array, the target table, the RNG
     * state and both script pointers are all absolutes now. It
     * survives because sis_rbab2, sis_rground, sis_ranim, prox_spawn4
     * and $1CD00 still take the respawn context, and it goes when
     * $25BAE does. */
    const struct sis_respawn *r = d->t.rsp;
    /* The shared prefix, for the fourteen calls that want a record of
     * any kind rather than a marble: sis_rbab2 five times, sis_rprox
     * three, sis_republish and sis_killslot. It is a member now, not a
     * cast, so this only saves repeating `&marble->h`. */
    struct sis_rec_head *hd = &marble->h;
    /* WHERE THE MARBLE IS, read once and compared against every record
     * the walk visits. pub_x and pub_y are its published position and
     * tile_x and tile_y the same position in eight-pixel cells, which
     * is why the arms compare a record's position shifted right by
     * three against them.
     *
     * norm IS A HEIGHT, in the units a record's ground field carries in
     * its high word: sis_pairswap takes `norm - cnd->h.ground.w.whole` as
     * its third axis at the top of this file, so the two are the same
     * quantity. That is what the eleven $3Fxx thresholds in the arms
     * below are - $3F40, $3F60, $3F74, $3F77, $3F80, $3F95, $3FA0,
     * $3FAF, $3FC3, $3FC4 and $3FE0, each arm gating on how high the
     * marble is before it will act. A marble resting on level 4 reads
     * $3F64, measured on the hang that $2AA5A fixed, so the whole
     * family sits just below $4000 and the spread is tens of units. */
    int16_t pub_x = (int16_t)at_u16(SIS_PUB_X_ADDR);
    int16_t pub_y = (int16_t)at_u16(SIS_PUB_Y_ADDR);
    int16_t norm = (int16_t)at_u16(SIS_NORM_ADDR);
    int16_t tile_x = (int16_t)at_u16(SIS_TILE_X_ADDR);
    int16_t tile_y = (int16_t)at_u16(SIS_TILE_Y_ADDR);
    /* PURPOSE NOT KNOWN, and the name says so. It is a long in the
     * display block that $2648C publishes into a record's ground, and
     * this routine compares its high word against $3FC3 in two arms,
     * so it is height-like - but nothing establishes what sets it. */
    int16_t unk_0c = (int16_t)at_u16(SIS_SAVE_GND_ADDR);
    /* The class byte on entry. Every arm overwrites it with the drive
     * record's flavor and the tail puts this back when none did. */
    uint8_t saved = marble->cls;
    /* THE DRIVE RECORDS ARE AN ARRAY, so index it. The ROM walks them
     * with `lea $400A9C,A2` and `adda.w #$56,A2` per turn, which is
     * this array stepped by one; the $56 is sizeof and the field
     * displacements are offsetof, both the compiler's business. The
     * records themselves are RAM, written as the game runs. */
    struct sis_drive_rec *drives =
        (struct sis_drive_rec *)(void *)SIS_AT(SIS_DRIVEREC_ADDR);
    uint32_t i;

    marble->cls = 0;
    for (i = 0; i < SIS_DRIVE_COUNT; i++) {
        struct sis_drive_rec *rec = &drives[i];
        int16_t rec_x;
        int16_t rec_y;
        int dx;
        int dy;
        int tile_dx;
        int tile_dy;

        /* ZERO IS DEAD, which every record walk in the game tests
         * first. */
        if (rec->h.status == 0)
            continue;
        /* HOW FAR THIS RECORD IS FROM THE MARBLE, twice over: in
         * pixels and in eight-pixel cells. Both go through cl_wrap
         * because the playfield wraps, so a record near one edge and a
         * marble near the other are neighbors and the raw subtraction
         * would call them a screen apart.
         *
         * The arms test these against literal boxes - -12 to 27 across
         * and -8 to 15 down in the $0B and $0D arms, -32 to -9 and 39
         * elsewhere - which are offsets in pixels from the record to
         * the marble, not absolute positions. The $0C arm takes its
         * box from the hammer's own animation frame instead, four
         * signed bytes at the current script entry. */
        rec_x = (int16_t)rec->h.pos_x.w.whole;
        rec_y = (int16_t)rec->h.pos_y.w.whole;
        dx = (int)cl_wrap((int)rec_x - (int)pub_x);
        dy = (int)cl_wrap((int)rec_y - (int)pub_y);
        tile_dx = (int)cl_wrap((rec_x >> 3) - (int)tile_x);
        tile_dy = (int)cl_wrap((rec_y >> 3) - (int)tile_y);
        /* +$1F SELECTS THE ARM, so the record's kind is what decides
         * what touching it does. $0C IS THE HAMMERS, established by
         * watching four of them go live on one frame of level 4 and
         * matching this arm's tail against $2AB36. The other flavors
         * are NOT identified: what $05 is remains unknown, only that
         * it bounces the marble and plays sound $42 inside a distance
         * of $38. Each arm ends by writing the flavor into
         * marble->cls, so that byte is the dispatcher's answer about
         * what the marble last touched. */
        switch (rec->flavor) {
        case 0x05: {
            uint16_t dist = cl_metric(cl_absw(dx), cl_absw(dy));

            if (dist < 0x38u) {
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
                at_putb(SIS_BOUNCE_X_ADDR, 1);
                sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            }
            break;
        }
        case 0x0A: {
            uint16_t st;

            /* THE RESTORE IS THE "STILL BEING HELD" ARM, and getting
             * that wrong froze the game on level 4 for ever. $29E24
             * through $29E3E are these four range tests and they come
             * FIRST, so the player's position is only ever put back
             * while the marble is within eight of the thing. $29E42
             * is the +$8 test. Then $29E52 branches to the restore at
             * $29F2C when the record's cursor is not at its head, and
             * $29E5A when its countdown has not run out - the two
             * ways of saying the suck is still in progress.
             *
             * WHAT STOOD HERE INSTEAD was `if (rec+$1A == 0) restore`
             * ahead of everything, and a mode test appears nowhere in
             * Atari's arm: get_xrefs_to $29F2C answers $29E52 and
             * $29E5A and nothing else. The vacuum's own script ends on
             * `opcode 3, operand 0`, which sets countdown 0 and mode
             * 0 deliberately, so that guard turned a finished vacuum
             * into a permanent, position-independent freeze - the
             * marble stopped integrating while its velocity carried on
             * being recomputed, which is how it showed up.
             *
             * AND THE TWO REAL TESTS WERE INVERTED, breaking out where
             * the ROM restores. With the invented guard gone they have
             * to restore, or the swallow below would run on a vacuum
             * that is mid-cycle. */
            if (dx < -8 || 8 <= dx || dy < -8 || 8 <= dy)
                break;
            if ((int32_t)marble->h.unk_08.all != 0)
                break;
            if (rec->frame_cur !=
                    rec->head ||
                (int16_t)rec->countdown != 0) {
                marble->h.pos_x.all = at_u32(SIS_SAVE_X_ADDR);
                marble->h.pos_y.all = at_u32(SIS_SAVE_Y_ADDR);
                break;
            }
            st = at_u16(SIS_RNG_ADDR);
            /* The player count, which reached here through `kill.cnt`
             * and is $400396 either way - `r->nslots` holds the same
             * cell. Named rather than wired now that struct sis_kill
             * is gone. */
            if (at_u16(SIS_NSLOTS_ADDR) == 2) {
                int id = 1 - (int)(int8_t)marble->h.index;
                /* THE OTHER PLAYER'S RECORD, and the entry is one.
                 * sis_extab_t1 is the immediate $1EFF6, and it holds
                 * the same four longs $24AC6 does: $400018, $4000FA,
                 * $4009A4 and $400A20. An id of 0 or 1 therefore picks
                 * a PLAYER record, so +$18 and +$58 are not offsets to
                 * compute, they are status in the shared head and cls,
                 * the byte saying what that marble last touched. $0A
                 * is the value $1706C guards against. */
                const uint8_t (*targets)[4] =
                    (const uint8_t (*)[4])SIS_AT(SIS_EXTAB_T1_ADDR);
                const struct sis_player_rec *other =
                    SIS_AS_CONST(struct sis_player_rec,
                                 rd_be32(targets[id]));

                if (other->h.status == 1 && other->cls == 0x0Au) {
                    sis_republish(hd);
                    marble->h.vel_y.all = 0;
                    marble->h.vel_x.all = 0;
                    break;
                }
            }
            marble->h.pos_x.all = rec->h.pos_x.all;
            marble->h.pos_y.all = rec->h.pos_y.all;
            marble->h.ground.all -= 0x30000u;
            marble->h.unk_08.all = 0xA0000u;
            {
                uint16_t r0 = sis_rand(&st, 0x2000u);
                uint16_t r1;

                marble->h.vel_x.all = (uint32_t)((int32_t)r0 - 0x1000);
                r1 = sis_rand(&st, 0xA000u);
                marble->h.vel_y.all = (uint32_t)(-0x25000 - (int32_t)r1);
            }
            at_put16(SIS_RNG_ADDR, st);
            marble->flag36 = 2;
            sis_diesound();
            marble->h.mode = 3;
            marble->cls = 0x0Au;
            marble->unk_59 = 0x0Fu;
            /* $2A4E8 plants `#$0001DB80` here - a ROM script pointer
             * the routine carries as an immediate, the way slots.c
             * already writes $20FAA as a literal. */
            rec->script_pc = 0x0001DB80u;
            sis_script(rec, &d->script);
            break;
        }
        case 0x0B: {
            if (rec->h.mode == 0)
                break;
            if (rec->head != 0x22016u)
                break;
            if (dx < -12 || 27 < dx || dy < -32 ||
                -9 < dy) {
                if (dx < -12 || 27 < dx || dy < -8 ||
                    15 < dy || 0x3FC4 <= norm)
                    break;
                int save_dx = (int)cl_wrap((int)rec_x -
                                        (int)(int16_t)at_u16(SIS_SAVE_X_ADDR));
                int save_dy = (int)cl_wrap((int)rec_y -
                                        (int)(int16_t)at_u16(SIS_SAVE_Y_ADDR));
                if (save_dx < -12 || 27 < save_dx || save_dy < -8 ||
                    15 < save_dy || 0x3FC3 < unk_0c) {
                    at_putb(SIS_BOUNCE_X_ADDR, 1);
                    at_putb(SIS_BOUNCE_Y_ADDR, 1);
                } else {
                    prox_spawn4(marble, r);
                }
                break;
            }
            if (dx < 0 || 15 < dx || dy < -15 ||
                -10 < dy) {
                prox_steer(marble, dx - 8, dy + 12, 0,
                          2);
                break;
            }
            marble->h.mode = 10;
            marble->countdown = 0x20u;
            marble->cls = rec->h.index;
            break;
        }
        case 0x0C: {
            /* THE CURSOR POINTS AT A FRAME POINTER, so there are two
             * reads to get here: the cursor's own value, then the long
             * it names. The frame is a struct, and the four box bytes
             * are members of it. */
            const struct sis_frame *frame = (const struct sis_frame *)
                SIS_AT(at_u32(rec->frame_cur));
            int x_hi;
            int y_hi;
            int x_lo;
            int y_lo;
            int save_dx;
            int save_dy;

            if (rec->h.mode == 0)
                break;
            x_hi = 3 - (int)frame->box_x;
            y_hi = 3 - (int)frame->box_y;
            x_lo = -((int)frame->box_x + (int)frame->box_w + 3);
            y_lo = -((int)frame->box_y + (int)frame->box_h + 3);
            /* NO BOUNCE ON THIS ONE, and that is the whole of a level-4
             * hang. The LIVE deltas falling outside the hammer's box
             * means the marble is not touching it, so the ROM goes to
             * the next record and nothing else: $2AA5A, $2AA62, $2AA6A
             * and $2AA72 are four branches to $2B072, the loop's own
             * continue, where the SECOND test's four at $2AA7C, $2AA88,
             * $2AA94 and $2AAA0 go to $2AB7A, the shared bounce setter.
             * Only the SAVED-position test bounces.
             *
             * Setting the flags here pins the marble for good. Four
             * hammers go live on one frame, each call lands in this arm,
             * and $29CCE's tail restores the position from $400684 and
             * $400688 and negates the velocity - so the position never
             * integrates again. $121B8 clears the pair three times a
             * frame and four records set it eight, which the clear
             * cannot win. Measured on tests/phosphor/movies at level 3:
             * the stock ROM writes the flags SIX times a frame with the
             * same four hammers live, all six of them $121B8's clears,
             * and its marble rolls past them. */
            if (dx < x_lo || x_hi <= dx || dy < y_lo ||
                y_hi <= dy) {
                break;
            }
            save_dx = (int)cl_wrap((int)rec_x -
                                (int)(int16_t)at_u16(SIS_SAVE_X_ADDR));
            save_dy = (int)cl_wrap((int)rec_y -
                                (int)(int16_t)at_u16(SIS_SAVE_Y_ADDR));
            if (save_dx < x_lo || x_hi <= save_dx || save_dy < y_lo ||
                y_hi <= save_dy) {
                at_putb(SIS_BOUNCE_X_ADDR, 1);
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
                break;
            }
            {
                int dx_mid = dx + 4;
                int dy_mid = dy + 4;
                uint16_t dist = cl_metric(cl_absw(dx_mid), cl_absw(dy_mid));
                int16_t step_x;
                int16_t step_y;

                if (dist == 0) {
                    step_x = 0x1000;
                    step_y = 0;
                } else {
                    int32_t dvd0 = (int32_t)(0u - ((uint32_t)(uint16_t)dx_mid
                                                  << 16u));
                    int32_t dvd1 = (int32_t)(0u - ((uint32_t)(uint16_t)dy_mid
                                                  << 16u));
                    int32_t dvs = (int32_t)(int16_t)dist;

                    /* divs.w again; see the pair above. */
                    step_x = divs_w(dvd0, (int16_t)dvs);
                    step_y = divs_w(dvd1, (int16_t)dvs);
                }
                marble->h.vel_x.all = (uint32_t)((int32_t)step_x << 6);
                marble->h.vel_y.all = (uint32_t)((int32_t)step_y << 6);
            }
            if (marble->h.mode != 1) {
                marble->unk_5F = 0;
                marble->unk_60 = 2;
                /* `#$00020FAA`, the other script immediate; slots.c
                 * plants the same long at the same +$5A. */
                marble->script = 0x00020FAAu;
                sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x39u);
            }
            marble->h.mode = 1;
            sis_ranim((struct sis_player_rec *)marble, 0, r);
            marble->countdown = 0x3Cu;
            marble->flag56 = 0;
            break;
        }
        case 0x0D: {
            if (rec->h.mode == 0)
                break;
            if (rec->head != 0x220A6u)
                break;
            if (dx < -32 || -9 < dx || dy < -12 ||
                27 < dy) {
                if (dx < -8 || 15 < dx || dy < -12 ||
                    27 < dy || 0x3FC4 <= norm)
                    break;
                int save_dx = (int)cl_wrap((int)rec_x -
                                        (int)(int16_t)at_u16(SIS_SAVE_X_ADDR));
                int save_dy = (int)cl_wrap((int)rec_y -
                                        (int)(int16_t)at_u16(SIS_SAVE_Y_ADDR));
                if (save_dx < -12 || 27 < save_dx || save_dy < -8 ||
                    15 < save_dy || 0x3FC3 < unk_0c) {
                    at_putb(SIS_BOUNCE_X_ADDR, 1);
                    at_putb(SIS_BOUNCE_Y_ADDR, 1);
                } else {
                    prox_spawn4(marble, r);
                }
                break;
            }
            if (dx < -15 || -10 < dx || dy < 0 ||
                15 < dy) {
                prox_steer(marble, dx + 12, dy - 8, 0,
                          2);
                break;
            }
            marble->h.mode = 10;
            marble->countdown = 0x20u;
            marble->cls = rec->h.index;
            break;
        }
        case 0x10:
            if (tile_dx < 0 || 15 < tile_dx || tile_dy < 0 || 13 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        /* THE ROM TESTS THESE BOUNDS TWICE AND SO DO WE, which
         * cppcheck reads as fourteen conditions that are always true.
         * It is right about every one: `tile_dx < -2 || 2 < tile_dx` breaks
         * first, so the `tile_dx <= 2` below cannot fail, and the dy and
         * dx arms have the same shape. The ROM emits both compares -
         * the gate is a range check and the arm re-tests one edge of
         * it - so dropping the redundant half would make the C read
         * better than the 68010 it came from, which is the one thing
         * this port does not do.
         *
         * A BLOCK RATHER THAN FOURTEEN COMMENTS because several of
         * the findings land on CONTINUATION lines of a wrapped
         * condition, where an inline suppression cannot be placed at
         * all. The span is this switch's range-checked arms and
         * nothing else.
         *
         * IT ONLY APPEARED WHEN THE FLAVOUR-$0A ARM LOST A BRANCH.
         * cppcheck gives up on value flow past a complexity bound and
         * had been giving up on sis_proxwalk; removing the invented mode
         * guard brought it under the bound, so these are pre-existing
         * and newly visible rather than new. */
        /* cppcheck-suppress-begin knownConditionTrueFalse */
        case 0x12: {
            int prox;
            int pick;
            int32_t gnd;

            if (tile_dx < -2 || 2 < tile_dx || tile_dy < -1 || 4 < tile_dy ||
                norm <= 0x3F40)
                break;
            if (tile_dx >= 0 && tile_dx <= 2 && tile_dy >= 0 &&
                tile_dy <= 3) {
                marble->cls = rec->flavor;
                marble->unk_59 = 0xFFu;
            }
            if (norm > 0x3F77 &&
                CL_CD00(marble, rec, 0) != 0)
                return;
            if (tile_dx < 0)
                break;
            if (norm >= 0x3F60) {
                marble->h.vel_y.all = 0;
                marble->h.vel_x.all = 0;
                break;
            }
            if (!cl_isplayer(marble)) {
                sis_killslot(hd, 1, 1);
                break;
            }
            marble->flag36 = 0;
            marble->unk_59 = 0x12u;
            marble->h.vel_x.all = 0x40000u;
            marble->h.vel_y.all = 0;
            prox = sis_rprox(hd, 0x20C, 0x264, 0x70);
            pick = prox != 0 ? 0x204 : 0x20C;
            marble->h.pos_x.all = (uint32_t)((int32_t)pick << 16);
            marble->h.pos_y.all = 0x2640000u;
            sis_rbab2(hd);
            gnd = sis_rground(0);
            marble->h.ground.all = (uint32_t)gnd;
            marble->cls = rec->flavor;
            marble->h.mode = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        case 0x13:
        case 0x14: {
            int prox;
            int pick;
            int32_t gnd;

            if (dx < -24 || 31 < dx || dy < -16 ||
                23 < dy)
                break;
            if (tile_dy != 0 || tile_dx < 0 || 2 < tile_dx) {
                if (CL_CD00(marble, rec, 2) != 0)
                    return;
                break;
            }
            marble->unk_59 = 0x12u;
            marble->h.vel_x.all = 0;
            marble->h.vel_y.all = 0x40000u;
            prox = sis_rprox(hd, 0x29C, 0x2E4, 0x70);
            pick = prox != 0 ? 0x2DC : 0x2E4;
            marble->h.pos_x.all = 0x29C0000u;
            marble->h.pos_y.all = (uint32_t)((int32_t)pick << 16);
            sis_rbab2(hd);
            gnd = sis_rground(0);
            marble->h.ground.all = (uint32_t)gnd;
            marble->cls = rec->flavor;
            marble->h.mode = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        case 0x15:
            if (dx < -24 || 39 < dx || dy < -24 ||
                39 < dy || 0x3F40 <= norm)
                break;
            if (CL_CD00(marble, rec, 1) != 0)
                return;
            break;
        case 0x16:
            if (dx < -16 || 31 < dx || dy < -16 ||
                23 < dy)
                break;
            if (CL_CD00(marble, rec, 3) != 0)
                return;
            break;
        case 0x17:
            if (tile_dx != 0 || tile_dy < -17 || 0 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x18:
            if (tile_dx < -17 || 0 < tile_dx || tile_dy != 0)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x1A: {
            int32_t p1 = (int32_t)marble->h.vel_y.all;

            if (dy < -7 || 31 < dy || dx < -11 ||
                -1 < dx)
                break;
            if (((dy >= -7 && dy <= -1) && p1 < 0) ||
                ((dy >= 25 && dy <= 31) && p1 > 0))
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
            at_putb(SIS_BOUNCE_X_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1B: {
            int32_t p0 = (int32_t)marble->h.vel_x.all;

            if (dx < -7 || 31 < dx || dy < -11 ||
                -1 < dy)
                break;
            if (((dx >= -7 && dx <= -1) && p0 < 0) ||
                ((dx >= 25 && dx <= 31) && p0 > 0))
                at_putb(SIS_BOUNCE_X_ADDR, 1);
            at_putb(SIS_BOUNCE_Y_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1C: {
            int32_t p0 = (int32_t)marble->h.vel_x.all;

            if (dx < -7 || 31 < dx || dy < -7 || 3 < dy)
                break;
            if (((dx >= -7 && dx <= -1) && p0 < 0) ||
                ((dx >= 25 && dx <= 31) && p0 > 0))
                at_putb(SIS_BOUNCE_X_ADDR, 1);
            at_putb(SIS_BOUNCE_Y_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1D: {
            int32_t p1 = (int32_t)marble->h.vel_y.all;

            if (dy < -7 || 31 < dy || dx < -7 || 3 < dx)
                break;
            if (((dy >= -7 && dy <= -1) && p1 < 0) ||
                ((dy >= 25 && dy <= 31) && p1 > 0))
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
            at_putb(SIS_BOUNCE_X_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1E: {
            int32_t p0 = (int32_t)marble->h.vel_x.all;

            if (dx < -11 || 93 < dx || dy < -13 ||
                -1 < dy)
                break;
            if (((dx >= -11 && dx <= -5) && p0 < 0) ||
                ((dx >= 87 && dx <= 93) && p0 > 0))
                at_putb(SIS_BOUNCE_X_ADDR, 1);
            at_putb(SIS_BOUNCE_Y_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1F: {
            int32_t p1 = (int32_t)marble->h.vel_y.all;

            if (dy < -11 || 83 < dy || dx < -13 ||
                -1 < dx)
                break;
            if (((dy >= -11 && dy <= -5) && p1 < 0) ||
                ((dy >= 77 && dy <= 83) && p1 > 0))
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
            at_putb(SIS_BOUNCE_X_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x20: {
            int prox;
            int pick;
            int32_t gnd;

            if (tile_dx < -2 || 2 < tile_dx || tile_dy < -1 || 4 < tile_dy ||
                norm <= 0x3F80)
                break;
            if (tile_dx >= 0 && tile_dx <= 2 && tile_dy >= 0 &&
                tile_dy <= 3) {
                marble->cls = rec->flavor;
                marble->unk_59 = 0xFFu;
            }
            if (norm > 0x3FAF &&
                CL_CD00(marble, rec, 0) != 0)
                return;
            if (tile_dx < 0)
                break;
            if (norm >= 0x3FA0) {
                marble->h.vel_y.all = 0;
                marble->h.vel_x.all = 0;
                break;
            }
            marble->flag36 = 0;
            marble->unk_59 = 0x12u;
            marble->h.vel_x.all = 0;
            marble->h.vel_y.all = 0xFFFC0000u;
            prox = sis_rprox(hd, 0x26C, 0x254, 0x70);
            pick = prox != 0 ? 0x25C : 0x254;
            marble->h.pos_x.all = 0x26C0000u;
            marble->h.pos_y.all = (uint32_t)((int32_t)pick << 16);
            sis_rbab2(hd);
            gnd = sis_rground(0);
            marble->h.ground.all = (uint32_t)gnd;
            marble->cls = rec->flavor;
            marble->h.mode = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        /* cppcheck-suppress-end knownConditionTrueFalse */
        case 0x21:
            if (tile_dx < -1 || 3 < tile_dx || tile_dy < -1 || 2 < tile_dy ||
                0x3F60 <= norm)
                break;
            if (CL_CD00(marble, rec, 4) != 0)
                return;
            break;
        case 0x22: {
            uint16_t st = at_u16(SIS_RNG_ADDR);
            uint16_t rr;
            int prox;
            int pick;
            int32_t gnd;

            if (tile_dx != 1 || tile_dy != 1)
                break;
            if (norm >= 0x3F95) {
                /* Faithful-dead: the independent cl_model.py
                 * d29_arm_22 reproduces this same dead nesting
                 * from the ROM, so the port keeps it. */
                // cppcheck-suppress oppositeInnerCondition
                if (norm == 0x3F74)
                    marble->h.ground.all += 0x20000u;
                marble->h.unk_08.all += 0x9000u;
                marble->h.vel_y.all = 0;
                marble->h.vel_x.all = 0;
                marble->flag36 = 2;
                break;
            }
            marble->flag36 = 0;
            marble->unk_59 = 0x12u;
            marble->h.vel_x.all = 0;
            marble->h.vel_y.all = 0xFFFC0000u;
            rr = sis_rand(&st, 2);
            at_put16(SIS_RNG_ADDR, st);
            if (rr == 0) {
                prox = sis_rprox(hd, 0x2AC, 0x2B0,
                                 0x70);
                pick = prox != 0 ? 0x2DC : 0x2AC;
            } else {
                prox = sis_rprox(hd, 0x2DC, 0x2B0,
                                 0x70);
                pick = prox != 0 ? 0x2AC : 0x2DC;
            }
            marble->h.pos_x.all = (uint32_t)((int32_t)pick << 16);
            marble->h.pos_y.all = 0x2B00000u;
            sis_rbab2(hd);
            gnd = sis_rground(0);
            marble->h.ground.all = (uint32_t)gnd;
            at_put32(SIS_SAVE_GND_ADDR, (uint32_t)gnd);
            marble->cls = rec->flavor;
            marble->h.mode = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x36u);
            break;
        }
        case 0x23:
        case 0x24:
            if (dx < -16 || 31 < dx || dy < -24 ||
                39 < dy)
                break;
            if (CL_CD00(marble, rec, 5) != 0)
                return;
            break;
        case 0x25: {
            uint16_t st = at_u16(SIS_RNG_ADDR);
            uint16_t rr;
            int prox;
            int pick;
            int32_t gnd;

            if (tile_dx < 0 || 1 < tile_dx || tile_dy < 0 || 1 < tile_dy ||
                0x3FE0 <= norm)
                break;
            marble->flag36 = 0;
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x46u);
            marble->unk_59 = 0x12u;
            marble->h.vel_x.all = 0x40000u;
            marble->h.vel_y.all = 0;
            rr = sis_rand(&st, 2);
            at_put16(SIS_RNG_ADDR, st);
            if (rr == 0) {
                prox = sis_rprox(hd, 0xF0, 0x140,
                                 0x70);
                pick = prox != 0 ? 0x100 : 0x140;
            } else {
                prox = sis_rprox(hd, 0xF0, 0x100,
                                 0x70);
                pick = prox != 0 ? 0x140 : 0x100;
            }
            marble->h.pos_x.all = 0xF00000u;
            marble->h.pos_y.all = (uint32_t)((int32_t)pick << 16);
            sis_rbab2(hd);
            gnd = sis_rground(0);
            marble->h.ground.all = (uint32_t)gnd;
            marble->cls = rec->flavor;
            marble->h.mode = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        case 0x26:
        case 0x27:
            if (dx < -24 || 39 < dx || dy < -24 ||
                39 < dy)
                break;
            if (CL_CD00(marble, rec, 6) != 0)
                return;
            break;
        case 0x2D:
            if (tile_dx < 0 || 19 < tile_dx || tile_dy < 0 || 13 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x2E:
            if (tile_dx < 0 || 1 < tile_dx || tile_dy < 0 || 2 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x2F:
            if (tile_dx < 0 || 9 < tile_dx || tile_dy < 0 || 19 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x30:
            if (tile_dx < 0 || 18 < tile_dx || tile_dy < 0 || 8 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x31:
            if (tile_dx < 0 || 1 < tile_dx || tile_dy < 0 || 5 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x32:
            if (tile_dx < 0 || 3 < tile_dx || tile_dy < 0 || 1 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x33:
            if (tile_dx < 0 || 1 < tile_dx || tile_dy < 0 || 3 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x34:
            if (tile_dx < 0 || 7 < tile_dx || tile_dy < 0 || 10 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x35:
            if (tile_dx < 0 || 2 < tile_dx || tile_dy < 0 || 7 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x36:
            if (tile_dx < 0 || 5 < tile_dx || tile_dy < 0 || 2 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x37:
            if (tile_dx < 0 || 1 < tile_dx || tile_dy < 0 || 2 < tile_dy)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x38:
            if (tile_dx < 0 || 19 < tile_dx || tile_dy < 0 || 13 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x39:
            if (tile_dx < 0 || 11 < tile_dx || tile_dy < 0 || 13 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x3A:
            if (tile_dx < 0 || 3 < tile_dx || tile_dy < 0 || 1 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        case 0x3B:
            if (tile_dx < 0 || 1 < tile_dx || tile_dy < 0 || 2 < tile_dy)
                break;
            if (rec->h.ground.all !=
                marble->h.ground.all)
                break;
            marble->cls = rec->flavor;
            marble->unk_59 = 0xFFu;
            break;
        default:
            break;
        }
        if (!prox_cont(marble->cls))
            break;
    }
    {
        uint8_t cur = marble->cls;

        if (prox_sndset(cur)) {
            if (!prox_sndset(saved))
                sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x43u);
        } else if (prox_sndset(saved)) {
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x44u);
        }
        if (at_b(SIS_BOUNCE_X_ADDR) != 0) {
            marble->h.pos_x.all = at_u32(SIS_SAVE_X_ADDR);
            marble->h.vel_x.all = (uint32_t)(0u - marble->h.vel_x.all);
        }
        if (at_b(SIS_BOUNCE_Y_ADDR) != 0) {
            marble->h.pos_y.all = at_u32(SIS_SAVE_Y_ADDR);
            marble->h.vel_y.all = (uint32_t)(0u - marble->h.vel_y.all);
        }
    }
}

int sis_gatehit(struct sis_marble_rec *rec)
{
    uint8_t i1 = (uint8_t)(at_u32(SIS_SAVE_X_ADDR) >> 19u);
    uint8_t i2 = (uint8_t)(at_u32(SIS_SAVE_Y_ADDR) >> 19u);
    struct sis_row_rec *row;
    uint32_t i;
    int found = 0;

    if (at_u16(SIS_LEVEL_ADDR) != 3 || at_b(SIS_RAM_760_ADDR) == 0)
        return 0;
    row = (struct sis_row_rec *)(void *)SIS_AT(CL_ROWREC);
    for (i = 0; i < CL_NROWREC; i++, row++) {
        if ((int16_t)row->timer != -1)
            continue;
        if ((uint8_t)at_u16(SIS_TILE_X_ADDR) != row->tile_x ||
            (uint8_t)at_u16(SIS_TILE_Y_ADDR) != row->tile_y)
            continue;
        rec->h.pos_x.all = at_u32(SIS_SAVE_X_ADDR);
        rec->h.pos_y.all = at_u32(SIS_SAVE_Y_ADDR);
        if (i1 == row->tile_x && i2 == row->tile_y &&
            (int16_t)row->height ==
                (int16_t)rec->h.ground.w.whole) {
            /* THE RNG STATE IS $4003A6, which $13A98 reads and writes
             * as an absolute - `move.w $004003A6.L,d0` and the store
             * comes back to the same cell. `randst` carried it. */
            uint16_t st = at_u16(SIS_RNG_ADDR);
            uint16_t r0 = sis_rand(&st, 2);
            uint16_t r1 = sis_rand(&st, 2);
            int32_t h0 = (int32_t)rec->h.vel_x.all >> 1;
            int32_t h1 = (int32_t)rec->h.vel_y.all >> 1;

            at_put16(SIS_RNG_ADDR, st);
            rec->h.unk_08.all = 0x70000u;
            rec->h.ground.all += 0xC0000u;
            rec->h.vel_x.all = (uint32_t)(r0 == 0 ? -0x6000 : 0x6000) +
                        (uint32_t)h0;
            rec->h.vel_y.all = (uint32_t)(r1 == 0 ? -0x6000 : 0x6000) +
                        (uint32_t)h1;
            rec->flag36 = 2;
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x45u);
        } else {
            int32_t dd = (int32_t)(int16_t)rec->h.ground.w.whole -
                         (int32_t)(int16_t)row->height;

            if (dd < 12) {
                rec->h.vel_x.all = 0u - rec->h.vel_x.all;
                rec->h.vel_y.all = 0u - rec->h.vel_y.all;
            }
        }
        found = 1;
    }
    return found;
}

void sis_velfold(struct sis_rec_head *rec, int mode)
{
    uint32_t u6 = rec->vel_x.all;
    uint32_t u3 = rec->vel_y.all;
    uint32_t dist;
    uint32_t u1;
    int16_t e0;
    int16_t e1;
    int32_t df;
    int32_t k;
    int32_t u3s;
    uint32_t dvs;
    uint32_t i4u;
    uint32_t i7u;
    int16_t scale_x;
    int16_t scale_y;
    int32_t vx;
    int32_t vy;

    if ((int32_t)u6 < 0)
        u6 = 0u - u6;
    if ((int32_t)u3 < 0)
        u3 = 0u - u3;
    if (u3 < u6) {
        uint32_t t = (uint32_t)(uint16_t)(u3 >> 3u);

        dist = u6 + t * 3u;
    } else {
        uint32_t t = (uint32_t)(uint16_t)(u6 >> 3u);

        dist = u3 + t * 3u;
    }
    u1 = (dist >> 15u) & 0xFu;
    /* $25EE4 AND $25EF6 BOTH REFERENCE $1EEF8 DIRECTLY, which the map
     * already carries as the rescale curve because $261BC reads the
     * same table. It arrived here as `d->eef8`, the ONE field of
     * struct sis_121b8's thirty-three that this routine ever read -
     * see the decline note that used to stand in board_rsp.c. */
    /* SIXTEEN WORDS, READ TWO AT A TIME, which is a table lookup with
     * the gap interpolated: u1 is the entry, k is the eighth of the
     * way between it and the next, and the result is e0 plus that
     * fraction of the step. The table is an array of words, so the
     * index is the index and the * 2 is the compiler's. */
    const uint8_t (*curve)[2] =
        (const uint8_t (*)[2])SIS_AT(SIS_RESCALE_CURVE_ADDR);

    e0 = (int16_t)rd_be16(curve[u1]);
    e1 = (int16_t)rd_be16(curve[u1 + 1u]);
    df = (int32_t)(int16_t)(e1 - e0);
    k = (int32_t)((dist >> 12u) & 0x7u);
    u3s = (int32_t)e0 + (df * k >> 3);
    u3 = (uint32_t)u3s;
    if (dist < 0x100u)
        dist = 0x100u;
    dvs = (dist >> 8u) & 0xFFFFu;
    if (dvs == 0u)
        return;
    if (mode == 2) {
        uint32_t t4 = u3 * 4u;

        if (t4 >= dist)
            i4u = 0;
        else
            i4u = dist - t4;
        i7u = i4u;
    } else if (mode == 3) {
        if (u3 >= dist)
            i7u = 0;
        else
            i7u = dist - u3;
        {
            uint32_t t5 = u3 + u3 * 4u;

            if (t5 >= dist)
                i4u = 0;
            else
                i4u = dist - t5;
        }
    } else if (mode == 4) {
        i4u = dist + (uint32_t)((int32_t)u3 >> 2);
        i7u = i4u;
    } else {
        if (u3 >= dist)
            i4u = 0;
        else
            i4u = dist - u3;
        i7u = i4u;
    }
    /* divu_w, NOT `/`, AND IT IS THE SAME THING THIS CODE SPELLED OUT.
     * $25F5A and $25F74 are `divu.w`, which answers the low word of
     * the quotient and leaves the DESTINATION UNCHANGED on overflow -
     * so the `q > 0xFFFF ? low word of the dividend : low word of the
     * quotient` dance here was divu.w's contract written longhand.
     * cpuops.h has it, and writing it as a C `/` on a uint32_t is
     * what made this 1.57x: GCC cannot prove the quotient fits a
     * word, so it emitted __udivsi3 twice. */
    scale_x = (int16_t)divu_w(i4u << 6u, (uint16_t)dvs);
    if (mode == 3)
        scale_y = (int16_t)divu_w(i7u << 6u, (uint16_t)dvs);
    else
        scale_y = scale_x;
    vx = (int32_t)(int16_t)(uint16_t)(rec->vel_x.all >> 8u);
    vy = (int32_t)(int16_t)(uint16_t)(rec->vel_y.all >> 8u);
    rec->vel_x.all = (uint32_t)(vx * (int32_t)scale_x >> 6);
    rec->vel_y.all = (uint32_t)(vy * (int32_t)scale_y >> 6);
}

/* NOT -O2: it makes this WORSE, 1.28x to 1.34x, measured. The win was
 * arithmetic width instead. The magnitude test used to read
 * `(uint16_t)(a < 0 ? -(int32_t)a : (int32_t)a)`, which promotes to
 * 32 bits and negates there; $25E02 and $25E1A are `tst.w` and
 * `neg.w`, so the whole comparison belongs in a word. 1.28x to 1.19x,
 * 427 cycles to 399 against the ROM's 333. The remaining 66 are the
 * three absolute accesses a C function makes where the ROM's are
 * inline, and are not worth more than this note. */
void sis_slopepush(struct sis_rec_head *rec)
{
    int16_t a = (int16_t)at_u16(SIS_GDELTA_0_ADDR);
    int16_t b = (int16_t)at_u16(SIS_GDELTA_1_ADDR);
    uint16_t ma = (uint16_t)(a < 0 ? (uint16_t)(0u - (uint16_t)a)
                                   : (uint16_t)a);
    uint16_t mb = (uint16_t)(b < 0 ? (uint16_t)(0u - (uint16_t)b)
                                   : (uint16_t)b);
    int32_t da;
    int32_t db;

    if (ma > 11u)
        a = (int16_t)(uint16_t)((uint16_t)a << 2);
    if (mb > 11u)
        b = (int16_t)(uint16_t)((uint16_t)b << 2);
    at_put16(SIS_GDELTA_0_ADDR, (uint16_t)a);
    at_put16(SIS_GDELTA_1_ADDR, (uint16_t)b);
    da = (int32_t)a << 11;
    db = (int32_t)b << 11;
    /* THE LEVEL PICKS THE SIGN, which is the whole branch: level 4
     * ADDS the impulse and every other level subtracts it. A fixture
     * that drives one level cannot see the other. */
    if (at_u16(SIS_LEVEL_ADDR) == 4) {
        rec->vel_x.all += (uint32_t)da;
        rec->vel_y.all += (uint32_t)db;
    } else {
        rec->vel_x.all -= (uint32_t)da;
        rec->vel_y.all -= (uint32_t)db;
    }
}

/* And `mem` goes from this one as well: one forward to sis_rspawn. */
int sis_acidhit(struct sis_marble_rec *rec,
              const struct sis_respawn *rsp)
{
    uint16_t lvl = at_u16(SIS_LEVEL_ADDR);
    struct sis_acid_rec *a;
    uint32_t i;
    int16_t gx;
    int16_t gy;
    uint8_t stb = 0;

    if (lvl != 2 && lvl != 5)
        return 0;
    gx = (int16_t)((int16_t)at_u16(SIS_PUB_X_ADDR) - 3);
    gy = (int16_t)((int16_t)at_u16(SIS_PUB_Y_ADDR) - 3);
    a = (struct sis_acid_rec *)(void *)SIS_AT(CL_ACIDREC);
    for (i = 0; i < CL_NACIDREC; i++, a++) {
        if (a->h.status == 0)
            continue;
        {
            uint32_t q = at_u32(a->seq_cur);
            int16_t off_x;
            int16_t off_y;
            int16_t ext_x;
            int16_t ext_y;
            int left;
            int top;
            int right;
            int bottom;

            if (q == 0xFFFFFFFFu) {
                off_x = -2;
                off_y = -2;
                ext_x = 12;
                ext_y = 12;
            } else {
                const struct sis_frame *frame =
                    (const struct sis_frame *)SIS_AT(q);

                off_x = (int16_t)frame->box_x;
                off_y = (int16_t)frame->box_y;
                ext_x = (int16_t)frame->box_w;
                ext_y = (int16_t)frame->box_h;
            }
            left = (int)off_x + (int)(int16_t)a->h.pos_x.w.whole;
            right = left + (int)ext_x;
            top = (int)off_y + (int)(int16_t)a->h.pos_y.w.whole;
            bottom = top + (int)ext_y;
            stb = (uint8_t)(((uint32_t)right & 0xFFFFu) & 0xFFu);
            if (((int16_t)left <= gx && gx <= (int16_t)right) ||
                ((int16_t)left <= (int16_t)(gx + 6) &&
                 (int16_t)(gx + 6) <= (int16_t)right)) {
                if ((((int16_t)top <= gy && gy <= (int16_t)bottom) ||
                     ((int16_t)top <= (int16_t)(gy + 6) &&
                      (int16_t)(gy + 6) <= (int16_t)bottom))) {
                    /* `rsp` is $25BAE's; see sis_pairswap. */
                    sis_rspawn((struct sis_player_rec *)rec, 9, rsp);
                    sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR,
                              0x5Eu);
                    rec->cls = a->h.index;
                    a->limit = 0x1Cu;
                    return 1;
                }
            }
        }
    }
    return (int)(int8_t)stb;
}

/* ---- $121B8: the per-frame marble shell ----
 *
 * THIS WAS src/w121b8.c, a 289-line TU holding one routine, named for
 * a worker prefix and a hex address. It assembles the per-frame marble
 * worker from the $29CCE dispatcher plus the
 * $1881C/$25E7C/$25DF6/$175C8/$1B9CC leaves; scope is the shell and its
 * dispatch only, with leaf behavior covered by the leaf tests.
 *
 * It belongs here: struct sis_121b8 and the prototype are both declared
 * in collide.h, sis_proxwalk is the callee it spends most of its time
 * in, and this file already included every header the shell needed. */

/* THE SAME THREE DISPLAY-BLOCK FIELDS struct sis_rsp_fwd used to hand
 * over. $400684, $400688 and $40068C are the block's own save_x,
 * save_y and unk_0C at outer +$1A, +$1E and +$22; this file reached
 * them through `CL_SAVE_X` and friends, which the board left zeroed.
 * See the note on struct sis_rsp_fwd in t6g.h. */
#define CL_SAVE_X (SIS_SAVE_X_ADDR)
#define CL_SAVE_Y (SIS_SAVE_Y_ADDR)
#define CL_UNK_0C (SIS_SAVE_GND_ADDR)

/* $121B8 primary test: the two player slots at the
 * respawn base. */
static int shell_primary(uint32_t slot, const struct sis_rsp_fwd *t)
{
    return slot == t->rsp->base0 || slot == t->rsp->base0 + 0xE2u;
}

/* $121B8 mode character: the slot +0x58 byte to a
 * $25E7C mode, or -1 to skip the fold. */
static int shell_mode(uint8_t c)
{
    switch (c) {
    case 0x2Du: case 0x2Eu: case 0x3Bu:
        return 2;
    case 0x38u: case 0x39u: case 0x3Au:
        return 4;
    case 0x2Fu: case 0x30u: case 0x31u:
        return 3;
    case 0x10u: case 0x17u: case 0x18u:
    case 0x32u: case 0x33u: case 0x34u:
    case 0x35u: case 0x36u: case 0x37u:
        return -1;
    default:
        return 0;
    }
}

void sis_121b8(uint32_t slot, const struct sis_121b8 *d)
{
    const struct sis_respawn *r = d->t.rsp;
    /* THE RECORD, ONCE. Seventeen call sites in this routine cast
     * `mem + slot` to the shared prefix - sis_rbab2 nine times, then
     * sis_killslot twice, sis_swapvel, sis_bounce, sis_tilt,
     * sis_velfold and sis_slopepush - and spelling the cast at each of
     * them said nothing the first one did not. The kind-specific
     * calls below keep their own casts because they want a kind:
     * sis_pairswap and sis_acidhit a marble record, sis_support a
     * player. */
    struct sis_rec_head *hd = (struct sis_rec_head *)(void *)(SIS_AT(slot));
    /* The $400666/$400668 retarget flags, as pointers rather
     * than offsets. The shell clears them four times and folds
     * them three, and each of those ten accesses through an
     * offset in the struct is a load of the offset plus an
     * indexed byte op: eight bytes where a held pointer is
     * two. */
    uint8_t *f666 = SIS_AT(SIS_BOUNCE_X_ADDR);
    uint8_t *f668 = SIS_AT(SIS_BOUNCE_Y_ADDR);
    int primary;
    int32_t ground;
    int16_t svar;

    at_put32(CL_SAVE_X, at_u32(slot + 0x0Cu));
    at_put32(CL_SAVE_Y, at_u32(slot + 0x10u));
    at_put32(CL_UNK_0C, at_u32(slot + 0x14u));
    at_put16(d->g69a, (uint16_t)((int32_t)at_u32(CL_SAVE_X) >> 19));
    at_put16(d->g69c, (uint16_t)((int32_t)at_u32(CL_SAVE_Y) >> 19));
    at_put16(r->g696, 0xFFFFu);
    at_put16(r->g698, 0xFFFFu);
    primary = shell_primary(slot, &d->t);
    sis_rbab2(hd);
    ground = sis_rground(0);
    if (cl_wrap32((uint32_t)ground - at_u32(slot + 0x14u)) >
        0x100000) {
        if (primary) {
            sis_diesound();
            sis_sound(r->dis, r->latch, 0x46u);
            *SIS_AT(slot + 0x57u) = 0x65u;
            sis_rspawn((struct sis_player_rec *)(void *)(SIS_AT(slot)), 4, r);
        } else {
            /* 1, 1 FROM THE ROM, not from the old context. $12294 and
             * $126DE both push `pea $0001` twice before the jsr to
             * $15BD0, so both of this routine's kills clear AND grant.
             * The shell's `kil` had nobody wiring clear or grant, so on
             * the board they were zero and this kill did neither - the
             * host fixture set them to 1 and was right. */
            sis_killslot(hd, 1, 1);
        }
        return;
    }
    at_put32(slot + 0x0Cu, at_u32(slot + 0x0Cu) + at_u32(slot));
    at_put32(slot + 0x10u, at_u32(slot + 0x10u) + at_u32(slot + 4u));
    at_put32(slot + 0x14u, at_u32(slot + 0x14u) + at_u32(slot + 8u));
    sis_rbab2(hd);
    sis_supflags();
    svar = cl_wrap((int)at_s16(r->g692) -
                    (int)at_s16(r->g690) + 0x88);
    if ((svar < 4 && (int32_t)at_u32(slot + 4u) < (int32_t)at_u32(slot)) ||
        (svar > 0x11C && (int32_t)at_u32(slot) < (int32_t)at_u32(slot + 4u))) {
        uint32_t sum = at_u32(slot) + at_u32(slot + 4u);
        int32_t avg = (int32_t)sum >> 1;

        sis_swapvel(hd);
        at_put32(slot + 0x0Cu, at_u32(CL_SAVE_X));
        at_put32(slot + 0x10u, at_u32(CL_SAVE_Y));
        at_put32(slot + 0x0Cu, at_u32(slot + 0x0Cu) + (uint32_t)avg);
        at_put32(slot + 0x10u, at_u32(slot + 0x10u) + (uint32_t)avg);
        sis_rbab2(hd);
    }
    *f666 = 0;
    *f668 = 0;
    sis_bounce(hd);
    /* sis_bounce sets these two through its own mem pointer,
     * which is why they are cleared first and read here;
     * cppcheck's value flow does not follow the aliasing and
     * calls the cleared value the only one. Same below. */
    // cppcheck-suppress knownConditionTrueFalse
    if (*f666 != 0 || *f668 != 0)
        sis_rbab2(hd);
    *f666 = 0;
    *f668 = 0;
    /* $121B8 still carries a bare slot of its own; the cast is the seam
     * until it takes the record too. */
    sis_proxwalk((struct sis_marble_rec *)(void *)(SIS_AT(slot)), &d->w29);
    if (at_b(slot + 0x58u) == 0x0Au || at_b(slot + 0x1Au) == 4)
        return;
    // cppcheck-suppress knownConditionTrueFalse
    if (*f666 != 0 || *f668 != 0)
        sis_rbab2(hd);
    *f666 = 0;
    *f668 = 0;
    if (sis_pairswap((struct sis_marble_rec *)(void *)(SIS_AT(slot)),
                 d->t.rsp) != 0)
        sis_rbab2(hd);
    if (primary) {
        if (sis_caught((struct sis_player_rec *)(void *)(SIS_AT(slot))) != 0)
            sis_rbab2(hd);
        if (sis_acidhit((struct sis_marble_rec *)(void *)(SIS_AT(slot)),
                      d->t.rsp) != 0)
            sis_rbab2(hd);
        if (sis_gatehit((struct sis_marble_rec *)(void *)(SIS_AT(slot))) != 0)
            sis_rbab2(hd);
        sis_snatch((struct sis_player_rec *)(void *)(SIS_AT(slot)));
        sis_holes((struct sis_player_rec *)(void *)(SIS_AT(slot)));
        if (at_b(slot + 0x1Au) == 0x0Bu)
            return;
        sis_text(slot, &d->txt);
    }
    {
        int32_t g2;
        int32_t dz;

        /* GROUND IS THE ARGUMENT NOW, as $16102 takes it. It was
         * the one context member this had to refill per call, and
         * the context itself is gone: sis_support names its four
         * cells directly, so there is nothing left to copy. */
        g2 = sis_rground(0);
        sis_support((struct sis_player_rec *)(void *)(SIS_AT(slot)), g2);
        dz = sis_abs32(cl_wrap32(at_u32(slot + 0x14u) -
                                  at_u32(CL_UNK_0C)));
        if (dz > 0x80000 && at_b(slot + 0x58u) == 0 &&
            (int32_t)at_u32(slot + 8u) < 1) {
            *SIS_AT(slot + 0x36u) = 2;
            at_put16(slot + 0x2Eu, at_u16(r->g696));
            at_put16(slot + 0x30u, at_u16(r->g698));
            at_put32(slot + 8u, 0xFFFFA000u);
            sis_sound(r->dis, r->latch, 0x45u);
        }
        if (at_b(slot + 0x36u) == 2) {
            if (cl_wrap32((uint32_t)g2 -
                           at_u32(slot + 0x14u)) < 0) {
                int32_t dd = cl_wrap32(at_u32(slot + 0x2Au) -
                                        at_u32(slot + 0x14u));

                if (dd > 0x800000) {
                    if (primary) {
                        sis_diesound();
                        sis_sound(r->dis, r->latch, 0x46u);
                        *SIS_AT(slot + 0x57u) = 0x64u;
                        sis_rspawn((struct sis_player_rec *)(void *)(SIS_AT(slot)), 4, r);
                    } else {
                        /* 1, 1, as at the sibling call above: $126DE
                         * pushes `pea $0001` twice too. */
                        sis_killslot(hd, 1, 1);
                    }
                    return;
                }
            } else {
                int32_t dd = sis_abs32(
                    cl_wrap32(at_u32(slot + 0x2Au) -
                               (uint32_t)g2));
                int16_t w;

                *SIS_AT(slot + 0x36u) = 0;
                at_put32(slot + 8u, 0);
                at_put32(slot + 0x14u, (uint32_t)g2);
                w = (int16_t)(uint16_t)((uint32_t)dd >> 15u);
                sis_ranim((struct sis_player_rec *)(void *)(SIS_AT(slot)),
                          (int32_t)w, r);
                sis_sound(r->dis, r->latch, 0x46u);
                sis_sound(r->dis, r->latch, 0x5Du);
                if (at_u16(SIS_LEVEL_ADDR) == 3 &&
                    at_b(slot + 0x1Bu) == 4)
                    sis_sound(r->dis, r->latch, 0x10u);
                if (at_u16(SIS_LEVEL_ADDR) == 0) {
                    int cls = (int)(int8_t)at_b(slot + 0x1Bu);

                    if (cls == 1 || cls == 2 || cls == 3) {
                        int bvar = (int)(int8_t)(uint8_t)(at_b(slot +
                                                             0x19u) +
                                                         1u);
                        int16_t s6 = -1;

                        if (((int)(int8_t)at_b(d->ba3ba) & bvar) == 0) {
                            uint32_t rec;

                            *SIS_AT(d->ba3ba) =
                                (uint8_t)((uint8_t)at_b(d->ba3ba) |
                                          (uint8_t)bvar);
                            rec = d->hud98c +
                                  (uint32_t)((int32_t)(int8_t)at_b(slot +
                                                                 0x19u) *
                                             12);
                            if (cls == 1)
                                s6 = cl_wrap((int)at_s16(r->g692) -
                                              0x1E8);
                            else if (cls == 2)
                                s6 = cl_wrap((int)at_s16(r->g692) -
                                              0x238);
                            else
                                s6 = cl_wrap((int)at_s16(r->g690) -
                                              0x210);
                            at_put16(rec, at_u16(r->g690));
                            at_put16(rec + 2u, at_u16(r->g692));
                            at_put16(rec + 4u, at_u16(r->g694));
                            *SIS_AT(rec + 10u) = 0;
                            if (cls == 3)
                                *SIS_AT(rec + 10u) = 1;
                            sis_textpos((struct sis_hud_rec *)SIS_AT(rec));
                            sis_spawnrec(0x2A,
                                         (int)(int8_t)at_b(slot + 0x19u));
                        }
                        if (s6 >= 0)
                            s6 = (int16_t)((uint16_t)s6 >> 2u);
                        s6 = cl_wrap((int)s6 + 7);
                        if (s6 > 0x0D)
                            s6 = 0x0D;
                        if (s6 > 6)
                            sis_award((struct sis_player_rec *)(void *)(SIS_AT(slot)),
                                      (unsigned int)s6);
                    }
                }
            }
        } else if (at_b(slot + 0x36u) == 0) {
            at_put32(slot + 0x14u, (uint32_t)g2);
        }
    }
    sis_rscroll((struct sis_scroll_rec *)hd, 0);
    if (primary && at_b(slot + 0x1Au) != 1 && at_b(slot + 0x1Au) != 5)
        sis_orient((struct sis_player_rec *)(void *)(SIS_AT(slot)));
    /* A DEAD COPY STOOD HERE. It copied `d->sst` into a local, handed
     * the local to sis_gate, and threw the result away - so the
     * shell's own copy was updated by nothing and read by nothing.
     * struct sis_sstate is gone and sis_gate keeps the state in the
     * two RAM cells the ROM uses. */
    sis_gate((struct sis_rec_head *)(void *)(SIS_AT(slot)), primary, d->sgt);
    sis_tilt(hd);
    if (at_b(slot + 0x36u) == 0) {
        int mc = shell_mode(at_b(slot + 0x58u));

        if (mc >= 0)
            sis_velfold(hd, mc);
        if (primary && at_u16(d->state390) != 1)
            sis_slopepush(hd);
    }
}
