/* $259B4, on the host: the branches the board oracle cannot reach.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THIS TEST EXISTS FOR WHAT THE ORACLE ROW MISSES, which is the only
 * honest reason to write one beside a board check that compares every
 * write below the stack floor. oracle_effects reaches $259B4 once, at
 * frame 375, where sis_level is 0 and the single live slot has status
 * exactly 3. So three branches are invisible there: the level 3 arm
 * that picks a class, the arm that clears a status which is neither 3
 * nor 0, and anything involving a second slot. Those are what the groups
 * below are for. The parts the oracle DOES cover are checked here too,
 * because they cost nothing once the state is set up.
 *
 * IT ASSIGNS VARIABLES AND STAGES NO IMAGE. There is no `mem`, no
 * SIS_AT, no put16 and no memset: `sis_slots`, `sis_nslots`,
 * `sis_level` and `sis_lvlrec` are real objects, defined by
 * build/memmap.c on a host and placed at their hardware addresses by
 * build/memmap.ld on the board. A record is cleared by assigning a
 * static zero one, so the compiler decides the length rather than a
 * number somebody typed. The old test in old-ports/tests/test_setup.c
 * staged FOUR records at $100 when the cell holds two, so two of its
 * groups were asserting about sis_olist and nothing could tell.
 *
 * THE ROM CALLS ARE STUBBED, and that is the division the romcall.h
 * note argues for: what $1281C does is $1281C's behavior. What this can
 * check is that sis_setup called it, once per live slot, with the
 * record - and that it passed $18E6C the index and the 1, which the old
 * port got wrong by passing four arguments to a routine that takes two.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* heightfield.h for the prototype of the one callee that is now OURS
 * rather than the ROM's: the stub below has to match it, and without
 * the declaration -Wmissing-prototypes is what notices. */
#include "display_list.h" /* for the stub's prototype: $26F3E is ours
                          * now, and this file still counts the calls */
#include "heightfield.h"
#include "level.h"
#include "marble.h"    /* for $15BD0's stub: the port is not linked */
#include "pace.h"
#include "palette.h"      /* the same, for $28DEA's: a spin cannot run here */
#include "players.h"
#include "proximity.h" /* for the stub's prototype: the port is not linked */
#include "region.h"  /* the same, for $13966's */
#include "recmap.h"   /* the typed cells the setup reads and writes */
#include "romcall.h"
#include "sndcue.h"
#include "screenpos.h"
#include "setup.h"
#include "sight.h"
#include "slapstic.h"  /* the two bank calls the stubs below replace */
#include "upload.h"   /* for the stub's prototype: $16F6C is ours */
#include "display_tiles.h" /* sis_terrain_build, stubbed below */

static int fails;

/* A HOST IMAGE, WHICH THIS TEST DID WITHOUT UNTIL $1B12A. Every other
 * routine here reaches its data through the typed cells, which memmap.c
 * defines as real objects; $1B12A reaches its records through Atari's
 * POINTER TABLES, and a pointer table holds board addresses, so
 * following one means going through SIS_AT.
 *
 * THE TWO ARE DIFFERENT OBJECTS ON A HOST and that is worth stating
 * plainly rather than discovering twice. On the board `sis_slots` and
 * `SIS_AT($400018)` are the same bytes. Here `sis_slots` is memmap.c's
 * array and `SIS_AT($400018)` is `image + $400018`, so a vector that
 * stages a record for the table to find must write it into the IMAGE.
 * Staging `sis_slots` and expecting the table arm to see it is the
 * mistake this note exists to stop.
 *
 * BIG ENOUGH FOR THE REAL ADDRESSES, which is the point: $4019F8 plus
 * ten $38 records ends at $401C28, so the window reaches that and the
 * cartridge tables at $1EFF6 both. Staging at invented low addresses
 * would be cheaper and is exactly the fixture artifact docs/cleanup
 * -intent.md lists - a record at an address the machine never reads. */
#define IMAGE_LEN 0x402000u
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* Stage one entry of a pointer table: table[index] = address. The ROM's
 * tables are big-endian longs and SIS_AT reads them as such, so this
 * writes the bytes rather than assigning a host long. */
/* THE LEVEL DIRECTORY IS NOT A STAGED TABLE ANY MORE. It is a global
 * array of real pointers - src/level.h has why - so a fixture assigns
 * host pointers instead of writing big-endian longs into the image.
 * The addresses below stay the image offsets they always were, so the
 * assertions still read `&image[...]` and still mean the same thing. */
static void put_level(uint32_t index, uint32_t addr)
{
    sis_level_data[index] = (struct sis_level_header *)&image[addr];
}

static void put_ptr(uint32_t table, uint32_t index, uint32_t addr)
{
    uint8_t *p = &image[table + index * 4u];

    p[0] = (uint8_t)(addr >> 24);
    p[1] = (uint8_t)(addr >> 16);
    p[2] = (uint8_t)(addr >> 8);
    p[3] = (uint8_t)addr;
}

/* Stage a record's position triple, which every table-driven arm reads
 * as the HIGH WORD of a long at +$0C, +$10 and +$14. The low halves are
 * left zero: no arm of $1B12A reads them, and a nonzero fraction here
 * would be a number the assertions could not explain. */
static void put_pos(uint32_t rec, int16_t x, int16_t y, int16_t z)
{
    static const uint32_t off[3] = { 0x0Cu, 0x10u, 0x14u };
    const int16_t v[3] = { x, y, z };
    unsigned i;

    for (i = 0; i < 3; i++) {
        image[rec + off[i]] = (uint8_t)((uint16_t)v[i] >> 8);
        image[rec + off[i] + 1] = (uint8_t)v[i];
    }
}

/* STAGE A RECORD OF A CARRIED TABLE, in the typed array and not in the
 * image. sis_extab_t4, _t0e, _mini, _t0f and sis_drivetab are our own
 * .rodata now, one `&array[i]` per entry, so the arms that follow them
 * reach memmap.c's objects. put_ptr onto one of those tables would be
 * writing cartridge bytes nothing reads, and put_pos behind it would be
 * staging a record at an address no arm visits: the note above, seen
 * from the other side.
 *
 * THE CURSOR STAYS AN IMAGE ADDRESS. `anim` holds a board address and
 * the arms follow it with at_u32 exactly as before, so the frame chain
 * behind the record is staged the way it always was. Only the record
 * itself moved. */
#define STAGE_POS(arr, i, x, y, z)                                     \
    do {                                                               \
        (arr)[i].pos_x.w.whole = (int16_t)(x);                         \
        (arr)[i].pos_y.w.whole = (int16_t)(y);                         \
        (arr)[i].ground.w.whole = (int16_t)(z);                        \
    } while (0)

/* Stage a sprite frame: the four signed bytes at +$04 through +$07. */
static void put_frame(uint32_t at, int8_t dx, int8_t dy, int8_t ex,
                      int8_t ey)
{
    image[at + 4] = (uint8_t)dx;
    image[at + 5] = (uint8_t)dy;
    image[at + 6] = (uint8_t)ex;
    image[at + 7] = (uint8_t)ey;
}

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

/* What $1CC62 answers, so the ground field can be told from zero. A
 * value no other field in this test carries. */
/* THE SENTINEL'S HIGH WORD IS A SCREEN INPUT NOW, which is why it is
 * $0010 and not the $5EED it used to be. $259B4 stores this whole long
 * into the record's `ground`, and since $1B9CC became a port rather
 * than a stub, its high word is the height that goes into the projected
 * row. At $5EED the row came out 24385, every record sat far below the
 * display, and the shadow gate's own assertions in group A would have
 * been asserting that a nonsense position is off screen. The low word
 * keeps the recognizable half, so "ground takes the answer" still pins
 * the long rather than a plausible-looking height. */
#define GROUND_ANSWER 0x0010BEEFu

/* The stubs, which record rather than act. */
static int n_1bab2, n_1cc62, n_1281c;
/* THE RECORD ITSELF. This was `const struct sis_rec_head *`, and the
 * check at A compared it against `&r->h` to prove the caller passed the
 * prefix rather than the record. That distinction is gone with the
 * prefix type: there is one pointer now, and what A still catches is
 * the wrong slot or none. */
static const struct sis_player_rec *last_1bab2;
static struct sis_player_rec *last_1281c;
static int32_t last_264aa_notslot;

/* HOW MANY OBJECTS WERE TAKEN, which is what replaced the spawn counter
 * the $1B12A stub used to bump. $18E6C claims the first record whose
 * kind is zero and writes the pair into it, so a nonzero kind IS a
 * spawn: this reads the port's own effect where the counter read a
 * stub's bookkeeping. */
static int spawned(void)
{
    uint16_t i;
    int n = 0;

    for (i = 0; i < SIS_OLIST_COUNT; i++)
        if (sis_olist[i].kind != 0)
            n++;
    return n;
}

/* NOW PORTS RATHER THAN ROM CALLS, and still stubbed here for the same
 * reason the ROM calls are: what sis_query_point and sis_ground do is
 * checked in test_heightfield.c, and this test's business is that
 * $259B4 calls each once per live slot with the right argument. Linking
 * the real ones would drag in their callees and make a failure in any
 * of them read as a failure here. */
void sis_query_point(const struct sis_player_rec *rec)
{
    n_1bab2++;
    last_1bab2 = rec;
}

uint32_t sis_ground(int32_t rebuild)
{
    n_1cc62++;
    /* $25A50 is `clr.l -(SP)`, so the flag is zero and the slot setup
     * does NOT rebuild the grid: sis_query_point above has already done
     * it if the tile moved, and $259B4 forces that by poking $FFFF into
     * both tile cells first. A 1 here would be a second walk. */
    check(rebuild == 0, "1cc62 takes the ROM's 0");
    return GROUND_ANSWER;
}

/* $1281C IS OURS NOW, so what this stubs is the builder BEHIND it:
 * sis_gate runs for real and calls this. The flag is recorded because
 * it is the inverted one and worth asserting from the caller's side. */
/* THE BUILDER IS OURS NOW, and this stubs the port rather than a ROM
 * call: sis_gate reaches sis_sight directly, which is why $264AA left
 * romcall.h. The record and the inverted boolean are what this records,
 * and asserting them from the caller's side is the whole reason the
 * builder lives in its own file. */
void sis_sight(struct sis_mob_head *rec, int16_t mode)
{
    n_1281c++;
    last_1281c = (struct sis_player_rec *)rec;
    last_264aa_notslot = mode;
}

/* $2591A'S TWO ROM CALLS. The search stub ACTS as well as records, and
 * that is deliberate: $262B2 answers through sis_respawn_x,
 * sis_respawn_y and sis_respawn_attr rather than through a return value,
 * so a stub that only counted would leave the port reading whatever the
 * last test left in those cells and the position check would pass
 * against a stale number.
 *
 * EACH ALSO RECORDS WHAT IT SAW, which is how group N checks the ORDER
 * without a trace. The search runs first, so it must see the record's
 * OLD position; the requester runs last, so it must see every field this
 * routine sets. Those two observations pin the first and last of the
 * seven calls, and nothing else in the group can. */
static int n_13966;
static uint32_t r13966_saw_ground, r13966_saw_pos_x;
static uint8_t r13966_saw_cls, r13966_saw_attr;

/* THE OBSERVATION MOVED DOWN ONE CALL. This used to stub $262B2, which
 * group N's order check read through; $262B2 is sis_rfind now, so the
 * first thing sis_rsetup reaches is $2637A, with the same record and the
 * same still-old position. Group N asserts exactly what it did.
 *
 * It answers like a search that SUCCEEDED, clearing the $FF sentinel, so
 * sis_rfind returns before its own walk. That keeps group N about
 * sis_rsetup's seven calls rather than about the walk, which group P
 * covers on its own. */
static int n_17cb8;
static int32_t cb8_answer;
static int32_t cb8_first_x, cb8_first_y, cb8_last_x, cb8_last_y;
static int32_t cb8_last_radius;
static int32_t cb8_reject_x, cb8_reject_y;
static uint32_t cb8_saw_pos_x;

/* sis_prox's stub ($17CB8), and it is a stub and not the port because
 * this binary links no proximity.c: the real scan's answer would depend
 * on where the marbles are, and these groups are about the two searches.
 * The scan's own behavior is tests/test_proximity.c's.
 *
 * IT IS ALSO WHERE THE SEARCH ITSELF IS NOW WATCHED. $2637A used to be a
 * ROM call with a stub of its own, which is what counted entries and read
 * the record it was handed; the port took its place, so the nearest thing
 * still observable from outside is its first probe. cb8_saw_pos_x
 * therefore carries what b2637_saw_pos_x did, and keeps N7's ordering
 * check intact.
 *
 * THE FIRST PROBE AND THE LAST ARE BOTH KEPT, because the
 * two things group P has to show are that the walk STARTS on the
 * terminator and that it then runs BACKWARDS: the first x pins the
 * former at 2044 and the last pins which entry matched. cb8_answer lets
 * a case make the scan reject every point, which is the only way to
 * reach the no-match path.
 *
 * cb8_reject_x REJECTS ONE POINT RATHER THAN ALL OF THEM, which is what
 * separates "the occupied point was skipped" from "the search gave up":
 * with cb8_answer alone every case that reaches the scan rejects
 * everything, and a port that lowered its best-so-far BEFORE asking would
 * agree with that. */
int32_t sis_prox(const struct sis_player_rec *rec, int32_t x, int32_t y,
                 int32_t radius)
{
    if (n_17cb8 == 0) {
        cb8_first_x = x;
        cb8_first_y = y;
        cb8_saw_pos_x = rec->pos_x.all;
    }
    cb8_last_x = x;
    cb8_last_y = y;
    cb8_last_radius = radius;
    n_17cb8++;

    if (cb8_reject_x != 0 && x == cb8_reject_x && y == cb8_reject_y) {
        return 1;
    }
    return cb8_answer;
}

/* sis_region_entered's stub ($13966), and a stub for the same reason sis_prox
 * above is one: this binary links no region.c. The real routine does
 * nothing at all on any level but 3 and 4, and every case here runs on
 * level 0 or 1, so linking it would make these counts say only that it
 * returned early. What it does on its own levels is group R's. */
void sis_region_entered(const struct sis_player_rec *rec)
{
    n_13966++;
    r13966_saw_ground = rec->ground.all;
    r13966_saw_pos_x = rec->pos_x.all;
    r13966_saw_cls = rec->cls;
    r13966_saw_attr = rec->region;
}

/* $158AC's stub. THE LAST ID AND THE COUNT ARE BOTH KEPT because the
 * two things group O has to separate are "asked for the wrong sound"
 * and "asked at all": sub-op 9 must make no request, and sub-op 4 must
 * make exactly one of two. */
static int n_158ac;
static int32_t s158ac_saw;

/* $158AC ANSWERS NOW, for $117B2's coin path. Nothing here
 * reads it, so the stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t sound)
{
    n_158ac++;
    s158ac_saw = sound;
    return 0;
}

/* $15884's stub, counted and not acted. The impact's loud arm is the
 * only caller in this file, and what groups U and T need from it is
 * whether the arrival mode reached it: the pair it would ask for goes
 * through the stub above, which cannot tell them apart from the
 * planter's own $38. */
static int n_15884;

void sis_15884(void)
{
    n_15884++;
}

/* $15BD0's stub. The impact's other-record arm is its only caller here,
 * and group V reads the record and both flags back: the arm is dead in
 * the game, so the host is the only place that can ask. */
static int n_15bd0;
static const void *last_15bd0;
static int32_t s15bd0_players, s15bd0_kill;

