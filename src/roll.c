/* THE PER-FRAME ROLLING CHAIN: $253BC, which records the footing, and
 * $121B8, the shell that moves the marble off it. sis_marble_dispatch
 * calls them in that order and lives in marble.c; see below for why
 * these two do not.
 *
 * $121B8, THE PER-FRAME ROLLING SHELL.
 *
 * It lives apart from sis_marble_dispatch, which calls it, for the
 * same reason sis_roll_steer lives in speed.c: tests/test_marble.c
 * links src/marble.c to check the ORDER the dispatch calls its tail in,
 * and it can only stub a routine whose definition is in a file it does
 * not link. A shell defined beside its caller cannot be stubbed, and
 * the host test loses the ordering assert rather than the shell.
 *
 * It takes a player slot, not a marble record. Four of its five callers
 * are COMPUTED calls out of $253EC, which reads +$D8 and so passes the
 * $E2 player records; the fifth, $158F6, passes the $7C marble records,
 * which is why every field it touches is inside the shorter stride.
 */

#include "roll.h"

#include "heightfield.h"
#include "marble.h"     /* sis_marble_despawn, the lost-marble tail */
#include "memmap.h"
#include "hud.h"
#include "membus.h"
#include "mobrec.h"
#include "players.h"
#include "proxwalk.h"  /* sis_proxwalk, the $29CCE walk */
#include "recmap.h"
#include "romcall.h"
#include "score.h"
#include "tilt.h"
#include "screenpos.h"  /* sis_screen_track, the primary-slot arm */
#include "sight.h"

/* THE TEN BELOW ARE A FAIR MEASURE OF THIS ROUTINE: a shell that calls
 * into acid, actors, enemies, birds, the mini, regions, the spawn
 * chain, orientation, bumps and the cue queue is the hub the candidate
 * metric says it is. */
#include "acid.h"
#include "actor.h"
#include "birds.h"
#include "bump.h"
#include "enemy.h"
#include "mini.h"
#include "orient.h"
#include "region.h"
#include "setup.h"
#include "sndcue.h"

/* The flags every collision call below is wrapped in. $121B8 clears
 * both, makes the call, and asks the terrain again if either came
 * back set: a routine that moved the marble invalidates the point
 * $1BAB2 published. Spelled once here because the ROM spells it six
 * times, identically, and a reader counting the calls should not have
 * to re-read the same four instructions each time. */
static void sis_roll_requery(const struct sis_player_rec *rec)
{
    if (sis_bounce_x[0] != 0u || sis_bounce_y[0] != 0u)
        sis_query_point(rec);
}

/* $121B8, tagged for tools/audit.py (FUN_000121b8).
 *
 * ONE RECORD'S FRAME: integrate the velocity, ask the terrain where
 * that put it, run the collision chain, settle a fall, and pay out
 * whatever the landing earned. 1636 bytes and twenty-eight callees,
 * which is why substituting it closes twenty-two call boundaries.
 *
 * IT IS NOT A MARBLE ROUTINE, DESPITE THE COMPANY IT KEEPS. $158F6
 * hands it the two records at sis_marbrec; $253EC hands it a PLAYER
 * SLOT, through `jsr (A4)` with $121B8 loaded into A4, at four sites.
 * $253EC reads +$D8, which is past sis_marble_rec's $7C stride and
 * inside sis_player_rec's $E2, so the two callers genuinely differ in
 * what they pass. The routine's own answer to that is `primary`
 * below.
 *
 * THAT DISTINCTION BROKE LEVEL 1 ONCE. oracle_effects.rhai records a
 * port correct for the two marble records alone: given an entry
 * patch, a player slot went through it, sis_gatehit and sis_holes
 * were silenced, and the goal stopped triggering. The entry patch
 * substitutes a routine for EVERY caller, so a port of this one is
 * either right for both kinds of record or it is wrong in the way
 * that is hardest to see.
 *
 * `primary` IS A POINTER TEST, because Atari's is. $12224 compares A2
 * against $400018 and $4000FA, the two player slots, and the flag
 * decides seven things: which of the two "lost the marble" arms runs,
 * whether the actor, acid, enemy, mini and bird chain runs at all,
 * whether the orientation call happens, and whether the slope push
 * does.
 *
 * FOUR DEAD INSTRUCTIONS ARE NOT REPRODUCED. $121D2 through $121E4
 * load $401C28, $401C30, $401C38 and $401C40 into D0, each
 * overwriting the last, and D0 is then overwritten again before it is
 * read. They compute nothing and the four addresses are never used.
 * They are Atari's compiler, not Atari's program. The `nop` after
 * each `neg.l` is the same kind of thing.
 *
 * THE SHIFT BY 19 IS SIXTEEN PLUS THREE: sixteen drops the fixed
 * point's fraction and three takes pixels to tiles, which is the
 * reading players.h already gives for last_tile_x. It is `asr.l`, so
 * the position is signed here even though sis_save_x is a u32 cell. */
