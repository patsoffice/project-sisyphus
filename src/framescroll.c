/* $13EE6: the frame's scroll, decided and then painted.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See framescroll.h for why this is its own file.
 */

#include "framescroll.h"

#include "level.h"
#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "romabi.h"
#include "scroll.h"
#include "slapstic.h"
#include "tile.h"
#include "upload.h"

/* The three step sizes, 1, 2 and 4. The odd elements are the padding
 * between them and belong to no reader; $142E0, $14302 and $14312 each
 * read the byte at an EVEN address, which is why the stride is two. */
#define RAMP1 sis_scroll_ramp[0]
#define RAMP2 sis_scroll_ramp[2]
#define RAMP4 sis_scroll_ramp[4]

/* The two bases, 72 up and 168 down, and the two widenings, 16 and 48. */
#define BASE_UP   ((int16_t)at_u16(SIS_ROWBOUND_ADDR))
#define BASE_DOWN ((int16_t)at_u16(SIS_ROWBOUND_ADDR + 2u))
#define MARGIN_S  (sis_scroll_margin[0])
#define MARGIN_L  (sis_scroll_margin[1])

/* How far down the level the camera is, in rows. $13F02 and $13F5A both
 * compute it, and both mask to $7FFF after the shift. */
static int16_t camera_span(void)
{
    const struct sis_level_header *const hdr = sis_lvlrec;

    return (int16_t)((uint16_t)(uint32_t)
                     ((sis_camtotal - (int32_t)(int16_t)rd_be16(hdr->origin))
                      >> 3)
                     & 0x7FFFu);
}

/* THE BOUND IS TESTED BEFORE THE DIRECTION IS APPLIED, which is the one
 * thing about this arithmetic that is easy to get wrong: $13F0E tests
 * span - 1 and only then does $13F16 replace it with span + $1F going
 * up. A span of 0 therefore paints nothing EVEN GOING UP, where span +
 * $1F would be a perfectly good row $1F. diff_13ee6's p3 is that case.
 *
 * Answers -1 when there is no row to paint. */
static int16_t row_index(int16_t span)
{
    if ((int16_t)(span - 1) < 0) {
        return -1;
    }
    if (sis_scroll_dir[0] == 1u) {
        return (int16_t)(span + 0x1F);
    }
    return (int16_t)(span - 1);
}

/* The overlay a second record asks for on top of the row, gated on
 * sis_drawn_frame being set. Live in attract: the cell holds $16658
 * from about frame 420, and the record's +$1F is $11 there, so the
 * COPY arm below is the one the game takes. */
static void paint_overlay(int16_t span)
{
    const uint32_t rec = at_u32(SIS_DRAW_REC_ADDR);
    const uint8_t kind = at_b(rec + 0x1Fu);
    const uint32_t dest = SIS_TILEROW_ADDR
                          + (uint32_t)(int32_t)((int16_t)at_u16(rec + 0x26u)
                                                * 2);
    uint32_t src = at_u32(at_u32(SIS_DRAWN_FRAME_ADDR));
    int16_t count;
    int16_t limit;
    int16_t idx;

    if (kind == 0x19u) {
        count = 0x24;
        limit = 0x1E;
    } else {
        count = (int16_t)(int8_t)at_b(src);
        limit = (int16_t)(int8_t)at_b(src + 1u);
        src += 2u;
    }

    /* The same before-the-direction test as row_index, against the
     * overlay's own row rather than the level's: $13F5A takes the span
     * off the record's +$28 first. */
    {
        const int16_t own = (int16_t)(span - (int16_t)at_u16(rec + 0x28u));

        if ((int16_t)(own - 1) < 0) {
            return;
        }
        if (sis_scroll_dir[0] == 1u) {
            idx = (int16_t)(own + 0x1F);
        } else {
            idx = (int16_t)(own - 1);
        }
    }
    if (idx >= limit) {
        return;
    }

    if (kind == 0x19u) {
        /* THE LEVEL DIRECTORY'S SIXTH LONG IS THE RECORD HERE, not
         * sis_lvlrec: $13FD4 reaches it through $2BE14, and the pen
         * index carries a fixed $4E. The directory's sixth ENTRY, not
         * $2BE14, and its own fields rather than +$4 and +$2A: the
         * whole-program cartridge relocates the blob. */
        const struct sis_level_header *const alt = sis_level_data[5];

        sis_decode_tile(dest,
                        SIS_TILE_BITS_ADDR
                        + (uint32_t)(int32_t)(int16_t)at_u16(
                            alt->tilesrc_ptr
                            + (uint32_t)(int32_t)((idx + (int16_t)src) * 2)),
                        SIS_OFF(sis_tile_pens)
                        + at_b(alt->pensrc_ptr + 0x4Eu
                               + (uint32_t)idx));
    } else {
        /* A straight word copy of the record's own row, not a decode. */
        uint32_t s = src + (uint32_t)(int32_t)(count * idx * 2);
        uint32_t d = dest;
        int16_t n;

        for (n = 0; n != count; n++) {
            at_put16(d, at_u16(s));
            s += 2u;
            d += 2u;
        }
    }
}

