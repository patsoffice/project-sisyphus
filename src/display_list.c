/* $26F3E: build the motion-object display list for one frame.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "display_list.h"

#include "display_mob.h" /* sis_mob_box, sis_mob_sortpass, sis_mob_emit */
#include "membus.h"      /* at_u32, rd_be32, SIS_AS_CONST */
#include "mobrec.h"      /* the per-kind record types */
#include "players.h"     /* sis_player_rec, which kind 1 reads */
#include "recmap.h"      /* sis_dlist, sis_mobcur, sis_mobseq, sis_pageword */

/* THE QUEUE IS WALKED TO INDEX 31 AND NOT 32. Both walks bound at
 * $4003DB, which is sis_dlist's base plus 31, so the last of the 32
 * bytes is never read by either. $28CA6 fills exactly 31 with the
 * terminator for the same reason. */
#define SIS_DL_SCAN 31

/* Sixty objects, which is the hardware's list and not a choice: $2705E
 * gives up once sis_mobseq is past 59. */
#define SIS_DL_SEQMAX 60

/* The index words $26FF8 lays down before the walk, 0 through 55. They
 * are the self-reference terminator $26E14 stops on, so an entry the
 * walk never reaches reads as the end of the list. */
#define SIS_DL_INDEXFILL 0x38

/* ONE EMIT, SIXTEEN COPIES IN THE ROM. Every inline emitter in $26F3E
 * is these four writes with three different words, and $1A8D2 ends with
 * the same four. The cursors advance in lockstep and the sequence
 * number is written before it is bumped, which is what makes the
 * sequence stream hold 0, 1, 2 and so on rather than 1, 2, 3.
 *
 * THE ORDER IS THE ROM'S: attribute, column, row, sequence. Nothing
 * reads a half-built entry, so the order cannot change an outcome, and
 * it is kept because a write log read against Atari's is cheaper to
 * believe when the two agree line for line. */
static void dl_emit(uint16_t attr, uint16_t x, uint16_t y)
{
    *sis_mobcur[1]++ = attr;
    *sis_mobcur[2]++ = x;
    *sis_mobcur[0]++ = y;
    *sis_mobcur[3]++ = sis_mobseq++;
}

/* A POSITION AS THE HARDWARE TAKES IT: nine bits in 5 through 13.
 * $281D4 is `ext.l`, an add, `asl.l #5` and `andi.w #$3FE0`, and the
 * mask is what makes the shift safe to do in a word - everything above
 * bit 13 is thrown away, so `(v & $1FF) << 5` is the same number and
 * the ROM writes it both ways in different arms. */
static uint16_t dl_pos(int32_t v)
{
    return (uint16_t)(((uint32_t)v << 5) & 0x3FE0u);
}

/* The row word of a sprite part: the position, the part's own flip from
 * bit 15, and the three bits at 11 through 13 that the hardware reads
 * out of this word rather than the attribute. The ROM shifts with
 * `asr.w` and then masks to 3 bits, so the sign it drags in is
 * discarded and a logical shift is the same value. */
static uint16_t dl_party(uint16_t code, int16_t off_y)
{
    return (uint16_t)(dl_pos((int32_t)off_y + 0x10)
                      | (uint16_t)((uint16_t)(code >> 11) & 7u)
                      | (uint16_t)(code & 0x8000u));
}

/* The sprite-part walk four arms share: stop at a zero code or after
 * `max` parts, and set bit 15 of the column word on every one. Kind 1
 * has its own two variants and does not come through here. */
static void dl_parts(const struct sis_sight_tri *t, int32_t max)
{
    int32_t k;

    for (k = 0; k < max && t[k].first != 0; k++) {
        dl_emit((uint16_t)(t[k].first & 0x7FFu),
                (uint16_t)(dl_pos((int32_t)t[k].off_x + 0x18) | 0x8000u),
                dl_party(t[k].first, t[k].off_y));
    }
}

/* A record address out of one of Atari's pointer tables. The index is
 * SIGNED, as display_mob.c's twin of this says: the byte comes out of
 * the display list with `move.b` and nothing clamps it. */
