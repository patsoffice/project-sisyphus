/* The frame pacing: $28DEA, which waits for the next vblank, and the
 * two per-frame sequencers: $10FCE and the $28788 vblank service.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "pace.h"

#include "membus.h"
#include "memmap.h"
#include "recmap.h"

/* $10FCE's eleven calls, in the order it makes them. */
#include "acid.h"       /* $17230 */
#include "hud.h"        /* $189E2 */
#include "actor.h"      /* $1493C */
#include "birds.h"      /* $19BAA */
#include "drive.h"      /* $12FD0 */
#include "enemy.h"      /* $1844A */
#include "attract.h"    /* $18DCA */
#include "input.h"   /* $28972 */
#include "biosabi.h"    /* $148, $15A and $160, $28788's BIOS services */
#include "boot.h"       /* $10146 */
#include "countdown.h"  /* $28A96 */
#include "display_list.h" /* $26F3E */
#include "display_mob.h" /* $26D8A */
#include "marble.h"     /* $158CC */
#include "mini.h"       /* $1912C */
#include "framescroll.h"
#include "romcall.h"    /* $13EE6 */
#include "palette.h"    /* $26BEE, $26C78, $26D4E and $26B88 */
#include "score.h"      /* $28624 */
#include "sndcue.h"     /* $158AC and $288F8 */
#include "sysctl.h"     /* the watchdog kick at $28830 */
#include "trackball.h"  /* $1AC18 */
#include "spawnpoint.h" /* $251DE */

/* $28DEA, tagged for tools/audit.py (FUN_00028dea).
 *
 * THE GAME'S FRAME PACING, four instructions long: clear the vblank
 * tick, spin until the interrupt puts it back, then bump the
 * heartbeat. Everything that draws a screen without playing the game -
 * the bonus countdown, the high score entry, the attract text - paces
 * itself by calling this.
 *
 * THE SPIN'S READ IS VOLATILE OR THE GAME HANGS. sis_tick is written
 * by the vblank handler and by nothing this function can see, so a
 * compiler is entitled to read it once and branch on that for ever;
 * at_b_live is at_b with the one qualifier that forbids it. The map's
 * own row for the cell says the same thing, which is where this was
 * written down before anything read it.
 *
 * THE BUMP IS NOT A PRIVATE COUNTER. $28788 compares sis_heartbeat's
 * first two bytes and reboots the board through the deadman after 21
 * frames with no change, so a pacer that counted anywhere else would
 * pass every test here and reset the machine in about a third of a
 * second.
 *
 * WHAT CHECKS IT: check-sub, whose $28DEA row pairs 60 live calls and
 * catches a dropped spin, and check-phosphor, which replays a
 * recording through the substituted image. There is no host group, and
 * the reason is the routine rather than an omission - a spin that only
 * an interrupt ends cannot terminate on a host, so a group could only
 * call it after staging something the port does not read. One failure
 * mode here is a hang rather than a red line, which is worth knowing
 * when a gate stops reporting: look here first.
 */
void sis_frame_wait(void)
{
    at_putb(SIS_TICK_ADDR, 0);

    while (at_b_live(SIS_TICK_ADDR) == 0u) {
        /* $28DF0 and $28DF6, which is the whole loop. */
    }

    sis_heartbeat[0]++;
}

/* $28DB8, tagged for tools/audit.py (FUN_00028db8).
 *
 * A DELAY THAT WATCHES THE MACHINE. Nineteen call sites spend frames
 * here, and every one of them wants the wait abandoned if the state
 * moves underneath it: a scene that is counting out 90 frames of attract
 * text has no business finishing them after a coin has started a game.
 *
 * ONE BYTE IS SAVED AND A WHOLE WORD IS COMPARED, which is the only
 * thing in these sixteen instructions that could be mistaken for a bug.
 * $28DC0 reads the BYTE at $400391, the low half of sis_master, and
 * $28DD2 sign-extends it before $28DD4 compares it against the FULL
 * word. So the test is not "has the low byte changed" but "does the
 * sign-extended low byte still equal the word", and those differ twice:
 *
 *   master $0080..$00FF   the byte sign-extends to $FF80..$FFFF and
 *                         never matches, so the wait ends after ONE
 *                         frame however many were asked for
 *   master $0101          the byte is $01, the word is not, so the
 *                         same thing happens
 *
 * Neither is reachable from the states this ROM uses, all of which are
 * small and fit the low byte, which is why Atari could write it this
 * way and never see it. It is transcribed rather than corrected because
 * a port that compared bytes would answer differently from the board
 * the moment a state above $7F existed, and the differential stages
 * both values to hold the two spellings apart.
 *
 * THE DECREMENT IS OUTSIDE THE TEST, and nothing can see that it is.
 * $28DDE is reached both by the branch that skips the clear and by
 * falling through it, so the count falls on every pass including the
 * one that just zeroed it. That pass leaves -1 where skipping the
 * subtraction would leave 0, and `bgt` ends the loop on either, so a
 * port that decremented only on the continuing path is
 * INDISTINGUISHABLE from this one. A teeth run confirmed it: the
 * mutation was dropped as equivalent rather than left looking uncaught.
 * The ROM's shape is kept because it is the ROM's and costs nothing. */
