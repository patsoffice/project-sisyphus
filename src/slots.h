/* Sisyphus slot index stamper.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Writes the slot index byte and zeroes the status byte across the
 * six object tables. Banks carry base, count, stride, and whether
 * the table has the marble records' extra long and flag fields.
 */
#ifndef SISYPHUS_SLOTS_H
#define SISYPHUS_SLOTS_H

#include <stddef.h>
#include <stdint.h>

#include "bios.h"
#include "olist.h"
#include "phys.h"

/* THE RECORD TAGS, forward-declared here rather than included: pulling
 * records.h in drags membus.h with it and test_vblank.c defines its own
 * rd_w and wr_w. A pointer parameter needs only the tag, and the
 * prototypes below that take one are spread through the file, so the
 * declarations belong at the top rather than beside the first user. */
struct sis_rec_head;
struct sis_player_rec;
struct sis_drive_rec;
struct sis_spawn_entry;
/* The six-byte spawn list entry, declared in scriptdata.h. Forward
 * here for the same reason as the records above: including that header
 * pulls records.h and membus.h in behind it, and test_vblank.c defines
 * its own rd_w and wr_w. That is not a stale note - putting the include
 * back breaks that file today. */
struct sis_script_entry;
struct sis_marble_rec;
struct sis_acid_rec;
struct sis_t789_rec;
struct sis_actor_rec;

/* Marble dispatch context structs owned elsewhere: the
 * stepper tables and the per-frame shell. Declared here
 * so the $158CC context can thread them by pointer
 * without pulling their headers into the graph that
 * already includes this one; the gate state comes from
 * phys.h. */
struct sis_respawn;
struct sis_121b8;
struct sis_row_rec;
struct sis_1bb08;
struct sis_150d0;
struct sis_spawn;
struct sis_18972;
struct sis_accessreq;

/* Mover work context: work-RAM slot base and count, the live
 * count seed, the waypoint table, the rescale table, the
 * accum flag byte, and the player-slot gate. All addresses
 * are absolute (FUN_00015e24, FUN_00015db6, FUN_000182ba). */
struct sis_mover {
    /* No `mem`: every address below is absolute. */
    uint32_t wbase;
    uint16_t nslots;
    uint8_t cslots;
    /* No `eff6`: $1EFF6 is sis_extab_t1 and sis_chase reads
     * it there, as $15C56's `movea.l #0x1eff6,A0` does. */
    /* The rescale curve, the request cell and the slot-identity flag
     * were fields here, for sis_dampen. They are map constants and a
     * derivation inside that routine now, which is what collapsed its
     * shim; board_rsp.c carried the only wiring and spelled two of
     * them as literals. */
};

/* Player-slot chase: scan work RAM for a live same-class
 * slot, pick the nearest by the weighted gap, update +0x7A,
 * and fold the mode through 0x21/0x22/0x20 with the s5 slot
 * write and mode dispatch on a changed mode
 * (FUN_00015e24). */
void sis_chase(uint8_t *slot, int flag, const struct sis_mover *t);

/* Match dispatcher: on a position match clear a 0x23 mode to
 * 0x20, then run the nearest search or the chase
 * (FUN_00015db6). */
void sis_match(uint8_t *slot, const struct sis_mover *t);

/* Velocity mover: match, fall clamp or record/offset
 * steering, then dampen (FUN_000182ba). The +0x24 mode
 * branch is unreachable through match and stays for
 * fidelity. */
void sis_mover(uint8_t *slot, const struct sis_mover *t);

/* Marble dispatch context: the marble table base, the
 * mover tables, and the stepper, shell, and gate tables.
 * Respawn, shell, and gate ride by pointer because the
 * header graph will not carry their structs by value
 * here; tests own those structs the way the setup port
 * owns its sight state. The live table base is $4009A4;
 * tests stage their own base in marb. */
/* A null `shell` DECLINES the $121B8 call and counts it, rather
 * than dereferencing it. That context is the largest in the
 * port - it carries a whole sis_t6g, its own sis_respawn, and
 * fifteen more sub-structs - so a board may well have every
 * other field of this one and not that. `declined` is then
 * REQUIRED, the same way the other witnesses are.
 *
 * The gate only matters for a LIVE record: $158F6 returns on a
 * +0x18 of 0 before reading any of these, so a table of dead
 * records reaches neither the shell nor the respawn path. */
struct sis_121b8_decline {
    uint32_t slot;
    unsigned int n;
};

/* No `marb`: the two records are at sis_marbrec, a map cell, and the
 * walk reaches them. The note that stood here explained why the base
 * rode in the context rather than in front of the slot - $158F8 is
 * `movea.l $8(A7),A2` with no second argument, so a `mem` parameter
 * first would read as $0 against the record in an A/B row. That still
 * holds for `mem`, which is why it is the one address left. */
struct sis_158cc {
    /* No `mem`: every address below is absolute. */
    struct sis_mover mv;
    const struct sis_respawn *rsp;
    const struct sis_121b8 *shell;
    /* `sst` was here: sis_gate forwarded it to sis_sight and touched
     * nothing, and sis_sight never read half of it. Both cells are
     * RAM on the board; see src/phys.h. */
    const struct sis_sight *sight;
    struct sis_121b8_decline *declined;
};

/* Slot dispatcher: status-0 slots skip, a positive +0x6C
 * counts down into a retarget on mode 0x21/0x22, mode
 * 0x24 counts +0x56 down into a retarget, status-2 slots
 * run the stepper, the scroll, and the gate and return,
 * and every other live slot runs syncpos, the mover, and
 * the $121B8 shell (FUN_000158f6). The flag reaches the
 * scroll as the caller's leftover stack word: the ROM
 * pushes only the slot, so $1B9CC reads the residue,
 * which is the pushed slot low byte on the marble path
 * (0xA4/0x20 for the two slots), always nonzero. */
void sis_158f6(struct sis_marble_rec *rec, int flag,
               const struct sis_158cc *t);

/* Marble table walk: run the dispatcher over the two
 * stride-0x7C entries at marb (FUN_000158cc). */
void sis_158cc(int flag, const struct sis_158cc *t);

struct sis_slot_bank {
    uint8_t *base;
    unsigned int count;
    unsigned int stride;
    int marble;
};

void sis_stamp_slots(const struct sis_slot_bank *banks, size_t n);

/* Player-slot reset (FUN_00010456): over the two stride-0xE2
 * slots at slot_base, clear the +0xBC long and +0xD2 word,
 * stamp the index byte, and take status 3 / mode 6 when the
 * index runs under the signed count word or clear status
 * otherwise, then flag the per-index table byte and write
 * the tail cells (a4 to 0xFF, ba/e0 to 0, the w10 long to
 * 0, e8 to 1, the opt & 0x30 bits into mode, c54/c56/c58
 * to 0). Every address is absolute. */
struct sis_slotreset {
    /* No `mem`: every address below is absolute. */
    uint32_t slot_base;
    uint32_t count_addr;
    uint32_t tab_base;
    uint32_t w10_addr;
    uint32_t mode_addr;
    uint32_t opt_addr;
    uint32_t a4_addr;
    uint32_t ba_addr;
    uint32_t e0_addr;
    uint32_t e8_addr;
    uint32_t c54_addr;
    uint32_t c56_addr;
    uint32_t c58_addr;
};

/* NO ARGUMENTS, WHICH ARE THE ROM'S OWN. All thirteen cells the
 * context carried are instruction literals inside $10456, and
 * eight of them had to be named in the map before this could
 * collapse; the definition records which instruction sized each.
 * The shim is a single jmp as a result. */
void sis_slotreset(void);

/* Word-table copy (FUN_00011AC2): copy count words from src
 * to dst, ascending (MOVE.W post-increment pair with DBF).
 * Every address is absolute. */
struct sis_wordcopy {
    /* No `mem`: every address below is absolute. */
    uint32_t dst_addr;
    uint32_t src_addr;
    unsigned int count;
};

void sis_wordcopy(const struct sis_wordcopy *t);

/* Display cursor seeder (FUN_00026E14): arm the $400402,
 * $4003F6, $4003FE, and $4003FA cursors at the play base
 * plus the $4003AE bit-3 page offset, then replay up to 60
 * display words from the other page with pen packing
 * (param * $20 low bits, $C000 bits kept), stopping when
 * the index matches the $A02180 word. Cursors advance past
 * every entry written. Every address is absolute. */
struct sis_curseed {
    /* No `mem`: every address below is absolute. */
    uint32_t b0_addr;
    uint32_t ae_addr;
    uint32_t c402_addr;
    uint32_t cf6_addr;
    uint32_t cfe_addr;
    uint32_t cfa_addr;
    uint32_t play_addr;
    int32_t param;
};

void sis_curseed(const struct sis_curseed *t);

/* First-free record scan (FUN_00012D6E): return the first of
 * 25 table longs whose +0x18 byte is clear, or -1 when none
 * is. Every address is absolute. */
int32_t sis_freescan(uint32_t tab_addr);

/* Marble free-slot scan (FUN_0001599A): return the last of
 * 2 table longs whose +0x18 byte is clear, or -1 when none
 * is. The ROM table holds the two stride-$7C marble slots,
 * and a later clear entry overwrites an earlier one. All
 * addresses are absolute. */
struct sis_marbfree {
    /* No `mem`: the table and the records it names are absolute. */
    uint32_t tab_addr;
};

int32_t sis_marbfree(const struct sis_marbfree *t);

/* Marble holder check (FUN_000159D8): scan the 2
 * stride-$7C records at base, reporting 1 when a live
 * (+0x18 nonzero) record holds the caller +0x2 long at
 * +0x72, else 0. The ROM walks the pair with a BNE
 * counter, returning early on a hit. All addresses are
 * absolute addresses. */
struct sis_marbmatch {
    /* No `mem`: both addresses below are absolute. */
    uint32_t rec_addr;
    uint32_t base_addr;
};

int32_t sis_marbmatch(const struct sis_marbmatch *t);

/* Foe free-slot scan (FUN_00014BCE): return the last of
 * 4 table longs whose +0x18 byte is clear, or -1 when none
 * is. The ROM table holds the four stride-$60 foe slots at
 * $401302, and a later clear entry overwrites an earlier
 * one. Every address is absolute. */
struct sis_foefree {
    /* No `mem`: the table and the records it names are absolute. */
    uint32_t tab_addr;
};

int32_t sis_foefree(const struct sis_foefree *t);

/* Foe holder check (FUN_00014C0C): scan the 4 stride-$60
 * records at base, reporting 1 when a live (+0x18 nonzero)
 * record holds the caller +0x2 long at +0x4E, else 0. The
 * ROM walks the records with a BNE counter, returning
 * early on a hit. Every address is absolute. */
struct sis_foeheld {
    /* No `mem`: both addresses below are absolute. */
    uint32_t rec_addr;
    uint32_t base_addr;
};

int32_t sis_foeheld(const struct sis_foeheld *t);

/* Acid holder check (FUN_0001730C): scan the 7
 * stride-$42 acid records at base, reporting 1 when a
 * live (+0x18 nonzero) record holds the caller +0x2 long
 * at +0x30, else 0. The ROM walks the records with a BNE
 * counter, returning early on a hit. All addresses are
 * absolute addresses. */
struct sis_acidheld {
    /* No `mem`: both addresses below are absolute. */
    uint32_t rec_addr;
    uint32_t base_addr;
};

int32_t sis_acidheld(const struct sis_acidheld *t);

/* Acid mover (FUN_0001D1EC): advance the slot target
 * record when the slot tile matches its head bytes, then
 * run the acid stepper. Every address is absolute. */
/* `struct sis_acidmove` HELD FOUR FIELDS AND IS GONE, every one of them
 * a callee's own: `mem` was ours, `slot` is the argument $1D1EE reads
 * from $8(A7), and `base` and `cnt_addr` are SIS_SLOTS_ADDR and
 * SIS_NSLOTS_ADDR, which the Ghidra decompile of $1D242 shows as
 * `&DAT_00400018` and `_DAT_00400396` - absolutes inside the routine.
 * The same pair struct sis_foe was carrying for sis_seek. */
