/* Sisyphus display-builder chain behind $1BAB2: the X/Y
 * publish leaf, the slot-loop guard, the ground-proximity
 * worker, the publish-request driver, the sight drivers,
 * the spawner-sight worker, and the per-frame display
 * worker.
 *
 * Table addresses ride in the structs as absolute addresses,
 * matching the sibling ports: tests use fixture offsets
 * while the live game passes absolute addresses. Nothing
 * in this chain touches the Slapstic window or playfield
 * RAM: every read hits flat ROM tables or work RAM, and
 * every write lands in work RAM.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 */
#ifndef SISYPHUS_DCHAIN_H
#define SISYPHUS_DCHAIN_H

#include <stdint.h>

#include "respawn.h"
#include "slots.h"
/* struct sis_plantrec by value in struct sis_13ee6, and struct
 * sis_script_entry for sis_144e4's spawn tables. Safe to include here
 * where slots.h cannot take scriptdata.h: vblank.h is what reaches
 * slots.h for test_vblank.c, and it does not reach this header. */
#include "spawn.h"

/* The record types this header's prototypes take. records.h defines
 * them; naming the tag here keeps the include graph one-way. */
struct sis_t789_rec;
struct sis_f0f_rec;

/* $1BB08: publish the record's X/Y words to the shared cells, then
 * quantize (no Z publish, no extent rebuild).
 *
 * struct sis_1bb08 stood here with g690, g692 and disp in it. All
 * three are instruction literals - $1BB10 is
 * `move.w (A0),(0x00400690).l` - so there was nothing for a board to
 * choose, and the record head is the whole argument: it reads pos_x
 * and pos_y and nothing else. */
void sis_1bb08(const struct sis_rec_head *h);

/* $1BBAA context: the state word, the armed flag byte, the
 * threshold byte table, the class-list long table, the
 * slot count word, the compare byte, and the slot base
 * (stride $E2). */

/* $1BBAA: slot-loop guard leaf. When the flag is armed,
 * the state threshold clears the compare byte, and a
 * live mode-0 slot in the 2 < word < 7 window names a
 * listed class, disarm the flag and mark every live slot
 * at +0xCB. */
void sis_1bbaa(void);

/* $17934 context: the respawn tables for the extent
 * rebuild, the ground fold, and the proximity scan,
 * plus the record pointer table, the two class-list
 * tables, the clamp words, and the entry table. `disp`
 * went with sis_pubsplit's argument. */
struct sis_17934 {
    struct sis_respawn rsp;
    /* No `eff6`: $1EFF6 is sis_extab_t1, read as an
     * instruction operand at $17966. */
    uint32_t d62;
    uint32_t d92;
    uint32_t lo;
    uint32_t hi;
    uint32_t e1a;
};

/* $17934: publish-ground-proximity worker. Publish the
 * entry point, quantize, fold the rebuilt ground, and
 * keep the closest window hit in the display globals,
 * with the anchor fallback when nothing plants. */
void sis_17934(uint32_t slot, const struct sis_17934 *t);

/* $13068 context: the three countdown bytes and pointer
 * cells, the $40075E flag byte, the $40045C word, and
 * the publish-request and script tables. */
/* ONE FIELD, AND IT IS A PORT STRUCT RATHER THAN AN ADDRESS.
 *
 * THE EIGHT CELLS WENT FIRST. The flavor-3 trio's counters and cursors
 * are sis_drive_counts and sis_drive_cursors, two arrays on a two and a
 * four stride, and the flag and word are sis_ram_75e and sis_ram_45c.
 * They were SIX FIELDS SPELLED TWICE - BOARD_DRIVE held
 * c456/p44a/c458/p44e/c45a/p452 and BOARD_SCRIPT held
 * w456/w44a/w458/w44e/w45a/w452, the same addresses under other names.
 *
 * AND THEN `mem` WENT WITH $12896's. It was here only to forward to
 * sis_script, which this note used to say, and sis_script reaches
 * memory absolutely now. The record is still the FIRST argument, which
 * a watched row depends on: ab_sub reads the port's arguments off the
 * stack and compares them against the ROM's, so a port whose first
 * argument is not the ROM's reports every call as differing. That was
 * the reason `mem` moved into this struct in the first place, and it
 * holds without it. */
struct sis_13068 {
    struct sis_script scr;
};

/* $132E0: request cursor leaf. Advance the +0x3E cursor
 * past the flag word, reload it from +0x46 or +0x4A at
 * a -1 entry, and count the +0x1C word down, reporting
 * 1 only when the count reaches zero on a -1 entry. */
int sis_132e0(uint32_t slot);

