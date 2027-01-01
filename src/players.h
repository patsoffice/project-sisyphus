/* The player slot record: two on a $E2 stride at $400018.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A STRUCT BECAUSE ATARI'S SOURCE READ ONE, and the instruction stream
 * is what says so. $259B4 opens with
 *
 *   $259B8  movea.l #0x400018,A2
 *
 * and then reaches every field through that register: `(0x18,A2)` for
 * the status, `(0xc,A2)` and `(0x10,A2)` for the position, `(0x70,A2)`
 * and `(0x71,A2)` for the cursor, advancing A2 by $E2 per slot. A
 * pointer walked with member offsets is a struct in the source it was
 * compiled from. $1BAB2 and $1BB08 are handed the same pointer on the
 * stack and read at the same offsets.
 *
 * Contrast the cells: $400690, $4006A2 and the rest are read as
 * `move.w (0x00400690).l`, an absolute address with no base register,
 * which is a GLOBAL VARIABLE and is declared as one in build/recmap.h.
 * Nothing here should hold a field the ROM reaches that way.
 *
 * ONLY FIELDS WITH A READER. This struct named sixty-six, sixteen of
 * them `unk_`, carried over from src/records.h with the ports that
 * read them; forty-three had no live reader at all. A field name with
 * no reader is not free: it reads as a finished map, and two of the
 * bugs this project has had were an offset named as the wrong thing.
 * The gaps below are spelled as reserved bytes rather than guessed at,
 * and a field earns a name when a routine that reads it lands.
 *
 * THE GAPS ARE CHECKED. sizeof against the $E2 stride is asserted in
 * build/recmap.h, so a reserved run of the wrong length fails the
 * build rather than silently shifting every field after it.
 */
#ifndef SISYPHUS_PLAYERS_H
#define SISYPHUS_PLAYERS_H

#include <stddef.h>
#include <stdint.h>

#include "membus.h"  /* sis_ptr, for the animation pointer at +$CC */
#include "memmap.h"
#include "countdown.h" /* struct sis_timer, the record's own at +$6A */
#include "mobrec.h"  /* sis_mob_head, which this record shares */
#include "romabi.h"


/* One of the four segment sprites a marble's surface pattern is drawn
 * with. $1C014 projects the eight rose directions to the screen, sorts
 * them by column and takes the sorted pairs: each pair becomes one of
 * these, the sprite chosen for the slope of the line between them.
 *
 * THE WRITE ORDER IS x, y, THEN code, which is $1C5EE, $1C602 and
 * $1C60A. Said because it is visible in a write trace and tells nobody
 * anything about the layout: the ROM holds a base in A2 and stores at
 * +2, +4 and +0 off it, then advances by 6. */
struct sis_oridesc {
    int16_t code;           /* +$0  from sis_oritab, bit 15 set when the
                             * pair descends: $1C5E2 adds $8000 */
    int16_t x;              /* +$2  the sorted pair's first column */
    int16_t y;              /* +$4  its row, plus sis_oribias[rise] */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_oridesc) == 6);
SIS_LAYOUT_ASSERT(offsetof(struct sis_oridesc, x) == 2);
SIS_LAYOUT_ASSERT(offsetof(struct sis_oridesc, y) == 4);