/* The pointer cannot take a const: this stub stands in for the real
 * sis_marble_despawn, which writes through it, and a signature that
 * disagrees with marble.h is a different function. */
/* cppcheck-suppress constParameterPointer */
void sis_marble_despawn(struct sis_marble_rec *rec, int32_t players,
                        int32_t kill)
{
    n_15bd0++;
    /* THE CAST IS EXPLICIT because the record types carry a storage
     * order: GCC rejects the assignment without it. */
    last_15bd0 = (const void *)rec;
    s15bd0_players = players;
    s15bd0_kill = kill;
}

/* $1B12A'S STUB IS GONE, and with it the two counters group A used to
 * read. The stub wrote a cube from numbers a vector set, which let group
 * I steer the insertion scan without a box; the port derives the box
 * from the kind, so group I now picks KINDS whose box it wants - $2C for
 * a point at the origin, which sorts to the front, and $00 for the far
 * corner, which sorts behind everything. Both reach no table and no
 * record, which is what keeps group I about the queue.
 *
 * WHAT THE STUB WAS ALSO FOR, and what replaces it: it wrote all six
 * words so that a caller staging a short local was caught by ASan here
 * rather than as a smashed return address on the board. The port writes
 * the same six, so that cover is unchanged and now comes from the real
 * code. */


/* $28CA6's two display calls, counted rather than acted: $26F3E is the
 * display-list builder, ours now as sis_display_build, and $28DEA the
 * hand-off after it. What this file checks about them is that they are
 * reached the right number of times in the right order, so the stub
 * stays even though the real one would link: running the genuine
 * builder here would need the whole record table staged, and this file
 * is about the ORDER of the two calls. */
static int n_26f3e, n_28dea;
static int latch_when_26f3e_first;

void sis_display_build(void)
{
    if (n_26f3e == 0)
        latch_when_26f3e_first = sis_frame_latch;
    n_26f3e++;
}

/* A PORT NOW, STILL STUBBED HERE, and for this one the stub is not a
 * convenience: src/pace.c spins until a vblank interrupt clears its
 * cell, and nothing on a host ever will. Counting the call is all a
 * host group can do with it. */
void sis_frame_wait(void)
{
    n_28dea++;
}

/* The level header this points sis_lvlrec at. A real object: $259E2
 * reads `start[s]` as one word and splits it into a high byte for x and
 * a low byte for y, which records.h declares as start[s][0] and [1]. */
static struct sis_level_header hdr;

static const struct sis_player_rec blank;

/* Clear the state by ASSIGNMENT. Nothing here knows a length. */
static void reset(uint16_t level, uint16_t nslots)
{
    uint16_t i;

    for (i = 0; i < (uint16_t)(sizeof sis_slots / sizeof sis_slots[0]); i++)
        sis_slots[i] = blank;

    hdr.start[0][0] = 1;
    hdr.start[0][1] = 2;
    hdr.start[1][0] = 3;
    hdr.start[1][1] = 4;
    sis_lvlrec = &hdr;

    sis_level = level;
    sis_nslots = nslots;
    sis_tile_x = 0;
    sis_tile_y = 0;
    /* CLEARED HERE SO NO GROUP INHERITS THEM. These three are
     * sis_query_point's outputs, the real one is stubbed above, and
     * group L drives them directly. Leaving them alone made group A's
     * projection depend on whichever vector had run last. */
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_camtotal = 0;

    /* AN EMPTY LIST IS A TERMINATOR AT INDEX 0, not a zeroed list.
     * $18E9E reads $FF as the end, so a dlist of zeros would send the
     * scan through all 31 entries comparing against object 0 and then
     * give up, which is a full list rather than an empty one. The
     * object list is cleared because a zero kind is what marks an entry
     * free. */
    for (i = 0; i < (uint16_t)(sizeof sis_dlist / sizeof sis_dlist[0]); i++)
        sis_dlist[i] = 0xFF;
    for (i = 0; i < SIS_OLIST_COUNT; i++) {
        sis_olist[i].kind = 0;
        sis_olist[i].index = 0;
        sis_olist[i].lo[0] = sis_olist[i].lo[1] = sis_olist[i].lo[2] = 0;
        sis_olist[i].hi[0] = sis_olist[i].hi[1] = sis_olist[i].hi[2] = 0;
    }

    /* THE IMAGE IS CLEARED EVERY RESET, not once at startup: $1B12A's
     * table arms read it, so a vector that stages a record would
     * otherwise leave it staged for the next one. sis_host_image is
     * pointed here rather than left null, which is what it was before
     * this routine had a table to follow. */
    memset(image, 0, sizeof image);
    sis_host_image = image;

    /* AND THE RECORD ARRAYS, for the reason just given. The five tables
     * our .rodata carries point straight at these, so a record staged in
     * one outlives its vector exactly as a record in the image used to
     * before the line above existed. */
    memset(sis_actorrec, 0, sizeof sis_actorrec);
    memset(sis_acidrec, 0, sizeof sis_acidrec);
    memset(sis_minirec, 0, sizeof sis_minirec);
    memset(sis_birdrec, 0, sizeof sis_birdrec);
    memset(sis_driverec, 0, sizeof sis_driverec);

    n_1bab2 = n_1cc62 = n_1281c = 0;
    last_1bab2 = NULL;
    last_1281c = NULL;
    last_264aa_notslot = -1;
}

/* `(byte << 19) + 0x40000`: the pixel coordinate in the high word of a
 * 16.16 fixed point, plus half a tile. Spelled out rather than shared
 * with the port, so a wrong shift there is not a wrong shift here too. */
static uint32_t want_coord(int32_t tile)
{
    return (uint32_t)(tile * 0x80000) + 0x40000u;
}

static void group_a_one_live_slot(void)
{
    const struct sis_player_rec *r = &sis_slots[0];

    reset(0, 1);
    sis_slots[0].status = 3;
    sis_slots[0].index = 0;
    sis_setup();

    check(r->status == 1, "A status becomes 1");
    check(r->pos_x.all == want_coord(1), "A pos_x from start[0][0]");
    check(r->pos_y.all == want_coord(2), "A pos_y from start[0][1]");
    check(r->ground.all == GROUND_ANSWER, "A ground takes 1cc62's answer");

    /* The tile cache is invalidated so the move above is seen as one. */
    check(sis_tile_x == 0xFFFF, "A tile_x invalidated");
    check(sis_tile_y == 0xFFFF, "A tile_y invalidated");

    check(r->timer.sixths == -1, "A the clock seeded stopped");
    check(r->pulse_slow == 0xFF, "A +$70 stored");
    check(r->pulse_fast == 0xFF, "A +$71 stored");
    /* +$6F is NOT written: the ROM stores at +$6E, +$70 and +$71 and
     * skips the byte between them, which is why those are three fields
     * here rather than one array of four. */
    check(r->timer.res_5 == 0, "A the timer's last byte untouched");

    check(r->timer.tenths == 9, "A the tenths prescaler reloaded");
    check(r->timer.secs == 0, "A the seconds cleared below level 2");
    check(r->cls == 0, "A cls stays 0 off level 3");
    check(r->unk_59 == 0, "A unk_59 untouched off level 3");

    /* TWICE, AND IT WAS ONE WHILE $1B9CC WAS A STUB. $259B4 queries the
     * point itself at $25A46 and then calls $1B9CC at $25AB8, whose own
     * first act is to query it again at $1B9F2. The stub counted the
     * call and stopped there, so this read 1 and the second query was
     * invisible; the port makes it, as the ROM does. */
    check(n_1bab2 == 2 && last_1bab2 == r,
          "A query_point twice, the second from 1b9cc");
    check(n_1cc62 == 1, "A 1cc62 once");
    /* $25B40 RUNS FOR REAL HERE now, so what was a call count is the
     * effect instead. The numbers are written out rather than read back
     * from the table the port reads, which is what lets a wrong shift
     * or a swapped axis fail: 2 << 11 is 4096, and the y table's third
     * entry is -4, so -8192. */
    check(r->rose[0][0] == 4096, "A 25b40 seeds rose x");
    check(r->rose[1][2] == -8192, "A 25b40 seeds rose y");
    check(r->rose[2][7] == 0, "A 25b40 leaves rose z flat");
    check(r->rose_phase == 0, "A 25b40 clears the phase");
    /* $1B9CC RUNS FOR REAL NOW, so the counter it used to bump is gone
     * and what it did is asserted instead: it pushed this record's
     * projection onto the front of the history. reset() leaves the three
     * query outputs at zero, so the column is the bare $88 and the row
     * is the sentinel's high word plus $54. A port that never pushed
     * would leave both at zero. */
    check(r->trail[0].w.col == 0x88, "A 1b9cc pushed the column");
    check(r->trail[0].w.row == (int16_t)(0x10 + 0x54),
          "A 1b9cc pushed the row");
    check(r->trail[1].all == 0 && r->trail[2].all == 0,
          "A and the two older entries are still clear");
    /* $1C014 RUNS FOR REAL NOW TOO, and its counter is gone the same
     * way. What it did is four descriptors, and every number below was
     * worked out from the seed rather than read back off the port:
     *
     * The marble is STOPPED here - reset(0, 1) clears both velocities -
     * and the level is 0, not 5, so the rose is not turned at all and
     * rose_phase is not stepped either. $1C092 branches past both. What
     * remains is the projection, the sort and the four pairs, which is
     * the half of the routine this group can see.
     *
     * The seed is `windrose << 11`, so the eight directions are
     * (4096, 4096), (4096, -4096), (0, -8192), (-4096, -4096),
     * (-8192, 0), (-4096, 4096), (0, 8192) and (8192, 0), all with z 0.
     * $1B9CC has just put the record at column $88 and row $64, and the
     * projection adds seven to the row, so with
     *   col = (($88 * 2) + ((y - x) >> 10)) >> 1
     *   row = ((107 * 2) + ((0 - ((y + x) >> 1)) >> 10)) >> 1
     * the points are (136,105) (132,107) (132,109) (136,109) (140,109)
     * (140,107) (140,105) and (132,105).
     *
     * The sort leaves them (132,107) (132,109) (132,105) (136,109)
     * (136,105) (140,107) (140,105) (140,109), which pairs as
     *   run 0 rise  2 -> sis_oritab[2][0] = 19, y $88 - 4 = 103
     *   run 4 rise  4 -> clamped to [4][2]  = 27, y 105 - 2 = 103
     *   run 4 rise  2 -> clamped to [2][2]  = 21, y 105 - 4 = 101
     *   run 0 rise  4 -> sis_oritab[4][0] = 25, y 105 - 2 = 103
     *
     * THE TWO CLAMPED PAIRS ARE WHY THIS IS WORTH ASSERTING. A run of 4
     * is capped at 2, so a port that forgot the cap would index past the
     * row and read the next one's first word. The rises are all
     * POSITIVE, so the descending arm - the $8000 bit, the backed-off
     * column - is NOT reached here. That arm, the turn and the level-5
     * tilt are groups F, G and H of tests/test_orient.c, which drives the
     * routine directly rather than through a slot's setup. */
    check(r->ori[0].code == 19 && r->ori[0].x == 132 && r->ori[0].y == 103,
          "A 1c014 wrote the first descriptor");
    check(r->ori[1].code == 27 && r->ori[1].x == 132 && r->ori[1].y == 103,
          "A 1c014 clamped the second pair's run");
    check(r->ori[2].code == 21 && r->ori[2].x == 136 && r->ori[2].y == 101,
          "A 1c014 clamped the third pair's run");
    check(r->ori[3].code == 25 && r->ori[3].x == 140 && r->ori[3].y == 103,
          "A 1c014 wrote the fourth descriptor");
    /* $1281C RUNS FOR REAL HERE TOO, so this is the gate's own effect
     * plus what it hands on. THE ROW IT GATES ON IS $1B9CC'S NOW, not
     * the zero reset() used to leave: the projection above puts it at
     * $64, which is inside the window, so the shadow is set and the
     * builder is reached. THE FLAG IS 0 BECAUSE THIS IS A PLAYER SLOT: r is
     * &sis_slots[0], and the argument is 1 only for a record that is
     * NEITHER slot. A port that read the `seq` the other way round
     * passes every other check in this file and fails this one. */
    check(r->shadow == 1, "A the gate set the shadow flag");
    check(n_1281c == 1 && last_1281c == r,
          "A the builder once with the record");
    check(last_264aa_notslot == 0, "A the flag is 0 for a player slot");
    /* $1B12A IS NOT OBSERVABLE FROM HERE, which took a failing assertion
     * to establish and is worth writing down rather than leaving as an
     * absence. The box it fills is $18E6C's own LOCAL: $18F0C writes
     * only the kind and the index into the object list, so the six
     * words go into the sort comparison and are then dropped. And with
     * the empty list $259B4 always enters on, that comparison is never
     * reached either - the scan breaks on the terminator first.
     *
     * So no edit to the kind 1 arm can fail anything in group A. The
     * arity it used to prove through a stub's counter is proved below
     * by the pair that reached the object; the arm itself is group M's.
     *
     * WHAT THE CALL COUNT COULD NOT SEE. $18E6C is this port's now, so
     * the spawn is checked by its effect: the first free object list
     * entry carries the pair, and the display list carries that
     * entry's index with the terminator pushed up behind it. */
    check(sis_olist[0].kind == 1 && sis_olist[0].index == 0,
          "A the spawn landed in object 0");
    check(sis_dlist[0] == 0 && sis_dlist[1] == 0xFF,
          "A and its index went into the list");
    check(sis_olist[1].kind == 0, "A one entry taken, not two");
}

static void group_b_level_three_classes(void)
{
    reset(3, 2);
    sis_slots[0].status = 3;
    sis_slots[0].index = 0;
    sis_slots[1].status = 3;
    sis_slots[1].index = 1;
    sis_setup();

    /* $25B0A tests the index: zero takes $17, anything else $18. */
    check(sis_slots[0].cls == 0x17, "B index 0 takes class $17");
    check(sis_slots[1].cls == 0x18, "B index 1 takes class $18");
    check(sis_slots[0].unk_59 == 0xFF, "B unk_59 on slot 0");
    check(sis_slots[1].unk_59 == 0xFF, "B unk_59 on slot 1");

    /* Level 3 is not below 2, so this one is NOT cleared. The field is
     * zero from the reset, so give it a value the clear would remove. */
    check(spawned() == 2, "B both slots spawned");
    check(sis_slots[1].pos_x.all == want_coord(3), "B slot 1 reads start[1]");
    check(sis_slots[1].pos_y.all == want_coord(4), "B slot 1 pos_y");
}

static void group_c_bonus_seconds_survive_above_level_two(void)
{
    reset(2, 1);
    sis_slots[0].status = 3;
    sis_slots[0].timer.secs = 0x1234;
    sis_setup();

    /* $25AE4 compares 2 against the level with a signed `ble`, so at
     * level 2 the clear is SKIPPED. NAME THE EDIT THAT MAKES THIS FAIL:
     * turn the port's `< 2` into `<= 2`. */
    check(sis_slots[0].timer.secs == 0x1234,
          "C the bonus seconds survive at level 2");
}

static void group_d_status_two_is_cleared(void)
{
    reset(0, 1);
    sis_slots[0].status = 2;
    sis_slots[0].index = 7;
    sis_setup();

    /* Anything but 3 is cleared to 0 and then skipped, so the body
     * never runs: no calls, and the index is left alone. */
    check(sis_slots[0].status == 0, "D status 2 is cleared to 0");
    check(sis_slots[0].index == 7, "D index untouched");
    check(sis_slots[0].pos_x.all == 0, "D no position written");
    check(n_1bab2 == 0 && spawned() == 0, "D nothing called");
    check(sis_tile_x == 0, "D tile cache untouched");
}