void sis_acidmove(struct sis_acid_rec *rec);

/* Acid free-slot scan (FUN_000172C2): return the last of
 * the 7 stride-$42 acid records at base whose +0x18 byte
 * is clear, or -1 when none is. The ROM walks the records
 * directly with a byte BNE counter. All addresses are mem
 * offsets. */
struct sis_acidfree {
    /* No `mem`: the record base is absolute. */
    uint32_t base_addr;
};

int32_t sis_acidfree(const struct sis_acidfree *t);

/* Acid stepper (FUN_0001D242): step the slot velocity
 * toward its target record, stamp the direction frame,
 * link the follow cell, and flag a player-slot index
 * match. The axis priority flips on a nonzero x velocity.
 * Every address is absolute. */
/* Gone with struct sis_acidmove, and for the same reasons - these were
 * the four fields sis_acidmove copied across to stage this call. */
void sis_acidstep(struct sis_acid_rec *rec);

/* Scroll packer (FUN_0001778E): publish the slot X/Y words to the
 * shared cells, then pack the same scroll long the $150D0 packer emits
 * into the slot, without the sight walk.
 *
 * NO CONTEXT AND NO BASE. Its three cells are the display pair and the
 * height word, and every shipped closure passed the SAME three -
 * board.c's {B_G690, B_G692, B_H97E} and rom3.c's rom3_acidpack being
 * one set of addresses in two spellings. It takes the record PREFIX,
 * because both kinds it runs on carry +$28 past the head. */
void sis_1778e(const struct sis_rec_head *slot);

/* Acid record tick (FUN_0001725A): shaped like sis_foetick and
 * not identical to it. A dead record at +0x18 returns at once.
 * Otherwise the counter at +0x24 bumps and is compared against
 * the limit at +0x25, and on reaching it three things happen in
 * order: the counter clears, a limit ABOVE 2 is clamped to 1,
 * and the sequence pointer at +0x3A advances by one long.
 * Landing on the $FFFFFFFF terminator reloads +0x3A from +0x3E,
 * folds the velocity into the position, and runs the acid
 * mover. The packer runs for every live record either way.
 *
 * The clamp rewrites the very limit the compare just used, so a
 * record that starts at 3 or more ticks slowly once and every
 * frame after; a limit of exactly 2 is kept.
 *
 * `move` carries the mover's context with its slot field unset:
 * the ROM passes the record itself, so this fills it per call,
 * the way sis_17346 does for the same callee. */
/* ONE MEMBER LEFT, and it is a TEMPLATE rather than an address: $1725A
 * hands the mover the record it was itself given, so `.slot` is filled
 * per call and the struct cannot become a constant.
 *
 * `mem` AND `pack` ARE BOTH GONE. sis_1778e reaches its three cells
 * absolutely now - every closure had been passing the same three - and
 * with that call no longer taking a base, nothing in sis_1725a read
 * `mem` at all. A field no code reads is a field a reader has to
 * disprove.
 *
 * AND THAT CHANGE HAPPENED. The note here used to read "`move` keeps a
 * base and two cells of its own, so the shim must push this pointer
 * and that wrapper is 77 cycles on a routine the ROM does in 69.
 * Collapsing it needs sis_acidmove's own context to go, which is its
 * own change." sis_acidmove takes a record and nothing else now, so
 * `struct sis_1725a` held its last field and is gone: the shim pushes
 * nothing and there is no wrapper left to pay for. */

/* THE ACID RECORD, which records.h now names in full: this routine's
 * four previously-unnamed cells are the counter/limit pair the ACTOR
 * record shares at +$24 and +$25, and the animation cursor and head at
 * +$3A and +$3E that docs/record-format.md's divergence table had
 * placed for type $0E without anything naming them. */
void sis_1725a(struct sis_acid_rec *rec);

/* Acid table walk (FUN_00017230): tick each of the seven
 * stride-$42 acid records from the array, in order. The acid
 * twin of sis_foeall - the count, the stride and the base are
 * all the ROM's, and with sis_1725a's context gone there is
 * nothing left for this one to own either. */
void sis_acidall(void);

/* Wave driver (FUN_0001844A): nothing happens unless the word
 * at `gate` holds 3 AND the byte at `arm` is set. Then the 36
 * stride-$10 records at `recs` are walked, each in one of two
 * states told apart by the SIGN of its word at +2.
 *
 * A non-negative +2 is a countdown: decrement, and on reaching
 * zero or less point +8 at `seq0`, set +2 to -1, insert a spawn
 * record, and remember this record as the lowest of its group
 * (0-11, 12-23, 24-35). A +2 of exactly -1 instead advances +8
 * by one long, and if that lands on $FFFFFFFF it unqueues and
 * reloads +2 from a table the id byte at +0 picks: `idtab`
 * indexed by the id when it is under $18, else the table the
 * POINTER at `ptr764` names, indexed by the id LESS $18.
 *
 * sis_18972 runs TWICE on a record that fires, once inside the
 * countdown branch and again from the loop's own -1 test, which
 * the firing itself just made true. That is the ROM's shape and
 * not a transcription slip.
 *
 * Each group that recorded a lowest record then picks a sound:
 * sis_rand of 2, biased by the group, indexing `snd_hi` when
 * the record's +0x0E word is under -$17 or over $E0 and
 * `snd_lo` otherwise. */
/* NO `mem`. It was a forwarding handle for sis_unqueue alone, and
 * sis_unqueue reads absolutely too - so there was nothing left to
 * forward. The gate, the arm byte and the record base went absolute
 * with the record typing.
 *
 * `play` IS THE SOUND CALL, and it exists because the ROM MAKES ONE:
 * $18452 loads $158AC into A3 and the wave driver jsr's it, and on a
 * real machine that routine ends in BIOS slot $23C, which is what
 * reaches the 6502 board and what writes the sound cells at $4003A8 and
 * up. sis_sound cannot do that - src/slots.c compiles for hosts, which
 * have no BIOS - so it stages the latch and answers whether the id was
 * suppressed, and rom3_158ac turns that answer into a real sound.
 *
 * A port that calls sis_sound DIRECTLY therefore stages the latch and
 * stops, so a substituted wave driver would be SILENT on level 4 where
 * the ROM plays. That is the reason for this field, and it is the only
 * one: it was added believing it explained 16 bytes a planted $1844A
 * disagreed on, and it explained none of them - those were the vblank
 * handler's, see oracle_effects.rhai. The delivery contract in
 * sis_sound's own note is what justifies it.
 *
 * Left NULL - by the board model and every host fixture - the behaviour
 * is exactly what it was. A varying callee by pointer is how `sight`
 * and `foe` already ride. */
struct sis_1844a {
    /* No `mem`: every address below is absolute. */
    int32_t (*play)(int32_t id);
    uint32_t idtab;    /* $242F6, for ids under $18 */
    uint32_t ptr764;   /* $400764, names the table for the rest */
    uint32_t seq0;     /* $21342 */
    uint32_t snd_lo;   /* $1EFB6 */
    uint32_t snd_hi;   /* $1EFD6 */
    uint32_t sdis;
    uint32_t slatch;
    uint32_t q;        /* the unqueue queue */
    uint32_t t1;       /* and its table */
    uint16_t *rng;
    /* Rides by pointer, the way sis_158cc carries its own leaves:
     * sis_spawn is declared further down this header and cannot be held
     * here by value without reordering the include graph. `pack` sat
     * beside it for the same reason and is gone - struct sis_18972 does
     * not exist any more. */
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
};

void sis_1844a(const struct sis_1844a *t);

/* Round banner (FUN_00028232): the setup word picks an
 * attribute base, 2 taking $2000, which both SUPPRESSES every
 * $1800 blit and moves the others from $3400 down to $1400.
 *
 * `idx` indexes two ROM pointer tables at (word + 1) * 4, the
 * scale being a WORD shift, and a word of -1 ends the routine
 * after the first pair rather than drawing the fraction.
 *
 * The fraction is a LOOKUP, not arithmetic: `frac` divided by
 * 12 is blitted as a number and its REMAINDER selects one of
 * five literal strings - 1/4, 1/3, 1/2, 2/3, 3/4 - or three
 * spaces for anything else. The string is written through the
 * POINTER the descriptor holds at +2, after a leading space,
 * which is the convention every text descriptor here uses. */
/* ONE FIELD, and it is not an address: all eight cells this held were
 * ROM immediates in $28232 itself, so src/slots.c names them and the
 * routine reaches them. The blit witness is ours. */
struct sis_28232 {
    struct bios_blit *stage;
};

void sis_28232(const struct sis_28232 *t);

/* $25B40 WAS PORTED TWICE and sis_25b40 was the dead copy: it had
 * no caller but its own host test, while sis_windrose in src/phys.c
 * is the one respawn.c and this file actually call. The duplicate is
 * gone and rom3_25b40 shims to sis_windrose; see src/phys.h. */

/* Record planter (FUN_00012D46): take the first free record
 * from the table, or do nothing when none is clear; plant it
 * through sub 0 with the caller pointer. The D0 residue is
 * dead at the only caller, so like sis_recctl this is void.
 * Every address is absolute. */
struct sis_plantrec {
    /* No `mem`: every address below is absolute. */
    /* THE SCRIPT IS A POINTER, as sis_recctl takes one. Each wiring
     * still supplies Atari's own copy through SIS_AT: in the substituted
     * build the ROM's tables hold $1D854 and sis_ptrmatch compares
     * script_src against them, so planting our copy's address instead
     * would make the matcher miss and plant twice. The generated
     * sis_script_plant is what a full cartridge wants; switching to it
     * is its own change.
     *
     * THIS WAS BRIEFLY A uint32_t AGAIN, to satisfy clang-tidy. That was
     * backwards: the tidy leg was linting board.c and rom3.c with host
     * flags, where SIS_AT expands to `sis_host_image + a` and cannot sit
     * in a static initializer, and NEITHER FILE IS EVER COMPILED FOR A
     * HOST. The Makefile lints the board-only sources natively now. */
    const uint16_t *script;
    uint32_t ftab_addr;
    /* req, cnt, q and t1 were fields here, copied into a struct for
     * sis_recctl at every call. That routine reads all four out of the
     * map now, which is what collapsed its shim. */
};

void sis_plantrec(const struct sis_plantrec *t);

/* Palette clear (FUN_000121A6): zero the colour RAM, ascending
 * (CLR.L post-increment with DBF).
 *
 * NO ARGUMENTS, matching the ROM, which has the base and the count as
 * instruction literals. The struct this used to take carried an image,
 * a base and a length, and every one of them is now a fact the map
 * states once - sis_palette, with its own LEN giving the count. */
void sis_palclear(void);

/* Table tail (FUN_00026B10): copy 32 words from the palette
 * table to the palette, ascending (MOVE.W post-increment pair
 * with a byte-counter BNE).
 *
 * NO ARGUMENTS, WHICH ARE THE ROM'S OWN. The trip count is
 * fixed in the ROM and so are both addresses - $B00000 and
 * $1FBD0 are instruction literals at $26B10 and $26B16, which
 * the map names SIS_PALETTE_ADDR and SIS_PALTAB_ADDR. The shim
 * is a single jmp as a result, and the two callers that used to
 * embed a `tail` sub-struct for it carry nothing. */
void sis_tabtail(void);

/* Level-table copy (FUN_00026B2A): copy $C3 words from the
 * level slice through the pointer table, ascending, then
 * run the fixed table tail. The slice is the base plus
 * level * $186; both addresses are absolute. */
/* ONE ARGUMENT, WHICH IS THE ROM'S OWN. Both tables are
 * instruction literals inside $26B2A, which the map names
 * SIS_LVLSLICE_ADDR and SIS_LVLTAB_ADDR, so the level is all a
 * caller ever chose - and threading it through a context FIELD
 * is what kept that context non-const and in .bss while its two
 * siblings sat in ROM. The shim is a single jmp, and there is no
 * context left to place. */
