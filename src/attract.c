/* The attract screens' drifting marbles: $18CD2, which spawns them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "attract.h"

#include "display_mob.h"
#include "memmap.h"
#include "recmap.h"
#include "rng.h"
#include "romcall.h"

/* $18CD2, tagged for tools/audit.py (FUN_00018cd2).
 *
 * SPAWN THE DRIFTING MARBLES. Two long arguments, each read
 * as its LOW BYTE: $18CD6 takes (0x1B,SP) and $18CDA takes (0x1F,SP),
 * which with 20 bytes of registers pushed are the last bytes of the two
 * longs the caller put at (4,SP) and (8,SP).
 *
 * THE KIND BYTE IS A THREE-WAY SWITCH AND THE ORDER OF THE TESTS IS THE
 * WHOLE OF IT. $18CE4 compares against $FF before the loop, and $18D64
 * tests the sign inside it:
 *
 *   - $FF: clear the scene first ($26CFA), then give each object one of
 *     EIGHT kinds at random;
 *   - any other negative: no clear, and one of TWO kinds at random;
 *   - zero or positive: no clear, and that kind for every object.
 *
 * So $FF is not simply "negative with a different bound". It is the
 * only value that calls $26CFA at all, and a port that folded the two
 * negative arms together would spawn into whatever the last scene left
 * behind.
 *
 * EVERY POSITION IS RANDOM AND EVERY FIELD IS BOUNDED DIFFERENTLY.
 * $13A98 returns a value below the bound it is handed, and the four
 * calls here hand it $100, $80, $60 and $60. The x bound is also the
 * only one MASKED afterwards ($18D04's `andi.l #$FF`), which is dead
 * arithmetic against a bound of $100 and is kept because the ROM's
 * instruction is what this transcribes.
 *
 * THE VELOCITIES ARE PUSHED OFF ZERO BY A WHOLE UNIT, and in the
 * direction they already point: $18D34's `bge` adds $10 and the other
 * arm subtracts it. A random in [0,$60) less $30 is in [-$30,$30), so
 * without that step an object could be given a velocity of nearly zero
 * and would sit still. Signing it the other way would pull every slow
 * object through zero and reverse it. */
void sis_attract_spawn(int32_t count, int32_t kind)
{
    struct sis_attract_marble *b = sis_attract_all();
    int8_t n = (int8_t)count;
    int8_t k = (int8_t)kind;
    int8_t i;

    /* $18CE4-$18CEA. Before the loop, and only for $FF. */
    if (k == (int8_t)0xFF) {
        sis_rom_26cfa();
    }

    for (i = 0; i != n; i++) {
        int16_t v;

        /* $18CFC-$18D10. */
        b->x = (int16_t)(((sis_rand(0x100) & 0xFF) + 0x24) * 0x10);

        /* $18D12-$18D1E. */
        b->y = (int16_t)((sis_rand(0x80) + 0x30) * 0x10);

        /* $18D22-$18D44. */
        v = (int16_t)(sis_rand(0x60) - 0x30);
        b->dx = (int16_t)(v < 0 ? v - 0x10 : v + 0x10);

        /* $18D44-$18D64. */
        v = (int16_t)(sis_rand(0x60) - 0x30);
        b->dy = (int16_t)(v < 0 ? v - 0x10 : v + 0x10);

        /* $18D64-$18D90. */
        if (k < 0) {
            v = (int16_t)sis_rand(k == (int8_t)0xFF ? 8 : 2);
        } else {
            v = (int16_t)k;
        }

        /* $18D92-$18D9A. */
        b->kind = (int16_t)((uint16_t)v << 11);

        /* $18D9E-$18DAA. TYPE $2C, and the index is the loop counter
         * sign-extended from a byte, so a count above 127 would hand
         * the list a negative index. */
        sis_mob_add(0x2C, (int32_t)(int16_t)i);

        b++;
    }

    /* $18DBE. The count last, after every record is written: a reader
     * that saw it early would walk records not yet filled in. */
    sis_attract_count[0] = (uint8_t)n;
}