static sis_ptr dl_rec(uint32_t table, int8_t index)
{
    return at_u32(table + (uint32_t)((int32_t)index * 4));
}

/* The two mode groups kind 1 tests, named for what they share rather
 * than listed twice. $27356 skips the ball-and-shadow pair, the lone
 * code 7 and nothing else for the flat set; $273D0 skips the segment
 * walk for the marble set and $274FC is the same test the other way
 * round, which is the only place $1A8D2 is reached for kind 1. */
static int dl_mode_marble(uint8_t mode)
{
    return mode == 0x01 || mode == 0x02 || mode == 0x05 || mode == 0x09;
}

static int dl_mode_flat(uint8_t mode)
{
    return mode == 0x04 || mode == 0x0A || mode == 0x0B
           || dl_mode_marble(mode);
}

/* Kind 1: A PLAYER SLOT, and the only arm with more than one shape.
 * Eight blocks run in order and each has its own mode test; two of
 * them recognize an animation script by address and move the sprite
 * when they find it. */
static void dl_kind01(int8_t index)
{
    const struct sis_player_rec *r =
        SIS_AS_CONST(struct sis_player_rec, dl_rec(SIS_EXTAB_T1_ADDR, index));
    uint8_t mode;
    int16_t col;
    int16_t row;
    uint16_t dx;
    uint16_t dy;
    uint16_t pal;
    uint8_t special = 0;
    int32_t k;

    if (r->shadow == 0) {
        return;
    }

    mode = r->mode;
    col = r->trail[0].w.col;
    row = r->trail[0].w.row;
    dx = (uint16_t)(col + 0x18);
    dy = (uint16_t)(row + 0x10);
    pal = (uint16_t)((uint16_t)(int16_t)(int8_t)r->index << 11);

    /* The ball and the shadow under it, two objects from one pair of
     * codes. MODE 8 IS WHERE THE SCRIPT ADDRESS MATTERS: $27440 and
     * $2745C each swap in a different code and move one axis, and they
     * also arm `special`, which the code-7 block below reads. */
    if (!dl_mode_flat(mode)) {
        uint16_t code = 5;
        uint16_t px = dx;
        uint16_t py = dy;

        if (mode == 0x08) {
            const sis_ptr frame = at_u32(r->anim);

            if (frame == SIS_ANIM_215C6_ADDR) {
                code = 0x104;
                special = 1;
                py = (uint16_t)(row + 0x0B);
            } else if (frame == SIS_ANIM_215EA_ADDR) {
                code = 0x108;
                px = (uint16_t)(col + 0x1A);
                special = 2;
            }
        }

        dl_emit((uint16_t)(pal | code),
                dl_pos((int32_t)(int16_t)px - 8),
                (uint16_t)(dl_pos((int32_t)(int16_t)py) | 1u));

        if (mode == 0x08 && special != 0) {
            code = (uint16_t)((pal | code) + 2);
        } else {
            code = (uint16_t)(pal | 3u);
        }

        dl_emit(code, dl_pos((int32_t)(int16_t)px),
                (uint16_t)(dl_pos((int32_t)(int16_t)py) | 1u));
    }

    /* The four orientation segments, which carry their own codes and
     * offsets. NO BIT 15 ON THE COLUMN and the palette IS or'd in,
     * which is what separates this walk from dl_parts above. */
    if (!dl_mode_marble(mode)) {
        for (k = 0; k < 4 && r->ori[k].code != 0; k++) {
            dl_emit((uint16_t)(pal | (uint16_t)((uint16_t)r->ori[k].code
                                                & 0x7FFu)),
                    dl_pos((int32_t)r->ori[k].x + 0x18),
                    dl_party((uint16_t)r->ori[k].code, r->ori[k].y));
        }
    }

    /* The lone code 7, five rows below the ball. Skipped for the flat
     * modes and for a mode 8 that matched a script above, which is the
     * one place `special` is read. */
    if (!dl_mode_flat(mode) && !(mode == 0x08 && special != 0)) {
        dl_emit((uint16_t)(pal | 7u), dl_pos((int32_t)col + 0x10),
                (uint16_t)(dl_pos((int32_t)row + 0x15)
                           | (uint16_t)(int16_t)((int16_t)pal >> 15)));
    }

    /* The marble modes draw through $1A8D2 instead, from the script
     * pointer rather than from codes of their own. */
    if (dl_mode_marble(mode)) {
        sis_mob_emit(at_u32(r->script_5A), (int32_t)(int16_t)dx,
                     (int32_t)(int16_t)dy, (int32_t)(int16_t)pal);
    }

    /* The five sprite parts, and THE ONLY WALK THAT READS BIT 14:
     * $2749E sends the column word's bit 15 one way and the palette the
     * other, so a part either sits in the record's own palette with no
     * flip set or takes the flip and the default palette. */
    for (k = 0; k < 5 && r->sight[k].first != 0; k++) {
        const uint16_t code = r->sight[k].first;
        uint16_t attr = (uint16_t)(code & 0x7FFu);
        uint16_t x = 0;

        if ((code & 0x4000u) == 0) {
            attr = (uint16_t)(pal | attr);
        } else {
            x = 0x8000u;
        }

        dl_emit(attr,
                (uint16_t)(dl_pos((int32_t)r->sight[k].off_x + 0x18) | x),
                dl_party(code, r->sight[k].off_y));
    }

    if (r->effect_on != 0) {
        sis_mob_emit(at_u32(r->anim_aux), (int32_t)(int16_t)dx,
                     (int32_t)(int16_t)dy, 0x1000);
    }

    if (r->unk_D1 != 0) {
        sis_mob_emit(at_u32(r->anim), (int32_t)(int16_t)dx,
                     (int32_t)(int16_t)dy, 0x1000);
    }

    /* THE ONE FRAME REACHED WITHOUT A SECOND DEREFERENCE, which is what
     * players.h's note on anim_alt is about: $277A8 pushes the field
     * itself. Mode 6 drops the whole thing sixteen rows first. */
    if (r->flag_d8 != 0 && mode != 0x04 && mode != 0x0A && mode != 0x0B
        && mode != 0x07 && mode != 0x02) {
        if (mode == 0x06) {
            dy = (uint16_t)(row + 0x20);
        }
        sis_mob_emit(r->anim_alt,
                     (int32_t)(int16_t)dx + (int32_t)r->col_bias,
                     (int32_t)(int16_t)dy + 0x10, (int32_t)(int16_t)pal);
    }
}