/* Where in the tilemap the decoded row lands. The three arms wrap it
 * inside the 8 KB of tilemap RAM, one row of $80 bytes at a time. */
static uint32_t row_dest(void)
{
    const int32_t base = (int32_t)(((int16_t)sis_yscroll >> 3) * 0x80);
    uint32_t p = (uint32_t)(base + (int32_t)SIS_PLAYFIELD_ADDR - 0x7A);

    if (sis_scroll_dir[0] == 1u) {
        p = (uint32_t)(base + (int32_t)SIS_PLAYFIELD_ADDR + 0xF86);
        if (p > SIS_PLAYFIELD_ADDR + 0x1FFFu) {
            p = (uint32_t)(base + (int32_t)SIS_PLAYFIELD_ADDR - 0x107A);
        }
    } else if (p < SIS_PLAYFIELD_ADDR) {
        p = (uint32_t)(base + (int32_t)SIS_PLAYFIELD_ADDR + 0x1F86);
    }
    return p;
}

/* $13EFA: decode the row a previous step exposed and blit it. */
static void paint_row(void)
{
    const int16_t span = camera_span();
    const int16_t idx = row_index(span);

    sis_bank_read((int32_t)(int16_t)sis_access_fixed_arg);
    if (idx >= 0) {
        const struct sis_level_header *const hdr = sis_lvlrec;
        uint32_t d;
        uint32_t s;
        int16_t n;

        sis_decode_tile(SIS_TILEROW_ADDR,
                        SIS_TILE_BITS_ADDR
                        + (uint32_t)(int32_t)(int16_t)at_u16(
                            hdr->tilesrc_ptr
                            + (uint32_t)(int32_t)(idx * 2)),
                        SIS_OFF(sis_tile_pens)
                        + at_b(hdr->pensrc_ptr + (uint32_t)idx));

        if (at_u32(SIS_DRAWN_FRAME_ADDR) != 0u) {
            paint_overlay(span);
        }

        d = row_dest();
        s = SIS_TILEROW_ADDR;
        for (n = 0; n != 0x24; n++) {
            at_put16(d, at_u16(s));
            s += 2u;
            d += 2u;
        }
    }
    sis_row_request[0] = 0u;
    sis_bank_read((int32_t)(int16_t)sis_access_idx_arg);
}

/* THE ACCUMULATOR INVERTS ON LEVEL 4. Every other level seeds $7000 and
 * keeps the SMALLEST display row, so the camera follows whichever
 * player is furthest up the course; level 4 seeds $9000 and keeps the
 * LARGEST, so it follows the one furthest down. Both seeds are
 * impossible in the direction they scan, which is what makes them
 * seeds rather than candidates.
 *
 * THREE GATES AND THEY ARE NOT ONE TEST: the slot must be live, must
 * not be a support_state of 2 whose unk_08 has gone non-positive, and
 * its mode must be one of 0, 1, 3, 4 or 5. diff_13ee6's j5 takes each
 * in turn. */
