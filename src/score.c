/* The score: $28608 adds to it, $285B0 awards it, $28624 draws it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "score.h"

#include "text.h"  /* sis_print_string, $286B0 */

#include "bios.h"    /* the three BIOS services the number printer uses */
#include "membus.h"  /* wr_be32, for the animation pointer at +$D4 */
#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "textdesc.h"
#include "romcall.h" /* sis_rom_1b4, the BIOS high score insert */
#include "romdata.h" /* sis_awarddelta and sis_awardanim */

/* What the bonus panel reaches. */
#include "cpuops.h"  /* muls_w, for the clock's scale */
#include "pace.h"    /* sis_frame_hold, the panel's forty frames */
#include "setup.h"   /* sis_level_enter, the next race's terrain */
#include "sndcue.h"  /* sis_sound_request, the race's own tune */

/* THE BLIT WITNESS, which is why this is a variable and not a local:
 * bios_stage_blit records every request so a host vector can say what
 * was asked for, and on the cartridge it then makes the call. One
 * record for the whole file, as $28F62 is the only asker here. */
#ifndef __m68k__ /* host witness only: see bios.h */
struct bios_blit sis_score_blit;
#endif

/* The same for $28FA0's glyph blit. Two askers in this file now, and
 * the note in score.h says why they do not share a record. */
#ifndef __m68k__ /* host witness only: see bios.h */
struct bios_blit sis_glyph_blit;
#endif

/* $28608, tagged for tools/audit.py (FUN_00028608).
 *
 * CREDIT A SLOT AND ASK FOR THE NUMBER TO BE REDRAWN. Six
 * instructions: add the amount to the slot's score, then set this
 * slot's bit in the request byte. $28624 is the other half, and
 * reading the two together is what names the field: it walks the
 * slots, and for every bit that is set it hands THAT SLOT'S +$BC to
 * the number printer at $28E3C and clears the byte.
 *
 * THE BIT IS THE SLOT'S OWN INDEX, from +$19, so the request byte
 * carries one bit per player rather than a count. $28624 rebuilds the
 * same bit from its loop counter and ANDs, so a port that numbered the
 * bits differently would upload the wrong slot's score or none.
 *
 * THE SHIFT IS A 68010 SHIFT, which is the one place this cannot be
 * written as plain C. `asl.l D1,D0` takes its count modulo 64 and
 * answers zero for any count from 32 to 63, where C's `<<` is
 * undefined past 31. An index of $20 therefore requests nothing at
 * all, and an index of $40 requests bit 0: both are reachable only
 * through a corrupt record, but a port that let the compiler choose
 * would be choosing on a path the ROM has already decided.
 *
 * ONLY THE LOW BYTE LANDS. $2861C is `or.b`, so bits 8 and above of
 * the shifted long are dropped before they reach the request byte;
 * an index of 8 or more asks for nothing.
 *
 * Writing the shift as a bare `1u << index` is not merely imprecise:
 * group E3 in tests/test_score.c reports "shift exponent 32 is too
 * large" under UBSan as soon as the guard goes. */
void sis_score_add(struct sis_player_rec *rec, int32_t delta)
{
    uint8_t shift = (uint8_t)(rec->index & 0x3Fu);
    uint32_t bit = shift < 32u ? (uint32_t)1u << shift : 0u;

    rec->score += (uint32_t)delta;
    sis_score_request[0] |= (uint8_t)bit;
}

