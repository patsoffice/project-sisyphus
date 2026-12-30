/* initials.c - $11B18, the high score initials entry.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "initials.h"

#include <stdint.h>

#include "attract.h"       /* sis_attract_spawn, $18CD2 */
#include "bios.h"          /* bios_vaddr, the modeled $224 */
#include "mathops.h"       /* sis_labs, $1216A */
#include "input.h"         /* struct sis_dbnc, for the edge latch */
#include "membus.h"
#include "textdesc.h"
#include "memmap.h"
#include "pace.h"          /* sis_frame_wait, $28DEA */
#include "speed.h"         /* sis_effort_pick, $180BE */
#include "players.h"
#include "recmap.h"
#include "romcall.h"       /* sis_rom_1c6, _142, _1b4, _118 */
#include "score.h"         /* sis_num_print, sis_glyph_place, the record */
#include "sndcue.h"        /* sis_sound_request, $158AC */
#include "text.h"          /* sis_print_string, $286B0 */

/* The row everything but the score line sits on, and the column the
 * first letter takes. Each letter is TWO columns on. */
#define NAME_ROW  6
#define NAME_COL  0x0D
#define NAME_STEP 2

/* Selected and deselected, which is the only difference between the
 * letter the cursor is on and the other two. */
#define ATTR_ON  0x1400
#define ATTR_OFF 0x1000

/* The two descriptors the screen registers on the way in and retires on
 * the way out. */

/* RANK TEN MEANS NO PLACE, and it is not the -1 the insert answers for
 * the same condition. */
#define RANK_NONE 10

/* Backspace, which is a letter value and not a key: stepping past 'Z'
 * or below 'A' on any cursor but the first lands here, and pressing the
 * button on it walks the cursor back. */
#define CH_BACK 0x08

/* Draw one letter of the name, selected or not. $28FA0 reads the
 * character out of the text descriptor's own scratch buffer, so the
 * byte is staged there first and NUL terminated. */
static void place_letter(uint8_t cursor, char ch, int32_t attr)
{
    const uint32_t buf = sis_textdesc.text;

    at_putb(buf, (uint8_t)ch);
    at_putb(buf + 1u, 0u);
    sis_glyph_place((int32_t)(int16_t)cursor * NAME_STEP + NAME_COL,
                    NAME_ROW, attr);
}

/* THE WRAP TABLE, AND EVERY ARM OF IT IS A SEPARATE EQUALITY. The step
 * has already moved the character by one; these six values are what it
 * can land on that is not a letter.
 *
 * TWO OF THEM DEPEND ON THE CURSOR. $5B is one past 'Z' and $1F is one
 * below the backspace glyph: on the first letter there is nothing to go
 * back to, so they wrap to a space and to 'Z'; anywhere else they land
 * on the backspace. That is the only way to reach it. */
static char wrap_letter(char ch, uint8_t cursor)
{
    if (ch == 0x09) {
        return 0x20;            /* one past the space, back to a space */
    }
    if (ch == 0x21) {
        return 0x41;            /* one past the space going up: 'A' */
    }
    if (ch == 0x5B) {           /* one past 'Z' */
        if (cursor != 0u) {
            return CH_BACK;
        }
        return 0x20;
    }
    if (ch == 0x07) {
        return 0x5A;            /* one below the backspace: 'Z' */
    }
    if (ch == 0x1F) {           /* one below the space going down */
        if (cursor != 0u) {
            return CH_BACK;
        }
        return 0x5A;
    }
    if (ch == 0x40) {
        return 0x20;            /* one below 'A' */
    }
    return ch;
}

/* $11B18 (FUN_00011b18): the player placed, so take three letters.
 *
 * THE RANK IS THE GATE AND THE SCREEN IS EVERYTHING AFTER IT. BIOS $1C6
 * answers where the score places, or ten for a score that does not, and
 * on ten this returns 0 having drawn nothing. diff_11b18's j0 is that
 * path and it is one call long.
 *
 * THE LOOP ENDS TWO WAYS and only one of them is the player's: the
 * cursor passing the third letter, or the clock at sis_countdown
 * reaching -1. The clock is set to 45 seconds on the way in and stopped
 * with $FF in its sixths on the way out, the same mechanism $16A20
 * uses on the per-player clocks. */