static void group_e_status_zero_is_skipped(void)
{
    reset(0, 1);
    sis_slots[0].status = 0;
    sis_setup();

    check(sis_slots[0].status == 0, "E status 0 stays 0");
    check(n_1bab2 == 0, "E nothing called");
}

static void group_f_nslots_bounds_the_loop(void)
{
    reset(0, 1);
    sis_slots[0].status = 3;
    sis_slots[1].status = 3;
    sis_setup();

    /* nslots is 1, so slot 1 is not visited however live it looks.
     * $25B30 compares against sis_nslots, not the array's size. */
    check(sis_slots[0].status == 1, "F slot 0 ran");
    check(sis_slots[1].status == 3, "F slot 1 untouched by nslots 1");
    check(spawned() == 1, "F one spawn only");
}

/* THE SAME TWO VECTORS diff_25b40.rhai runs on the board, named to
 * match so a failure here and a failure there are the same case. The
 * board compares against Atari's own routine; this compares against
 * numbers written out by hand, so the two cannot agree by sharing a
 * mistake. */
static void group_g_rose_seed(void)
{
    static const int16_t want_x[8] = {4096, 4096, 0, -4096, -8192, -4096, 0, 8192};
    static const int16_t want_y[8] = {4096, -4096, -8192, -4096, 0, 4096, 8192, 0};
    struct sis_player_rec *r = &sis_slots[0];
    int i;

    reset(1, 1);

    /* Poison every word the routine must write, so a word it leaves
     * alone fails rather than reading as a zero somebody else wrote. */
    for (i = 0; i < 8; i++) {
        r->rose[0][i] = 0x5A5A;
        r->rose[1][i] = 0x5A5A;
        r->rose[2][i] = 0x5A5A;
    }
    r->rose_phase = 0x5A;

    sis_rose_seed(r);

    for (i = 0; i < 8; i++) {
        check(r->rose[0][i] == want_x[i], "j0 rose x word");
        check(r->rose[1][i] == want_y[i], "j0 rose y word");
        check(r->rose[2][i] == 0, "j0 rose z word");
    }
    check(r->rose_phase == 0, "j0 the phase clears");

    /* Every word is written every call, so a second call on a record it
     * has already filled changes nothing. */
    sis_rose_seed(r);
    for (i = 0; i < 8; i++)
        check(r->rose[2][i] == 0, "j1 rose z still flat");
    check(r->rose[0][4] == -8192, "j1 rose x unchanged");
}

/* THE FOUR WINDOW EDGES AND THE INVERTED FLAG, named for the vectors
 * diff_1281c.rhai runs on the board. Both ends are off by one from the
 * obvious reading, so a port with one `>=` too many is correct
 * everywhere except exactly here. */
static void group_h_shadow_gate(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* RELABELED H, and they were J. This group is group_h and its
     * vectors said J1 to J5, which collided with group_j the moment
     * that group existed: a failing line reading "J1" named two
     * different vectors in two different groups. The row this group
     * tests did not change.
     *
     * H1/H2: the low edge. -$10 is OUT, -$F is IN. */
    reset(1, 1);
    r->trail[0].w.row = -0x10;
    r->shadow = 0x5A;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 0, "H1 -$10 fails the window");
    check(n_1281c == 0, "H1 the builder is not reached");

    r->trail[0].w.row = -0x0F;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 1, "H2 -$F passes");
    check(n_1281c == 1, "H2 the builder is reached");

    /* H3/H4: the high edge. $FF is IN, $100 is OUT. */
    r->trail[0].w.row = 0xFF;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 1, "H3 $FF passes");

    r->trail[0].w.row = 0x100;
    r->shadow = 0x5A;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 0, "H4 $100 fails, and the flag still clears");
    check(n_1281c == 0, "H4 the builder is not reached");

    /* H5: a player slot takes flag 0; H6: anything else takes 1. The
     * second slot is a player slot too, which is the arm a port that
     * compared against only $400018 would get wrong. */
    r = &sis_slots[1];
    r->trail[0].w.row = 0;
    n_1281c = 0;
    sis_gate(r);
    check(last_264aa_notslot == 0, "H5 slot 1 is a player slot too");

    {
        static struct sis_player_rec other;

        other.trail[0].w.row = 0;
        other.shadow = 0;
        n_1281c = 0;
        sis_gate(&other);
        check(n_1281c == 1, "H6 an ordinary record reaches the builder");
        check(last_264aa_notslot == 1, "H6 and takes flag 1");
        check(other.shadow == 1, "H6 with its shadow set");
    }
}

/* $18E6C's own branches, which $259B4 never reaches: it always enters
 * with an empty list and a free object, so the insert, both bounds and
 * both bail-outs are only reachable from here. The board row cannot
 * reach them either - attract makes ONE call to this routine. */
/* THE TWO KINDS THIS GROUP STAGES WITH, and why they are these two.
 * $1B12A is real code now, so the staged box comes from the kind rather
 * than from numbers a vector sets, and the group needs a box in front of
 * the list for some vectors and behind it for others. Kind $2C is a
 * point at the origin and kind $00 is a point at $7FFF, which are
 * exactly those two - and NEITHER READS A TABLE OR A RECORD, so this
 * group stays about the insertion scan instead of becoming a second
 * test of the dispatch. Group M is where the dispatch is tested. */
#define MOB_FRONT 0x2Cu
#define MOB_BACK 0x00u

/* Put the records a list slot names far from the origin, so a staged
 * point at the origin sorts in front of every one of them. Boxes rather
 * than a canned answer: the comparison is this port's own code now. */
static void stack_list_behind(void)
{
    uint16_t i;

    for (i = 0; i < SIS_OLIST_COUNT; i++) {
        sis_olist[i].lo[0] = sis_olist[i].lo[1] = sis_olist[i].lo[2] = 100;
        sis_olist[i].hi[0] = sis_olist[i].hi[1] = sis_olist[i].hi[2] = 110;
    }
}

static void group_i_spawn_queue(void)
{
    uint16_t i;

    /* I1: THE SHIFT. A staged box in front of the whole list stops the
     * scan at once, which puts the new entry at the front and moves the
     * three behind it up one while the terminator follows them. */
    reset(1, 1);
    stack_list_behind();
    sis_dlist[0] = 5;
    sis_dlist[1] = 6;
    sis_dlist[2] = 7;
    sis_dlist[3] = 0xFF;
    sis_mob_add(MOB_FRONT, 9);
    check(sis_dlist[0] == 0, "I1 the new entry took the front");
    check(sis_dlist[1] == 5 && sis_dlist[2] == 6 && sis_dlist[3] == 7,
          "I1 the three behind it moved up");
    check(sis_dlist[4] == 0xFF, "I1 and the terminator followed");
    check(sis_olist[0].kind == MOB_FRONT && sis_olist[0].index == 9,
          "I1 the pair reached the object");

    /* I2: THE COPY BOUND, which is base + $1E and NOT the scan's $1F.
     * With no terminator at all the shift starts past the end, and
     * $18F2A's test drops the copy that would write index 32: the last
     * entry keeps its own value and the one below it is what falls off.
     * Spelling both bounds $1F instead writes one byte past the list. */
    reset(1, 1);
    stack_list_behind();
    /* EVERY ENTRY A REAL OBJECT INDEX. The scan hands each one to the
     * comparison as &sis_olist[entry], and the ROM does the same with
     * its own table at $1F0E2, so an entry of 32 reads past the end in
     * both. The three at the top are distinct so a widened bound shows
     * up as the wrong value rather than a coincidence. */
    for (i = 0; i < 29; i++)
        sis_dlist[i] = (uint8_t)i;
    sis_dlist[29] = 10;
    sis_dlist[30] = 20;
    sis_dlist[31] = 30;
    sis_mob_add(MOB_FRONT, 9);
    check(sis_dlist[31] == 30, "I2 the last entry was not written");
    check(sis_dlist[30] == 10, "I2 the one below it took its neighbor");
    check(sis_dlist[0] == 0, "I2 the new entry still went in");

    /* I3: A LIST WITH NOWHERE TO STOP. No terminator, and a staged box
     * BEHIND the whole list so the comparison never fires, walks the
     * scan to the bound; $18EDA then returns without touching either
     * list. The cleared records are at the origin and the staged point
     * is at $7FFF, which is the reverse of I1 and I2. */
    reset(1, 1);
    for (i = 0; i < 32; i++)
        sis_dlist[i] = 3;
    sis_mob_add(MOB_BACK, 9);
    check(sis_dlist[0] == 3 && sis_dlist[31] == 3, "I3 the list is untouched");
    /* THE BOX IS WHAT SAYS NO SLOT WAS TAKEN, not the kind. Kind $00 is
     * also the free marker, so asserting `kind == 0` here would hold
     * whether the routine bailed or wrote the staged pair into a record
     * - the vacuous shape this check used to have. A taken slot would
     * carry $7FFF in its low corner. */
    check(sis_olist[0].lo[0] == 0, "I3 and no object was taken");

    /* I4: NO FREE OBJECT. Every kind set sends the search past the 31st
     * record, and $18EFC returns before anything is written. */
    reset(1, 1);
    for (i = 0; i < SIS_OLIST_COUNT; i++)
        sis_olist[i].kind = 2;
    sis_mob_add(MOB_FRONT, 9);
    check(sis_dlist[0] == 0xFF, "I4 the list kept its terminator");
    for (i = 0; i < SIS_OLIST_COUNT; i++)
        if (sis_olist[i].kind != 2) {
            check(0, "I4 an occupied object was overwritten");
            break;
        }
}

/* $1A80A has EIGHT exits and group I reaches two of them. Each vector
 * below names the one it lands on, and the boxes are built so the tests
 * ahead of it all fall through: a vector that stopped early would be
 * checking a different branch and still passing. */
static void set_box(struct sis_mob *m, int16_t l0, int16_t l1, int16_t l2,
                    int16_t h0, int16_t h1, int16_t h2)
{
    m->lo[0] = l0;
    m->lo[1] = l1;
    m->lo[2] = l2;
    m->hi[0] = h0;
    m->hi[1] = h1;
    m->hi[2] = h2;
}

static void group_j_painter_order(void)
{
    static struct sis_mob ex, cand;

    /* EVERY VECTOR HERE IS BUILT SO THE FALL-THROUGH ANSWERS THE OTHER
     * WAY. That is not decoration: the first draft of J1 used boxes
     * one apart, and flipping $1A870's `<=` to `<` still answered 0
     * through the axis-1 test three branches later, so the vector held
     * for the wrong reason and the teeth test passed. Four of these
     * nine were vacuous that way. A vector for a branch that returns 1
     * is worthless unless skipping the branch returns 0, because five
     * of the eight exits answer 1.
     *
     * J1: the first sum test, on the equal case, which $1A870's `bgt`
     * leaves OUT. Two degenerate boxes at the origin: all four sums are
     * 0, so `<=` answers 0 here and `<` falls into the second sum test,
     * where 0 <= 0 answers 1. This is also the cleared state the list
     * starts in. */
    set_box(&ex, 0, 0, 0, 0, 0, 0);
    set_box(&cand, 0, 0, 0, 0, 0, 0);
    check(sis_mob_precedes(&ex, &cand) == 0, "J1 equal sums answer 0");

    /* J2: the second sum test, also on its equal case. cand_far and
     * ex_near are both 5 while ex_far is 15, so the first test falls
     * through and this one answers 1; dropping it reaches the axis-1
     * test, where cand->lo[1] and ex->hi[1] are both 5 and the answer
     * is 0. */
    set_box(&ex, 5, 0, 0, 5, 5, 5);
    set_box(&cand, 0, 5, 0, 0, 5, 0);
    check(sis_mob_precedes(&ex, &cand) == 1, "J2 equal sums answer 1");

    /* J3 to J8: the sums now OVERLAP, so each of these reaches the
     * per-axis chain. Axis 1 is tested first, then axis 0, then 2. */
    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 0, 10, 0, 10, 20, 10);
    check(sis_mob_precedes(&ex, &cand) == 0, "J3 axis 1, candidate past");

    /* J4 and J6 answer 1, so each is arranged for the NEXT 0-answering
     * test to fire if its own is skipped: here axis 0 would separate
     * the other way, at cand->lo[0] 5 against ex->hi[0] 5. */
    set_box(&ex, 0, 10, 0, 5, 20, 10);
    set_box(&cand, 5, 0, 0, 10, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 1, "J4 axis 1, existing past");

    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 10, 0, 0, 20, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 0, "J5 axis 0, candidate past");

    /* J6, with axis 2 left ready to separate the other way if the
     * axis-0 test is skipped: cand->lo[2] 5 against ex->hi[2] 5. */
    set_box(&ex, 10, 0, 0, 20, 10, 5);
    set_box(&cand, 0, 0, 5, 10, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 1, "J6 axis 0, existing past");

    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 0, 0, 10, 10, 10, 20);
    check(sis_mob_precedes(&ex, &cand) == 0, "J7 axis 2, candidate past");

    /* J8: every axis overlaps, so the chain runs out and $1A8C6
     * answers 1. Two boxes at the same place is the plainest case of
     * it and the one a sort hits whenever two objects coincide. */
    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 0, 0, 0, 10, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 1, "J8 full overlap answers 1");

    /* J9: THE SUMS MUST BE 32-BIT. Three words summing to 40000 are a
     * NEGATIVE word, so a 16-bit ex_far of -25536 is <= a cand_near of
     * 1000 and the first test answers 0, where the real sums fall
     * through every test and answer 1. Narrowing these four sums to
     * int16_t is the edit this vector exists to fail. */
    set_box(&ex, 0, 0, 0, 13334, 13333, 13333);
    set_box(&cand, 334, 333, 333, 400, 400, 400);
    check(sis_mob_precedes(&ex, &cand) == 1, "J9 the sums do not wrap");
}

/* A degenerate cube at `d` on all three axes, so the record's sort key
 * is 3*d and two records order by `d` alone. That reduces $1A80A to its
 * two sum tests, which is what a sort vector wants: the per-axis chain
 * is group J's subject and would only obscure which pair swapped. With
 * equal depths the first sum test's equal case answers 0, so a record
 * never precedes one at its own depth and the pass leaves the pair. */
static void set_depth(uint8_t which, int16_t d)
{
    set_box(&sis_olist[which], d, d, d, d, d, d);
}

/* $1A7A8, one gapped exchange pass. THE BOARD CANNOT SEE MOST OF THIS:
 * attract's list is short and nearly sorted, so the pass does little and
 * the terminator and bound cases never arise there.
 *
 * WHICH WAY THE SORT RUNS, since every assertion below depends on it:
 * with degenerate cubes, sis_mob_precedes(existing, cand) answers 1 when
 * cand's depth is STRICTLY LESS than existing's, so a pass carries
 * smaller depths toward the front. */