static int16_t scan_slots(int16_t seed)
{
    const int level4 = (sis_level == 4u);
    int16_t acc = seed;
    uint16_t i;

    for (i = 0; i != sis_nslots; i++) {
        const struct sis_player_rec *const p = &sis_slots[i];
        const int16_t row = p->trail[0].w.row;
        const uint8_t md = p->mode;

        if (p->status == 1u
            && (p->support_state != 2u || (int32_t)p->unk_08.all > 0)
            && (md == 0u || md == 1u || md == 4u || md == 5u || md == 3u)) {
            if (level4) {
                if (acc < row) {
                    acc = row;
                }
            } else if (row < acc) {
                acc = row;
            }
        }
    }
    return acc;
}

/* The distance still owed, seeded from the ramp the first frame the
 * scan comes up empty. The step the LAST frame took picks which
 * threshold: a 4 widens the base by 48, a 2 by 16, anything else takes
 * the base alone. */
static int16_t owed(void)
{
    const int up = (sis_scroll_dir[0] == 1u);

    if (at_u16(SIS_SCROLL_PENDING_ADDR) == 0u) {
        const uint8_t st = sis_scroll_step[0];
        int16_t v;

        if (st == RAMP4) {
            if (up) {
                v = (int16_t)(BASE_UP - MARGIN_L);
            } else {
                v = (int16_t)(BASE_DOWN + MARGIN_L);
            }
        } else if (st == RAMP2) {
            if (up) {
                v = (int16_t)(BASE_UP - MARGIN_S);
            } else {
                v = (int16_t)(BASE_DOWN + MARGIN_S);
            }
        } else if (up) {
            v = BASE_UP;
        } else {
            v = BASE_DOWN;
        }
        at_put16(SIS_SCROLL_PENDING_ADDR, (uint16_t)v);
    }
    return (int16_t)at_u16(SIS_SCROLL_PENDING_ADDR);
}

/* $13EE6 (FUN_00013ee6): one frame of the scroll, decided and painted.
 *
 * TWO EARLY RETURNS AND THEY ARE NOT ONE TEST. The first is the gate at
 * the top, the second the scan that did not move the accumulator, and
 * BOTH are qualified by the arm byte: a move already under way carries
 * on after the thing that started it has stopped asking. diff_13ee6's
 * j0, j1 and j6 split them. */
