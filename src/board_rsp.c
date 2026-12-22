/* Sisyphus $19BAA board context: the publish worker's closure.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * This is the first Track A wiring: $19BAA needs only the flag
 * word, the gate byte, the low-bits long, the ten stride-$38
 * records, the 19a40/1bb08/19e42 contexts, a full sis_respawn,
 * the unqueue tables, and the rand cell. Every address below was
 * read off the disassembly at the cited instruction, or off an
 * existing differential where cited. Fields the ROM sources from
 * a RAM cell that is constant in the reachable set carry the
 * reachable value with the writer analysis; fields no reachable
 * path reads are marked UNCONFIRMED for a future widening.
 *
 * Reachable-set facts the notes rely on, MEASURED ON OUR IMAGE
 * rather than reasoned from the ROM's flow. After 400 frames of
 * check-ourboot: ($400394) is 0, ($400474) is 0, w($40045C) is
 * 0. That keeps $19BAA on its early return (`!= 4`) and every
 * marble slot at status 0, so no sight, ground, or script
 * interior runs here.
 *
 * The distinction matters and this note had it wrong once. The
 * ROM reaches $400394 = 1 through $117B2's prologue at $117F0,
 * but OUR cartridge never runs that prologue: main.c calls
 * sis_board_boot, which is $1464A and not $117B2. Reading the
 * cell out of the running board is the only claim worth making
 * here; the conclusion happens to survive either way, because
 * neither 0 nor 1 is 4, but the next one may not.
 *
 * Placement: board.c lives in .text_a with ~174 bytes free, and
 * this closure is near a kilobyte, so it lives here. This TU
 * falls into .text_c through the catch-all, which has room.
 */
#include "board.h"

#include <stdint.h>

/* collide.h for struct sis_121b8, which the note below completes:
 * board.h reaches the rest of the wiring but not that one. */
#include "collide.h"

const struct sis_19baa board_19baa = {
    .lvl = 0x400394u, /* $19BB0 gates the whole worker on 4 */
    .gate762 = 0x400762u, /* $19BBA planter gate byte */
    .lo10 = 0x400010u, /* $19BC2 low-bits long, & 7 */
    /* No `.rec` here or in `.a40`: $19BD4 and $19A48 both named the ten
     * stride-$38 records at $4019F8, and the walks reach them. */
    .a40 = {
        /* $19E4A, $19E50 and $19E70's three cells are gone: the
         * display pair and the scroll reference, reached absolutely. */
        .e42 = {.sight = &sis_board_sight},
        .spawn = {.ext = BOARD_SPAWN_BOX,
                  .q = 0x4003BCu, /* $18F52 hardcoded queue */
                  .qend = 0x4003DBu,
                  .spawn = 0x4001DCu,
                  .send = 0x40038Eu,
                  .btab = 0x1F0E2u}, /* $18F70 entry table */
        .dis = 0x4003B8u, /* $158AC disable word */
        /* Board-owned stand-in; ROM calls $23C directly. */
        .latch = SIS_SND_LATCH_ADDR,
        .pairs = 0x244F6u, /* $19A52 pair table, 5 pairs */
        .box = 0x1F0BAu, /* $19AAC record-pointer table */
        .snd = 0x24500u, /* $19B76 class sound table */
    },
    /* `.pub` STOOD HERE, a struct sis_1bb08 of $400690, $400692 and
     * the quantize base. sis_1bb08 names all three itself - they are
     * instruction literals at $1BB10, $1BB1A and inside $1BB50 - so
     * the base the publish family counted from $16 into sis_dispblock
     * is nobody's to supply any more. */
    .ground = &sis_board_respawn,
    .e42 = {.sight = &sis_board_sight},
    .unq = 0x4003BCu, /* $18F52 */
    .unt1 = 0x1F0E2u, /* $18F70 */
    .randcell = 0x4003A6u, /* $13AA2/$13AC2 */
};

/* ---- $158CC's marble walk ---- */

/* `sis_board_marb_sst` STOOD HERE, in .bss, holding the sight scan's
 * two pieces of state for the dispatcher. The ROM holds them in RAM at
 * $40074E and $400988 and sis_sight writes both; this object was the
 * port's parallel copy, and its comment claiming the ROM "threads the
 * same pair through its own registers" was the mistake - $264BA and
 * $264C0 load the two CELLS' addresses. */