void sis_lvltable(int32_t level);

/* Fixed-table copy (FUN_0001A41E): copy $C0 words from
 * the fixed base through the pointer table, ascending,
 * then run the fixed table tail. Both addresses are mem
 * offsets. */
struct sis_tablecopy {
    /* No `mem`: every address below is absolute. */
    uint32_t tab_addr;
    uint32_t base_addr;
    /* No `tail`: sis_tabtail reads its two addresses from the map. */
};

void sis_tablecopy(const struct sis_tablecopy *t);

/* Record clearer (FUN_000190EE): over the 9 stride-$28
 * records at base, clear +0x18 and unqueue the (+0x25,
 * +0x19) entry through the queue and entry tables. All
 * addresses are absolute. */
struct sis_recclr {
    /* No `mem`: every address below is absolute. */
    uint32_t base_addr;
    /* `q_addr` and `t1_addr` STOOD HERE and are gone with sis_unqueue's
     * arguments: $18F52 and $18F70 load $4003BC and $1F0E2 as
     * immediates, so nothing needed to carry them. */
};

void sis_recclr(const struct sis_recclr *t);

/* Pointer matcher (FUN_00012DAE): scan the 25 stride-$56
 * drive records for a live record holding the caller
 * pointer, or a null caller pointer with +0x1F holding
 * $0C. Reports 1 on a hit, 0 on a miss.
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN. The context held a
 * base, the record and the table where $12DAE is handed only
 * the record: its table is the instruction literal $400A9C,
 * which the map names SIS_DRIVEREC_ADDR, and the base was the
 * zero one. The shim is a single jmp as a result. */
/* THE SCRIPT ITSELF, not the entry that holds one. What the routine
 * SCANS is the drive array, which is a different kind again. Null is a
 * value: it asks whether a record already holds the random arm. */
int32_t sis_ptrmatch(const uint16_t *script);

/* Space-scan terminator (FUN_00028F28): scan up to n
 * bytes for the first space and replace it with NUL,
 * leaving the string alone when none fits. The counter
 * is a byte compared as a signed long; the string
 * address is a mem offset. */
/* TWO ARGUMENTS, WHICH ARE BOTH THE ROM'S OWN: $28F28 reads
 * the string and the count off its frame and carries no
 * instruction literals at all, so the context held nothing but
 * the base. The shim is a single jmp as a result. */
void sis_spcterm(uint32_t str, int32_t n);

/* Descriptor-and-blit pair (FUN_00028F62 and FUN_00028FA0).
 * Both stage the two position bytes of a text descriptor and
 * then hand it to a BIOS blitter, and they differ in nothing
 * else: $28F62 ends at the word blitter $2572, $28FA0 at the
 * glyph blitter $3520. The ROM hardcodes the $40041C descriptor
 * and reaches both blitters through the BIOS jump table; here
 * the descriptor address is a field so a fixture can place it,
 * and the blit is staged rather than performed (see bios.h).
 *
 * The three ROM arguments are longs used as their low words,
 * and $255A narrows the position pair again to bytes. */
struct sis_textblit {
    uint32_t desc;
    struct bios_blit *stage;
};

void sis_28f62(const struct sis_textblit *t, int16_t x,
               int16_t y, int16_t attr);

/* Fixed text blit (FUN_00028FDE): $28F62's shape with both the
 * descriptor and the attribute fixed, the ROM spelling $400434
 * and $3400. Its own two arguments arrive as the LOW WORDS of
 * longs and are sign extended before being handed on, so a high
 * half is ignored and $FFFB means -5. */
void sis_28fde(const struct sis_textblit *t, int16_t x,
               int16_t y);

/* The BIOS service at $010C, which the port does not model, so
 * $28E00's one call to it is WITNESSED rather than performed.
 * `n` counts the calls the way bios_blit's does. */
struct sis_3a08_call {
    uint32_t a;
    uint32_t b;
    uint32_t c;
    unsigned int n;
};

/* Service and blit (FUN_00028E00): hand the BIOS service at
 * $010C the first argument WHOLE, the long at `cell`, and the
 * second sign extended, then call sis_28fde with the third and
 * fourth. The last three arrive as the low words of longs in
 * the ROM, so a high half is dropped before the extension. */
struct sis_28e00 {
    /* No `mem`: every address below is absolute. */
    uint32_t cell;   /* $400436 */
    const struct sis_textblit *tb;
    struct sis_3a08_call *svc;
};

void sis_28e00(const struct sis_28e00 *t, uint32_t a, int16_t b,
               int16_t x, int16_t y);

/* Table interpolation (FUN_0001C61E): a leaf and a pure
 * function. The argument's top six bits pick an entry of `tab`
 * and its low ten interpolate toward the next:
 *
 *     idx  = (v >> 10) - $C
 *     frac = v & $3FF
 *     answer = tab[idx] + ((tab[idx+1] - tab[idx]) * frac >> 10)
 *
 * The shift is LOGICAL and the bias SIGNED, so a negative
 * argument indexes from the top of the range rather than below
 * the bottom. The delta is a WORD subtract, so a pair that
 * straddles the 16-bit wrap gives a wrapped difference. The
 * answer is sign extended to a long. */
int32_t sis_1c61e(uint32_t tab, int16_t v);

/* Effort pick (FUN_000180BE): add the absolute values of each
 * player slot's +0xC6 and +0xC7 bytes and copy the LARGER
 * total's pair out. Larger, not smaller: the branch goes to
 * slot 1 when slot 0's total is LESS, which reads the opposite
 * way round at a glance, and a tie keeps slot 0 because the
 * compare is strict.
 *
 * The destinations are CROSSED: +0xC6 goes to `outa` and +0xC7
 * to `outb`, which on the board are $4006AA and $4006A8, the
 * higher source to the higher address. */
/* NO ARGUMENTS, WHICH ARE THE ROM'S OWN. All four cells are
 * instruction literals inside $180BE - the player pair at
 * $400018 and +$E2, and the $4006AA/$4006A8 destinations - so
 * the context is gone and the shim is a bare jmp. The
 * definition records that nothing on the board ever wired the
 * `eff` pointer this replaced. */
void sis_180be(void);

/* Banked ROM checksum (FUN_0001ACE0): for each of four banks,
 * sum the bytes at window+4 through window+$7B and window+$E4
 * through window+$1FFF into a single byte, petting the watchdog
 * on every one. Answer 1 when the total comes out $FB.
 *
 * THE TWO RANGES AND THEIR GAP ARE THE WHOLE SHAPE. The first
 * four bytes and $7C through $E3 are skipped, and both bounds
 * are exclusive. Summing the plain 8 KB, or including the gap,
 * is wrong by whatever those bytes hold.
 *
 * The sum is a BYTE add, so it wraps every 256 bytes and only
 * the low eight bits reach the comparison.
 *
 * `bankstep` says where bank n's copy of the window sits
 * relative to bank 0. On hardware all four alias one address
 * range and the PAL decides which answers, so the ROM's four
 * passes read the same addresses; in a flat image they are four
 * consecutive blocks. The field spans both, and it has to
 * exist: four passes over identical bytes can only total a
 * multiple of four, and $FB is 3 mod 4, so a model without it
 * could never answer 1 while the board does. */
struct sis_1ace0 {
    /* No `mem`: every address below is absolute. */
    uint32_t window;    /* $080000 */
    uint32_t bankstep;  /* 0 on hardware, $2000 laid out flat */
    /* `watchdog` STOOD HERE. The two writes it fed are watchdog kicks
     * inside the sum loops, so they go through sis_watchdog_pet now
     * and land on SIS_WATCHDOG_ADDR - the board-fixed cell $28A24
     * clears. A fixture counts sis_watchdog_pets instead of watching
     * an address of its own choosing. */
    /* $1ACF4's select, called once per pass with the bank number.
     * NULL where the passes are laid out flat and `bankstep` finds
     * bank n instead - a host fixture chooses its own bytes and has
     * nothing to select. On a board it is the opposite: the four
     * banks answer at one address range, so without this every pass
     * would read the same bytes and the total could only come out a
     * multiple of four.
     *
     * A hook rather than a sub-context, as sis_watchdog_hook is,
     * because the routine that answers it lives in machine.c and
     * naming it here would drag machine.c and its own callees into
     * every host binary that links slots.c, for one call. The board
     * supplies a shim; see src/board.c. */
    void (*select)(int bank);
};

int sis_1ace0(const struct sis_1ace0 *t);

/* $1815A's sound request is staged and PERFORMED now; the witness
 * and the stager both live in bios.h beside the blit's. */

/* Attract waypoint chaser (FUN_0001815A): walk a script of
 * four-byte entries through the pointer at `ptr` - an x tile, a
 * y tile, a speed and a sound - and for each either CHASE the
 * waypoint or, once both axes are inside $20, ARRIVE.
 *
 * THE LOOP IS THE SUBTLE PART: arriving does not return. It
 * fires the entry's sound, advances the pointer and starts over,
 * so one call can consume several entries. Only a chase or the
 * terminator ends it.
 *
 * A zero x terminates. Stepping ONTO it sets `timer` to 1 and
 * stamps $FF into the slot's +0x6E, and only then is the
 * advanced pointer stored back. A script already resting on its
 * terminator does nothing at all.
 *
 * A NEGATIVE sound byte means silence rather than an index, so
 * `sndtab` is not read for it.
 *
 * The distance is (tile << 19) less the position plus $40000,
 * so a slot sits exactly on tile n at position (n << 19) +
 * $40000 rather than (n << 19). */
/* `damp` IS GONE from this and from sis_17f66. sis_dampen collapsed
 * to a single `slot` argument when its curve and request cell became
 * map constants - the note at struct sis_mover above records that -
 * but the pointer stayed behind in both callers' contexts, set by a
 * host fixture and read by nothing. A field no code reads is a field
 * a reader has to disprove. */
struct sis_1815a {
    /* No `mem`: every address below is absolute. */
    uint32_t ptr;      /* $400446, the script cursor */
    uint32_t timer;    /* $40075A */
    uint32_t sndtab;   /* $242AA */
    struct sis_2b50_call *snd;
};

/* THE PLAYER RECORD, settled from the callers rather than from the
 * fields. $1815A reaches the head, support_state at +$36 and def_cur's
 * first byte at +$6E, and def_cur is why this took sis_marble_rec - but
 * the player record carries that cell too, and the ARRAY is what
 * decides. Both callers walk $400018 on the $E2 stride: $17F66 is
 * reached from $253EC, which $251DE drives down the player slots. The
 * $7C-stride array at $4009A4 goes through $158CC and $158F6 instead,
 * and never reaches here. */
void sis_1815a(struct sis_player_rec *slot, const struct sis_1815a *t);

/* The marble driver (FUN_00017F66): take one slot down one of
 * four paths - dead, attract, steered, or falling - and dampen
 * it on the way out.
 *
 * A +0x18 of 2 or 3 returns IMMEDIATELY, before even the
 * dampener, so a dead slot does not so much as fall.
 *
 * THE ATTRACT WORD AT $400390 OUTRANKS EVERYTHING BELOW IT.
 * When it is 1 the chaser at $1815A drives the slot and this
 * routine does nothing else, dampener included.
 *
 * THE STEER GATE IS A LIST, NOT A RANGE: +0x58 must be 0 or one
 * of nine scattered mode bytes. A +0x36 of 2 overrides the list
 * and drops instead.
 *
 * THE AXES ARE CROSSED AND ONE IS NEGATED: $4006A8 drives the
 * first velocity long and $4006AA the second, negated, each
 * times $160. In two-player the pair comes from the effort pick
 * at $180BE rather than the slot's own +0xC6 and +0xC7.
 *
 * A +0x1A of 1 or 5 rescales both axes by $1F less +0x56, in
 * word ops with an ARITHMETIC shift, so the negative axis
 * rounds down rather than toward zero. On mode 5 alone that
 * factor is floored at 4. */
