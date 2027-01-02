/* boot.c - the cartridge entry helper.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "boot.h"

#include "biosabi.h"  /* bios_perform, for the two cartridge-only retires */
#include "membus.h"
#include "memmap.h"
#include "pace.h"     /* sis_frame_wait and sis_frame_hold */
#include "palette.h"  /* sis_lvlpal_load and sis_palette_clear */
#include "recmap.h"
#include "textdesc.h"
#include "romcall.h"  /* $1A8, $1B4 and $1C0, the three BIOS thunks */
#include "score.h"    /* sis_scores_default */
#include "setup.h"    /* sis_records_free */
#include "sndcue.h"   /* sis_sound_request */
#include "sysctl.h"   /* sis_irq_unmask and sis_watchdog_pet */
#include "text.h"     /* sis_text_init */

struct bios_vmode sis_boot_vmode;

/* THE BANNER WITNESS, exported for the same reason sis_credit_blits is:
 * on the cartridge $2A24 does both halves itself and the record goes
 * unread, so without it a host vector has no way to say that a banner
 * was asked for at all. Both banners go through this one record, which
 * is right because the ROM never raises both: the fault block returns
 * to the entry before the sound check begins. */
#ifndef __m68k__ /* host witness only: see bios.h */
struct bios_blit sis_boot_blits;
#endif

/* The six tables $2A24 registers into, named from the map exactly as
 * src/credits.c names them. Read only by bios_register's host arm. */
static const struct bios_reg sis_boot_reg = {
    sis_blitslot,
    sis_blitflag,
    sis_blitdest,
    sis_blitattr,
    sis_blitzero,
    sis_blitlive
};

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

/* $1464A, tagged for tools/audit.py (FUN_0001464a).
 *
 * THE COLD-BOOT INIT AND THE TWO POWER-ON BANNERS. boot.h has the shape
 * and what each banner is for; what follows is what the instructions
 * settle that a reading of the decompiler alone does not.
 *
 * GHIDRA HIDES THE SECOND BASE. $146C4 is `movea.l #$4009A4,A0` and
 * $146CA is `clr.b (0x18,A0,D0*1)` with D0 at index * $7C, so the pass
 * walks sis_marbrec on its own stride and clears each record's status.
 * The decompiler folds the base and the offset into one DAT_004009BC
 * and leaves the stride as a bare multiply, which reads like arithmetic
 * on an address rather than the second record array it is.
 *
 * ONE LOOP, TWO ARRAYS, and the ROM interleaves them: A1 walks the
 * slots at $E2 and advances BEFORE the marble clear, so slot i and
 * marble i are touched in the same turn. That is why this is one loop
 * and not two, and the record types are what make it legible.
 *
 * THE THREE INITIALS GO HIGH TO LOW AND THERE ARE THREE, not four.
 * src/attractseq.c writes the same three bytes the same way and left
 * them unnamed for the reason its comment gives: nothing in this tree
 * reads them at a fixed address. Both writers are doing the same thing,
 * which is seeding a blank "AAA" into each slot's entry.
 *
 * THE STOP BYTES ARE $FF AND THEY ARE THREE DIFFERENT FIELDS. A slot
 * takes $FF in timer.sixths, which stops its clock, and in both pulse
 * cursors, which turns the color pulse off; sis_countdown takes $FF in
 * its own sixths at $146DC. players.h records that the three $FF stores
 * had nothing in common but the value, and this is the fourth.
 *
 * THE SOUND STATE AND ITS TIMER COME FROM ONE VALUE. $14744 clears a
 * byte into sis_snd_state, $1474A sign-extends it and $1474C stores the
 * word into sis_snd_timer, which build/memmap.h's note on the first
 * cell already says. Both are zero either way, so the two stores below
 * are the same answer written as two; the composition is recorded
 * because it is what the cells are paired by.
 *
 * THE FIRST DRAIN'S GATE IS A BYTE SIGN-EXTENDED TO A LONG AND THEN
 * MASKED TO 3. Only the low two bits survive, so the extension cannot
 * be seen and `edges & 3` is exact rather than approximate. Those two
 * bits are the two start buttons, which is the "or until a start button
 * is pressed" half of the fault banner.
 *
 * THE HIGH-SCORE RECORD IS EIGHT BYTES AND ONLY FOUR ARE CLEARED.
 * $148D2 takes the frame's own -8(A6) and $148D6 clears the score long
 * at +0; $428E then folds the three initials at +4, +5 and +6, which
 * this routine never wrote. So Atari hands the insert three bytes of
 * its own stack frame, and the packed word it stores depends on what
 * the frame last held. Reproduced, because the write it causes is real;
 * it cannot be reproduced exactly, because our frame is not Atari's. */
