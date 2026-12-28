/* The height field on the host: the arithmetic, and the walk.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THIS IS THE ONLY CORRECTNESS INSTRUMENT $1CABA HAS. The effects
 * oracle cannot cover it: its whole output is sis_heightgrid, which
 * sits above the oracle's stack floor in a band the game's stack spills
 * through, so the window that was opened for it had to be closed again.
 * The board rows that remain cost it and say nothing about what it
 * computes. That raises what these cases have to carry.
 *
 * THE TABLES ARE ATARI'S, NOT STAGED. tools/romdata.py transcribes the
 * five from the cartridge, so the step triples, the screen offsets and
 * the corner bias here are the real ones. What a case stages is the
 * LEVEL: terrain words, links, reference heights and key bytes, which
 * are per-level data the walker reads rather than constants it carries.
 *
 * WHY THE CLASS TABLE IS FILLED UNIFORMLY in most cases. Working out
 * which entry a given tile lands on means redoing the row base, the
 * offset, the shift and the mask - that is the routine's own
 * arithmetic, and a test that recomputes it agrees with itself rather
 * than with the ROM. Filling every entry with one code reaches the arm
 * under test whatever the addressing does. Case R checks the addressing
 * instead as a PROPERTY - four corners reading four different places -
 * which no restatement of the formula can fake.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "heightfield.h"
#include "mathops.h"  /* sis_labs, stubbed below */
#include "level.h"
#include "membus.h"   /* the big-endian writers the fixtures stage with */
#include "mobrec.h"   /* struct sis_enemy_rec, the type $29 tile pair */
#include "players.h"
#include "recmap.h"   /* the typed cells: sis_pub_x, sis_heightgrid */
#include "romcall.h" /* sis_rom_1b5b4, stubbed below */
#include "mathops.h" /* sis_abs32, stubbed below */
#include "marble.h"  /* sis_marble_despawn, stubbed below */
#include "setup.h"   /* sis_rspawn, stubbed below */
#include "sndcue.h"  /* sis_sound_request and sis_15884, stubbed below */
#include "romdata.h"

/* THE TWO SIGN FORCES sis_bounce CALLS, which close the link and do
 * nothing more. $1B5A6 is ported now, as sis_abs32, and $1B5B4 is still
 * a ROM call; both are stubbed here because this file links neither
 * mathops.c nor the ROM. They are six instructions each in the ROM and
 * the arithmetic is written out here rather than returned as a
 * constant,
 * because a stub that answered wrongly would be a trap for whatever
 * host vector calls the bounce next; nothing in this file does today.
 * The bounce's own sixteen conditions are on the board, in
 * tests/phosphor/diff_1b5c2.rhai. */
int32_t sis_abs32(int32_t v)
{
    /* Unsigned, like mathops.c: `-v` on INT32_MIN is undefined, and a
     * stub spelling it the other way is a second reading of the
     * routine. */
    return (int32_t)((v < 0) ? (0u - (uint32_t)v) : (uint32_t)v);
}

int32_t sis_rom_1b5b4(int32_t v)
{
    return (int32_t)((v > 0) ? (0u - (uint32_t)v) : (uint32_t)v);
}

/* And the cue the bounce ends with, which has its own differential and
 * whose answer the bounce does not read. */
int32_t sis_sound_request(int32_t cue)
{
    (void)cue;
    return 0;
}

/* AND THE FOUR sis_plane_hit REACHES. $1216A is an absolute value and is
 * written out for the same reason the two above are; the other three are
 * on the kill path, which no host vector here enters. The plane walk's
 * own arms are checked on the board by
 * tests/phosphor/diff_1cd00.rhai. */
int32_t sis_labs(int32_t v)
{
    /* Unsigned, like the port: `-v` on INT32_MIN is undefined and a
     * stub that spells it the other way is a second reading of the
     * routine, which is the thing a stub must never be. */
    return (int32_t)(((int32_t)v < 0) ? (0u - (uint32_t)v) : (uint32_t)v);
}

void sis_15884(void)
{
}

void sis_marble_despawn(struct sis_marble_rec *rec, int32_t players,
                        int32_t kill)
{
    (void)rec;
    (void)players;
    (void)kill;
}

void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    (void)rec;
    (void)subop;
}

static int failures;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("test_heightfield: FAIL: %s\n", what);
        failures++;
    }
}

/* NOT NAMED `rec`: records.h's inline accessors all take a parameter of
 * that name, and a file-scope `rec` shadows every one of them. cppcheck
 * reports it ten times over, pointing at records.h rather than here. */
static struct sis_player_rec head;

/* ZERO WITHOUT A memset: static storage is zero-initialized, so this is
 * the blank record each case assigns from. At FILE scope, like the same
 * record in test_setup.c and old-ports/tests/test_setup.c; as a
 * function-local static cppcheck reads it as never assigned. */
static const struct sis_player_rec blank;

/* The type $29 enemy $1BB28 takes, and its blank, at file scope for the
 * same two reasons: zero-initialized without a memset, and out of the way
 * of every `row` local in this file, which mean playfield rows. */