struct sis_player_rec {
    union sis_fixed vel_x;   /* +$00  folded into pos_x */
    union sis_fixed vel_y;   /* +$04 */
    union sis_fixed unk_08;  /* +$08  cleared with the velocities */
    union sis_fixed pos_x;   /* +$0C  $259A2 writes, $1BB08 reads */
    union sis_fixed pos_y;   /* +$10 */
    union sis_fixed ground;  /* +$14  $1CC62's answer, hop arc in the high word */
    uint8_t status;          /* +$18  ZERO IS DEAD; every tick tests it */
    /* +$19 is the index within this record's own array: $10392 stores
     * its loop counter here. Not a global object id. */
    uint8_t index;           /* +$19 */
    uint8_t mode;            /* +$1A  drives the dispatch */
    /* +$1B IS THE REGION THE MARBLE IS IN, AND THE NAME IS ITS
     * INITIALIZER. It is copied from spawn element byte 6 when the marble
     * is placed, which is what this comment used to claim was the whole
     * story: "a per-spawn attribute out of level data rather than a type
     * the code assigns". $1365C disproves both halves. That routine
     * recomputes this byte from the per-level boundary table at $1EB16
     * every time the marble's tile changes, writes it at $1378C or
     * $13796, and then calls $13966 only if the value is new. So the code
     * assigns it constantly and the spawn point supplies only the first
     * one.
     *
     * IT WAS CALLED spawn_attr UNTIL $1365C WAS READ, which is the name
     * that produced the wrong comment: given the initializer's name, a
     * per-spawn reading of the field follows, and nothing in the field's
     * own declaration contradicts it. sis_respawn_attr keeps that name
     * and is right to, holding the attr byte of whichever spawn list
     * entry the search chose: the seed, written once. */
    uint8_t region;      /* +$1B */
    /* THE SHADOW FLAG. $12820 clears it before the window is even
     * read and $1283A sets it to 1 for a slot inside, so a slot that
     * fails the window comes back clear whatever it held before. */
    uint8_t shadow;          /* +$1C */
    /* WHICH SPAWN GROUP THE SEARCH IS LOOKING FOR, matched against a
     * sis_respawn_pt's `attr`. A displacement scan finds exactly three
     * $001D operands in the cartridge, and two are the readers of this
     * byte: $26306 in $262B2 and $2638A in $2637A, which run one after
     * the other on the same record. NOTHING WRITES IT in that form, so
     * it arrives either from a wider clear of the record or through a
     * base this scan does not see.
     *
     * The two readers do not agree on the value they match. $2637A
     * takes it as it stands; $262B2 subtracts one first, unless it is
     * zero. Both sign-extend with `ext.w`, so it is SIGNED, and a group
     * of $FF would be -1 rather than 255.
     *
     * old-ports/respawn.h called it respawn_group on the same evidence,
     * which is why the name is kept rather than re-coined. */
    int8_t respawn_group;    /* +$1D */
    /* THREE PACKED SCREEN POSITIONS, MOST RECENT FIRST, and $1B9CC is
     * what proves they are one array rather than the four separate
     * fields this used to declare. That routine ends in a shift:
     * $1BA84's loop runs the counter from 2 down to 1 and copies
     * `(0x1e,A2)[n]` from `(0x1e,A2)[n-1]` with the index scaled by
     * FOUR, then $1BAA8 stores the new value at +$1E. A base of +$1E,
     * a stride of 4 and three slots is an array, and nothing else
     * explains an index scaled by four.
     *
     * ITS WIDTH IS A LONG, which is how the old declaration went
     * wrong: $1BAA8 is `move.l D3,(0x1e,A2)` and covers +$1E through
     * +$21, so the two bytes this file called `res_1D[1..2]` and the
     * word it called `screen_y` at +$20 were the two halves of ONE
     * entry. $1BA7A and $1BA7E confirm the width from the other side,
     * comparing the candidate against +$1E and +$22 with `cmp.l` to
     * drop a repeat before it is pushed.
     *
     * WHICH HALF IS WHICH comes from the readers, not from the name.
     * $12824 reads +$20 as a word and $12830 and $12834 bracket it
     * against -$10 and $100 with signed branches, which is the
     * 240-row display with room above the top: that is a screen ROW,
     * and it is the LOW word. $1B9CC builds the long as `(hi << 16) |
     * (lo & 0xFFFF)` at $1BA72, and its `hi` is `sis_pub_y -
     * sis_pub_x + $88` while its `lo` carries `-(sis_pub_x +
     * sis_pub_y) / 2`. A difference of the two world axes against
     * half their sum is the standard isometric projection, so the
     * high word is the column.
     *
     * $25AA4 AND $25AA8 CLEAR ONLY THE LAST TWO, which is why this
     * file used to read them as a pair of loose longs. They clear
     * trail[1] and trail[2] and leave trail[0] alone, which is a
     * history being dropped without disturbing where the record
     * currently is. */
    union sis_screenpos trail[3]; /* +$1E..$29 */
    /* +$2A, THE HEIGHT A FALL IS MEASURED FROM, and two routines
     * together are the evidence. $253BC copies +$14 into it while
     * support_state is zero, so it tracks the ground under the marble
     * for as long as the marble has support. $121B8 then reads it
     * twice and only while support_state is 2: once to end the fall,
     * `+$2A - +$14 > $800000` being far enough to lose the marble, and
     * once on landing, where `|+$2A - ground| >> $F` is the argument
     * to $25C74. Written while supported and read while falling is the
     * whole of what it is. */
    union sis_fixed fall_from; /* +$2A */
    /* +$2E AND +$30, THE TILE THE FALL STARTED OVER. $121B8 writes the
     * pair from sis_tile_x and sis_tile_y in the same breath as it
     * sets support_state to 2, which is the one moment a fall begins.
     *
     * AND $160F6 IS THE READER, found when that routine was ported.
     * It measures `sis_tile_x - +$2E` and `sis_tile_y - +$30`, takes
     * both absolute, and only ranks the support heights when the pair
     * is within one tile: the marble has to still be over the tile it
     * settled on. THE NAME IS NOW TOO NARROW, because $160F6 also
     * WRITES the pair when support is GAINED, with support_state going
     * to 1, not only when a fall begins. Anchor tile is what it is;
     * the name is kept because playerstate.c spells it. */
    int16_t fall_tile_x;     /* +$2E */
    int16_t fall_tile_y;     /* +$30 */
    /* WHERE THE MARBLE LAST WAS, IN TILES, and the origin $2637A
     * measures its spawn-point search from.
     *
     * $253BC writes both, from the fixed-point position at +$C and +$10
     * shifted right by $13: sixteen to drop the fraction and three more
     * to go from pixels to tiles. It writes them ONLY while
     * support_state is zero, so this is the last position the marble
     * held in its ordinary state rather than its position now. The same
     * guarded copy takes +$14 into +$2A and the spawn group from +$1B
     * into +$1D, which is why those three move together.
     *
     * SIGNED, because $263D2 and $263EC subtract the point's tile from
     * them with `sub.w` and test the result with `tst.w`/`bge`: the
     * difference is read as signed, and a tile index is only 0..255, so
     * the sign has to come from these. */
    int16_t last_tile_x;     /* +$32 */
    int16_t last_tile_y;     /* +$34 */
    uint8_t support_state;   /* +$36 */
    /* +$37, THE SUPPORT MASK, and it held res_37 until $160F6 was
     * ported. That routine scans the four directions and four
     * diagonals into an 8-bit mask and stores it here whenever it
     * settles the slot, clearing it first if support_state was zero,
     * and it reads the byte back to decide whether the mask CHANGED -
     * which is the one thing that moves support_state to 1. So the
     * writer and the reader are the same routine, which is why nothing
     * named it while that routine was Atari's. */
    uint8_t support_mask;    /* +$37 */
    /* +$38, FIVE TRIPLES, WHICH IS WHERE MODES 0 AND 1 PUT THEM.
     * $264D8 points the cursor here. Thirty bytes reaching +$55,
     * which is the last byte the run this replaced covered. */
    struct sis_sight_tri sight[5]; /* +$38..$55 */
    uint8_t drag;            /* +$56 */
    uint8_t countdown;       /* +$57 */
    uint8_t cls;             /* +$58 */
    uint8_t unk_59;          /* +$59  cleared with cls above level 2 */
    const struct sis_frame *const *script_5A SIS_BE; /* +$5A */
    uint8_t res_5E[1];       /* +$5E */
    /* THE PAIR $25BAE PARKS BESIDE script_5A, written in the same
     * breath as the script pointer above: its sub-op 2 arm clears +$5F
     * and stores 2 in +$60, its sub-op 9 arm clears +$5F and stores 4.
     *
     * $25FC2 IS WHAT CONSUMES THEM, and this note used to say nothing
     * read them. It adds one to +$5F every call and steps the script
     * when +$60 is no longer greater, so +$60 is how many calls a frame
     * is held for and +$5F is how many it has had. A sub-op asking for
     * 2 is asking for every other call. */
    uint8_t anim_tick;       /* +$5F  calls this frame has had */
    uint8_t anim_rate;       /* +$60  calls each frame is held for */
    uint8_t res_61;          /* +$61 */
    /* +$62. A SECOND SCRIPT POINTER, advanced on its own counter:
     * $26016 adds four to it when +$66 reaches one, which is every
     * call, and $26050 points it at sis_anim_aux when the main script
     * reaches frame 9. Nothing here reads what it points at. */
    const struct sis_frame *const *anim_aux SIS_BE; /* +$62 */
    uint8_t anim_aux_tick;   /* +$66 */
    uint8_t effect_on;       /* +$67 */
    /* +$68. A SIGNED NUDGE ON THE COLUMN, read only by $26F3E's last
     * emit: $277B8 is `move.b ($68,A5),D0b` then `ext.w`/`ext.l` before
     * the add, so the sign is the instruction's and not a reading of
     * ours. It shifts where flag_d8's sprite is drawn relative to the
     * record's own column and nothing else touches it. */
    int8_t col_bias;         /* +$68 */
    /* +$69. NOT PADDING: $285B0 stores $FF here in the same breath as
     * it clears col_bias. Nothing in the ROM reads it back, $26F3E
     * included, so what it is for is open. */
    uint8_t unk_69;          /* +$69 */
    /* +$6A. THE LEVEL CLOCK, in seconds, and the name is what it is
     * SPENT on rather than what it holds: $28C66 counts it down once
     * every 60 frames, and the number at the top of the screen holds
     * the same value frame for frame. $18A88 then pays it out at a
     * thousand each, which is the losses note below.
     *
     * IT ALSO GOES UP. $19348 adds three for every level 5 creature the
     * marble squashes, so the squash is worth three seconds and the
     * three thousand they become. Survives above level 2. */
    /* +$6A THROUGH +$6F ARE ONE TIMER, and countdown.h said so before
     * this struct did: $28A96 hands $28C38 the global clock at $40039E
     * and then this one, once per slot. These were five separate
     * fields, four of them named for their offsets, and each of the four
     * confirms the layout on its own:
     *
     *   - the bonus above counts DOWN once a second, which is `secs`.
     *   - $25AF4 stored 9 in +$6C, and 9 is what `tenths` reloads.
     *   - all three writers of +$6E stored $FF, which in `sixths` is how
     *     the clock STOPS rather than a count of 255. $18212 is the one
     *     with a story attached: $1815A stops the clock when the chase
     *     script runs out, in the same instruction run that sets
     *     sis_chasetimer.
     *   - +$6F was never touched, and is reserved in the timer too.
     *
     * +$6D IS NOT THE TIMER'S, which is why it is reserved there rather
     * than named: $137F2 copies it from +$6E and $1365C is its only
     * other writer, so the pair is a one-deep history of the stop byte.
     * It is still reachable, as timer.res_3, and src/region.c is where
     * the copy happens.
     *
     * WHAT THE THREE $FF STORES HAVE IN COMMON was the open question
     * here, with $259DA, $259DE and $25AFA grouped as a `def_cur[4]`
     * array and then split apart because nothing indexed the run. Two of
     * the three are the pulse cursors below; the third is this clock.
     * They had the value in common and nothing else. */
    struct sis_timer timer;
    /* +$70. THE MARBLE COLOR PULSE CURSOR, and $FF IS OFF rather than a
     * step. $26BEE reads it, turns it into a word index with `asr.l #2`
     * and `add.l D0,D0`, writes sis_pulsetab0 or sis_pulsetab1 through
     * it into the palette, steps it, and wraps it past $3F. $26C04
     * compares it with $FF first and skips the slot on a match, which
     * is what $259DE and setup.c's seed are saying. */
    uint8_t pulse_slow;
    /* +$71. THE SECOND PULSE CURSOR, read by $26C78 exactly as $26BEE
     * reads the one above it, and $FF is off here too. SLOW AND FAST
     * NAME THE RATE, which is the only thing that differs: $26CAC
     * shifts this cursor by ONE where $26C2A shifts the other by two,
     * and $26CD0 wraps it at $1F where $26C4E wraps at $3F. So both
     * walk 16 words and this one holds each word for two calls instead
     * of four. The tables are byte-identical copies, and the
     * destinations are palette words 11 and 15 rather than 3 and 7. */
    uint8_t pulse_fast;
    uint8_t res_72[2];       /* +$72..$73 */
    /* THE WIND ROSE, AND THE ROM SHOWS BOTH SUBSCRIPTS. $1C408 is one
     * instruction, and its read addresses are slot+$74, +$84 and +$94:
     * its base advances by $10 under the literal `MOVEQ #$3` trip count
     * at $1C442, which is the first subscript. $1C4A4, $1C4B0 and
     * $1C4BC each walk the eight words inside one group, which is the
     * second. $25B40 seeds all three from $1D3F4 and $1D3FC.
     *
     * SIGNED, because the seeds are: the tables hold $FE and $FC, and
     * the six entries $1C402 derives per group are negations and sums
     * of the first two. */
    int16_t rose[3][8];      /* +$74..$A3 */
    struct sis_oridesc ori[4]; /* +$A4..$BB */
    /* +$BC. THE SCORE, and the pair of routines that settles it is
     * $28608 and $28624: the first adds an award to this long and then
     * sets this slot's bit in sis_score_request, and the second walks
     * the slots and hands THIS LONG to the number printer at $28E3C
     * for every bit that is set. One writes what the other displays,
     * which is what rules out an accumulator or a counter.
     *
     * A LONG, not the pair of words the printer's arguments might
     * suggest: $28610 is `add.l D0,$BC(A0)` and $2867E pushes it with
     * `move.l`. The four bytes after it stay reserved - nothing this
     * tree has read touches them. */
    uint32_t score SIS_BE;   /* +$BC */
    /* +$C0. THE THREE INITIALS AND THEIR TERMINATOR, which $11B18 is
     * what settles: it copies the field out into a struct
     * sis_hiscore_rec, lets the player edit it off the trackball, and
     * copies it back only once BIOS $1B4 has taken the entry. Every
     * loop over it stops on a NUL rather than counting to three, so it
     * is a string and not three bytes.
     *
     * NOTHING EVER WRITES THE FOURTH BYTE. $1464A and the boot reset
     * both store 'A' into the first three and leave it, which is only
     * correct because the RAM clear already put a zero there - and is
     * why tests/test_boot.c stages a 'Z' in it and asserts the resets
     * do not move it. */
    uint8_t initials[4];     /* +$C0..$C3 */
    uint16_t score_acc SIS_BE; /* +$C4 */
    /* +$C6..$C9 ARE THE TRACKBALL, two pairs rather than four bytes:
     * $1AC18 reads a raw sample from the port, subtracts the previous
     * one to get a delta, stores the new sample and stores the delta.
     *
     * THE AXES ARE INTERLEAVED THE SAME WAY IN BOTH PAIRS, Y before X,
     * which is what says these are two two-element arrays and not four
     * unrelated bytes: the delta pair is at +$C6 and the sample pair at
     * +$C8, and the X member is the second of each. They are named out
     * rather than declared as arrays because the ROM is UNROLLED per
     * axis - $1AC34 and $1AC86 are separate code with separate literals
     * - so an index would be an invention of ours.
     *
     * SIGNED, because every test $1AC4A onward makes is a signed one
     * and the saturation values are $7F and $80. */
    int8_t ball_dy;          /* +$C6 */
    int8_t ball_dx;          /* +$C7 */
    uint8_t ball_py;         /* +$C8  the previous raw sample */
    uint8_t ball_px;         /* +$C9 */
    /* $1C448 increments this and $1C454 wraps it at 8, one per rose
     * entry; $25B40 clears it. */
    uint8_t rose_phase;      /* +$CA */
    uint8_t unk_CB;          /* +$CB  cleared with the flags */
    /* A POINTER, AND $1C014 READS THE LONG AT IT rather than this long
     * itself: $1C47E is `movea.l (0xcc,A2),A0` and $1C482 compares
     * `(A0)` against $215C6, then $1C494 against $215EA. Those two are
     * the first and fourth records of the 12-byte array at $215C6, so
     * what this points at holds an animation's base and the routine is
     * asking which animation is running. On mode 8 and a match the
     * marble's z is scaled: three quarters for the first, three halves
     * for the fourth.
     *
     * WHAT IT POINTS AT IS NOT DECLARED HERE, because nothing in this
     * tree walks it yet and a struct written from two comparisons would
     * be a guess with field names on it. The port reads one long. */
    const struct sis_frame *const *anim SIS_BE;     /* +$CC */
    uint8_t res_D0[1];       /* +$D0 */
    uint8_t unk_D1;          /* +$D1  cleared with the flags */
    /* A WORD, AND THE INSTRUCTION IS WHAT SAYS SO: $25C6C is
     * `addq.w #0x1,(0xd2,A2)`, a 16-bit increment, so the two bytes this
     * file reserved at +$D2 and +$D3 are one counter.
     *
     * WHAT IT COUNTS COMES FROM THE WRITERS, AND THEY AGREE. Five
     * instructions in the cartridge carry a $00D2 displacement: $10466
     * clears it, $18BBC reads it, and three `addq.w #1` raise it, at
     * $25C6C here and at $25356 and $256C0 in $251DE and $253EC. All
     * three increments sit in the SAME five-instruction tail, which is
     * $25BAE's sub-op 4 arm written out:
     *
     *     pea $3C / jsr $158AC   the sound
     *     clr.l   ($5A,A2)       the script
     *     move.b  #4,($1A,A2)    the mode
     *     addq.w  #1,($D2,A2)    this
     *     move.b  #$65,($57,A2)  the countdown
     *
     * and the paths into it are $13ADE, which re-forms the marble after
     * a FALL, and $13D38, the marble being EATEN. So it counts the
     * times this slot's marble was lost and rebuilt, by either route.
     *
     * $18A88, the GAME-OVER screen and not the per-level one, is the
     * only reader, and it
     * spends the count:
     *
     *     bonus = bonus_units * 1000 + 20000 - losses * 1000
     *
     * capped first at $14, so the deduction can never exceed the 20,000
     * allowance it comes out of. The screen prints the count and its
     * thousand-fold beside the units, then pays the total out $FA at a
     * time through $28608. */
    uint16_t losses SIS_BE;  /* +$D2 */
    /* +$D4. A POINTER, AND $26F3E IS WHAT READS IT: $277A8 is
     * `move.l $D4(A5),-(A7)` and pushes it straight into the draw
     * call, so this is where the display driver finds what to draw.
     * $285B0 is the writer, from a table of twelve-byte animation
     * records.
     *
     * IT HELD RESERVED BYTES until $26F3E was written, on the grounds
     * that a pointer type would invite somebody to walk it. sis_ptr is
     * the type that makes that promise the other way: it is an address
     * and nothing is claimed about what sits there, which is exactly
     * what sis_mob_emit takes.
     *
     * ONE DEREFERENCE, NOT TWO, and this is the field that differs.
     * $277A8 pushes the long itself, where +$5A, +$62 and +$CC are all
     * reached as `movea.l ($xx,A5),A0` then `move.l (A0),-(SP)`. So the
     * three of those hold a pointer TO a frame address and this one
     * holds the frame address. Reading it like its neighbors is a
     * double dereference of a value that was already the answer. */
    const struct sis_frame *anim_alt SIS_BE; /* +$D4..$D7 */
    uint8_t flag_d8;         /* +$D8 */
    uint8_t res_D9[9];       /* +$D9..$E1 */
} SIS_BE_STRUCT;