/* Kind 2: A LOOSE MARBLE. The same tail as a slot and a far simpler
 * front: one sprite through $1A8D2, the five parts, and the auxiliary
 * script. Status 2 draws the record's own frame and anything else draws
 * sis_frame_21f36, which is the one frame in this routine passed as a
 * descriptor rather than found through a pointer. */
static void dl_kind02(int8_t index)
{
    const struct sis_marble_rec *r =
        SIS_AS_CONST(struct sis_marble_rec, dl_rec(SIS_EXTAB_T2_ADDR, index));
    int16_t dx;
    int16_t dy;

    if (r->shadow == 0) {
        return;
    }

    dx = (int16_t)(r->trail[0].w.col + 0x18);
    dy = (int16_t)(r->trail[0].w.row + 0x10);

    if (r->status == 0x02) {
        sis_mob_emit(at_u32(r->script_5A), dx, dy, 0x2800);
    } else {
        sis_mob_emit(SIS_FRAME_21F36_ADDR, dx, dy, 0x2800);
    }

    dl_parts(r->sight, 5);

    if (r->effect_on != 0) {
        sis_mob_emit(at_u32(r->anim_aux), dx, dy, 0x1000);
    }
}

/* Kind 4: A MUNCHER. One sprite and five parts, bounded on the row
 * alone. */