void sis_frame_hold(int32_t frames)
{
    const int8_t state = (int8_t)(uint8_t)sis_master;
    int16_t left = (int16_t)frames;

    while (left > 0) {
        sis_frame_wait();
        if ((int16_t)state != sis_master) {
            left = 0;
        }
        left--;
    }
}

/* $10FCE, tagged for tools/audit.py (FUN_00010fce).
 *
 * THE GAME'S FRAME, AS A LIST. Eleven calls in a straight line with two
 * heartbeat bumps among them and no branches at all, which makes the
 * ORDER the whole of what this routine is and the only thing a port of
 * it can get wrong. $1101E calls it twice, once per field.
 *
 * THE BUMPS ARE LIVENESS AND NOT BOOKKEEPING. $4003F0 is what $28788's
 * deadman watches against its copy at +$2, rebooting the board after
 * twenty-one frames without a change, so a bump dropped or moved
 * outside the sequence is a reboot twenty-one frames later rather than
 * anything visible at the time. One lands after the actors and one
 * after the drives.
 *
 * NINE OF THE ELEVEN ARE OURS and two are Atari's still: $13EE6
 * $158CC goes through a reverse entry. The order is
 * the same either way, which is what diff_10fce.rhai pins by breaking
 * on all eleven entries at once, eleven times over.
 *
 * NO BOARD ROW OF ANY KIND, AND THE REASON IS WHAT THE ROUTINE IS.
 * check-sub needs a witness window that both sides write and that
 * varies; this writes whatever a frame of the game writes, which is
 * most of cart RAM. check-effects drops any probe whose window crosses
 * a frame, and this routine IS the frame. check-cycles would report
 * the eleven callees rather than these thirteen statements. So the
 * differential above is the whole of the coverage, and it is enough
 * for the same reason: order is all there is to get wrong, and twenty
 * deliberate reorderings, drops, doublings and misplaced bumps all
 * fail it. */
void sis_frame_drive(void)
{
    sis_frame_scroll();
    sis_players_watch();
    sis_hud_project_all();
    sis_marble_walk();
    sis_actor_tick_all();
    sis_heartbeat[0]++;
    sis_acid_step_all();
    sis_mini_tick();
    sis_bird_tick();
    sis_enemy_tick();
    sis_drive_tick();
    sis_heartbeat[0]++;
    sis_score_upload();
}