static void group_k_sort_pass(void)
{
    uint16_t i;

    /* K1: THE SWAP, and the argument order with it. Entry 0's object is
     * deeper than entry 1's, so the pair is out of order and the pass
     * exchanges the two bytes. Handing $1A80A its two records the other
     * way round answers 0 here and leaves the list alone, which is the
     * edit this vector is for. */
    reset(1, 1);
    set_depth(0, 10);
    set_depth(1, 5);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[0] == 1 && sis_dlist[1] == 0, "K1 the pair swapped");

    /* K2: AND NOT OTHERWISE. The same list already in order. An
     * unconditional swap passes K1 and fails here. */
    reset(1, 1);
    set_depth(0, 5);
    set_depth(1, 10);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[0] == 0 && sis_dlist[1] == 1, "K2 the ordered pair is left");

    /* K3: THE GAP IS USED. With a gap of 2 the pass compares entries 0
     * and 2 and never looks at entry 1, which is between them and would
     * swap with entry 0 if the gap were ignored. */
    reset(1, 1);
    set_depth(0, 10);
    set_depth(1, 1);
    set_depth(2, 5);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_dlist[2] = 2;
    sis_mob_sortpass(2);
    check(sis_dlist[0] == 2 && sis_dlist[2] == 0, "K3 the gapped pair swapped");
    check(sis_dlist[1] == 1, "K3 the entry between them was skipped");

    /* K4 and K5: THE TWO TERMINATOR TESTS, one apiece. Removing either
     * one does not merely sort too much: $FF is not an object index, so
     * the pass would read record 255 of a 31-record array. That is what
     * these two fail with, and it is why the tests are there.
     *
     * K4, the near cursor's: a terminator at index 0 stops the pass
     * before anything, leaving a disordered pair behind it. */
    reset(1, 1);
    set_depth(0, 10);
    set_depth(1, 1);
    sis_dlist[0] = 0xFF;
    sis_dlist[1] = 0;
    sis_dlist[2] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[1] == 0 && sis_dlist[2] == 1,
          "K4 the near terminator stopped the pass");

    /* K5, the far cursor's: an ordered pair first, so the pass does one
     * comparison and then meets the terminator at index 2 with a
     * disordered pair sitting past it. */
    reset(1, 1);
    set_depth(0, 5);
    set_depth(1, 10);
    set_depth(2, 10);
    set_depth(3, 1);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_dlist[2] = 0xFF;
    sis_dlist[3] = 2;
    sis_dlist[4] = 3;
    sis_mob_sortpass(1);
    check(sis_dlist[0] == 0 && sis_dlist[1] == 1, "K5 the first pair is ordered");
    check(sis_dlist[3] == 2 && sis_dlist[4] == 3,
          "K5 the far terminator stopped the pass");

    /* K6: THE BOUND, with no terminator anywhere. Every entry is a real
     * object index and the list is full, so only the cursor bound ends
     * the pass. The last pair is the one out of order, which proves the
     * pass reaches index 31 rather than stopping short.
     *
     * TWO EDITS FAIL IT, in different places. Moving the bound one short
     * fails this assertion, because the last pair is then never
     * compared. Moving it one long does not reach the assertion at all:
     * the port walks `end` as a pointer into a known array, so GCC
     * rejects the build with an array-bounds error before the test runs.
     * Both are the check failing; only the first is the check running. */
    reset(1, 1);
    for (i = 0; i < SIS_OLIST_COUNT; i++)
        set_depth((uint8_t)i, 7);
    set_depth(0, 10);
    set_depth(1, 1);
    for (i = 0; i < SIS_DLIST_LEN; i++)
        sis_dlist[i] = 5;
    sis_dlist[30] = 0;
    sis_dlist[31] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[30] == 1 && sis_dlist[31] == 0, "K6 the last pair swapped");
    check(sis_dlist[29] == 5, "K6 and the pair before it did not");
}

/* $1B9CC, the screen projection and its history. THE BOARD SEES THE
 * PROJECTION AND LITTLE ELSE: the nudge wants three conditions at once
 * and the dedup wants a record that has stopped moving, so the arms
 * below are what the host is for.
 *
 * THE STUBBED QUERY IS WHY THESE WORK. sis_query_point above counts and
 * returns, leaving sis_pub_x and sis_pub_y exactly as a vector set them,
 * so the projection is driven directly rather than through the terrain.
 * The real one is test_heightfield.c's business.
 *
 * ELEVEN BREAKS, EACH WATCHED TO FAIL, and the list is here because two
 * of them found gaps rather than confirming cover. Negating the nudge
 * took all three of L4 and L8; comparing the signed velocity instead of
 * its magnitude took L8 alone; `/ 2` for the shift took L12 alone;
 * dropping the trail[1] comparison took L11; shifting forward took L9,
 * L10, L11 and one of group A's; gating the invalidate on the whole long
 * took L3; reversing the column's difference took L1; swapping the two
 * halves of the packed long took ten; inverting the odd-x test took L4
 * and L6 and L8; `>=` for the velocity bound took L7; and invalidating
 * only one tile cell took L2.
 *
 * THE FIRST DRAFT HAD NO L12 AND ONE CLASS VECTOR. Every sum in it was
 * positive, where `asr` and `/ 2` agree, so the rounding was uncovered
 * however many vectors passed; and a single vector at $30 let the $2F
 * and $31 comparisons be deleted in silence. Both were found by asking
 * what edit each check could survive, not by a failure.
 *
 * WHAT IS STILL NOT COVERED, written down rather than papered over: the
 * ORDER of the two tile writes, since both take the same value, and
 * reading `ground` before the query rather than after, since the stub
 * takes a const pointer and cannot change it. Neither has a vector and
 * neither is claimed to. */
static void group_l_screen_track(void)
{
    struct sis_player_rec *r = &sis_slots[0];
    int16_t want_col, want_row;
    unsigned k;

    /* L1: THE PROJECTION, with the nudge switched off by the class. The
     * column is pub_y - pub_x + $88 and the row is h97e + ground + $54
     * less half the sum, so these two numbers are the arithmetic spelled
     * out a second way; getting them from the port instead would be the
     * fixture agreeing with the code. */
    reset(1, 1);
    sis_pub_x = 100;
    sis_pub_y = 300;
    sis_camtotal = 7;
    r->cls = 0;
    r->ground.w.whole = 9;
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    want_col = (int16_t)(300 - 100 + 0x88);
    want_row = (int16_t)(7 + 9 + 0x54 - (100 + 300) / 2);
    check(r->trail[0].w.col == want_col, "L1 the column is the difference");
    check(r->trail[0].w.row == want_row, "L1 the row is less half the sum");
    check(n_1bab2 == 1, "L1 the ground was queried once");

    /* L2: THE TILE CACHE IS LEFT ALONE on a zero flag, and invalidated
     * on a nonzero one. reset() leaves both cells at $FFFF, so the
     * no-invalidate case has to start from something else to be
     * visible. */
    reset(1, 1);
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_camtotal = 0;
    r->cls = 0;
    r->ground.w.whole = 0;
    sis_tile_x = 0x1234;
    sis_tile_y = 0x5678;
    sis_screen_track(r, 0);
    check(sis_tile_x == 0x1234 && sis_tile_y == 0x5678,
          "L2 a zero flag leaves the tile cache");

    sis_tile_x = 0x1234;
    sis_tile_y = 0x5678;
    sis_screen_track(r, 1);
    check(sis_tile_x == 0xFFFF && sis_tile_y == 0xFFFF,
          "L2 a nonzero flag invalidates it");

    /* L3: ONLY THE LOW BYTE OF THE FLAG. $1B9D4 reads ($1F,SP), so a
     * long whose low byte is zero does NOT invalidate however large the
     * rest of it is. Reading the whole long instead passes L2 and fails
     * here. */
    reset(1, 1);
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_camtotal = 0;
    r->cls = 0;
    r->ground.w.whole = 0;
    sis_tile_x = 0x1234;
    sis_tile_y = 0x5678;
    sis_screen_track(r, 0x100);
    check(sis_tile_x == 0x1234, "L3 only the flag's low byte counts");

    /* L4 to L7: THE NUDGE, which needs all three conditions. Each vector
     * drops exactly one of them and the row must come out two LOWER than
     * L4's, since the nudge adds to the row. */
    /* EVERY ONE OF THE THREE, not just a representative. $1BA02, $1BA0C
     * and $1BA14 each name their own value and dropping any one of them
     * has to fail something; a single vector at $30 would let two of the
     * three comparisons be deleted in silence. */
    want_row = (int16_t)(0x54 - (101 + 301) / 2 + 2);
    for (k = 0; k < 3; k++) {
        static const uint8_t in[3] = { 0x2F, 0x30, 0x31 };

        reset(1, 1);
        sis_pub_x = 101;          /* odd */
        sis_pub_y = 301;
        r->cls = in[k];
        r->vel_x.all = 0x4001;    /* magnitude just past $4000 */
        sis_screen_track(r, 0);
        check(r->trail[0].w.row == want_row, "L4 each of the three nudges");
    }

    /* BOTH SIDES OF THE RANGE. $2E is below it and $32 above, and the
     * nudge has to be absent for each: a port that accepted everything
     * from $2F upward passes at $2E and fails here. */
    for (k = 0; k < 2; k++) {
        static const uint8_t out[2] = { 0x2E, 0x32 };

        reset(1, 1);
        sis_pub_x = 101;
        sis_pub_y = 301;
        r->cls = out[k];
        r->vel_x.all = 0x4001;
        sis_screen_track(r, 0);
        check(r->trail[0].w.row == (int16_t)(want_row - 2),
              "L5 a class outside the three drops it");
    }

    reset(1, 1);
    sis_pub_x = 100;              /* EVEN */
    sis_pub_y = 302;              /* same sum, so the row is comparable */
    sis_camtotal = 0;
    r->cls = 0x30;
    r->ground.w.whole = 0;
    r->vel_x.all = 0x4001;
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == (int16_t)(want_row - 2),
          "L6 an even published x drops it");

    reset(1, 1);
    sis_pub_x = 101;
    sis_pub_y = 301;
    sis_camtotal = 0;
    r->cls = 0x30;
    r->ground.w.whole = 0;
    r->vel_x.all = 0x4000;        /* EQUAL, and $1BA2A takes `ble` out */
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == (int16_t)(want_row - 2),
          "L7 a magnitude of exactly $4000 drops it");

    /* L8: THE MAGNITUDE IS ABSOLUTE, so a velocity past -$4000 nudges
     * just as one past $4000 does. `neg.l` is what makes this work and
     * a port that compared the signed value would fail only here. */
    reset(1, 1);
    sis_pub_x = 101;
    sis_pub_y = 301;
    sis_camtotal = 0;
    r->cls = 0x30;
    r->ground.w.whole = 0;
    r->vel_x.all = (uint32_t)(-0x4001);
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == want_row, "L8 a negative velocity nudges too");

    /* L12: THE SHIFT IS ARITHMETIC AND THE SUM IS NEGATIVE AND ODD,
     * which is the only arrangement that tells `asr.l #1` from `/ 2`.
     * Every other vector here has a positive sum, where the two agree,
     * so without this one the rounding is uncovered however many of
     * them pass. -7 halves to -4 under the instruction and -3 under C's
     * division, and the row carries the difference because it is
     * SUBTRACTED. */
    reset(1, 1);
    sis_pub_x = -7;
    sis_pub_y = 0;
    r->cls = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == (int16_t)(0x54 + 4),
          "L12 a negative odd sum rounds down, not toward zero");

    /* L9: THE SHIFT, and that it runs from the back. Two distinct
     * positions in a row put the first into trail[1] and leave trail[2]
     * as it was; a loop running forward would copy the new front into
     * all three. */
    reset(1, 1);
    sis_camtotal = 0;
    r->cls = 0;
    r->ground.w.whole = 0;
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    r->trail[2].all = 0;
    sis_pub_x = 0;
    sis_pub_y = 2;
    sis_screen_track(r, 0);
    {
        uint32_t first = r->trail[0].all;

        sis_pub_x = 0;
        sis_pub_y = 8;
        sis_screen_track(r, 0);
        check(r->trail[1].all == first, "L9 the front moved back one");
        check(r->trail[0].all != first, "L9 and the new one took the front");
        check(r->trail[2].all == 0, "L9 while the oldest was still empty");

        /* L10: A REPEAT IS DROPPED, against trail[0]. Asking for the
         * same position again must leave all three entries alone. */
        {
            uint32_t front = r->trail[0].all;

            sis_screen_track(r, 0);
            check(r->trail[0].all == front && r->trail[1].all == first,
                  "L10 a repeat of the front changes nothing");

            /* L11: AND AGAINST trail[1], which is the half a port that
             * compared only the front would miss. Going back to the
             * earlier position must also change nothing. */
            sis_pub_x = 0;
            sis_pub_y = 2;
            sis_screen_track(r, 0);
            check(r->trail[0].all == front && r->trail[1].all == first,
                  "L11 a repeat of the second changes nothing");
        }
    }
}

/* $1B12A, the per-kind box. NINETEEN KINDS over nine branches of the
 * chain and six cases of the drive switch, and the board can reach only
 * some of them: the acid pools are all zeros in
 * attract, the type $0F records go live on level 5 and the enemy records
 * need level 3, so the host is the only place most of these arms are
 * exercised at all. That is what this group is for.
 *
 * THE TABLES AND RECORDS ARE STAGED IN THE IMAGE, not in the typed
 * cells, for the reason the IMAGE_LEN note above gives: the arms follow
 * Atari's pointer tables, and a pointer table holds board addresses.
 * Each vector stages one table entry and one record at the REAL
 * addresses, so what is tested is the same fetch the ROM makes.
 *
 * EVERY VECTOR NAMES ITS ARM'S OWN CONSTANTS. A position of (0,0,0)
 * would let a wrong offset pass as zero, so the positions below are
 * distinct and nonzero in all three axes and the expectations are
 * written as position-plus-constant rather than as literals.
 *
 * SEVEN BREAKS, EACH WATCHED TO FAIL, and what each one killed:
 *   - giving the acid pool the muncher's $10 height: M7 alone
 *   - kind $06 reading +$5 and +$7 like every other arm: M18's two
 *     y assertions, and nothing else
 *   - the table read ignoring the index: twelve, across every arm that
 *     goes through a pointer table
 *   - the drive fallback backing the corner off 4, as the muncher's
 *     does: M19's two x assertions
 *   - the type $07 mode test inverted: M10 and M11, one each
 *   - the enemy record's tile byte read unsigned: M8 alone
 *   - kind $03 given kind $05's height: M14 alone, which is what the
 *     four identically staged drive vectors exist to do
 *
 * WHAT IS STILL UNCOVERED, named rather than left as an absence: $07
 * and $09 share $08's arm and $0D shares $0B's, so a port that dropped
 * one of those three labels passes everything here. The fall-through
 * arm is uncovered for the reason display_mob.c gives at the `default:`
 * label, and cannot be covered from C. */