void sis_frame_scroll(void)
{
    int16_t seed;
    int16_t acc;
    int16_t pos;
    int16_t row;
    uint8_t dir;

    sis_upload();

    if (sis_row_request[0] != 0u) {
        paint_row();
    }

    /* THE FIRST OF TWO EARLY RETURNS, and the two halves of this test
     * are not one test: a set low three bits returns ONLY when the arm
     * byte is also clear, so a move already under way carries on. */
    if ((at_u32(SIS_RAM_010_ADDR) & 7u) != 0u && sis_scroll_armed[0] == 0u) {
        return;
    }

    seed = (sis_level == 4u) ? (int16_t)-0x7000 : (int16_t)0x7000;
    acc = scan_slots(seed);

    /* The second early return, on the same pattern. */
    if (acc == seed && sis_scroll_armed[0] == 0u) {
        return;
    }

    if (acc == seed) {
        acc = owed();
    } else {
        at_put16(SIS_SCROLL_PENDING_ADDR, 0u);
    }

    dir = 0u;
    pos = (int16_t)sis_yscroll;
    row = (int16_t)at_u16(SIS_CAMTOTAL_ADDR + 2u);

    if ((acc < BASE_UP && acc != seed)
        || (sis_scroll_armed[0] != 0u && sis_scroll_dir[0] == 1u)) {
        if (acc < (int16_t)(BASE_UP - MARGIN_L)) {
            sis_scroll_step[0] = RAMP4;
        } else if (acc < (int16_t)(BASE_UP - MARGIN_S)) {
            sis_scroll_step[0] = RAMP2;
        } else if (BASE_UP < acc) {
            sis_scroll_step[0] = RAMP1;
        }
        pos = (int16_t)(sis_scroll_step[0] + sis_yscroll);
        if (pos > 0x1FF) {
            pos = (int16_t)(pos - 0x200);
        }
        row = (int16_t)(sis_scroll_step[0]
                        + at_u16(SIS_CAMTOTAL_ADDR + 2u));
        dir = 1u;
        if ((int32_t)(int16_t)rd_be16(sis_lvlrec->origin)
                + (int32_t)(int16_t)rd_be16(sis_lvlrec->extra)
            < (int32_t)row) {
            sis_scroll_armed[0] = 0u;
            pos = (int16_t)sis_yscroll;
            row = (int16_t)at_u16(SIS_CAMTOTAL_ADDR + 2u);
        } else if (((int16_t)sis_yscroll >> 3) != (pos >> 3)) {
            sis_row_request[0] = 1u;
        }
    } else if ((BASE_DOWN < acc && acc != seed)
               || (sis_scroll_armed[0] != 0u && sis_scroll_dir[0] == 0xFFu)) {
        if ((int16_t)(BASE_DOWN + MARGIN_L) < acc) {
            sis_scroll_step[0] = RAMP4;
        } else if ((int16_t)(BASE_DOWN + MARGIN_S) < acc) {
            sis_scroll_step[0] = RAMP2;
        } else if (acc < BASE_DOWN) {
            sis_scroll_step[0] = RAMP1;
        }
        pos = (int16_t)(sis_yscroll - sis_scroll_step[0]);
        if (pos < 0) {
            pos = (int16_t)(pos + 0x200);
        }
        row = (int16_t)(at_u16(SIS_CAMTOTAL_ADDR + 2u)
                        - sis_scroll_step[0]);
        dir = 0xFFu;
        if (row < (int16_t)rd_be16(sis_lvlrec->origin)) {
            sis_scroll_armed[0] = 0u;
            pos = (int16_t)sis_yscroll;
            row = (int16_t)at_u16(SIS_CAMTOTAL_ADDR + 2u);
        } else if (((int16_t)sis_yscroll >> 3) != (pos >> 3)) {
            sis_row_request[0] = 1u;
        }
    }

    if ((int32_t)row != sis_camtotal) {
        sis_scroll_cross(sis_camtotal, (int32_t)row);
        sis_camtotal = (int32_t)row;
        if (at_u16(SIS_SCROLL_PENDING_ADDR) != 0u) {
            /* The owed distance is paid down by the step just taken. */
            if (sis_scroll_dir[0] == 1u) {
                at_put16(SIS_SCROLL_PENDING_ADDR,
                         (uint16_t)(sis_scroll_step[0]
                                    + at_u16(SIS_SCROLL_PENDING_ADDR)));
            } else {
                at_put16(SIS_SCROLL_PENDING_ADDR,
                         (uint16_t)(at_u16(SIS_SCROLL_PENDING_ADDR)
                                    - sis_scroll_step[0]));
            }
        }
        sis_scroll_armed[0] = 1u;
        sis_yscroll = (uint16_t)pos;
        sis_scroll_dir[0] = dir;
    }

    /* THE ARM IS DROPPED INSIDE A SIXTEEN-UNIT MARGIN, which is what
     * stops the camera hunting around the players once it has caught
     * up with them. */
    if (acc != seed
        && ((BASE_UP + 0x10 < acc && sis_scroll_dir[0] == 1u)
            || (acc < (int16_t)(BASE_DOWN - 0x10)
                && sis_scroll_dir[0] == 0xFFu))) {
        sis_scroll_armed[0] = 0u;
    }
}