/* ONE FIELD LEFT, AND IT IS A PORT STRUCT, NOT A CELL. `mem` went with
 * the slot - $17F66 takes the PLAYER record, which is what +$C6 and
 * +$C7 say: the steering bytes live past the marble record's +$7C end.
 * The four cells went with it, all four now named in the map: the
 * attract word is SIS_MASTER_ADDR, the two-player test is
 * SIS_NSLOTS_ADDR, and the pair it writes is sis_effortpair, read back
 * from the cell the way $18018 reads it. `attract` stays because it is
 * sis_1815a's own context and not an address of ours. */
struct sis_17f66 {
    const struct sis_1815a *attract;
    /* No `eff`: sis_180be reads its four cells from the map. */
};

void sis_17f66(struct sis_player_rec *slot, const struct sis_17f66 *t);

/* The player supervisor (FUN_000251DE): once per frame, walk the
 * player slots tallying the idle and the finished, respawn the
 * ones whose state and position say they should be, and decide
 * from the two tallies whether the game is over.
 *
 * THREE TALLIES, TWO OF WHICH COUNT. One counts a +0x18 of 0 OR
 * 2, another a +0x18 of 3, and the third is the walk's own
 * index. A slot that falls through every test is counted by
 * neither of the first two.
 *
 * THE WORD TEST IN THE RESPAWN GATE IS NOT A WINDOW. The slot
 * respawns when its +0x20 word is PAST $EC and the level is NOT
 * 4, or when the word is BELOW -8 and the level IS 4. Read as a
 * range - "outside -8 to $EC" - it is wrong in both directions:
 * a word of $100 at level 4 is skipped, and a word of 0 is
 * skipped at every level.
 *
 * A SCORE UNDER 5 FLOORS AT 1. The respawn subtracts 5 from
 * +0x6A, writes that back, and only then tests it; below zero it
 * becomes 1 and the two bytes after it are cleared.
 *
 * THE GAME-OVER WORD HAS TWO PATHS AND THE SECOND NEEDS BOTH
 * TALLIES: the word becomes 3 when the finished tally equals the
 * player count, or when the finished tally is NON-ZERO and the
 * idle tally is one less than the count. Two idle slots and no
 * finished one write nothing. A word already 1 is left alone.
 *
 * A +0x6A OVER $190 TAKES THE DEADMAN, which does not return on
 * the board: the ROM's own way of saying the state is impossible.
 *
 * $253EC is not ported, so that call is witnessed with the slot
 * it would have been given. A null `land` DECLINES the respawn
 * the same way, recording the slot instead of running it, so a
 * board that has no landing context yet is visibly short rather
 * than quietly skipping the respawn. */
/* $253EC: the per-slot attract driver, and the routine that gates
 * attract advancing at all - $2573A, $2575E and $257CC are its three
 * calls to $17F66, which reaches $1815A, which writes the $40075A
 * timer that rotates the setup word. docs/ab-ram.md has that trail.
 *
 * THE STRUCTURAL HALF IS PORTED, which is the oscillator in front of
 * a twelve-arm jump table on the slot's mode byte. The arms reach
 * twenty-two routines whose contexts are not built, so they are
 * witnessed rather than taken.
 *
 * The slot is a mem offset, as sis_1815a and sis_17f66 take it, and
 * arrives as the one long argument at sp+4. */
struct sis_253ec_calls {
    unsigned int arm;    /* the mode the switch would have taken */
    uint32_t slot;
    unsigned int n;
    unsigned int chase_declined;
    unsigned int shell_declined;
    unsigned int step_declined;
    /* orient_declined went with the gate it counted. sis_orient takes
     * no context now, so there is no pointer to leave NULL and the
     * teardown calls it the way the ROM does - unconditionally. No
     * test ever asserted the counter. */
};

struct sis_253ec {
    /* No `mem`: every address below is absolute. */
    uint32_t snd_dis;    /* $158AC's disable word */
    uint32_t snd_latch;
    uint32_t lvl;        /* $15884's level byte */
    /* Arms 0, 1 and 5's shared calls. `chase` is $17F66, which
     * reaches $1815A and the $40075A timer that rotates the setup
     * word, so it is the field the whole attract chain hangs off.
     * `step` is arms 1 and 5 only. $1C014 was a field here too, for
     * the teardown's tail; sis_orient takes no context any more, so
     * the teardown simply calls it. */
    const struct sis_respawn *step;    /* $25FC2 */
    const struct sis_17f66 *chase;     /* $17F66 */
    const struct sis_121b8 *shell;     /* $121B8 */
    struct sis_253ec_calls *calls;
};

void sis_253ec(uint32_t slot, const struct sis_253ec *t);

struct sis_251de_calls {
    uint32_t tick_slot;  /* the last slot handed to $253EC */
    unsigned int ticks;
    uint32_t resp_slot;  /* the last slot whose respawn was declined */
    unsigned int declined;
};

/* Defined in dchain.h and respawn.h, which this header does not
 * include; slots.c has both by the time it uses them. */
struct sis_17934;
struct sis_respawn;

struct sis_251de {
    /* No `mem`: every address below is absolute. */
    uint32_t slots;    /* $400018, stride $E2 */
    uint32_t nplay;    /* $400396 */
    uint32_t level;    /* $400394 */
    uint32_t state;    /* $400390 */
    uint32_t scrollx;  /* $400462, shifted left 16 into +0x0C */
    uint32_t scrolly;  /* $400466, likewise into +0x10 */
    uint32_t g696;     /* both set to -1 before the publish */
    uint32_t g698;
    uint32_t f472;     /* the byte copied into +0x1B */
    uint32_t snd_dis;
    uint32_t snd_latch;
    uint32_t accflag;  /* the award's flag byte */
    uint32_t awtab2;   /* and its two tables */
    uint32_t awtab3;
    const struct sis_17934 *land;
    const struct sis_respawn *rsp;
    struct sis_251de_calls *calls;
};

void sis_251de(const struct sis_251de *t);

/* $1281C's second port lived here - sis_1281c, with a
 * struct sis_264aa_call witness standing in for the builder call
 * because $264AA was believed unported. It is sis_sight, and the
 * port that CALLS it is sis_gate in phys.h, which has three live
 * call sites where this one had none. Retired rather than kept:
 * two ports of one routine is the defect coverage.py's duplicate
 * check exists to find, and it could not see this one because only
 * the tagged half claimed the address. The window's four edges and
 * the inverted flag are documented at sis_gate now. */

/* The pen nudge (FUN_000176D2): the slot's +0x58 picks an entry
 * in the table at `tab`, the entry names a pen, and the slot's
 * tile position steps ONE toward that pen's center.
 *
 * THE STRIDE IS $42, which is 66 and not a power of two: the
 * ROM doubles the mode byte, shifts that left five and adds the
 * double back.
 *
 * THE CENTER is half the entry record's +6 byte plus its +4
 * byte plus the table entry's own +0x0C word, and likewise +7,
 * +5 and +0x10. The record is reached through the pointer at
 * the entry's +0x3A and ONE MORE indirection; a pointer that
 * derefs to -1 substitutes a fixed +4 on both axes.
 *
 * THE HALVES ARE ARITHMETIC, so a negative extent rounds down
 * rather than toward zero: -5 halves to -3.
 *
 * The step is at most one tile, and writing it back CLEARS THE
 * LOW HALF of each position long. */
struct sis_176d2 {
    /* No `mem`: every address below is absolute. */
    uint32_t tab;   /* $401482, stride $42 */
};

void sis_176d2(uint32_t slot, const struct sis_176d2 *t);

/* The ground probe (FUN_000177F8): the height of the ground
 * under one lane at one row, probed in one of four directions,
 * or 0 for no ground at all.
 *
 * THE ROUTE TO THE TILE RUNS THROUGH THE SCREEN. The lane picks
 * a column word in `colofs`, the row picks a byte offset in
 * `rowofs` and a shift count $2C past it, and the long read
 * from that spot in the playfield, shifted and masked to $7FE,
 * indexes the tile map. None of that is recoverable from the
 * tile map alone.
 *
 * THE ROW INDEX GAINS $16 ON AN ODD LANE, which is why the lane
 * is masked to even for the column: the two halves of a lane
 * pair share a column and differ by that $16.
 *
 * `bias` IS ONE CELL READ TWICE: the long biases the direction
 * index and its own low word biases the row.
 *
 * THE TILE WORD IS A DECISION TREE. Bits $F000 set take the
 * `edge` mask for this direction - and the masks OVERLAP, so a
 * tile can hit one direction and miss the next: a hit answers
 * the tile's own low seven bits less $40, a miss looks the drop
 * up in `drop` and subtracts it, with $1000 there meaning no
 * ground. Bits $F000 clear and bit $800 set REDIRECT through
 * `redir` and start the tree over. Clear and clear reads two
 * height bytes through the direction's long pair in `probe` and
 * keeps the LARGER, less $80.
 *
 * Every answer that is not 0 gains the lane's own word from
 * `lanes`.
 *
 * THE ELEVEN ADDRESSES ARE MAP CONSTANTS, not a context. They were a
 * struct - desc $400474, bias $400988, map $40065A, lanes $400478,
 * redir $40076E, vram $A00000, colofs $1EB3A, rowofs $1ED0A with its
 * shifts $2C along, drop $1ED62, probe $2417E, edge $24176 - and the
 * struct cost the SHIM, not this routine: passing it made rom3_177f8
 * marshal four longs where a matching signature is one `jmp`. The
 * cells are now read straight out of the map, so the shim is that
 * jump and the host fixture stages sis_host_image at the real
 * addresses. Measured: 135 cycles of wrapper, 123 of them given back.
 *
 * THE ARGUMENTS ARE LONGS AND NARROW INSIDE, for the same reason. The
 * ROM reads only the low word of each, so narrowing at entry is exact
 * however the caller left the upper half. */
/* sis_177f8 IS DECLARED IN phys.h, which this header includes: the
 * height query is phys's subject even though the body sits in slots.c
 * for its section. A second prototype here was a drift hazard beside
 * the second PORT phys.c used to carry. */
void sis_28fa0(const struct sis_textblit *t, int16_t x,
               int16_t y, int16_t attr);

/* Format-and-blit pair (FUN_00028E3C and FUN_00028EB2). Each
 * formats `value` into the descriptor's own string, terminates it
 * at the first space when the flags ask for the left-aligned
 * field, and then runs the matching tail above: $28E3C ends at
 * $28F62, $28EB2 at $28FA0.
 *
 * The ROM spells the field address as the long at $40041E, which
 * is the +2 string pointer of the $40041C descriptor it blits:
 * one cell, named twice. So the field is read out of the
 * descriptor here rather than carried separately.
 *
 * The flags argument is compared as a word for the terminate
 * step but reaches the formatter as a byte, so a value like
 * $102 formats left-aligned without terminating. `width` is the
 * formatter's width and doubles as the terminate scan count. */
void sis_28e3c(const struct sis_textblit *t, int32_t value,
               int16_t flags, int16_t x, int16_t y, int16_t width,
               int16_t attr);
void sis_28eb2(const struct sis_textblit *t, int32_t value,
               int16_t flags, int16_t x, int16_t y, int16_t width,
               int16_t attr);

/* String stager (FUN_000286B0). Copies the NUL-ended string at
 * *srcptr into the descriptor's own string buffer, stages the
 * position pair, and blits with the word blitter. The ROM uses
 * descriptor $400410 here, a different one from the $40041C the
 * pair above shares, and spells its string buffer as $400412:
 * the same +2 cell again.
 *
 * The copy moves the terminator too, and it is unbounded: the
 * ROM's loop ends on the NUL it just wrote and nothing caps the
 * length, so the caller owns the buffer size. */
void sis_286b0(const struct sis_textblit *t, uint32_t srcptr,
               int16_t x, int16_t y, int16_t attr);