void sis_roll_frame(struct sis_player_rec *rec)
{
    uint8_t primary;
    int32_t ground;
    int32_t drop;
    int16_t span;
    int32_t vel_x;
    int32_t vel_y;
    int16_t fold;

    sis_save_x = rec->pos_x.all;
    sis_save_y = rec->pos_y.all;
    sis_save_gnd = rec->ground.all;
    sis_prev_tile_x = (int16_t)((int32_t)sis_save_x >> 19);
    sis_prev_tile_y = (int16_t)((int32_t)sis_save_y >> 19);

    primary = (rec == &sis_slots[0] || rec == &sis_slots[1]) ? 1u : 0u;

    sis_tile_y = 0xFFFFu;
    sis_tile_x = 0xFFFFu;

    sis_query_point(rec);

    /* LOST BEFORE IT MOVED. The ground this frame against the height
     * the record still carries from last frame: more than $100000
     * below and the marble is gone, which is checked before the
     * velocity is applied rather than after. */
    if ((int32_t)sis_ground(0) - (int32_t)rec->ground.all > 0x100000) {
        if (primary != 0u) {
            sis_15884();
            sis_sound_request(0x46);
            rec->countdown = 0x65u;
            sis_rspawn(rec, 4);
        } else {
            sis_marble_despawn((struct sis_marble_rec *)(void *)rec, 1, 1);
        }
        return;
    }

    rec->pos_x.all += rec->vel_x.all;
    rec->pos_y.all += rec->vel_y.all;
    rec->ground.all += rec->unk_08.all;

    sis_query_point(rec);
    sis_support_scan();

    /* THE SCREEN EDGE, AND IT IS A DIAGONAL TEST. The published row
     * minus the published column plus $88 says how far along the
     * board's diagonal the record now is; under 4 or over $11C is off
     * one of the two ends. It only corrects when the velocity is
     * carrying it FURTHER off, which is what the second half of each
     * arm compares, and the correction re-centers both axes on the
     * mean of the two velocities. */
    vel_x = (int32_t)rec->vel_x.all;
    vel_y = (int32_t)rec->vel_y.all;
    span = (int16_t)(sis_pub_y - sis_pub_x + 0x88);
    if ((span < 4 && vel_x > vel_y) || (span > 0x11C && vel_y > vel_x)) {
        int32_t mid;

        sis_swap_vel(rec);
        rec->pos_x.all = sis_save_x;
        rec->pos_y.all = sis_save_y;
        mid = (vel_y + vel_x) >> 1;
        rec->pos_x.all += (uint32_t)mid;
        rec->pos_y.all += (uint32_t)mid;
        sis_query_point(rec);
    }

    sis_bounce_y[0] = 0u;
    sis_bounce_x[0] = 0u;
    sis_bounce((struct sis_marble_rec *)(void *)rec);
    sis_roll_requery(rec);

    /* THE TWO EARLY RETURNS SIT BETWEEN THE CALL AND ITS REQUERY, and
     * the order is the ROM's: $29CCE runs, cls $0A or mode 4 leaves
     * at once, and only a record that survives both asks the terrain
     * again. */
    sis_bounce_y[0] = 0u;
    sis_bounce_x[0] = 0u;
    sis_proxwalk(rec);
    if (rec->cls == 0x0Au)
        return;
    if (rec->mode == 0x04u)
        return;
    sis_roll_requery(rec);

    /* THE FLAGS ARE CLEARED AND NOT READ HERE. $1239C clears both and
     * then gates the requery on $1BC88's ANSWER instead, which is the
     * one place in the chain that does. Keeping the clear is faithful
     * and not pointless: nothing sets them again before the tail. */
    sis_bounce_y[0] = 0u;
    sis_bounce_x[0] = 0u;
    if (sis_marble_bump(rec) != 0)
        sis_query_point(rec);

    if (primary != 0u) {
        if (sis_caught(rec) != 0)
            sis_query_point(rec);
        if (sis_acid_touch(rec) != 0)
            sis_query_point(rec);
        if (sis_enemy_land(rec) != 0)
            sis_query_point(rec);
        sis_mini_squash(rec);
        sis_bird_catch(rec);
        if (rec->mode == 0x0Bu)
            return;
        sis_region_update(rec);
    }

    ground = (int32_t)sis_ground(0);
    sis_rom_160f6((int32_t)SIS_OFF(rec), ground);

    /* A FALL STARTS HERE. Half a unit of height gained or lost in one
     * frame, with no class and no upward velocity, is the record
     * coming off an edge: support_state 2, the tile it left recorded,
     * and a downward push of $6000 to get it moving. */
    drop = (int32_t)rec->ground.all - (int32_t)sis_save_gnd;
    if (drop < 0)
        drop = -drop;
    if (drop > 0x80000 && rec->cls == 0u
        && (int32_t)rec->unk_08.all <= 0) {
        rec->support_state = 2u;
        rec->fall_tile_x = (int16_t)sis_tile_x;
        rec->fall_tile_y = (int16_t)sis_tile_y;
        rec->unk_08.all = 0xFFFFA000u;
        sis_sound_request(0x45);
    }

    if (rec->support_state == 2u) {
        if (ground >= (int32_t)rec->ground.all) {
            /* LANDED. The drop is measured from fall_from, not from
             * last frame, which is what makes it the whole fall; >> $F
             * scales it for $25C74. */
            rec->support_state = 0u;
            rec->unk_08.all = 0u;
            drop = (int32_t)rec->fall_from.all - ground;
            if (drop < 0)
                drop = -drop;
            drop >>= 15;
            rec->ground.all = (uint32_t)ground;
            sis_impact(rec, drop);
            sis_sound_request(0x46);
            sis_sound_request(0x5D);
            if (sis_level == 3u && rec->region == 0x04u)
                sis_sound_request(0x10);

            /* THE HUD ARMS ARE LEVEL 1 ONLY, counting from zero, and
             * one-shot per player: sis_ram_3ba carries a bit for each
             * and an arm whose bit is already set falls straight
             * through to the award with award still -1, which is the
             * sentinel that stops the shift and lands exactly on the
             * no-award boundary below. */
            if (sis_level == 0u
                && (rec->region == 0x01u || rec->region == 0x02u
                    || rec->region == 0x03u)) {
                struct sis_hud_rec *hud = &sis_hudrec[rec->index];
                uint8_t bit = (uint8_t)(rec->index + 1u);
                int16_t award = -1;

                if (rec->region == 0x01u && (sis_ram_3ba[0] & bit) == 0u) {
                    sis_ram_3ba[0] |= bit;
                    award = (int16_t)(sis_pub_y - 0x1E8);
                    hud->x = sis_pub_x;
                    hud->y = sis_pub_y;
                    hud->z = sis_norm;
                    hud->style = 0u;
                    sis_hud_project(hud);
                    sis_mob_add(0x2A, rec->index);
                } else if (rec->region == 0x02u
                           && (sis_ram_3ba[0] & bit) == 0u) {
                    sis_ram_3ba[0] |= bit;
                    award = (int16_t)(sis_pub_y - 0x238);
                    hud->x = sis_pub_x;
                    hud->y = sis_pub_y;
                    hud->z = sis_norm;
                    hud->style = 0u;
                    sis_hud_project(hud);
                    sis_mob_add(0x2A, rec->index);
                } else if (rec->region == 0x03u
                           && (sis_ram_3ba[0] & bit) == 0u) {
                    sis_ram_3ba[0] |= bit;
                    award = (int16_t)(sis_pub_x - 0x210);
                    hud->x = sis_pub_x;
                    hud->y = sis_pub_y;
                    hud->z = sis_norm;
                    hud->style = 1u;
                    sis_hud_project(hud);
                    sis_mob_add(0x2A, rec->index);
                }

                /* THE SHIFT IS GUARDED, which a compiler would not
                 * write on its own: $12670 tests the word and skips
                 * the `asr.w #2` when it is negative, so -1 reaches
                 * the +7 unscaled and becomes exactly 6, and 6 is the
                 * value the last test rejects. */
                if (award >= 0)
                    award = (int16_t)(award >> 2);
                award = (int16_t)(award + 7);
                if (award > 13)
                    award = 13;
                if (award > 6)
                    sis_award(rec, award);
            }
        } else if ((int32_t)rec->fall_from.all
                   - (int32_t)rec->ground.all > 0x800000) {
            /* FELL TOO FAR TO COME BACK. The same two arms as the
             * entry test, with $64 rather than $65 in the countdown. */
            if (primary != 0u) {
                sis_15884();
                sis_sound_request(0x46);
                rec->countdown = 0x64u;
                sis_rspawn(rec, 4);
            } else {
                sis_marble_despawn((struct sis_marble_rec *)(void *)rec,
                                   1, 1);
            }
            return;
        }
    } else if (rec->support_state == 0u) {
        rec->ground.all = (uint32_t)ground;
    }

    sis_screen_track(rec, 0);
    if (primary != 0u && rec->mode != 0x01u && rec->mode != 0x05u)
        sis_orient(rec);
    sis_gate(rec);
    sis_tilt_apply(rec);
    if (rec->support_state != 0u)
        return;

    /* THE CLASS FOLD, and -1 means no call rather than a mode of -1.
     * Nine of the classes are excluded outright and everything the
     * three named groups do not cover folds to 0. */
    switch (rec->cls) {
    case 0x2Du: case 0x2Eu: case 0x3Bu:
        fold = 2;
        break;
    case 0x38u: case 0x39u: case 0x3Au:
        fold = 4;
        break;
    case 0x2Fu: case 0x30u: case 0x31u:
        fold = 3;
        break;
    case 0x10u: case 0x17u: case 0x18u:
    case 0x32u: case 0x33u: case 0x34u:
    case 0x35u: case 0x36u: case 0x37u:
        fold = -1;
        break;
    default:
        fold = 0;
        break;
    }
    if (fold != -1)
        sis_actor_drag((struct sis_actor_rec *)(void *)rec, fold);

    if (primary != 0u && sis_master != 1)
        sis_slope_push(rec);
}


