/* The frame pacing: $28DEA, which waits for the next vblank.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "pace.h"

#include "membus.h"
#include "memmap.h"
#include "recmap.h"

/* $10FCE's eleven calls, in the order it makes them. */
#include "actor.h"      /* $1493C */
#include "birds.h"      /* $19BAA */
#include "drive.h"      /* $12FD0 */
#include "enemy.h"      /* $1844A */
#include "marble.h"     /* $158CC */
#include "mini.h"       /* $1912C */
#include "romcall.h"    /* $13EE6, $189E2 and $17230 */
#include "score.h"      /* $28624 */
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
 * SEVEN OF THE ELEVEN ARE OURS and four are Atari's still: $13EE6,
 * $189E2, $158CC and $17230 go through reverse entries. The order is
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
    sis_rom_13ee6();
    sis_players_watch();
    sis_rom_189e2();
    sis_marble_walk();
    sis_actor_tick_all();
    sis_heartbeat[0]++;
    sis_rom_17230();
    sis_mini_tick();
    sis_bird_tick();
    sis_enemy_tick();
    sis_drive_tick();
    sis_heartbeat[0]++;
    sis_score_upload();
}
