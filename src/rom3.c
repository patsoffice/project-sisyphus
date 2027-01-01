/* Shims that let the genuine ROM call our ports.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Built into the ROM3 window at $30000 by rom3.ld, never into the
 * cartridge image. A patched call site in the Atari ROM reaches one
 * of these instead of its own routine, so the real game drives our
 * code with its real inputs in its real order - see rom3.ld for why
 * that is worth having.
 *
 * NO ASSEMBLY NEEDED, which is the pleasant part. The ROM calls these
 * routines with their arguments as longs on the stack and takes the
 * answer in D0, and that is exactly the m68k C convention: a function
 * of one int32_t reads it from 4(sp) and returns in D0 without a shim
 * instruction being written. Register preservation comes free the same
 * way: the ABI's callee-saved set, d2-d7/a2-a6, is a superset of what
 * the ROM's own routines keep.
 *
 * FOUR SHIMS. The 111 that were here moved to old-ports/rom3.c with
 * the routines they entered, because a shim is per-routine content and
 * belongs with its routine. $259B4 was written back first, then the
 * height field's $1BAB2, $1BB50 and $1CABA, and everything the ROM does
 * not substitute still runs Atari's own code.
 *
 * A RETURNING ROUTINE brings three things: the routine itself in src/,
 * its shim here, and its row in the oracle table. It is written from
 * Ghidra and the map, never by editing the copy in old-ports/ - see
 * AGENTS.md, "old-ports (this repo's own transcription)", for why that
 * rule is the one the rest depends on and for the shapes that arrive
 * when it is broken.
 */

#include "blank.h"
#include "mathops.h"
#include "diag.h"
#include "selftest.h"
#include "slapstic.h"
#include "sysctl.h"
#include "boot.h"
#include "heightfield.h"
#include "proximity.h"
#include "proxwalk.h"
#include "credits.h"
#include "gameover.h"
#include "gamestate.h"
#include "playerstate.h"
#include "region.h"
#include "tilt.h"
#include "framescroll.h"
#include "roll.h"
#include "initials.h"
#include "roundover.h"
#include "round.h"
#include "setup.h"
#include "sight.h"
#include "acid.h"
#include "hud.h"
#include "actor.h"
#include "anim.h"
#include "attract.h"
#include "enemy.h"
#include "birds.h"
#include "bump.h"
#include "marble.h"
#include "display_list.h"
#include "display_mob.h"
#include "display_alpha.h"
#include "display_tiles.h"
#include "tile.h"
#include "upload.h"
#include "text.h"
#include "orient.h"
#include "screenpos.h"
#include "drive.h"
#include "attractseq.h"
#include "drivetab.h"
#include "script.h"
#include "palette.h"
#include "rlink.h"
#include "sequence.h"
#include "speed.h"
#include "pace.h"
#include "rng.h"
#include "score.h"
#include "scroll.h"
#include "mini.h"
#include "sndcue.h"
#include "spawnpoint.h"
#include "input.h"
#include "coinage.h"
#include "countdown.h"
#include "tsearch.h"
#include "trackball.h"

/* The linker script's ENTRY, which this image has no use for: nothing
 * starts here, every shim is called from outside. It is first so that
 * a stray jump to the window's base lands on an rts rather than in the
 * middle of a shim. The patcher reads each shim's address out of the
 * ELF rather than assuming $30000, so nothing depends on which symbol
 * leads.
 *
 * `_rom3_entry` is a reserved identifier and named that way because it
 * is what the linker script reaches rather than C, the same reason
 * crt0.S has _cart_entry. The rule is right in general and wrong for
 * an entry point, so it is suppressed here and nowhere else. */
/* NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
void _rom3_entry(void);

/* NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
__attribute__((section(".rom3_shim"))) void _rom3_entry(void)
{
}

/* $259B4: the slot setup. THE EMPTIEST KIND OF SHIM, because the
 * routine takes what the ROM's own entry takes, which is nothing. There
 * is no context to supply, no base to fill and no argument to reorder:
 * the ROM's two call sites at $1063E and $10EEA push nothing, and
 * `sis_setup()` reads the same globals $259B4 reads.
 *
 * That is what a correct arity buys. Every shim that marshalled a
 * context struct was supplying addresses the ROM never passed, and the
 * work of removing those was the work of getting here. */
void rom3_259b4(void);

__attribute__((section(".rom3_shim"))) void rom3_259b4(void)
{
    sis_setup();
}

/* $1BAB2: the height query's cache check. ALSO EMPTY, but for the other
 * reason: the routine takes one argument and so does the ROM's entry,
 * in the same place. The m68k ABI reads a pointer argument from 4(sp)
 * and that is where the ROM's callers push the record, so the shim is a
 * forwarding call and the compiler emits no marshalling.
 *
 * The parameter is typed for the player record because that is the one
 * record kind this port declares. The ROM's five callers push five
 * kinds, all of which agree at the +$C, +$10 and +$14 the routine
 * reads, so the type is narrower than the call site and a second kind
 * arriving here needs its own look rather than a cast. */