/* The witness for the one field this context cannot serve.
 * See struct sis_121b8_decline. */
struct sis_121b8_decline sis_board_shell_declined;

/* $158CC walks TWO stride-$7C records at $4009A4 and hands each
 * to the dispatcher. Both the base and the stride are the ROM's
 * own, read off $158CE as `move.l #$004009A4,D3` and confirmed
 * a second way: stepping the real board through $158CC with
 * tests/phosphor/harvest.rhai names $4009A4 and nothing else in
 * that frame.
 *
 * WHAT THE DISPATCHER NEEDS DEPENDS ON THE RECORD. $158F6 tests
 * +0x18 first and returns on 0, so a dead table reaches none of
 * the fields below. A +0x18 of 2 takes the respawn path, which
 * is `rsp`, `sst` and `sight`; anything else live takes the
 * mover and then the $121B8 shell.
 *
 * In every state this board dispatches the two records are 0:
 * measured, not argued - $4009A4 +0x18 reads 0 after 2606
 * frames, and the harvest's passive run through $158CC is 389
 * steps against 25335 for a planted live record. So the deep
 * fields below are transcribed and UNEXERCISED, and the shell
 * is declined rather than guessed.
 *
 * `rsp` and `sight` are not re-derived: they are the same
 * closure board_19baa already carries, so one transcription
 * serves both and a correction to either reaches both. */
const struct sis_158cc board_158cc = {
    .mem = 0x00000000u,
    /* No `.marb`: $158CE's $4009A4 is sis_marbrec, and the walk reaches
     * its two records rather than being handed the base. */
    .mv = {
        .mem = 0x00000000u,
        .wbase = 0x400018u,  /* $18444 walks the PLAYER slots */
        /* A VALUE where the ROM reads w($400396). The struct
         * takes a count rather than a cell, so a one-player
         * game walks one extra record here; that record is dead
         * at +0x18 and the scan skips it, so the answer is the
         * same and only the trip count differs. */
        .nslots = 2,
        .cslots = 2,
        .eff6 = 0x1EFF6u,    /* $18496 target pointers */
        /* The $261D4 rescale curve, the $2861C accum bit and the
         * slot-identity flag were spelled here - the first two as
         * literal addresses. sis_dampen reads both out of the map now
         * and makes the identity test itself, and it computes the same
         * 0 this wiring asserted: marble slots never equal a player
         * base, so the ROM's test never fires for the slots this
         * mover walks. */
    },
    .rsp = board_19baa.ground,
    .shell = NULL,
    /* The object, not a reach into another context's innards: this
     * used to borrow board_19baa.a40.e42's embedded copy because the
     * macro left no object to name. */
    .sight = &sis_board_sight,
    .declined = &sis_board_shell_declined
};

/* ---- $1493C's foe walk ---- */

/* `sis_board_foe_declined` STOOD HERE - the witness for the fold mode
 * 2 would run, kept separate from the marble one so a decline named
 * which walk reached it. Nothing declines that fold any more; see the
 * note on board_foestep below. */

/* $1493C ticks the four stride-$60 slots at $401302 in order,
 * and owns nothing else: the count and the stride are the
 * ROM's. Harvesting $1493C with one live foe is 9275 steps and
 * names $401302 along with the player table, the count word,
 * the two publish cells and the scroll reference - the set
 * below, minus the paths that fixture did not take.
 *
 * SAME SPLIT AS THE MARBLE WALK. sis_foetick returns on a
 * +0x18 of 0 before it reads anything, and all four slots are 0
 * in every state this board dispatches: measured, $401302 +0x18
 * through +0x1C2 +0x18 all read 0 after 500 frames. So the
 * fields below are transcribed and unexercised, and the one
 * that would cost a whole sis_121b8 is declined.
 *
 * The respawn and the sight are board_19baa's again. `tab`,
 * `savex` and `savey` are the three fields no harvest reached,
 * so they carry what the header records and are the first
 * things to re-read if this walk ever goes live. */
/* $150D0's packer: the sight tables, and nothing else. The three
 * harvested cells - $400690, $400692, $40097E - are the display pair
 * and the scroll reference, which dchain_pkpack reaches absolutely now
 * along with the five other ports that build the same pack. */
static const struct sis_150d0 board_foepack = {
    .sight = &sis_board_sight
};