/* $13068: publish-request driver. Run the flavor-3
 * countdown trio, dispatch the slot mode through the
 * request, cursor, and script calls with the mode-1
 * re-loop, then run the trailing request on a set tail
 * unless the record flag holds 1. */
void sis_13068(uint32_t slot, const struct sis_13068 *t);

/* Setup helper (FUN_00012FD0): in state 2 scan the player
 * slots for a live class-10 or class-9 slot with the flag
 * set and plant it once, then run the word copy when its
 * flag is set, then run the 25-entry drive table. The
 * struct lives here so the linker keeps one object for
 * the driver and its only setup caller. Every address is
 * absolute. */
/* A null `drive` DECLINES the 25-entry drive loop and counts the
 * records it would have driven, rather than dereferencing it.
 * `declined` is then REQUIRED: a context with neither is a null
 * dereference, the same way the witnesses elsewhere are not
 * optional.
 * The plant and the word copy above it are self-contained, so a
 * caller that has their addresses but not the publish-request
 * closure can run two thirds of this routine and be visibly
 * short on the rest instead of skipping it quietly. */
struct sis_13068_decline {
    unsigned int n;
};

/* FOUR PORT STRUCTS AND NOTHING ELSE. The six cells this carried - the
 * level word, the slot base and count, the drive base, and the two
 * flags at $40075E and $40075C - are all map cells now, and `mem` went
 * with them. $40075C turned out to be ALREADY NAMED as sis_reccount,
 * which is what the generator's overlap check is for: it refused a
 * second name for the cell rather than letting the port carry two. */
struct sis_12fd0 {
    struct sis_plantrec plant;
    struct sis_wordcopy copy;
    const struct sis_13068 *drive;
    struct sis_13068_decline *declined;
};

void sis_12fd0(const struct sis_12fd0 *t);

/* $150D0 context: the $264AA sight tables, and nothing else now. The
 * three publish cells went with dchain_pkpack's - they were the display
 * pair and the height word, which five other ports already reach
 * absolutely. */
struct sis_150d0 {
    /* A POINTER AND NOT A VALUE, which is what let BOARD_SIGHT stop
     * being a macro. Three contexts wired the same twenty addresses
     * and the macro wrote them into each one, so the board image
     * carried three copies of a table that is identical in all of
     * them. sis_board_sight is the one object now; slots.h already
     * took this field by pointer in two other contexts. */
    const struct sis_sight *sight;
};

/* $150D0: publish the slot point, pack the kind-2
 * scroll long, and run the sight scan. */
void sis_150d0(uint32_t slot, const struct sis_150d0 *t);

/* Foe placer (FUN_00014C46): walk the level pointer
 * table at the level index; for each entry straddling the
 * class pair with no live holder, plant the free foe slot
 * (position, publish, ground with rebuild, pack, spawn),
 * then sweep-clear stale foe records through a direct
 * bank-4 unqueue. The sequence cell holds the $20C18
 * record pointer the sight walk dereferences, so it rides
 * in the struct like the other absolute addresses. Every
 * address below is absolute. */
struct sis_foeplace {
    /* No `mem`: the last reader of it was sis_1bb08, which takes a
     * record now. */
    uint32_t lvl_tab;
    uint32_t lvl_idx;
    uint32_t free_tab;
    uint32_t foe_base;
    uint32_t seq_addr;
    /* No `pub`: sis_1bb08 takes a record and nothing else. */
    const struct sis_respawn *rsp;
    const struct sis_150d0 *pack;
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
    uint32_t unq;
    uint32_t unt1;
};

/* THE CLASS PAIR IS AN ARGUMENT, NOT WIRING, for the same reason
 * sis_steelieplace takes it that way: $14C4A reads it off the stack as
 * `move.b $1B(A7),D2` and `move.b $1F(A7),D3`. c1 takes the range
 * test against the entry's span bytes and c2 the equality test. */
void sis_foeplace(int c1, int c2, const struct sis_foeplace *t);

/* $19E42 context: the $264AA sight tables, and nothing else now - the
 * three publish cells went with dchain_pkpack's. */
struct sis_19e42 {
    /* A POINTER AND NOT A VALUE, which is what let BOARD_SIGHT stop
     * being a macro. Three contexts wired the same twenty addresses
     * and the macro wrote them into each one, so the board image
     * carried three copies of a table that is identical in all of
     * them. sis_board_sight is the one object now; slots.h already
     * took this field by pointer in two other contexts. */
    const struct sis_sight *sight;
};

/* $19E42: publish the slot point, pack the kind-3
 * scroll long, and run the sight scan for the matching
 * class pair, else zero the three kind-3 triplets. */
void sis_19e42(struct sis_f0f_rec *rec, const struct sis_19e42 *t);