/* $12886, tagged for tools/audit.py (FUN_00012886).
 *
 * THE VELOCITY PAIR, EXCHANGED. Five instructions, one argument, and
 * the only memory it touches is the eight bytes it was handed.
 *
 * IT TAKES A PLAYER RECORD AND NOT A SHARED HEAD. The port in
 * old-ports/slots.c typed the argument as a prefix that five record
 * kinds embedded so they could share one signature. tools/memmap.py
 * refuses that type by name, and it was never needed here:
 * sis_roll_frame is the only caller and hands it a player record.
 *
 * $122FA IS THE ONE CALL SITE, and the guard above it says when: the
 * screen column is below 4 or above $11C - the marble is at the left
 * or right limit of the view - and the component carrying it further
 * out is the larger of the two. Exchanging them turns it back. */
void sis_swap_vel(struct sis_player_rec *rec)
{
    const uint32_t held = rec->vel_x.all;

    rec->vel_x.all = rec->vel_y.all;
    rec->vel_y.all = held;
}

/* $1286E, tagged for tools/audit.py (FUN_0001286e).
 *
 * THE SAME PAIR, EXCHANGED AND NEGATED: (vx, vy) becomes (-vy, -vx),
 * which is a quarter turn where sis_swap_vel above is a reflection. The
 * two are one instruction apart in the ROM and easy to confuse, so
 * diff_1286e picks its cases to separate them: one axis zero catches a
 * port that negated without swapping, both axes negative catches one
 * that swapped without negating.
 *
 * NOTHING CALLS IT. The address appears nowhere in the 128KB program -
 * not behind a jsr or jmp, not as a relative branch, and not as a
 * longword in any table - and Ghidra agrees, with zero xrefs. Atari
 * left an unused variant of its neighbor. So there is no routines.rhai
 * row and there can never be one: diff_1286e plants the entry, which is
 * the only way this code can run at all.
 *
 * THE NEGATION IS UNSIGNED, and that is not a style choice. $80000000
 * is its own NEG.L on a 68010, because the negation does not fit, and
 * -(int32_t)x is undefined for exactly that value. Modular arithmetic on
 * uint32_t reproduces the instruction; J4 is the vector that would catch
 * the signed spelling. */
