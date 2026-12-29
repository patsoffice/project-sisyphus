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
#ifndef __m68k__ /* host witness only: see bios.h */
static struct bios_blit print_blit;
#endif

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

/* The six word offsets $283C2 blanks on every row. RAW OFFSETS FROM THE
 * ROW'S BASE AND NOT COLUMNS: the ROM walks them with two post-increment
 * pointers, (A2)+ from bios_vaddr(0, row) and (A3)+ from that plus $4E,
 * so the spacing within a row is fixed even though the row's base moves
 * with the layout. Running each through bios_vaddr as a column instead
 * would scatter all six in the rotated mode, where a column is worth a
 * shift of six rather than one word. */
static const uint8_t BORDER_BLANK[6] = { 0, 1, 2, 0x27, 0x28, 0x29 };

#define BORDER_ROWS 0x1Eu    /* $283FE, thirty rows */
#define BORDER_FILL 0x3400u  /* $283E2, the blank glyph and its pen */
#define BORDER_ATTR 0x1C00u  /* $28430, pushed as the attribute */

/* $283C2, tagged for tools/audit.py (FUN_000283c2).
 *
 * BLANK THE GUTTERS, THEN DRAW THE SCORE BOXES. The first loop clears
 * three words at each margin of all thirty rows; the second traces a box
 * from three ROM tables, one entry at a time, through the BIOS word
 * store. Two call sites, both in sis_round_start.
 *
 * THE COUNT PICKS THE COLUMNS AND NOTHING ELSE. $28412 compares
 * sis_nslots against 1 and takes twelve entries from sis_bordercol1 or
 * twenty-four from sis_bordercol2, but the rows and glyphs come from the
 * same two tables either way. That works because sis_borderrow and
 * sis_borderglyph are two identical halves of twelve: the two-player
 * layout is the same box drawn twice, and only its columns differ.
 *
 * AT_PUT16 AND NOT A BYTE PAIR. The port this replaces wrote each blank
 * as two byte stores, which gcc turned into ten instructions a word
 * through (d8,An,Xn.L) twice over. At 180 words that was the whole of
 * its 2x against the ROM. at_put16 has a native arm that is one move.w,
 * and every offset here is even - bios_vaddr returns a base plus a
 * doubled term, and the table offsets double as well - so the host's
 * alignment check costs nothing. */
void sis_border_draw(void)
{
    uint8_t row;
    uint8_t i;
    uint32_t cols;
    uint8_t n;

    /* $283C8: thirty rows, six words each. */
    for (row = 0; row != BORDER_ROWS; ++row) {
        const uint32_t at = bios_vaddr(0, (int8_t)row);
        size_t k;

        for (k = 0; k < sizeof BORDER_BLANK; ++k) {
            at_put16(at + (uint32_t)BORDER_BLANK[k] * 2u, BORDER_FILL);
        }
    }

    /* $28412: a word compare picks the run and its column table. */
    if (at_u16(SIS_NSLOTS_ADDR) == 1u) {
        cols = SIS_BORDERCOL1_ADDR;
        n = 12u;
    } else {
        cols = SIS_BORDERCOL2_ADDR;
        n = 24u;
    }

    /* $28430: column, row and glyph from the three tables at the same
     * index, with the attribute constant. */
    for (i = 0; i != n; ++i) {
        const uint32_t k = (uint32_t)i * 2u;

        bios_vpoke((int8_t)at_u16(cols + k),
                   (int8_t)at_u16(SIS_BORDERROW_ADDR + k),
                   at_u16(SIS_BORDERGLYPH_ADDR + k),
                   BORDER_ATTR);
    }
}

#ifndef __m68k__ /* host witness only: see bios.h */
static struct bios_blit timer_blit;
#endif

/* $286EE, tagged for tools/audit.py (FUN_000286ee).
 *
 * SHOW A TIMER'S SECONDS IN ITS BOX. Clamp the count to 99, format it
 * two digits wide into the blit descriptor's buffer, place it at the
 * column the selector picks, then ask the glyph blitter. Seven call
 * sites: four in sis_round_start and three in sis_count_tick.
 *
 * THE SELECTOR IS sis_nslots + i - 1, which every caller computes for
 * itself, so 0 is the only slot of a one-player game, 1 and 2 are the
 * left and right slots of a two-player game, and 3 is the global clock
 * that sis_count_tick passes as a literal. sis_timercol turns those
 * into the same columns sis_border_draw paints its boxes at, so the
 * number lands inside the box drawn for it.
 *
 * SELECTOR 3 IS THE ODD ONE OUT TWICE OVER: $28746 puts it on row 0
 * where every other selector takes row 1, and $2873C gives it
 * attribute $3400 where 2 takes $2C00 and the rest take $2800. Those
 * are two separate compares against 3 in the ROM, not one.
 *
 * $64 IS 'd', NOT A WIDTH OR A DIVISOR. $3874 is a printf-like
 * formatter and that byte is its conversion character, which bios.h
 * names BIOS_FMT_D and bios_fmt_dec supplies itself as the 'd'
 * specialization. The flags and the width are the 1 and the 2 pushed
 * after it, so the field is zero-padded and exactly two digits.
 *
 * THE CLAMP CAPS THE TOP ONLY. $28704 is a signed word compare, so a
 * negative count would pass it and reach the formatter's decimal path,
 * which has no sign handling. No caller produces one: the seconds
 * stop at zero. */
