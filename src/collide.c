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
 * sis_rsp_fwd was zero-initialised and every `CL_SAVE_X` on the board read
 * address 0. Collapsing the struct does not just remove indirection -
 * it replaces a zero with the address the ROM uses.
 *
 * The first three are the DISPLAY BLOCK's own fields rather than
 * loose cells: $400684, $400688 and $40068C are outer +$1A, +$1E and
 * +$22, which records.h already names save_x, save_y and unk_0C. */
#define CL_SAVE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_x))
#define CL_SAVE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_y))
#define CL_UNK_0C (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.unk_0C))
/* AND THE PUBLISHED TRIPLE, the same block three fields along:
 * $400690, $400692 and $400694 are outer +$26, +$28 and +$2A, which
 * records.h names pub_x, pub_y and norm. $1BC88 reads all three as
 * absolutes at $1BC8A..$1BC96, so the `pub_x`, `pub_y` and `norm` the
 * port was handed were its own reads. */
#define CL_PUB_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x))
#define CL_PUB_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y))
#define CL_NORM (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.norm))

/* THE SEVEN TYPE-$0E RECORDS, which $175C8 holds as the flat literal
 * $401482 and strides by $42. They are NOT their own map cell and
 * cannot be: they live inside sis_cells, which memmap.py says at
 * length - $56 x 25 of drive records from the base, then the four
 * Marble Munchers on a $60 stride at +$866, and $866 + 4 * $60 is
 * $9E6. rom3.c already spells $401302 as SIS_CELLS_ADDR + $866 for
 * exactly this reason.
 *
 * sis_extab_t0e, the ROM pointer table at $1F07A, is the independent
 * witness for both ends: seven pointers, "$401482 through $40160E on
 * a $42 stride". $42 is sizeof(struct sis_acid_rec), which records.h
 * asserts, so this is an array and not a stride. */
#define CL_ACIDREC (SIS_CELLS_ADDR + 0x9E6u)
#define CL_NACIDREC 7u

/* THE $10 ROW RECORDS, inside the same block at +$BB4 - memmap.py
 * names that offset where it lists the seven arrays - and $1881C
 * holds $401650 as a flat literal and strides by $10, which is
 * sizeof(struct sis_row_rec). The count is $24.
 *
 * AND THE TWO TILE BYTES: $400697 and $400699 are the LOW BYTES of
 * the display block's tile_x and tile_y words at outer +$2C and +$2E.
 * $1881C reads them as bytes - `DAT_00400697`, not a word - which is
 * what a tile index fits in; $29CCE reads the same two cells as whole
 * words. The `g697` and `g699` the port was handed were these. */
#define CL_ROWREC (SIS_CELLS_ADDR + 0xBB4u)
#define CL_NROWREC 0x24u
#define CL_TILE_X_LO \
    (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x) + 1u)
#define CL_TILE_Y_LO \
    (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y) + 1u)

/* AND THE GROUND-DELTA PAIR, which is the same block again: $4006A4
 * and $4006A6 are outer +$3A and +$3C, which are pub +$24 and +$26 -
 * gdelta_0 and gdelta_1. memmap.py already said these two "fall
 * INSIDE sis_dispblock" when it described $28468's accumulators, so
 * the `g6a4` and `g6a6` the port was handed were fields all along.
 * The pub.slope assert at outer +$38 is the corroborating anchor. */
#define CL_GDELTA_0 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.gdelta_0))
#define CL_GDELTA_1 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.gdelta_1))

/* The tile pair as WHOLE WORDS. $29CCE reads $400696 and $400698 the
 * wide way and compares them against a position shifted right by 3;
 * $1881C reads the low byte of each. Same two cells, two widths, and
 * both are in the ROM's own instructions. */
#define CL_TILE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x))
#define CL_TILE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y))

/* THE 25 DRIVE RECORDS AT THE BASE OF sis_cells, which $29CCE holds
 * as `&DAT_00400a9c` and strides by $56 - sizeof(struct
 * sis_drive_rec), which records.h asserts. memmap.py's note on
 * sis_cells lists this as the first of the seven record arrays. */
#define CL_NDRIVEREC 0x19u