static void dl_kind04(int8_t index)
{
    const struct sis_actor_rec *r =
        SIS_AS_CONST(struct sis_actor_rec, dl_rec(SIS_EXTAB_T4_ADDR, index));
    const int16_t dy = (int16_t)(r->screen.w.row + 0x10);

    if (dy <= -0x20 || dy >= 0x100) {
        return;
    }

    sis_mob_emit(at_u32(r->anim), (int16_t)(r->screen.w.col + 0x18), dy,
                 0x2000);
    dl_parts(r->sight, 5);
}

/* Kinds 7, 8 and 9: THREE KINDS OVER ONE ARRAY, differing only in the
 * attribute they draw with. The row bound is the same for all three. */
static void dl_kind0709(int8_t index, int32_t attr)
{
    const struct sis_mini_rec *r =
        SIS_AS_CONST(struct sis_mini_rec, dl_rec(SIS_EXTAB_MINI_ADDR, index));
    const int16_t dy = (int16_t)(r->screen.w.row + 0x10);

    if (dy <= -0x10 || dy >= 0x100) {
        return;
    }

    sis_mob_emit(at_u32(r->anim), (int16_t)(r->screen.w.col + 0x18), dy,
                 attr);
}

/* Kind $0E: AN ACID POOL. One sprite, a wider row bound than its
 * neighbors and no parts. */
static void dl_kind0e(int8_t index)
{
    const struct sis_acid_rec *r =
        SIS_AS_CONST(struct sis_acid_rec, dl_rec(SIS_EXTAB_T0E_ADDR, index));
    const int16_t dy = (int16_t)(r->screen.w.row + 0x10);

    if (dy <= -0x30 || dy >= 0x120) {
        return;
    }

    sis_mob_emit(at_u32(r->anim), (int16_t)(r->screen.w.col + 0x18), dy,
                 0x3000);
}

/* Kind $0F: A BIRD. One sprite and THREE parts rather than five, which
 * is the array's own length. */
static void dl_kind0f(int8_t index)
{
    const struct sis_bird_rec *r =
        SIS_AS_CONST(struct sis_bird_rec, dl_rec(SIS_EXTAB_T0F_ADDR, index));
    const int16_t dy = (int16_t)(r->screen.w.row + 0x10);

    if (dy <= -0x10 || dy >= 0x100) {
        return;
    }

    sis_mob_emit(at_u32(r->anim), (int16_t)(r->screen.w.col + 0x18), dy,
                 0x3800);
    dl_parts(r->sight, 3);
}

/* Kind $29: A DETACHING PLAYFIELD TILE, reached at its array's base
 * rather than through a pointer table, and the frame comes from the
 * animation cursor the detach walk advances. */
static void dl_kind29(int8_t index)
{
    const struct sis_enemy_rec *recs =
        SIS_AS_CONST(struct sis_enemy_rec, SIS_ENEMYREC_ADDR);
    const struct sis_enemy_rec *r = &recs[index];
    const int16_t dy = (int16_t)(r->screen.w.row + 0x10);

    if (dy <= -0x40 || dy >= 0x100) {
        return;
    }

    sis_mob_emit(at_u32(r->seq), (int16_t)(r->screen.w.col + 0x18), dy,
                 0x2000);
}

/* Kind $2A: A HUD RECORD, two objects from one record and the only arm
 * whose palette comes from the display-list index rather than the
 * record. The style byte picks both the code pair and the column. */
static void dl_kind2a(int8_t index)
{
    const struct sis_hud_rec *recs =
        SIS_AS_CONST(struct sis_hud_rec, SIS_HUDREC_ADDR);
    const struct sis_hud_rec *r = &recs[index];
    const int16_t dy = (int16_t)(r->screen.w.row + 0x10);
    uint16_t code;
    int16_t x;
    int16_t y;

    if (dy <= -0x40 || dy >= 0x100) {
        return;
    }

    if (r->style == 0) {
        code = 0x100;
        x = (int16_t)(r->screen.w.col + 0x0C);
    } else {
        code = 0x102;
        x = (int16_t)(r->screen.w.col + 0x17);
    }
    y = (int16_t)(r->screen.w.row + 0x0B);
    code = (uint16_t)((uint16_t)((uint16_t)(int16_t)index << 11) | code);

    dl_emit(code, dl_pos(x), dl_pos(y));
    dl_emit((uint16_t)(code + 1), dl_pos((int32_t)x + 8), dl_pos(y));
}