void sis_boot_init(void)
{
    uint8_t i;
    int32_t credits;
    int32_t option;
    uint8_t rec[8];
    const struct sis_hiscore_rec *blank;

    sis_yscroll = 0;
    sis_yscroll_live = 0;
    at_put16(SIS_VREG_XSCROLL_ADDR, 0);
    at_put16(SIS_VREG_YSCROLL_ADDR, 0);
    sis_watchdog_pet();

    i = 0;
    do {
        sis_slots[i].status = 0;
        sis_slots[i].timer.sixths = -1;
        sis_slots[i].pulse_fast = 0xFFu;
        sis_slots[i].pulse_slow = 0xFFu;
        sis_slots[i].initials[2] = 0x41u;
        sis_slots[i].initials[1] = 0x41u;
        sis_slots[i].initials[0] = 0x41u;
        sis_marbrec[i].status = 0;
        i++;
    } while (i != 2u);

    sis_watchdog_pet();

    sis_countdown.sixths = -1;
    sis_scroll_armed[0] = 0;
    sis_row_request[0] = 0;
    sis_scroll_step[0] = 0;
    sis_nslots = 1u;
    sis_score_request[0] = 0;
    sis_inputdbnc.prev = 0xFFu;
    sis_inputdbnc.state = 0xFFu;
    sis_inputdbnc.edges = 0;
    sis_ram_45c = 0;
    sis_attract_count[0] = 0;
    sis_palcyc_phase = 0;
    sis_palcyc_pre = -1;
    sis_ram_3b4[0] = 0;
    sis_ram_3b2[0] = 0;
    sis_snd_state = 0;
    sis_snd_timer = 0;
    sis_attract_jingle[0] = 0;
    /* $14758 points the cursor at the first queued byte, which is
     * src/palette.c's SIS_DISPQ_FLOOR: the queue starts empty. */
    sis_dispq = sis_dispq_buf;

    sis_irq_unmask();
    sis_heartbeat[0]++;
    sis_records_free();

    /* $14774. A negative code is the ordinary boot and skips all of
     * this; see boot.h for the three readings. */
    if (sis_faultcode >= 0) {
        sis_master = 0;
        sis_lvlpal_load(0);

        /* $14794: only a code of exactly zero puts the banner up. */
        if (sis_faultcode == 0) {
            sis_text_init();
            (void)bios_register(&sis_boot_reg, &sis_boot_blits,
                                SIS_OFF(&sis_faultdesc[0]), 0x3400u, 0x28u);
        }

        sis_inputdbnc.edges = 0;
        sis_countdown.secs = 0x1E;
        sis_countdown.tenths = 0;
        sis_countdown.sixths = 0;

        while ((sis_inputdbnc.edges & 3u) == 0u
               && sis_countdown.secs != -1) {
            sis_frame_wait();
        }

        /* $147EA GATES THE RETIRE AND NOTHING ELSE, which is the one
         * place in this routine where the obvious reading is wrong and
         * diff_1464a's positive-code vector is what says so. The `bne`
         * jumps to $147FA, the palette clear, so that call is made on
         * every path through the block and only the deregistration
         * below is skipped. A port that gated both passes every other
         * vector here. */
#ifdef __m68k__
        /* $147EC, the matching retire, and cartridge-only for the
         * reason src/gamestate.c's three $2678 calls are: bios_dereg
         * needs the nested bios_erase, whose $72A0 is motherboard BIOS
         * ROM with no cell to name it. The descriptor is pinned on both
         * images by diff_1464a, which breaks at $2678 and reads the
         * pushed long. The GUARD is inside the ifdef because there is
         * nothing for it to guard on a host. */
        if (sis_faultcode == 0) {
            uint32_t args[1];

            args[0] = SIS_OFF(&sis_faultdesc[0]);
            bios_perform(BIOS_THUNK_2678, 1u, args);
        }
#endif

        sis_palette_clear();
    }

    sis_text_init();
    sis_frame_hold(0x3C);

    /* $14810. A sound board that answered has already cleared this. */
    if (sis_snd_disable != 0u) {
        sis_lvlpal_load(0);
        (void)bios_register(&sis_boot_reg, &sis_boot_blits,
                            SIS_OFF(&sis_sndfaildesc[0]), 0x3400u, 0x28u);

        while (sis_snd_disable != 0u) {
            sis_frame_wait();
            if (sis_snd_disable != 0u) {
                sis_snd_disable = (uint16_t)(sis_snd_disable - 1u);
                /* $1484A: the loop's own countdown reaching zero arms
                 * the cell at 300 again rather than ending anything. */
                if (sis_snd_disable == 0u) {
                    sis_boot_screen();
                }
            }
        }

#ifdef __m68k__
        {
            uint32_t args[1];

            args[0] = SIS_OFF(&sis_sndfaildesc[0]);
            bios_perform(BIOS_THUNK_2678, 1u, args);
        }
#endif
        sis_palette_clear();
    }

    /* $14866. THE MASK IS TO A BYTE FIRST, so a wide answer loses its
     * high half before $14876's compare ever sees it; and that compare
     * is signed against a word the mask has just made non-negative, so
     * the sign cannot show either. Spelled as the ROM spells it. */
    credits = sis_rom_1a8(0x0B);
    sis_coinmode = (int16_t)(credits & 0xFF);
    if (sis_coinmode < 0x00E0) {
        sis_coinmode = (int16_t)(sis_coinmode & 3);
    } else {
        sis_snd_timer = -1;
        sis_coinmode = -1;
    }

    sis_heartbeat[0]++;

    option = sis_rom_1a8(0x0C);
    sis_ram_3dc = (uint16_t)option;
    /* $148A4 reads the cell back, sign-extends the word and tests bit
     * 15 of the long, which is bit 15 of the word either way. */
    if ((sis_ram_3dc & 0x8000u) != 0u) {
        sis_ram_3dc = (uint16_t)(sis_ram_3dc & 0x7FFFu);
        sis_rom_1c0(0x0C, (int32_t)(int16_t)sis_ram_3dc);
        rec[0] = 0;
        rec[1] = 0;
        rec[2] = 0;
        rec[3] = 0;
        sis_rom_1b4(0, SIS_OFF(rec));
    }

    /* $148E6, and the two checks are EXCLUSIVE: $14900 branches past
     * the second pair, so only an occupied rank 0 is ever followed by a
     * look at rank 4. */
    /* THE ANSWER IS READ THROUGH, not the cell: $148EE is `movea.l
     * D0,A0` then `tst.l (A0)`, so the score comes back through the
     * returned pointer and an absolute read here is a different
     * instruction. src/score.c reads the cell instead because ITS
     * caller wants the record after the call. That comment called the
     * answer board-only; with the answer a real pointer on both sides
     * it no longer is. */
    blank = bios_hiscore(&sis_bios_hictl, &sis_bios_hirec, 0);
    if (blank->score == 0u) {
        sis_scores_default(0);
    } else {
        blank = bios_hiscore(&sis_bios_hictl, &sis_bios_hirec, 4);
        if (blank->score == 0u) {
            sis_scores_default(4);
        }
    }

    sis_heartbeat[0]++;
    (void)sis_sound_request(0x61);
}