/* $25E7C's FOLD NEEDS NO WIRING AT ALL NOW, and the history is worth
 * keeping because it is the clearest case in this file of a context
 * costing more than it carried.
 *
 * `.d` WAS A WHOLE struct sis_121b8 - 33 fields with an embedded
 * sis_t6g and sis_29cce - and sis_25e7c read exactly ONE of them,
 * `eef8`. $1EEF8 is referenced at $25EE4 and $25EF6, both inside
 * FUN_00025e7c, and the map already carried it as the rescale curve
 * because $261BC reads the same table. Everything else in that
 * routine is arithmetic on the record.
 *
 * BECAUSE IT COST A WHOLE sis_121b8 IT WAS DECLINED, AND DECLINING IT
 * WAS A REAL BUG. $14E92's catch scan copies the marble's own
 * velocity into a foe and sets mode 2, so the next tick ran foe_step,
 * skipped this fold, and left the foe carrying undamped marble
 * velocity: Marble Munchers flew. It cost the $14966 substitution a
 * revert (212e44a) before the field was looked at.
 *
 * SO THE DECLINE WAS NEVER A TIDY GAP - it was 32 unread fields
 * hiding one that mattered. The routine takes a record and a mode
 * now; there is no pointer to wire, nothing optional, and nothing to
 * count. */
const struct sis_foestep board_foestep = {
    .mem = 0x00000000u,
    .eff6 = 0x1EFF6u,   /* four target pointers */
    .slots = 0x400018u, /* harvest: the player table */
    .count = 0x400396u, /* harvest */
    .avail = 0x400397u, /* the byte beside it */
    .foes = 0x401302u,  /* harvest, and $1493C's own literal */
    .sdis = 0x4003B8u,  /* $158B0 disable word */
    .slatch = SIS_SND_LATCH_ADDR, /* stand-in */
    .lvl = 0x400394u,
    .none = 0u,         /* sis_waynear ignores it */
    .rsp = board_19baa.ground
    /* `.d` AND `.declined` STOOD HERE. See the note above: the one
     * field of thirty-three that mattered was $1EEF8, and sis_25e7c
     * reaches it itself now, so there is no pointer to wire and no
     * decline to count. */
};

const struct sis_foetick board_foetick = {
    .step = &board_foestep,
    .tab = 0x2255Au,   /* UNCONFIRMED by harvest: the chase path */
    .savex = 0x400684u, /* UNCONFIRMED: same path */
    .savey = 0x400688u, /* UNCONFIRMED: same path */
    .pack = &board_foepack
};

/* ---- $251DE's player supervisor ---- */

/* The witness for the respawn it cannot perform. */
struct sis_251de_calls sis_board_251de_calls;

/* $1BBAA's guard leaf, every field read off its own
 * instructions. The harvest stops at $1BBC6 because the armed
 * flag is clear on a cold board, so only `state`, `classes`,
 * `flag` and `base` show up there; the other three come from
 * the listing. */

/* $251DE walks the player slots once a frame. Its guard leaf
 * runs unconditionally, so THAT part is exercised on this board
 * every frame rather than merely transcribed - the first wiring
 * here of which that is true.
 *
 * The respawn is a different matter. It needs a live slot whose
 * +0x20 word clears a threshold the level also gates, and the
 * slots are dead here, so `land` is null and the respawn is
 * declined and counted. `rsp` is board_19baa's again and is
 * only read from inside that declined path, so it rides along
 * costing nothing.
 *
 * Harvested with both slots dead, which is this board's state:
 * 599 steps, no exceptions, naming $400018, $400394, $400396
 * and $40076C with $1BBAA and $24AAE. A harvest with a LIVE
 * slot is worthless here and worth saying so - it reaches
 * $253EC, which is unported, and from there the whole frame;
 * that run blew its 300000 step budget and took an exception,
 * and its address list was the machine's, not this routine's.
 *
 * The award tables are the ones board_19baa's kill block
 * already names. */