/* $285B0, tagged for tools/audit.py (FUN_000285b0).
 *
 * PAY AN AWARD AND START ITS ANIMATION. The number it takes selects
 * both: the amount from sis_awarddelta, which goes straight to
 * $28608, and the animation from sis_awardanim, which goes to the
 * slot's +$D4 where $26F3E finds it. The four bytes after that are
 * the animation's own state, reset so it starts from the top.
 *
 * THE AWARD NUMBER IS A BYTE. $285B8 reads it from the pushed long's
 * low byte, so $103 and 3 are the same award; the eight call sites
 * pass 0 through 13 and the narrowing is what a group can see.
 *
 * ITS SIGN EXTENSION IS NOT OBSERVABLE HERE, and saying so is better
 * than implying a fidelity this cannot have. $285BE does sign-extend,
 * so $FF would index one entry BEFORE each table; but our tables are
 * ROM3 rodata, and what lies before them is our own data rather than
 * the cartridge bytes Atari's read. Every number in range reads the
 * same entry either way, and no number out of range can be faithful,
 * so there is nothing for a test to pin and no group claims it.
 *
 * THE AMOUNT IS SIGN-EXTENDED TOO, at $285CC, before it is pushed as
 * a long. The three awards that pay zero are not special here: they
 * still call $28608, which still sets the slot's request bit, so the
 * number on screen is redrawn with the same value.
 *
 * +$68, +$69 AND +$70 ARE WRITTEN AND NOT NAMED. $285EC, $285F0 and
 * $285F4 clear two of them and put $FF in the third, and players.h
 * spells all three as reserved bytes because no reader in this tree
 * has landed. $27796 reads +$68 as a signed byte and adds it to a
 * sprite index, which says what it is for without saying what to call
 * it; the port writes the three bytes the ROM writes. */
void sis_award(struct sis_player_rec *rec, int32_t award)
{
    int8_t n = (int8_t)award;

    sis_score_add(rec, sis_awarddelta[n]);
    /* SIS_OFF BECAUSE THE FIELD IS A 32-BIT ADDRESS and the table now
     * holds real frame pointers: on the board the two are the same
     * width, and on a host SIS_OFF is what turns a pointer into the
     * offset the record expects. */
    rec->anim_alt = sis_awardanim[n];
    rec->pulse_slow = 0;
    rec->col_bias = 0;
    rec->unk_69 = 0xFF;
    rec->flag_d8 = 1;
}

/* $28624, tagged for tools/audit.py (FUN_00028624).
 *
 * UPLOAD EVERY SCORE THAT WAS ASKED FOR. $28608 sets a bit per slot
 * and this is what spends them: walk the active slots, and for each
 * one whose bit is set hand its score to the number printer, then
 * clear the byte whole.
 *
 * THE COLUMN COMES FROM THE SLOT, not from the score: sis_scorecol
 * puts player one's digits at column 3 and player two's at $20, which
 * is the two numbers at opposite ends of the same row. The other four
 * arguments are literals at this call site, 2, 2 and 7, with the sixth
 * $2000 for slot 0 and $2400 for any other.
 *
 * THE REQUEST BYTE IS SIGN-EXTENDED BEFORE THE MASK AND THIS PORT
 * READS IT UNSIGNED, which is a difference nothing can observe.
 * $2863A reads the byte, $28640 and $28642 widen it to a long, and
 * $28644 ANDs it with the shifted bit, so a byte of $80 reads as every
 * bit from 7 up being set - and the only index that can see those bits
 * is 8 or more, which means walking off a two-entry slot array. The
 * first draft of group H4 claimed to catch the sign and did not, which
 * is what a check written from an instruction rather than from a
 * failing run looks like. Reading it unsigned is also what clang-tidy
 * will accept, and there is no behavior to trade for the quiet.
 *
 * What H4 does check is that a byte with no low bit set asks for
 * nothing, which a port testing the byte for nonzero would fail.
 *
 * THE COUNTER IS A BYTE AND THE COUNT IS A WORD. $28696 bumps a byte
 * and $28698 sign-extends it before comparing with sis_nslots, so a
 * count outside -128..127 never matches and the ROM spins for ever.
 * Our loop is the same comparison; a count of 2 is what the game
 * writes and what the groups stage.
 *
 * THE CLEAR IS UNCONDITIONAL. $286A4 runs whether or not any bit was
 * set and whether or not the loop ran at all, which group H5 pins with
 * a count of zero. */
