/* Sisyphus $29CCE worker: the marble proximity worker,
 * its $1BC88 slot swap, the $1CD00 plane projection, and
 * the $2648C publish plus $13A98 bounded RNG leaves.
 *
 * Table addresses ride in the struct as mem offsets,
 * matching the sibling ports: tests use fixture offsets
 * while the live game uses absolute addresses. Word
 * arithmetic wraps the low 16 bits and signed compares
 * use the sign-extended word, matching the 68010 exactly.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 */
#ifndef SISYPHUS_CL_H
#define SISYPHUS_CL_H

#include <stdint.h>

#include "membus.h"
#include "respawn.h"
#include "script.h"
#include "slots.h"
#include "text.h"

/* Shared worker accessors: big-endian reads and writes
 * plus the 68010 wrap helpers. The $121B8 shell lives in
 * its own object but threads the same cells, so these
 * stay visible across the family.
 *
 * Inline, and over src/membus.h rather than a private
 * byte assembly. Out of line they cost a jsr plus two or
 * three pushes at each of their 466 call sites, and the
 * byte form also forfeited SIS_NATIVE_MEMBUS: this family
 * was paying five instructions for the move.l the rest of
 * the port already emits as one.
 *
 * The image parameter is `img` for the reason membus.h
 * gives: this is a header, so `mem` here would shadow the
 * file-scope `mem` the tests declare. */
static inline uint16_t cl_u16(const uint8_t *img, uint32_t off)
{
    return rd_w(img, off);
}

static inline int16_t cl_s16(const uint8_t *img, uint32_t off)
{
    return (int16_t)rd_w(img, off);
}

static inline uint32_t cl_u32(const uint8_t *img, uint32_t off)
{
    return rd_l(img, off);
}

static inline int32_t cl_s32(const uint8_t *img, uint32_t off)
{
    return (int32_t)rd_l(img, off);
}

static inline void cl_put16(uint8_t *img, uint32_t off, uint16_t v)
{
    wr_w(img, off, v);
}

static inline void cl_put32(uint8_t *img, uint32_t off, uint32_t v)
{
    wr_l(img, off, v);
}

/* Wrap a computed value to a signed word, as add.w/sub.w do. */
static inline int16_t cl_wrap(int v)
{
    return (int16_t)(uint16_t)v;
}

/* Wrap a computed value to a signed long, as add.l/sub.l/muls.w
 * do. The argument is unsigned because every caller now does the
 * arithmetic in uint32_t, which wraps by definition rather than
 * by the 64-bit detour this used to take. The target has no
 * 64-bit anything, so that detour bought a __muldi3 call per
 * product where __mulsi3, or a bare muls.w, says the same. */
static inline int32_t cl_wrap32(uint32_t v)
{
    return (int32_t)v;
}

/* $29CCE context: the full respawn table set plus the
 * publish longs, the $24AC6 pointer table, the $24AD6
 * velocity bytes, the $400394 D6-count word, and the
 * $24C5E entry table. The $13A98 state word travels as
 * an explicit caller variable, not in the struct. */
/* SEVEN FIELDS HELD NOTHING AND ARE GONE, leaving the respawn tables
 * as the only thing this carries. Every one was a ROM immediate or an
 * already-named cell, which $1BC88's prologue says outright:
 * `move.l #0x400018,D4`, `movea.l #0x24AD6,A4`, `movea.l #0x400394,A0`
 * and `movea.l #0x24AC6,A0`. src/collide.c reaches all seven absolutely
 * now - g684/g688/g68C as the display block's own save_x, save_y and
 * unk_0C, cnt394 as SIS_LEVEL_ADDR, and the three tables by the names
 * memmap.py gives them.
 *
 * THE BOARD HAD BEEN PASSING ZEROS. board_foefold stages a
 * struct sis_shell with `.eef8` and nothing else, so the embedded copy
 * of this struct was zero-initialised and every read through it went
 * to address 0. These fields were not merely redundant on the board;
 * they were wrong there, and no vector could see it because the host
 * fixtures stage their own values into them. */
/* A POINTER, NOT A COPY, and that is what unblocked ROM3. While this
 * held a struct sis_respawn BY VALUE no static initialiser could fill
 * it - sis_board_respawn is not a constant expression - and a struct
 * assignment was no way out either, because it lowers to memcpy and
 * rom3.ld has no libc to resolve. A forward should be a pointer; it
 * only ever was one in effect. */
struct sis_rsp_fwd {
    const struct sis_respawn *rsp;
};

