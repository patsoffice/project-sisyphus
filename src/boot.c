/* boot.c - the cartridge entry helper.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "boot.h"

#include "memmap.h"
#include "recmap.h"

struct bios_vmode sis_boot_vmode;

/* THE SLICE IS THE MOTHERBOARD'S, at a fixed address, so it is a map
 * cell rather than something a caller hands down. On the cartridge
 * bios_vmode does not read it at all: the real service writes the
 * slice itself and `s` is only there for the host model, which has
 * to write what the board's $4D98 would have. */
static const struct bios_slice sis_boot_slice = { SIS_BIOSSLICE_ADDR };

/* $100E0, tagged for tools/audit.py (FUN_000100E0).
 *
 * TWO CALL SITES AND THEY ARE THE TWO WAYS IN. $100CC is the
 * cartridge entry itself, which seeds sis_ram_3b6 at -1 and the page
 * word at $80 before calling, then jumps to $117B2; $1464A calls it
 * on the way back to attract.
 *
 * THE PAGE WORD IS ZERO-EXTENDED, NOT SIGN-EXTENDED. $100E0 clears
 * all of D0 with a moveq before the move.w, so a page word of $8000
 * arrives at the service as $00008000 and not $FFFF8000. Only the low
 * word reaches $4D98 either way, which is why bios_vmode takes it as
 * a uint16_t; the extension matters for the long the ROM pushes and
 * not for what the service reads.
 *
 * THE SERVICE RUNS BEFORE THE THREE CELLS, and the order is not
 * cosmetic: $4D98 posts a 255 event into the slice's event ring, and
 * that event is the only thing that clears sis_snd_disable. Arming
 * the cell at 300 first and letting the service post afterwards is
 * what the ROM does; src/bios.c records what went wrong when the
 * service was modeled rather than performed. */
void sis_boot_screen(void)
{
    bios_vmode(&sis_boot_slice, &sis_boot_vmode, sis_pageword_live, 0);

    sis_ram_3b6 = (uint16_t)(sis_ram_3b6 + 1u);
    sis_ram_3b2[0] = 0;
    sis_snd_disable = 300;
}

/* $10146, tagged for tools/audit.py (FUN_00010146).
 *
 * ONE CALL SITE, in $117B2's attract loop, and it polls the same BIOS
 * event ring $100E0's service posts into.
 *
 * THE WHOLE LONG IS COMPARED AGAINST -1. $1014C is a cmpi.l, and only
 * the empty answer matches it: bios_popev leaves a popped byte in the
 * low bits with the rest zero, so no real event can look like the
 * empty one however high the byte.
 *
 * THE FIRST TWO TESTS ARE AN AND, NOT A CHAIN, and this is the
 * reading that is easy to get wrong. $1015A falls through to the flag
 * arm when the timer is clear, and $10160 falls through to the SAME
 * place when the event is not 255. An armed timer does not swallow
 * the event; it only gets the chance to consume a 255.
 *
 * THE 255 TEST IS A WORD. $1015C is a cmpi.w against $00FF, so an
 * event of $01FF would match it. bios_popev cannot produce one, and
 * the port compares the same width rather than narrowing to a byte
 * and agreeing by luck.
 *
 * THE COUNT IS A BYTE AND $10186 IS AN ADDQ.B, so 255 wraps to 0
 * rather than carrying into sis_ram_3b5, which nothing reads. */
void sis_boot_poll(void)
{
    int32_t ev = bios_popev(&sis_boot_slice);

    if (ev == -1)
        return;

    if (sis_snd_disable != 0u && (uint16_t)ev == 0x00FFu) {
        sis_snd_disable = 0;
        return;
    }

    if (sis_ram_3b2[0] != 0u && ((uint16_t)ev & 7u) == 0u) {
        sis_ram_3b2[0] = 0;
        sis_ram_3b4[0] = 0;
        return;
    }

    sis_ram_3b4[0] = (uint8_t)(sis_ram_3b4[0] + 1u);
}