const struct sis_251de board_251de = {
    .mem = 0x00000000u,
    .slots = 0x400018u,   /* harvest */
    .nplay = 0x400396u,   /* harvest */
    .level = 0x400394u,   /* harvest */
    .state = 0x400390u,   /* $253A6, the game-over word */
    .scrollx = 0x400462u, /* $252AA */
    .scrolly = 0x400466u, /* $252B8 */
    .g696 = 0x400696u,    /* $252CE */
    .g698 = 0x400698u,    /* $252C8 */
    .f472 = 0x400472u,    /* $252E8 */
    .snd_dis = 0x4003B8u,
    .snd_latch = 0x401C48u,
    .accflag = 0x40039Cu, /* $2861C, as the kill block has it */
    .awtab2 = 0x23CD4u,   /* $285C2 award deltas */
    .awtab3 = 0x23CF6u,   /* $285DE award longs */
    /* .arm is gone with board_arm: sis_1bbaa names its seven cells
     * itself now, so sis_251de has nothing to hand it. */
    .land = NULL,         /* declined; the slots are dead */
    .rsp = board_19baa.ground,
    .calls = &sis_board_251de_calls
};

/* The witness for the half this board cannot serve. */
struct sis_13ee6_calls sis_board_scroll_calls;

/* $1A668's two lookup tables, both read straight off the running
 * ROM rather than the listing: break on the decoder in attract
 * flow, and after the two LEAs at $1A678 and $1A67E the register
 * file holds A0=$2499A and A5=$249DA.
 *
 * They are NOT arguments. The caller pushes three longs - the
 * destination, the bit stream and the pen base - and the stack
 * past those holds the caller's own locals, which is what makes
 * them look like a fourth and fifth argument from the frame.
 *
 * The spans agree with how our decoder indexes them: `(code >> 4)
 * & 0x3E` reaches 62 so tA is 32 words, `(code >> 9) & 0x0E`
 * reaches 14 so tB is 8, and $2499A + $40 lands exactly on
 * $249DA, the two being adjacent.
 *
 * Both are inside the $1D35F-$251DD run tools/extents.py cuts, so
 * our image already carries them, byte-identical to the real ROM
 * at both addresses - which is incidentally the one check that
 * the run was cut at the right offset. The linker only asserts
 * its size, and a cut a byte off would shift every table inside
 * it in silence.
 *
 * tB's last four words read as ASCII - the self-test's "Game
 * Difficulty" string begins inside the 16 bytes - so the high
 * half of that mask is either unreachable or the table is
 * shorter than the mask implies. Nothing here reaches it; a
 * caller that does wants that settled first. */
static const struct sis_tilemem board_tiles = {
    .mem = 0x00000000u,
    .tilebit = 0x0800E4u,
    .penbase = 0x02BE18u,
    .tA = (const uint8_t *)0x02499Au,
    .tB = (const uint8_t *)0x0249DAu
};

/* $2FFB8's bank word, the pair the paint half brackets itself
 * with. The window read is discarded; only the table matters. */
static const struct sis_accessword board_scrollbank = {
    .mem = 0x00000000u,
    .window = 0x080000u,
    .table = 0x080080u
};

/* $13EE6, the scroll driver. Every address here is one
 * diff_13ee6 stages against the real ROM across nine vectors, so
 * the set is pinned harder than a harvest would pin it: a wrong
 * cell would have shown up as a disagreement there first.
 *
 * `trans` is null and counted: the transition wants a whole
 * $144E4, six sub-contexts with the placers and the seeder among
 * them, which is not a wiring question. `tiles` is wired, so the
 * decode runs for real on this board.
 *
 * AND THE DECLINED `trans` IS REACHED, CONSTANTLY, which is what makes
 * $13EE6 unsubstitutable rather than merely expensive. $14460 is the
 * `jsr $144E4` inside it - the `move.w d5,$400000` right after it is
 * machine.c's `wr_w(mem, t->scroll, d5)` - and the census enters it
 * 404 times from frame 532, against $13EE6's own 611 entries. Two
 * calls in three take the transition. wirecheck lists this decline
 * among its nine and says "confirm it before trusting it either way";
 * the summary's "(0 reachable)" means none PROVEN reachable by the
 * static walk, not none reachable. This is the measurement.
 *
 * THE RAMP IS REAL DATA AND IT IS IN OUR IMAGE. $1F1CA falls
 * inside the $1D35F-$251DD run tools/extents.py cuts and
 * cartdata.S .incbin's, so the linked ROM carries the ROM's own
 * bytes there: steps 1, 2 and 4, then 72, 168, 16 and 48.
 * Checked with objdump against the link, not assumed from the
 * section layout.
 *
 * It goes unconsulted on this board all the same, for a reason
 * one level earlier: the slot scan finds nothing live, so the
 * accumulator holds its seed and an unarmed frame returns before
 * any step is picked.
 *
 * The paint half runs whenever `rowreq` asks, decodes a row
 * through those tables and blits it, which is why ourboot plants
 * a request rather than reading a counter: with the decode wired
 * there is no decline left to count. */