static void group_m_mob_box(void)
{
    struct sis_mob e;

    /* M1: A FREE ENTRY GOES TO THE FAR CORNER. No table, no record, and
     * the one arm whose box is a constant: $7FFF in all three lows with
     * no extent, which is what makes $1A80A sort it last. */
    reset(1, 1);
    e.kind = 0x00;
    e.index = 0;
    sis_mob_box(&e);
    check(e.lo[0] == 0x7FFF && e.lo[1] == 0x7FFF && e.lo[2] == 0x7FFF,
          "M1 a free entry sits at the far corner");
    check(e.hi[0] == 0x7FFF && e.hi[1] == 0x7FFF && e.hi[2] == 0x7FFF,
          "M1 with no extent at all");

    /* M2: KIND $2C IS A POINT AT THE ORIGIN, and the contrast with M1 is
     * the point of having both: these two arms are the only constant
     * ones and they sit at OPPOSITE ends of the sort. */
    reset(1, 1);
    e.kind = 0x2C;
    e.index = 0;
    sis_mob_box(&e);
    check(e.lo[0] == 0 && e.lo[1] == 0 && e.lo[2] == 0,
          "M2 kind $2C sits at the origin");
    check(e.hi[0] == 0 && e.hi[1] == 0 && e.hi[2] == 0,
          "M2 with no extent either");

    /* M3: THE PLAYER SLOT, through sis_extab_t1. Index 1, so a port
     * that ignored the index and always read entry 0 fails here. */
    reset(1, 1);
    put_ptr(SIS_EXTAB_T1_ADDR, 1, 0x400200);
    put_pos(0x400200, 50, 60, 70);
    e.kind = 0x01;
    e.index = 1;
    sis_mob_box(&e);
    check(e.lo[0] == 47 && e.lo[1] == 57 && e.lo[2] == 71,
          "M3 the kind 1 low corner is the position less 3, z plus 1");
    check(e.hi[0] == 53 && e.hi[1] == 63 && e.hi[2] == 77,
          "M3 and a six-cube on top of it");

    /* M4: THE MARBLE, through a DIFFERENT TABLE with the same arm. The
     * two tables are eight bytes apart, so a port that used t1 for both
     * would read t1 entry 2 here and find the zero this vector never
     * staged. */
    reset(1, 1);
    put_ptr(SIS_EXTAB_T2_ADDR, 0, 0x400300);
    put_pos(0x400300, -20, -30, -40);
    e.kind = 0x02;
    e.index = 0;
    sis_mob_box(&e);
    check(e.lo[0] == -23 && e.lo[1] == -33 && e.lo[2] == -39,
          "M4 the marble takes the same arm from its own table");

    /* M5: THE MUNCHER, which is the first arm with a SPRITE. Two hops
     * to the frame: the record holds where the cursor is, the cursor
     * holds the frame. The offsets and extents are all distinct and
     * none is 8, so the -1 fallback cannot pass for a frame read. */
    reset(1, 1);
    STAGE_POS(sis_actorrec, 2, 100, 200, 300);
    sis_actorrec[2].anim = 0x400500;         /* the record's cursor */
    put_ptr(0x400500, 0, 0x400600);          /* the cursor's frame */
    put_frame(0x400600, 1, 2, 3, 4);
    e.kind = 0x04;
    e.index = 2;
    sis_mob_box(&e);
    check(e.lo[0] == 101 && e.lo[1] == 202,
          "M5 the frame offsets moved x and y");
    check(e.lo[2] == 300, "M5 while z took the position unchanged");
    check(e.hi[0] == 104 && e.hi[1] == 206,
          "M5 and the frame extents sized it");
    check(e.hi[2] == 300 + 0x10, "M5 with the kind's own height");

    /* M6: THE SAME ARM WITH NO FRAME. $1B214's -1 test, which is on the
     * long the cursor holds rather than on the cursor: the fallback is
     * four off the low corner and eight across, and the HEIGHT IS STILL
     * THE KIND'S, which a fallback that overrode all six would lose. */
    reset(1, 1);
    STAGE_POS(sis_actorrec, 0, 100, 200, 300);
    sis_actorrec[0].anim = 0x400500;
    put_ptr(0x400500, 0, 0xFFFFFFFFu);
    e.kind = 0x04;
    e.index = 0;
    sis_mob_box(&e);
    check(e.lo[0] == 96 && e.lo[1] == 196,
          "M6 no frame backs the corner off 4");
    check(e.hi[0] == 104 && e.hi[1] == 204, "M6 and makes it 8 across");
    check(e.lo[2] == 300 && e.hi[2] == 300 + 0x10,
          "M6 while the height stays the kind's");

    /* M7: THE ACID POOL, the muncher's twin: same frame shape, cursor
     * at +$3A instead of +$58, and a height of NOTHING eight below the
     * ground. A port that shared one cursor offset between the two
     * passes M5 and fails here. */
    reset(1, 1);
    STAGE_POS(sis_acidrec, 3, 11, 22, 33);
    sis_acidrec[3].anim = 0x400800;
    put_ptr(0x400800, 0, 0x400900);
    put_frame(0x400900, 5, 6, 7, 9);
    e.kind = 0x0E;
    e.index = 3;
    sis_mob_box(&e);
    check(e.lo[0] == 16 && e.lo[1] == 28, "M7 the acid pool reads its frame");
    check(e.lo[2] == 33 - 8 && e.hi[2] == 33 - 8,
          "M7 eight below the ground with no height");

    /* M8: THE ENEMY RECORD, the only kind whose position is a TILE PAIR.
     * Two signed bytes times eight plus two, a plain word for the
     * height, and NO pointer table: the array is reached directly. The
     * tile bytes are negative so the scaling cannot be confused with an
     * unsigned read. */
    reset(1, 1);
    image[SIS_ENEMYREC_ADDR + 5 * 0x10 + 4] = (uint8_t)(int8_t)-3;
    image[SIS_ENEMYREC_ADDR + 5 * 0x10 + 5] = 7;
    image[SIS_ENEMYREC_ADDR + 5 * 0x10 + 6] = 0x01;
    image[SIS_ENEMYREC_ADDR + 5 * 0x10 + 7] = 0x2C;
    e.kind = 0x29;
    e.index = 5;
    sis_mob_box(&e);
    check(e.lo[0] == -3 * 8 + 2, "M8 a negative tile x scales by eight");
    check(e.lo[1] == 7 * 8 + 2, "M8 and so does tile y");
    check(e.lo[2] == 0x012C, "M8 while the height is a plain word");
    check(e.hi[0] == -3 * 8 + 2 + 4 && e.hi[1] == 7 * 8 + 2 + 4 &&
              e.hi[2] == 0x012C + 0x14,
          "M8 with the kind's own extents");

    /* M9: THE HUD RECORD. Three plain words at the base, no fixed point
     * and no table, and the one arm that subtracts eight from a z it
     * read rather than from a ground. */
    reset(1, 1);
    image[SIS_HUDREC_ADDR + 1 * 0x0C + 0] = 0x00;
    image[SIS_HUDREC_ADDR + 1 * 0x0C + 1] = 0x41;
    image[SIS_HUDREC_ADDR + 1 * 0x0C + 2] = 0x00;
    image[SIS_HUDREC_ADDR + 1 * 0x0C + 3] = 0x52;
    image[SIS_HUDREC_ADDR + 1 * 0x0C + 4] = 0x00;
    image[SIS_HUDREC_ADDR + 1 * 0x0C + 5] = 0x63;
    e.kind = 0x2A;
    e.index = 1;
    sis_mob_box(&e);
    check(e.lo[0] == 0x41 && e.lo[1] == 0x52, "M9 the HUD words are whole");
    check(e.lo[2] == 0x63 - 8, "M9 and z comes back eight");
    check(e.hi[0] == 0x41 && e.hi[2] == 0x63 - 8, "M9 with no extent");

    /* M10 and M11: THE TYPE $07 GROUP, whose height comes from the
     * RECORD rather than the kind. Both vectors use the same staging
     * and differ only in the mode byte at +$1A, which is the whole
     * point: $1B33E tests it against 2. */
    reset(1, 1);
    STAGE_POS(sis_minirec, 8, 70, 80, 90);
    sis_minirec[8].anim = 0x400B00;
    put_ptr(0x400B00, 0, 0x400C00);
    /* OFF_Y IS 5 AND NOT 2 so that the y low and the z low come out
     * DIFFERENT: with a position of (70,80,90) an offset of 2 makes
     * both 82, and an arm that wrote the height into y would pass. */
    put_frame(0x400C00, 1, 5, 3, 4);
    sis_minirec[8].mode = 2;
    e.kind = 0x08;
    e.index = 8;
    sis_mob_box(&e);
    check(e.lo[0] == 71 && e.lo[1] == 85, "M10 the frame moved x and y");
    check(e.lo[2] == 90 - 8 && e.hi[2] == 90 - 8,
          "M10 mode 2 sits eight below with no height");

    reset(1, 1);
    STAGE_POS(sis_minirec, 8, 70, 80, 90);
    sis_minirec[8].anim = 0x400B00;
    put_ptr(0x400B00, 0, 0x400C00);
    put_frame(0x400C00, 1, 5, 3, 4);
    sis_minirec[8].mode = 1;
    e.kind = 0x08;
    e.index = 8;
    sis_mob_box(&e);
    check(e.lo[2] == 90 && e.hi[2] == 96,
          "M11 any other mode sits at the ground six tall");

    /* M12 and M13: KIND $0F, which reads NO FRAME at all. Mode 2
     * collapses the box to a point; anything else backs it off four and
     * makes it eight across and four tall. */
    reset(1, 1);
    STAGE_POS(sis_birdrec, 9, 15, 25, 35);
    sis_birdrec[9].mode = 2;
    e.kind = 0x0F;
    e.index = 9;
    sis_mob_box(&e);
    check(e.lo[0] == 15 && e.lo[1] == 25 && e.lo[2] == 35,
          "M12 mode 2 is a point at the position");
    check(e.hi[0] == 15 && e.hi[2] == 35, "M12 with no extent");

    reset(1, 1);
    STAGE_POS(sis_birdrec, 9, 15, 25, 35);
    sis_birdrec[9].mode = 0;
    e.kind = 0x0F;
    e.index = 9;
    sis_mob_box(&e);
    check(e.lo[0] == 11 && e.lo[1] == 21,
          "M13 any other mode backs off four");
    check(e.hi[0] == 19 && e.hi[1] == 29 && e.hi[2] == 39,
          "M13 and is eight across, four tall");

    /* M14 to M17: THE DRIVE RECORDS, four of the seven kinds that share
     * one array and one cursor offset. What differs between them is the
     * z pair alone, so these vectors stage identically and change only
     * the kind - which is what makes a swapped pair of z constants fail
     * exactly one of them. */
    {
        static const struct {
            uint8_t kind;
            int16_t lo_z;
            int16_t hi_z;
            const char *what;
        } drive[4] = {
            { 0x03, 300 - 0x10, 300, "M14 kind $03 hangs $10 below" },
            { 0x05, 300, 300 + 0x18, "M15 kind $05 is $18 tall" },
            { 0x0A, 300 - 8, 300 - 8, "M16 kind $0A is flat, eight below" },
            { 0x0C, 300, 300 + 0x10,
              "M17 kind $0C is $10 tall at the ground" },
        };
        unsigned k;

        for (k = 0; k < 4; k++) {
            reset(1, 1);
            STAGE_POS(sis_driverec, 24, 100, 200, 300);
            sis_driverec[24].anim = 0x400F00;
            put_ptr(0x400F00, 0, 0x401000);
            put_frame(0x401000, 1, 2, 3, 4);
            e.kind = drive[k].kind;
            e.index = 24;
            sis_mob_box(&e);
            check(e.lo[0] == 101 && e.lo[1] == 202 && e.hi[0] == 104 &&
                      e.hi[1] == 206,
                  "M14-17 the drive arms all read the same frame");
            check(e.lo[2] == drive[k].lo_z && e.hi[2] == drive[k].hi_z,
                  drive[k].what);
        }
    }

    /* M18: KIND $06, THE ODD ONE. It reads the frame's +$4 into the Y
     * low and its +$6 into the Y extent, where every other arm reads
     * +$4 into X, and its X pair is a literal 0 and $20. The frame's
     * bytes are all distinct so a port that read +$5 and +$7 here -
     * which is what every other arm does - fails. */
    reset(1, 1);
    STAGE_POS(sis_driverec, 0, 100, 200, 300);
    sis_driverec[0].anim = 0x400F00;
    put_ptr(0x400F00, 0, 0x401000);
    put_frame(0x401000, 1, 2, 3, 4);
    e.kind = 0x06;
    e.index = 0;
    sis_mob_box(&e);
    check(e.lo[0] == 100, "M18 kind $06 leaves x at the position");
    check(e.hi[0] == 100 + 0x20, "M18 with a literal $20 across");
    check(e.lo[1] == 201, "M18 and takes the frame's +$4 into y");
    check(e.hi[1] == 201 + 3, "M18 with the frame's +$6 as its height");
    check(e.lo[2] == 300 && e.hi[2] == 300 + 0x28, "M18 and is $28 tall");

    /* M19: KIND $0B WITH NO FRAME, the OTHER -1 fallback, and it is not
     * the muncher's: the corner is NOT backed off four, and it leaves
     * the height flat where the frame path makes the same kind $18
     * tall off the same base. Sharing one fallback between the two
     * shapes fails this or M6. */
    reset(1, 1);
    STAGE_POS(sis_driverec, 1, 100, 200, 300);
    sis_driverec[1].anim = 0x400F00;
    put_ptr(0x400F00, 0, 0xFFFFFFFFu);
    e.kind = 0x0B;
    e.index = 1;
    sis_mob_box(&e);
    check(e.lo[0] == 100 && e.lo[1] == 200,
          "M19 the drive fallback does not move the corner");
    check(e.hi[0] == 108 && e.hi[1] == 208, "M19 and is eight across");
    check(e.lo[2] == 300 - 8 && e.hi[2] == 300 - 8,
          "M19 with the height overridden flat");
}

/* $2591A, the per-slot respawn. BRANCHLESS, so there is nothing to steer
 * and the group's whole job is the twelve fields, the two sentinels and
 * the ORDER of the seven calls.
 *
 * WHAT RUNS FOR REAL HERE: sis_rose_seed and sis_screen_track, both in
 * this binary. sis_query_point and sis_ground are the stubs above, and
 * the two ROM calls are the stubs beside them. That mix is what makes N3
 * possible: the real tracker shifts the trail AFTER this routine clears
 * it, which no single-routine reading would predict. */