void sis_score_upload(void)
{
    int8_t i = 0;

    while ((int16_t)i != (int16_t)sis_nslots) {
        const struct sis_player_rec *rec = &sis_slots[i];
        uint8_t shift = (uint8_t)((uint8_t)i & 0x3Fu);
        uint32_t bit = shift < 32u ? (uint32_t)1u << shift : 0u;
        uint32_t req = sis_score_request[0];

        if ((bit & req) != 0u) {
            sis_num_print((int32_t)rec->score, 2, (int32_t)sis_scorecol[i], 2,
                          7, i != 0 ? 0x2400 : 0x2000);
        }
        i = (int8_t)(i + 1);
    }

    sis_score_request[0] = 0;
}

/* $28F28, tagged for tools/audit.py (FUN_00028f28).
 *
 * END THE FORMATTED FIELD AT ITS FIRST SPACE. The formatter pads with
 * spaces on two of its three flag settings, and a blit stops at a NUL,
 * so this is what keeps the pad out of the picture. One pointer and one
 * counter: walk forward while the byte is not a space and fewer than
 * `limit` bytes have been passed, then overwrite that space with a NUL.
 *
 * THE SECOND TEST IS NOT THE FIRST ONE REPEATED, which is the whole
 * subtlety of the routine. $28F36's space test runs BEFORE $28F42's
 * counter test, so the loop can leave on a space that sits exactly at
 * the limit; $28F4C then asks the counter again and declines to write.
 * With `limit` 2 the field "ab " keeps its space and "a b" loses it, and
 * a port with one test instead of two gets the first of those wrong.
 *
 * THE COUNTER IS A BYTE, sign-extended for both comparisons, so a limit
 * above 127 never ends the walk: it wraps to -128 and the loop runs
 * until it finds a space. Every call site passes 7. */
void sis_num_trim(uint32_t buf, int32_t limit)
{
    uint32_t at = buf;
    int8_t n = 0;

    while (*SIS_AT(at) != 0x20 && (int32_t)n < limit) {
        ++at;
        n = (int8_t)(n + 1);
    }

    if ((int32_t)n < limit && *SIS_AT(at) == 0x20) {
        *SIS_AT(at) = 0;
    }
}

/* $28F62, tagged for tools/audit.py (FUN_00028f62).
 *
 * PUT THE TEXT DESCRIPTOR WHERE THE NUMBER GOES AND ASK FOR THE BLIT.
 * Two BIOS calls through the low jump table: $13C is $255A, which
 * stages the two position bytes, and $142 is $2572, the word blitter.
 * Both are given $40041C, so the descriptor this positions is the one
 * $28E3C filled the pointer of.
 *
 * ALL THREE ARGUMENTS ARRIVE AS LONGS AND ARE READ AS WORDS, each with
 * a `move.w` of the low half followed by `ext.l` for the push. The
 * position pair then narrows again to the bytes $2566 stores, so a
 * column of $0100 reaches the descriptor as 0. */
void sis_num_place(int32_t col, int32_t row, int32_t mode)
{
    bios_desc(SIS_TEXTDESC_ADDR, (uint8_t)(int16_t)col,
              (uint8_t)(int16_t)row);
    bios_stage_blit(&sis_score_blit, BIOS_BLIT_WORDS, SIS_TEXTDESC_ADDR,
                    (uint16_t)(int16_t)mode);
}

/* $28EB2, tagged for tools/audit.py (FUN_00028eb2).
 *
 * THE GLYPH TWIN OF $28E3C, AND BYTE-IDENTICAL TO IT BUT FOR ONE
 * OPERAND. Both are the same 37 instructions; $28EA2 calls $28F62 and
 * $28F18 calls $28FA0, and every other byte of the two routines
 * matches. That was established by reading the two disassemblies
 * against each other rather than inferred from the shared shape, which
 * matters because the shape is exactly what would otherwise be carried
 * across on trust.
 *
 * SO EVERY NOTE ON sis_num_print BELOW APPLIES HERE UNCHANGED: the
 * trim gated on the flag argument's LOW WORD against BIOS_FMT_LEFT, the
 * descriptor pointer read once where the ROM reads it twice, and the
 * six arguments whose offsets only make sense if the pushes between
 * them are tracked. They are not repeated; see that comment.
 *
 * WHAT IS DIFFERENT IS THE BLITTER, and nothing in this routine says
 * so: the choice lives entirely in which placer it calls. A port that
 * ended at sis_num_place would format the same digits into the same
 * field at the same position and ask the wrong blitter to paint them,
 * which diff_28e3c.rhai cannot see for the reason its own header gives.
 * The host group for $28FA0 is what holds that distinction. */