const struct sis_13ee6 board_13ee6 = {
    .mem = 0x00000000u,
    .step = 0x40000Au,
    .dir = 0x400004u,
    .pendw = 0x40000Cu,
    .scroll = 0x400000u,
    .total = 0x40097Cu,
    .h97e = 0x40097Eu, /* the same cell as `total`, by design */
    .gate = 0x400010u,
    .armed = 0x400008u,
    .rowreq = 0x400006u,
    .state = 0x400394u,
    .nplay = 0x400396u,
    .slots = 0x400018u,
    .pib = 0x400474u,
    .tab = 0x01F1CAu,
    .bank_in = 0x400664u,
    .bank_out = 0x400662u,
    .rowbuf = 0x400706u,
    /* An integer-to-pointer cast rather than one off the byte
     * base, which would widen a uint8_t* and trip -Wcast-align.
     * Must name the same row as `rowbuf` above. */
    .rowbufp = (uint16_t *)0x400706u,
    .cur974 = 0x400974u,
    .cur978 = 0x400978u,
    .hdr = 0x02BE14u,
    .bits = 0x0800E4u,
    .pens = 0x02BE18u,
    .vram = 0xA00000u,
    .bank = &board_scrollbank,
    .tiles = &board_tiles,
    .trans = NULL,
    .calls = &sis_board_scroll_calls
};

/* ---- the display-list builder's tables ---- */

/* $26F3E's table set, every address verified rather than inferred
 * from its field name. Two methods, because neither alone was
 * enough.
 *
 * A HARVEST ONLY SEES WHAT EXECUTES. Four runs - attract, deep
 * attract, coined, and the trackball program - agreed on the same
 * ten addresses and no more: the queue never held more than four
 * live entries and only record types 1 and $2C ever appeared, so
 * the per-entry switch's own tables were never touched. The
 * harvest is what confirms $4003B0, $400A9C, $4003AE, $4003BC and
 * $4003DB; it is not what found the rest.
 *
 * A STATIC SWEEP SEES THE OPERANDS. Disassembling $26F3E through
 * $2822E and collecting every absolute operand finds the tables
 * whether or not their path runs, which is where $40044A, $40044E,
 * $400452, $40098C and the seven box tables come from. The sweep
 * steps two bytes at a time rather than by instruction, since the
 * disassembler reports no lengths, so it over-produces and each
 * hit was matched to the field that reads it.
 *
 * t1658 IS $401658 AND THE NAME NEARLY MISLED ME. $27E86 loads
 * $401650, adds the record index, then `lea $C(A1),A5` and reads
 * words at A5+0 and A5+2, adding $18 and $10. display.c reads
 * row+4 and row+6 and adds the same $18 and $10, so row+4 is
 * $401650 + idx*$10 + $C and row itself is eight past the base.
 * The $C in the instruction is the same cell reached from four
 * bytes further in, not a different offset.
 *
 * NOT YET ATTACHED TO ANYTHING, and here is what is left.
 *
 * $26F3E TAKES NO ARGUMENTS. $28CDC and $28CE8 are a bare `jsr
 * $26F3E` with nothing pushed, so every one of our seven
 * parameters - list, count, opt_ae, ext, pages - is an address the
 * ROM sources internally and our signature merely lifts out. An
 * earlier read of this took the stack under a $26F3E entry for an
 * argument frame and came away with $A03FFE for `list`; that was
 * residue, not arguments, and it is wrong.
 *
 * `list` IS THE QUEUE. $26F58 loads #$4003BC and walks it to the
 * $4003DB bound, and sis_sort_by permutes the same bytes, so
 * olist's `queue` and sis_build's `list` name one 32-byte table
 * with two readers - the same shape as $40098C having three.
 *
 * `count` IS $400406, settled by reading the emitter. $26F46
 * loads A4 with $1A8D2 and $27ECA calls through it, so $1A8D2 is
 * the emitter; $1A8FE reads $400406 as a WORD into D7, $1A9A0
 * bumps D7 once per emitted triplet, and $1A9C0 stores it back.
 * It is not an absolute operand in $26F3E because the cell belongs
 * to the callee. The earlier $4003B2/$4003B4 guess, from registers
 * at one natural entry, was wrong.
 *
 * sis_ext_tables IS ALSO OPEN, and differently: its fields are
 * arrays of pointers, not addresses, so wiring it needs a decision
 * about casting the ROM's long-tables directly rather than another
 * address hunt.
 *
 * These are exported rather than static so the verified half is in
 * the build and not in a scratch file. */