void rom3_1bab2(const struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1bab2(const struct sis_player_rec *rec)
{
    sis_query_point(rec);
}

/* $1BB08: the same head pointer as $1BAB2, arriving at $4(SP) rather
 * than $C(SP) because this entry pushes nothing before reading it. */
void rom3_1bb08(const struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1bb08(const struct sis_player_rec *rec)
{
    sis_publish_point(rec);
}

/* $25B40: the slot record, at $C(SP) because the entry saves D2 and D3
 * with `movem.l` before reading it. The two tables the body walks are
 * not on the frame: $25B52 and $25B66 load their addresses as
 * immediates, so this shim passes what the ROM passes, one pointer. */
void rom3_25b40(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_25b40(struct sis_player_rec *rec)
{
    sis_rose_seed(rec);
}

/* $1B12A: one display-list entry pointer at $4(SP). Its callers are
 * $18E6C, which is substituted and reaches the port directly, and
 * $1A318, which is Atari's and still enters through here. */
void rom3_1b12a(struct sis_mob *e);

__attribute__((section(".rom3_shim"))) void
rom3_1b12a(struct sis_mob *e)
{
    sis_mob_box(e);
}

/* $1C61E: one pushed long at $4(SP) whose low word is the value.
 *
 * NEITHER CALL SITE REACHES THIS ANY MORE. Both, $1C125 and $1C3AF, are
 * inside $1C014, and that routine is substituted now: its entry patch
 * sends the caller to rom3_1c014, our copy calls sis_sqrt directly, and
 * Atari's two `jsr`s never execute. The shim stays because the patched
 * operands still point at it and because a routine's own entry is what
 * check-cycles-planted plants - but it is entered zero times in play,
 * which is why the row watches sis_sqrt rather than this. */
int32_t rom3_1c61e(int32_t x);

__attribute__((section(".rom3_shim"))) int32_t
rom3_1c61e(int32_t x)
{
    return sis_sqrt(x);
}

/* $1C014: a record pointer at $4(SP), nothing returned. Six call sites
 * across three callers, one of which ($259B4) is our own sis_setup_level
 * and reaches the port as an ordinary C call rather than through here. */
void rom3_1c014(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1c014(struct sis_player_rec *rec)
{
    sis_orient(rec);
}

/* $1BB28: a type $29 enemy pointer at $4(SP), nothing returned. ONE call
 * site, $1878C inside $186AC's fill loop, which runs it 36 times - once
 * per enemy - so one patched operand carries every entry. */
void rom3_1bb28(const struct sis_enemy_rec *enemy);

__attribute__((section(".rom3_shim"))) void
rom3_1bb28(const struct sis_enemy_rec *enemy)
{
    sis_publish_enemy(enemy);
}

/* $264AA, THE SIGHT BUILDER: a record pointer and a mode, both pushed
 * longs, nothing returned. THREE call sites and all three are Atari's,
 * which is as much traffic as any entry here carries.
 *
 * THE MODE ARRIVES AS A LONG and the routine compares it as a word, so
 * the narrowing happens here rather than inside: $264B6 reads $E(A6),
 * the low half of the pushed long.
 *
 * THE RECORD IS ONE OF THREE TYPES and the mode is what says which, so
 * the parameter is the prefix all three share. $1281C passes a player
 * slot with a boolean mode, $150D0 an actor record with mode 2, and
 * $19E42 a type-$0F record with mode 3. */
void rom3_264aa(struct sis_mob_head *rec, int32_t mode);
void rom3_177f8(int32_t row, int32_t col, int32_t dir);
void rom3_28ca6(void);
void rom3_2893c(void);
void rom3_150d0(struct sis_actor_rec *rec);
void rom3_18cd2(int32_t count, int32_t kind);
void rom3_26cfa(void);
void rom3_28dea(void);
void rom3_28608(struct sis_player_rec *rec, int32_t delta);
void rom3_285b0(struct sis_player_rec *rec, int32_t award);
void rom3_28624(void);
void rom3_283c2(void);
void rom3_286ee(const struct sis_timer *t, int32_t slot);
void rom3_1344c(void);
void rom3_16f6c(void);
void rom3_1a668(uint32_t dest, uint32_t bits, uint32_t pen);
int32_t rom3_175c8(struct sis_player_rec *rec);
void rom3_19a40(void);
void rom3_19e42(struct sis_bird_rec *rec);
void rom3_19baa(void);
void rom3_186ac(void);
void rom3_15a12(int32_t from, int32_t to);
void rom3_25fc2(struct sis_player_rec *rec);
void rom3_14966(struct sis_actor_rec *rec);
void rom3_1493c(void);
void rom3_15884(void);
int32_t rom3_158ac(int32_t cue);
void rom3_288f8(void);
void rom3_12f44(struct sis_drive_rec *rec, int32_t op, int32_t arg);
void rom3_12896(struct sis_drive_rec *rec);
void rom3_1924e(struct sis_player_rec *rec);
int32_t rom3_1881c(struct sis_player_rec *rec);
uint32_t rom3_1599a(void);
int32_t rom3_159d8(const struct sis_marble_spawn *entry);
void rom3_15bd0(struct sis_marble_rec *rec, int32_t players, int32_t kill);
void rom3_18f46(int32_t type, int32_t index);
void rom3_17934(const struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_264aa(struct sis_mob_head *rec, int32_t mode)
{
    sis_sight(rec, (int16_t)mode);
}

/* $177F8. NO ATARI CALLER REACHES THIS ENTRY: both call sites are in
 * $264AA, which is ours, and sis_sight calls the port directly. The
 * patch is registered anyway, because being in the substituted set is
 * what lets check-effects and check-cycles plant a call and compare
 * this routine against Atari's at all. */
__attribute__((section(".rom3_shim"))) void
rom3_177f8(int32_t row, int32_t col, int32_t dir)
{
    sis_height(row, col, dir);
}

/* $28CA6. */
__attribute__((section(".rom3_shim"))) void
rom3_28ca6(void)
{
    sis_mob_reset();
}

/* $2893C. */
__attribute__((section(".rom3_shim"))) void
rom3_2893c(void)
{
    sis_switch_sample();
}

/* $150D0. */
__attribute__((section(".rom3_shim"))) void
rom3_150d0(struct sis_actor_rec *rec)
{
    sis_actor_sight(rec);
}

/* $18CD2. */
__attribute__((section(".rom3_shim"))) void
rom3_18cd2(int32_t count, int32_t kind)
{
    sis_attract_spawn(count, kind);
}

/* $26CFA. */
__attribute__((section(".rom3_shim"))) void
rom3_26cfa(void)
{
    sis_attract_palettes();
}

/* $28DEA. */
__attribute__((section(".rom3_shim"))) void
rom3_28dea(void)
{
    sis_frame_wait();
}

/* $28608. */
__attribute__((section(".rom3_shim"))) void
rom3_28608(struct sis_player_rec *rec, int32_t delta)
{
    sis_score_add(rec, delta);
}

/* $285B0. */
__attribute__((section(".rom3_shim"))) void
rom3_285b0(struct sis_player_rec *rec, int32_t award)
{
    sis_award(rec, award);
}

/* $28624. */
__attribute__((section(".rom3_shim"))) void
rom3_28624(void)
{
    sis_score_upload();
}

/* $283C2. */
__attribute__((section(".rom3_shim"))) void
rom3_283c2(void)
{
    sis_border_draw();
}

/* $286EE. */
__attribute__((section(".rom3_shim"))) void
rom3_286ee(const struct sis_timer *t, int32_t slot)
{
    sis_timer_show(t, slot);
}

/* $1344C. */
__attribute__((section(".rom3_shim"))) void
rom3_1344c(void)
{
    sis_upload();
}

/* $16F6C. */
__attribute__((section(".rom3_shim"))) void
rom3_16f6c(void)
{
    sis_paint_rows();
}

/* $1A668: three longs at $28(SP) past the nine registers it saves. */
__attribute__((section(".rom3_shim"))) void
rom3_1a668(uint32_t dest, uint32_t bits, uint32_t pen)
{
    sis_decode_tile(dest, bits, pen);
}

/* $28E3C, $28F28 and $28F62: the number printer and the two routines
 * only it calls. Six longs at $4(SP) for the first, two for the second,
 * three for the third; every call site of all three is direct. The
 * upload above is the only caller inside our tree, so the entry patches
 * are what reach the coin and credit text that is still Atari's. */
void rom3_28e3c(int32_t value, int32_t flags, int32_t col, int32_t row,
                int32_t width, int32_t mode);
void rom3_28f28(uint32_t buf, int32_t limit);
void rom3_28f62(int32_t col, int32_t row, int32_t mode);

__attribute__((section(".rom3_shim"))) void
rom3_28e3c(int32_t value, int32_t flags, int32_t col, int32_t row,
           int32_t width, int32_t mode)
{
    sis_num_print(value, flags, col, row, width, mode);
}

__attribute__((section(".rom3_shim"))) void
rom3_28f28(uint32_t buf, int32_t limit)
{
    sis_num_trim(buf, limit);
}

__attribute__((section(".rom3_shim"))) void
rom3_28f62(int32_t col, int32_t row, int32_t mode)
{
    sis_num_place(col, row, mode);
}

/* $175C8. */
__attribute__((section(".rom3_shim"))) int32_t
rom3_175c8(struct sis_player_rec *rec)
{
    return sis_acid_touch(rec);
}

/* $19A40. */
__attribute__((section(".rom3_shim"))) void
rom3_19a40(void)
{
    sis_bird_spawn();
}

/* $19E42. */
__attribute__((section(".rom3_shim"))) void
rom3_19e42(struct sis_bird_rec *rec)
{
    sis_bird_project(rec);
}

/* $19BAA. */
__attribute__((section(".rom3_shim"))) void
rom3_19baa(void)
{
    sis_bird_tick();
}

/* $186AC. */
__attribute__((section(".rom3_shim"))) void
rom3_186ac(void)
{
    sis_enemy_arm();
}

/* $15A12: two longs at $4(SP) and $8(SP), each read as a byte. */
__attribute__((section(".rom3_shim"))) void
rom3_15a12(int32_t from, int32_t to)
{
    sis_marble_spawn(from, to);
}

/* $25FC2: one record pointer at $4(SP). Five call sites. */
__attribute__((section(".rom3_shim"))) void
rom3_25fc2(struct sis_player_rec *rec)
{
    sis_anim_step(rec);
}

/* $14966: one actor record at $4(SP). */
__attribute__((section(".rom3_shim"))) void
rom3_14966(struct sis_actor_rec *rec)
{
    sis_actor_tick(rec);
}

/* $1493C: no arguments. Its one call site is the per-frame dispatch at
 * $10FE6, and the $14966 it walks is ours, so this closes that call
 * rather than leaving the driver to re-enter the ROM four times. */
__attribute__((section(".rom3_shim"))) void
rom3_1493c(void)
{
    sis_actor_tick_all();
}

/* $18F46: two longs read as bytes, the type and the index. Ten call
 * sites. */
__attribute__((section(".rom3_shim"))) void
rom3_18f46(int32_t type, int32_t index)
{
    sis_mob_remove(type, index);
}

/* $15BD0: a marble record at $10(SP) and two flags, each the low byte
 * of a long. Seven call sites. */
__attribute__((section(".rom3_shim"))) void
rom3_15bd0(struct sis_marble_rec *rec, int32_t players, int32_t kill)
{
    sis_marble_despawn(rec, players, kill);
}

/* $159D8: one long at $8(SP), the spawn entry, and a 0 or 1 answer.
 * Its one call site is $15A4A inside $15A12, which is ours, so this is
 * the entry patch and nothing else - the same standing as $14C0C
 * below, and the reason it can take our own entry type. */
__attribute__((section(".rom3_shim"))) int32_t
rom3_159d8(const struct sis_marble_spawn *entry)
{
    return sis_marble_path_taken(entry);
}

/* $1599A: no arguments, and the answer is a record address or -1. One
 * call site, in $15A3C. */
__attribute__((section(".rom3_shim"))) uint32_t
rom3_1599a(void)
{
    return sis_marble_free();
}

/* $15884: no arguments. Eighteen call sites, so the entry patch is what
 * carries most of them. */
__attribute__((section(".rom3_shim"))) void
rom3_15884(void)
{
    sis_15884();
}

/* $13A98'S SHIM IS IN src/rom3asm.S, and that file says why. The short
 * of it: the routine answers in the LOW WORD of D0 and leaves the high
 * word as the caller left it, $19664 tests the whole long, and no C
 * declaration can describe a return value that is half the caller's own
 * register. The C shim that used to sit here read
 *
 *     return sis_rand(bound);
 *
 * and was right about every bit the answer occupies. */

/* $158AC: one long at $4(SP), of which the routine reads the last byte.
 * THIRTY-FOUR ROM ROUTINES RAISE SOUND through here, which is more call
 * sites than any other entry patch carries. */
__attribute__((section(".rom3_shim"))) int32_t
rom3_158ac(int32_t cue)
{
    return sis_sound_request(cue);
}

/* $288F8. */
__attribute__((section(".rom3_shim"))) void
rom3_288f8(void)
{
    sis_288f8();
}

/* $1881C: one player record at $4(SP), answering 0 or 1. ONE call site,
 * in $121B8, four instructions before the one $1924E takes. */
__attribute__((section(".rom3_shim"))) int32_t
rom3_1881c(struct sis_player_rec *rec)
{
    return sis_enemy_land(rec);
}

/* $1924E: one player record at $4(SP). ONE call site, in $121B8, which
 * is the marble's own update: the entry is live wherever that is. */
__attribute__((section(".rom3_shim"))) void
rom3_1924e(struct sis_player_rec *rec)
{
    sis_mini_squash(rec);
}

/* $12F44: a drive record at $4(SP), then the sub-op and its long. SIX
 * call sites, every one of them passing a literal sub-op. */
__attribute__((section(".rom3_shim"))) void
rom3_12f44(struct sis_drive_rec *rec, int32_t op, int32_t arg)
{
    sis_drive_op(rec, op, arg);
}

/* $12896: a drive record at $4(SP). EIGHT CALL SITES AND FOUR OF THEM
 * COMPUTED, $13068 reaching it through the jump table its modes dispatch
 * from, so the entry patch is what carries those four rather than an
 * operand rewrite. */
__attribute__((section(".rom3_shim"))) void
rom3_12896(struct sis_drive_rec *rec)
{
    sis_script_run(rec);
}

/* $17934: one slot record at $4(SP). One call site, in $251DE. */
__attribute__((section(".rom3_shim"))) void
rom3_17934(const struct sis_player_rec *rec)
{
    sis_respawn_pick(rec);
}

/* $13966: one record pointer at $14(SP), nothing returned. TWO call
 * sites, $1365C and $25968, and only the second is ours, so this entry
 * carries Atari's own caller. */
void rom3_13966(const struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_13966(const struct sis_player_rec *rec)
{
    sis_region_entered(rec);
}

/* $17CB8: a record pointer and three more longs, answering which array
 * was hit. FIVE call sites, four of them Atari's, so this entry carries
 * real traffic rather than existing for the reference image. */
int32_t rom3_17cb8(const struct sis_player_rec *self, int32_t x, int32_t y,
                   int32_t radius);

__attribute__((section(".rom3_shim"))) int32_t
rom3_17cb8(const struct sis_player_rec *self, int32_t x, int32_t y,
           int32_t radius)
{
    return sis_prox(self, x, y, radius);
}

/* $2637A: a record pointer at $8(A6) under its own link, nothing
 * returned. ONE call site, $2644E in $262B2, and that routine is ours
 * too, so this entry exists for Atari's image rather than for traffic. */
void rom3_2637a(const struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_2637a(const struct sis_player_rec *rec)
{
    sis_rnear(rec);
}

/* $262B2: a record pointer at $4(SP), nothing returned. ONE call site,
 * $25922 in $2591A, and that routine is ours, so in ROM3 the caller
 * reaches sis_rfind directly and this entry is left for Atari's own
 * image to resolve against. */
void rom3_262b2(const struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_262b2(const struct sis_player_rec *rec)
{
    sis_rfind(rec);
}

/* $2591A: a record pointer at $4(SP), nothing returned. ONE call site,
 * $25C34 in $25BAE's sub-op 4 arm, and it is entirely Atari's - nothing
 * we own calls this, so every entry comes through here. */
void rom3_2591a(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_2591a(struct sis_player_rec *rec)
{
    sis_rsetup(rec);
}

/* $25BAE: a record pointer at $4(SP) and a long at $8(SP) whose LOW
 * BYTE is the sub-op. Fourteen call sites plus one `movea`, so like
 * $1B9CC below this one keeps its entry JMP for the reference
 * substitute.py cannot rewrite. */
void rom3_25bae(struct sis_player_rec *rec, int32_t subop);

__attribute__((section(".rom3_shim"))) void
rom3_25bae(struct sis_player_rec *rec, int32_t subop)
{
    sis_rspawn(rec, subop);
}

/* $194BA: one mini record at $4(SP). Five call sites, four of them in
 * the two tickers and one in $1924E, which is ours: that one is a
 * direct C call now and the entry JMP is for the other four. */
void rom3_194ba(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_194ba(struct sis_mini_rec *rec)
{
    sis_mini_anim(rec);
}

/* $1960E: one mini record at $4(SP). ONE CALL SITE, $194E8, which is now
 * our own dispatch and reaches the port as a C call; the entry patch is
 * for nothing but completeness. src/mini.c says why the two had to be
 * substituted together. */
void rom3_1960e(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1960e(struct sis_mini_rec *rec)
{
    sis_mini_mode0(rec);
}

/* $1953E: one mini record at $4(SP). Two call sites, $194F0 and $194FC,
 * both inside our own dispatch, so this patch is for completeness. */
void rom3_1953e(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1953e(struct sis_mini_rec *rec)
{
    sis_mini_face(rec);
}

/* $15FE6: two player records at $10(SP) and $14(SP) in the ROM, which
 * pushes three registers. Its two call sites are $1577C inside our own
 * $15670 and $15EB6 inside $15E24, which is Atari's, so the entry patch
 * is what carries the second one. */
int32_t rom3_15fe6(const struct sis_player_rec *a,
                   const struct sis_player_rec *b);

__attribute__((section(".rom3_shim"))) int32_t
rom3_15fe6(const struct sis_player_rec *a, const struct sis_player_rec *b)
{
    return sis_player_ahead(a, b);
}

/* $14C0C: one list entry at $8(SP) in the ROM, which pushes D2 alone.
 * Its one call site is $14C80 inside $14C46, which is ours, so this is
 * the entry patch and nothing else. */
int32_t rom3_14c0c(const struct sis_actor_spawn *entry);

__attribute__((section(".rom3_shim"))) int32_t
rom3_14c0c(const struct sis_actor_spawn *entry)
{
    return sis_actor_held(entry);
}

/* $1C676: no arguments and nothing returned, every address being a
 * literal in the routine itself. */
void rom3_1c676(void);

__attribute__((section(".rom3_shim"))) void rom3_1c676(void)
{
    sis_support_scan();
}

/* $121B8: one long, the record. THE OTHER FOUR CALL SITES ARE
 * COMPUTED - $253EC loads the address into A4 and does `jsr (A4)` at
 * four places - so substitute.py rewrites the one direct operand in
 * $158F6 and those four arrive through this entry patch instead. That
 * is what `candidates` means by PARTIAL on this routine, and it is
 * also why the port has to be right for a player slot and not only
 * for the two marble records. */
/* $11452: no arguments. */
void rom3_11452(void);

__attribute__((section(".rom3_shim"))) void rom3_11452(void)
{
    sis_attract_step();
}

/* $15DB6: one record long at $4(SP). */
void rom3_15db6(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_15db6(int32_t rec)
{
    sis_path_arrive(SIS_AS(struct sis_marble_rec, rec));
}

/* $15D10: one record long at $4(SP). Its shim stays live where
 * rom3_15db6's caller does not reach it, because $160D4 is Atari's
 * still and calls the patched entry. */
void rom3_15d10(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_15d10(int32_t rec)
{
    sis_nearest(SIS_AS(struct sis_marble_rec, rec));
}

/* $160D4: one record long at $4(SP). Dead by construction - all five
 * call sites are C now - and emitted anyway so the entry carries its
 * JMP, which is what lets diff_160d4 and the planted cost row reach our
 * sis_nearest from Atari's own body. */
void rom3_160d4(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_160d4(int32_t rec)
{
    sis_retarget(SIS_AS(struct sis_marble_rec, rec));
}

/* $1725A: one record long at $4(SP). The walk above it reaches
 * sis_acid_step as a C call, so this entry is for the instruments that
 * plant it - the acid pools are idle through all of attract, and both
 * of its rows drive the all-levels recording instead. */
void rom3_1725a(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_1725a(int32_t rec)
{
    sis_acid_step(SIS_AS(struct sis_acid_rec, rec));
}

/* $1778E: one record long at $4(SP). Reached from sis_acid_step as a C
 * call, so like $1725A's this entry exists for the instruments. */
void rom3_1778e(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_1778e(int32_t rec)
{
    sis_project(SIS_AS(struct sis_acid_rec, rec));
}

/* $1D1EC: one record long at $4(SP), reached from sis_acid_step as a C
 * call, so this entry is for the instruments. */
void rom3_1d1ec(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_1d1ec(int32_t rec)
{
    sis_acid_walk(SIS_AS(struct sis_acid_rec, rec));
}

/* $1D242: one record long at $4(SP). The last link of the acid chain,
 * reached from sis_acid_walk as a C call, so this entry is for the
 * instruments. */
void rom3_1d242(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_1d242(int32_t rec)
{
    sis_acid_move(SIS_AS(struct sis_acid_rec, rec));
}

/* $12886: one record long at $4(SP). sis_roll_frame is ours and calls
 * sis_swap_vel directly, so this entry exists for the instruments and
 * for any caller still on Atari's side. */
void rom3_12886(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_12886(int32_t rec)
{
    sis_swap_vel(SIS_AS(struct sis_player_rec, rec));
}

/* $1286E: one record long at $4(SP), the same shape as $12886 above.
 * NOTHING IN ATARI'S PROGRAM CALLS IT, so this entry exists only so
 * diff_1286e has something to plant on the ported leg. */
void rom3_1286e(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_1286e(int32_t rec)
{
    sis_turn_vel(SIS_AS(struct sis_player_rec, rec));
}

/* $28FDE: two longs, read as their low words. Its only call site is
 * inside $28E00, which nothing reaches, so this entry is here for
 * diff_28fde to plant and for the instruments. */
void rom3_28fde(int32_t col, int32_t row);

__attribute__((section(".rom3_shim"))) void rom3_28fde(int32_t col,
                                                       int32_t row)
{
    sis_blit_at(col, row);
}

/* $160F6: two longs, the slot and the ground height. */
void rom3_160f6(int32_t slot, int32_t ground);

__attribute__((section(".rom3_shim"))) void rom3_160f6(int32_t slot,
                                                       int32_t ground)
{
    sis_support(SIS_AS(struct sis_player_rec, slot), ground);
}

/* $28468: no arguments; the answer is a flag word the BIOS inverts.
 * Reached through slot $10042, which the BIOS calls unguarded. */
int32_t rom3_28468(void);

__attribute__((section(".rom3_shim"))) int32_t rom3_28468(void)
{
    return sis_diag_input();
}

/* $19FF4: no arguments and no answer, reached through slot $10036. */
void rom3_19ff4(void);

__attribute__((section(".rom3_shim"))) void rom3_19ff4(void)
{
    sis_obscure_screen();
}

/* $1A286: no arguments and no answer. Atari reaches it through
 * cartridge slot $1003C; substitute.py rewrites that operand along
 * with the entry, so the BIOS lands here. */
void rom3_1a286(void);

__attribute__((section(".rom3_shim"))) void rom3_1a286(void)
{
    sis_paltest_screen();
}

/* $28E00: four longs, the first read whole and the other three as
 * their low words. Nothing in Atari's program reaches it, so this
 * entry is for diff_28e00 to plant. */
void rom3_28e00(int32_t value, int32_t width, int32_t col, int32_t row);

__attribute__((section(".rom3_shim"))) void rom3_28e00(int32_t value,
                                                       int32_t width,
                                                       int32_t col,
                                                       int32_t row)
{
    sis_hex_place(value, width, col, row);
}

/* $12186: no arguments. The level teardown in src/gamestate.c is ours
 * and calls sis_tiles_clear_cols directly, so this entry is for the
 * instruments. */
void rom3_12186(void);

__attribute__((section(".rom3_shim"))) void rom3_12186(void)
{
    sis_tiles_clear_cols();
}

/* $1605C: one record long at $4(SP). sis_chase_mode is ours and calls
 * sis_mode_dispatch directly, so this entry is for the instruments. */
void rom3_1605c(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_1605c(int32_t rec)
{
    sis_mode_dispatch(SIS_AS(struct sis_marble_rec, rec));
}

/* $180BE: no arguments. sis_roll_accel is ours and calls
 * sis_effort_pick directly, so this entry is for the instruments. */
void rom3_180be(void);

__attribute__((section(".rom3_shim"))) void rom3_180be(void)
{
    sis_effort_pick();
}

/* $18DCA: no arguments. The vblank service in src/pace.c is ours and
 * calls sis_attract_advance directly, so this entry is for the
 * instruments. */
void rom3_18dca(void);

__attribute__((section(".rom3_shim"))) void rom3_18dca(void)
{
    sis_attract_advance();
}

/* $17044: no arguments. sis_attract_step is ours and calls
 * sis_title_stamp directly, so this entry is for the instruments. */
void rom3_17044(void);

__attribute__((section(".rom3_shim"))) void rom3_17044(void)
{
    sis_title_stamp();
}

/* $1730C: one pointer. $17346 is still Atari's, so the entry patch
 * is the only way in and there is no call site to rewrite. */
int32_t rom3_1730c(int32_t ent);

__attribute__((section(".rom3_shim"))) int32_t rom3_1730c(int32_t ent)
{
    return sis_acidheld(SIS_AS_CONST(struct sis_spawn_entry, ent));
}

/* $172C2: no arguments, and $17346 is still Atari's, so the entry
 * patch is the only way in. */
int32_t rom3_172c2(void);

__attribute__((section(".rom3_shim"))) int32_t rom3_172c2(void)
{
    return sis_acidfree();
}

/* $17346: two longs, no answer. src/scroll.c's crossing is ours and
 * calls sis_acid_cross directly, so this entry is for Atari's own
 * callers of the address. */
void rom3_17346(int32_t from, int32_t to);

__attribute__((section(".rom3_shim"))) void rom3_17346(int32_t from,
                                                       int32_t to)
{
    sis_acid_cross(from, to);
}

/* $26D8A: no arguments. src/pace.c's vblank service is ours and
 * calls sis_yscroll_pub directly, so this entry is for the
 * instruments. */
void rom3_26d8a(void);

__attribute__((section(".rom3_shim"))) void rom3_26d8a(void)
{
    sis_yscroll_pub();
}

/* $15C46: the record in A1 off the stack, answering an index. */
int32_t rom3_15c46(const struct sis_marble_rec *rec);

__attribute__((section(".rom3_shim"))) int32_t rom3_15c46(
    const struct sis_marble_rec *rec)
{
    return sis_waypick(rec);
}

/* $28972: no arguments. */
void rom3_28972(void);

__attribute__((section(".rom3_shim"))) void rom3_28972(void)
{
    sis_service_poll();
}

/* $13D38: the same shape as $13ADE below. */
int32_t rom3_13d38(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) int32_t rom3_13d38(
    struct sis_player_rec *rec)
{
    return sis_trail_step(rec);
}

/* $13ADE: the record off the stack, answering 0 or 1. */
int32_t rom3_13ade(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) int32_t rom3_13ade(
    struct sis_player_rec *rec)
{
    return sis_ring_step(rec);
}

/* $286B0, the string printer. The long Atari's code pushes IS a
 * pointer to a pointer, so the shim names it as one rather than taking
 * an address and casting: four bytes either way on the 68010. */
void rom3_286b0(const char *const *table, int32_t col, int32_t row,
                int32_t mode);

__attribute__((section(".rom3_shim")))
void rom3_286b0(const char *const *table, int32_t col, int32_t row,
                int32_t mode)
{
    sis_print_string(table, col, row, mode);
}

/* $132E0, the frame-cursor step. */
int32_t rom3_132e0(struct sis_drive_rec *rec);

__attribute__((section(".rom3_shim")))
int32_t rom3_132e0(struct sis_drive_rec *rec)
{
    return sis_drive_advance(rec);
}

/* $1010A and $10110, the interrupt bracket: no arguments, no answer,
 * and the whole effect is on a register C cannot name. */
void rom3_1010a(void);
void rom3_10110(void);

__attribute__((section(".rom3_shim"))) void rom3_1010a(void)
{
    sis_irq_unmask();
}

__attribute__((section(".rom3_shim"))) void rom3_10110(void)
{
    sis_irq_mask();
}

/* $160AE, the waypoint cursor step: a record and a word index, the
 * word sitting in a long slot the way the ROM reads it. */
void rom3_160ae(struct sis_marble_rec *rec, int16_t idx);

__attribute__((section(".rom3_shim"))) void rom3_160ae(
    struct sis_marble_rec *rec, int16_t idx)
{
    sis_path_step(rec, idx);
}

/* $11654, the credits page: no arguments, no answer. */
void rom3_11654(void);

__attribute__((section(".rom3_shim"))) void rom3_11654(void)
{
    sis_credits_page();
}

void rom3_1101e(void);

__attribute__((section(".rom3_shim"))) void rom3_1101e(void)
{
    sis_game_step();
}

/* $253EC, the slot state machine: one record, no answer. */
void rom3_253ec(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim")))
void rom3_253ec(struct sis_player_rec *rec)
{
    sis_player_step(rec);
}

/* $1464A, the cold-boot init: no arguments, no answer. */
void rom3_1464a(void);

__attribute__((section(".rom3_shim"))) void rom3_1464a(void)
{
    sis_boot_init();
}

/* $29CCE, the drive-record walk: one record, no answer. */
void rom3_29cce(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim")))
void rom3_29cce(struct sis_player_rec *rec)
{
    sis_proxwalk(rec);
}

/* $28D02, the seam stash: a long in whose low byte is the direction,
 * no answer. Both call sites are inside sis_service_poll, so only a
 * fixture reaches this. */
void rom3_28d02(int32_t save);

__attribute__((section(".rom3_shim"))) void rom3_28d02(int32_t save)
{
    sis_seam_stash(save);
}

/* $176D2, the pull toward a pool's center: one record pointer, no
 * answer. Its only call site is inside $25850's chain, which is ported,
 * so only a fixture reaches this. */
void rom3_176d2(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim")))
void rom3_176d2(struct sis_player_rec *rec)
{
    sis_acid_pull(rec);
}

/* $1A41E, the palette scatter: no arguments, no answer.
 *
 * ONE OF ITS TWO CALL SITES STILL REACHES THIS SHIM. $1A27A is inside
 * $1A236, which is ported as sis_round_reset and now calls the C
 * directly; $1A2A0 is inside $1A286, which is NOT ported, so that call
 * arrives here through the entry patch. */
void rom3_1a41e(void);

__attribute__((section(".rom3_shim"))) void rom3_1a41e(void)
{
    sis_palette_scatter();
}

/* $16E8E, the message band: a long in, no answer. TWO OF ITS THREE
 * CALL SITES ARE STILL ATARI'S - $16C8A and $16DD0 - so unlike most
 * shims here this one is entered on every run, not only by a fixture. */
void rom3_16e8e(int32_t from);

__attribute__((section(".rom3_shim"))) void rom3_16e8e(int32_t from)
{
    sis_alpha_clear_rows(from);
}

/* $2648C, $29CCE's own callee: the record as a POINTER, where Atari's
 * call site at $29E92 pushes it as a long. The shim is what Atari's
 * side still enters - sis_proxwalk reaches the C directly. */
void rom3_2648c(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim")))
void rom3_2648c(struct sis_player_rec *rec)
{
    sis_restore_point(rec);
}

/* $10504, the round driver: no arguments and no answer. ITS CALL
 * REACHES SEVERAL SECONDS DEEP, which is unlike every other shim here;
 * src/round.h says what runs inside it.
 *
 * NEVER ENTERED, AND KEPT ANYWAY. Its only three callers are $11452 at
 * $1155C and $1101E at $110DE and $113C6, and both of those are
 * substituted above, so our C reaches sis_round_start as an ordinary
 * call and the entry patch here is dead the moment it is written. The
 * shim stays because it is what COUNTS the routine: tools/coverage.py
 * reads the substituted set off these symbols, and without one
 * make audit reports $10504 as unported and every romcall.h
 * declaration only round.c uses as stale. Deleting it saved eight
 * bytes and cost three findings. */
void rom3_10504(void);

__attribute__((section(".rom3_shim")))
void rom3_10504(void)
{
    sis_round_start();
}

/* $1706C, the slope push: one record, no answer. */
void rom3_1706c(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim")))
void rom3_1706c(struct sis_player_rec *rec)
{
    sis_tilt_apply(rec);
}

/* $1BBAA, the region mark: no arguments, no answer. */
void rom3_1bbaa(void);

__attribute__((section(".rom3_shim"))) void rom3_1bbaa(void)
{
    sis_mark_regions();
}

/* $26B2A, one level's palette: the level word, no answer. */
void rom3_26b2a(int16_t level);

__attribute__((section(".rom3_shim"))) void rom3_26b2a(int16_t level)
{
    sis_lvlpal_load(level);
}

/* $189E2, the HUD walk, and $18A1E, the projection it calls. */
void rom3_189e2(void);

__attribute__((section(".rom3_shim"))) void rom3_189e2(void)
{
    sis_hud_project_all();
}

void rom3_18a1e(struct sis_hud_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_18a1e(
    struct sis_hud_rec *rec)
{
    sis_hud_project(rec);
}

/* $17230, the acid walk: no arguments, no answer. */
void rom3_17230(void);

__attribute__((section(".rom3_shim"))) void rom3_17230(void)
{
    sis_acid_step_all();
}

/* $26B10, the palette table copy: no arguments, no answer. */
void rom3_26b10(void);

__attribute__((section(".rom3_shim"))) void rom3_26b10(void)
{
    sis_paltab_load();
}

/* $1B5B4, minus the magnitude of a long. */
int32_t rom3_1b5b4(int32_t v);

__attribute__((section(".rom3_shim"))) int32_t rom3_1b5b4(int32_t v)
{
    return sis_negabs32(v);
}

/* $1B5A6, the magnitude of a long at Atari's second copy. */
int32_t rom3_1b5a6(int32_t v);

__attribute__((section(".rom3_shim"))) int32_t rom3_1b5a6(int32_t v)
{
    return sis_abs32(v);
}

/* $1216A, the magnitude of a long: one long in, one long out. */
int32_t rom3_1216a(int32_t v);

__attribute__((section(".rom3_shim"))) int32_t rom3_1216a(int32_t v)
{
    return sis_labs(v);
}

/* $2BC5C, the slapstic bank select: one word in, one word out. The ROM
 * reads the argument with `move.w (0xa,SP),D2`, so it is a word in a
 * long slot and the shim takes it as int16_t, which GCC fetches from
 * the same offset. */
uint32_t rom3_2bc5c(int16_t flags);

__attribute__((section(".rom3_shim"))) uint32_t rom3_2bc5c(int16_t flags)
{
    return sis_bank_select(flags);
}

/* $2FFB8, $2FF28 and $2FF40, the three window helpers $2BC5C sits
 * among. ALL THREE TAKE A LONG AND READ ITS LOW WORD - each one's
 * `move.w (0x6,SP),D0w` is the whole of its argument handling - so the
 * two that model the argument as a word take int16_t and GCC fetches it
 * from that same offset. $2FFB8 keeps the long, because its shift
 * happens in one. */
void rom3_2ffb8(int32_t n);

__attribute__((section(".rom3_shim"))) void rom3_2ffb8(int32_t n)
{
    sis_bank_read(n);
}

void rom3_2ff28(int32_t n);

void rom3_13ee6(void);

__attribute__((section(".rom3_shim"))) void rom3_13ee6(void)
{
    sis_frame_scroll();
}

int32_t rom3_11b18(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) int32_t
rom3_11b18(struct sis_player_rec *rec)
{
    return sis_initials_enter(rec);
}

void rom3_16a20(void);

__attribute__((section(".rom3_shim"))) void rom3_16a20(void)
{
    sis_round_over();
}

void rom3_2ff40(int32_t n);

__attribute__((section(".rom3_shim"))) void rom3_2ff40(int32_t n)
{
    sis_bank_write_at(n);
}

__attribute__((section(".rom3_shim"))) void rom3_2ff28(int32_t n)
{
    sis_bank_write(n);
}

/* $12D6E, the free-record scan. THE SENTINEL IS MADE HERE: the port
 * answers NULL and the ROM answers -1, and an address and a failure
 * share D0, so every ROM caller compares the long against -1. All
 * three call sites are ports already, so nothing is expected to enter
 * this; it exists because the entry is patched. */
int32_t rom3_12d6e(void);

__attribute__((section(".rom3_shim"))) int32_t rom3_12d6e(void)
{
    const struct sis_drive_rec *const rec = sis_freescan();

    if (rec == NULL) {
        return -1;
    }
    return (int32_t)SIS_OFF(rec);
}

/* $253BC, the footing record that heads the same chain. FOUR OF ITS
 * FIVE CALL SITES ARE IN $253EC, which is ROM still, so this shim is
 * what those four reach; the fifth is sis_marble_dispatch and calls
 * the port directly. */
void rom3_253bc(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_253bc(int32_t rec)
{
    sis_mark_footing((struct sis_player_rec *)(void *)SIS_AT(rec));
}

void rom3_121b8(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_121b8(int32_t rec)
{
    sis_roll_frame((struct sis_player_rec *)(void *)SIS_AT(rec));
}

/* $10116: the VBLANK handler. NO SHIM WRAPPER AND NO `jsr`. Every
 * other entry here is a function the harness calls; this one is
 * entered by the CPU with an exception frame on the stack and has to
 * leave through `rte`, so the entry JMP must land on the handler
 * itself. A wrapper would return through `rts` into nothing. */

/* $11AC2: no arguments, no answer. A block copy from ROM to RAM. */
void rom3_11ac2(void);

__attribute__((section(".rom3_shim"))) void rom3_11ac2(void)
{
    sis_rlink_seed();
}

/* $28788: no arguments. THE VBLANK VECTOR IS THE CALLER, so unlike
 * every other shim here this one is not reached from a rewritten call
 * operand at all - substitute.py finds no direct site and the 6-byte
 * entry JMP is the whole of the patch. */
void rom3_28788(void);

__attribute__((section(".rom3_shim"))) void rom3_28788(void)
{
    sis_frame_service();
}

/* $158CC: no arguments at all, the base, the stride and the count all
 * being literals in the routine. ONE CALL SITE, $10FCE's fourth, which
 * is sis_frame_drive in C now, so the patch exists for the entry rather
 * than for a caller: $158F6's own entry patch stops being the path into
 * our dispatcher once this one is in. */
void rom3_158cc(void);

__attribute__((section(".rom3_shim"))) void rom3_158cc(void)
{
    sis_marble_walk();
}

/* $1CD00: two records and a list index, at $8(A6), $C(A6) and the last
 * byte of $10(A6) in the ROM, which builds a frame; a shim entered by
 * the patch sees them at $4(SP), $8(SP) and $C(SP). EIGHT CALL SITES,
 * all in $29CCE, which is still Atari's, so this patch is what gets the
 * plane walk into C at all. */
int32_t rom3_1cd00(struct sis_player_rec *rec, const struct sis_mob_head *at,
                   int32_t which);

__attribute__((section(".rom3_shim"))) int32_t
rom3_1cd00(struct sis_player_rec *rec, const struct sis_mob_head *at,
           int32_t which)
{
    return sis_plane_hit(rec, at, which);
}

/* $1B5C2: one record at $24(SP) in the ROM, which pushes eight
 * registers; a shim entered by the patch sees it at $4(SP). ONE CALL
 * SITE, $12338 inside $121B8, which is still Atari's, so this patch is
 * what gets the bounce into C at all. */
void rom3_1b5c2(struct sis_marble_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1b5c2(struct sis_marble_rec *rec)
{
    sis_bounce(rec);
}

/* $25DF6: one record at $8(SP), nothing returned. */
void rom3_25df6(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_25df6(struct sis_player_rec *rec)
{
    sis_slope_push(rec);
}

/* $1BC88: one record at $8(SP), and a WORD answer in D0. The record may
 * be a slot or a marble record, so the shim takes the slot type and
 * bump.c casts where a marble-only field is wanted. */
int32_t rom3_1bc88(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) int32_t rom3_1bc88(struct sis_player_rec *rec)
{
    return sis_marble_bump(rec);
}

/* $1365C: one player record at $8(SP). The routine reads the level
 * word, the four tile cells and the drive records itself. */
void rom3_1365c(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_1365c(struct sis_player_rec *rec)
{
    sis_region_update(rec);
}

/* $1844A: no arguments at all, and $18972 one type $29 record pushed
 * bare. The ticker reads the level word and the armed latch itself. */
void rom3_1844a(void);
void rom3_18972(struct sis_enemy_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_1844a(void)
{
    sis_enemy_tick();
}

__attribute__((section(".rom3_shim"))) void rom3_18972(struct sis_enemy_rec *rec)
{
    sis_enemy_project(rec);
}

/* $15460: one actor record at $14(SP). Four registers are saved before
 * $15464 reads it, so the argument is the first slot above the return
 * address. */
void rom3_15460(struct sis_actor_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_15460(struct sis_actor_rec *rec)
{
    sis_actor_sequence(rec);
}

/* $1D06A: one long pushed, of which $1D06E reads the LOW WORD at
 * $1A(SP). Five longs are saved by its movem before that read, so the
 * argument is the first slot above the return address and the shim
 * takes it as a long to match the push. */
void rom3_1d06a(int32_t n);

__attribute__((section(".rom3_shim"))) void rom3_1d06a(int32_t n)
{
    sis_rlink_fill((int16_t)n);
}

/* $26196: one record at $4(SP). It saves no registers at all, so the
 * argument is in the first slot above the return address. */
void rom3_26196(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_26196(struct sis_player_rec *rec)
{
    sis_speed_step(rec);
}

/* $261BC: a record at $18(SP) and the cap at $1C(SP), past the twenty
 * bytes `movem.l` saved and the return address. */
void rom3_261bc(struct sis_player_rec *rec, uint32_t cap);

__attribute__((section(".rom3_shim"))) void rom3_261bc(struct sis_player_rec *rec,
                                                       uint32_t cap)
{
    sis_speed_limit(rec, cap);
}

/* $19D94: one player record at $C(SP), past the eight bytes `movem.l`
 * saved and the return address. */
void rom3_19d94(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_19d94(struct sis_player_rec *rec)
{
    sis_bird_catch(rec);
}

/* $1912C: no arguments, and its one call site is $11004's neighbor in
 * Atari's per-frame walk, so the entry patch carries it. */
void rom3_1912c(void);

__attribute__((section(".rom3_shim"))) void rom3_1912c(void)
{
    sis_mini_tick();
}

/* $18FFA: no arguments. Its one call site is $145DC inside $144E4,
 * beside $190EE's, so the entry patch is what carries this. */
void rom3_18ffa(void);

__attribute__((section(".rom3_shim"))) void rom3_18ffa(void)
{
    sis_mini_spawn();
}

/* $199D6: one record pointer at $14(SP), past the sixteen bytes
 * `movem.l` saved and the return address. */
void rom3_199d6(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_199d6(struct sis_mini_rec *rec)
{
    sis_mini_project(rec);
}

/* $190EE: no arguments. Its one call site is $145FC inside $144E4, which
 * is Atari's, so the entry patch is what carries this. */
void rom3_190ee(void);

__attribute__((section(".rom3_shim"))) void rom3_190ee(void)
{
    sis_mini_clear();
}

/* $26B66: one set number, read as a WORD at $6(SP) in the ROM, which
 * pushes nothing. Six call sites, five of them Atari's, so this patch is
 * doing real work rather than only covering an entry. */
void rom3_26b66(int16_t set);

__attribute__((section(".rom3_shim"))) void rom3_26b66(int16_t set)
{
    sis_palette_push(set);
}

/* $26D4E: no arguments, and the one thing it calls is $26B66 above, so
 * both sides of the pair are now ours. */
void rom3_26d4e(void);

__attribute__((section(".rom3_shim"))) void rom3_26d4e(void)
{
    sis_palette_cycle();
}

/* $26B88: no arguments. With this the whole queue is ours - the push,
 * the cycle that feeds it and the drain that empties it. */
void rom3_26b88(void);

__attribute__((section(".rom3_shim"))) void rom3_26b88(void)
{
    sis_palette_drain();
}

/* $26BEE: no arguments, and it reaches the slots through sis_slots
 * rather than being handed a record. */
void rom3_26bee(void);

__attribute__((section(".rom3_shim"))) void rom3_26bee(void)
{
    sis_pulse_slow_step();
}

/* $26C78: $26BEE's near-twin, no arguments either. */
void rom3_26c78(void);

__attribute__((section(".rom3_shim"))) void rom3_26c78(void)
{
    sis_pulse_fast_step();
}

/* $28C38: one pointer argument and an answer in D0. Both its call
 * sites are inside $28A96, which is still Atari's, so the entry patch
 * is what carries this for now. */
int32_t rom3_28c38(struct sis_timer *t);

__attribute__((section(".rom3_shim"))) int32_t rom3_28c38(struct sis_timer *t)
{
    return sis_timer_tick(t);
}

/* $28EB2: six long arguments, of which only the first is read whole.
 * Seven call sites, all direct JSRs, five of them in $10504. */
void rom3_28eb2(int32_t value, int32_t flags, int32_t col, int32_t row,
                int32_t width, int32_t mode);

__attribute__((section(".rom3_shim"))) void rom3_28eb2(int32_t value,
                                                       int32_t flags,
                                                       int32_t col,
                                                       int32_t row,
                                                       int32_t width,
                                                       int32_t mode)
{
    sis_glyph_print(value, flags, col, row, width, mode);
}

/* $28FA0: three long arguments, all read as words. Its JSR site is in
 * $28EB2, which is still Atari's, and a `movea.l #,a5` at $011B30
 * reaches it through this entry rather than a rewritten operand. */
void rom3_28fa0(int32_t col, int32_t row, int32_t mode);

__attribute__((section(".rom3_shim"))) void rom3_28fa0(int32_t col,
                                                       int32_t row,
                                                       int32_t mode)
{
    sis_glyph_place(col, row, mode);
}

/* $28DB8: one long argument, of which only the low word is read. It
 * has nineteen call sites, four of them through the pointer $11664
 * loads, and those four reach it through this entry rather than a
 * rewritten operand. */
void rom3_28db8(int32_t frames);

__attribute__((section(".rom3_shim"))) void rom3_28db8(int32_t frames)
{
    sis_frame_hold(frames);
}

/* $1AD54: the strip record's address, then four longs the routine reads
 * as their low words. */
void rom3_1ad54(int32_t rec, int32_t diag0, int32_t rowbase, int32_t diags,
                int32_t visible);

__attribute__((section(".rom3_shim"))) void rom3_1ad54(int32_t rec,
                                                       int32_t diag0,
                                                       int32_t rowbase,
                                                       int32_t diags,
                                                       int32_t visible)
{
    sis_strip_paint((const struct sis_strip_rec *)SIS_AT((uint32_t)rec),
                    diag0, rowbase, diags, visible);
}

/* $1A444: no arguments. */
void rom3_1a444(void);

__attribute__((section(".rom3_shim"))) void rom3_1a444(void)
{
    sis_terrain_build();
}

/* $118D2: no arguments. */
void rom3_118d2(void);

__attribute__((section(".rom3_shim"))) void rom3_118d2(void)
{
    sis_bonus_show();
}

/* $18A88: no arguments. */
void rom3_18a88(void);

__attribute__((section(".rom3_shim"))) void rom3_18a88(void)
{
    sis_final_tally();
}

/* $10FCE: no arguments. */
void rom3_10fce(void);

__attribute__((section(".rom3_shim"))) void rom3_10fce(void)
{
    sis_frame_drive();
}

/* $251DE: no arguments. */
void rom3_251de(void);

__attribute__((section(".rom3_shim"))) void rom3_251de(void)
{
    sis_players_watch();
}

/* $15E24: a record long at $4(SP) and a flag long at $8(SP), of which
 * the routine reads only the last byte. */
void rom3_15e24(int32_t rec, int32_t force);

__attribute__((section(".rom3_shim"))) void rom3_15e24(int32_t rec,
                                                       int32_t force)
{
    sis_chase_mode(SIS_AS(struct sis_marble_rec, rec), force);
}

/* $182BA: one record long at $4(SP). */
void rom3_182ba(int32_t rec);

__attribute__((section(".rom3_shim"))) void rom3_182ba(int32_t rec)
{
    sis_roll_steer(SIS_AS(struct sis_marble_rec, rec));
}

/* $11FF8: one long at $4(SP), of which the routine reads the last
 * byte. */
void rom3_11ff8(int32_t inserted);

__attribute__((section(".rom3_shim"))) void rom3_11ff8(int32_t inserted)
{
    sis_scores_show(inserted);
}

/* $117B2: no arguments, and NO RETURN. The shim tail-calls a routine
 * that loops forever, which is correct: on the board $117B2 is entered
 * once from $10044 and the game runs inside it. */
void rom3_117b2(void);

__attribute__((section(".rom3_shim"))) void rom3_117b2(void)
{
    sis_main_loop();
}

/* $158F6: one record at $4(SP). ITS ENTRY IS NOT REACHED FROM THE
 * GAME, $158CC being its only caller and substituted, so this shim
 * exists for the oracle's planted call and for substitute.py's entry
 * patch rather than for traffic. */
void rom3_158f6(struct sis_marble_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_158f6(struct sis_marble_rec *rec)
{
    sis_marble_dispatch(rec);
}

/* $16EC6: no arguments. */
void rom3_16ec6(void);

__attribute__((section(".rom3_shim"))) void rom3_16ec6(void)
{
    sis_level_enter();
}

/* $10392: no arguments. */
void rom3_10392(void);

__attribute__((section(".rom3_shim"))) void rom3_10392(void)
{
    sis_records_free();
}

/* $1A236: no arguments. */
void rom3_1a236(void);

__attribute__((section(".rom3_shim"))) void rom3_1a236(void)
{
    sis_round_reset();
}

/* $10146: no arguments. */
void rom3_10146(void);

__attribute__((section(".rom3_shim"))) void rom3_10146(void)
{
    sis_boot_poll();
}

/* $100E0: no arguments. */
void rom3_100e0(void);

__attribute__((section(".rom3_shim"))) void rom3_100e0(void)
{
    sis_boot_screen();
}

/* $11428: no arguments. */
void rom3_11428(void);

__attribute__((section(".rom3_shim"))) void rom3_11428(void)
{
    sis_screen_blank();
}

/* $10456: no arguments. */
void rom3_10456(void);

__attribute__((section(".rom3_shim"))) void rom3_10456(void)
{
    sis_game_start();
}

/* $12FD0: no arguments. */
void rom3_12fd0(void);

__attribute__((section(".rom3_shim"))) void rom3_12fd0(void)
{
    sis_drive_tick();
}

/* $11AD8: one long argument, the rank to start from. */
void rom3_11ad8(int32_t rank);

__attribute__((section(".rom3_shim"))) void rom3_11ad8(int32_t rank)
{
    sis_scores_default(rank);
}

/* $28C7E: one long argument, the row to clear from. */
void rom3_28c7e(int32_t row);

__attribute__((section(".rom3_shim"))) void rom3_28c7e(int32_t row)
{
    sis_alpha_clear(row);
}

/* $28580: no arguments. */
void rom3_28580(void);

__attribute__((section(".rom3_shim"))) void rom3_28580(void)
{
    sis_text_init();
}

/* $1A9CC: two long arguments, the playfield row and the cell buffer. */
void rom3_1a9cc(uint32_t dst, uint32_t src);

__attribute__((section(".rom3_shim"))) void rom3_1a9cc(uint32_t dst,
                                                       uint32_t src)
{
    sis_paint_row(dst, src);
}

/* $18FD0: no arguments. */
void rom3_18fd0(void);

__attribute__((section(".rom3_shim"))) void rom3_18fd0(void)
{
    sis_refs_expand();
}

/* $12174: no arguments. */
void rom3_12174(void);

__attribute__((section(".rom3_shim"))) void rom3_12174(void)
{
    sis_tiles_clear();
}

/* $121A6: no arguments. */
void rom3_121a6(void);

__attribute__((section(".rom3_shim"))) void rom3_121a6(void)
{
    sis_palette_clear();
}

/* $14E92: one long argument, the marble record. Its one call site is
 * $123C6 inside $121B8, which is still Atari's. */
int32_t rom3_14e92(struct sis_player_rec *marble);

__attribute__((section(".rom3_shim"))) int32_t rom3_14e92(
    struct sis_player_rec *marble)
{
    return sis_caught(marble);
}

/* $28A96: no arguments. Its one call site is $2881E inside $28788,
 * which is still Atari's. */
void rom3_28a96(void);

__attribute__((section(".rom3_shim"))) void rom3_28a96(void)
{
    sis_countdown_service();
}

/* $28232: no arguments. Its one call site is $11170 inside $1101E,
 * which is still Atari's, so the entry patch is what reaches it. */
void rom3_28232(void);

__attribute__((section(".rom3_shim"))) void rom3_28232(void)
{
    sis_coin_line();
}

/* $1815A: one long argument, the player record. Its other call site is
 * $254DE inside $253EC, which is still Atari's; $17F8E inside $17F66 is
 * ours and calls the port directly. */
void rom3_1815a(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_1815a(
    struct sis_player_rec *rec)
{
    sis_roll_chase(rec);
}

/* $17F66: one long argument, the player record. Its three call sites
 * are all inside $253EC, which is still Atari's. */
void rom3_17f66(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_17f66(
    struct sis_player_rec *rec)
{
    sis_roll_accel(rec);
}

/* $144E4: two long arguments, both read as their low WORDS. Its three
 * call sites are $105DC, $105F8 and $14460, all still Atari's. */
void rom3_144e4(int32_t from, int32_t to);

__attribute__((section(".rom3_shim"))) void rom3_144e4(int32_t from,
                                                       int32_t to)
{
    sis_scroll_cross(from, to);
}

/* $12DFA: two long arguments, both read as their low bytes only. Its
 * one call site is $14572 inside $144E4, which is still Atari's. */
void rom3_12dfa(int32_t from, int32_t to);

__attribute__((section(".rom3_shim"))) void rom3_12dfa(int32_t from,
                                                       int32_t to)
{
    sis_drive_scroll(from, to);
}

/* $12DAE: one long argument, the spawn record. Its one call site is
 * $12E22 inside $12DFA, which is still Atari's, so this entry is
 * live. */
int32_t rom3_12dae(const struct sis_script_entry *spawn);

__attribute__((section(".rom3_shim"))) int32_t
rom3_12dae(const struct sis_script_entry *spawn)
{
    return sis_drive_holds(spawn);
}

/* $12D46: one long argument, the script. Its one call site is $13012
 * inside $12FD0, which is still Atari's. */
void rom3_12d46(int32_t script);

__attribute__((section(".rom3_shim"))) void rom3_12d46(int32_t script)
{
    sis_drive_plant(script);
}

/* $1AA38: three long arguments, pushed flag-ref-pointer, of which the
 * first two are read as words only. Its one call site is $1A5DE inside
 * $1A444, which is still Atari's, so this entry is live. */
void rom3_1aa38(int32_t flag, int32_t ref, struct sis_tilegroup *g);

__attribute__((section(".rom3_shim"))) void rom3_1aa38(int32_t flag,
                                                       int32_t ref,
                                                       struct sis_tilegroup *g)
{
    sis_tclassify(flag, ref, g);
}

/* $1ABD4: one long argument, the index in D0. Its one call site was
 * $1ABBE inside $1AA38, which is OURS now, so nothing in Atari's image
 * reaches this entry any more. The shim stays because the entry patch
 * is what any later ROM caller would arrive through, and six patched
 * bytes on a routine with no live caller cost nothing. */
int32_t rom3_1abd4(int32_t key);

__attribute__((section(".rom3_shim"))) int32_t rom3_1abd4(int32_t key)
{
    return sis_tsearch(key);
}

/* $1AC18: no arguments, no answer. Both its call sites are outside our
 * image, so the entry patch carries it. */
void rom3_1ac18(void);

__attribute__((section(".rom3_shim"))) void rom3_1ac18(void)
{
    sis_trackball_sample();
}

/* $1ACE0: no arguments, the verdict in D0. Its only caller is the
 * BIOS, which arrives through the $4EF9 at $10054 rather than through
 * this entry, so on romset-mod the shim is what diff_1ace0 plants. */
int rom3_1ace0(void);

__attribute__((section(".rom3_shim"))) int rom3_1ace0(void)
{
    return sis_board_selftest();
}

/* $14BCE: no arguments, the answer in D0. Its one call site is $14C6C
 * inside $14C46, which is ours, so the entry patch is all that carries
 * this and the site itself no longer runs.
 *
 * THE -1 IS PUT BACK HERE. sis_actor_free answers a record or NULL,
 * because an offset round trip through SIS_AS is the identity only on
 * the board; the ROM's callers read an address in D0 and compare it
 * against -1, and on the board SIS_OFF is that address. */
sis_ptr rom3_14bce(void);

__attribute__((section(".rom3_shim"))) sis_ptr rom3_14bce(void)
{
    const struct sis_actor_rec *rec = sis_actor_free();

    return rec != NULL ? SIS_OFF(rec) : 0xFFFFFFFFu;
}

/* $14C46: two band longs, which the ROM reads at $18(SP) and $1C(SP)
 * after pushing five registers and this shim reads where C puts them.
 * Only the LOW BYTE of each is read, by `move.b (0x1B,SP)` and
 * `move.b (0x1F,SP)`. Its one call site is $14546 inside $144E4, which
 * is Atari's, so the entry patch is what carries this. */
void rom3_14c46(int32_t from, int32_t to);

__attribute__((section(".rom3_shim"))) void rom3_14c46(int32_t from, int32_t to)
{
    sis_actor_spawn(from, to);
}

/* $15670: one actor record at $28(SP) in the ROM, which pushes nine
 * registers. Its one call site is inside our own $15148, so this patch
 * is for the entry rather than for a caller we cannot reach. */
void rom3_15670(struct sis_actor_rec *rec);

__attribute__((section(".rom3_shim"))) void rom3_15670(struct sis_actor_rec *rec)
{
    sis_actor_target(rec);
}

/* $25E7C: an actor record and a mode long, at $14(SP) and $18(SP) in
 * the ROM, which pushes four registers; the mode's LOW BYTE is what
 * $25E84 reads. TWO CALL SITES, $15282 inside our own $15148 and
 * $127F6 inside $121B8, which is Atari's: that second one is why this
 * patch earns its place rather than being for completeness. */
void rom3_25e7c(struct sis_actor_rec *rec, int32_t mode);

__attribute__((section(".rom3_shim"))) void
rom3_25e7c(struct sis_actor_rec *rec, int32_t mode)
{
    sis_actor_drag(rec, mode);
}

/* $14DEC: one actor record at $18(SP) in the ROM, which pushes five
 * registers. ONE CALL SITE, $1544E inside our own $15148, so this patch
 * is for completeness and for the planted gates.
 *
 * AND THE SHIM IS WHERE THE ROM'S D6 WOULD HAVE COME FROM. $14DEC ends
 * by storing a register it never sets; entered through here, that
 * register is whatever our own code left. actor.c explains why no call
 * Atari's data can make reaches that store. */
void rom3_14dec(struct sis_actor_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_14dec(struct sis_actor_rec *rec)
{
    sis_actor_nearstop(rec);
}

/* $13334: one drive record at $14(SP) in the ROM, which pushes four
 * registers. FIVE CALL SITES, three in $13068 and one in $12990 inside
 * our own $12896. ALL FIVE ARE IN C NOW, $13068 having been
 * substituted, so nothing enters this shim and it stands for the
 * planted gates alone. */
void rom3_13334(struct sis_drive_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_13334(struct sis_drive_rec *rec)
{
    sis_drive_project(rec);
}

/* $13068: one drive record at $20(SP) in the ROM, which pushes seven
 * registers. ONE CALL SITE, $13050 inside our own $12FD0, which calls
 * the port by name, so this patch is for the planted gates. */
void rom3_13068(struct sis_drive_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_13068(struct sis_drive_rec *rec)
{
    sis_drive_step(rec);
}

/* $198BC: one mini record at $1C(SP) in the ROM, which pushes six
 * registers; a shim entered by the patch sees it at $4(SP) like any
 * other. ONE CALL SITE, $198AE inside our own $1973C, so this patch is
 * for completeness and for the planted gates. */
void rom3_198bc(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_198bc(struct sis_mini_rec *rec)
{
    sis_mini_turn(rec);
}

/* $19976: one mini record at $4(SP). FOUR CALL SITES, $196BC and $19702
 * inside our own $19692 and $198E6 and $1993C inside $198BC, which is
 * ours too now, so all four are C calling C. The patch stays for the
 * planted gates, which enter through this symbol. */
void rom3_19976(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_19976(struct sis_mini_rec *rec)
{
    sis_mini_step(rec);
}

/* $19692: one mini record at $4(SP). ONE CALL SITE, $19682, inside our
 * own $1960E, so this patch too is for completeness; what it is actually
 * for is cycles_planted, which plants the call through this symbol. */
void rom3_19692(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_19692(struct sis_mini_rec *rec)
{
    sis_mini_steer(rec);
}

/* $1973C: one mini record at $4(SP). ONE CALL SITE, $194FC, inside our
 * own dispatch; the planted gates are what this symbol is for. */
void rom3_1973c(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1973c(struct sis_mini_rec *rec)
{
    sis_mini_chase(rec);
}

/* $1937C: one mini record at $4(SP), and a WHOLE LONG back. Two call
 * sites, $196C4 and $1970A, both inside our own $19692.
 *
 * THE ANSWER'S WIDTH IS THE REASON THIS RETURNS int32_t rather than a
 * narrower thing the two values would fit: $193CC widens the byte with
 * `ext.w` and `ext.l` before the rts, so a ROM caller's `tst.l` is
 * reading all 32 bits and a shim that left the top three bytes alone
 * would answer from whatever D0 held. */
int32_t rom3_1937c(struct sis_mini_rec *rec);

__attribute__((section(".rom3_shim"))) int32_t
rom3_1937c(struct sis_mini_rec *rec)
{
    return sis_mini_blocked(rec);
}

/* $193D8: a mini record at $4(SP) and two longs at $8(SP) and $C(SP)
 * whose LOW WORDS are the coordinates. One call site, $193A0, inside our
 * own $1937C above. */
int32_t rom3_193d8(const struct sis_mini_rec *rec, int32_t x, int32_t y);

__attribute__((section(".rom3_shim"))) int32_t
rom3_193d8(const struct sis_mini_rec *rec, int32_t x, int32_t y)
{
    return sis_mini_near(rec, (int16_t)x, (int16_t)y);
}

/* $19460: two longs at $4(SP) and $8(SP), low words again. One call
 * site, $193BC, inside our own $1937C. */
int32_t rom3_19460(int32_t x, int32_t y);

__attribute__((section(".rom3_shim"))) int32_t
rom3_19460(int32_t x, int32_t y)
{
    return sis_mini_wall((int16_t)x, (int16_t)y);
}

/* $15148: one actor record at $4(SP). Three call sites, $14988, $149F6
 * and $14A00, all inside our own $14966. */
void rom3_15148(struct sis_actor_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_15148(struct sis_actor_rec *rec)
{
    sis_actor_state(rec);
}

/* $25C74: a record pointer at $4(SP) and a long at $8(SP) whose LOW
 * WORD is the amount. Two call sites, $124C8 and $2AB64, both direct
 * and both passing a player slot. */
void rom3_25c74(struct sis_player_rec *rec, int32_t amount);

__attribute__((section(".rom3_shim"))) void
rom3_25c74(struct sis_player_rec *rec, int32_t amount)
{
    sis_impact(rec, amount);
}

/* $1B9CC: a record pointer at $4(SP) and a long at $8(SP) that the
 * routine reads as a byte. Six call sites, five of them Atari's, plus
 * one `movea.l #$1b9cc,A3` at $253F4 that substitute.py cannot rewrite:
 * that one reaches the port through the entry JMP and pays the extra
 * jump, which is correct and slower, not incorrect. */
void rom3_1b9cc(struct sis_player_rec *rec, int32_t refresh);

__attribute__((section(".rom3_shim"))) void
rom3_1b9cc(struct sis_player_rec *rec, int32_t refresh)
{
    sis_screen_track(rec, refresh);
}

/* $1A7A8: one long at $4(SP), the gap, which the routine reads as a
 * byte. STILL ENTERED FOR REAL from all three sites: $26F3E is Atari's
 * display builder and is not substituted. */
void rom3_1a7a8(int32_t gap);

__attribute__((section(".rom3_shim"))) void
rom3_1a7a8(int32_t gap)
{
    sis_mob_sortpass(gap);
}

/* $1A8D2: a frame ADDRESS at $4(SP) and three longs after it, all three
 * used as words. Twenty-three of its call sites are inside $26F3E,
 * which is Atari's, and every one of them is `jsr (A4)` off the entry
 * $26F46 loaded once - so substitute.py cannot rewrite any of them and
 * all twenty-three arrive through the entry JMP. */
void rom3_1a8d2(sis_ptr frame, int32_t dx, int32_t dy, int32_t attr);

__attribute__((section(".rom3_shim"))) void
rom3_1a8d2(sis_ptr frame, int32_t dx, int32_t dy, int32_t attr)
{
    /* THE CAST BELONGS HERE AND NOWHERE ELSE. A shim is the 68010 ABI
     * boundary: the caller is machine code handing over a raw address in
     * a register, so this is where an address becomes a pointer. */
    sis_mob_emit(SIS_AS_CONST(struct sis_frame, frame), dx, dy, attr);
}

/* $26E14: one long at $4(SP), the row shift, whose low word is all that
 * survives the routine's `asl.l #5`. Both call sites are in $10504 and
 * both are direct, so substitute.py rewrites them and the entry JMP is
 * belt and braces. */
void rom3_26e14(int32_t shift);

__attribute__((section(".rom3_shim"))) void rom3_26e14(int32_t shift)
{
    sis_mob_pageflip(shift);
}

/* $26F3E: NOTHING ON THE STACK AT ALL. Every address it touches is an
 * immediate, which is why its own prologue is a bare `link.w` with no
 * argument reads, and why this shim has nothing to forward.
 *
 * SIX CALL SITES AND ALL OF THEM DIRECT, so substitute.py rewrites each
 * operand and the entry JMP is belt and braces. The routine reaches
 * $1B12A, $1A7A8 and $1A8D2, which are all ours, so no sis_rom_* entry
 * comes back with it. */
void rom3_26f3e(void);

__attribute__((section(".rom3_shim"))) void rom3_26f3e(void)
{
    sis_display_build();
}

/* $1A80A: two record pointers, at $4(SP) and $8(SP) because this entry
 * saves nothing before reading its frame. STILL ENTERED FOR REAL: its
 * other call site is $1A7E6 inside $1A7A8, the swap pass, which is
 * Atari's code and reaches this through the patched entry. */
int32_t rom3_1a80a(const struct sis_mob *existing,
                   const struct sis_mob *cand);

__attribute__((section(".rom3_shim"))) int32_t
rom3_1a80a(const struct sis_mob *existing, const struct sis_mob *cand)
{
    return sis_mob_precedes(existing, cand);
}

/* $18E6C: two longs, at $8(SP) and $C(SP) past the return address,
 * which the routine reads a byte at a time. The shim takes them whole
 * and lets the port narrow them, exactly as $18E74 and $18E78 do. */
void rom3_18e6c(int32_t type, int32_t index);

__attribute__((section(".rom3_shim"))) void
rom3_18e6c(int32_t type, int32_t index)
{
    sis_mob_add(type, index);
}

/* $1281C: the shadow gate's record, at $4(SP) because this entry saves
 * nothing before reading its frame. */
void rom3_1281c(struct sis_player_rec *rec);

__attribute__((section(".rom3_shim"))) void
rom3_1281c(struct sis_player_rec *rec)
{
    sis_gate(rec);
}

/* $1BB50: the quantize. Empty for the same reason as $259B4's, not
 * $1BAB2's: the routine takes nothing because the ROM's entry takes
 * nothing. Its callers push no arguments at all - $1BAE4 is a bare
 * `jsr` - because the point it reads and the five cells it writes are
 * all absolutes. */
void rom3_1bb50(void);

__attribute__((section(".rom3_shim"))) void rom3_1bb50(void)
{
    sis_quantize();
}

/* $1CABA: the height walker. Empty for the same reason again - its
 * callers, $1BAFC and $1CC92, both `jsr` with nothing pushed. */
void rom3_1caba(void);

__attribute__((section(".rom3_shim"))) void rom3_1caba(void)
{
    sis_refill_grid();
}

/* $1CC62: the ground interpolation. The argument arrives where the ABI
 * wants it, as $1BAB2's does, so this marshals nothing either: the ROM's
 * callers push one long and the routine takes one long. $1CC62 reads
 * only its low byte, and sis_ground does the same, so the shim must NOT
 * narrow it here - a shim that passed `(uint8_t)` would be correct for
 * every caller the ROM has and wrong about the routine. */
uint32_t rom3_1cc62(int32_t rebuild);

__attribute__((section(".rom3_shim"))) uint32_t rom3_1cc62(int32_t rebuild)
{
    return sis_ground(rebuild);
}