void sis_glyph_print(int32_t value, int32_t flags, int32_t col, int32_t row,
                     int32_t width, int32_t mode)
{
    uint32_t buf = sis_textdesc.text;

    bios_fmt_dec(buf, value, (uint8_t)(int16_t)flags, (uint8_t)(int16_t)width);

    if ((int16_t)flags == BIOS_FMT_LEFT) {
        sis_num_trim(buf, (int32_t)(int16_t)width);
    }

    sis_glyph_place(col, row, mode);
}

/* $28FA0, tagged for tools/audit.py (FUN_00028fa0).
 *
 * THE GLYPH TWIN OF $28F62, and the two are the same nineteen
 * instructions but for one jump-table slot: $28FBE and $28FD0 call
 * $13C and $200, where $28F62 calls $13C and $142. $13C is $255A, the
 * position staging; $200 is $3520, the glyph blitter, against $142's
 * $2572 word blitter. Both hand the BIOS $40041C, so the descriptor
 * this positions is the one the printer above filled the pointer of.
 *
 * THE TWIN WAS CONFIRMED FROM THE ROM, not assumed from the name: the
 * two disassemblies were read against each other instruction by
 * instruction and the jsr operand is the only byte that differs. That
 * is why the C below is the same shape as sis_num_place's, rather than
 * the shape being carried across on the strength of the pairing.
 *
 * ALL THREE ARGUMENTS ARRIVE AS LONGS AND ARE READ AS WORDS, and the
 * position pair narrows again to the bytes $2566 stores, so a column
 * of $0100 reaches the descriptor as 0. */
void sis_glyph_place(int32_t col, int32_t row, int32_t mode)
{
    bios_desc(SIS_TEXTDESC_ADDR, (uint8_t)(int16_t)col,
              (uint8_t)(int16_t)row);
    bios_stage_blit(&sis_glyph_blit, BIOS_BLIT_GLYPH, SIS_TEXTDESC_ADDR,
                    (uint16_t)(int16_t)mode);
}

/* $28E3C, tagged for tools/audit.py (FUN_00028e3c).
 *
 * THE NUMBER PRINTER: format a value into the text buffer, trim the
 * pad, place the descriptor and ask for the blit. $28624's score upload
 * is one of its callers, with (score, LEFT, column, 2, 7, mode).
 *
 * THE TRIM IS GATED ON THE FLAGS AND ON THE WORD. $28E6C compares the
 * flag argument's LOW WORD against 2, which is BIOS_FMT_LEFT, the one
 * setting that pads on the right: ZEROS and BLANK hold the leading
 * columns instead, so there is no trailing space to end the field at
 * and $28F28 is skipped. A port testing the whole long would agree on
 * every call the game makes and differ on a flag word of $00010002.
 *
 * THE DESCRIPTOR'S POINTER IS READ TWICE in the ROM, once for the
 * formatter at $28E5E and once for the trim at $28E7E. Nothing between
 * them writes the descriptor, so the port reads it once.
 *
 * SIX ARGUMENTS AND THE SIXTH IS NOT THE LAST ONE READ. $28E8C takes
 * the mode from $22(SP) and pushes it, and $28E94's `$1E(SP)` then
 * reads the ROW through the frame that push just moved: it is a1 value,
 * a2 flags, a3 column, a4 row, a5 width, a6 mode, and reading the
 * offsets without tracking the pushes makes the row look unused. */