/* Slot-word uploader (FUN_000286EE). Reads a word, clamps it to
 * 99, formats it zero-padded two wide into the descriptor's
 * string, then stages the position from a live ROM table and
 * blits with the glyph blitter.
 *
 * The index picks both the attribute word (2 gives $2C00, 3
 * gives $3400, anything else $2800) and the row, which is 0 for
 * index 3 and 1 otherwise. The x column is a signed byte from
 * the ROM table at $23D3C, indexed by the sign-extended index,
 * so `xtab` carries that address for a fixture to place.
 *
 * The clamp is a signed word compare, so a negative word passes
 * through to the formatter's decimal path and is out of domain
 * there. Every ROM caller feeds it a count. */
struct sis_slotword {
    uint32_t desc;
    uint32_t xtab;
    struct bios_blit *stage;
};

void sis_286ee(const struct sis_slotword *t, uint32_t wordaddr,
               int8_t idx);

/* Score uploader (FUN_00028624). Walks the player slots while
 * the counter differs from the count word, and for each slot
 * whose request bit is set formats the +0xBC score long through
 * $28E3C, then clears the request byte.
 *
 * Three ROM details the port keeps. The counter is a byte but
 * the loop compares it sign-extended against a word, so a count
 * outside -128..127 never matches and the ROM spins; that is the
 * domain. The request byte is sign-extended to a long before the
 * bit mask, so a set bit 7 reads as every bit from 7 up being
 * set. The shift is an ASL.L by a byte count, which yields zero
 * at 32 and above rather than wrapping.
 *
 * The slot pointer advances whether or not the bit was set, the
 * attribute is $2000 for slot 0 and $2400 otherwise, and the x
 * column comes from the ROM table at $23D3A. */
/* COLLAPSED: this took a struct sis_scoreup of six addresses and
 * reads them in place now, the way $18DCA and sis_dampen already
 * do. Every one is a map cell - sis_slots, sis_nslots,
 * sis_score_request, sis_textdesc, sis_scorex - or the player
 * struct's own size, so the context bought an indirection per
 * access and no safety: the ROM holds all of them as immediates.
 * Measured at 1.99x on the body before, 1.37x after.
 *
 * `stage` SURVIVES AS A PARAMETER because it is the one thing that
 * cannot be a map cell: a writable per-board blit witness. */
void sis_28624(struct bios_blit *stage);

/* Pen-table init (FUN_000283C2). Blanks six words on each of 30
 * rows, the first three and the last three, then paints a run of
 * characters from three live ROM tables at the positions those
 * tables give.
 *
 * Every effect is a video word, which is why this one needs the
 * video seam in bios.h rather than the staged blitters. The
 * blank writes take word offsets 0 to 2 and $27 to $29 from the
 * row's base address, as raw offsets rather than columns: in the
 * rotated layout consecutive words are not adjacent columns, and
 * the ROM offsets them anyway.
 *
 * The count word picks the run: 1 takes 12 entries with columns
 * from `cols1`, anything else 24 with columns from `cols2`,
 * while the rows and values come from the same two tables
 * either way. The comparison is on the word, and the table
 * entries are words read as their low bytes for the position
 * pair and whole for the value. */

void sis_283c2(void);

/* Snapshot position-derived work fields when +0x36 is clear:
 * tile coords from the position longs, ground from +0x14,
 * mode from +0x1B (FUN_000253bc). */
void sis_syncpos(uint8_t *slot);

/* Nearest-record search over the def_base table (6-byte stride,
 * ends when either of the first two bytes is -1): weighted
 * distance picks the entry whose address lands in def_cur
 * (FUN_00015d10).
 *
 * A MARBLE RECORD, NOT A SLOT, and the array says so rather than the
 * field reach: both ROM callers are reached from $158F6, whose first
 * argument is a struct sis_marble_rec *, and marble_rec already
 * asserts def_cur at +$6E and def_base at +$72. `mem` is gone with
 * it - def_base holds an absolute address, so the walk goes through
 * SIS_AT like every other absolute read.
 *
 * $15D10 LEAVES D6 UNINITIALISED on a table that never beats its
 * $400 seed, so the ROM stores the CALLER'S D6 there and we store 0.
 * That arm cannot be written in C. Measured before substituting: over
 * the 24 attract calls from frame 2284, none took it and none saw an
 * empty table - every call stored a real entry pointer ($22780 or
 * $22786) while the incoming D6 was $2 throughout. */
void sis_nearest(struct sis_marble_rec *rec);

/* Re-target a marble: mode 0x23, nearest-record refresh, and
 * the +0x68 long set to 0x70000 (FUN_000160d4).
 *
 * ONE ARGUMENT, AND THE ROM ONLY EVER PASSED ONE: $160D4 is four
 * instructions over `param_1` and takes no base at all. `mem` was
 * already dead here - the body opened with `(void)mem` - so dropping it
 * removes a parameter no code had read, and the shim is a single jmp.
 *
 * A MARBLE RECORD, NOT A BARE SLOT. It sets the mode out of the shared
 * head, hands the same pointer to sis_nearest - which takes a
 * struct sis_marble_rec * and reaches def_cur and def_base through it -
 * and writes the record's own +$68. Spelling the parameter as the type
 * is what stops the three callers passing whatever they happen to
 * hold. */
void sis_retarget(struct sis_marble_rec *rec);

/* Slot-pair comparison for target selection: both live with
 * matching +0x1B and a smaller tile sum on the second, or a
 * smaller +0x1B outright (FUN_00015fe6). */
int sis_paircmp(const uint8_t *a, const uint8_t *b);

/* THE SCORING CHAIN SPLITS ON `primary`, and so does its typing. $28608
 * only ever runs on a player record - it reaches `score` at +$BC, past
 * the marble record's +$7C end - so it takes one. $261BC and $26196 run
 * on EVERY record: the marble mover walks marble slots through them and
 * the chaser passes its own, and on those the player-only cells are
 * never touched, because reaching them is gated on the identity test
 * against the two player bases. They take the head, and sis_rescale
 * recovers the player view inside the arm that test opens. Typing them
 * player_rec instead would have made every marble caller lie. */

/* Accumulate into `score` and set the flag byte bit selected by the
 * record's own `index` (FUN_00028608). */
/* `delta` is SECOND because $28608's is: a row watching this symbol
 * reads two stack longs and must find the ROM's pair there. */
void sis_accum(struct sis_player_rec *slot, int32_t delta, uint32_t flag);

/* Velocity rescale: weighted speed through the 1EEF8 two-word
 * window onto `score_acc` (primary slots only, minus 0xA0 past it
 * with an accum(10)), then clamp the head's velocity pair toward
 * thresh (FUN_000261bc). The table address and the flag are both absolute. */
void sis_rescale(struct sis_rec_head *slot, uint32_t eef8,
                 int primary, uint32_t thresh, uint32_t flag);

/* Threshold damp: 0x40000 in mode 0, 0x50000 otherwise, then
 * rescale (FUN_00026196).
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN. The curve and the request
 * cell are map constants and `primary` is the slot-identity test
 * $261D4 makes, derived here rather than by the caller; the long
 * note at the definition says why that moved and what agreed to
 * it. The shim is a single jmp as a result. */
void sis_dampen(struct sis_rec_head *slot);

/* The three navigation routines below take the MARBLE record: $15C46,
 * $160AE and $1605C reach def_cur, def_base and ext_idx, which live
 * past +$6E and so exist only there. The tag is declared at the top of
 * this header with the others. */

/* Waypoint pick: best of four byte-indexed records against
 * the 1EFF6 pointer-table position (FUN_00015c46).
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN. The pointer table is an
 * instruction literal at $15C56 and the base was the zero one,
 * so neither is threaded any more; the definition says what the
 * signed table index does with that address. The shim is a
 * single jmp as a result. */
int sis_waypick(const struct sis_marble_rec *slot);

/* Nearest waypoint: walk the four-byte entries of the list the
 * slot points to at +0x4E, scoring each signed x/y pair against
 * the slot position in tile units, and store the address of the
 * nearest entry at +0x4A (FUN_00014dec). The list ends as soon
 * as EITHER byte is $FF, and an entry only wins by scoring
 * strictly under $400, so ties keep the earlier one.
 *
 * `none` is what lands at +0x4A when no entry scores under the
 * threshold. The ROM never initializes the register it keeps
 * the best entry in: D6 is saved by the entry movem and
 * restored by the exit one, but the store happens between them,
 * so an empty or wholly distant list writes whatever D6 held in
 * the CALLER. That cannot be derived from the record, so it is
 * a parameter here rather than a guess; diff_14dec.rhai pins
 * the behavior on the board. */
/* AN ACTOR RECORD, and no `mem`: the waypoint list at the far end
 * of way_cur is an absolute pointer on a board. See slots.c. */
void sis_waynear(struct sis_actor_rec *rec, uint32_t none);

/* Advance the +0x6E record pointer by the indexed byte times
 * six (FUN_000160ae).
 *
 * TWO ARGUMENTS, WHICH ARE THE ROM'S OWN, and no base: the
 * record is reached through SIS_AT. `idx` is int32_t because
 * the ROM is handed a long and reads only its low word, which
 * is what makes the shim a single jmp; the definition says why
 * the narrowing is signed. */
void sis_recadv(struct sis_marble_rec *slot, int32_t idx);

/* Mode dispatcher: space steps the record, quote picks the
 * best waypoint first (FUN_0001605c). TAKES ONLY THE SLOT,
 * which is all the ROM passes: the base is SIS_AT(0) and the
 * target table is sis_extab_t1, a literal inside $15C46. */
void sis_modeset(struct sis_marble_rec *slot);

/* Sound trigger: unless the disable byte is set, stage the id
 * at latch and report 1, else report 0 with no write. The ROM
 * hands the id to the sound driver here; the latch address is
 * the caller's staging point (FUN_000158ac). */
/* NO `mem`, and NO DELIVERY. This stages the id in the latch and
 * answers whether it was suppressed; it does not call the BIOS, which
 * is what actually plays the sound, because a host has no BIOS to
 * call. src/rom3.c's shim performs the delivery through slot $23C
 * where a machine exists - see the note on the body. */
int sis_sound(uint32_t dis, uint32_t latch, uint8_t id);

/* Death jingle: request 0x3A, then 0x3B unless the level word
 * holds 2 (FUN_00015884).
 *
 * NO ARGUMENTS, WHICH IS EXACTLY WHAT THE ROM TAKES. The decompile is
 * `FUN_00015884(void)`: two calls to $158AC around a compare of
 * $400394 as an absolute. The port asked for four - `mem`, `dis`,
 * `latch` and `lvl` - and every one of them is a cell the map already
 * names: SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR and
 * SIS_LEVEL_ADDR. Eighteen call sites were each fetching the
 * routine's own constants to hand back to it. */
void sis_diesound(void);

/* Queue delete: drop the (bank, id) entry addressed through
 * the ROM long table from the -1-terminated byte queue,
 * zeroing the entry head and shifting the tail left. Queue
 * bytes are table indices or -1; reports 1 when removed
 * (FUN_00018f46). */
/* TWO ARGUMENTS, WHICH IS WHAT THE ROM TAKES. $18F52 loads the queue
 * with `movea.l #$004003BC,a2` and $18F70 the entry table with
 * `movea.l #$0001F0E2,a0`, so only the bank at $13(A7) and the id at
 * $17(A7) come from the caller. Both cells were already named -
 * sis_dlist and sis_idmap.
 *
 * NINE CALL SITES LOST THREE ARGUMENTS EACH, and several of their
 * routines were keeping a `mem` parameter for this call and nothing
 * else. One was passing SIS_AT(0) as the base to get around exactly
 * this, which is the shape the standing rule warns about. */
int sis_unqueue(int bank, int iden);

