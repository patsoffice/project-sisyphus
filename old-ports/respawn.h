/* Sisyphus respawn chain: the $25FC2 link-closed set.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * The $25FC2 stepper advances the slot animation script and,
 * at its -1 end, runs the respawn state machine: mode 1/5
 * replant, mode 2 flavor handling with the player-slot
 * unqueue, anything else through the $65 respawn. $25BAE
 * plants the sub-2, sub-9, and sub-4 states; sub-4 runs the
 * $2591A level entry, which finds a spawn point, publishes,
 * grounds, clears, winds the rose, scrolls, and runs the
 * $13966 requester. $25C74 steps the animation with the
 * player/normal split and the kill path. The shared leaves
 * are the $17CB8 proximity scan, the $1CABA extent rebuild,
 * the $1CC62 ground query, the $1B9CC scroll tracker, and the
 * $1BAB2 publish entry; $25B40 is the existing windrose.
 * Absolute ROM addresses stay literal and read as mem
 * offsets in tests, matching the sibling ports.
 */
#ifndef SISYPHUS_RESPAWN_H
#define SISYPHUS_RESPAWN_H

#include <stdint.h>

#include "script.h"

/* The record types this header's prototypes take. records.h defines
 * them; naming the tags here keeps the include graph one-way, the
 * same way dchain.h does it. */
struct sis_rec_head;
struct sis_scroll_rec;
struct sis_player_rec;

/* Respawn chain tables: the animation script base and plants, the
 * player slot base, the sound seam, the spawn-point result cells, the
 * publish display block, the slot count, and the requester
 * (FUN_00025FC2 and callees).
 *
 * TWENTY FIELDS, DOWN FROM FORTY-NINE, and the twenty-nine that went
 * were read by NOTHING. Each was a `SIS_*_ADDR` map constant that
 * boardrespawn.c wrote and no routine ever loaded back, because the
 * routine that once took it through the context now reaches it
 * absolutely - which is exactly what the `disp` and `kill` notes below
 * already recorded, one field at a time. They were: scr062, q3bc,
 * t1e2, tab1e, d3f4, d3fc, win, extb, t65a, ed0a, eb3a, ed36, ed62,
 * t76e, stp0, stp1, outb, pib, g6a2, g6a4, g6a6, c38, c42, c36, c2c,
 * m69e, idx, r2b and r3b. Deleting them must leave the ROM3 image
 * BYTE-IDENTICAL; if it moves, the deletion changed behavior.
 *
 * WHAT IS LEFT IS STILL NOT ONE CONTEXT, and the field list says so:
 * respawn.c reaches anim0, the four script plants and req; dchain.c
 * reaches g462, g466, g472, h97e and state; w121b8.c reaches g694,
 * g696 and g698; collide.c reaches nslots alone; and only base0, dis,
 * latch, g690 and g692 have two readers. The embedding sites admit
 * the same thing by naming it three different ways: dchain.h carries
 * it as `ground`, slots.h:870 as
 * `step`, the rest as `rsp`. Splitting it along those lines is the
 * next step, not this one. */
struct sis_respawn {
    uint32_t anim0;
    uint32_t scr_fd2;
    uint32_t scr_faa;
    uint32_t scr_fb6;
    uint32_t scr_15f;
    uint32_t base0;
    uint32_t dis;
    uint32_t latch;
    uint32_t g462;
    uint32_t g466;
    uint32_t g472;
    /* `disp` stood here. sis_rbab2 was its last reader in this
     * chain, and it reaches the display block absolutely now -
     * the quantize behind it takes no argument at all. */
    uint32_t g690;
    uint32_t g692;
    uint32_t g694;
    uint32_t g696;
    uint32_t g698;
    uint32_t h97e;
    uint32_t state;
    uint32_t nslots;
    /* `kill` stood here. sis_killslot reaches the player base and the
     * count word itself now - $15BD0 holds both as literals - and
     * that emptied struct sis_kill of its last two readers. */
    struct sis_scriptereq req;
};

/* Animation stepper: advance the script, plant the $15F
 * frame, and run the end-of-script state machine
 * (FUN_00025FC2). */
void sis_rstep(struct sis_player_rec *rec, const struct sis_respawn *t);

/* Spawn planter: sub-op 2, 9, or the full setup 4
 * (FUN_00025BAE).
 *
 * NO `mem` AND NO SLOT OFFSET. $25BB0 reads the record at `(0x8,SP)`
 * and $25BB4 the sub-op byte at `(0xf,SP)`; the two script pointers
 * are immediates at $25BF2 and $25C1C and the sound seam is a map
 * cell. `t` stays for sis_rsetup's forward alone. */
void sis_rspawn(struct sis_player_rec *rec, int sub,
                const struct sis_respawn *t);

/* Animation worker: bump the frame counter, run the player
 * or stranger path (FUN_00025C74). */