void sis_num_print(int32_t value, int32_t flags, int32_t col, int32_t row,
                   int32_t width, int32_t mode)
{
    uint32_t buf = sis_textdesc.text;

    bios_fmt_dec(buf, value, (uint8_t)(int16_t)flags, (uint8_t)(int16_t)width);

    if ((int16_t)flags == BIOS_FMT_LEFT) {
        sis_num_trim(buf, (int32_t)(int16_t)width);
    }

    sis_num_place(col, row, mode);
}

/* $11AD8, tagged for tools/audit.py (FUN_00011AD8).
 *
 * PUT THE DEFAULT HIGH SCORES BACK, from a rank to the end of the
 * table. $11AE6 shifts the rank left three into a stride over
 * sis_defscores and $11AE8 adds the table's base, so the pointer and
 * the rank walk up together: $11AF6 adds eight to one and $11B0A adds
 * one to the other, and $11B0C stops both at ten.
 *
 * ITS CALLERS ARE THE EEPROM CHECK AT COLD START. $148F6 passes 0 when
 * the BIOS reports a blank score at rank 0, and $14914 passes 4 when
 * rank 4 is blank, so the shift is exercised by the ROM at two values
 * and not at one. Both are inside $1464A, which runs once at power-up.
 *
 * THE RANK IS A SIGNED BYTE and the comparison is for inequality, the
 * same shape as $28C7E's. A rank above ten walks to 255, wraps to zero
 * and climbs back to ten, and a negative one starts below the table:
 * $1B4 answers -1 and writes nothing for any rank of ten or more, so
 * the extra turns are wasted rather than destructive, but they happen.
 * Kept as the ROM has it.
 *
 * AN EXTRA TURN IS INVISIBLE ON THE BOARD, which is why this routine
 * has a host group. A loop stopping at 11 or 12 passes diff_11ad8.rhai,
 * because $428E tests the rank before it touches the record and writes
 * nothing, and it passes ab_sub for the reason that row's note gives.
 * Group N of tests/test_score.c counts the calls instead, which catches
 * it, along with a long rank where the ROM reads a byte and a pointer
 * that does not start at the rank's own record. */
void sis_scores_default(int32_t rank)
{
    int8_t i = (int8_t)rank;
    /* AN INTEGER ADDRESS AND NOT &sis_defscores[i], because a negative
     * rank starts BELOW the table and forming that as a pointer would
     * be undefined where the ROM's own arithmetic is merely wasteful.
     * initials.c hands $1B4 the address of a C object the same way. */
    uint32_t rec = (uint32_t)(uintptr_t)sis_defscores
                   + (uint32_t)((int32_t)i * 8);

    while (i != 10) {
        /* $11AFC sign-extends the byte before pushing it. */
        sis_rom_1b4((int32_t)i, rec);
        rec += 8u;
        i = (int8_t)(i + 1);
    }
}