/* $28788, tagged for tools/audit.py (FUN_00028788).
 *
 * THE VBLANK SERVICE, and the other half of this file: sis_frame_drive
 * above is what the game runs per frame and this is what the INTERRUPT
 * runs. Nothing in the cartridge calls it, so the entry patch is the
 * only way in and there is no call site to rewrite.
 *
 * SEVENTEEN CALLS HANG OFF IT and each is pinned by its own
 * differential, so what is written here is the routine's own logic: a
 * latch, three register writes, one gated arm, nine unconditional
 * calls, a watchdog kick, a deadman, a sound handshake and a display
 * gate, in that order.
 *
 * THE LATCH IS A ONE-SHOT. sis_frame_latch nonzero bumps the frame
 * count, copies sis_yscroll forward to sis_yscroll_live and
 * sis_pageword to sis_pageword_live, and CLEARS ITSELF. The three
 * register writes that follow are OUTSIDE the arm, so a frame without
 * the latch republishes the same values rather than publishing
 * nothing.
 *
 * THE HORIZONTAL REGISTER IS CLEARED EVERY FRAME. $287CC is a bare
 * `clr.w` on the unconditional path: this game does not scroll
 * sideways, and the register is held at zero to say so.
 *
 * THE SCROLL ARM WANTS THREE THINGS AT ONCE, and two of them are
 * the scroll pair: $287D8 needs sis_scroll_armed nonzero, $287E0 needs
 * sis_scroll_step at 2 or more as a SIGNED byte, and $287EA needs
 * sis_slip at exactly 1.
 *
 * THE DEADMAN IS NOT A CRASH. $28836 compares sis_heartbeat[2] against
 * sis_heartbeat[0]. When they differ it copies one to the other and
 * clears the stall counter; when they AGREE it bumps the counter, and
 * once that passes 20 it calls $2822E - sis_deadman in sysctl.c now -
 * which branches to itself. Nothing pets the watchdog from in there, so the
 * board resets: sis_heartbeat[0] is a byte somebody else is expected
 * to move and twenty frames of it standing still reboots the machine.
 * EXACTLY 20 IS STILL SAFE, $28854's `ble` taking the threshold itself
 * to the exit, and the compare is SIGNED on a byte.
 *
 * THE SOUND HANDSHAKE READS THE CELL THREE TIMES AND BRANCHES THREE
 * WAYS. A sis_snd_timer of -1 skips the arm whole. Otherwise the BIOS
 * queue query answers a word, which clears sis_snd_state when it is
 * zero; then an answer BELOW the cell is stored and the arm ends, an
 * answer EQUAL to the cell does nothing at all, and only one STRICTLY
 * ABOVE it requests cue $41 and stores. $2887E's `bge` and $28886's
 * `ble` are what leave equality doing neither.
 *
 * AND `addq.l #4,SP` SITS BETWEEN THAT ARM'S COMPARE AND ITS BRANCH.
 * $28898 compares sis_master against 1, $288A0 pops the pushed cue
 * argument, and $288A2 branches on the compare. An `addq` to an
 * ADDRESS register leaves the condition codes alone on the 68010, so
 * the flags survive the pop; reading those three as a sequence would
 * put the test on the wrong value.
 *
 * THE CHASE TIMER IS ARMED FROM THREE DIRECTIONS AND SKIPPED FROM ONE.
 * Past that master test: a sis_chasetimer above zero arms it, a
 * sis_attract_page of zero arms it, and a page of exactly 3 arms it by
 * FALLING THROUGH $288C0's `bne`. Only a page that is neither 0 nor 3
 * skips the arm, and $288CA runs either way. The fall-through is the
 * easy half to inherit backwards, the branch being written as the
 * skip.
 *
 * THE DISPLAY GATE REPUBLISHES THE PAGE WORD. sis_attract_count
 * nonzero copies sis_pageword into sis_pageword_live AND into the bank
 * register, then runs the attract advance and the display build. That
 * is the second write to that register in one call and it is not
 * redundant: the first forwarded what the latch left, this forwards
 * what the arm has just staged. */