/* $19A40 context: the sight tables for the $19E42 call,
 * the spawn tables for the $18E6C call, the sound seam,
 * and the pair, box and sound tables. No `rec`: the ten
 * stride-$38 records are reached absolutely now. */
struct sis_19a40 {
    struct sis_19e42 e42;
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
    uint32_t dis;
    uint32_t latch;
    uint32_t pairs;
    uint32_t box;
    uint32_t snd;
};

/* $19A40: spawner-sight worker. Run the pair table twice
 * against the live records, planting a fresh record
 * with a sight scan, a spawn insert, and a class sound
 * for the first unclaimed pair. */
void sis_19a40(const struct sis_19a40 *t);

/* $19BAA context: the entry flag word, the 19a40 gate
 * byte and low-bits long, the 19a40 planter, the 1bb08
 * publish block, the ground query tables, the 19e42 sight
 * tables, the unqueue tables, and the rand state cell.
 * No `rec`: the ten stride-$38 records are reached
 * absolutely, as records.h's SIS_F0F_ADDR note says. */
struct sis_19baa {
    uint32_t lvl;
    uint32_t gate762;
    uint32_t lo10;
    struct sis_19a40 a40;
    /* No `pub`: sis_1bb08 takes a record and nothing else. */
    /* A POINTER, so the 528-byte table is one object. Three contexts
     * in board.c reached through this member for the address and
     * rom3.c carried a second copy of it; they name sis_board_respawn
     * now, which is what this member holds. The other three structs
     * that embed a sis_respawn by value have no board instance at
     * all, so they are left alone. */
    const struct sis_respawn *ground;
    struct sis_19e42 e42;
    uint32_t unq;
    uint32_t unt1;
    uint32_t randcell;
};

/* $19BAA: per-frame record worker. When the flag word is
 * 4, optionally run the planter, then walk the ten
 * records: tick the countdown, advance the link past -1
 * entries with reset and rand re-arm, run the publish,
 * ground, and sight calls on mode-0 records, and ring
 * the class sound on the height gate. The sound call
 * writes the sound hardware, not work RAM, so the port
 * omits it. */
void sis_19baa(const struct sis_19baa *t);

/* $199D6's CONTEXT IS GONE: its three cells were {B_G690, B_G692,
 * B_H97E}, the display pair and the height word, which sis_1778e and
 * sis_textpos already reach absolutely. Three routines publish that
 * pair and none of them is handed it. */

/* Record walk (FUN_0001912C): gated entirely on the LEVEL word at
 * $400394 holding 4, so it runs on LEVEL 5 AND NOWHERE ELSE and
 * attract never reaches it at all. First the player slots are scanned
 * on a $E2 stride against the count word, looking for one live at +0x18
 * that holds $3F6E in the word at +0x14 and 1 at +0x1B; finding one
 * sets a single flag. That flag is then written into EVERY live
 * record's +0x1A, except a record already in mode 2, which keeps it.
 *
 * Each of the nine stride-$28 type 7/8/9 records then ticks its counter
 * at +0x24 against a limit the mode just written picks: 1 for mode 1, 3
 * otherwise. On reaching it the counter clears and the record splits
 * three ways on its KIND and the mode - records.h has +0x25 as the type
 * number, so the split is types 8-and-9 against type 7 - each either
 * advancing the +0x1C sequence pointer by 4 or folding the velocity
 * into the position, and all three end in sis_199d6 whether or not the
 * limit was reached.
 *
 * NO CONTEXT AT ALL. The level word, the player array and its count,
 * and the record base are all map constants reached absolutely. */
/* `struct sis_1912c` HELD ONE FIELD AND IS GONE. It carried a
 * `const struct sis_foe *` for sis_facing, and sis_facing takes no
 * context now - every one of struct sis_foe's eight fields turned out
 * to belong to a callee: the two step tables and the solid map are
 * $19976's and $19460's immediates, the record array is $193D8's, the
 * slot base and count were already named cells, and the RNG seed is
 * the rand routine's own absolute at $13AA2. So this routine takes
 * nothing, which is what $1912C takes.
 *
 * STRUCT SIS_FOE ITSELF IS NOW GONE TOO - this was its second-to-last
 * reader, `struct sis_18ffa` below held a dead copy, and `board_foe`
 * staged eight addresses for neither of them. */
void sis_1912c(void);

/* $199D6: publish the record point words to the shared
 * cells, then pack the scroll long into the record's own
 * `order`: the high word is the point difference plus $88,
 * the low word is the ground word plus h97e plus $54 minus
 * the averaged point. Takes the record and nothing else. */
void sis_199d6(struct sis_t789_rec *rec);