/* $11FF8, tagged for tools/audit.py (FUN_00011ff8).
 *
 * DRAW THE HIGH SCORE TABLE, ten entries under a heading. The argument
 * is the rank a score was just inserted at, or -1 for none: entries
 * BELOW that rank come from one slot earlier, because the insert has
 * not been written to the stored table yet and the display has to show
 * where everything moved to.
 *
 * THE HEADING SAYS WHETHER ANYBODY HAS PLAYED. $12010 walks the stored
 * table against sis_defscores and the board shows "TROUBLEMAKERS",
 * Atari's own initials, while the two still agree; a table with a real
 * score in it gets "HIGH ROLLERS" instead.
 *
 * AND THAT WALK IS A SINGLE COMPARISON WEARING A LOOP. D4 starts set
 * and is only ever cleared, so $12052's `bne` leaves after the first
 * entry when entry 0 matches, and the nine turns that follow a
 * mismatch cannot change the answer. Kept as the ROM has it, because
 * the ten calls to the BIOS happen either way and $11FF8 is not the
 * place to decide they should not.
 *
 * TWO PLACES READ A ROW AND THEY DISAGREE BY TWO. The heading's row is
 * 3 in operator mode and 9 otherwise, and the first entry's row is $D
 * and $B, so the table sits two rows below its heading in operator
 * mode and six below it in attract.
 *
 * THE INITIALS ARE COPIED ON THEIR TERMINATOR, which the BIOS does not
 * write: $1211C copies until the byte it just moved is zero, so the
 * pad at +$7 of sis_bios_hirec has to be zero already. See the cell's
 * note.
 *
 * NO EFFECTS ROW, AND THE REASON IS THE ROUTINE'S LENGTH. Twenty-one
 * blits and ten formatted numbers do not fit between two vblanks, so
 * every probe's window holds a write from the interrupt handler and
 * the oracle drops it - correctly, since those writes are not this
 * routine's. Attract's call rate of one in 1460 frames is a second
 * wall for the same table. Both are written up at the head of
 * tests/phosphor/oracle_effects.rhai. The board check is
 * tests/phosphor/diff_11ff8.rhai and the arithmetic is in groups O to
 * Q of tests/test_score.c. */
void sis_scores_show(int32_t inserted)
{
    const struct sis_hiscore_rec *defs = sis_defscores;
    /* $11FFC reads the last byte of the pushed long. */
    const int8_t slot = (int8_t)inserted;
    int8_t pristine = 1;
    int8_t i;
    int8_t row;

    for (i = 0; i != 10; i = (int8_t)(i + 1)) {
        int8_t k;

        /* THE ANSWER IS THE CELL'S OWN ADDRESS for every index this
         * routine passes, so the record is read as the cell it is
         * rather than through the returned long. $4286 answers A1,
         * which $41D0 loaded as a literal, and only an index past 9
         * answers 0 instead - which neither loop here can produce. A
         * host has no memory behind a cart RAM address, so reading the
         * answer would work on the board alone. */
        bios_hiscore(SIS_BIOS_HICTL_ADDR, SIS_BIOS_HIREC_ADDR,
                     (int32_t)i);

        for (k = 0; k != 3; k = (int8_t)(k + 1)) {
            if (sis_bios_hirec.initials[k] != defs[i].initials[k])
                pristine = 0;
        }
        if (sis_bios_hirec.score != defs[i].score)
            pristine = 0;
        if (pristine != 0)
            break;
    }

    if (pristine != 0 && sis_master != 2) {
        bios_stage_blit(&sis_score_blit, BIOS_BLIT_WORDS,
                        SIS_OFF(sis_troublemakers), 0x1400u);
    } else {
        sis_print_string(&sis_hiroller, 0x0F,
                         (sis_master == 2) ? 3 : 9, 0x1400);
    }

    row = (sis_master == 2) ? 0x0D : 0x0B;

    for (i = 0; i != 10; i = (int8_t)(i + 1)) {
        /* $120B4's `cmp.b` with a `ble`: the shift applies to the
         * entries past the insert, and -1 turns it off entirely. */
        const int32_t which = (i > slot && slot != -1)
                                  ? (int32_t)i - 1
                                  : (int32_t)i;
        uint8_t *out;
        const char *from = sis_bios_hirec.initials;

        bios_hiscore(SIS_BIOS_HICTL_ADDR, SIS_BIOS_HIREC_ADDR, which);
        out = SIS_AT(sis_textdesc.text);

        /* $120EC: rank ten takes the space the "10" needs. */
        if (i != 9)
            *out++ = ' ';
        *out++ = '#';
        if (i == 9) {
            *out++ = '1';
            *out++ = '0';
        } else {
            *out++ = (uint8_t)('1' + i);
        }
        *out++ = ' ';
        do {
            *out = (uint8_t)*from++;
        } while (*out++ != 0);

        sis_num_place(0x0D, (int32_t)row, 0x1000);
        sis_num_print((int32_t)sis_bios_hirec.score, 0, 0x14, (int32_t)row,
                      7, 0x1000);
        row = (int8_t)(row + 1);
    }
}