const struct sis_btables board_btables = {
    /* `.mem = 0` stood here, which is what an image base is on this
     * target - and the tell that it was never a choice. sis_build
     * reads every address through SIS_AT now. */
    .b0 = 0x4003B0u,    /* harvest, and its own comment agrees */
    /* `.idmap = 0x01F0E2u` stood here, the $1A7A8 sort's lookup. Both
     * its readers take it from the map now, so the literal is gone. */
    .eff6 = 0x01EFF6u,  /* these seven are board_spawn.box's, */
    .effe = 0x01EFFEu,  /* independently confirmed by the sweep */
    .f006 = 0x01F006u,
    .f07a = 0x01F07Au,
    .f096 = 0x01F096u,
    .f0ba = 0x01F0BAu,
    .f016 = 0x01F016u,
    .t1658 = 0x401658u, /* derived above; stride $10 */
    .t098c = 0x40098Cu, /* sweep; stride 12 */
    .t0996 = 0x400996u, /* the same stride-12 table at +$A */
    .ta09c = 0x400A9Cu, /* sweep and harvest; board_helper's base9c */
    .r444a = 0x40044Au, /* sweep */
    .r444e = 0x40044Eu,
    .r4452 = 0x400452u
};

/* The builder's page cursors. UNINITIALIZED ON PURPOSE, and the
 * first version of this was wrong in three ways worth recording so
 * the mistake is not made again.
 *
 * $4003F6, $4003FA, $4003FE and $400402 are not buffers, they are
 * POINTER CELLS. $1A8D6 reads them with `moveal $4003fa,%a1` - the
 * long AT the cell, not the cell - and $1A9A8 stores the advanced
 * cursors back. Wiring the cell addresses as the pointers, which
 * is what the field names invite, would have the emitter writing
 * sprite words over the four cursors themselves.
 *
 * THEY ARE PER-FRAME STATE, NOT CONSTANTS. $27028 and four
 * siblings inside $26F3E write them from the page select, and
 * measured on the board at frame 400 they hold $A0220E, $A0228E,
 * $A0230E and $A0238C - video RAM, one page base plus an offset,
 * from the four bases $A02000/$A02080/$A02100/$A02180 the sweep
 * found in the same routine.
 *
 * AND THE STRUCT IS MUTABLE, which is why sis_28ca6's field is not
 * const. sis_build reads the four cursors into its emitter and
 * fills SIS_BUILD_INDEX_WORDS entries through `ix`. An initialized
 * global here overflows CART by exactly its twenty bytes because
 * .data has no region, so it lives in .bss uninitialized.
 *
 * THE PAGE SELECT THAT FILLS IT, read off $26FC6 through $2704E:
 *
 *     d3 = ((opt_ae ^ 8) & 8) << 5        0 or $100
 *     f6 = $A02000 + d3 * 2
 *     fa = $A02080 + d3 * 2
 *     fe = $A02100 + d3 * 2
 *     ix = $A02180 + d3 * 2 - 2           $2704C subtracts the 2
 *     count cell cleared                  $27054, `clrw A3@`
 *
 * The ROM re-reads $4003B0 for this rather than keeping the word
 * it just wrote, which display.c already notes at the publish.
 * Checked against the board at frame 400, where the count was 7
 * and so every cursor had advanced $E: $A0220E, $A0228E, $A0230E
 * and $A0238C, which is the formula plus that advance to the byte.
 *
 * AND THE PORT ALREADY DOES THE SELECT - it is an INDEX, not an
 * offset. display.c picks `&pg[((opt_ae ^ 8) & 8) != 0]`, so the
 * two pages the ROM reaches by adding 0 or $200 are two array
 * elements here, and the whole thing is static after all. Bit 3
 * SET selects page 0 and clear selects page 1, which is why the
 * board measured at $A022xx: page 1 was live that frame.
 *
 * Each element is the four cursors the ROM writes plus the index
 * buffer. `ix` is A0's value at the $26FF8 fill, the buffer base;
 * `ib` is the $400402 cell, which $2704C stores two back from that
 * base and $1A8F8 loads into A4. The two-back is the ROM's and
 * diff_26f3e pins it. */