/* Kind $2C: A DRIFTING MARBLE, two objects two codes apart. THE ONLY
 * ARM WITH NO BOUND TEST AT ALL, and the only one reading a position
 * with four fractional bits rather than sixteen. */
static void dl_kind2c(int8_t index)
{
    const struct sis_drift_rec *recs =
        SIS_AS_CONST(struct sis_drift_rec, SIS_DRIVEREC_ADDR);
    const struct sis_drift_rec *r = &recs[(uint16_t)(int16_t)index];
    const int16_t col = (int16_t)(r->col >> 4);
    const int16_t row = (int16_t)((int16_t)(r->row >> 4) + 0x10);
    const uint32_t base = (uint32_t)(int32_t)r->code;
    uint32_t pair;

    pair = base | 0x10001u;
    dl_emit((uint16_t)pair, dl_pos((int32_t)col - 8),
            (uint16_t)(dl_pos(row) | (uint16_t)(pair >> 16)));

    pair = base | 0x10003u;
    dl_emit((uint16_t)pair, dl_pos(col),
            (uint16_t)(dl_pos(row) | (uint16_t)(pair >> 16)));
}

/* The drive records, SEVEN KINDS OVER ONE ARRAY. Each picks its own
 * attribute and row bound from the kind, and two of them do more than
 * draw one sprite. */
static void dl_kind03(const struct sis_drive_rec *r)
{
    const int16_t dx = (int16_t)(r->screen.w.col + 0x18);
    const int16_t dy = (int16_t)(r->screen.w.row + 0x10);

    if (dy <= -0x40 || dy >= 0x160) {
        return;
    }

    sis_mob_emit(at_u32(rd_be32(sis_drive_cursors)), dx, dy, 0x3800);
    sis_mob_emit(at_u32(rd_be32(sis_drive_cursors + 4)), dx, dy, 0x3800);
    sis_mob_emit(at_u32(rd_be32(sis_drive_cursors + 8)), dx, dy, 0x3800);
    sis_mob_emit(at_u32(r->anim_shown), dx, dy, 0x3000);
}

static void dl_kind06(const struct sis_drive_rec *r)
{
    const int16_t col = r->screen.w.col;
    const int16_t row = r->screen.w.row;
    const int16_t dy = (int16_t)(row + 0x10);
    const int16_t frame =
        (int16_t)(((int32_t)r->anim_shown - (int32_t)r->anim_a) >> 2);
    int32_t attr;

    if (dy <= -0x40 || dy >= 0x140) {
        return;
    }

    attr = at_u32(r->anim_shown) < SIS_ANIM_220EE_ADDR ? 0x2800 : 0x3800;
    sis_mob_emit(at_u32(r->anim_shown), (int16_t)(col + 0x18), dy, attr);

    /* THE FOUR-OBJECT TAIL, and only for one script. Its codes and row
     * offsets come from the two parallel tables, indexed by how far the
     * shown frame is past the first; a code of $FFFF draws nothing at
     * all, which is what the early frames hold. */
    if (r->anim_a == SIS_ANIM_2227A_ADDR) {
        const uint16_t code =
            SIS_AS_CONST(uint16_t, SIS_KIND6_CODE_ADDR)[frame];

        if (code != 0xFFFF) {
            int16_t x = (int16_t)(col + 0x20);
            int16_t y = (int16_t)((int16_t)(int8_t)SIS_AS_CONST(
                                      int8_t, SIS_KIND6_ROWBIAS_ADDR)[frame]
                                  + row - 0x30);
            int32_t k;

            for (k = 0; k < 4; k++) {
                dl_emit((uint16_t)(code & 0x7FFu),
                        (uint16_t)(dl_pos(x) | 0x8000u),
                        (uint16_t)(dl_pos(y)
                                   | (uint16_t)((uint16_t)(code >> 11) & 7u)));
                x = (int16_t)(x + 8);
                y = (int16_t)(y + 4);
            }
        }
    }
}