/* The bonus panel's two blits, witnessed for the host vectors the way
 * sis_coin_blit witnesses the attract screen's. */
#ifndef __m68k__ /* host witness only: see bios.h */
struct bios_blit sis_bonus_blit;
#endif

/* THE BONUS PANEL'S PALETTE WORDS, as $118DA and $11A76 write them.
 * The panel takes the screen over for the length of a hold, so it
 * darkens what the race was using and lights what the panel needs,
 * then puts both back.
 *
 * WHICH WORDS THOSE ARE IS NOT A GUESS. Words 3, 7, 11 and 15 are the
 * two pulse pairs players.h names: $26BEE walks the slow cursor into 3
 * and 7, $26C78 walks the fast one into 11 and 15. The panel seizes
 * the fast pair here exactly as $28AF2 does in countdown.c, which is
 * the same two stores with the same two values. */
#define BONUS_PAL_MARBLE0 0x00u  /* word 0 */
#define BONUS_PAL_SLOW_A 0x06u   /* word 3, the slow pulse's first */
#define BONUS_PAL_MARBLE1 0x08u  /* word 4 */
#define BONUS_PAL_SLOW_B 0x0Eu   /* word 7, its second */
#define BONUS_PAL_MARBLE2 0x10u  /* word 8 */
#define BONUS_PAL_TEXT_A 0x12u   /* word 9 */
#define BONUS_PAL_FAST_A 0x16u   /* word 11, the fast pulse's first */
#define BONUS_PAL_MARBLE3 0x18u  /* word 12 */
#define BONUS_PAL_TEXT_B 0x1Au   /* word 13 */
#define BONUS_PAL_FAST_B 0x1Eu   /* word 15, its second */
#define BONUS_PAL_TRIM 0x3Au     /* word 29 */

/* $118D2, tagged for tools/audit.py (FUN_000118d2).
 *
 * THE BONUS PANEL BETWEEN RACES: darken the race's colors and light
 * the panel's, blit "BONUS FOR" and "TIME LEFT:" for each player who
 * finished, print the seconds left beside them, hold for forty
 * frames, ring the level's tune, rebuild the terrain for the next
 * race, and bank each printed figure into the score.
 *
 * THE TWO PALETTE PASSES ARE NOT INVERSES. The first clears words 0,
 * 4, 8, 12 and 29 and sets 9 and 13 along with the fast pair; the
 * second sets 0, 4, 8, 12 and 29 and clears 9 and 13, and the pair it
 * sets is the SLOW one. Reading it as "undo the first" loses four of
 * the fourteen stores, which is why they are spelled out twice.
 *
 * ONLY A FINISHED SLOT, IN BOTH WALKS. Status 3 is the whole test, so
 * a player still rolling or waiting to join is skipped entire.
 *
 * THE FIGURE IS CARRIED BETWEEN THE WALKS, not re-read. Atari holds it
 * in an eight-byte stack frame, two longs indexed by slot, and the
 * second walk hands $28608 the same long the first printed: changing
 * the clock in between cannot move the score, which diff_118d2.rhai
 * pins as a vector. The array is sized to Atari's frame rather than
 * to sis_nslots, so a third slot would write past it here exactly as
 * it does there.
 *
 * THE CLAMP IS $63 AND THE SCALE IS $64, in that order, so the most
 * any player can be paid is 9,900 and a clock of exactly 100 seconds
 * pays 9,900 rather than 10,000. The compare is SIGNED, which is not
 * decoration: a clock below zero is paid through, so -1 reaches the
 * formatter as -100 rather than as the clamp.
 *
 * TWO WAYS OF WRITING THAT CLAMP CANNOT BE TOLD APART, and the teeth
 * run is where that showed. `secs >= 99` and `secs > 99` both leave 99
 * standing, because the value clamped to IS 99; and clamping the
 * product at 9,900 instead of the input at 99 is the same function over
 * every 16-bit input, negatives included. Neither mutation fails the
 * differential and neither can: they are the same code. The thirty
 * other breakages do fail it.
 *
 * NO BOARD ROW, FOR THE REASON THE HOLD GIVES. sis_frame_hold(0x28)
 * puts forty frames inside this routine, so the effects oracle drops
 * every probe as crossed and a cycle count would be the hold. The
 * check is diff_118d2.rhai, which plants the call and steps over every
 * callee; test_score.c stubs the three outside calls and asserts
 * nothing about them, because the arms worth writing there are the
 * palette passes and that file's image stops at $1F000. */