/* Award: accumulate the indexed delta, set `award` from the indexed
 * long, and park the status bytes (FUN_000285b0). The index is
 * caller-clamped to the tables, reaching 15 at most.
 *
 * TWO ARGUMENTS, WHICH IS WHAT THE ROM TAKES. $15C1A pushes `pea
 * $0003` and the slot and nothing else, and $285C2 and $285DE then
 * load $23CD4 and $23CF6 as immediates. They travelled as `t2` and
 * `t3` through four wiring contexts and a `mem` base that none of
 * them needed; sis_awarddelta and sis_awardlong name them now.
 * `accflag` was never even this routine's - $285D2 pushes only the
 * delta and the slot, so the flag is sis_accum's and sis_accum says
 * it. The call sites all hand over a player record on the $E2
 * stride, which the body was already casting to. */
void sis_award(struct sis_player_rec *slot, unsigned int idx);

/* STRUCT SIS_KILL IS GONE, and the history is worth keeping because
 * the struct emptied one field at a time rather than all at once.
 *
 * `clear` AND `grant` LEFT IT FIRST, because that is what they always
 * were. Every caller that wanted a mode copied the whole context to
 * set two ints - `struct sis_kill k = r->kill; k.clear = 1; k.grant =
 * 1;` in four places - and a struct assignment on a freestanding
 * target lowers to MEMCPY, which this build has no libc to resolve.
 * The copies were not a style problem; they were the reason
 * substituting $158F6 would not link.
 *
 * The board wiring set both to 0 with "rstep never arms kill", and
 * moving them FOUND TWO BUGS the fields had been hiding. $15BD4..
 * $15BDC fixes the order - $10(A7) is the slot, $17(A7) (second push)
 * gates the award sweep, $1B(A7) (first push) gates `clr.b $18(a0)` -
 * so the FIRST push is clear. By that order sis_ranim had its pair
 * reversed ($25DD0 is byte-identical to $1BFCA, which sis_pairswap reads
 * the other way), and sis_marbplace passed the wiring through
 * untweaked, so $15BAC's 1, 0 arrived as the board's 0, 0. Both host
 * fixtures had the right values all along; nothing wired them to the
 * board.
 *
 * `q`, `t1`, `accflag`, `t2` AND `t3` LEFT WITH THEIR CALLEES: once
 * sis_unqueue and sis_award reached their own immediates, nothing
 * read them here. `cnt` and `base` were the last two, and $15BD0
 * holds both as literals too. A seven-field context for a routine
 * whose every address is its own. */

/* Slot kill: with clear, zero the mode and unqueue the (2, id)
 * entry; with grant, award index 3 to every live non-mode-2
 * player slot in the count (FUN_00015bd0).
 *
 * THE CLEARED RECORD IS A HEAD AND THE SWEPT ONES ARE PLAYERS, which
 * are two different things and the signature now says so. This took
 * `struct sis_player_rec *` and $1BC88 showed that to be a type lie:
 * its `cVar10 == 0` arm reaches here with a MARBLE record, one of the
 * two $7C records in the $24AC6 table. Only +$18 and +$19 are touched
 * on this argument and both arrays agree there, so the head is the
 * honest width; the $E2 sweep stays typed inside the body, where it
 * genuinely is the player array. */
void sis_killslot(struct sis_rec_head *rec, int clear, int grant);

/* Support-scan context: display-global block base, sound
 * disable and latch, order table, and the 1CC62(0) height
 * (FUN_000160f6). The block holds the support flags, tile
 * positions, and heights at 0x66A-relative offsets.
 *
 * `ground` is the one member that changes per call rather
 * than per level, so the $121B8 shell copies the context into
 * a local to fill it. That LOOKS like five wasted stores and
 * it was measured: splitting `ground` into its own argument
 * so the shell could pass its const context directly cost 124
 * bytes, because dropping the local struct is what talks GCC
 * out of a frame pointer there. The copy stays. */
/* THE SHARED HEAD is what $12886, $1706C and $1B5C2 take, because they
 * reach only +$00 to +$1B - the two velocity longs, the two position
 * longs, the ground and the mode - which is the prefix every record
 * type composes. It is a better type for them than naming a record
 * would be: it says they work on ANY record, which is why the ROM
 * calls them across types. Both tags are declared at the top of this
 * header with the others. */

/* Support scan (FUN_000160f6): WHAT THE MARBLE IS RESTING ON.
 *
 * It reads the display block - the four direction codes, the two
 * sub-tiles, all eight height words and the tile anchors - and
 * builds an 8-BIT SUPPORT MASK, one bit per direction, by testing
 * each direction code against the sub-tile and height thresholds.
 * The mask lands at slot +$37. It then settles or lifts the +$36
 * state against the tile anchor and rides the slot toward the
 * support height, falling back to 2, adjusting +$08 and +$14 and
 * asking for sound $45 on a hard landing.
 *
 * `ground` IS THE REFERENCE HEIGHT it compares against, which is
 * why it is an argument rather than wiring: $16102 takes it at
 * $C(A6) and w121b8.c refills it from sis_rground on every call.
 *
 * IT PAIRS WITH $1B5C2, which READS the mask this WRITES:
 * sis_bounce's `support` local is the +$00 byte built here, and
 * its velocity folds test exactly these bits. One says what the
 * marble is touching, the other which way it rebounds off it. */
/* -O2 FOR THIS ONE FUNCTION: 1.32x against the ROM at -Os and 1.22x
 * here, 925 cycles to the ROM's 755, of which 824 is body and 101 the
 * shim wrapper. A body at 1.09x is close to parity; the tree stays
 * -Os.
 *
 * ITS ROW IS NOT AB-TESTABLE, and `abtest: false` in routines.rhai
 * says so. The second argument is the ground height, a ramp falling
 * $8000 a frame, and ANY cycle difference puts the substituted machine
 * a frame off - so the control's call N carries the value of our call
 * N-1 and every call mismatches with nothing wrong. The slot cells it
 * writes are the same trajectory one step along, so +$08 and the +$30
 * anchor differ for the same reason, and `pairing: "state"` cannot
 * rescue it either: it matches on arguments AND reads, the reads being
 * the drifting state, so it would match nothing and trip the vacuity
 * guard. Substituting it retired $18DCA, $1A80A and $13ADE by the same
 * mechanism, none of them by a fault of their own. The host
 * differential below is what checks this routine. */
void sis_support(struct sis_player_rec *slot, int32_t ground);

/* Presupport scan: derive the directional support flags and
 * heights from the extent table into the display block, with
 * per-direction interpolation and a final normalization
 * against the height at disp+0x2A (FUN_0001c676). */
void sis_supflags(void);

/* Velocity swap: exchange the first two longs of a slot
 * (FUN_00012886). */
void sis_swapvel(struct sis_rec_head *slot);

/* Velocity quarter-turn: swap the first two longs of a slot AND
 * negate both, so (vx, vy) becomes (-vy, -vx) (FUN_0001286E).
 * A turn rather than a reflection, which is the easy thing to
 * get half right: swapping without negating, or negating
 * without swapping, both pass whenever one axis is zero.
 * $80000000 comes back as itself, as NEG.L leaves it. */
/* The head and nothing else - vel_x and vel_y swapped and negated. */
void sis_turnvel(struct sis_rec_head *hd);

/* Absolute value with two's-complement wrap on the most
 * negative input, matching the 68010 NEG (FUN_0001b5a6).
 *
 * THE ROM CARRIES TWO OF THESE. FUN_0001216a is the same
 * routine assembled differently - `bpl` on the move's own flags
 * where $1B5A6 spends a `tst.l`, a `bge` and a `nop` - and its
 * two callers, $11B18 and $1CD00, reach it rather than $1B5A6.
 * One C function answers for both, which is why $1216A has no
 * entry of its own; diff_t6g_leaves.rhai verifies it against
 * the board at its own address.
 *
 * Out of line on purpose, and measured. Folding it in - as
 * `static inline` here, or by spelling the negate out at the
 * call - shaves 26 bytes off the image total but costs
 * sis_planehit 24 and the $121B8 shell 2, because the folded body
 * outweighs the call it replaces everywhere but in slots.c,
 * whose own uses inline either way. Prefer CALLING this to
 * open-coding `v < 0 ? -v : v`: the ROM reaches FUN_0001b5a6
 * through a jsr too, so the call is parity, not overhead. */
int32_t sis_abs32(int32_t v);

/* Negative absolute value: negate positives, keep the rest
 * (FUN_0001b5b4). */
int32_t sis_negabs32(int32_t v);

/* Bounce context: display-global block base, sound disable
 * and latch, and the two velocity-changed flags. The block
 * carries the support flags, tile positions, sub-tiles,
 * heights, and position snapshots at 0x66A-relative offsets
 * (FUN_0001b5c2). */
/* Velocity bounce: fold each velocity component through abs
 * or negative abs per the support flags, publish changed
 * components with position snapshots, and request the bounce
 * sound when anything changed (FUN_0001b5c2).
 *
 * NO CONTEXT. struct sis_bounce held five addresses and every one was
 * a fact about the board - the display block, the sound pair, and the
 * two velocity-changed flags - so rom3_1b5c2 is a bare jmp and the
 * wrapper went from 77 cycles to 12. `disp` was the last field with a
 * reason to exist, and the reason was that one host fixture relocated
 * the block to $100; that block stages the real address now. */
void sis_bounce(struct sis_rec_head *slot);

/* Sequence stepper: pick the sprite sequence pointer from the
 * slot mode, movement direction, and nearby waypoint target,
 * then mirror it to +0x58 and set the step flags. The ROM
 * addresses land in +0x58/+0x5C as table pointers; the
 * waypoint bytes are read absolutely (FUN_00015460). */
/* `mem` IS GONE and the record is typed: the base was read in two
 * places only, both of them through way_head, where the pointer is
 * absolute on a board. See slots.c for the citations. */
void sis_seqstep(struct sis_actor_rec *rec);

/* Foe target selection (FUN_00015670): walk the player slots at
 * `slots` on a $E2 stride and keep the LAST one that is live at
 * +0x18, carries the foe's own class at +0x1B, has |vx| + |vy|
 * over $C000, does not hold 2 at +0x36, and is in mode 0, 1 or 5
 * at +0x1A. A candidate is dropped when any OTHER live mode-1
 * foe already holds its index, so two foes do not chase one
 * player; the foe's own record is skipped, so it keeps a target
 * it already has. The winner's index byte is published to the
 * foe's +0x56, and when the two are between $180 and $280 apart
 * the foe takes mode 1 and runs sis_seqstep. Both band edges are
 * rejected.
 *
 * `count` is a WORD and `avail` the counter the walk decrements
 * per candidate; on the board avail is that word's own low byte,
 * which is why "avail unchanged" is the ROM's test for having
 * found nothing, and why its uninitialized pick register is out
 * of reach. They are separate fields here so a fixture can stage
 * them apart; diff_15670.rhai pins the board's arrangement. */
struct sis_foetarget {
    /* No `mem`: every address below is absolute. */
    uint32_t rec;    /* the foe slot choosing a target */
    uint32_t slots;  /* $400018, player slots on a $E2 stride */
    uint32_t count;  /* $400396 */
    uint32_t avail;  /* $400397 */
    uint32_t foes;   /* $401302, the four stride-$60 foe slots */
};

void sis_foetarget(const struct sis_foetarget *t);

/* Foe state machine (FUN_00015148): one step of the foe at
 * `slot`, dispatched on its mode byte at +0x1A. The mode is
 * sign-extended and anything outside 0..6 returns untouched;
 * the rest index a word table at $15188 in which modes 0 and 3
 * share a body, as do 5 and 6:
 *
 *   0, 3  walk the waypoint list, then pick a target
 *   1     chase the target, catching or steering toward it
 *   2     fold velocity, step, and accept or undo the step
 *   4     take mode 1
 *   5, 6  snap to the grid, die if 5, then re-aim
 *
 * Mode 1 scores distance the way sis_foetarget does, max +
 * 3*(min>>3) on deltas shifted right 12, but its compare and
 * shift are SIGNED where that one's are unsigned. Under $70 it
 * catches the player, $70 to $BF steers with a divide, and $C0
 * or more only takes mode 6; either axis past $100 skips the
 * scoring outright.
 *
 * `none` is handed to sis_waynear, which the ROM reaches with
 * the caller's D6 still live: $15148 saves neither D6 nor
 * touches it, so the value passes through from ITS caller.
 * `eff6` is the $1EFF6 table of target pointers that +0x56
 * indexes, and `lvl` the word sis_diesound compares. */
