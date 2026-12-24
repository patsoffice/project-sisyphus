/* $1BAB2 on the host: does the cache check fire when it should?
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THIS COVERS THAT THE BOARD ROW CANNOT. The oracle row plants the
 * call from the ROM's own snapshot and compares every write, which
 * settles the common path completely and says nothing about coverage:
 * whichever way the comparison went at the frame it probed is the only
 * way it went. The branch is the whole routine, so the two outcomes are
 * what a test has to supply, and supplying them means choosing the tile
 * state before the call, which only a host test can do.
 *
 * THE CALLEES ARE STUBS, and that is the right division rather than a
 * limitation. What $1BB50 computes is $1BB50's behavior; this routine's
 * behavior is "publish three words, then call $1CABA exactly when
 * $1BB50 moved the tile". A stub that reports what it was asked lets
 * the test say that, and the board oracle checks the real composition
 * against the real callees.
 *
 * The stub for $1BB50 is where the test gets its control: it writes
 * whatever tile the case wants, so the case picks which way the
 * comparison goes. A stub that did nothing would leave the tile cells
 * untouched and every case would take the no-rebuild path, which is the
 * vacuous-window shape the tests warn about elsewhere.
 */

#include <stdint.h>
#include <stdio.h>

#include "heightfield.h"
#include "records.h"
#include "romcall.h"

static int failures;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("test_heightfield: FAIL: %s\n", what);
        failures++;
    }
}

/* What the stubs saw and what the next one should write. */
static int n_1bb50;
static int n_1caba;
static uint16_t plant_x;
static uint16_t plant_y;

/* $1BB50 in the ROM reads the published point and writes the tile and
 * sub-tile pairs. Here it writes the pair the case planted, so the case
 * decides whether the tile moved. It also records the point it was
 * handed, so a case can check the publishing happened BEFORE the call
 * rather than after it. */
static int16_t saw_pub_x;
static int16_t saw_pub_y;
static int16_t saw_norm;

void sis_rom_1bb50(void)
{
    n_1bb50++;
    saw_pub_x = sis_pub_x;
    saw_pub_y = sis_pub_y;
    saw_norm = sis_norm;
    sis_tile_x = plant_x;
    sis_tile_y = plant_y;
}

void sis_rom_1caba(void)
{
    n_1caba++;
}

/* NOT NAMED `rec`: records.h's inline accessors all take a parameter of
 * that name, and a file-scope `rec` shadows every one of them. cppcheck
 * reports it ten times over, pointing at records.h rather than here. */
static struct sis_rec_head head;

/* ZERO WITHOUT A memset: static storage is zero-initialized, so this is
 * the blank record each case assigns from. At FILE scope, like the same
 * record in test_setup.c and old-ports/tests/test_setup.c; as a
 * function-local static cppcheck reads it as never assigned. */
static const struct sis_rec_head blank;

static void reset(void)
{
    head = blank;
    n_1bb50 = 0;
    n_1caba = 0;
    saw_pub_x = 0;
    saw_pub_y = 0;
    saw_norm = 0;
}

int main(void)
{
    /* A: the point is published, and published before $1BB50 runs.
     * NAME THE EDIT THAT MAKES THIS FAIL: move any of the three stores
     * below the sis_rom_1bb50() call and the stub reads zeros. */
    reset();
    head.pos_x.w.whole = 0x0123;
    head.pos_y.w.whole = 0x0456;
    head.ground.w.whole = 0x0789;
    sis_tile_x = 4;
    sis_tile_y = 5;
    plant_x = 4;
    plant_y = 5;
    sis_query_point(&head);
    check(sis_pub_x == 0x0123, "A pub_x is the record's pos_x whole");
    check(sis_pub_y == 0x0456, "A pub_y is the record's pos_y whole");
    check(sis_norm == 0x0789, "A norm is the record's ground whole");
    check(saw_pub_x == 0x0123 && saw_pub_y == 0x0456 && saw_norm == 0x0789,
          "A the point was published before $1BB50 ran");
    check(n_1bb50 == 1, "A $1BB50 runs once");

    /* B: the tile did not move, so no rebuild. This is the case the
     * routine exists for. */
    check(n_1caba == 0, "B an unmoved tile does not rebuild");

    /* C: x alone moved. $1BAEA's `bne` is the branch under test. */
    reset();
    sis_tile_x = 4;
    sis_tile_y = 5;
    plant_x = 9;
    plant_y = 5;
    sis_query_point(&head);
    check(n_1caba == 1, "C a moved x rebuilds");

    /* D: y alone moved, which reaches the rebuild through the SECOND
     * comparison at $1BAF4. NAME THE EDIT: drop that comparison and the
     * routine still passes A, B and C. */
    reset();
    sis_tile_x = 4;
    sis_tile_y = 5;
    plant_x = 4;
    plant_y = 9;
    sis_query_point(&head);
    check(n_1caba == 1, "D a moved y rebuilds");

    /* E: both moved. */
    reset();
    sis_tile_x = 4;
    sis_tile_y = 5;
    plant_x = 9;
    plant_y = 9;
    sis_query_point(&head);
    check(n_1caba == 1, "E both moved rebuilds, once");
    check(n_1bb50 == 1, "E $1BB50 still runs exactly once");

    /* F: THE SENTINEL, which is what sis_setup relies on. $FFFF in both
     * cells cannot be the tile of any real point, so whatever $1BB50
     * computes differs and the rebuild is forced. This is the case that
     * makes $259B4's two stores mean something. */
    reset();
    sis_tile_x = 0xFFFF;
    sis_tile_y = 0xFFFF;
    plant_x = 0;
    plant_y = 0;
    sis_query_point(&head);
    check(n_1caba == 1, "F the $FFFF sentinel forces a rebuild");

    /* G: NEGATIVE COORDINATES SURVIVE THE TRIP. The cells are signed
     * because $1BB76 splits them with `asr`, and a record left of the
     * origin has a negative pos_x. NAME THE EDIT: give sis_pub_x the
     * kind "u16" in CELL_VARS and the compiler reports the conversion
     * at the assignment rather than letting -1 become 65535. */
    reset();
    head.pos_x.w.whole = -1;
    head.pos_y.w.whole = -2048;
    head.ground.w.whole = -3;
    sis_tile_x = 0;
    sis_tile_y = 0;
    plant_x = 0;
    plant_y = 0;
    sis_query_point(&head);
    check(sis_pub_x == -1, "G a negative pub_x stays negative");
    check(sis_pub_y == -2048, "G a negative pub_y stays negative");
    check(sis_norm == -3, "G a negative norm stays negative");

    if (failures != 0) {
        printf("test_heightfield: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_heightfield: ok\n");
    return 0;
}