static void group_n_respawn_slot(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    reset(1, 1);
    n_17cb8 = 0;
    cb8_answer = 0;
    cb8_reject_x = 0;
    n_13966 = 0;
    n_1bab2 = 0;
    n_1cc62 = 0;

    /* The tracker's inputs, staged as group L stages them, so the
     * projection below is arithmetic and not an observation. */
    sis_pub_x = 100;
    sis_pub_y = 300;
    sis_camtotal = 7;

    /* THE CACHE STARTS VALID so that $FFFF afterwards means something.
     * reset() leaves both at zero, which $FFFF would differ from anyway;
     * staging them says so rather than relying on it. */
    sis_tile_x = 0x1234;
    sis_tile_y = 0x5678;

    /* Everything the routine overwrites, set to something it is not. */
    r->status = 1;
    r->vel_x.all = 0x11111111u;
    r->vel_y.all = 0x22222222u;
    r->unk_08.all = 0x33333333u;
    r->pos_x.all = 0xDEADBEEFu;
    r->pos_y.all = 0xFEEDFACEu;
    r->ground.all = 0;
    r->region = 0;
    r->drag = 0x77;
    r->support_state = 0x88;
    r->cls = 0x99;
    r->trail[0].all = 0xAAAAAAAAu;
    r->trail[1].all = 0xBBBBBBBBu;
    r->trail[2].all = 0xCCCCCCCCu;
    r->rose_phase = 7;
    /* POISONED BECAUSE THE REAL ANSWER IS ZERO. The forward pass finds an
     * attr-0 point here, and a zeroed record already holds zero, so
     * without this the copy below could be deleted and N1 would pass. */
    r->region = 0x77;

    sis_rsetup(r);

    /* N1: THE POSITION, from the two cells the search answered with.
     * $25928 reads the long and $25930 shifts it left sixteen, so 116
     * becomes $00740000 and not $00000074: the cell is the whole part and
     * the fraction below it is zero.
     *
     * 116 AND 92 ARE THE REAL LIST'S. Level 1's nearest group-0 point to
     * tile (0,0) is (14,11), which is 14*8+4 and 11*8+4. The stub this
     * replaced answered 300 and 164, numbers no list holds. */
    check(r->pos_x.all == 0x00740000u, "N1 pos_x is respawn_x in the high half");
    check(r->pos_y.all == 0x005C0000u, "N1 and pos_y is respawn_y");
    check(r->region == 0, "N1 the attribute came across");
    check(r->ground.all == GROUND_ANSWER, "N1 ground takes 1cc62's answer");

    /* N2: THE CLEARS. Five longs and three bytes, and the three bytes are
     * separate instructions at $2597C, $25980 and $25984 rather than one
     * wider store, which is why each is named. */
    check(r->vel_x.all == 0 && r->vel_y.all == 0,
          "N2 both velocities are cleared");
    check(r->unk_08.all == 0, "N2 and the long beside them");
    check(r->drag == 0 && r->support_state == 0 && r->cls == 0,
          "N2 drag, support and class are cleared");

    /* N3: THE TRAIL ENDS UP SHIFTED, NOT CLEARED, and this is the one
     * assertion here that no reading of $2591A alone produces. The
     * routine clears trail[1] and trail[2] at $2598A and $2598E, leaving
     * trail[0]; then sis_screen_track runs and copies trail[2] from
     * trail[1] and trail[1] from trail[0] before storing the new point.
     * So the zero written at +$22 lands at +$26, and +$22 comes away
     * holding the position the record arrived with.
     *
     * NAME THE EDIT THAT MAKES IT FAIL: move the two clears after the
     * sis_screen_track call and trail[1] reads 0 instead of $AAAAAAAA. */
    check(r->trail[1].all == 0xAAAAAAAAu,
          "N3 trail[1] holds the old trail[0], shifted down after the clear");
    check(r->trail[2].all == 0, "N3 and trail[2] holds the cleared trail[1]");

    /* N4: THE NEW POINT, by group L's arithmetic with this routine's own
     * ground. GROUND_ANSWER's high word is 16, the class is zero because
     * $25984 cleared it before the tracker ran, so the column is
     * 300 - 100 + $88 and the row is 7 + 16 + $54 - (100 + 300) / 2. */
    check(r->trail[0].w.col == 336, "N4 the tracked column");
    check(r->trail[0].w.row == -93, "N4 and the tracked row");

    /* N5: THE ROSE WAS RESEEDED, phase and first entry. sis_rose_seed is
     * real here, and group G is what checks it properly; this only has to
     * say that $25994's call happened. */
    check(r->rose_phase == 0, "N5 the rose phase was reset");
    check(r->rose[0][0] == 4096 && r->rose[2][0] == 0,
          "N5 and the rose was seeded");

    /* N6: THE TILE CACHE IS STILL INVALID. $25946 and $2594C poke $FFFF
     * into both, and nothing afterwards refills them: group L's L2 is
     * where the zero flag is shown to leave them alone, and the real
     * refill would come from sis_quantize inside the query, which is
     * stubbed. So this checks the poke, not the refill. */
    check(sis_tile_x == 0xFFFF && sis_tile_y == 0xFFFF,
          "N6 both tile cells were invalidated");

    /* N7: THE CALL COUNTS AND THE ORDER. Two queries because
     * sis_screen_track makes one of its own on top of $25954's; one
     * ground; one search; one requester. */
    check(n_17cb8 == 5 && n_13966 == 1,
          "N7 the search probed all five group-0 points, the requester ran once");
    check(n_1bab2 == 2, "N7 the point was published twice, once by the tracker");
    check(n_1cc62 == 1, "N7 and the ground was queried once");

    /* THE SEARCH RAN FIRST: it saw the position the record came in with,
     * so $25922 precedes $25932. Reversing those two makes this read
     * $00740000, the position the search is about to produce. */
    check(cb8_saw_pos_x == 0xDEADBEEFu,
          "N7 the search saw the old position, so it ran before the store");

    /* AND THE REQUESTER RAN LAST, seeing all four of these set. */
    check(r13966_saw_pos_x == 0x00740000u
              && r13966_saw_ground == GROUND_ANSWER
              && r13966_saw_cls == 0 && r13966_saw_attr == 0,
          "N7 the requester saw the finished record");
}

/* $25BAE, the spawn planter. THREE ARMS AND A DEFAULT, and the board
 * oracle can only reach the ones a running game asks for, so the arm
 * selection is the host's job here. */
static void group_o_spawn_planter(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* O1: THE CLEARS ARE ABOVE THE DISPATCH. $25BBA and $25BBE run
     * before the first `cmpi.b`, so a sub-op that matches no arm still
     * loses both velocities and changes nothing else. NAME THE EDIT:
     * move either clear inside the three arms and this fails alone. */
    reset(1, 1);
    n_158ac = 0;
    r->vel_x.all = 0x11112222u;
    r->vel_y.all = 0x33334444u;
    r->mode = 0x5A;
    r->script_5A = 0x99999999u;
    sis_rspawn(r, 0x7F);
    check(r->vel_x.all == 0 && r->vel_y.all == 0,
          "O1 an unmatched sub-op still clears both velocities");
    check(r->mode == 0x5A && r->script_5A == 0x99999999u,
          "O1 and takes no arm");
    check(n_158ac == 0, "O1 and asks for no sound");

    /* O2: MODE 6 IS PROMOTED TO STATUS 3, and that test is also above
     * the dispatch, so it applies to the default arm too. $25BC0
     * compares +$1A against 6 and $25BC8 stores 3 into +$18. */
    reset(1, 1);
    r->mode = 6;
    r->status = 1;
    sis_rspawn(r, 0x7F);
    check(r->status == 3, "O2 mode 6 becomes status 3 with no arm taken");

    /* O3: AND ONLY MODE 6. Any other mode leaves status alone, which is
     * what makes O2 a test of the compare rather than of the store. */
    reset(1, 1);
    r->mode = 5;
    r->status = 1;
    sis_rspawn(r, 0x7F);
    check(r->status == 1, "O3 mode 5 leaves status alone");

    /* O4: SUB-OP 2. Six writes and a sound: $25BE2 asks for $38 before
     * any of them. drag is set here and in no other arm. */
    reset(1, 1);
    n_158ac = 0;
    s158ac_saw = 0;
    r->drag = 0x77;
    sis_rspawn(r, 2);
    check(r->anim_tick == 0 && r->anim_rate == 2, "O4 sub-op 2 parks the pair");
    check(r->script_5A == 0x20FDEu, "O4 and points the script at $20FDE");
    check(r->drag == 2 && r->mode == 2, "O4 and sets drag and mode to 2");
    check(n_158ac == 1 && s158ac_saw == 0x38, "O4 and asks for sound $38");

    /* O5: SUB-OP 9 IS NOT SUB-OP 2, field by field. It parks the same
     * pair with a DIFFERENT second value, points at a different script,
     * sets a different mode, asks for NO sound, and does not touch drag.
     * NAME THE EDIT: fold the two arms together and every line here
     * moves. */
    reset(1, 1);
    n_158ac = 0;
    r->drag = 0x77;
    sis_rspawn(r, 9);
    check(r->anim_tick == 0 && r->anim_rate == 4, "O5 sub-op 9 parks 4, not 2");
    check(r->script_5A == 0x21062u, "O5 and points the script at $21062");
    check(r->mode == 9, "O5 and sets mode 9");
    check(r->drag == 0x77, "O5 and leaves drag alone");
    check(n_158ac == 0, "O5 and asks for no sound");

    /* O6: SUB-OP 4 RUNS THE WHOLE SETUP UNDER IT. sis_rsetup is not
     * stubbed, so the two ROM calls it makes are the evidence it ran;
     * group N above is what says those calls mean what they mean. */
    reset(1, 1);
    n_17cb8 = 0;
    n_13966 = 0;
    n_158ac = 0;
    r->countdown = 0;
    r->losses = 0x1234;
    sis_rspawn(r, 4);
    check(n_17cb8 == 5 && n_13966 == 1, "O6 sub-op 4 ran the slot setup");
    check(r->script_5A == 0, "O6 and clears the script rather than setting it");
    check(r->mode == 4, "O6 and sets mode 4");
    check(r->losses == 0x1235, "O6 and counts the lost marble");

    /* O7: THE SOUND IS CHOSEN BY countdown. $25C3A compares +$57 with
     * $65: equal asks $3C, anything else $3D. Both values are exercised
     * because one alone agrees with a port that ignores the compare. */
    reset(1, 1);
    n_158ac = 0;
    r->countdown = 0x65;
    sis_rspawn(r, 4);
    check(n_158ac == 1 && s158ac_saw == 0x3C, "O7 countdown $65 asks for $3C");

    reset(1, 1);
    n_158ac = 0;
    r->countdown = 0x64;
    sis_rspawn(r, 4);
    check(n_158ac == 1 && s158ac_saw == 0x3D, "O7 and $64 asks for $3D");

    /* O8: THE SUB-OP IS A BYTE, which is the one thing the wide
     * parameter makes easy to get wrong. $25BB4 reads `(0xf,SP)`, the
     * low byte of the long, so $102 is sub-op 2 and $204 is sub-op 4.
     * NAME THE EDIT: compare the int32_t instead of narrowing it, and
     * both of these fall through to the default arm. */
    reset(1, 1);
    n_158ac = 0;
    sis_rspawn(r, 0x102);
    check(r->mode == 2 && r->script_5A == 0x20FDEu,
          "O8 $102 takes the sub-op 2 arm");

    reset(1, 1);
    n_17cb8 = 0;
    sis_rspawn(r, -256 + 4);
    check(r->mode == 4 && n_17cb8 == 5,
          "O8 and a negative long with low byte 4 takes the setup arm");
}

/* GROUP P: $262B2, the spawn-point search.
 *
 * THE REAL TABLE, NOT A FIXTURE. sis_respawntab and its six lists are
 * Atari's, generated into atari-assets/ and linked here, so these cases
 * walk the same bytes the board does and a wrong stride or a wrong
 * terminator shows up as a wrong point rather than as agreement with a
 * fixture this file wrote. The values below were read off the ROM:
 * level 0 holds 59 points and ends (75,71,4) (76,72,4) (76,69,4), and
 * level 4 holds 104 and ends with attr 0.
 *
 * $2637A IS STUBBED TO FAIL HERE, leaving the $FF sentinel, because the
 * fallback walk is what this group is about. Group N covers the other
 * direction, where it succeeds and the walk never runs. */