struct sis_foestep {
    /* No `mem` and no `eff6`: every address below is absolute,
     * and $1EFF6 is sis_extab_t1 - this header's own note two
     * paragraphs up calls $15C56's load of it an INSTRUCTION
     * LITERAL, which is what made the field wrong. */
    uint32_t slots;   /* $400018, for the target scan */
    uint32_t count;   /* $400396 */
    uint32_t avail;   /* $400397 */
    uint32_t foes;    /* $401302 */
    uint32_t sdis;    /* sound disable byte */
    uint32_t slatch;  /* sound latch */
    uint32_t lvl;     /* $400394 */
    uint32_t none;    /* passed through to sis_waynear */
    /* No `bb`: sis_1bb08 takes a record and nothing else. */
    const struct sis_respawn *rsp;
    /* `d` AND `declined` STOOD HERE AND ARE GONE. `d` was a whole
     * struct sis_121b8 - thirty-three fields - wired so the $25E7C
     * fold could reach $1EEF8, and being optional it was DECLINED on
     * the board and counted. sis_velfold reaches the curve itself now,
     * so there is nothing optional and nothing to count. */
};

void sis_foestep(uint32_t slot, const struct sis_foestep *t);

/* Per-foe driver (FUN_00014966): one tick of the foe at `slot`,
 * in three blocks, each with its own gate. A dead slot at +0x18
 * returns at once. The frame counter at +0x24 is bumped and
 * compared against the limit at +0x25: under it only a mode of 2
 * steps the machine; at or over it the counter clears and the
 * sequence pointer at +0x58 advances by the signed step at +0x26
 * scaled by 4. Landing on a $FFFFFFFF entry, or on +0x5C itself,
 * rewinds to +0x5C, folds the velocity into the position when
 * the step was POSITIVE and the mode is 0 or 3, and always steps
 * the machine. Last, modes 1, 5 and 6 run a chase gated on the
 * counter at +0x27 being in 6..$25, then bump that counter.
 *
 * The chase moves and may unmove: it saves the position longs to
 * `savex`/`savey`, adds the velocity, republishes, and asks
 * sis_rground again, putting both longs back when the ground
 * under the slot changed.
 *
 * Its octagonal score is max + 3*(min>>3) on deltas shifted
 * right 12, the same SHAPE sis_foetarget and sis_foestep use,
 * but the ROM does it in WORD ops here where $15670 uses long
 * ones and $15148 uses signed ones. Three routines, three
 * conventions, so there is no shared helper.
 *
 * `tab` is the $2255A byte table the +0x27 counter indexes for
 * the height that lands in +0x14. The rest of the closure comes
 * from `step`, which already carries mem, eff6, bb and rsp. */
struct sis_foetick {
    const struct sis_foestep *step;
    uint32_t tab;     /* $2255A */
    uint32_t savex;   /* $400684 */
    uint32_t savey;   /* $400688 */
    const struct sis_150d0 *pack;
};

void sis_foetick(uint32_t slot, const struct sis_foetick *t);

/* Foe table walk (FUN_0001493C): tick each of the four
 * stride-$60 foe slots from `foes`, in order. The routine has
 * no state and no answer of its own: the count and the stride
 * are the ROM's, not the caller's, and the only thing it owns
 * is which addresses reach sis_foetick. */
void sis_foeall(uint32_t foes, const struct sis_foetick *t);

/* Enemy movement, in plain terms: these functions choose an
 * enemy facing direction, test whether the next cell is free,
 * and select the matching animation. A move is probed while the
 * stored position stays put; the accepted step is kept as
 * velocity. ROM names stay in parentheses for traceability. */

/* Animation choice: write seq_cur from the record's `kind` and the
 * sign of the current velocity (FUN_0001953e). Kind 7 uses one fixed
 * animation; kinds 8 and 9 choose by movement direction; anything 6 or
 * below keeps the existing pointer - $1955C branches out.
 *
 * A t789 RECORD, settled by all three of sis_facing's call sites
 * rather than by the offsets: dchain.c casts the same pointer to
 * struct sis_t789_rec * on the next line, slots.c reads +$25 as a kind
 * of 7 or 9 right after, and sis_foe_overlap walks the array on a $28
 * stride. THE TYPE IS NOT OPTIONAL HERE - f0f_rec also embeds rec_head
 * and also has a byte at +$25, but there it is `limit`, so a f0f
 * record reaching this routine would be read as a kind and silently
 * pick an animation from a counter. Nothing in the old `uint8_t *slot`
 * spelling could have said which array it came from. */
void sis_seqpick(struct sis_t789_rec *rec);

/* Close-enemy test: tell whether another live enemy record is
 * near a map point. This scans the nine stride-$28 records, skips
 * empty records, caught mode 2 records, and the caller itself,
 * then reports true when another record's +$C/+$10 point is within
 * 12 units on both axes (FUN_000193d8).
 *
 * WITHIN 12 IS AN UNSIGNED TEST. The ROM negates the difference in
 * a ushort and compares it to $C unsigned, so a difference of
 * -$8000 - the value negation cannot flip - is LARGER than $C and
 * misses. A signed compare calls it a hit.
 *
 * THREE ARGUMENTS, WHICH IS WHAT $193D8 TAKES. `rec` was the table
 * base, $401890, which $193E8 loads as an immediate - and that base is
 * INSIDE sis_cells ($400A9C + $11AC), which the memmap overlap check
 * is what established when a separate cell was attempted for it. It is
 * spelled cells-relative now. */
int sis_foe_overlap(const struct sis_t789_rec *slot, int16_t x, int16_t y);

/* Solid-map test: tell whether a map point is inside a wall. The
 * point selects one bit from a 16 by 16 collision grid; points
 * outside that grid count as solid (FUN_00019460). Two arguments:
 * $1949C loads the grid as an immediate, and sis_solidmap names it. */
int sis_bitmap(int16_t x, int16_t y);

/* Blocked test: true when the enemy would overlap another record
 * or enter a solid map cell (FUN_0001937c). ONE argument - $19380
 * reads the record and nothing else comes off the stack. The `mem`,
 * `rec` and `t0` it used to take were its two callees' tables
 * threaded through it, and both callees load them themselves. */
int sis_collide(const struct sis_t789_rec *rec);

/* One enemy step: add the table displacement for `facing` to the
 * position, and store that same displacement as velocity. Kind 7
 * moves in quarter steps (FUN_00019976). One argument; sis_stepx and
 * sis_stepy name the two tables $19984 and $1999C load as immediates,
 * and `facing` indexing BOTH is what says that byte is a direction. */
void sis_stepvel(struct sis_t789_rec *rec);

/* `struct sis_foe` HELD EIGHT FIELDS AND IS GONE. It had been the
 * shared enemy-movement tables - RAM, the RNG seed cell, the slot
 * table base and count, the enemy record table, the collision bitmap,
 * and the two step tables - threaded down through every mover above.
 * One routine at a time, each field turned out to be something the
 * callee already loads for itself: $1949C, $19984 and $1999C take the
 * solid map and the step tables as immediates, which is what gave
 * sis_solidmap, sis_stepx and sis_stepy their names, and $193D8 takes
 * the record array the same way. `base` and `cnt` were the slot table
 * and the $400396 count word, both long since named cells.
 *
 * THE EIGHT FIELDS WERE NEVER THE ROM'S. Every one was a port
 * invention: the ROM's routines reach these tables absolutely, and
 * threading them through a context is precisely what let their
 * addresses drift from the map. */

/* Placement search, twelve tries: probe the faced step; when the
 * cell is blocked, return to the start, turn the facing index,
 * and try again. The stored position is restored after probing.
 * After twelve misses, set facing to 0x10 and stop the enemy
 * (FUN_00019692). */
void sis_retry12(struct sis_t789_rec *rec);

/* Placement search, nine tries: the same idea with a smaller
 * budget. When the facing index wraps back to its starting
 * value, skip retesting that direction (FUN_000198bc). */
void sis_retry9(struct sis_t789_rec *rec);

/* Wander: pick a nearby facing direction at random. The mode
 * gate is the CALLER's: $1960E itself never reads +0x1A, and
 * $194BA is what routes only mode 0 here. Subtype 7 draws once for a narrow random turn; other
 * subtypes draw twice, one of two facing pairs depending on
 * whether the enemy is stopped plus a stop roll. A subtype 9
 * enemy can roll a full stop, then probe for room with the
 * twelve-try search (FUN_0001960e). */
void sis_jitter(struct sis_t789_rec *rec);

/* Chase: for mode 1 enemies, find the closest live slot in the
 * slot table, face toward it with the direction ladder, then
 * probe the move with the nine-try search (FUN_0001973c). The
 * count byte limits how many slots are scanned, and subtype 7
 * uses the finer quadrant ladder. */
void sis_seek(struct sis_t789_rec *rec);

/* Behavior switch: run wander plus animation for mode 0, chase
 * plus animation for mode 1, or a fixed animation for mode 2;
 * negative modes do nothing (FUN_000194ba). */
void sis_facing(struct sis_t789_rec *rec);

/* Marble capture: on level 4, let a catching marble take EVERY live
 * enemy record in reach. Mark each caught, refresh its animation, play
 * the capture sound, count the catch on the marble, and award score
 * index 0xE plus 500 points (FUN_0001924e).
 *
 * `struct sis_snatch` STOOD HERE and is gone. Its nine fields named
 * the display block, the level word, the enemy record table, the two
 * sound cells, the score-request flag and two award tables - and the
 * routine reaches all of those as immediates or map constants, with
 * the award tables belonging to sis_award and sis_accum rather than
 * to this scan. See slots.c for the instruction citations. */
void sis_snatch(struct sis_player_rec *rec);

/* Caught-by-enemy scan: on levels 1, 2, and 5, test the marble
 * against the four stride-$60 actor records (FUN_00014e92). A catch
 * copies the marble velocity into the record and parks the marble with
 * zeroed velocity; other levels return 5 and a fully dead table
 * returns 0.
 *
 * `struct sis_caught` STOOD HERE and is gone. Its `disp` was $400684 -
 * save_x, not a block base - which is exactly the false name
 * records.h's two-bases note warns about; slots.c names all five
 * display cells as fields now. */
int sis_caught(struct sis_player_rec *rec);

/* $1B12A's record-box tables and its box computer used to live here,
 * as `struct sis_hitbox` and sis_hitbox - a SECOND port of a routine
 * src/extents.c already had. They are gone: sis_extents reads its
 * tables through SIS_AT now, which is what the mem-relative spelling
 * was for, so one implementation serves a board and a host test and
 * there is nothing left to keep in step. Its contexts carry
 * `struct sis_ext_tables` instead. */


/* Record control tables: request long, counter byte, byte
 * queue, and the queue long table (FUN_00012f44). */
/* Record control: sub-op 0 plants the pointer and wakes the
 * record; sub-op 1 clears a request that names this record,
 * drops the counter, and unqueues unless exempt (FUN_00012f44).
 * Other sub-ops do nothing.
 *
 * THREE LONGS, WHICH IS THE ROM'S OWN SIGNATURE. The request
 * cell, the counter, the queue and its compare table were a
 * context of four and the base was a fifth argument; all five
 * are map cells read in place now, and the sub-op narrows from
 * its own low byte inside. That is what made the shim a jmp.
 *
 * THE RECORD IS TYPED. It took a `uint32_t rec` and reached six
 * fields as displacements off a `uint8_t *`; three of them (+$3A,
 * +$1E, +$1F) are declared on `sis_drive_rec` and nowhere else, so
 * the kind was never in doubt, only unstated. rom3_12f44 still takes
 * the ROM's raw register value and casts, which is the one place the
 * number is real. */
void sis_recctl(struct sis_drive_rec *rec, int32_t sub,
                const uint16_t *script);