/* Kinds $0B and $0D, which the jump table sends to its default arm:
 * one sprite and then TWO HAND-BUILT OBJECTS whose code is a literal
 * $500 and whose column walks the other way for kind $0D. */
static void dl_kinddef(const struct sis_drive_rec *r)
{
    const int16_t col = r->screen.w.col;
    const int16_t row = r->screen.w.row;
    const int16_t dy = (int16_t)(row + 0x10);
    int16_t y;
    uint16_t flip;

    if (dy <= -0x20 || dy >= 0x100) {
        return;
    }

    sis_mob_emit(at_u32(r->anim_shown), (int16_t)(col + 0x18), dy, 0x1800);

    y = (int16_t)(row - 0x30);
    if (r->flavor == 0x0D) {
        y = (int16_t)(row - 0x2C);
    }
    flip = r->flavor == 0x0D ? 0x8000u : 0u;

    dl_emit(0x500, (uint16_t)(dl_pos((int32_t)col + 0x10) | 0x8000u),
            (uint16_t)(dl_pos(y) | 6u | flip));

    y = (int16_t)(r->flavor == 0x0D ? y - 4 : y + 4);

    dl_emit(0x500, (uint16_t)(dl_pos((int32_t)col + 0x18) | 0x8000u),
            (uint16_t)(dl_pos(y) | 6u | flip));
}

/* One queued entry, dispatched on its kind byte. The kinds the ROM's
 * jump table covers are 1 through 15; $29, $2A and $2C are tested
 * after it and everything else draws nothing. */
static void dl_entry(const struct sis_mob *e)
{
    const int8_t index = (int8_t)e->index;

    switch (e->kind) {
    case 0x01:
        dl_kind01(index);
        return;
    case 0x02:
        dl_kind02(index);
        return;
    case 0x04:
        dl_kind04(index);
        return;
    case 0x07:
        dl_kind0709(index, 0x2800);
        return;
    case 0x08:
        dl_kind0709(index, 0x3000);
        return;
    case 0x09:
        dl_kind0709(index, 0x2000);
        return;
    case 0x0E:
        dl_kind0e(index);
        return;
    case 0x0F:
        dl_kind0f(index);
        return;
    case 0x29:
        dl_kind29(index);
        return;
    case 0x2A:
        dl_kind2a(index);
        return;
    case 0x2C:
        dl_kind2c(index);
        return;
    default:
        break;
    }

    /* The drive kinds, which all resolve the same record first. Kinds
     * outside 1 through 15 have already returned above, so an unhandled
     * byte cannot reach this read. */
    if (e->kind >= 0x03 && e->kind <= 0x0D) {
        const struct sis_drive_rec *r = SIS_AS_CONST(
            struct sis_drive_rec, dl_rec(SIS_DRIVETAB_ADDR, index));
        const int16_t dy = (int16_t)(r->screen.w.row + 0x10);

        switch (e->kind) {
        case 0x03:
            dl_kind03(r);
            return;
        case 0x05:
            if (dy > -0x40 && dy < 0x100) {
                sis_mob_emit(at_u32(r->anim_shown),
                             (int16_t)(r->screen.w.col + 0x17), dy, 0x1800);
            }
            return;
        case 0x06:
            dl_kind06(r);
            return;
        case 0x0A:
            if (dy > -0x40 && dy < 0x120) {
                sis_mob_emit(at_u32(r->anim_shown),
                             (int16_t)(r->screen.w.col + 0x18), dy, 0x3000);
            }
            return;
        case 0x0C:
            if (dy > -0x20 && dy < 0x100) {
                sis_mob_emit(at_u32(r->anim_shown),
                             (int16_t)(r->screen.w.col + 0x18), dy, 0x3800);
            }
            return;
        default:
            dl_kinddef(r);
            return;
        }
    }
}