/* THE OFFSETS, which are what the reserved runs above are for: each
 * assert fails if any gap before it is the wrong length. The stride
 * assert in build/recmap.h closes the last one. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, pos_x) == 0x0C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, pos_y) == 0x10);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, ground) == 0x14);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, status) == 0x18);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, index) == 0x19);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, region) == 0x1B);
/* THE ARRAY'S BASE AND ITS STRIDE, which are two separate facts and
 * both come from $1BA84's scaled index. The base alone would still hold
 * if the entries were words, and a stride that drifted to 2 would put
 * trail[1] at +$22's low half while the base assert stayed green. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, trail) == 0x1E);
SIS_CT_ASSERT(sizeof ((struct sis_player_rec *)0)->trail == 12);
/* BOTH, because splitting a reserved run can put the pair at the right
 * stride and the wrong place: an res_2A of 9 would leave last_tile_y at
 * +$35 with last_tile_x still correct, and $2637A would read a byte of
 * each. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, last_tile_x) == 0x32);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, last_tile_y) == 0x34);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, support_state) == 0x36);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, drag) == 0x56);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, countdown) == 0x57);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, cls) == 0x58);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, script_5A) == 0x5A);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, effect_on) == 0x67);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, timer) == 0x6A);
/* AND THE SIXTHS BYTE IS STILL AT +$6E, which is the composition rather
 * than either side of it: countdown.h puts sixths at the timer's +$4 and
 * this puts the timer at +$6A, and the three writers that store $FF name
 * $6E. Either offset moving breaks this line and neither header's own
 * asserts would notice. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, timer)
                  + offsetof(struct sis_timer, sixths)
              == 0x6E);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, pulse_slow) == 0x70);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, ori) == 0xA4);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, anim) == 0xCC);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, pulse_fast) == 0x71);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, unk_CB) == 0xCB);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, unk_D1) == 0xD1);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, anim_tick) == 0x5F);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, anim_rate) == 0x60);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, anim_aux) == 0x62);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, anim_aux_tick) == 0x66);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, losses) == 0xD2);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, score_acc) == 0xC4);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, shadow) == 0x1C);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, respawn_group) == 0x1D);
/* $12824's word, now reached through the array. Spelled as the whole
 * path so it pins the entry's internal layout too: `col` and `row`
 * exchanged would move this to +$1E and fail here. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, trail) +
                  offsetof(union sis_screenpos, w.row) ==
              0x20);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, rose) == 0x74);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, ball_dy) == 0xC6);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, ball_dx) == 0xC7);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, ball_py) == 0xC8);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, ball_px) == 0xC9);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, rose_phase) == 0xCA);
/* Both subscripts, so a group that lost an entry fails here rather
 * than silently shifting $1C402's stride. */
SIS_CT_ASSERT(sizeof(((struct sis_player_rec *)0)->rose) == 48);
SIS_CT_ASSERT(sizeof(((struct sis_player_rec *)0)->rose[0]) == 16);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, flag_d8) == 0xD8);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, score) == 0xBC);
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, sight) == 0x38);
SIS_LAYOUT_ASSERT(sizeof(struct sis_player_rec) == 0xE2);

/* THE PLAYER SHARES THE MOB PREFIX, which is how $264AA can read a
 * position out of this record and an actor record with the same two
 * instructions. The player names the first twelve bytes vel_x, vel_y and
 * unk_08 where the mob records reserve them, and that difference is
 * below the three fields the head asserts. */
SIS_MOB_HEAD_AGREES(sis_player_rec);

#endif /* SISYPHUS_PLAYERS_H */