const struct sis_bpage board_bpage[2] = {
    /* Page 0: option bit 3 set, so the bases unshifted. */
    {.f6 = (uint16_t *)0xA02000u,
     .fa = (uint16_t *)0xA02080u,
     .fe = (uint16_t *)0xA02100u,
     .ix = (int16_t *)0xA02180u,
     .ib = (int16_t *)0xA0217Eu},
    /* Page 1: bit 3 clear, every base $200 on. */
    {.f6 = (uint16_t *)0xA02200u,
     .fa = (uint16_t *)0xA02280u,
     .fe = (uint16_t *)0xA02300u,
     .ix = (int16_t *)0xA02380u,
     .ib = (int16_t *)0xA0237Eu}
};

/* $1B12A's nine tables - the routine $28CA6 runs over every record,
 * ported as sis_extents. A static sweep of $1B12A through $1B5A6
 * finds exactly nine absolute operands and the struct has exactly
 * nine fields, which is the cleanest match in this file.
 *
 * The seven ROM tables are pointer tables, and these are their
 * ADDRESSES: sis_extents reads an entry through SIS_AT and chases it
 * the same way, so one spelling serves the board and a host fixture.
 * It held native pointers once, which cost the host every chased path
 * - four bytes in the image cannot carry a 64-bit address - and that
 * is what the second port of $1B12A existed to work around.
 *
 * THE TWO RAM BASES BOTH CARRY A DISPLACEMENT THE NAME HIDES, the
 * same trap t1658 set. The sweep reports $401650 and $40098C, but
 * $1B272 shifts the index left four and then reads `%a1@(4)`, so
 * w1658 is four past that base at $401654 - and our C reading
 * `w1658 + 2 + i` lands on $401656. Those are board_spawn's r14
 * and r16 exactly, which is its "read at +4 and +6" note arriving
 * from a second direction. $1B2C8's own read is `%a1@` with no
 * displacement, so w098c is the base unmodified. */
/* Not static: board_117b2 in board.c wants it too, the same way
 * board_btables and board_bpage are already exported. */
const struct sis_ext_tables board_ext = {
    .eff6 = SIS_EXTAB_T1_ADDR,
    .effe = SIS_EXTAB_T2_ADDR,
    .f006 = SIS_EXTAB_T4_ADDR,
    .f07a = SIS_EXTAB_T0E_ADDR,
    .f096 = SIS_EXTAB_T789_ADDR,
    .f0ba = SIS_EXTAB_T0F_ADDR,
    .f016 = SIS_DRIVETAB_ADDR,
    /* The row records sit inside sis_cells, which the map will not let
     * a second cell overlap, so this is the offset it is: $401650 is
     * where sis_extab_t0e's records end and $1B272 reads four past it. */
    .w1658 = SIS_CELLS_ADDR + 0xBB8u,
    .w098c = SIS_HUDREC_ADDR
};

/* $28CA6, the display-list builder's wrapper, now that every field
 * it wants is settled. It zeroes all 31 records, runs $1B12A over
 * each, terminates every queue byte, builds twice and waits a
 * frame.
 *
 * `queue` and `list` ARE ONE TABLE. $28CB0 walks $4003BC writing
 * terminators and $26F58 loads the same address to read them, so
 * the wrapper's queue and the builder's list name the same 32
 * bytes - the shape $40098C already has with three readers.
 *
 * NOT ATTACHED YET. Its consumer is $11428's clear, which also
 * wants a text-layer base that $28C7E takes through bios_tpoke
 * rather than as a cartridge constant. Exported so the finished
 * context is in the build rather than waiting on that. */
const struct sis_28ca6 board_olist = {
    .mem = 0x00000000u,
    .recs = 0x4001DCu,   /* 31 records, stride 14 */
    .queue = 0x4003BCu,  /* one terminator byte each */
    .f3f0 = 0x4003F0u,   /* bumped before each build */
    .f39a = 0x40039Au,   /* raised before the wait */
    .ext = &board_ext,
    .build = &board_btables,
    .pages = board_bpage,
    .list = (uint8_t *)0x4003BCu,   /* the queue again */
    .count = (uint16_t *)0x400406u, /* the emitter's word */
    .opt_ae = 0x4003AEu,
    .tick = (volatile uint8_t *)0x400016u,
    .counter = (volatile uint8_t *)0x4003F0u
};