static struct sis_enemy_rec enemy;
static const struct sis_enemy_rec blank_enemy;

static struct sis_level_header lvl;

/* The terrain word table sis_tsearch_bounds[0] points at. The $7FE mask
 * halved bounds the index at 1023. */
#define CLASSES 1024
static uint16_t classes[CLASSES];

/* A host stand-in for the level's key table. keytab_ptr holds a ROM
 * ADDRESS, so this is the one input that comes through SIS_AT rather
 * than a typed global: it is a big-endian long in Atari's blob pointing
 * into Atari's blob, which no amount of typing changes. */
#define IMAGE_LEN 0x1000
#define KEYTAB_AT 0x100
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* The query's tile, chosen so every corner the walk visits is inside
 * both the level and the playfield:
 *
 *   row = tile_y + 1 + tile_x - $15 = 10,  col = $15 - tile_x + 5 = 16
 *
 * The walk visits rows 10, 10, 11, 9 and columns 16, 15, 15, 15. Rows
 * stay under the staged count, columns under the 22 the shift tables
 * hold, and a row base for pair 4 or 5 is under $300, well inside the
 * playfield's $2000. */
#define TILE_X 10
#define TILE_Y 20
#define STAGED_ROWS 24
#define REF_AT_ROW 0x100

/* The poison a rebuild overwrites. No height the staged level can
 * produce is this, so a cell still holding it was not written. */
#define POISON 0x5A5A

/* The height a flat or two-height word resolves to: the low seven bits
 * less the $40 bias, plus the row's reference. Spelled once because
 * writing it per case is how `3 - $40 + ref` got in - the field of
 * $F043 is $43, and $43 - $40 IS the 3, so subtracting the bias again
 * put every expectation 64 low. */
#define FLAT_H(code) ((int16_t)(((code) & 0x7F) - 0x40 + REF_AT_ROW))

static void stage(uint16_t code)
{
    int i;

    for (i = 0; i < CLASSES; i++)
        classes[i] = code;
    sis_tsearch_bounds[0] = classes;

    memset(image, 0, sizeof(image));
    sis_host_image = image;
    wr_be32(lvl.keytab_ptr, KEYTAB_AT);
    wr_be16(lvl.rows, STAGED_ROWS);
    sis_lvlrec = &lvl;

    for (i = 0; i < 160; i++)
        sis_refs[i] = REF_AT_ROW;
    memset(sis_rlinks, 0, SIS_RLINKS_LEN);
    memset(sis_playfield, 0, SIS_PLAYFIELD_LEN);
    for (i = 0; i < 16; i++)
        sis_heightgrid[i] = POISON;

    sis_tile_x = TILE_X;
    sis_tile_y = TILE_Y;
}

/* A second key table, for the group that moves the pointer. */
#define KEYTAB_AT2 0x200

/* THE CLASS TABLE AND THE TILEMAP BOTH VARYING, for the two groups that
 * ask WHERE a read landed rather than what it returned. Everywhere else
 * in this file one code answers for every index, which is what makes a
 * wrong index invisible.
 *
 * CORNER 1'S FLAG AND NOT CORNER 0'S, which is what lets the column
 * groups below isolate the column at all. The bias moves the DIRECTION
 * as well, and direction 0 wants corners 0 and 1 where direction 1
 * wants 1 and 2: bit 13 is the one they share, so a word carrying it
 * takes the edge arm under either and the answer is then the low seven
 * bits of whatever index the extract produced. With corner 0's $1000
 * the biased call falls down the slope arm instead and the comparison
 * is about the direction, not the column. That cost H12 a failing
 * assertion before it cost it a thought.
 *
 * The tilemap pattern is fixed rather than pseudorandom so these groups
 * are deterministic; its constant was picked by checking that the pairs
 * the two groups compare do not collide. */
static void stage_varied(void)
{
    int i;

    stage(0);
    for (i = 0; i < CLASSES; i++)
        classes[i] = (uint16_t)(0x2000u | ((unsigned)i & 0x7Fu));
    for (i = 0; i < (int)(SIS_PLAYFIELD_LEN / 2); i++)
        sis_playfield[i] = (uint16_t)(((unsigned)i * 0x9E37u) & 0xFFFFu);
    sis_probebias = 0;
}

/* True when all four corners of one tile hold v. */
static int cell_is(int tile, int16_t v)
{
    int k;

    for (k = 0; k < 4; k++)
        if (sis_heightgrid[tile * 4 + k] != v)
            return 0;
    return 1;
}