void sis_2648c(struct sis_rec_head *rec)
{
    wr_be32(rec->pos_x, at_u32(CL_SAVE_X));
    wr_be32(rec->pos_y, at_u32(CL_SAVE_Y));
    wr_be32(rec->ground, at_u32(CL_UNK_0C));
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
static int32_t cl_step(const uint8_t vel[4], const uint8_t a_pos[4],
                        const uint8_t b_pos[4], int differ)
{
    uint16_t w = rd_be16(vel);
    int32_t mag;

    w = (uint16_t)(w >= 0x8000u ? 0x10000u - w : w);
    mag = (int32_t)(int8_t)*SIS_AT(SIS_PROXVEL_ADDR + w) << 12;
    if (differ)
        mag *= 4;
    if ((int32_t)rd_be32(a_pos) > (int32_t)rd_be32(b_pos))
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
int sis_bc88(struct sis_marble_rec *rec,
             const struct sis_respawn *rsp)
{
    uint16_t lvl = at_u16(SIS_LEVEL_ADDR);
    unsigned int n = (lvl == 1 || lvl == 3 || lvl == 5) ? 4u : 2u;
    int16_t pub_x = (int16_t)at_u16(CL_PUB_X);
    int16_t pub_y = (int16_t)at_u16(CL_PUB_Y);
    int16_t norm = (int16_t)at_u16(CL_NORM);
    int d3 = cl_isplayer(rec);
    int found = 0;
    unsigned int i;

    for (i = 0; i < n; i++) {
        /* A POINTER TABLE, NOT A STRIDE. $24AC6 holds exactly four
         * longs - $400018, $4000FA, $4009A4 and $400A20 - so the two
         * player records and the two marble records, read off the ROM.
         * That mix is why the routine tests identity against the
         * player bases rather than carrying a kind flag. */
        struct sis_marble_rec *cnd = (struct sis_marble_rec *)
            SIS_AT(at_u32(SIS_PROXRECS_ADDR + i * 4u));
        int16_t dx;
        int16_t dy;
        int16_t dz;
        int d2;
        int32_t d0;
        int32_t d1;

        if (cnd == rec)
            continue;
        if (cnd->h.status != 1)
            continue;
        dx = cl_wrap((int)pub_x - (int)(int16_t)rd_be16(cnd->h.pos_x));
        dy = cl_wrap((int)pub_y - (int)(int16_t)rd_be16(cnd->h.pos_y));
        dz = cl_wrap((int)norm - (int)(int16_t)rd_be16(cnd->h.ground));
        if (dx < -7 || dx > 7)
            continue;
        if (dy < -7 || dy > 7)
            continue;
        if (dz < -14 || dz > 14)
            continue;
        if (cnd->h.mode == 4 || cnd->h.mode == 2 || cnd->h.mode == 0xBu)
            continue;
        if (rec->flag58 == 0xAu)
            continue;
        if (cl_metric((uint16_t)(dx < 0 ? -dx : dx),
                       (uint16_t)(dy < 0 ? -dy : dy)) >= 0x70u)
            continue;
        found = 1;
        d2 = cl_isplayer(cnd);
        wr_be32(rec->h.pos_x, at_u32(CL_SAVE_X));
        wr_be32(rec->h.pos_y, at_u32(CL_SAVE_Y));
        wr_be32(rec->h.ground, at_u32(CL_UNK_0C));
        {
            uint32_t s0 = rd_be32(rec->h.vel_x);
            uint32_t s4 = rd_be32(rec->h.vel_y);

            wr_be32(rec->h.vel_x, rd_be32(cnd->h.vel_x));
            wr_be32(rec->h.vel_y, rd_be32(cnd->h.vel_y));
            wr_be32(cnd->h.vel_x, s0);
            wr_be32(cnd->h.vel_y, s4);
        }
        d0 = cl_step(rec->h.vel_x, rec->h.pos_x, cnd->h.pos_x, d3 != d2);
        wr_be32(rec->h.vel_x, rd_be32(rec->h.vel_x) - (uint32_t)d0);
        d1 = cl_step(rec->h.vel_y, rec->h.pos_y, cnd->h.pos_y, d3 != d2);
        wr_be32(rec->h.vel_y, rd_be32(rec->h.vel_y) - (uint32_t)d1);
        d0 = cl_step(cnd->h.vel_x, rec->h.pos_x, cnd->h.pos_x, d3 != d2);
        wr_be32(cnd->h.vel_x, rd_be32(cnd->h.vel_x) + (uint32_t)d0);
        d1 = cl_step(cnd->h.vel_y, rec->h.pos_y, cnd->h.pos_y, d3 != d2);
        wr_be32(cnd->h.vel_y, rd_be32(cnd->h.vel_y) + (uint32_t)d1);
        if (!d3) {
            if ((int16_t)rd_be16(rec->word6C) == -1)
                wr_be16(rec->word6C, 0x96u);
            rec->h.mode = 0x24u;
            rec->flag56 = (uint8_t)(rec->flag56 + 0x14u);
            sis_retarget(rec);
        }
        if (!d2) {
            if ((int16_t)rd_be16(cnd->word6C) == -1)
                wr_be16(cnd->word6C, 0x96u);
            cnd->h.mode = 0x24u;
            cnd->flag56 = (uint8_t)(cnd->flag56 + 0x14u);
            sis_retarget(cnd);
        }
        if (!d3 || !d2)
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
        if (!d2) {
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
 * arrives AS the record, so its head is a member rather than a cast;
 * the marble side is still an address, which goes when the routine
 * takes its own record instead of a slot. */
#define CL_CD00(off, drv, idx) \
    sis_cd00((struct sis_marble_rec *)(SIS_AT((off))), \
             &(drv)->h, (idx), d->t.rsp)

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
static void cd00_republish(struct sis_marble_rec *rec)
{
    wr_be32(rec->h.pos_x, at_u32(CL_SAVE_X));
    wr_be32(rec->h.pos_y, at_u32(CL_SAVE_Y));
    wr_be32(rec->h.ground, at_u32(CL_UNK_0C));
}

/* Negate the velocity triple, then republish. Both of $1CD00's
 * reflect arms do exactly this and then return 0. */
static void cd00_bounce(struct sis_marble_rec *rec)
{
    wr_be32(rec->h.vel_x, 0u - rd_be32(rec->h.vel_x));
    wr_be32(rec->h.vel_y, 0u - rd_be32(rec->h.vel_y));
    wr_be32(rec->h.unk_08, 0u - rd_be32(rec->h.unk_08));
    cd00_republish(rec);
}

/* `mem` IS GONE HERE TOO, and for the same one reason sis_bc88's did:
 * it was a forward to sis_rspawn and nothing else in the body touched
 * it. $25BAE takes the record now. */
int sis_cd00(struct sis_marble_rec *rec, const struct sis_rec_head *drv,
             uint32_t flag, const struct sis_respawn *rsp)
{
    int16_t s11 = cl_wrap((int)(int16_t)rd_be16(drv->pos_x) + 8);
    int16_t s12 = cl_wrap((int)(int16_t)rd_be16(drv->pos_y) + 8);
    int16_t x1 = cl_wrap((int)s11 - (int)at_s16(CL_PUB_X));
    int16_t y1 = cl_wrap((int)s12 - (int)at_s16(CL_PUB_Y));
    int16_t z1 = cl_wrap((int)(int16_t)rd_be16(drv->ground) -
                          (int)at_s16(CL_NORM));
    int16_t x2 = cl_wrap((int)s11 - (int)at_s16(CL_SAVE_X));
    int16_t y2 = cl_wrap((int)s12 - (int)at_s16(CL_SAVE_Y));
    int16_t z2 = cl_wrap((int)(int16_t)rd_be16(drv->ground) -
                          (int)at_s16(CL_UNK_0C));
    uint32_t a0;

    if ((flag & 0xFFu) == 0xFFu)
        return 0;
    a0 = at_u32(SIS_PLANETAB_ADDR + (flag & 0xFFu) * 4u);
    for (;;) {
        const struct sis_plane_rec *p =
            (const struct sis_plane_rec *)SIS_AT(a0);
        int16_t word = (int16_t)rd_be16(p->nx);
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
            int32_t d5 = cl_wrap32(
                cl_muls((int16_t)rd_be16(p->nz),
                         cl_wrap(z1 - (int)(int8_t)p->oz)) +
                cl_muls((int16_t)rd_be16(p->ny),
                         cl_wrap(y1 - (int)(int8_t)p->oy)) +
                cl_muls(word,
                         cl_wrap(x1 - (int)(int8_t)p->ox)));
            int32_t d6 = cl_wrap32(
                cl_muls((int16_t)rd_be16(p->nz),
                         cl_wrap(z2 - (int)(int8_t)p->oz)) +
                cl_muls((int16_t)rd_be16(p->ny),
                         cl_wrap(y2 - (int)(int8_t)p->oy)) +
                cl_muls(word,
                         cl_wrap(x2 - (int)(int8_t)p->ox)));
            int32_t a5 = sis_abs32(d5);
            int32_t a6 = sis_abs32(d6);

            if (a5 < 0x400 || a6 < 0x400 ||
                (((uint32_t)d5 ^ (uint32_t)d6) & 0x80000000u) != 0u) {
                if (a6 >= 0x400) {
                    /* muls.w reads the low word of the
                     * shifted long. */
                    int16_t v0 = (int16_t)(uint16_t)(uint32_t)
                        ((int32_t)rd_be32(rec->h.vel_x) >> 7);
                    int16_t v1 = (int16_t)(uint16_t)(uint32_t)
                        ((int32_t)rd_be32(rec->h.vel_y) >> 7);
                    int16_t v2 = (int16_t)(uint16_t)(uint32_t)
                        ((int32_t)rd_be32(rec->h.unk_08) >> 7);
                    int32_t s = cl_wrap32(
                        cl_muls(v0, word) +
                        cl_muls(v1, (int16_t)rd_be16(p->ny)) +
                        cl_muls(v2, (int16_t)rd_be16(p->nz)));
                    int16_t sw;

                    sw = (int16_t)(uint16_t)(uint32_t)(s >> 8);
                    cd00_republish(rec);
                    wr_be32(rec->h.vel_x,
                            rd_be32(rec->h.vel_x) - cl_muls(word, sw));
                    wr_be32(rec->h.vel_y,
                            rd_be32(rec->h.vel_y) -
                                cl_muls((int16_t)rd_be16(p->ny), sw));
                    wr_be32(rec->h.unk_08,
                            rd_be32(rec->h.unk_08) -
                                cl_muls((int16_t)rd_be16(p->nz), sw));
                } else if (rec->flag36 != 2) {
                    cd00_bounce(rec);
                    return 0;
                } else {
                    int32_t dd = sis_abs32(
                        cl_wrap32(rd_be32(rec->h.ground) -
                                   rd_be32(rec->unk_2A)));

                    if (dd <= 0x100000) {
                        cd00_bounce(rec);
                        return 0;
                    }
                    sis_diesound();
                    sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR,
                              0x46u);
                    if (cl_isplayer(rec)) {
                        rec->unk_57 = 0x64u;
                        /* `rsp` is $25BAE's; see sis_bc88. */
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
        a0 += 0x10u;
        if (e6)
            return 0;
    }
}

/* $29CCE continue set: slot +0x58 values that keep the
 * record loop going instead of breaking to the sound
 * tail and flag fold. */
static int s29_cont(uint8_t c)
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
static int s29_sndset(uint8_t c)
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
static void s29_steer(uint32_t slot, int d6,
                      int a0y, int neg, int sh)
{
    uint16_t m = cl_metric(cl_absw(d6), cl_absw(a0y));
    int16_t s19 = 0;
    int16_t s23 = 0;

    if (m != 0) {
        int32_t dvd0 =
            (int32_t)((uint32_t)(uint16_t)d6 << 16u);
        int32_t dvd1 =
            (int32_t)((uint32_t)(uint16_t)a0y << 16u);
        int32_t dvs = (int32_t)(int16_t)m;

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
        s19 = divs_w(dvd0, (int16_t)dvs);
        s23 = divs_w(dvd1, (int16_t)dvs);
    }
    at_put32(slot, at_u32(slot) + ((uint32_t)(int32_t)s19 << sh));
    at_put32(slot + 4u, at_u32(slot + 4u) + ((uint32_t)(int32_t)s23 << sh));
}

/* $29CCE spawn-4 gate shared by the $0B/$0D inner arms:
 * plant $65 and run the full setup through $25BAE. */
static void s29_spawn4(uint32_t slot,
                       const struct sis_respawn *t)
{
    *SIS_AT(slot + 0x57u) = 0x65u;
    sis_rspawn((struct sis_player_rec *)(SIS_AT(slot)), 4, t);
}

void sis_29cce(uint32_t slot,
               const struct sis_29cce *d)
{
    /* `r` IS A FORWARD, NOT WIRING. Nothing in this routine reads a
     * field of it any more - the five display-block words, the two
     * reflect flags, the record array, the target table, the RNG
     * state and both script pointers are all absolutes now. It
     * survives because sis_rbab2, sis_rground, sis_ranim, s29_spawn4
     * and $1CD00 still take the respawn context, and it goes when
     * $25BAE does. */
    const struct sis_respawn *r = d->t.rsp;
    /* THE RECORD, ONCE, for the reason sis_121b8 holds one: fourteen
     * call sites in here cast `mem + slot` to the shared prefix -
     * sis_rbab2 five times, sis_rprox seven and the rest - and the
     * cast said nothing after the first. The kind-specific calls keep
     * their own, because they want a kind. */
    struct sis_rec_head *hd = (struct sis_rec_head *)(SIS_AT(slot));
    int16_t pub_x = at_s16(CL_PUB_X);
    int16_t pub_y = at_s16(CL_PUB_Y);
    int16_t norm = at_s16(CL_NORM);
    int16_t tile_x = at_s16(CL_TILE_X);
    int16_t tile_y = at_s16(CL_TILE_Y);
    int16_t unk_0c = at_s16(CL_UNK_0C);
    uint8_t saved = at_b(slot + 0x58u);
    /* THE DRIVE RECORDS ARE AN ARRAY, so index it. The ROM walks them
     * with `lea $400A9C,A2` and `adda.w #$56,A2` per turn, which is
     * this array stepped by one; the $56 is sizeof and the field
     * displacements are offsetof, both the compiler's business. The
     * records themselves are RAM, written as the game runs. */
    struct sis_drive_rec *drives =
        (struct sis_drive_rec *)SIS_AT(SIS_CELLS_ADDR);
    uint32_t i;

    *SIS_AT(slot + 0x58u) = 0;
    for (i = 0; i < CL_NDRIVEREC; i++) {
        struct sis_drive_rec *rec = &drives[i];
        int16_t rc;
        int16_t r10;
        int d6;
        int a0y;
        int d1;
        int d2;
        int s10;

        if (rec->h.status == 0)
            continue;
        rc = (int16_t)rd_be16(rec->h.pos_x);
        r10 = (int16_t)rd_be16(rec->h.pos_y);
        d6 = (int)cl_wrap((int)rc - (int)pub_x);
        a0y = (int)cl_wrap((int)r10 - (int)pub_y);
        d1 = (int)cl_wrap((rc >> 3) - (int)tile_x);
        d2 = (int)cl_wrap((r10 >> 3) - (int)tile_y);
        s10 = (int)norm;
        switch (rec->flavor) {
        case 0x05: {
            uint16_t m = cl_metric(cl_absw(d6), cl_absw(a0y));

            if (m < 0x38u) {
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
            if (d6 < -8 || 8 <= d6 || a0y < -8 || 8 <= a0y)
                break;
            if ((int32_t)at_u32(slot + 8u) != 0)
                break;
            if (rd_be32(rec->cursor) !=
                    rd_be32(rec->head) ||
                (int16_t)rd_be16(rec->countdown) != 0) {
                at_put32(slot + 0x0Cu, at_u32(CL_SAVE_X));
                at_put32(slot + 0x10u, at_u32(CL_SAVE_Y));
                break;
            }
            st = at_u16(SIS_RNG_ADDR);
            /* The player count, which reached here through `kill.cnt`
             * and is $400396 either way - `r->nslots` holds the same
             * cell. Named rather than wired now that struct sis_kill
             * is gone. */
            if (at_u16(SIS_NSLOTS_ADDR) == 2) {
                int id = 1 - (int)(int8_t)at_b(slot + 0x19u);
                /* sis_extab_t1, the four type-1 target pointers,
                 * which $29CCE reaches as the immediate $1EFF6. */
                uint32_t ent =
                    at_u32(SIS_EXTAB_T1_ADDR +
                           (uint32_t)((int32_t)id * 4));

                if (at_b(ent + 0x18u) == 1 &&
                    at_b(ent + 0x58u) == 0x0Au) {
                    sis_2648c(hd);
                    at_put32(slot + 4u, 0);
                    at_put32(slot, 0);
                    break;
                }
            }
            at_put32(slot + 0x0Cu, rd_be32(rec->h.pos_x));
            at_put32(slot + 0x10u, rd_be32(rec->h.pos_y));
            at_put32(slot + 0x14u, at_u32(slot + 0x14u) - 0x30000u);
            at_put32(slot + 8u, 0xA0000u);
            {
                uint16_t r0 = sis_rand(&st, 0x2000u);
                uint16_t r1;

                at_put32(slot, (uint32_t)((int32_t)r0 - 0x1000));
                r1 = sis_rand(&st, 0xA000u);
                at_put32(slot + 4u, (uint32_t)(-0x25000 - (int32_t)r1));
            }
            at_put16(SIS_RNG_ADDR, st);
            *SIS_AT(slot + 0x36u) = 2;
            sis_diesound();
            *SIS_AT(slot + 0x1Au) = 3;
            *SIS_AT(slot + 0x58u) = 0x0Au;
            *SIS_AT(slot + 0x59u) = 0x0Fu;
            /* $2A4E8 plants `#$0001DB80` here - a ROM script pointer
             * the routine carries as an immediate, the way slots.c
             * already writes $20FAA as a literal. */
            wr_be32(rec->script, 0x0001DB80u);
            /* sis_script STILL TAKES A BARE SLOT, which is the
             * next one to kill; SIS_OFF is the seam until it
             * takes the record. */
            sis_script(SIS_OFF(rec), &d->script);
            break;
        }
        case 0x0B: {
            if (rec->h.mode == 0)
                break;
            if (rd_be32(rec->head) != 0x22016u)
                break;
            if (d6 < -12 || 27 < d6 || a0y < -32 ||
                -9 < a0y) {
                if (d6 < -12 || 27 < d6 || a0y < -8 ||
                    15 < a0y || 0x3FC4 <= s10)
                    break;
                int l16 = (int)cl_wrap((int)rc -
                                        (int)at_s16(CL_SAVE_X));
                int l18 = (int)cl_wrap((int)r10 -
                                        (int)at_s16(CL_SAVE_Y));
                if (l16 < -12 || 27 < l16 || l18 < -8 ||
                    15 < l18 || 0x3FC3 < unk_0c) {
                    at_putb(SIS_BOUNCE_X_ADDR, 1);
                    at_putb(SIS_BOUNCE_Y_ADDR, 1);
                } else {
                    s29_spawn4(slot, r);
                }
                break;
            }
            if (d6 < 0 || 15 < d6 || a0y < -15 ||
                -10 < a0y) {
                s29_steer(slot, d6 - 8, a0y + 12, 0,
                          2);
                break;
            }
            *SIS_AT(slot + 0x1Au) = 10;
            *SIS_AT(slot + 0x57u) = 0x20u;
            *SIS_AT(slot + 0x58u) = rec->h.index;
            break;
        }
        case 0x0C: {
            uint32_t a5 = rd_be32(rec->cursor);
            uint32_t a1 = at_u32(a5);
            int s16;
            int s17;
            int s6;
            int s18;
            int l16;
            int l18;

            if (rec->h.mode == 0)
                break;
            s16 = 3 - (int)(int8_t)at_b(a1 + 4u);
            s17 = 3 - (int)(int8_t)at_b(a1 + 5u);
            s6 = -((int)(int8_t)at_b(a1 + 4u) +
                   (int)(int8_t)at_b(a1 + 6u) + 3);
            s18 = -((int)(int8_t)at_b(a1 + 5u) +
                    (int)(int8_t)at_b(a1 + 7u) + 3);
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
            if (d6 < s6 || s16 <= d6 || a0y < s18 ||
                s17 <= a0y) {
                break;
            }
            l16 = (int)cl_wrap((int)rc -
                                (int)at_s16(CL_SAVE_X));
            l18 = (int)cl_wrap((int)r10 -
                                (int)at_s16(CL_SAVE_Y));
            if (l16 < s6 || s16 <= l16 || l18 < s18 ||
                s17 <= l18) {
                at_putb(SIS_BOUNCE_X_ADDR, 1);
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
                break;
            }
            {
                int e6 = d6 + 4;
                int e0 = a0y + 4;
                uint16_t m = cl_metric(cl_absw(e6), cl_absw(e0));
                int16_t s19;
                int16_t s23;

                if (m == 0) {
                    s19 = 0x1000;
                    s23 = 0;
                } else {
                    int32_t dvd0 = (int32_t)(0u - ((uint32_t)(uint16_t)e6
                                                  << 16u));
                    int32_t dvd1 = (int32_t)(0u - ((uint32_t)(uint16_t)e0
                                                  << 16u));
                    int32_t dvs = (int32_t)(int16_t)m;

                    /* divs.w again; see the pair above. */
                    s19 = divs_w(dvd0, (int16_t)dvs);
                    s23 = divs_w(dvd1, (int16_t)dvs);
                }
                at_put32(slot, (uint32_t)((int32_t)s19 << 6));
                at_put32(slot + 4u, (uint32_t)((int32_t)s23 << 6));
            }
            if (at_b(slot + 0x1Au) != 1) {
                *SIS_AT(slot + 0x5Fu) = 0;
                *SIS_AT(slot + 0x60u) = 2;
                /* `#$00020FAA`, the other script immediate; slots.c
                 * plants the same long at the same +$5A. */
                at_put32(slot + 0x5Au, 0x00020FAAu);
                sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x39u);
            }
            *SIS_AT(slot + 0x1Au) = 1;
            sis_ranim((struct sis_player_rec *)(SIS_AT(slot)), 0, r);
            *SIS_AT(slot + 0x57u) = 0x3Cu;
            *SIS_AT(slot + 0x56u) = 0;
            break;
        }
        case 0x0D: {
            if (rec->h.mode == 0)
                break;
            if (rd_be32(rec->head) != 0x220A6u)
                break;
            if (d6 < -32 || -9 < d6 || a0y < -12 ||
                27 < a0y) {
                if (d6 < -8 || 15 < d6 || a0y < -12 ||
                    27 < a0y || 0x3FC4 <= s10)
                    break;
                int l16 = (int)cl_wrap((int)rc -
                                        (int)at_s16(CL_SAVE_X));
                int l18 = (int)cl_wrap((int)r10 -
                                        (int)at_s16(CL_SAVE_Y));
                if (l16 < -12 || 27 < l16 || l18 < -8 ||
                    15 < l18 || 0x3FC3 < unk_0c) {
                    at_putb(SIS_BOUNCE_X_ADDR, 1);
                    at_putb(SIS_BOUNCE_Y_ADDR, 1);
                } else {
                    s29_spawn4(slot, r);
                }
                break;
            }
            if (d6 < -15 || -10 < d6 || a0y < 0 ||
                15 < a0y) {
                s29_steer(slot, d6 + 12, a0y - 8, 0,
                          2);
                break;
            }
            *SIS_AT(slot + 0x1Au) = 10;
            *SIS_AT(slot + 0x57u) = 0x20u;
            *SIS_AT(slot + 0x58u) = rec->h.index;
            break;
        }
        case 0x10:
            if (d1 < 0 || 15 < d1 || d2 < 0 || 13 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        /* THE ROM TESTS THESE BOUNDS TWICE AND SO DO WE, which
         * cppcheck reads as fourteen conditions that are always true.
         * It is right about every one: `d1 < -2 || 2 < d1` breaks
         * first, so the `d1 <= 2` below cannot fail, and the a0y and
         * d6 arms have the same shape. The ROM emits both compares -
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
         * had been giving up on sis_29cce; removing the invented mode
         * guard brought it under the bound, so these are pre-existing
         * and newly visible rather than new. */
        /* cppcheck-suppress-begin knownConditionTrueFalse */
        case 0x12: {
            int prox;
            int pick;
            int32_t gnd;

            if (d1 < -2 || 2 < d1 || d2 < -1 || 4 < d2 ||
                s10 <= 0x3F40)
                break;
            if (d1 >= 0 && d1 <= 2 && d2 >= 0 &&
                d2 <= 3) {
                *SIS_AT(slot + 0x58u) = rec->flavor;
                *SIS_AT(slot + 0x59u) = 0xFFu;
            }
            if (s10 > 0x3F77 &&
                CL_CD00(slot, rec, 0) != 0)
                return;
            if (d1 < 0)
                break;
            if (s10 >= 0x3F60) {
                at_put32(slot + 4u, 0);
                at_put32(slot, 0);
                break;
            }
            if (!cl_isplayer((struct sis_marble_rec *)(SIS_AT(slot)))) {
                sis_killslot(hd, 1, 1);
                break;
            }
            *SIS_AT(slot + 0x36u) = 0;
            *SIS_AT(slot + 0x59u) = 0x12u;
            at_put32(slot, 0x40000u);
            at_put32(slot + 4u, 0);
            prox = sis_rprox(hd, 0x20C, 0x264, 0x70);
            pick = prox != 0 ? 0x204 : 0x20C;
            at_put32(slot + 0x0Cu, (uint32_t)((int32_t)pick << 16));
            at_put32(slot + 0x10u, 0x2640000u);
            sis_rbab2(hd);
            gnd = sis_rground(0);
            at_put32(slot + 0x14u, (uint32_t)gnd);
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x1Au) = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        case 0x13:
        case 0x14: {
            int prox;
            int pick;
            int32_t gnd;

            if (d6 < -24 || 31 < d6 || a0y < -16 ||
                23 < a0y)
                break;
            if (d2 != 0 || d1 < 0 || 2 < d1) {
                if (CL_CD00(slot, rec, 2) != 0)
                    return;
                break;
            }
            *SIS_AT(slot + 0x59u) = 0x12u;
            at_put32(slot, 0);
            at_put32(slot + 4u, 0x40000u);
            prox = sis_rprox(hd, 0x29C, 0x2E4, 0x70);
            pick = prox != 0 ? 0x2DC : 0x2E4;
            at_put32(slot + 0x0Cu, 0x29C0000u);
            at_put32(slot + 0x10u, (uint32_t)((int32_t)pick << 16));
            sis_rbab2(hd);
            gnd = sis_rground(0);
            at_put32(slot + 0x14u, (uint32_t)gnd);
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x1Au) = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        case 0x15:
            if (d6 < -24 || 39 < d6 || a0y < -24 ||
                39 < a0y || 0x3F40 <= s10)
                break;
            if (CL_CD00(slot, rec, 1) != 0)
                return;
            break;
        case 0x16:
            if (d6 < -16 || 31 < d6 || a0y < -16 ||
                23 < a0y)
                break;
            if (CL_CD00(slot, rec, 3) != 0)
                return;
            break;
        case 0x17:
            if (d1 != 0 || d2 < -17 || 0 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x18:
            if (d1 < -17 || 0 < d1 || d2 != 0)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x1A: {
            int32_t p1 = (int32_t)at_u32(slot + 4u);

            if (a0y < -7 || 31 < a0y || d6 < -11 ||
                -1 < d6)
                break;
            if (((a0y >= -7 && a0y <= -1) && p1 < 0) ||
                ((a0y >= 25 && a0y <= 31) && p1 > 0))
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
            at_putb(SIS_BOUNCE_X_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1B: {
            int32_t p0 = (int32_t)at_u32(slot);

            if (d6 < -7 || 31 < d6 || a0y < -11 ||
                -1 < a0y)
                break;
            if (((d6 >= -7 && d6 <= -1) && p0 < 0) ||
                ((d6 >= 25 && d6 <= 31) && p0 > 0))
                at_putb(SIS_BOUNCE_X_ADDR, 1);
            at_putb(SIS_BOUNCE_Y_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1C: {
            int32_t p0 = (int32_t)at_u32(slot);

            if (d6 < -7 || 31 < d6 || a0y < -7 || 3 < a0y)
                break;
            if (((d6 >= -7 && d6 <= -1) && p0 < 0) ||
                ((d6 >= 25 && d6 <= 31) && p0 > 0))
                at_putb(SIS_BOUNCE_X_ADDR, 1);
            at_putb(SIS_BOUNCE_Y_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1D: {
            int32_t p1 = (int32_t)at_u32(slot + 4u);

            if (a0y < -7 || 31 < a0y || d6 < -7 || 3 < d6)
                break;
            if (((a0y >= -7 && a0y <= -1) && p1 < 0) ||
                ((a0y >= 25 && a0y <= 31) && p1 > 0))
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
            at_putb(SIS_BOUNCE_X_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1E: {
            int32_t p0 = (int32_t)at_u32(slot);

            if (d6 < -11 || 93 < d6 || a0y < -13 ||
                -1 < a0y)
                break;
            if (((d6 >= -11 && d6 <= -5) && p0 < 0) ||
                ((d6 >= 87 && d6 <= 93) && p0 > 0))
                at_putb(SIS_BOUNCE_X_ADDR, 1);
            at_putb(SIS_BOUNCE_Y_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x1F: {
            int32_t p1 = (int32_t)at_u32(slot + 4u);

            if (a0y < -11 || 83 < a0y || d6 < -13 ||
                -1 < d6)
                break;
            if (((a0y >= -11 && a0y <= -5) && p1 < 0) ||
                ((a0y >= 77 && a0y <= 83) && p1 > 0))
                at_putb(SIS_BOUNCE_Y_ADDR, 1);
            at_putb(SIS_BOUNCE_X_ADDR, 1);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x42u);
            break;
        }
        case 0x20: {
            int prox;
            int pick;
            int32_t gnd;

            if (d1 < -2 || 2 < d1 || d2 < -1 || 4 < d2 ||
                s10 <= 0x3F80)
                break;
            if (d1 >= 0 && d1 <= 2 && d2 >= 0 &&
                d2 <= 3) {
                *SIS_AT(slot + 0x58u) = rec->flavor;
                *SIS_AT(slot + 0x59u) = 0xFFu;
            }
            if (s10 > 0x3FAF &&
                CL_CD00(slot, rec, 0) != 0)
                return;
            if (d1 < 0)
                break;
            if (s10 >= 0x3FA0) {
                at_put32(slot + 4u, 0);
                at_put32(slot, 0);
                break;
            }
            *SIS_AT(slot + 0x36u) = 0;
            *SIS_AT(slot + 0x59u) = 0x12u;
            at_put32(slot, 0);
            at_put32(slot + 4u, 0xFFFC0000u);
            prox = sis_rprox(hd, 0x26C, 0x254, 0x70);
            pick = prox != 0 ? 0x25C : 0x254;
            at_put32(slot + 0x0Cu, 0x26C0000u);
            at_put32(slot + 0x10u, (uint32_t)((int32_t)pick << 16));
            sis_rbab2(hd);
            gnd = sis_rground(0);
            at_put32(slot + 0x14u, (uint32_t)gnd);
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x1Au) = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        /* cppcheck-suppress-end knownConditionTrueFalse */
        case 0x21:
            if (d1 < -1 || 3 < d1 || d2 < -1 || 2 < d2 ||
                0x3F60 <= s10)
                break;
            if (CL_CD00(slot, rec, 4) != 0)
                return;
            break;
        case 0x22: {
            uint16_t st = at_u16(SIS_RNG_ADDR);
            uint16_t rr;
            int prox;
            int pick;
            int32_t gnd;

            if (d1 != 1 || d2 != 1)
                break;
            if (s10 >= 0x3F95) {
                /* Faithful-dead: the independent cl_model.py
                 * d29_arm_22 reproduces this same dead nesting
                 * from the ROM, so the port keeps it. */
                // cppcheck-suppress oppositeInnerCondition
                if (s10 == 0x3F74)
                    at_put32(slot + 0x14u, at_u32(slot + 0x14u) + 0x20000u);
                at_put32(slot + 8u, at_u32(slot + 8u) + 0x9000u);
                at_put32(slot + 4u, 0);
                at_put32(slot, 0);
                *SIS_AT(slot + 0x36u) = 2;
                break;
            }
            *SIS_AT(slot + 0x36u) = 0;
            *SIS_AT(slot + 0x59u) = 0x12u;
            at_put32(slot, 0);
            at_put32(slot + 4u, 0xFFFC0000u);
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
            at_put32(slot + 0x0Cu, (uint32_t)((int32_t)pick << 16));
            at_put32(slot + 0x10u, 0x2B00000u);
            sis_rbab2(hd);
            gnd = sis_rground(0);
            at_put32(slot + 0x14u, (uint32_t)gnd);
            at_put32(CL_UNK_0C, (uint32_t)gnd);
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x1Au) = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x36u);
            break;
        }
        case 0x23:
        case 0x24:
            if (d6 < -16 || 31 < d6 || a0y < -24 ||
                39 < a0y)
                break;
            if (CL_CD00(slot, rec, 5) != 0)
                return;
            break;
        case 0x25: {
            uint16_t st = at_u16(SIS_RNG_ADDR);
            uint16_t rr;
            int prox;
            int pick;
            int32_t gnd;

            if (d1 < 0 || 1 < d1 || d2 < 0 || 1 < d2 ||
                0x3FE0 <= s10)
                break;
            *SIS_AT(slot + 0x36u) = 0;
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x46u);
            *SIS_AT(slot + 0x59u) = 0x12u;
            at_put32(slot, 0x40000u);
            at_put32(slot + 4u, 0);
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
            at_put32(slot + 0x0Cu, 0xF00000u);
            at_put32(slot + 0x10u, (uint32_t)((int32_t)pick << 16));
            sis_rbab2(hd);
            gnd = sis_rground(0);
            at_put32(slot + 0x14u, (uint32_t)gnd);
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x1Au) = 3;
            sis_diesound();
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x35u);
            break;
        }
        case 0x26:
        case 0x27:
            if (d6 < -24 || 39 < d6 || a0y < -24 ||
                39 < a0y)
                break;
            if (CL_CD00(slot, rec, 6) != 0)
                return;
            break;
        case 0x2D:
            if (d1 < 0 || 19 < d1 || d2 < 0 || 13 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x2E:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 2 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x2F:
            if (d1 < 0 || 9 < d1 || d2 < 0 || 19 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x30:
            if (d1 < 0 || 18 < d1 || d2 < 0 || 8 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x31:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 5 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x32:
            if (d1 < 0 || 3 < d1 || d2 < 0 || 1 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x33:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 3 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x34:
            if (d1 < 0 || 7 < d1 || d2 < 0 || 10 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x35:
            if (d1 < 0 || 2 < d1 || d2 < 0 || 7 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x36:
            if (d1 < 0 || 5 < d1 || d2 < 0 || 2 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x37:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 2 < d2)
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x38:
            if (d1 < 0 || 19 < d1 || d2 < 0 || 13 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x39:
            if (d1 < 0 || 11 < d1 || d2 < 0 || 13 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x3A:
            if (d1 < 0 || 3 < d1 || d2 < 0 || 1 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        case 0x3B:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 2 < d2)
                break;
            if (rd_be32(rec->h.ground) !=
                at_u32(slot + 0x14u))
                break;
            *SIS_AT(slot + 0x58u) = rec->flavor;
            *SIS_AT(slot + 0x59u) = 0xFFu;
            break;
        default:
            break;
        }
        if (!s29_cont(at_b(slot + 0x58u)))
            break;
    }
    {
        uint8_t cur = at_b(slot + 0x58u);

        if (s29_sndset(cur)) {
            if (!s29_sndset(saved))
                sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x43u);
        } else if (s29_sndset(saved)) {
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x44u);
        }
        if (at_b(SIS_BOUNCE_X_ADDR) != 0) {
            at_put32(slot + 0x0Cu, at_u32(CL_SAVE_X));
            at_put32(slot, (uint32_t)(0u - at_u32(slot)));
        }
        if (at_b(SIS_BOUNCE_Y_ADDR) != 0) {
            at_put32(slot + 0x10u, at_u32(CL_SAVE_Y));
            at_put32(slot + 4u, (uint32_t)(0u - at_u32(slot + 4u)));
        }
    }
}

int sis_1881c(struct sis_marble_rec *rec)
{
    uint8_t i1 = (uint8_t)(at_u32(CL_SAVE_X) >> 19u);
    uint8_t i2 = (uint8_t)(at_u32(CL_SAVE_Y) >> 19u);
    struct sis_row_rec *row;
    uint32_t i;
    int found = 0;

    if (at_u16(SIS_LEVEL_ADDR) != 3 || at_b(SIS_RAM_760_ADDR) == 0)
        return 0;
    row = (struct sis_row_rec *)SIS_AT(CL_ROWREC);
    for (i = 0; i < CL_NROWREC; i++, row++) {
        if ((int16_t)rd_be16(row->timer) != -1)
            continue;
        if (at_b(CL_TILE_X_LO) != row->tile_x ||
            at_b(CL_TILE_Y_LO) != row->tile_y)
            continue;
        wr_be32(rec->h.pos_x, at_u32(CL_SAVE_X));
        wr_be32(rec->h.pos_y, at_u32(CL_SAVE_Y));
        if (i1 == row->tile_x && i2 == row->tile_y &&
            (int16_t)rd_be16(row->height) ==
                (int16_t)rd_be16(rec->h.ground)) {
            /* THE RNG STATE IS $4003A6, which $13A98 reads and writes
             * as an absolute - `move.w $004003A6.L,d0` and the store
             * comes back to the same cell. `randst` carried it. */
            uint16_t st = at_u16(SIS_RNG_ADDR);
            uint16_t r0 = sis_rand(&st, 2);
            uint16_t r1 = sis_rand(&st, 2);
            int32_t h0 = (int32_t)rd_be32(rec->h.vel_x) >> 1;
            int32_t h1 = (int32_t)rd_be32(rec->h.vel_y) >> 1;

            at_put16(SIS_RNG_ADDR, st);
            wr_be32(rec->h.unk_08, 0x70000u);
            wr_be32(rec->h.ground,
                    rd_be32(rec->h.ground) + 0xC0000u);
            wr_be32(rec->h.vel_x,
                    (uint32_t)(r0 == 0 ? -0x6000 : 0x6000) +
                        (uint32_t)h0);
            wr_be32(rec->h.vel_y,
                    (uint32_t)(r1 == 0 ? -0x6000 : 0x6000) +
                        (uint32_t)h1);
            rec->flag36 = 2;
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x45u);
        } else {
            int32_t dd = (int32_t)(int16_t)rd_be16(rec->h.ground) -
                         (int32_t)(int16_t)rd_be16(row->height);

            if (dd < 12) {
                wr_be32(rec->h.vel_x, 0u - rd_be32(rec->h.vel_x));
                wr_be32(rec->h.vel_y, 0u - rd_be32(rec->h.vel_y));
            }
        }
        found = 1;
    }
    return found;
}

void sis_25e7c(struct sis_rec_head *rec, int mode)
{
    uint32_t u6 = rd_be32(rec->vel_x);
    uint32_t u3 = rd_be32(rec->vel_y);
    uint32_t m;
    uint32_t u1;
    int16_t e0;
    int16_t e1;
    int32_t df;
    int32_t k;
    int32_t u3s;
    uint32_t dvs;
    uint32_t i4u;
    uint32_t i7u;
    int16_t s2;
    int16_t s5;
    int32_t v0;
    int32_t v1;

    if ((int32_t)u6 < 0)
        u6 = 0u - u6;
    if ((int32_t)u3 < 0)
        u3 = 0u - u3;
    if (u3 < u6) {
        uint32_t t = (uint32_t)(uint16_t)(u3 >> 3u);

        m = u6 + t * 3u;
    } else {
        uint32_t t = (uint32_t)(uint16_t)(u6 >> 3u);

        m = u3 + t * 3u;
    }
    u1 = (m >> 15u) & 0xFu;
    /* $25EE4 AND $25EF6 BOTH REFERENCE $1EEF8 DIRECTLY, which the map
     * already carries as the rescale curve because $261BC reads the
     * same table. It arrived here as `d->eef8`, the ONE field of
     * struct sis_121b8's thirty-three that this routine ever read -
     * see the decline note that used to stand in board_rsp.c. */
    e0 = at_s16(SIS_RESCALE_CURVE_ADDR + u1 * 2u);
    e1 = at_s16(SIS_RESCALE_CURVE_ADDR + (u1 + 1u) * 2u);
    df = (int32_t)(int16_t)(e1 - e0);
    k = (int32_t)((m >> 12u) & 0x7u);
    u3s = (int32_t)e0 + (df * k >> 3);
    u3 = (uint32_t)u3s;
    if (m < 0x100u)
        m = 0x100u;
    dvs = (m >> 8u) & 0xFFFFu;
    if (dvs == 0u)
        return;
    if (mode == 2) {
        uint32_t t4 = u3 * 4u;

        if (t4 >= m)
            i4u = 0;
        else
            i4u = m - t4;
        i7u = i4u;
    } else if (mode == 3) {
        if (u3 >= m)
            i7u = 0;
        else
            i7u = m - u3;
        {
            uint32_t t5 = u3 + u3 * 4u;

            if (t5 >= m)
                i4u = 0;
            else
                i4u = m - t5;
        }
    } else if (mode == 4) {
        i4u = m + (uint32_t)((int32_t)u3 >> 2);
        i7u = i4u;
    } else {
        if (u3 >= m)
            i4u = 0;
        else
            i4u = m - u3;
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
    s2 = (int16_t)divu_w(i4u << 6u, (uint16_t)dvs);
    if (mode == 3)
        s5 = (int16_t)divu_w(i7u << 6u, (uint16_t)dvs);
    else
        s5 = s2;
    v0 = (int32_t)(int16_t)(uint16_t)(rd_be32(rec->vel_x) >> 8u);
    v1 = (int32_t)(int16_t)(uint16_t)(rd_be32(rec->vel_y) >> 8u);
    wr_be32(rec->vel_x, (uint32_t)(v0 * (int32_t)s2 >> 6));
    wr_be32(rec->vel_y, (uint32_t)(v1 * (int32_t)s5 >> 6));
}

/* NOT -O2: it makes this WORSE, 1.28x to 1.34x, measured. The win was
 * arithmetic width instead. The magnitude test used to read
 * `(uint16_t)(a < 0 ? -(int32_t)a : (int32_t)a)`, which promotes to
 * 32 bits and negates there; $25E02 and $25E1A are `tst.w` and
 * `neg.w`, so the whole comparison belongs in a word. 1.28x to 1.19x,
 * 427 cycles to 399 against the ROM's 333. The remaining 66 are the
 * three absolute accesses a C function makes where the ROM's are
 * inline, and are not worth more than this note. */
void sis_25df6(struct sis_rec_head *rec)
{
    int16_t a = at_s16(CL_GDELTA_0);
    int16_t b = at_s16(CL_GDELTA_1);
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
    at_put16(CL_GDELTA_0, (uint16_t)a);
    at_put16(CL_GDELTA_1, (uint16_t)b);
    da = (int32_t)a << 11;
    db = (int32_t)b << 11;
    /* THE LEVEL PICKS THE SIGN, which is the whole branch: level 4
     * ADDS the impulse and every other level subtracts it. A fixture
     * that drives one level cannot see the other. */
    if (at_u16(SIS_LEVEL_ADDR) == 4) {
        wr_be32(rec->vel_x, rd_be32(rec->vel_x) + (uint32_t)da);
        wr_be32(rec->vel_y, rd_be32(rec->vel_y) + (uint32_t)db);
    } else {
        wr_be32(rec->vel_x, rd_be32(rec->vel_x) - (uint32_t)da);
        wr_be32(rec->vel_y, rd_be32(rec->vel_y) - (uint32_t)db);
    }
}

/* And `mem` goes from this one as well: one forward to sis_rspawn. */
int sis_175c8(struct sis_marble_rec *rec,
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
    gx = (int16_t)(at_s16(CL_PUB_X) - 3);
    gy = (int16_t)(at_s16(CL_PUB_Y) - 3);
    a = (struct sis_acid_rec *)SIS_AT(CL_ACIDREC);
    for (i = 0; i < CL_NACIDREC; i++, a++) {
        if (a->h.status == 0)
            continue;
        {
            uint32_t q = at_u32(rd_be32(a->seq_cur));
            int16_t b4;
            int16_t b5;
            int16_t s6;
            int16_t s18;
            int s7;
            int s9;
            int d2;
            int d3;

            if (q == 0xFFFFFFFFu) {
                b4 = -2;
                b5 = -2;
                s6 = 12;
                s18 = 12;
            } else {
                b4 = (int16_t)(int8_t)at_b(q + 4u);
                b5 = (int16_t)(int8_t)at_b(q + 5u);
                s6 = (int16_t)(int8_t)at_b(q + 6u);
                s18 = (int16_t)(int8_t)at_b(q + 7u);
            }
            s7 = (int)b4 + (int)(int16_t)rd_be16(a->h.pos_x);
            d2 = s7 + (int)s6;
            s9 = (int)b5 + (int)(int16_t)rd_be16(a->h.pos_y);
            d3 = s9 + (int)s18;
            stb = (uint8_t)(((uint32_t)d2 & 0xFFFFu) & 0xFFu);
            if (((int16_t)s7 <= gx && gx <= (int16_t)d2) ||
                ((int16_t)s7 <= (int16_t)(gx + 6) &&
                 (int16_t)(gx + 6) <= (int16_t)d2)) {
                if ((((int16_t)s9 <= gy && gy <= (int16_t)d3) ||
                     ((int16_t)s9 <= (int16_t)(gy + 6) &&
                      (int16_t)(gy + 6) <= (int16_t)d3))) {
                    /* `rsp` is $25BAE's; see sis_bc88. */
                    sis_rspawn((struct sis_player_rec *)rec, 9, rsp);
                    sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR,
                              0x5Eu);
                    rec->flag58 = a->h.index;
                    a->limit = 0x1Cu;
                    return 1;
                }
            }
        }
    }
    return (int)(int8_t)stb;
}