/* NOT ONE ROUTINE IN THIS FILE CARRIED A SUBJECT TAG, and that is why
 * the family was never once offered as a candidate. coverage.py claims
 * a routine by finding `(FUN_00xxxxxx)` in the doc comment above the
 * declaration - slots.h has 116 of them and this header had none - and
 * its own note says an untagged port "is invisible to every count
 * here". No claim means no row in tools/candidates.py, so nine
 * routines and 1463 lines sat outside every ranking. The tags below
 * are the prerequisite for converting any of them. */

/* $2648C: publish the three display-block longs into a record's
 * pos_x, pos_y and ground (FUN_0002648c).
 *
 * ONE ARGUMENT, WHICH IS ALL THE ROM TAKES. The decompile is four
 * lines over `param_1` with $400684, $400688 and $40068C as
 * absolutes, so the three longs this used to be HANDED are the
 * routine's own reads. `mem` went with them - every address here is
 * absolute - and the port took five arguments where the machine takes
 * one.
 *
 * A RECORD, NOT A SLOT OFFSET. It writes +$0C, +$10 and +$14, which
 * are pos_x, pos_y and ground out of the shared head, so the
 * parameter says so. */
void sis_republish(struct sis_rec_head *rec);

/* `sis_randb` IS GONE. It was a second port of $13A98 - src/rand.h
 * claims that routine for sis_rand - and the two differed only in the
 * zero bound and the signedness of the reduction compare, both of
 * which sis_rand now models. This family calls sis_rand directly. */

/* $1BC88: proximity slot swap. Returns the found flag.
 * Publishes, swaps slot/candidate position longs,
 * exchanges velocity through the sis_proxvel table, and
 * runs the retarget, sound, and killspawn tails
 * (FUN_0001bc88).
 *
 * ONE REAL ARGUMENT: `FUN_0001bc88(int *param_1)`, a record. The
 * port took five. `g690`, `g692` and `g694` are $1BC8A..$1BC96's
 * absolute reads of the display block's pub_x, pub_y and norm;
 * `base0` is the `#$00400018` and `#$004000FA` immediates at $1BD24
 * and $1BD36; `dis` and `latch` are sis_sound's own pair; and the
 * $24AC6 and $24AD6 tables are `#$00024AC6` and `#$00024AD6`. `mem`
 * went with all of them.
 *
 * A MARBLE RECORD, AND THE TABLE SAYS WHY. $24AC6 holds four longs -
 * $400018, $4000FA, $4009A4 and $400A20 - so the walk is over the
 * two PLAYER records and the two MARBLE records, mixed, which is
 * what the identity tests against the player bases are for. Every
 * field this routine touches is at the same offset in both arrays
 * (the shared head, plus +$36, +$56, +$58 and +$6C), and the marble
 * record is the one that names all four, so that is the type. The
 * retarget tail wants it anyway.
 *
 * `mem` IS GONE, as the note here said it would be: it survived only
 * as a forward to sis_rspawn, whose own machine takes
 * `FUN_00025bae(record, sub)`, and $25BAE is converted now. `rsp`
 * stays one tier longer - sis_rspawn still forwards it to
 * sis_rsetup, which keeps it for sis_scriptereq's sub-context. */
int sis_pairswap(struct sis_marble_rec *rec,
             const struct sis_respawn *rsp);

/* $29CCE context: the t6g leaf context plus the record
 * table, the $400666/$400668 flag cells, the $1EFF6
 * pointer table, the two planted script longs, the
 * $4003A6 RNG state cell, and the $12896 tables. The
 * record count rides along so tests can use short
 * tables while the live game passes 0x19. */
struct sis_proxwalk {
    /* EIGHT FIELDS LEFT THIS STRUCT AT ONCE, every one an absolute
     * $29CCE reaches for itself: `rec` and `nrec` were $400A9C and
     * 25, the drive records at the base of sis_cells on a $56 stride;
     * `f666` and `f668` are sis_bounce_x and sis_bounce_y; `eff6` is
     * sis_extab_t1; `randst` is $4003A6; and `scr0a`/`scr0c` were the
     * `#$0001DB80` and `#$00020FAA` script immediates.
     *
     * `t` SURVIVES ONLY TO REACH $1CD00, which needs it to reach
     * $25BAE. `script` is sis_script's own context. */
    struct sis_rsp_fwd t;
    struct sis_script script;
};

/* $29CCE: the marble proximity worker dispatcher. Walks
 * nrec records at rec (stride 0x56, skipping cleared
 * +0x18 cells) and runs the type switch at +0x1F,
 * breaking to the sound tail and flag fold when the
 * slot +0x58 byte leaves the continue set
 * (FUN_00029cce). */
void sis_proxwalk(struct sis_marble_rec *marble,
               const struct sis_proxwalk *d);