int main(void)
{
    int i;

    /* ---- $1BB50, the quantize ---- */

    /* A: an ordinary point. 0x29 is tile 5 plus 1, 0x13 is tile 2 plus
     * 3, and 3 >= 1 puts it on the 1 side of the diagonal. */
    sis_pub_x = 0x29;
    sis_pub_y = 0x13;
    sis_quantize();
    check(sis_sub_x == 1 && sis_sub_y == 3, "A the sub pair");
    check(sis_tile_x == 5 && sis_tile_y == 2, "A the tile pair");
    check(sis_slope == 1, "A slope is 1 when sub_y is above sub_x");

    /* B: the other side of the diagonal. */
    sis_pub_x = 0x07;
    sis_pub_y = 0x00;
    sis_quantize();
    check(sis_slope == 0, "B slope is 0 when sub_y is below sub_x");

    /* C: EQUAL IS THE 1 SIDE, which is what `bge` at $1BBA0 says. NAME
     * THE EDIT: write the comparison as `>` and only this case moves. */
    sis_pub_x = 0x0A;
    sis_pub_y = 0x12;
    sis_quantize();
    check(sis_sub_x == 2 && sis_sub_y == 2, "C the sub pair is equal");
    check(sis_slope == 1, "C slope is 1 when the sub pair is equal");

    /* D: one pixel left of and above the origin. -1 >> 3 is -1 under an
     * arithmetic shift, stored $FFFF; a logical shift would make it
     * 8191. NAME THE EDIT: make the shift logical and D and E fail. */
    sis_pub_x = -1;
    sis_pub_y = -8;
    sis_quantize();
    check(sis_sub_x == 7 && sis_sub_y == 0, "D the sub pair of -1 and -8");
    check(sis_tile_x == 0xFFFF, "D tile_x of -1 is -1, not 8191");
    check(sis_tile_y == 0xFFFF, "D tile_y of -8 is -1");

    /* E: further out, where the shift rounds toward minus infinity. */
    sis_pub_x = -9;
    sis_pub_y = -9;
    sis_quantize();
    check(sis_tile_x == 0xFFFE, "E tile_x of -9 is -2");
    check(sis_sub_x == 7, "E sub_x of -9 is 7");

    /* ---- $1BAB2, and whether it reaches the rebuild ---- */

    /* THE DETECTOR IS THE REBUILD'S OWN EFFECT, not a counted stub.
     * $1CABA is ours now and lives in this file, so there is nothing
     * left to intercept. A staged row count of 0 puts every corner out
     * of bounds, so a rebuild that runs writes sixteen zeros over the
     * poison and one that does not leaves it. That tests the real
     * composition rather than a stand-in for it. */
    for (i = 0; i < 5; i++) {
        static const char *const what[] = {
            "F an unmoved tile does not rebuild",
            "G a moved x rebuilds",
            "H a moved y rebuilds",
            "I both axes moved rebuilds",
            "J the $FFFF sentinel forces a rebuild",
        };
        int moved_x = i == 1 || i == 3;
        int moved_y = i == 2 || i == 3;

        stage(0);
        wr_be16(lvl.rows, 0);
        head = blank;
        head.pos_x.w.whole = TILE_X * 8;
        head.pos_y.w.whole = TILE_Y * 8;
        if (i == 4) {
            sis_tile_x = 0xFFFF;
            sis_tile_y = 0xFFFF;
        } else {
            sis_tile_x = (uint16_t)(TILE_X - (moved_x ? 1 : 0));
            sis_tile_y = (uint16_t)(TILE_Y - (moved_y ? 1 : 0));
        }
        sis_query_point(&head);
        check((sis_heightgrid[0] == POISON) == (i == 0), what[i]);
    }

    /* ---- $1BB08, the publish WITHOUT the refill ---- */

    /* B1, B2 and B3 carry the names diff_1bb08.rhai gives the same three
     * vectors on the board, so a failure here and a failure there name
     * one point rather than two. */
    head = blank;
    head.pos_x.w.whole = 0x1234;
    head.pos_y.w.whole = -20; /* $FFEC */
    sis_publish_point(&head);
    check(sis_pub_x == 0x1234 && sis_pub_y == -20, "B1 the published pair");
    check(sis_sub_x == 4 && sis_sub_y == 4, "B1 the sub pair");
    check(sis_tile_x == 0x246 && sis_tile_y == 0xFFFD, "B1 the tile pair");
    check(sis_slope == 1, "B1 slope is 1 where the sub pair is equal");

    head = blank;
    head.pos_x.w.whole = -9; /* $FFF7 */
    head.pos_y.w.whole = 8;
    sis_publish_point(&head);
    check(sis_sub_x == 7 && sis_sub_y == 0, "B2 the sub pair");
    check(sis_tile_x == 0xFFFE && sis_tile_y == 1, "B2 the tile pair");
    check(sis_slope == 0, "B2 slope is 0 where sub_y is below sub_x");

    head = blank;
    head.pos_x.w.whole = 7;
    head.pos_y.w.whole = 7;
    sis_publish_point(&head);
    check(sis_tile_x == 0 && sis_tile_y == 0, "B3 the tile pair");
    check(sis_slope == 1, "B3 slope is 1 on the tie");

    /* X: THE FRACTION IS NOT THE COORDINATE. $1BB10 is a `move.w` of
     * the field's high half, so a full-width fraction changes nothing.
     * NAME THE EDIT: read pos_x.all, or .w.frac, and this is the only
     * case that moves. */
    head = blank;
    head.pos_x.w.whole = 0x29;
    head.pos_x.w.frac = 0xFFFF;
    head.pos_y.w.whole = 0x13;
    head.pos_y.w.frac = 0xFFFF;
    sis_publish_point(&head);
    check(sis_pub_x == 0x29 && sis_pub_y == 0x13, "X the fraction is ignored");
    check(sis_sub_x == 1 && sis_sub_y == 3, "X the sub pair ignores it too");

    /* Y: IT DOES NOT REBUILD, which is the whole difference from
     * $1BAB2 and the way a port copied from its neighbor goes wrong.
     * The tile pair is moved two tiles from where the point lands, so
     * $1BAB2 would refill and zero the poison. NAME THE EDIT: call
     * sis_refill_grid at the end and the poison goes. */
    stage(0);
    wr_be16(lvl.rows, 0);
    head = blank;
    head.pos_x.w.whole = TILE_X * 8;
    head.pos_y.w.whole = TILE_Y * 8;
    sis_tile_x = TILE_X - 2;
    sis_tile_y = TILE_Y - 2;
    sis_publish_point(&head);
    check(sis_tile_x == TILE_X && sis_tile_y == TILE_Y, "Y the tile pair moved");
    check(sis_heightgrid[0] == POISON, "Y a moved tile does NOT rebuild");

    /* Z: IT DOES NOT PUBLISH THE NORM either, the other field $1BAB2
     * writes and this routine has no instruction for. NAME THE EDIT:
     * add the sis_norm store and this fails alone. */
    head = blank;
    head.pos_x.w.whole = 1;
    head.pos_y.w.whole = 1;
    head.ground.w.whole = 0x1357;
    sis_norm = 0x2468;
    sis_publish_point(&head);
    check(sis_norm == 0x2468, "Z the norm is left alone");

    /* ---- $1BB28, the same publish from a type $29 enemy ---- */

    /* R1: THE PAIR IS SCALED BY EIGHT. A tile of 5 and 3 publishes 40 and
     * 24, and the quantize then splits those back: 40 >> 3 is tile 5 with
     * a sub of 0, 24 >> 3 is tile 3 with a sub of 0. Equal subs, so the
     * slope is 1 by B1's rule. The whole point of the enemy kind is that
     * the tile index IS the field, so a scaling that went missing would
     * put the point inside tile 0 instead. */
    enemy = blank_enemy;
    enemy.tile_x = 5;
    enemy.tile_y = 3;
    sis_publish_enemy(&enemy);
    check(sis_pub_x == 40 && sis_pub_y == 24, "R1 the published pair is x8");
    check(sis_tile_x == 5 && sis_tile_y == 3, "R1 the tile pair comes back");
    check(sis_sub_x == 0 && sis_sub_y == 0, "R1 and lands on the tile corner");

    /* R2: SIGNED, WHICH IS WHAT `ext.w` BUYS. A tile of -1 publishes -8,
     * not 2040: the byte is sign extended before the shift. NAME THE EDIT:
     * declare the pair uint8_t in mobrec.h, or cast through unsigned
     * here, and this is the case that moves - $FF << 3 is $07F8, which
     * quantizes to tile $FF rather than tile -1. */
    enemy = blank_enemy;
    enemy.tile_x = -1;
    enemy.tile_y = -2;
    sis_publish_enemy(&enemy);
    check(sis_pub_x == -8 && sis_pub_y == -16, "R2 a negative tile stays negative");
    check(sis_tile_x == 0xFFFF && sis_tile_y == 0xFFFE, "R2 the tile pair is signed");

    /* R3: THE OTHER FIELDS ARE NOT READ. height at +$06 is the field a
     * port reaching for a third coordinate would take, and the routine has
     * no instruction for it: eleven instructions, two byte loads. NAME THE
     * EDIT: publish height into sis_norm and this fails alone. */
    enemy = blank_enemy;
    enemy.tile_x = 2;
    enemy.tile_y = 2;
    enemy.height = 0x1357;
    sis_norm = 0x2468;
    sis_publish_enemy(&enemy);
    check(sis_norm == 0x2468, "R3 the height is left alone");
    check(sis_pub_x == 16 && sis_pub_y == 16, "R3 and the pair is the tiles");

    /* R4: IT QUANTIZES, unlike a port that stopped at the two stores.
     * The cache is poisoned first so that a routine which published
     * without calling $1BB50 would leave it poisoned. */
    enemy = blank_enemy;
    enemy.tile_x = 7;
    enemy.tile_y = 7;
    sis_tile_x = 0xDEAD;
    sis_tile_y = 0xBEEF;
    sis_publish_enemy(&enemy);
    check(sis_tile_x == 7 && sis_tile_y == 7, "R4 the quantize ran");

    /* ---- $1CABA, arm by arm ---- */

    /* K: EVERY CORNER OUT OF RANGE. A row count of 0 fails the bounds
     * check on all four, so the grid is zeroed whole. */
    stage(0xF040);
    wr_be16(lvl.rows, 0);
    sis_refill_grid();
    for (i = 0; i < 16; i++)
        check(sis_heightgrid[i] == 0, "K an out-of-range row zeroes");

    /* L: a terrain word of 0 is flat zero, inside the level. */
    stage(0);
    sis_refill_grid();
    for (i = 0; i < 16; i++)
        check(sis_heightgrid[i] == 0, "L a zero terrain word zeroes");

    /* M: THE FLAT ARM, $F000 and up. The low seven bits are a height
     * biased by $40 and all four corners take it. */
    stage(0xF043);
    sis_refill_grid();
    check(cell_is(0, FLAT_H(0xF043)), "M flat tile 0");
    check(cell_is(3, FLAT_H(0xF043)), "M flat tile 3");

    /* N: THE TWO-HEIGHT ARM. The top four bits pick, one per corner,
     * between the biased height and that height less the corner bias.
     * $9043 sets bits 12 and 15, so corners 0 and 3 take the biased
     * height and 1 and 2 take the other: a wrong bit order fails here.
     *
     * The bias itself is Atari's table, so the check is the PATTERN
     * rather than its value. */
    stage(0x9043);
    sis_refill_grid();
    check(sis_heightgrid[0] == sis_heightgrid[3],
          "N corners 0 and 3 take the same height");
    check(sis_heightgrid[1] == sis_heightgrid[2],
          "N corners 1 and 2 take the same height");
    check(sis_heightgrid[0] == FLAT_H(0x9043),
          "N the set bits take the biased height");
    check(sis_heightgrid[0] != sis_heightgrid[1],
          "N the clear bits take a different one");

    /* O: THE PROFILE ARM, under $800: four bytes out of the level's key
     * table, each biased by the reference less $80, and A ZERO BYTE
     * STAYS ZERO rather than becoming the bias. The third byte proves
     * that last part. */
    stage(0x40);
    image[KEYTAB_AT + 0x40] = 1;
    image[KEYTAB_AT + 0x41] = 2;
    image[KEYTAB_AT + 0x42] = 0;
    image[KEYTAB_AT + 0x43] = 4;
    sis_refill_grid();
    check(sis_heightgrid[0] == (int16_t)(1 + REF_AT_ROW - 0x80),
          "O the first profile byte");
    check(sis_heightgrid[1] == (int16_t)(2 + REF_AT_ROW - 0x80),
          "O the second profile byte");
    check(sis_heightgrid[2] == 0, "O a zero profile byte stays zero");
    check(sis_heightgrid[3] == (int16_t)(4 + REF_AT_ROW - 0x80),
          "O the fourth profile byte");

    /* P: THE LINK CHASE. A word in [$800,$1000) is an index back into
     * the link table, followed until it leaves that window. Two hops
     * here, so a chase that runs once reports the wrong height. */
    stage(0x800);
    sis_rlinks[0] = 0x802;
    sis_rlinks[1] = 0xF043;
    sis_refill_grid();
    check(cell_is(0, FLAT_H(0xF043)), "P a two-hop link resolves");

    /* Q: a link that resolves to zero still zeroes, which is the arm
     * order mattering: the chase runs before the zero test. */
    stage(0x800);
    sis_rlinks[0] = 0;
    sis_refill_grid();
    check(cell_is(0, 0), "Q a link to zero zeroes");

    /* R: THE WALK ACTUALLY MOVES. Every case above fills the class
     * table uniformly, so all four corners would agree even if the step
     * triples were ignored and one tile were read four times.
     *
     * TWO THINGS HAVE TO VARY FOR THIS TO SEE ANYTHING, and the first
     * draft only did one of them: the class table counted up, but the
     * playfield was still zeroed, so every corner extracted index 0 and
     * read the same entry however the walk stepped. The case passed
     * nothing and failed for the right reason. The playfield needs a
     * pattern too.
     *
     * The multiplier is arbitrary - any pattern varying faster than the
     * ten-bit stride does - but it is FIXED, so this is a repeatable
     * probe rather than a reroll until green. What the case asserts is
     * the property: four corners, four different terrain words.
     *
     * NAME THE EDIT: drop the `col` or the `row` step at the foot of
     * the loop, or take the wrong parity arm, and cells collapse onto
     * each other. This is the only case that can see it. */
    stage(0);
    for (i = 0; i < CLASSES; i++)
        classes[i] = (uint16_t)(0xF000u + (unsigned)i);
    for (i = 0; i < (int)(SIS_PLAYFIELD_LEN / 2); i++)
        sis_playfield[i] = (uint16_t)((unsigned)i * 0x9E37u);
    sis_refill_grid();
    check(sis_heightgrid[0] != sis_heightgrid[4] &&
              sis_heightgrid[0] != sis_heightgrid[8] &&
              sis_heightgrid[0] != sis_heightgrid[12] &&
              sis_heightgrid[4] != sis_heightgrid[8] &&
              sis_heightgrid[4] != sis_heightgrid[12] &&
              sis_heightgrid[8] != sis_heightgrid[12],
          "R the four corners read four different terrain words");

    /* ---- $1CC62, the ground interpolation ---- */

    /* S AND T MIRROR diff_1cc62.rhai's g0 AND g1 EXACTLY, same staged
     * words and same expected answers, so these two assert against
     * numbers the real ROM produced rather than against this port's
     * arithmetic. The grid words are named by their addresses there and
     * by index here: $401C28 is sis_heightgrid[0], so $401C36 is [7],
     * $401C38 is [8], $401C2C is [2] and $401C42 is [13].
     *
     * S: THE SLOPE-ZERO ARM. gdelta_0 is [8]-[13] and gdelta_1 is
     * [7]-[8]; with sub_x 2 and sub_y 3 the answer is (4 << 16) plus
     * ((16*3 + 12*2) << 13). */
    for (i = 0; i < 16; i++)
        sis_heightgrid[i] = 0;
    sis_heightgrid[7] = 0x0020;
    sis_heightgrid[8] = 0x0010;
    sis_heightgrid[13] = 0x0004;
    sis_sub_x = 2;
    sis_sub_y = 3;
    sis_slope = 0;
    check(sis_ground(0) == 851968u, "S the slope-zero answer");
    check(sis_gdelta_0 == 12, "S the slope-zero gradient 0");
    check(sis_gdelta_1 == 16, "S the slope-zero gradient 1");

    /* T: THE SLOPE-NONZERO ARM, which takes a different pair of
     * corners: gdelta_0 is [7]-[2] and gdelta_1 is [2]-[13]. Swapping
     * the two arms passes S and fails here. */
    for (i = 0; i < 16; i++)
        sis_heightgrid[i] = 0;
    sis_heightgrid[7] = 0x0020;
    sis_heightgrid[2] = 0x0008;
    sis_heightgrid[13] = 0x0004;
    sis_sub_x = 2;
    sis_sub_y = 3;
    sis_slope = 1;
    check(sis_ground(0) == 753664u, "T the slope-nonzero answer");
    check(sis_gdelta_0 == 24, "T the slope-nonzero gradient 0");
    check(sis_gdelta_1 == 4, "T the slope-nonzero gradient 1");

    /* U: ONLY THE LOW BYTE OF THE FLAG REBUILDS. $1CC66 reads
     * `(0x23,SP)`, the fourth byte of the argument long, and $1CC8E
     * tests it with `tst.b`, so $100 does NOT rebuild. Both of the
     * ROM's own callers pass a literal, so nothing in the game
     * exercises this and no board oracle can see it; the host is the
     * only place the claim can be checked at all.
     *
     * A row count of 0 makes the rebuild zero the grid whole, so the
     * poison staged below survives exactly when no rebuild happened.
     * NAME THE EDIT: test the long instead of its low byte and the
     * first check fails. */
    stage(0);
    wr_be16(lvl.rows, 0);
    (void)sis_ground(0x100);
    check(sis_heightgrid[0] == POISON, "U a flag with a clear low byte does not rebuild");
    (void)sis_ground(0x101);
    check(sis_heightgrid[0] == 0, "U a flag with a set low byte rebuilds");

    /* V: NEGATIVE HEIGHTS, which the differential cannot reach and the
     * game reaches constantly: a corner below the reference is an
     * ordinary downhill tile.
     *
     * gdelta_0 is -20 - -3 = -17 and gdelta_1 is -10 - -20 = 10, so the
     * gradient sum is 10*7 + -17*5 = -15 and the answer is
     * (-3 << 16) + (-15 << 13) = -319488, which is $FFFB2000 as the
     * long the ROM returns.
     *
     * NAME THE EDIT: multiply the gradients UNSIGNED instead of with
     * muls_w and this fails while S and T pass, because their gradients
     * are all positive.
     *
     * AND NAME ONE THAT DOES NOT, because the obvious guess is wrong:
     * reading the corner height as `(uint16_t)` changes nothing here or
     * anywhere. The `<< 16` discards every bit above 15, so the sign
     * extension cannot be observed through it, and the ROM's `ext.l` at
     * $1CCD6 is dead for the same reason. The signedness that matters
     * is the gradient sum's, checked here and in W. */
    for (i = 0; i < 16; i++)
        sis_heightgrid[i] = 0;
    sis_heightgrid[7] = -10;
    sis_heightgrid[8] = -20;
    sis_heightgrid[13] = -3;
    sis_sub_x = 5;
    sis_sub_y = 7;
    sis_slope = 0;
    check(sis_ground(0) == 0xFFFB2000u, "V a downhill tile answers below zero");
    check(sis_gdelta_0 == -17, "V the gradient is signed");
    check(sis_gdelta_1 == 10, "V the uphill gradient");

    /* W: A GRADIENT SUM TOO BIG FOR A WORD, which V's is not: its sum is
     * -15 and fits, so truncating the products to words would pass it.
     * The real heights sit near the reference's 16384 and the sub-tile
     * offsets reach 7, so a steep tile puts the sum well past $7FFF and
     * this is the ordinary case rather than a contrived one.
     *
     * gdelta_0 is 5000 - 0 and gdelta_1 is 9000 - 5000, so the sum is
     * 4000*7 + 5000*7 = 63000 and the answer is 63000 << 13, which is
     * $1EC30000. The corner height is 0 here so the high word
     * contributes nothing and the shift is the whole answer.
     *
     * NAME THE EDIT: narrow either product or the sum to 16 bits and
     * 63000 becomes -2536, which this fails on and V does not. */
    for (i = 0; i < 16; i++)
        sis_heightgrid[i] = 0;
    sis_heightgrid[7] = 9000;
    sis_heightgrid[8] = 5000;
    sis_heightgrid[13] = 0;
    sis_sub_x = 7;
    sis_sub_y = 7;
    sis_slope = 0;
    check(sis_ground(0) == 0x1EC30000u, "W a steep tile needs the full long");
    check(sis_gdelta_0 == 5000 && sis_gdelta_1 == 4000, "W the steep gradients");

    /* ---- $177F8, sis_height ----------------------------------------
     *
     * LETTERED APART because they are a different routine's groups, in
     * this file because its fixture already stages every cell that
     * routine reads: the class table, the key table through the image,
     * sis_refs, sis_rlinks and the tilemap.
     *
     * WHAT THEY DO NOT REPEAT: the four arms a classified word can take
     * are N through Q above, and sis_refill_grid reaches them from the
     * same tables. These cover what is this routine's own - the row
     * bound, the direction mask, the corner PAIR where the walker reads
     * all four, and both halves of the probe bias. */

    /* H1: THE ROW BOUND IS THE HEADER'S +$18. $17806 compares against it
     * and $1780A branches BELOW it, so the last valid row is one less.
     * Breaking `>=` to `>` passes the second of these and fails the
     * first. */
    stage(0x1043);
    sis_probebias = 0;
    check(sis_height(STAGED_ROWS, 16, 0) == 0, "H1 a row at the end has no tile");
    check(sis_height(STAGED_ROWS - 1, 16, 0) == FLAT_H(0x1043),
          "H1 the row before it has one");

    /* H2: THE EDGE ARM. Corner 0's flag is bit 12, which is in direction
     * 0's $3000, so the height is the word's low seven bits less $40
     * plus the row's reference. */
    check(sis_height(10, 16, 0) == FLAT_H(0x1043), "H2 direction 0 takes corner 0");

    /* H3: THE MASK IS $7F AND NOT $FF7F, which is the drift
     * old-ports/phys.c records second: $178E8 is `andi.w #$7f`, and a
     * port that cleared only bit 7 kept the $F000 nibble the test above
     * it had just matched on. $30FF and $307F differ by $3000. */
    stage(0x30FF);
    sis_probebias = 0;
    check(sis_height(10, 16, 0) == (int16_t)(0x7F - 0x40 + REF_AT_ROW),
          "H3 the edge height is seven bits wide");

    /* H4: THE DIRECTION DECIDES WHICH CORNERS COUNT. Corner 2's flag is
     * bit 14: direction 0 wants corners 0 and 1 and must not see it,
     * direction 3 wants 2 and 3 and must. A port that ignored
     * sis_cornermask would take the edge arm for both. */
    stage(0x4043);
    sis_probebias = 0;
    check(sis_height(10, 16, 3) == FLAT_H(0x4043), "H4 direction 3 takes corner 2");
    check(sis_height(10, 16, 0) != FLAT_H(0x4043),
          "H4 direction 0 does not");

    /* H5: THE BIAS'S LONG MOVES THE DIRECTION, which is the first of
     * old-ports' three drifts and the one a green board cannot catch,
     * since $264AA leaves the cell at zero for most of a frame. With it
     * at 1, direction 0 becomes direction 1, whose $6000 does want
     * corner 2. SAME CALL, SAME WORD, DIFFERENT ANSWER. */
    check(sis_height(10, 16, 0) != FLAT_H(0x4043), "H5 unbiased, corner 2 is not direction 0's");
    sis_probebias = 1;
    check(sis_height(10, 16, 0) == FLAT_H(0x4043),
          "H5 biased, it is direction 1's");
    sis_probebias = 0;

    /* H6: THE CORNER ARM. A word with no flag and bit $800 clear names a
     * pair of corner heights in the level's key table, and the routine
     * keeps the greater of the two less $80. Direction 0's pair is
     * corners 0 and 1, so these are the two bytes at the word's offset. */
    stage(0x0043);
    sis_probebias = 0;
    image[KEYTAB_AT + 0x43 + 0] = 0x55;
    image[KEYTAB_AT + 0x43 + 1] = 0x61;
    check(sis_height(10, 16, 0) == (int16_t)(0x61 - 0x80 + REF_AT_ROW),
          "H6 the corner arm takes the greater of the pair");

    /* H7: AND COMPARES THEM UNSIGNED. $178BA is `bcc`, not `bge`. With
     * $90 against $10 a signed compare picks the wrong one, and $90 is
     * exactly the kind of value a height stream holds. */
    image[KEYTAB_AT + 0x43 + 0] = 0x90;
    image[KEYTAB_AT + 0x43 + 1] = 0x10;
    check(sis_height(10, 16, 0) == (int16_t)(0x90 - 0x80 + REF_AT_ROW),
          "H7 the corner compare is unsigned");

    /* H8: THE BASE IS THE HEADER'S FIRST LONG DEREFERENCED, $1789C's
     * `movea.l (A0),A1`, and old-ports' third drift was adding a
     * terrain base to the header instead. Move the key table and the
     * answer follows it; a port reading the header itself would answer
     * the same both times. */
    image[KEYTAB_AT2 + 0x43 + 0] = 0x22;
    image[KEYTAB_AT2 + 0x43 + 1] = 0x33;
    wr_be32(lvl.keytab_ptr, KEYTAB_AT2);
    check(sis_height(10, 16, 0) == (int16_t)(0x33 - 0x80 + REF_AT_ROW),
          "H8 the corner base is the header's pointer");
    wr_be32(lvl.keytab_ptr, KEYTAB_AT);

    /* H9: THE TWO WAYS THE CORNER ARM ANSWERS NOTHING. A word with no
     * low twelve bits never reaches the key table, and a pair that
     * reads zero answers 0 rather than $FF80 plus the reference. */
    stage(0x0000);
    sis_probebias = 0;
    check(sis_height(10, 16, 0) == 0, "H9 a word with no class is no height");
    stage(0x0043);
    sis_probebias = 0;
    check(sis_height(10, 16, 0) == 0, "H9 a pair of zeros is no height either");

    /* H10: THE LINK CHASE. $800 set with no flag is an index back into
     * sis_rlinks, and the routine classifies what it finds there. A port
     * that did not chase would read the key table at $802 instead. */
    stage(0x0802);
    sis_probebias = 0;
    sis_rlinks[1] = 0xF043;
    check(sis_height(10, 16, 0) == FLAT_H(0xF043), "H10 a link is followed");
    sis_rlinks[1] = 0;

    /* H13: THE SLOPE ARM, which a word reaches by having a flag this
     * direction does NOT want. $4000 is corner 2's and direction 0 wants
     * 0 and 1, so these fall past $178E4 to the neighbor bias, indexed
     * by six bits of the word.
     *
     * INDEX 31 IS THE SENTINEL and it is the table's LAST entry, which
     * is a second reason to believe the 32 the map declares: $1ED62 runs
     * 1, 2, 3 ... 88, 96 and then $1000. A port that subtracted it
     * instead of answering nothing would return $1000 less a height.
     *
     * THE BOARD ROW CANNOT SEE EITHER OF THESE. At frame 4900 no
     * sampled call reaches a sentinel entry, which is why breaking it
     * passed the row and had to be covered here. */
    stage(0x4FC3);
    sis_probebias = 0;
    check(sis_cornerbias[31] == (int16_t)SIS_CORNERBIAS_NONE,
          "H13 the sentinel is the table's last entry");
    check(sis_height(10, 16, 0) == 0, "H13 the sentinel is no height");
    stage(0x4F43);
    sis_probebias = 0;
    check(sis_height(10, 16, 0)
              == (int16_t)(0x43 - 0x40 - sis_cornerbias[30] + REF_AT_ROW),
          "H13 any other entry is subtracted");

    /* H11: THE ODD ROW TAKES THE SECOND HALF of the extract region,
     * $17836's `addi.w #$16`. Rows 10 and 11 are ONE PAIR, so they
     * share a tilemap row base and the same reference word: the only
     * thing that can make them differ is the phase. Dropping the $16
     * makes these two agree. */
    stage_varied();
    check(sis_height(10, 16, 0) != sis_height(11, 16, 0),
          "H11 the row's parity picks the extract half");

    /* H12: THE BIAS'S LOW WORD MOVES THE COLUMN, the half $17822 adds
     * and the one old-ports left to a context field wired to zero.
     * Column 5 biased by 1 pairs with column 6 and not with column 4, so
     * the two calls read different entries; a port that dropped the add
     * answers the same twice. The column is ODD on purpose, since
     * $17828's halving hides the bias on an even one. */
    {
        int16_t unbiased;
        int16_t biased;

        sis_probebias = 0;
        unbiased = sis_height(10, 5, 0);
        sis_probebias = 1;
        biased = sis_height(10, 5, 0);
        sis_probebias = 0;
        check(unbiased != biased, "H12 the bias moves an odd column's pair");

        /* AND NOT AN EVEN ONE, which is the same fact from the other
         * side: 4 and 5 halve alike, so here the bias must change
         * nothing. This fails if the add lands after the shift. */
        sis_probebias = 0;
        unbiased = sis_height(10, 4, 0);
        sis_probebias = 1;
        biased = sis_height(10, 4, 0);
        sis_probebias = 0;
        check(unbiased == biased, "H12 and leaves an even column's alone");
    }


    if (failures != 0) {
        printf("test_heightfield: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_heightfield: ok\n");
    return 0;
}