void sis_ranim(struct sis_player_rec *rec, int d,
               const struct sis_respawn *t);

/* Level entry: find a spawn point, publish, ground, clear,
 * wind, scroll, and request (FUN_0002591A).
 *
 * NO `mem` AND NO SLOT OFFSET. $2591C reads the record at `(0x8,SP)`
 * and the five cells the context used to supply - $400462, $400466,
 * $400698, $400696, $400472 - are absolutes in the routine. `t` stays
 * for sis_scriptereq's sub-context alone. */
void sis_rsetup(struct sis_player_rec *rec,
                const struct sis_respawn *t);

/* Spawn-point search, reverse table walk (FUN_000262B2).
 *
 * ONE ARGUMENT ON THE MACHINE: `FUN_000262b2(int param_1)`. `state`
 * and `tab1e` were the level word and sis_respawntab, and `g462`,
 * `g466` and `g472` the three result cells this commit named.
 *
 * `mem` AND THE SLOT ARE GONE NOW. It is a player record, as $2637A's
 * is: the only field it reads for itself is respawn_group at +$1D, and
 * the rest it hands to sis_rnear and sis_rprox. */
void sis_rfind(const struct sis_player_rec *rec);

/* Nearest same-class entry search (FUN_0002637A). Same five cells as
 * sis_rfind above, walking the same table forwards.
 *
 * ONE ARGUMENT, A PLAYER RECORD. $26382 is `movea.l $8(A6),A2` and the
 * three fields it reaches off it are all named now: respawn_group at
 * +$1D, which $2639A reads signed, and the search tile pair at +$32
 * and +$34 that $263xx subtracts each point's tile from. `mem` and the
 * slot offset are gone with them. */
void sis_rnear(const struct sis_player_rec *rec);

/* Scroll tracker: invalidate, publish, pack, and shift the
 * history (FUN_0001B9CC).
 *
 * TWO ARGUMENTS ON THE MACHINE: the record at $1B9D0 and the flag
 * BYTE at $1B9D4, read as `move.b (0x1f,SP),D0b`. Its five cells -
 * the publish pair, the tile pair and the height word - are
 * instruction literals, $1B9D8 loading $400690 into A3.
 *
 * struct sis_scroll_rec IS THE TYPE because the routine reaches past
 * the shared prefix, to the history triple at +$1E and the class byte
 * at +$58, and its callers hand it two different kinds. records.h
 * carries the cross-kind asserts that make the overlay honest. */
void sis_rscroll(struct sis_scroll_rec *r, int flag);

/* Ground query: rebuild when asked, fold the extent words
 * (FUN_0001CC62). */
int32_t sis_rground(int rebuild);

/* Extent rebuild over the terrain tables
 * (FUN_0001CABA). */
void sis_rcaba(void);

/* Proximity scan over the three record tables, reporting
 * 1, 2, 4, or 0 (FUN_00017CB8).
 *
 * FIVE FIELDS LEFT AT ONCE and all three arrays are the routine's
 * own: $400396 and $400018 for the players, sis_marbrec for the two
 * marbles, and sis_cells + $866 for the four type-4 records. `idx`
 * is sis_prox_idx, the witness cell it writes and nothing reads.
 *
 * `mem` AND THE SLOT ARE GONE. The arrays were always reached
 * absolutely, and the record is an IDENTITY rather than a subject:
 * $17CDA's `cmpa.l D4,A1` is the only use its first argument has, so
 * the walk skips itself and reads no field of it. */
int sis_rprox(const struct sis_rec_head *self, int x, int y, int r);

/* Publish entry: snapshot the record point into the display block and
 * rebuild the extents when the tile it lands on moves (FUN_0001BAB2).
 *
 * ONE ARGUMENT ON THE MACHINE, a record pointer in A1, and it reads
 * only pos_x, pos_y and ground - the shared prefix - so the head is
 * the type and not any one kind. The six publish cells it wrote
 * through the context are instruction literals in the display block;
 * see respawn.c. */
void sis_rbab2(const struct sis_rec_head *h);

/* $18CD2 scatter context: the RNG state word, the
 * scatter record base (stride 10), the palette block
 * rebuilt on flavor -1 with its two alternating tables,
 * the count cell, and the $18E6C insert tables. The
 * palette lives in RAM, so tests stage it in work-RAM
 * fixtures like any table. */
struct sis_18cd2 {
    uint32_t randst;
    uint32_t arec;
    uint32_t pal;
    uint32_t ptab0;
    uint32_t ptab1;
    uint32_t count;
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
};

/* PRNG scatter: fill count records at the scatter base,
 * spawn each through the insert, and record the count.
 * Flavor -1 rebuilds the palette first; a negative
 * flavor takes the direction word from rand(8) (-1) or
 * rand(2), and any other flavor is stored directly,
 * shifted up 11 (FUN_00018CD2). */
void sis_18cd2(int count, int flavor, const struct sis_18cd2 *t);

#endif