static void group_p_spawn_search(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* P1: THE EARLY RETURN. The forward pass answers here, so the
     * sentinel is gone and the backward walk never runs. Level 0's
     * nearest group-0 point to tile (0,0) is (10,22), and 23 probes is
     * that group's whole population: the walk would add 60 more and
     * overwrite the answer with (484,460), which is what deleting the
     * `return` produces. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    n_17cb8 = 0;
    cb8_answer = 0;
    cb8_reject_x = 0;
    sis_rfind(r);
    check(sis_respawn_x == 84u && sis_respawn_y == 180u,
          "P1 the forward pass answered with its nearest point");
    check(sis_respawn_attr == 0, "P1 and published that point's attr");
    check(n_17cb8 == 23,
          "P1 and only the forward pass probed, so the walk was skipped");

    /* P2: THE CLEARS HAPPEN BEFORE THE CALL. $262C2 and $262C8 zero the
     * two position cells and $262CE puts $FF in the attr, all before
     * $2637A is entered, so a search that writes nothing leaves exactly
     * those three values behind. */
    memset(r, 0, sizeof(*r));
    sis_respawn_x = 0x1234u;
    sis_respawn_y = 0x5678u;
    sis_respawn_attr = 0x11u;
    sis_level = 0;
    n_17cb8 = 0;
    cb8_answer = 1;              /* the scan rejects every point */
    cb8_reject_x = 0;
    r->respawn_group = 100;      /* a group no list holds, in either pass */
    sis_rfind(r);
    check(sis_respawn_x == 0 && sis_respawn_y == 0,
          "P2 both position cells were cleared first");
    check(sis_respawn_attr == 0xFFu,
          "P2 and the attr is left at the sentinel when nothing matches");

    /* P3: THE WALK STARTS ON THE TERMINATOR. $262FC runs forward to the
     * $FF entry and the loop body runs there first, so the very first
     * probe is $FF * 8 + 4 on both axes. Starting the walk one entry
     * back instead makes this 612, which is the last real point. */
    check(cb8_first_x == 2044 && cb8_first_y == 2044,
          "P3 the first probe is the terminator's own 2044");
    check(cb8_last_radius == 0x180,
          "P3 and the radius is the ROM's $180");

    /* P4: EVERY POINT WAS PROBED, the terminator included. Level 0 holds
     * 59, so a walk that rejects all of them makes 60 calls and stops at
     * the entry before the base. One too few means the terminator was
     * skipped; one too many means it ran past the base. */
    check(n_17cb8 == 60, "P4 all 59 points plus the terminator were probed");

    /* P5: THE GROUP IS DECREMENTED, and this is the case that shows it.
     * respawn_group 5 searches for attr 4, so walking BACKWARDS the
     * first match is (76,69,4), the list's last entry: x = 76*8+4 and
     * y = 69*8+4. Dropping the `--group` searches attr 5 instead and
     * lands on a different point; walking forwards finds the FIRST attr
     * 4 rather than this one. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    n_17cb8 = 0;
    cb8_answer = 0;
    cb8_reject_x = 0;
    r->respawn_group = 5;
    sis_rfind(r);
    check(sis_respawn_x == 612u && sis_respawn_y == 556u,
          "P5 group 5 found the last attr-4 point, so it walked backwards");
    check(sis_respawn_attr == 4u, "P5 and published that point's attr");
    /* FOUR PROBES, NOT TWO: the forward pass asks about both of level
     * 0's group-5 points before failing on range, and only then does the
     * walk probe the terminator and the match. */
    check(n_17cb8 == 4,
          "P5 both passes probed, the walk stopping at its first match");

    /* P6: GROUP ZERO IS NOT DECREMENTED. $2630E branches past the subq
     * when the byte is zero, so group 0 searches attr 0 rather than -1.
     * Level 4's list ends (130,118,0), which is the match. An
     * unconditional decrement finds nothing and leaves the sentinel. */
    memset(r, 0, sizeof(*r));
    sis_level = 4;
    n_17cb8 = 0;
    cb8_answer = 0;
    cb8_reject_x = 0;
    r->respawn_group = 0;
    sis_rfind(r);
    check(sis_respawn_x == 1044u && sis_respawn_y == 948u,
          "P6 group 0 searched attr 0 without decrementing");
    check(sis_respawn_attr == 0u, "P6 and published it");

    /* P7: THE SCAN'S ANSWER GATES THE MATCH. The same case with the scan
     * rejecting the point walks past it: $2634A branches on a NONZERO
     * return, so a port that took zero as "occupied" would match here. */
    memset(r, 0, sizeof(*r));
    sis_level = 4;
    n_17cb8 = 0;
    cb8_answer = 1;
    cb8_reject_x = 0;
    r->respawn_group = 0;
    sis_rfind(r);
    check(sis_respawn_attr == 0xFFu,
          "P7 a nonzero scan answer rejects the point");
    check(n_17cb8 == 138,
          "P7 and both passes walked their whole lists, 33 then 105");

    /* P8: THE GROUP BYTE IS SIGNED. $26306 is a `move.b` into a word
     * that $2630A sign-extends, so $FF is -1 and -1 is not zero: the
     * decrement runs and the search is for -2, which no list holds.
     * Reading it unsigned asks for 254 instead - also no match, so the
     * attr alone cannot tell these apart. The PROBE COUNT can: both
     * walk the whole list, and what this pins is that a signed read
     * does not somehow terminate early. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    n_17cb8 = 0;
    cb8_answer = 0;
    cb8_reject_x = 0;
    r->respawn_group = -1;
    sis_rfind(r);
    check(sis_respawn_attr == 0xFFu, "P8 group -1 matches nothing");
    check(n_17cb8 == 60, "P8 and it walked every point looking");
}

/* GROUP Q: $2637A, the forward pass, driven directly.
 *
 * GROUP P REACHES IT THROUGH $262B2 AND CANNOT SEE MOST OF IT. There the
 * forward pass either answers or does not, and every case that gets as
 * far as the backward walk is one where it answered nothing, so the
 * reasons it declines are invisible. These drive it on its own.
 *
 * LEVEL 0'S GROUP 5 IS THE SUBJECT throughout, because it holds exactly
 * two points, (61,64) and (62,65), and two is the smallest population any
 * group on any level has. One point could not show that the NEAREST wins;
 * three would let a case pass on the wrong one by coincidence. */
static void group_q_forward_pass(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* Q1: $300 IS A RANGE LIMIT. From tile (109,64) the far point is at
     * exactly $300 and the near one at $2F6, so the bound admits one of
     * the two; one tile further out puts both past it and the pass
     * declines with the cells untouched. The probe count is 2 either way,
     * which is what says the difference is the bound and not the walk
     * stopping early.
     *
     * IT ALSO PINS THE BOUND AS EXCLUSIVE. $2645C's `bcc` skips on
     * equal, so the point sitting at exactly $300 is refused; a `bhi`
     * there would take it and answer (492,516) instead. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    sis_respawn_attr = 0xFFu;
    sis_respawn_x = 0;
    sis_respawn_y = 0;
    n_17cb8 = 0;
    cb8_answer = 0;
    cb8_reject_x = 0;
    r->respawn_group = 5;
    r->last_tile_x = 109;
    r->last_tile_y = 64;
    sis_rnear(r);
    check(sis_respawn_x == 500u && sis_respawn_y == 524u,
          "Q1 the point inside $300 was taken and the one at $300 was not");
    check(sis_respawn_attr == 5u, "Q1 and its attr is the group, undecremented");
    check(n_17cb8 == 2, "Q1 both points were probed");

    memset(r, 0, sizeof(*r));
    sis_level = 0;
    sis_respawn_attr = 0xFFu;
    sis_respawn_x = 0;
    sis_respawn_y = 0;
    n_17cb8 = 0;
    r->respawn_group = 5;
    r->last_tile_x = 110;
    r->last_tile_y = 64;
    sis_rnear(r);
    check(sis_respawn_attr == 0xFFu,
          "Q1 one tile further out puts both past the bound");
    check(sis_respawn_x == 0 && sis_respawn_y == 0,
          "Q1 and a declining pass writes nothing at all");
    check(n_17cb8 == 2, "Q1 having probed both of them anyway");

    /* Q2: THE NEAREST WINS, NOT THE FIRST. Standing on the second of the
     * two points makes it the answer at a distance of zero while the
     * first, listed earlier, is 22 away. A pass that kept its first
     * acceptable match would answer (492,516). */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    sis_respawn_attr = 0xFFu;
    n_17cb8 = 0;
    r->respawn_group = 5;
    r->last_tile_x = 62;
    r->last_tile_y = 65;
    sis_rnear(r);
    check(sis_respawn_x == 500u && sis_respawn_y == 524u,
          "Q2 the later point won because it was nearer");

    /* Q3: THE SCAN IS ASKED BEFORE THE DISTANCE IS COMPARED. Standing on
     * the FIRST point makes it the answer at zero, after which no second
     * point can improve on it. $2644E still calls the scan about that
     * second point, and $2645C compares only afterwards, so the count is
     * 2 and not 1. Testing `d < best` first would be faster, would read
     * 1 here, and would stop writing sis_prox_idx for points it skips. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    sis_respawn_attr = 0xFFu;
    n_17cb8 = 0;
    r->respawn_group = 5;
    r->last_tile_x = 61;
    r->last_tile_y = 64;
    sis_rnear(r);
    check(sis_respawn_x == 492u && sis_respawn_y == 516u,
          "Q3 the nearer first point held its place");
    check(n_17cb8 == 2,
          "Q3 and the farther one was probed before being dismissed");

    /* Q4: AN OCCUPIED POINT IS SKIPPED WITHOUT LOWERING THE BEST. The
     * same case with the winner occupied: the runner-up is 22 away, which
     * only passes if the zero was never recorded. A port that assigned
     * its best before asking the scan would carry 0 forward and refuse
     * the runner-up, leaving the sentinel. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    sis_respawn_attr = 0xFFu;
    n_17cb8 = 0;
    cb8_reject_x = 492;
    cb8_reject_y = 516;
    r->respawn_group = 5;
    r->last_tile_x = 61;
    r->last_tile_y = 64;
    sis_rnear(r);
    cb8_reject_x = 0;
    check(sis_respawn_x == 500u && sis_respawn_y == 524u,
          "Q4 the occupied winner was skipped and the runner-up taken");
    check(sis_respawn_attr == 5u, "Q4 and the runner-up's attr published");

    /* Q5: THE GROUP IS NOT DECREMENTED. Group 4 from this same spot finds
     * its own nearest point, (65,72), at 524 and 580. $262B2's walk
     * subtracts one before matching and this pass does not, so a port
     * that shared one group value between them would search attr 3 here
     * and answer (532,460) after 10 probes instead of 8. Both halves are
     * checked because either alone could be reached another way. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    sis_respawn_attr = 0xFFu;
    n_17cb8 = 0;
    r->respawn_group = 4;
    r->last_tile_x = 61;
    r->last_tile_y = 64;
    sis_rnear(r);
    check(sis_respawn_x == 524u && sis_respawn_y == 580u,
          "Q5 group 4 searched attr 4 and not attr 3");
    check(sis_respawn_attr == 4u, "Q5 and published attr 4");
    check(n_17cb8 == 8, "Q5 having probed group 4's eight points");

    /* Q6: A TIE GOES TO THE EARLIER POINT. At tile (61,65) the two are
     * equidistant, one a tile away on each axis, so both come out at 16.
     * $2645C skips on `bcc`, carry-clear, which is unsigned
     * greater-or-EQUAL, so the second cannot displace the first. `bhi`
     * there, or a `<=` here, answers (500,524) instead.
     *
     * Q3 PINS THE SAME BRANCH LESS SHARPLY: there the loser was farther
     * away and would be refused by either spelling. This is the case that
     * separates them.
     *
     * THE UNITS ARE PINNED BY Q1 AND NOT HERE. A pass that read these two
     * fields as pixels would multiply every distance by eight and put
     * Q1's near point at $17B0, far outside the bound, so that case fails
     * first; a case of its own would be a second witness to one edit. */
    memset(r, 0, sizeof(*r));
    sis_level = 0;
    sis_respawn_attr = 0xFFu;
    n_17cb8 = 0;
    r->respawn_group = 5;
    r->last_tile_x = 61;
    r->last_tile_y = 65;
    sis_rnear(r);
    check(sis_respawn_x == 492u && sis_respawn_y == 516u,
          "Q6 the earlier of two equidistant points kept the answer");
}

/* ---- $25C74, the impact ---------------------------------------------
 * Both call sites pass a slot, so the board oracle can only ever see
 * the slot arm. Groups R through U stage that arm's branches, and V is
 * the other one, which exists in the ROM and which nothing reaches. */
static struct sis_player_rec notaslot;

static void group_r_impact_slot_gate(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* R1: THE MODE ENDS AT 1 whatever it arrived as, and the status is
     * left alone. $25CB4 stores it unconditionally on this arm. */
    reset(1, 1);
    r->mode = 0;
    r->status = 1;
    sis_impact(r, 0);
    check(r->mode == 1, "R1 the slot arm leaves mode 1");
    check(r->status == 1, "R1 and leaves status alone");

    /* R2: EXCEPT FOR MODE 6. $25CA6 compares +$1A against 6 and $25CAE
     * stores 3 into +$18, before the store that makes the mode 1. */
    reset(1, 1);
    r->mode = 6;
    r->status = 1;
    sis_impact(r, 0);
    check(r->status == 3, "R2 mode 6 becomes status 3");
    check(r->mode == 1, "R2 and the mode still ends at 1");

    /* R3: AND ONLY MODE 6, which is what makes R2 a test of the compare
     * rather than of the store. */
    reset(1, 1);
    r->mode = 5;
    r->status = 1;
    sis_impact(r, 0);
    check(r->status == 1, "R3 mode 5 leaves status alone");

    /* R4: THE MODE THE TESTS BELOW READ IS THE ARRIVAL MODE. $25C86
     * saves +$1A into D3 before this arm overwrites it, and the quiet
     * arm returns for a saved 1. Both calls here leave the field at 1,
     * so a port that re-read it would take the return on both and plant
     * nothing twice. */
    reset(1, 1);
    r->mode = 1;
    r->script_5A = 0x99999999u;
    n_158ac = 0;
    sis_impact(r, 0);
    check(r->script_5A == 0x99999999u, "R4 an arrival mode of 1 plants nothing");
    check(n_158ac == 0, "R4 and asks for no sound");

    reset(1, 1);
    r->mode = 0;
    r->script_5A = 0x99999999u;
    n_158ac = 0;
    sis_impact(r, 0);
    check(r->script_5A == 0x20FAAu, "R4 and an arrival mode of 0 plants $20FAA");
    check(r->anim_tick == 0 && r->anim_rate == 2, "R4 with the rate pair");
    check(n_158ac == 1 && s158ac_saw == 0x39, "R4 and asks for cue $39");
}

static void group_s_impact_clamp(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* S1: THE AMOUNT LANDS ON THE COUNTDOWN. The mode of 1 is so that
     * the quiet arm returns before anything else can write. */
    reset(1, 1);
    r->mode = 1;
    r->countdown = 10;
    sis_impact(r, 7);
    check(r->countdown == 17, "S1 the amount lands on the countdown");

    /* S2: AND IS CAPPED AT 127. $25CCC takes 127 when the sum is
     * larger, instead of letting the byte wrap to 176. The midpoint of
     * 63 this leaves takes the LOUD arm, whose sub-op 2 side does not
     * touch the countdown: a port that forced the 100 unconditionally
     * rather than on the row fails here as well. */
    reset(1, 1);
    r->mode = 1;
    r->countdown = 0x70;
    sis_impact(r, 0x40);
    check(r->countdown == 0x7F, "S2 the sum is capped at 127");

    /* S3: THE CAP IS ONE-SIDED. Nothing checks the other end, so a
     * negative amount drives the countdown down and past zero. A port
     * that clamped both ends reads 0 here. */
    reset(1, 1);
    r->mode = 1;
    r->countdown = 4;
    sis_impact(r, -20);
    check(r->countdown == (uint8_t)-16, "S3 and nothing floors it");

    /* S4: THE COUNTDOWN IS READ SIGNED. $25CC6 is an `ext.w` on the
     * byte, so $FF is -1 and two more is 1. A port reading it unsigned
     * gets 257 and the cap turns that into 127. */
    reset(1, 1);
    r->mode = 1;
    r->countdown = 0xFF;
    sis_impact(r, 2);
    check(r->countdown == 1, "S4 the countdown is a signed byte");
}

static void group_t_impact_midpoint(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* T1: 31 IS QUIET AND 32 IS LOUD. $25CFE compares with `bge`, so
     * the boundary itself is quiet. With the drag at zero the midpoint
     * is half the countdown, and 63 and 64 bracket it. */
    reset(1, 1);
    r->mode = 0;
    sis_impact(r, 63);
    check(r->script_5A == 0x20FAAu, "T1 a midpoint of 31 is quiet");

    reset(1, 1);
    r->mode = 0;
    sis_impact(r, 64);
    check(r->mode == 2, "T1 and 32 reaches the planter");

    /* T2: THE HALVING IS AN ARITHMETIC SHIFT, NOT A DIVIDE, which only
     * shows when the difference is negative and odd. A drag of 64
     * against a countdown of -1 is a difference of -65: shifted, -33,
     * for a midpoint of 31 and the quiet arm; divided, -32, for 32 and
     * the loud one. NAME THE EDIT: write the halving as `/ 2`. */
    reset(1, 1);
    r->mode = 0;
    r->drag = 0x40;
    r->countdown = 0xFF;
    sis_impact(r, 0);
    check(r->script_5A == 0x20FAAu, "T2 the halving floors toward minus infinity");
    check(r->drag == 0x40, "T2 and the quiet arm leaves the drag alone");

    /* T3: BOTH HALVES OF THE PAIR ARE READ SIGNED. A drag of $80 is
     * -128, so a countdown of 127 gives a midpoint of -1 and the quiet
     * arm; read unsigned the pair averages 191 and goes loud. */
    reset(1, 1);
    r->mode = 0;
    r->drag = 0x80;
    r->countdown = 0x7F;
    sis_impact(r, 0);
    check(r->script_5A == 0x20FAAu, "T3 the pair is two signed bytes");
}

static void group_u_impact_loud_arm(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* U1: AN ARRIVAL MODE OF 1 OR 5 ADDS THE CUE PAIR, and no other
     * mode does. $25D10 and $25D16 are the two compares. */
    reset(1, 1);
    r->mode = 1;
    n_15884 = 0;
    sis_impact(r, 64);
    check(n_15884 == 1, "U1 an arrival mode of 1 asks $15884 for its pair");

    reset(1, 1);
    r->mode = 5;
    n_15884 = 0;
    sis_impact(r, 64);
    check(n_15884 == 1, "U1 and so does 5");

    reset(1, 1);
    r->mode = 0;
    n_15884 = 0;
    sis_impact(r, 64);
    check(n_15884 == 0, "U1 and no other mode does");

    /* U2: THE DISPLAY ROW PICKS THE SUB-OP. On screen it is 2, which
     * the planter marks with mode 2 and cue $38, and the countdown is
     * left as the clamp left it. */
    reset(1, 1);
    r->mode = 0;
    r->trail[0].w.row = 0;
    n_158ac = 0;
    sis_impact(r, 64);
    check(r->mode == 2 && s158ac_saw == 0x38, "U2 a row on screen gets sub-op 2");
    check(r->countdown == 64, "U2 and the countdown stands");

    /* U3: AND PAST EITHER EDGE IT IS 4, with the countdown forced to
     * 100 on the way. NAME THE EDIT: drop that store and the second
     * line fails while the first still passes. */
    reset(1, 1);
    r->mode = 0;
    r->trail[0].w.row = 0xF0;
    sis_impact(r, 64);
    check(r->mode == 4, "U3 a row at $F0 gets sub-op 4");
    check(r->countdown == 0x64, "U3 and the countdown is forced to 100");

    reset(1, 1);
    r->mode = 0;
    r->trail[0].w.row = -0x10;
    sis_impact(r, 64);
    check(r->mode == 4, "U3 and so does a row at -$10");

    /* U4: THE EDGES THEMSELVES ARE OUT AND ONE STEP IN IS IN. $25D3A
     * and $25D3E both branch away on equality, so -$10 and $F0 are off
     * the screen and -$F and $EF are on it. */
    reset(1, 1);
    r->mode = 0;
    r->trail[0].w.row = -0x0F;
    sis_impact(r, 64);
    check(r->mode == 2, "U4 a row at -$F is still on screen");

    reset(1, 1);
    r->mode = 0;
    r->trail[0].w.row = 0xEF;
    sis_impact(r, 64);
    check(r->mode == 2, "U4 and so is one at $EF");

    /* U5: THE ROW IS THE LOW WORD OF trail[0] AND NOT THE COLUMN. A
     * column far off screen with the row at zero still gets sub-op 2,
     * which is what separates this from a port reading the long. */
    reset(1, 1);
    r->mode = 0;
    r->trail[0].w.col = 0x7FF0;
    r->trail[0].w.row = 0;
    sis_impact(r, 64);
    check(r->mode == 2, "U5 the column does not decide the sub-op");
}

static void group_v_impact_other_record(void)
{
    /* V1: A RECORD THAT IS NOT ONE OF THE TWO SLOTS takes the other
     * arm: mode $24, and the amount on the DRAG. The clamp above the
     * split still runs, so the countdown takes it too. */
    reset(1, 1);
    memset(&notaslot, 0, sizeof notaslot);
    notaslot.countdown = 9;
    n_15bd0 = 0;
    sis_impact(&notaslot, 0x10);
    check(notaslot.mode == 0x24, "V1 a record that is no slot gets mode $24");
    check(notaslot.drag == 0x10, "V1 and the amount lands on the drag");
    check(notaslot.countdown == 0x19, "V1 and on the countdown as well");
    check(n_15bd0 == 0, "V1 and $10 is not enough to despawn it");

    /* V2: A DRAG PAST $50 DESPAWNS IT, with both flags as $25DD0 and
     * $25DD4 push them, and the planter's sub-op 2 behind that. */
    reset(1, 1);
    memset(&notaslot, 0, sizeof notaslot);
    notaslot.drag = 0x50;
    n_15bd0 = 0;
    sis_impact(&notaslot, 1);
    check(n_15bd0 == 1, "V2 a drag past $50 despawns the record");
    check(last_15bd0 == (const void *)&notaslot,
          "V2 passing the record it was handed");
    check(s15bd0_players == 1 && s15bd0_kill == 0,
          "V2 with players 1 and kill 0");
    check(notaslot.status == 2, "V2 and sets status 2");
    check(notaslot.mode == 2, "V2 and reaches the planter");

    /* V3: $50 ITSELF IS NOT PAST IT. One less amount leaves the drag
     * exactly at the boundary and nothing fires. */
    reset(1, 1);
    memset(&notaslot, 0, sizeof notaslot);
    notaslot.drag = 0x4F;
    n_15bd0 = 0;
    sis_impact(&notaslot, 1);
    check(notaslot.drag == 0x50, "V3 a drag of exactly $50 is not past it");
    check(n_15bd0 == 0, "V3 and nothing fires");

    /* V4: THAT TEST IS SIGNED. $25DC6 is a `bgt` after a `cmpi.b`, so a
     * drag of $90 is -112 and stays quiet. A port comparing unsigned
     * bytes despawns the record here. */
    reset(1, 1);
    memset(&notaslot, 0, sizeof notaslot);
    notaslot.drag = 0x90;
    n_15bd0 = 0;
    sis_impact(&notaslot, 0);
    check(n_15bd0 == 0, "V4 a drag of $90 is negative, not large");

    /* V5: AN AMOUNT PAST 31 FIRES ON ITS OWN, whatever the drag. The
     * two tests are an `or`, and this is the half a drag of zero
     * cannot reach. */
    reset(1, 1);
    memset(&notaslot, 0, sizeof notaslot);
    n_15bd0 = 0;
    sis_impact(&notaslot, 0x20);
    check(n_15bd0 == 1, "V5 an amount past 31 fires on its own");

    reset(1, 1);
    memset(&notaslot, 0, sizeof notaslot);
    n_15bd0 = 0;
    sis_impact(&notaslot, 0x1F);
    check(n_15bd0 == 0, "V5 and 31 itself does not");
}

/* $1A236's four calls, stubbed because this binary links neither
 * display_alpha.c nor display_tiles.c and the two ROM entries have no
 * host side at all. EACH RECORDS ITS PLACE IN THE SEQUENCE, which is
 * what group BB reads: the routine's whole contribution is four cells
 * and an order, and an order is not a final state, so nothing the
 * suite compares after the call can see it. */
static int rr_n;
static int rr_order[8];
static int32_t rr_alpha_row = -1;

void sis_alpha_clear(int32_t row);
void sis_tiles_clear(void);

void sis_alpha_clear(int32_t row)
{
    if (rr_n < 8)
        rr_order[rr_n] = 1;
    rr_n++;
    rr_alpha_row = row;
}

void sis_tiles_clear(void)
{
    if (rr_n < 8)
        rr_order[rr_n] = 2;
    rr_n++;
}

void sis_paint_rows(void)
{
    if (rr_n < 8)
        rr_order[rr_n] = 3;
    rr_n++;
}

void sis_palette_scatter(void)
{
    if (rr_n < 8)
        rr_order[rr_n] = 4;
    rr_n++;
}

/* $16EC6's three ROM calls and its one ported callee, recorded the
 * same way and into the same list. THE TWO BANK REQUESTS KEEP THEIR
 * ARGUMENTS, which is the whole point of the pair: $16F0A hands
 * $2FF28 the value from the PREVIOUS entry and $16F24 overwrites it
 * only afterwards, so an argument read back here is the one check
 * that a reordered port fails. */
static int32_t rr_bank_idx = -1;
static int32_t rr_bank_fixed = -1;

void sis_refs_expand(void);

/* STILL STUBS NOW THAT BOTH ARE PORTED, because what this file asserts
 * about them is the ORDER and the ARGUMENT. Neither port has anything
 * else a host can see: the real calls go to the slapstic window, which
 * on a host is whatever the staged image holds and which answers
 * nothing - that is why both are void. The board is where their
 * accesses are checked, by diff_2ff28's J5. */
void sis_bank_read(int32_t n)
{
    if (rr_n < 8)
        rr_order[rr_n] = 5;
    rr_n++;
    rr_bank_idx = n;
}

void sis_bank_write(int32_t n)
{
    if (rr_n < 8)
        rr_order[rr_n] = 6;
    rr_n++;
    rr_bank_fixed = n;
}

/* WAS sis_rom_1a444 AND IS THE PORT NOW: the terrain build is
 * src/display_tiles.c's sis_terrain_build, so this file stubs the port
 * rather than the reverse entry. The order it records is what the
 * group below asserts; the build's own checks are
 * tests/phosphor/diff_1a444.rhai. */
void sis_terrain_build(void)
{
    if (rr_n < 8)
        rr_order[rr_n] = 7;
    rr_n++;
}

void sis_refs_expand(void)
{
    if (rr_n < 8)
        rr_order[rr_n] = 8;
    rr_n++;
}

int main(void)
{
    group_a_one_live_slot();
    group_b_level_three_classes();
    group_c_bonus_seconds_survive_above_level_two();
    group_d_status_two_is_cleared();
    group_e_status_zero_is_skipped();
    group_f_nslots_bounds_the_loop();
    group_g_rose_seed();
    group_h_shadow_gate();
    group_i_spawn_queue();
    group_j_painter_order();
    group_k_sort_pass();
    group_l_screen_track();
    group_m_mob_box();
    group_n_respawn_slot();
    group_o_spawn_planter();
    group_p_spawn_search();
    group_q_forward_pass();
    group_r_impact_slot_gate();
    group_s_impact_clamp();
    group_t_impact_midpoint();
    group_u_impact_loud_arm();
    group_v_impact_other_record();

    /* ---- $28CA6, sis_mob_reset -------------------------------------
     * Here because this file already links display_mob.c for $1C014's
     * sake. The two ROM calls are stubbed above and counted. */
    {
        int i;
        uint8_t before;

        memset(sis_olist, 0x5A, sizeof sis_olist);
        memset(sis_dlist, 0x5A, sizeof sis_dlist);
        for (i = 0; i < 31; i++)
            sis_olist[i].kind = 0x77;
        before = sis_heartbeat[0];
        sis_frame_latch = 0;
        n_26f3e = n_28dea = 0;
        latch_when_26f3e_first = -1;

        sis_mob_reset();

        /* X: EVERY SLOT FREED. Breaking the loop bound to 30 leaves the
         * last one holding $77. */
        for (i = 0; i < 31; i++)
            check(sis_olist[i].kind == 0, "X every object slot is freed");

        /* Y: THE TERMINATOR IN THE FIRST 31 BYTES AND NOT THE 32nd.
         * The two walks share one counter and the display list is one
         * byte longer than the array driving it, so its last byte keeps
         * what it had. A port that wrote 32 fails the second of these. */
        for (i = 0; i < 31; i++)
            check(sis_dlist[i] == 0xFFu, "Y the display list is terminated");
        check(sis_dlist[31] == 0x5Au, "Y and its last byte is left alone");

        /* Z: THE HEARTBEAT ADVANCED TWICE, once before each pass of the
         * display driver, and the driver ran twice. Collapsing the two
         * calls into one fails this. */
        check(sis_heartbeat[0] == (uint8_t)(before + 2u),
              "Z the heartbeat advanced twice");
        check(n_26f3e == 2, "Z the display driver ran twice");
        check(n_28dea == 1, "Z and the hand-off once");

        /* AA: THE LATCH IS ASKED FOR AFTER THE DRIVER, NOT BEFORE. The
         * stub records the flag as it stood on the first call: $28CEE
         * comes after both, so it must still have been clear then. A
         * port that set it up front would read 1 here and would be
         * asking the next frame to latch values the driver had not
         * written yet. */
        check(latch_when_26f3e_first == 0,
              "AA the latch is not set before the driver runs");
        check(sis_frame_latch == 1, "AA and is set after it");
    }

    /* ---- $1A236, sis_round_reset -----------------------------------
     * THE HOST SIDE IS WHERE THE ORDER IS CHECKED AT ALL. Attract never
     * enters $1A236, measured with a breakpoint over 4000 frames, so
     * there is no ab_sub pairing to be had; diff_1a236.rhai reads the
     * sequence off both images and this reads it off the port, which
     * is the same question asked where it is cheap to ask again. */
    {
        /* The directory entry the routine must take, and a second one
         * it must not: putting a different address in entry 1 is what
         * makes "takes entry 0" mean something. */
        put_level(0, 0x0002BE40u);
        put_level(1, 0x0002BF80u);

        sis_level = 0x5A5A;
        sis_access_idx_arg = 0x5A5A;
        sis_access_fixed_arg = 0x5A5A;
        sis_lvlrec = (struct sis_level_header *)&image[0x100u];
        rr_n = 0;
        rr_alpha_row = -1;

        sis_round_reset();

        /* BB: THE FOUR CELLS. Each was staged with a value that is not
         * its answer, so each write has to happen. */
        check(sis_level == 0, "BB the level goes back to the first");
        check(sis_access_idx_arg == 0, "BB the idx argument clears");
        check(sis_access_fixed_arg == 1, "BB the fixed argument takes 1");
        check(sis_lvlrec == (struct sis_level_header *)&image[0x0002BE40u],
              "BB sis_lvlrec takes directory entry 0");

        /* CC: THE FOUR CALLS, IN THE ROM'S ORDER, AND FOUR OF THEM.
         * A fifth call or a missing one changes rr_n; a swap changes
         * the list. */
        check(rr_n == 4, "CC four calls and no more");
        check(rr_order[0] == 1, "CC the alpha clear comes first");
        check(rr_order[1] == 2, "CC then the playfield clear");
        check(rr_order[2] == 3, "CC then the level build");
        check(rr_order[3] == 4, "CC then $1A41E");
        check(rr_alpha_row == 0, "CC and the alpha clear is given row 0");

        /* DD: A NONZERO LEVEL GOING IN STILL PICKS ENTRY 0, because
         * $1A238's clear comes before $1A24C's read. Reading the cell
         * first would pick entry 1 here. */
        sis_level = 1;
        sis_lvlrec = (struct sis_level_header *)&image[0x100u];
        rr_n = 0;

        sis_round_reset();

        check(sis_lvlrec == (struct sis_level_header *)&image[0x0002BE40u],
              "DD a level of 1 still picks entry 0");
        check(sis_level == 0, "DD and the level is left at 0");
    }


    /* ---- $16EC6, sis_level_enter -----------------------------------
     * THE ORDER AND THE TWO ARGUMENTS. diff_16ec6.rhai reads both off
     * the image; this reads them off the port, where staging a level
     * and a header costs four lines rather than a fixture. */
    {
        struct sis_level_header *lvl =
            (struct sis_level_header *)&image[0x0002BE40u];

        put_level(3, 0x0002BE40u);

        memset(lvl, 0, 0x40u);
        at_put16(0x0002BE40u + 0x10u, 0xFFFBu);   /* origin, negative */
        at_put16(0x0002BE40u + 0x12u, 7u);        /* the level-4 extra */
        at_put32(0x0002BE40u + 0x26u, 0x00123456u);

        sis_level = 3;
        sis_access_idx_arg = 0x5A5A;
        sis_access_fixed_arg = 0x0099;            /* the OLD value */
        sis_camtotal = 0x5A5A5A5A;
        sis_tsearch_bounds[0] = NULL;
        rr_n = 0;
        rr_bank_idx = -1;
        rr_bank_fixed = -1;

        sis_level_enter();

        /* EE: THE FIVE CELLS. */
        check(sis_lvlrec == lvl, "EE sis_lvlrec takes the level's entry");
        /* BOTH TABLES ARE CARRIED, so these name the entry rather
         * than a staged value. Case BB above is level 0, whose idx
         * entry is 0 where level 3's is 1, so the two cases together
         * still say the reader takes the LEVEL's slot and not a
         * fixed one. */
        check(sis_access_idx_arg == sis_accesstab_idx[3], "EE the idx argument");
        check(sis_access_fixed_arg == sis_accesstab_fixed[3],
              "EE the fixed argument");
        check(sis_camtotal == -5, "EE the camera total sign-extends +$10");
        check(sis_tsearch_bounds[0] ==
              (const uint16_t *)&image[0x00123456u],
              "EE the search base comes from +$26");

        /* FF: THE TWO ARGUMENTS, AND THE FIXED ONE IS A CALL BEHIND. */
        check(rr_bank_idx == (int32_t)sis_accesstab_idx[3],
              "FF the arm takes the NEW idx word");
        check(rr_bank_fixed == 0x0099,
              "FF and the switch takes the OLD fixed word");

        /* GG: THE ORDER. Four calls: arm, switch, expand, build. */
        check(rr_n == 4, "GG four calls and no more");
        check(rr_order[0] == 5, "GG the arm comes first");
        check(rr_order[1] == 6, "GG then the switch");
        check(rr_order[2] == 8, "GG then the reference expansion");
        check(rr_order[3] == 7, "GG then the terrain build");

        /* HH: THE LEVEL-4 EXTRA, which level 3 above did not take. */
        put_level(4, 0x0002BE40u);
        sis_level = 4;
        sis_camtotal = 0;
        rr_n = 0;

        sis_level_enter();

        check(sis_camtotal == 2, "HH level 4 adds the +$12 extra");
        /* Atari's idx entries are equal for levels 1 to 5, so this
         * pins the value to the table and NOT to slot 4 in
         * particular; diff_16ec6.rhai is what checks the index on
         * the board. */
        check(sis_access_idx_arg == sis_accesstab_idx[4],
              "HH off level 4's own slot");
    }

    if (fails != 0) {
        printf("test_setup: %d failure(s)\n", fails);
        return 1;
    }
    printf("test_setup: ok\n");
    return 0;
}