int32_t sis_initials_enter(struct sis_player_rec *rec)
{
    struct sis_hiscore_rec entry;
    uint8_t cursor = 0u;
    uint8_t frames;
    int8_t accum;
    int8_t rank;
    uint32_t at;
    uint32_t k;
    uint8_t i;

    rank = (int8_t)sis_rom_1c6((int32_t)rec->score);
    if (rank == (int8_t)RANK_NONE) {
        return 0;
    }

    sis_attract_spawn(6, (int32_t)(int16_t)(int8_t)rec->index);
    if (at_b(SIS_RAM_3E8_ADDR) != 0u) {
        sis_sound_request(0x1A);
    }
    sis_scores_show((int32_t)(int16_t)rank);
    ++sis_heartbeat[0];

    if (sis_nslots == 2u) {
        int32_t attr;

        /* The attribute is the SLOT's, as everywhere else. */
        if (rec->index != 0u) {
            attr = 0x2400;
        } else {
            attr = 0x2000;
        }
        sis_print_string(at_u32(SIS_SIDELABEL_ADDR
                                + ((uint32_t)rec->index * 4u)),
                         0x0C, 4, attr);
    }

    /* Clear the table row this entry is about to occupy. */
    at = bios_vaddr(NAME_COL, (int8_t)(rank + NAME_COL));
    for (k = 0u; k != 0x10u; ++k) {
        at_put16(at + k * 2u, 0u);
    }

    /* THE SCORE AND THE NAME ARE ONE BLOCK, because BIOS $1B4 is handed
     * a pointer to it and reads the score at +$0 and the letters at +$4.
     * Copying the name out and back is what lets the player abandon the
     * entry without the record changing. */
    entry.score = rec->score;
    /* THREE AND THE TERMINATOR SEPARATELY, because the record's fourth
     * byte is the NUL and struct sis_hiscore_rec models it as `pad`
     * rather than a fourth letter. Atari's loop walks all four and stops
     * on the zero; walking three and setting the terminator reaches the
     * same bytes without indexing past the field. */
    entry.initials[0] = '\0';
    entry.initials[1] = '\0';
    entry.initials[2] = '\0';
    for (i = 0u; i != 3u; ++i) {
        if (rec->initials[i] == 0u) {
            break;
        }
        entry.initials[i] = (char)rec->initials[i];
    }
    entry.pad = 0u;

    /* " #N " or "#10 ", then the name. RANK 9 DROPS THE LEADING SPACE so
     * that two digits still fill four columns. */
    {
        uint32_t p = sis_textdesc.text;

        if (rank != 9) {
            at_putb(p, 0x20u);
            ++p;
        }
        at_putb(p, 0x23u);
        ++p;
        if (rank == 9) {
            at_putb(p, 0x31u);
            at_putb(p + 1u, 0x30u);
            p += 2u;
        } else {
            at_putb(p, (uint8_t)(0x30 + rank + 1));
            ++p;
        }
        at_putb(p, 0x20u);
        ++p;
        for (i = 0u; i != 3u; ++i) {
            if (entry.initials[i] == 0) {
                break;
            }
            at_putb(p, (uint8_t)entry.initials[i]);
            ++p;
        }
        at_putb(p, 0u);
    }

    sis_glyph_place(6, NAME_ROW, ATTR_OFF);
    sis_num_print((int32_t)entry.score, 0, 0x13, NAME_ROW, 7, ATTR_OFF);
    sis_rom_142(SIS_OFF(sis_advancedesc), ATTR_ON);
    sis_rom_142(SIS_OFF(sis_ranksdesc), ATTR_ON);

    /* 45 seconds, nine tenths and five sixths: a fresh clock. */
    sis_countdown.secs = 0x2D;
    sis_countdown.tenths = 9;
    sis_countdown.sixths = 5;

    accum = 0;
    frames = 0u;
    place_letter(0u, entry.initials[0], ATTR_ON);
    sis_inputdbnc.edges = 0u;

    while ((int8_t)cursor < 3 && sis_countdown.secs != -1) {
        uint8_t prev;

        sis_frame_wait();
        ++frames;
        if (sis_nslots == 1u) {
            sis_effort_pick();
        } else {
            at_putb(SIS_EFFORTPAIR_ADDR, (uint8_t)rec->ball_dx);
            at_putb(SIS_EFFORTPAIR_ADDR + 1u, (uint8_t)rec->ball_dy);
        }
        prev = cursor;

        /* ONCE EVERY TEN FRAMES, and what it accumulates is -2x. The ROM
         * computes BOTH isometric axes - (-x - y) and (-x + y) - and
         * then adds them, which cancels y exactly. Atari wrote the
         * projection and used one axis of it. */
        if (frames == 10u) {
            const int8_t x = (int8_t)at_b(SIS_EFFORTPAIR_ADDR);
            const int8_t y = (int8_t)at_b(SIS_EFFORTPAIR_ADDR + 1u);

            accum = (int8_t)(accum + (int8_t)((int8_t)(-x - y)
                                              + (int8_t)(-x + y)));
            frames = 0u;
            if (accum > 0x20) {
                accum = 0x20;
            }
            if (accum < -0x20) {
                accum = -0x20;
            }
            if (sis_labs((int32_t)(int16_t)accum) > 12) {
                char ch = entry.initials[cursor];

                if (accum > 0) {
                    accum = (int8_t)(accum - 12);
                    ch = (char)(ch + 1);
                } else {
                    accum = (int8_t)(accum + 12);
                    ch = (char)(ch - 1);
                }
                ch = wrap_letter(ch, cursor);
                entry.initials[cursor] = ch;
                place_letter(cursor, ch, ATTR_ON);
            }
        }

        /* THE LATCH RECORDS RELEASES, NOT PRESSES, and `& 3` takes
         * either button. Pressing it on the backspace glyph puts a space
         * there and walks back; anywhere else it moves on. */
        if ((sis_inputdbnc.edges & 3u) != 0u) {
            sis_inputdbnc.edges = 0u;
            if (entry.initials[cursor] == (char)CH_BACK) {
                entry.initials[cursor] = ' ';
                --cursor;
            } else {
                ++cursor;
            }
        }

        if (prev != cursor) {
            place_letter(prev, entry.initials[prev], ATTR_OFF);
            if ((int8_t)cursor < 3) {
                place_letter(cursor, entry.initials[cursor], ATTR_ON);
            }
        }
    }

    sis_countdown.sixths = -1;
    /* A BACKSPACE LEFT IN THE NAME IS A SPACE, which is what the clock
     * running out on one would otherwise store. */
    for (i = 0u; i != 3u; ++i) {
        if (entry.initials[i] == (char)CH_BACK) {
            entry.initials[i] = ' ';
        }
    }

    sis_rom_1b4((int32_t)(int16_t)rank, (uint32_t)(uintptr_t)&entry);

    for (i = 0u; i != 3u; ++i) {
        rec->initials[i] = (uint8_t)entry.initials[i];
        if (entry.initials[i] == 0) {
            break;
        }
    }
    rec->initials[3] = 0u;

    /* Take the screen down: the two text rows, the score field's two,
     * and the side label when there was one. */
    at = bios_vaddr(0, 6);
    for (k = 0u; k != 0x2Au; ++k) {
        at_put16(at + k * 2u, 0u);
    }
    at = bios_vaddr(0, 7);
    for (k = 0u; k != 0x2Au; ++k) {
        at_put16(at + k * 2u, 0u);
    }
    sis_rom_118(SIS_OFF(sis_advancedesc));
    sis_rom_118(SIS_OFF(sis_ranksdesc));
    at = bios_vaddr(0x13, 0);
    for (k = 0u; k != 4u; ++k) {
        at_put16(at + k * 2u, 0u);
    }
    at = bios_vaddr(0x13, 1);
    for (k = 0u; k != 4u; ++k) {
        at_put16(at + k * 2u, 0u);
    }
    if (sis_nslots == 2u) {
        at = bios_vaddr(0x0C, 4);
        for (k = 0u; k != 0x10u; ++k) {
            at_put16(at + k * 2u, 0u);
        }
    }

    sis_scores_show(-1);
    return 1;
}