void sis_bonus_show(void)
{
    int32_t paid[2];
    struct sis_player_rec *p = &sis_slots[0];
    const int16_t count = (int16_t)sis_nslots;
    const uint8_t *col = sis_bonuscol;
    int16_t race;
    int8_t i;

    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE0, 0);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE1, 0);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_TRIM, 0);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE2, 0);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE3, 0);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_TEXT_A, 0xAFFFu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_TEXT_B, 0xAFFFu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_FAST_A, 0xF00Fu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_FAST_B, 0xAF00u);

    for (i = 0; (int16_t)i != count; i = (int8_t)(i + 1), p++) {
        int16_t secs;
        uint16_t page;

        if (p->status != 3u) {
            continue;
        }

        p->flag_d8 = 0;
        p->pulse_fast = 0xFF;
        p->pulse_slow = 0;

        /* Player 0's panel is at column 3 and player 1's at column 22,
         * which is the whole of what the two descriptor chains differ
         * in; the page word differs with them. */
        page = (i == 0) ? 0x2000u : 0x2400u;
        bios_stage_blit(&sis_bonus_blit, BIOS_BLIT_WORDS,
                        (i == 0) ? SIS_OFF(&sis_bonuspanel[0])
                                 : SIS_OFF(&sis_bonuspanel[2]),
                        page);

        secs = p->timer.secs;
        if (secs > 99) {
            secs = 99;
        }
        paid[(int16_t)i] = muls_w(secs, 100);

        sis_num_print(paid[(int16_t)i], 0, (int32_t)(int8_t)col[(int16_t)i],
                      4, 5, (int32_t)page);
    }

    sis_frame_hold(0x28);

    /* THE LEVEL WORD HAS ALREADY ADVANCED when this routine runs, which
     * is what makes the minus one right rather than an off-by-one:
     * $1137A is `addq.w #1,($400394)` and $11380 is the call. So the
     * word names the race about to start, zero based, the cue is the
     * race just FINISHED, and the gate below asks whether a seventh
     * race exists. $16AD6 reads the same table by the word itself,
     * which is why sis_levelcue is seven longs and not six. */
    race = (int16_t)sis_level;
    sis_sound_request((int32_t)sis_levelcue[race - 1]);

    /* $11A1A: the sixth race has no terrain after it. THE ROM READS THE
     * RACE AGAIN HERE, at $11A1C, rather than keeping the word it read
     * at $119FC for the cue, so the gate asks a second time and the
     * sound request between them is free to have moved it. */
    if ((int16_t)sis_level < 6) {
        sis_level_enter();
    }

    p = &sis_slots[0];
    for (i = 0; (int16_t)i != count; i = (int8_t)(i + 1), p++) {
        if (p->status != 3u) {
            continue;
        }
        p->pulse_slow = 0xFF;
        sis_score_add(p, paid[(int16_t)i]);
    }

    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE0, 0xAFFFu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE1, 0xAFFFu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_TRIM, 0xAFFFu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_SLOW_A, 0xF00Fu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_SLOW_B, 0xAF00u);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE2, 0xAFFFu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_MARBLE3, 0xAFFFu);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_TEXT_A, 0);
    at_put16(SIS_PALETTE_ADDR + BONUS_PAL_TEXT_B, 0);
}