void sis_frame_service(void)
{
    if (sis_frame_latch != 0u) {
        sis_ram_010++;
        sis_yscroll_live = sis_yscroll;
        sis_pageword_live = sis_pageword;
        sis_frame_latch = 0u;
    }

    at_put16(SIS_VREG_YSCROLL_ADDR, sis_yscroll_live);
    at_put16(SIS_VREG_XSCROLL_ADDR, 0);
    at_put16(SIS_VREG_BANK_ADDR, sis_pageword_live);

    if (sis_scroll_armed[0] != 0u && (int8_t)sis_scroll_step[0] >= 2
        && sis_slip == 1u) {
        sis_yscroll_pub();
    }

    sis_pulse_slow_step();
    sis_pulse_fast_step();
    sis_palette_cycle();
    sis_palette_drain();
#ifdef __m68k__
    /* THE HOST HAS NO MODEL OF EITHER SERVICE, so these two are the
     * cartridge's alone. $148 and $15A reach the motherboard ROM and
     * what they do there is not transcribed anywhere in src/, which is
     * why there is no #else staging a result: a host arm that quietly
     * did nothing would let a host test built on it agree with a port
     * that dropped the calls. diff_28788 stops at both trampolines on
     * the real machine instead, which is where the question can be
     * answered. */
    (void)bios_perform0(BIOS_THUNK_2E18);
    (void)bios_perform0(BIOS_THUNK_4CA0);
#endif
    sis_countdown_service();
    sis_trackball_sample();
    sis_service_poll();

    sis_watchdog_pet();

    if (sis_heartbeat[2] != sis_heartbeat[0]) {
        sis_heartbeat[2] = sis_heartbeat[0];
        sis_deadman_stall = 0;
    } else {
        sis_deadman_stall++;
        if (sis_deadman_stall > 0x14) {
            sis_deadman();
        }
    }

    sis_boot_poll();

#ifdef __m68k__
    /* THE WHOLE ARM IS CARTRIDGE-ONLY BECAUSE ITS INPUT IS. Every
     * branch below turns on the queue depth $160 answers, and nothing
     * in src/ models that service, so there is no honest host value to
     * stand in for it. A stub answering zero would be worse than the
     * #ifdef: zero is what the real query answers in the fixture, so
     * the equal branch would always be the one taken and a host test
     * would agree with a port whose two edges were swapped. */
    if (sis_snd_timer != -1) {
        const int16_t depth = (int16_t)bios_perform0(BIOS_THUNK_3F78);

        if (depth == 0) {
            sis_snd_state = 0u;
        }
        if (depth < sis_snd_timer) {
            sis_snd_timer = depth;
        } else if (depth > sis_snd_timer) {
            sis_sound_request(0x41);
            sis_snd_timer = depth;
            if (sis_master == 1) {
                if (sis_chasetimer > 0u || sis_attract_page == 0
                    || sis_attract_page == 3) {
                    sis_chasetimer = 0xFFFFu;
                }
                sis_288f8();
            }
        }
    }
#endif

    if (sis_attract_count[0] != 0u) {
        sis_pageword_live = sis_pageword;
        at_put16(SIS_VREG_BANK_ADDR, sis_pageword);
        sis_attract_advance();
        sis_display_build();
    }
}

/* $10116, tagged for tools/audit.py (FUN_00010116).
 *
 * THE VBLANK HANDLER, which is to say the thing that calls
 * sis_frame_service above. It ends in `rte`, not `rts`, and it is
 * reached through a pointer at $10006 rather than by any call: nothing
 * in the ROM names this address, so substitute.py has no operand to
 * rewrite and the entry JMP is the whole mechanism.
 *
 * ORDER, AND WHY THE ACK IS FIRST. `clr.w` on sis_vblank_ack clears the
 * latch, so the hardware is released before any of the frame's work
 * runs rather than after it. Then the two pacer bytes, then the
 * service, then the stack mark.
 *
 * THE STACK MARK IS ALLOWED TO DISAGREE WITH ATARI'S. $400440 keeps the
 * deepest SP ever seen, and sis_stackfloor's cell note has the xref
 * that matters: nothing reads it. Our interrupt frame is not Atari's
 * four saved longs, so the numbers differ and must; what the
 * differential pins is the rule, that SP is stored when and only when
 * it is below the mark. Reading SP needs one asm statement because C
 * has no name for it - __builtin_frame_address is the frame pointer,
 * which is a different thing and would be wrong here.
 *
 * GCC OWNS THE PROLOGUE. `interrupt_handler` emits the `rte` and saves
 * whatever the body clobbers, which is why Atari's explicit
 * `movem.l {A1 A0 D1 D0}` has no counterpart below: writing one would
 * save those registers twice.
 *
 * SPLIT IN TWO, AND THE SPLIT IS NOT COSMETIC. The whole-program
 * cartridge reaches this through crt0.S's own vector, which saves the
 * registers and pets the watchdog before calling the body; calling the
 * HANDLER from there put an `rte` on top of a `jsr` return address,
 * and the rte read its PC two bytes out - from $00010154 it took
 * $01540000 and faulted on a line-F forever until the dog fired. The
 * ROM3 build substitutes $10116 and so still needs a real handler, so
 * both exist: the attribute stays on the wrapper. */
void sis_vblank_body(void)
{
    uint32_t sp;

    at_put16(SIS_VBLANK_ACK_ADDR, 0);

    sis_tick[0] = (uint8_t)(sis_tick[0] + 1u);
    sis_slip = (uint8_t)(sis_slip + 1u);

    sis_frame_service();

    __asm__ __volatile__ ("move.l %%sp,%0" : "=d" (sp));
    if (sp < sis_stackfloor) {
        sis_stackfloor = sp;
    }
}

__attribute__((interrupt_handler)) void sis_vblank_isr(void)
{
    sis_vblank_body();
}