/* $121B8 context: the t6g leaf context plus the record
 * tables, switch cells, and table longs the marble
 * leaves read. Counts ride along so tests can use short
 * tables while the live game passes the ROM counts. */
struct sis_shell {
    struct sis_rsp_fwd t;
    /* TEN MEMBERS STOOD HERE AND NOTHING READ ONE OF THEM. `randst`,
     * `en760`, `g697`, `g699`, `tab1881`, `n1881`, `tab175c`, `n175c`,
     * `g6a4` and `g6a6` fed leaves that have each since learned to
     * reach their own data - the notes below and in tests/test_collide.c
     * record which went with which - but the members were left behind
     * when their readers went. Seven had no reader anywhere in src or
     * tests; board.c still wired `randst`, and a host fixture still
     * staged `g6a4` and `g6a6`, writing cells no code ever looked at.
     * A member nothing reads is not free: it is one more place to
     * stage a wrong address and never be told.
     *
     * `eef8` stood here too. sis_velfold reaches the rescale curve
     * itself; it was this struct's only reason to exist for two
     * closures. */
    /* $121B8 shell: the $29CCE record walk as its own
     * struct. Its leaf core mirrors the t6g core above;
     * tests set both to the same cells. The flag cells
     * ride in the bounce struct below. */
    struct sis_proxwalk w29;
    /* `g69a`, `g69c`, `state390`, `ba3ba` and `hud98c` WENT THE WAY
     * OF `t0tilt`, `cat`, `snt` and `hol`. All five held nothing but
     * an address, and every one of those addresses is a cell the map
     * already names: $40069A and $40069C are sis_prev_tile_x and
     * sis_prev_tile_y, $400390 the master word, $4003BA the mask byte
     * and $40098C the HUD base. A member that only ever carries a
     * constant is a second place for that constant to be wrong -
     * board.c spelled all five, and every host fixture spelled them
     * again. The shell reaches them through SIS_*_ADDR now. */
    /* $121B8 shell tables, matching the sibling ports.
     * The caught/snatch/holes level cells name the
     * $400394 word (all three gates read it in the
     * ROM); tests point them at cnt394. The gate
     * scroll state copies by value: the ROM keeps no
     * cross-call state beyond the RAM the scan itself
     * threads. */
    /* `cat` went the same way as `snt` and `hol` below: sis_caught
     * takes the player record and reaches its own six cells. */
    /* `snt` was here and NOTHING OUTSIDE THE HOST TEST EVER FILLED IT -
     * no board_* staging names a single member, so every live call read
     * a zeroed struct. struct sis_snatch is gone; sis_snatch takes the
     * player record and reaches its own cells. */
    /* `foe` was here and NOTHING EVER READ IT - w121b8.c does not
     * mention the name, and board_foefold stages only `.eef8`. It was
     * the third dead copy of struct sis_foe, which is gone now; see
     * slots.h for where its eight fields went. */
    /* `hol` was here too, and the same way: sis_holes takes the player
     * record and reaches the type-$0F array absolutely. */
    struct sis_text txt;
    /* `tpos` was here and nothing ever read it; sis_textpos takes no
     * context now, so the type it named is gone too. */
    /* `kil` was here; struct sis_kill is gone, its last two fields
     * having been $15BD0's own player base and count word. */
    /* No `spn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
    /* BY POINTER, NOT BY VALUE, and board.c is why: a by-value member
     * cannot be initialized from sis_board_sight at file scope, C
     * requiring a constant expression there, so a second closure would
     * have had to spell all twenty addresses again. This is the cascade
     * board.h already records for sis_board_sight and
     * sis_board_respawn - one object, taken by pointer, a correction to
     * it reaching every reader. sis_gate takes it this way anyway. */
    const struct sis_sight *sgt;
    /* `sst` was here and w121b8.c copied it into a local, handed the
     * local to sis_gate and discarded it - updated by nothing, read by
     * nothing. struct sis_sstate is gone; see src/phys.h. */
};

/* $1881C: marble gate leaf over the $401650 records.
 * Returns the matched flag: on a full match it plants
 * the response velocities and sound $45, otherwise it
 * folds the velocities when the height word is close
 * (FUN_0001881c). */
/* ONE ARGUMENT: `FUN_0001881c(int *param_1)` returning a byte, and
 * nothing else. `tab1881` and `n1881` were the flat literal $401650
 * and the trip count $24 - the $10 row records inside sis_cells at
 * +$BB4, typed by struct sis_row_rec, whose timer/tile_x/tile_y/
 * height are exactly the four fields read. `g697` and `g699` are the
 * LOW BYTES of the display block's tile_x and tile_y words, `en760`
 * is sis_ram_760, and `randst` is $4003A6, which $13A98 reads and
 * writes absolutely. It calls nothing that needs `mem`. */
