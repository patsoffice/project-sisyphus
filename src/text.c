/* The BIOS text descriptors: $28580, which points the four of them at
 * their string buffers.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stddef.h>
#include <stdint.h>

#include "bios.h"
#include "cpuops.h"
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

/* THE BLIT THIS FILE ASKS FOR. bios_stage_blit wants a record to write
 * the request into, and on the cartridge it then performs it; the
 * record is file-local because the board differential asserts the
 * DESCRIPTOR rather than the request, and score.c's own sis_score_blit
 * witnesses the sibling branch that paints the other heading. */
static struct bios_blit print_blit;

/* $286B0, tagged for tools/audit.py (FUN_000286b0).
 *
 * COPY A STRING INTO sis_printdesc'S BUFFER AND ASK THE WORD BLITTER.
 * THE FIRST ARGUMENT IS A POINTER TO A POINTER: $286C4 dereferences it
 * before the copy, so the call site passes the address of a cell
 * holding the string's address and not the string.
 *
 * THE COPY MOVES THE TERMINATOR AND NOTHING BOUNDS IT. $286CA's
 * `move.b (A2)+,(A0)+` sets the flags from the byte it moved, so the
 * loop ends having written the NUL, and the buffer's length is the next
 * descriptor's pointer rather than any string's: that is what the map's
 * note on sis_printbuf records.
 *
 * THE POSITION PAIR ARRIVES AS LONGS AND NARROWS TO BYTES, read at +$F
 * and +$13 of the frame. The three stores are $255A's exactly, which
 * bios_desc already writes, but they are written inline below because
 * $286CE writes them inline and the call is worth measuring.
 *
 * THE MODE ARRIVES AS A LONG AND NARROWS TO A WORD at +$16, which
 * $286DC then sign-extends before pushing. The high half is never read:
 * $257A takes `move.w (0x1E,SP),D2w` and nothing else touches that
 * argument, so passing the word is the whole of it.
 *
 * IT COSTS 1.31x AND THE GAP IS THE BIOS SHIM'S, measured by counting
 * cycles to the call and on to the return, on a four-byte string:
 *
 *   ROM    287 to the `jsr $142`, 1709 in all, so 1422 in the blit
 *   ours   459 to bios_stage_blit, 2783 in all, so 2324 past it
 *
 * The blit is the same work both ways, so 902 of the 1074 is
 * bios_stage_blit and bios_perform, which saves and restores ten
 * registers around a call the ROM makes with two `pea` and a `jsr`.
 * That price is paid by every BIOS caller in the port and is not this
 * routine's to pay down; the 172 that IS ours is the prologue and the
 * narrowing of the position pair. */
void sis_print_string(uint32_t table, int32_t col, int32_t row, int32_t mode)
{
    /* PINNED, BECAUSE THE LOOP SHAPE DEPENDS ON IT. Left to itself GCC
     * keeps one pointer and the difference between the two, spills that
     * difference, and reloads and re-adds it every iteration: five
     * instructions and a stack read per byte where the ROM has
     * `move.b (A2)+,(A0)+` and a branch. Measured at 1.45x before this
     * and below 1.00x after. */
    SIS_REG(const uint8_t *, src, "a0");
    SIS_REG(uint8_t *, dst, "a1");
    uint8_t ch;

    src = SIS_AT(at_u32(table));
    dst = SIS_AT(at_u32(SIS_PRINTDESC_ADDR
                        + offsetof(struct bios_desc_rec, text)));

    do {
        ch = *src;
        src++;
        *dst = ch;
        dst++;
    } while (ch != 0u);

    *SIS_AT(SIS_PRINTDESC_ADDR) = (uint8_t)col;
    *SIS_AT(SIS_PRINTDESC_ADDR + 1u) = (uint8_t)row;
    *SIS_AT(SIS_PRINTDESC_ADDR
            + offsetof(struct bios_desc_rec, link)) = 0;

    bios_stage_blit(&print_blit, BIOS_BLIT_WORDS, SIS_PRINTDESC_ADDR,
                    (uint16_t)mode);
}