/* $26F3E, tagged for tools/audit.py (FUN_00026f3e). */
void sis_display_build(void)
{
    struct sis_mobbank *const banks =
        SIS_AS(struct sis_mobbank, SIS_MOBRAM_ADDR);
    struct sis_mobbank *page;
    uint16_t staged;
    int32_t i;

    /* Box every queued object, so the sort below has corners to work
     * with. The walk stops at the terminator or at index 31. */
    for (i = 0; i < SIS_DL_SCAN && sis_dlist[i] != 0xFF; i++) {
        sis_mob_box(SIS_AS(struct sis_mob,
                           at_u32(SIS_IDMAP_ADDR
                                  + (uint32_t)((int32_t)(int8_t)sis_dlist[i]
                                               * 4))));
    }

    /* THREE PASSES AND A GATE THAT IS NOT ABOUT SORTING. $26F9C reads
     * sis_attract_count, whose other readers count drifting-marble
     * records, and skips the sort when it is set: the attract screens
     * hand the queue over already ordered. */
    if (sis_attract_count[0] == 0) {
        sis_mob_sortpass(1);
        sis_mob_sortpass(2);
        sis_mob_sortpass(3);
    }

    /* Flip to the page the hardware is NOT showing and publish it.
     * $287B6 forwards sis_pageword to the video register, so this write
     * is what makes the flip happen; the offset below is re-read from
     * the cell rather than taken from the value just written, which is
     * what the ROM does at $26FD6. */
    sis_pageword = (uint16_t)(sis_pageword_live ^ 0x8u);
    staged = sis_pageword;
    page = &banks[(staged >> 3) & 1u];

    /* The sequence stream seeded with its own indices, which is the
     * terminator $26E14 and the hardware both stop on. */
    for (i = 0; i < SIS_DL_INDEXFILL; i++) {
        page->seq[i] = (uint16_t)(uint8_t)i;
    }

    sis_mobcur[2] = page->x;
    sis_mobcur[0] = page->y;
    sis_mobcur[1] = page->attr;
    /* ONE WORD BELOW THE STREAM, $2704C's `subq.l #0x2,A0`, AND IT IS
     * WHAT MAKES THE TERMINATOR WORK. The stream is a linked list: each
     * word is the index of the next object and an entry pointing at
     * itself ends it. Every emitter stores through its cursor and THEN
     * advances - $1A964 is `move.w D7,(A4)+` and the sixteen inline
     * copies do the same - so seeding one word low writes object j's
     * link at seq[j] holding j+1, and the fill above has already put
     * j at every slot, so the first slot the walk does not reach reads
     * as a self-link and stops it. Seeding at the base instead would
     * write j at seq[j], which is the fill's own value, and the list
     * would terminate at the very first object.
     *
     * THE COST IS ONE STRAY WORD. The first store lands at seq[-1],
     * which is x[63], and nothing minds because the list stops at 60.
     *
     * AND x[63] IS HOW IT IS SPELLED, because `seq - 1` is a pointer
     * before an array and undefined however well it works: the four
     * streams are one contiguous hardware block, x ends where seq
     * begins, and the assert under the struct in display_mob.h is what
     * holds the two spellings together. The ROM seeds $A0217E, which is
     * the same word by the same reasoning. */
    sis_mobcur[3] = &page->x[63];
    sis_mobseq = 0;

    for (i = 0; i < SIS_DL_SCAN && sis_dlist[i] != 0xFF
                && sis_mobseq < SIS_DL_SEQMAX;
         i++) {
        dl_entry(SIS_AS_CONST(struct sis_mob,
                              at_u32(SIS_IDMAP_ADDR
                                     + (uint32_t)((int32_t)(int8_t)sis_dlist[i]
                                                  * 4))));
    }

    /* AN EMPTY LIST STILL NEEDS A TERMINATOR. $2821E writes a zero
     * through the row cursor when nothing was emitted, which the
     * hardware reads as the end. */
    if (sis_mobseq == 0) {
        *sis_mobcur[0] = 0;
    }
}