void sis_turn_vel(struct sis_player_rec *rec)
{
    const uint32_t held = rec->vel_x.all;

    rec->vel_x.all = 0u - rec->vel_y.all;
    rec->vel_y.all = 0u - held;
}

/* $253BC, tagged for tools/audit.py (FUN_000253bc).
 *
 * WHERE THE MARBLE IS STANDING, RECORDED WHILE IT STILL IS. The
 * dispatch calls this before the shell moves anything, so these four
 * fields describe the footing the move is about to leave: the tile it
 * is over, the height a fall from here is measured against, and the
 * region a respawn puts it back in. $121B8 reads all four back.
 *
 * THE GATE IS +$36 AND IT TESTS FOR ZERO. A marble already off the
 * ground has no footing to record, and a port that recorded anyway
 * would overwrite the height it fell FROM with the air it is in, which
 * is the fall distance $121B8 then measures.
 *
 * `asr.l` AND A WORD STORE, which is the whole of the arithmetic: a
 * negative position gives a negative tile index rather than a large
 * positive one, and 19 rather than 16 or 20 is what puts the index on
 * a tile. The differential pins both.
 *
 * +$1B IS THE REGION, NOT THE MODE. It goes to +$1D, which players.h
 * names respawn_group for the reason this copy exists.
 */
void sis_mark_footing(struct sis_player_rec *rec)
{
    if (rec->support_state != 0u)
        return;

    rec->last_tile_x = (int16_t)((int32_t)rec->pos_x.all >> 19);
    rec->last_tile_y = (int16_t)((int32_t)rec->pos_y.all >> 19);
    rec->fall_from.all = rec->ground.all;
    rec->respawn_group = (int8_t)rec->region;
}