/* $17346 context: the seven stride-$42 acid records,
 * the level table and level word, the RNG state word,
 * the four fixed spawn tables, the $1BB08 publish
 * triple, the $1CC62 ground context, the $1D1EC mover
 * context (slot set per record), the $1778E pack cells,
 * the $18E6C spawn tables, and the $18F46 queue plus
 * order table. The +$19 id byte is staged input: the
 * ROM reads its stale value into the spawn slot. */
struct sis_17346 {
    uint32_t rec;
    uint32_t lvl_tab;
    uint32_t lvl_idx;
    uint32_t randcell;
    uint32_t t62;
    uint32_t t66;
    uint32_t t6a;
    uint32_t t82;
    /* POINTERS, NOT MEMBERS, which is how sis_steelieplace and
     * sis_foeplace already hold the same four and this one did not.
     * The respawn struct alone is 528 bytes and sis_board_respawn
     * is the one wired instance both images link; embedding it by
     * value means restating 49 fields in a second file, which
     * memmap.py's header calls the disease. struct sis_19baa
     * already holds it this way. `move` USED TO STAY A MEMBER because
     * the caller copied it and assigned slot - and it is gone now that
     * sis_acidmove takes a record and nothing else, so there is nothing
     * to copy and nothing to assign. */
    /* No `pub`: sis_1bb08 takes a record and nothing else. */
    const struct sis_respawn *ground;
    /* No `pack`: sis_1778e reaches its three cells absolutely now. */
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
    uint32_t unq;
    uint32_t unt1;
};

/* $17346: acid transition spawner. For each level-table
 * entry whose window straddles the class pair with no
 * live holder, plant through the random arm (one or six
 * free-slot copies from the fixed tables) or the fixed
 * arm (one copy of the entry pointer), publishing each
 * through the ground, mover, packer, and spawn calls;
 * then sweep the seven records clearing stale holders.
 * Ports FUN_00017346; lands in .text.setup with the
 * other setup leaves. */
void sis_17346(int c1, int c2,
               const struct sis_17346 *t);

/* $18FFA context: the nine stride-$28 seed records, the
 * RNG state word, and the $18E6C spawn tables. The +$19
 * id byte is staged input: the ROM reads its stale value
 * into the spawn slot. */
struct sis_18ffa {
    uint32_t rec;
    uint32_t randcell;
    /* No `foe`: this held a `struct sis_foe` for the collide and
     * facing calls, and its own note said "the foe base and count ride
     * along unused; mode 0 never runs the chase arm". That was the
     * whole field, not half of it - sis_18ffa's body reads `rec`,
     * `randcell` and `spawn` and never once reads this one, so the
     * member was dead from both ends and struct sis_foe is now gone
     * entirely. See slots.h for where its eight fields went. */
    /* No `pub`: sis_199d6 reaches the display pair and the height word
     * absolutely, so there is nothing to point it at. */
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
};

/* $18FFA: level-4 record seeder. With any seed record
 * live, return at once; else seed all nine with kinds
 * 7/8/9 by thirds, random positions validated by the
 * collide call, zeroed motion, mode 0, then the facing,
 * publish, and spawn calls per record. Ports
 * FUN_00018ffa; lands in .text.setup with the other
 * setup leaves. */
void sis_18ffa(const struct sis_18ffa *t);

/* $144E4 context: the marble placer, the foe placer,
 * the acid spawner, the drive transplanter, the level-4
 * seeder, and the record clearer, plus the $26B66 queue
 * cursor and cap, the $400474 holder cell, the level
 * word cell, and the $400762 flag cell. The two shorts
 * ride alongside as plain params, like sis_18cd2. */
struct sis_144e4 {
    struct sis_steelieplace steelie;
    struct sis_foeplace foe;
    struct sis_17346 acid;
    struct sis_18ffa seed;
    struct sis_recclr clear;
    uint32_t qpush_qc;
    uint32_t qpush_cap;
    uint32_t ptr474;
    uint32_t lvl;
    uint32_t flag762;
    /* THE TRANSITION PLANTER'S TABLES, carried as its three siblings
     * above carry theirs. $12DFA used to read them from $1DEC0 and
     * $1DED8, and the six longs at $1DEC0 are an array of pointers, so
     * the substituted build casts them in place and a full cartridge
     * wires the generated ones. */
    const struct sis_script_entry *const *levels;
    const uint16_t *const (*subs)[SIS_SCRIPT_SUBTAB_LEN];
};

/* $144E4: transition dispatcher. Derive the class pair
 * from the two shorts and the $400474 word; when they
 * differ, run the marble, foe, acid, and drive arms,
 * then the level-gated arms (push on 3; seed, clear, and
 * flag on 4). Ports FUN_000144E4; lands in .text.setup
 * with the other setup leaves. */
void sis_144e4(int p1, int p2,
               const struct sis_144e4 *t);

#endif