int sis_gatehit(struct sis_marble_rec *rec);

/* $25E7C: velocity fold over the slot pair through the
 * sis_rescale_curve table. Mode 2/3/4 pick the response
 * blend, anything else takes the plain difference
 * (FUN_00025e7c).
 *
 * TWO ARGUMENTS, A RECORD AND A MODE: `FUN_00025e7c(uint *param_1,
 * char param_2)`. The port took four. `mem` and the slot offset were
 * one record, and `d` - a whole struct sis_shell - existed so this
 * routine could reach $1EEF8, which $25EE4 and $25EF6 reference as an
 * immediate. ONE FIELD OF THIRTY-THREE, and declining the pointer
 * that carried it had already caused a real bug once.
 *
 * A HEAD AND NOT A FULL RECORD: it touches +$00 and +$04 and nothing
 * else, and both marble and player records agree there. */
void sis_velfold(struct sis_rec_head *rec, int mode);

/* $25DF6: slope push over the $4006A4/$4006A6
 * words. Quadruples a word past 11, then adds the words
 * scaled by $800 to the slot pair, or subtracts them
 * when the $400394 word is not 4 (FUN_00025df6). */
/* ONE ARGUMENT: `FUN_00025df6(int *param_1)`. `g6a4` and `g6a6` are
 * the display block's gdelta_0 and gdelta_1 - memmap.py already noted
 * that $4006A4 and $4006A6 are sis_gdelta_0 and _1 - and the level
 * word, which picks whether the impulse is added or subtracted, is
 * $400394 read as an absolute. A head: +$00 and +$04 only. */
void sis_slopepush(struct sis_rec_head *rec);

/* $175C8: acid-home leaf over the $401482 records.
 * Returns 1 when a live record overlaps the marble
 * window, planting the sub-9 respawn and sound $5E.
 * NOTE ($175C8 return): on the no-hit path the ROM
 * falls out with the D2 scratch byte still set, so it
 * returns the last live record's window low byte (or
 * the entry scratch when no record is live, which the
 * port reports as 0). The RHAI differential pins the
 * live behavior (FUN_000175c8). */
/* ONE REAL ARGUMENT: `FUN_000175c8(int param_1)`. `tab175c` and
 * `n175c` were the flat literal $401482 and the trip count 7 - the
 * seven type-$0E records, which live inside sis_cells and whose extent
 * sis_extab_t0e attests from the ROM side. `g690`/`g692` are the
 * display block's pub_x and pub_y, read as absolutes, and the level
 * word gates the whole routine. `rsp` is $25BAE's; `mem` was too, and
 * went when $25BAE took the record. */
int sis_acidhit(struct sis_marble_rec *rec,
              const struct sis_respawn *rsp);

/* $121B8: the per-frame marble worker shell over the
 * ported leaves. Snapshots velocity, integrates near
 * ground, runs the support/bounce/$29CCE/$1BC88
 * sequence, the primary-leaf block, the fall/land
 * section, and the scroll/gate/tilt/fold tail. Leaf
 * behavior stays covered by the leaf tests; the RHAI
 * differential pins the live dispatch (FUN_000121b8). */
void sis_shell_step(struct sis_rec_head *rec,
                    const struct sis_shell *d);

/* $1CD00: plane projection over the entry table.
 * Returns 0 or 1. The killspawn/spawn-4 sub-branch
 * reuses the respawn tables through t->rsp
 * (FUN_0001cd00). */
/* THREE REAL ARGUMENTS: `FUN_0001cd00(int *param_1, int param_2,
 * char param_3)` - the record, the drive record the caller's walk is
 * on, and the plane-group index. The port took five, and `t` was the
 * LAST holder of a struct sis_rsp_fwd.
 *
 * `g690`/`g692`/`g694` are the display block's pub triple and the
 * save triple is the same block three fields earlier; `base0` is the
 * `#$00400018`/`#$004000FA` pair, which cl_isplayer answers; the
 * sound pair is sis_sound's own; and $24C5E is sis_planetab, already
 * a map cell. `rsp` rides on to $25BAE; `mem` did too, and went when
 * $25BAE took the record.
 *
 * THE DRIVE RECORD IS READ THROUGH ITS HEAD ONLY - pos_x, pos_y and
 * ground - which is why the parameter is a head and not the full
 * struct sis_drive_rec its caller walks. */
int sis_planehit(struct sis_marble_rec *rec, const struct sis_rec_head *drv,
             uint32_t flag, const struct sis_respawn *rsp);

#endif