void sis_timer_show(const struct sis_timer *t, int32_t slot)
{
    const uint8_t sel = (uint8_t)slot;
    int16_t secs = t->secs;
    uint16_t attr;

    /* $28702. */
    if (secs > 99) {
        secs = 99;
    }

    bios_fmt_dec(at_u32(SIS_BLITDESC_ADDR
                        + offsetof(struct bios_desc_rec, text)),
                 secs, BIOS_FMT_ZEROS, 2u);

    /* $28726: the attribute, by selector. */
    if (sel == 2u) {
        attr = 0x2C00u;
    } else if (sel == 3u) {
        attr = 0x3400u;
    } else {
        attr = 0x2800u;
    }

    /* $28746: the column from the table, and row 0 for the clock. */
    bios_desc(SIS_BLITDESC_ADDR,
              *SIS_AT(SIS_TIMERCOL_ADDR + (uint32_t)sel),
              (uint8_t)(sel == 3u ? 0u : 1u));

    bios_stage_blit(&timer_blit, BIOS_BLIT_GLYPH, SIS_BLITDESC_ADDR, attr);
}

#ifndef __m68k__ /* host witness only: see bios.h */
static struct bios_blit fixed_blit;
#endif

/* $28FDE, tagged for tools/audit.py (FUN_00028fde).
 *
 * PLACE THE DESCRIPTOR'S TEXT AND ASK FOR IT, with both the descriptor
 * and the attribute FIXED: sis_timer_show above picks an attribute by
 * selector and sis_num_place takes one from its caller, while this one
 * always stages SIS_BLITDESC_ADDR and always asks with $3400. That is
 * the whole difference between the three, and it is why this is a
 * separate routine rather than a call to either.
 *
 * ITS ARGUMENTS ARE THE LOW WORDS OF LONGS, sign extended on the way
 * out: $28FDE and $28FE2 are both `move.w` of a low half followed by
 * `ext.l`. The descriptor then narrows them again to the two bytes
 * $2566 stores, so a column of $0100 reaches it as 0 and a position of
 * $FFFB reaches it as $FB. diff_28fde's J1 drives a negative to pin
 * the extension rather than assume it.
 *
 * NOTHING LIVE REACHES IT. Its only call site is $28E2E, inside
 * $28E00, and that routine's address appears nowhere in the 128KB
 * program - no jsr, no jmp, no bsr, no table entry, and zero Ghidra
 * xrefs. So the whole pair is dead on Atari's cartridge and there is
 * no routines.rhai row for either; diff_28fde plants the entry, which
 * is the only way the code runs.
 *
 * $13C IS NOT CALLED BY THE PORT. bios_desc writes the three
 * descriptor bytes directly, as every other caller in this file does,
 * so a differential cannot intercept that BIOS entry on our leg and
 * has to read the descriptor instead. */
void sis_blit_at(int32_t col, int32_t row)
{
    bios_desc(SIS_BLITDESC_ADDR, (uint8_t)(int16_t)col,
              (uint8_t)(int16_t)row);

    /* $28FFC: the attribute is a literal here, not a selector. */
    bios_stage_blit(&fixed_blit, BIOS_BLIT_WORDS, SIS_BLITDESC_ADDR,
                    0x3400u);
}

/* $28E00, tagged for tools/audit.py (FUN_00028e00).
 *
 * FORMAT A VALUE AS HEX INTO THE BLIT DESCRIPTOR, THEN PLACE IT. Two
 * calls and nothing else: the BIOS hex formatter at $10C fills the
 * buffer the descriptor points at, and sis_blit_at above puts it on
 * screen. The decimal twin of the first half is what sis_timer_show
 * reaches through bios_fmt_dec.
 *
 * $28E12 PUSHES THE CONTENTS OF $400436, not that address: `move.l
 * (0x400436).L,-(sp)`. That cell is the descriptor's own text pointer
 * at +2, so the formatter writes into the buffer the descriptor
 * already names rather than into the descriptor itself.
 *
 * ONE ARGUMENT WHOLE AND THREE AS LOW WORDS. $28E02 reads the value
 * with a `move.l`, while the width, column and row are each a `move.w`
 * of a low half followed by `ext.l`, so a high word in any of those
 * three is dropped.
 *
 * THE BIOS CALL IS ONE ARGUMENT SHORT AND THAT IS ATARI'S BUG, not a
 * porting choice. $3A08 compares a WORD at 22(sp) against 1 to pick a
 * space over a '0' for the positions left once the value runs out, and
 * $28E1A pushes only three longs - so that flag is read from the
 * caller's saved D2. See the note on sis_rom_10c in romcall.h. The
 * formatted text therefore cannot be compared between the two images,
 * and diff_28e00 steps the call over rather than pretending it can.
 *
 * NOTHING CALLS THIS. Its address appears nowhere in the 128KB
 * program: no jsr, no jmp, no bsr, no table entry, and zero Ghidra
 * xrefs. It is also the only caller of $10C and of $28FDE, so the
 * whole chain is dead - which the argument-count bug above is very
 * likely the reason for. */
void sis_hex_place(int32_t value, int32_t width, int32_t col, int32_t row)
{
    sis_rom_10c(value,
                (int32_t)at_u32(SIS_BLITDESC_ADDR
                                + offsetof(struct bios_desc_rec, text)),
                (int32_t)(int16_t)width);

    sis_blit_at((int32_t)(int16_t)col, (int32_t)(int16_t)row);
}