/* Transition planter (FUN_00012DFA): for each level-table
 * entry straddling the class pair with no live record
 * holding its pointer, plant it through sub 0 (four
 * records through the rand-indexed sub-table when its
 * pointer is null), then unplant stale drive records
 * through sub 1. Every address is absolute. */

/* THE CLASS PAIR IS AN ARGUMENT, as it is for sis_marbplace and
 * sis_foeplace: $12DFE and $12E02 take it off the stack.
 *
 * THE TABLES ARE ARGUMENTS TOO, and there is no form without them. A
 * two-argument wrapper that supplied the generated tables was wrong for
 * the substituted build, whose spawn lists still name the ROM's own; the
 * caller picks, because only the caller knows which data is in play.
 *
 * `levels` is six lists, indexed by the level word. $12E0E spells that
 * index as `$1DEC0 + level * 4` and reads a long, which is what a
 * compiler emits for an array of pointers: the multiply is the
 * compiler's, not Atari's, and a new level is a new list rather than a
 * new address. `subs` is the four the random arm draws from.
 *
 * A FIXTURE PASSES ITS OWN, which is the point of the seam: the vectors
 * used to build these by writing big-endian longs over $1DEC0 in the
 * staged image, and can declare them now. */
/* THE 4 IS SIS_SCRIPT_SUBTAB_LEN spelled out, because this header
 * cannot include scriptdata.h (see the forward declarations at the
 * top). slots.c asserts the two agree, so changing the macro without
 * changing this line fails the build rather than silently reshaping
 * the parameter. */
void sis_transplant_from(int c1, int c2,
                         const struct sis_script_entry *const *levels,
                         const uint16_t *const (*subs)[4]);

/* The neighbour scan used to be ported a SECOND time here, as
 * sis_nearscan over a context struct. It is gone: sis_foe_overlap
 * above is the port, and it took sis_nearscan's arithmetic with it -
 * the unsigned compare the ROM makes, which the survivor had wrong.
 * tools/coverage.py fails on a routine two functions claim, which is
 * what found the pair. */

/* Pen triplet tables: map, column, row, word pairs, variant
 * words, and the output buffer (FUN_0001d06a). */
struct sis_emitpen {
    uint32_t map;
    uint32_t col;
    uint32_t row;
    uint32_t w0;
    uint32_t w1;
    uint32_t w2;
    uint32_t w3a;
    uint32_t w3b;
    uint32_t w3c;
    uint32_t welse;
    uint32_t w3e;
    uint32_t w3f;
    uint32_t buf;
};

/* Triplet emitter: expand a pen id into up to four pen
 * triplets through the code table (FUN_0001d06a). */
void sis_emitpen(int pen, const struct sis_emitpen *t);

/* Queue push: stage a byte at the cursor and advance it,
 * clamped at the cap (FUN_00026b66).
 *
 * NO `mem`: addresses are reached through SIS_AT, which is nothing on
 * a board. `qc` and `cap` stay, because the ROM has a SEPARATE
 * specialised routine per queue with the addresses as instruction
 * literals, where this port has one function and a context per queue -
 * $26B66's own pair is sis_dispq in the generated map. */
/* `v` is int32_t, not uint8_t, and that is a cycle decision rather
 * than a widening: this reads a byte off its own frame, so a caller
 * narrowing first spends 26 cycles masking bits nobody reads. */
void sis_qpush(uint32_t qc, uint32_t cap, int32_t v);

/* $26B66 specialized to its own queue: the cursor and cap it
 * carries as instruction literals, with only the value on the
 * stack (FUN_00026b66).
 *
 * A DELIBERATE SPLIT WITH sis_qpush, which is why coverage.py's
 * SHARED_OK names this routine. sis_qpush is the push the other
 * five call sites share and cannot be specialized - the board
 * wires two different queues through it - and this is the
 * routine Atari actually wrote. Both are honestly $26B66's
 * subject, the same way sis_16f6c and sis_paint_rows are
 * $16F6C's; the definition says what it buys. */
int32_t sis_26b66(int32_t v);

/* Publish quantize: split the published point into tile
 * indices and sub-tiles (FUN_0001bb50).
 *
 * NO ARGUMENTS, because the ROM has none: all seven cells are
 * instruction literals in the display block. */
void sis_pubsplit(void);

/* Publish record: publish a row record's tile pair, then quantize
 * (FUN_0001bb28). The block is the one display block, so `disp`
 * went with sis_pubsplit's.
 *
 * A ROW RECORD, and the offsets settle it: $1BB2C and $1BB3A read +$4
 * and +$5, which records.h names tile_x and tile_y on struct
 * sis_row_rec and asserts there. `mem` went with them. */
void sis_pubrec(const struct sis_row_rec *rec);

/* Publish request tables: display block, request longs,
 * height word, queue and award table, the p92 identity,
 * and the emitter tables (FUN_00013334). */
/* Publish request: stage the upload request for sequence
 * records, publish the point and order pair, then run the
 * pen emitter or the award push by flavor (FUN_00013334). */
void sis_pubreq(struct sis_drive_rec *slot);

/* Level-3 spawn tables: slot table, level tables, record
 * table, queue, display block, go flag, and RNG seed
 * (FUN_000186ac). Table longs are fixture-relative in
 * tests; the ROM holds absolute pointers. */
struct sis_spawn3 {
    uint32_t lvl;
    uint32_t slots;
    uint32_t nslots;
    uint32_t t6;
    uint32_t t7;
    uint32_t t8;
    uint32_t t9;
    uint32_t t11;
    uint32_t t9b;
    uint32_t rec;
    uint32_t q;
    uint32_t t1;
    /* `disp` stood here. sis_pubrec was its only reader and that
     * routine reaches the display block absolutely now. */
    uint32_t go;
    uint32_t go64;
    uint32_t rng;
};

/* Level-3 spawner: with a live marble-4/5 slot, build the
 * spawn records from the level tables; with none, tear
 * them down and unqueue (FUN_000186ac). Other levels do
 * nothing. */
/* `mem` IS GONE: all fifteen context fields hold absolute addresses
 * and the three callees already took no base. See slots.c. */
void sis_spawn3(const struct sis_spawn3 *t);

/* Spawn-record tables: box tables, byte queue, spawn records,
 * and the box pointer table (FUN_00018e6c).
 *
 * NO `scratch`, because $18E6C's box is a STACK LOCAL - fourteen
 * bytes of `link.w A6,-0xe`, which is a sis_extent_head exactly.
 * This carried an address for it and the one we invented, $400A00,
 * landed inside Atari's marble records at $4009A4; sis_spawnrec
 * declares the box now and sis_boxover takes a pointer. */
/* NO CONTEXT. struct sis_spawn held five addresses: three are
 * $18E6C's own operands - sis_dlist, sis_olist and sis_idmap -
 * and TWO WERE NEVER ADDRESSES, the queue and olist bounds the
 * ROM computes with `lea (0x1f,A2)` and `lea (0x1b2,A4)` off
 * bases it already holds. Carrying a derived bound as its own
 * field lets a caller set one without the other. See slots.c.
 *
 * `ext` rode here too, first as a `struct sis_hitbox` - a
 * second port of $1B12A - and then as struct sis_ext_tables. */

/* Spawn-record insert: build the box for a flavor and index,
 * then queue the spawn slot at the first overlapping or empty
 * entry (FUN_00018e6c). A full scan or a full table does
 * nothing. */
void sis_spawnrec(int a, int b);

/* Marble placer (FUN_00015a12): walk the level pointer
 * table at the level index; for each entry straddling the
 * class pair with no live holder, plant the free marble
 * slot (position, mode, publish, ground, scroll, spawn),
 * then kill-sweep the stale marble records. All addresses are
 * absolute addresses.
 *
 * `hi_addr` AND `lo_addr` ARE GONE, and the note that stood here - "the
 * publish cells hi/lo alias rsp g696/g698: stage them at the same
 * addresses" - was the whole argument against them. Two fields whose
 * documented contract is that a fixture must point them where another
 * context already points are two literals, $400696 and $400698, and
 * this routine already called three ports that read them that way. */
struct sis_marbplace {
    /* No `mem`: every address below is absolute. */
    uint32_t lvl_tab;
    uint32_t lvl_idx;
    uint32_t free_tab;
    uint32_t marb_base;
    const struct sis_respawn *rsp;
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
};

/* THE CLASS PAIR IS AN ARGUMENT, NOT WIRING. $15A12 reads it off
 * the stack - `move.b $1B(A7),D2` and `move.b $1F(A7),D3` - and
 * sis_17346 next door already takes it this way. c1 takes the range
 * test against the entry's span bytes and c2 the equality test. */
void sis_marbplace(int c1, int c2, const struct sis_marbplace *t);

/* Tilt: add slope velocity from the support flags through
 * the order table at sis_tilttab, keyed by the 0x69F/0x6A1
 * sub-tiles (FUN_0001706c). The display block carries the
 * flags, sub-tiles, and heights at 0x66A-relative offsets.
 * TAKES ONLY THE SLOT, which is all the ROM passes: both
 * addresses are instruction literals there and map cells
 * here, so a caller has nothing left to supply. */
void sis_tilt(struct sis_rec_head *slot);

/* Hole-trigger context: display-global block base, level
 * byte, hole-record table base, and the sound disable and
 * latch (FUN_00019d94). Records have stride 0x38. */
/* Hole trigger: on level 4, capture the marble in EVERY live
 * untriggered type-$0F record whose box holds the fine position,
 * stamping the record and reclassing the marble with the capture
 * sound (FUN_00019d94).
 *
 * `struct sis_holes` STOOD HERE and is gone. All six fields were
 * constants the routine reaches itself: the level word and the array
 * base are immediates at $19D9E and $19DA8, the display pair is
 * compared absolutely four times, and the sound seam is a map cell. */
void sis_holes(struct sis_player_rec *rec);

/* Level-entry slot setup (FUN_000259b4): for every live slot,
 * derive the position from the level table, publish, ground,
 * clear the work fields, rebuild the windrose, scroll, orient,
 * gate, spawn the object record, and set the mode flags from
 * state. Every address below is absolute. */
struct sis_setup {
    /* No `mem`: the slot array, the position table and the two words
     * are all reached through SIS_AT. */
    uint32_t slot_base;
    uint32_t pos_base;
    uint32_t state_addr;
    uint32_t count_addr;
    const int8_t *d4;
    const int8_t *d5;
    /* `sst` was here too, for the one sis_gate call below, and `pst`,
     * `wt`, `scroll_ref`, `hi_addr` and `lo_addr` have followed it. The
     * first three went with the four retired physics ports - $259B4
     * calls $1BAB2, $1CC62 and $1B9CC, and the substituted versions
     * take a record and read every cell themselves - and the tile pair
     * is $400698 and $400696, written as instruction literals at
     * $25A3A and $25A40, which diff_259b4.rhai has said all along. */
    const struct sis_sight *sight;
    struct sis_extent_head *slots;
    uint8_t *list;
    const struct sis_ext_tables *ext;
};

void sis_setup(struct sis_setup *t);

/* Display-arm record reset (FUN_00010392): clear each arm
 * record's +0x18 status byte and stamp its index at +0x19,
 * across the six arrays $26F3E dispatches through. Field names
 * follow sis_btables for the same tables. The strides and
 * counts live in the routine - they are the ROM's, not the
 * caller's - and each base is an absolute address in mem, the
 * cartridge values being $4019F8, $401890, $401482, $401302,
 * $4009A4 and $400A9C. */
/* NO CONTEXT. struct sis_armreset held the six array bases and every
 * one is a `movea.l #literal,A1` in the routine, so there was nothing
 * for a caller to choose. Its field names were worse than useless:
 * f0ba, f096, f07a, f006, effe and f016 are the ROM addresses of the
 * extent POINTER tables, and these six are the work-RAM RECORDS those
 * tables point at - six names for the wrong addresses. slots.c names
 * them for the record type each array holds. */
void sis_armreset(void);

#endif
