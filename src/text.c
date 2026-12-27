/* The BIOS text descriptors: $28580, which points the four of them at
 * their string buffers.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stddef.h>
#include <stdint.h>

#include "bios.h"
#include "membus.h"
#include "memmap.h"
#include "romcall.h"
#include "text.h"

/* ABOVE THE TAGGED COMMENT AND NOT BESIDE THE STORES, which is a
 * tooling constraint rather than a style one: tools/romargs.py binds a
 * `(FUN_000xxxxx)` tag to the next function it sees, so this helper
 * sitting between $28580's comment and sis_text_init was audited as the
 * port of $28580 and reported two surplus parameters against its zero
 * arguments. Moving it back fails `make audit`.
 *
 * One `move.l` into a descriptor's text pointer, which is what the ROM
 * writes and what assigning the field does NOT produce: struct
 * bios_desc_rec is `__attribute__((packed))` so that its pointer sits at
 * +2 of a seven-byte record, and packed gives every field an alignment
 * of 1, so `desc.text = buf` compiles to a `clr.b` and three `move.b`.
 * Four of those per store against one. The offsetof keeps the field
 * named rather than writing a 2 here: moving `text` moves this. */
static void point_at(uint32_t desc, uint32_t buf)
{
    at_put32(desc + offsetof(struct bios_desc_rec, text), buf);
}

/* $28580, tagged for tools/audit.py (FUN_00028580).
 *
 * PAIR THE DESCRIPTORS WITH THEIR BUFFERS. One BIOS call and four
 * stores, which is the whole routine: $28580 calls $14E and $28586
 * through $285A4 write one long each into the +2 of the four
 * descriptors $400410, $40041C, $400428 and $400434.
 *
 * $14E CLEARS THE ALPHA LAYER AND THE BLITTER'S WORKSPACE. It lands at
 * $31D0, which zeroes $401F00 to $401F42 - the scratch the map's note
 * on that range calls the blitter's own - and then every word of
 * $A03000 to $A03F00, the alpha RAM. So the order matters: the clear
 * goes first and the pointers are written into a workspace that has
 * just been zeroed.
 *
 * THE FOUR PAIRINGS ARE WHY THE BUFFER CELLS HAVE THEIR LENGTHS. Each
 * buffer runs from its own pointer to the next one this routine writes,
 * which is what bounds sis_printbuf at 36 and sis_textbuf at 18; the
 * map's notes on them cite these four instructions rather than a
 * measurement of any string. */
void sis_text_init(void)
{
    sis_rom_14e();

    point_at(SIS_PRINTDESC_ADDR, SIS_PRINTBUF_ADDR);
    point_at(SIS_TEXTDESC_ADDR, SIS_TEXTBUF_ADDR);
    point_at(SIS_COINDESC_ADDR, SIS_COINSTR_ADDR);
    point_at(SIS_BLITDESC_ADDR, SIS_BLITBUF_ADDR);
}
