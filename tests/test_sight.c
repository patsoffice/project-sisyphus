/* $264AA's prologue: the buffer it picks, the clear, and mode 0's gate.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THIS FILE CANNOT CHECK is the window the prologue computes: the
 * column, the span, the step pattern and the two heights are locals, and
 * the walk that reads them is not ported. Everything here is about the
 * three effects a caller can see.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "level.h"
#include "romdata.h"
#include "heightfield.h"
#include "sight.h"

/* sis_gate reaches sis_sight directly, so this file stubs only the
 * height probe, which is below. */

/* MODE 2 DEREFERENCES A POINTER TWICE, so its frame has to live where
 * SIS_OFF and SIS_AT round-trip: inside the image, not on the stack. A
 * stack address minus sis_host_image does not fit a uint32_t, so staging
 * the frame as a local truncates and the port reads somewhere else
 * entirely. The two offsets below are this fixture's own choice and mean
 * nothing on the board. */
/* $800 AND NOT $600: the bitmaps end at $5B8 and the groups that reach
 * the walk start their scan from the projected row, which for P5 is
 * about 600 bytes into a 30-byte column. The slack is where that scan
 * lands, and the sentinel stage_level puts at the end is what stops it.
 * Nothing here reads the gap, so growing it costs a zeroed memset. */
#define IMAGE_LEN 0x800
/* A ZEROED FRAME AND THE LIST THAT NAMES IT. The frame was zeros at a
 * spare image address and still is zeros, but as an object: what the
 * arm needs is a cursor it can follow, not an address. */
static struct sis_frame sightframe;
static const struct sis_frame *sightlist[1];
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;


/* THE HEIGHT PROBE, answered from a table so the slope arms are
 * reachable. It records the parity it was called under, which is the
 * only way to see that $264AA flips sis_probebias between the two calls:
 * the real $177F8 reads that cell, so a port that set it once would
 * answer the second question under the first question's parity. */
#define PROBES_MAX 16
static int16_t probe_answer[PROBES_MAX];
static int32_t probe_row[PROBES_MAX];
static int32_t probe_col[PROBES_MAX];
static int32_t probe_mode[PROBES_MAX];
static uint32_t probe_bias[PROBES_MAX];
static int n_probe;

int16_t sis_height(int32_t row, int32_t col, int32_t mode)
{
    int16_t a = 0;

    if (n_probe < PROBES_MAX) {
        probe_row[n_probe] = row;
        probe_col[n_probe] = col;
        probe_mode[n_probe] = mode;
        probe_bias[n_probe] = sis_probebias;
        a = probe_answer[n_probe];
    }
    n_probe++;
    return a;
}

/* A LEVEL WHOSE COLUMNS ARE ALL FLAT except where a test says otherwise.
 * The header and the 36 bitmaps live in the image because colbits holds
 * image offsets, which is the same reason mode 2's frame does. */
/* A LEVEL WITH NO TERRAIN LISTS IN THE COLUMNS THESE GROUPS WALK.
 * sis_sightcol[0..12][3] is NULL in the generated directory, so the walk
 * skips the list and the bitmap scan is what answers. Groups that want
 * the list arms have to stage a level and column that has one, and none
 * here do: the list arms are the part of this routine the host cannot
 * reach, because its data is ROM. */
#define SIGHT_EMPTY_LEVEL 3
#define BITS_AT 0x180            /* 36 columns x 30 bytes, to $5B8 */
#define COL_BYTES 30
static struct sis_level_header header;

static void stage_level(uint16_t level)
{
    int c;

    memset(image, 0, sizeof(image));
    sis_host_image = image;
    memset(&header, 0, sizeof(header));
    for (c = 0; c < 36; c++) {
        header.colbits[c] = (sis_ptr)(BITS_AT + c * COL_BYTES);
    }
    /* A FLOOR BIT IN EVERY COLUMN, because $26AE2's byte walk has no
     * bound: it steps forward until a byte is nonzero, so an all-zero
     * column runs off the end of the bitmap and off the end of this
     * image. The terrain data is what guarantees a bit; a fixture of
     * zeros does not, and ASan catches the difference. */
    for (c = 0; c < 36; c++) {
        image[BITS_AT + c * COL_BYTES + COL_BYTES - 1] = 0x80u;
    }
    /* AND ONE AT THE VERY END, for a group whose projection lands a long
     * way past the playfield. P5's axes are near $7FFF on purpose, which
     * puts its row near 8000 and starts the scan 997 bytes into a
     * 30-byte column, so the floor bits above are all behind it. The
     * scan became reachable from those groups when $264AA stopped
     * reading the sight buffer for its column and started reading the
     * projection, which is what the record there actually holds. */
    image[IMAGE_LEN - 1] = 0x80u;
    sis_lvlrec = &header;
    sis_level = level;
    sis_camtotal = 0;
    sis_ram_45c = 0;
    sis_probebias = 0;
    n_probe = 0;
    memset(probe_answer, 0, sizeof(probe_answer));
}

/* One row's bit in a column's bitmap, as $264AA reads it: byte row >> 3,
 * bit row & 7, counting from the low bit. */
static void set_row(int c, int row)
{
    image[BITS_AT + c * COL_BYTES + (row >> 3)] |= (uint8_t)(1u << (row & 7));
}

/* Every triple of every buffer, filled with a pattern no clear produces,
 * so a word that reads back as $5A5A was not written. */
#define FILL 0x5A5Au

/* A SCREEN COLUMN FAR ENOUGH LEFT THAT THE WALK IS EMPTY: -$18 is -3
 * columns after the shift, the low clamp takes those three off a span of
 * three, and the loop's test fails before its first pass. */
#define OFF_LEFT ((int16_t)-0x18)

static void fill(struct sis_sight_tri *t, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        t[i].first = FILL;
        t[i].off_x = FILL;
        t[i].off_y = FILL;
    }
}

static void stage_level(uint16_t level);

/* A player record that passes mode 0's gate, so the tail runs. Its cls
 * is 0, which is the first condition's `on` side.
 *
 * IT STAGES THE LEVEL TOO, because the walk reads the header for every
 * mode that reaches it: a record alone was enough while only the
 * prologue existed. */
static struct sis_player_rec *player(uint8_t mode)
{
    struct sis_player_rec *p = &sis_slots[0];

    stage_level(SIGHT_EMPTY_LEVEL);
    memset(sis_slots, 0, sizeof(sis_slots));
    /* AND A CURSOR, because the arm under test follows one and a record
     * the game runs always carries it: a cleared cursor used to be
     * image address 0 and is a null pointer now. */
    sightlist[0] = &sightframe;
    p->anim = sightlist;
    p->mode = mode;
    fill(p->sight, 5);
    return p;
}

int main(void)
{
    /* A: THE BUFFER PER MODE. Three records, three offsets, and the
     * cursor has to land on the one the mode names. Pointing any of
     * these at another record's offset fails here. */
    {
        struct sis_player_rec *p = player(0x01);

        sis_sight((struct sis_mob_head *)p, 0);
        assert(sis_sightcur == (uint16_t *)(void *)&p->sight[0]);
    }
    {
        struct sis_player_rec *p = player(0x01);

        sis_sight((struct sis_mob_head *)p, 1);
        assert(sis_sightcur == (uint16_t *)(void *)&p->sight[0]);
    }
    {
        struct sis_actor_rec *a = &sis_actorrec[2];

        stage_level(1);
        memset(sis_actorrec, 0, sizeof(sis_actorrec));
        sightlist[0] = &sightframe;
        a->anim = sightlist;
        fill(a->sight, 5);
        /* THE COLUMN HAS TO BE OFF THE LEFT for a prologue-only group.
         * The low clamp moves it to zero and takes the same count off
         * the span, which leaves nothing to walk, so the cursor stays
         * where the clear left it. OFF THE RIGHT WOULD NOT DO: that end
         * clamps the span and NOT the column, so the pointer below the
         * loop is still formed from a column past the table.
         *
         * This used to arrive as FILL through sight[0], while the port
         * read the wrong field, so the group kept working by accident
         * and said nothing about which field that was. */
        a->screen.w.col = OFF_LEFT;

        sis_sight((struct sis_mob_head *)a, 2);
        assert(sis_sightcur == (uint16_t *)(void *)&a->sight[0]);
    }
    {
        struct sis_bird_rec *g = &sis_birdrec[3];

        stage_level(1);
        memset(sis_birdrec, 0, sizeof(sis_birdrec));
        /* AND A CURSOR, because the arm under test follows one and a
         * record the game runs always carries it. */
        sightlist[0] = &sightframe;
        g->anim = sightlist;
        fill(g->sight, 3);
        g->screen.w.col = OFF_LEFT;

        sis_sight((struct sis_mob_head *)g, 3);
        /* THE FIELD, NOT ITS OFFSET. The second assertion here read
         * $26 out of the record, which is Atari's layout and not this
         * routine's behavior: src/mobrec.h asserts that offset where it
         * holds, and on a host the record carries wider pointers and
         * has offsets of its own. */
        assert(sis_sightcur == (uint16_t *)(void *)&g->sight[0]);
    }

    /* B: ONE WORD PER TRIPLE AND NOT THREE. $264F6 clears the first word
     * and steps six bytes, so the other two keep whatever was there.
     * Clearing the whole triple passes A and fails here, which is the
     * bug the comment in mobrec.h names. */
    {
        struct sis_player_rec *p = player(0x01);
        int i;

        /* THROUGH THE GATE'S CLEARING RETURN, so nothing below the clear
         * has run: the walk emits into this same buffer, and a group
         * that let it run could not tell a clear from an append. */
        p->cls = 0x07;
        p->unk_59 = 0x00;
        p->shadow = 1;
        sis_sight((struct sis_mob_head *)p, 0);
        assert(p->shadow == 0);
        for (i = 0; i < 5; i++) {
            assert(p->sight[i].first == 0);
            assert(p->sight[i].off_x == FILL);
            assert(p->sight[i].off_y == FILL);
        }
    }

    /* C: THE COUNT. Five for modes 0 to 2, three above. The $0F record's
     * buffer IS three triples and ends the record, so a count of five
     * writes thirty bytes from +$26 and reaches +$44, which is the NEXT
     * RECORD'S first twelve bytes. ASan cannot see that: both records
     * are inside one array, so the overrun stays in bounds.
     *
     * THE WITNESS HAS TO BE NONZERO, because the clear writes zeros and
     * zeros landing on a zeroed neighbour are invisible. res_00 of the
     * record after this one is set to a pattern for exactly that reason,
     * and a count of 5 here puts two cleared words through it. */
    {
        struct sis_bird_rec *g = &sis_birdrec[3];
        int i;

        stage_level(1);
        memset(sis_birdrec, 0, sizeof(sis_birdrec));
        /* AND A CURSOR, because the arm under test follows one and a
         * record the game runs always carries it. */
        sightlist[0] = &sightframe;
        g->anim = sightlist;
        fill(g->sight, 3);
        g->screen.w.col = OFF_LEFT;
        memset(sis_birdrec[4].res_00, 0x5A, sizeof(sis_birdrec[4].res_00));

        sis_sight((struct sis_mob_head *)g, 3);
        assert(g->sight[0].first == 0);
        assert(g->sight[1].first == 0);
        assert(g->sight[2].first == 0);
        for (i = 0; i < (int)sizeof(sis_birdrec[4].res_00); i++) {
            assert(sis_birdrec[4].res_00[i] == 0x5A);
        }
    }

    /* D: THE CURSOR IS NOT ADVANCED BY THE CLEAR. $264F6 walks a copy in
     * A0 and never stores it, so after five triples the cursor is still
     * on the first. Storing the walked copy back passes A, passes B and
     * fails here. */
    {
        struct sis_player_rec *p = player(0x01);

        p->cls = 0x07;      /* the gate's clearing return, as in B */
        p->unk_59 = 0x00;
        sis_sight((struct sis_mob_head *)p, 0);
        assert(sis_sightcur == (uint16_t *)(void *)&p->sight[0]);
        assert(sis_sightcur != (uint16_t *)(void *)&p->sight[5]);
    }

    /* E: MODE 0'S GATE. Failing all six conditions clears the shadow
     * flag and returns; each condition on its own lets the routine on.
     * The buffer is cleared either way, because the clear is upstream of
     * the gate. */
    {
        struct sis_player_rec *p = player(0x00);

        p->cls = 0x07;      /* not 0, not $A */
        p->unk_59 = 0x00;   /* not $FF */
        p->shadow = 1;
        sis_sight((struct sis_mob_head *)p, 0);
        assert(p->shadow == 0);
        assert(p->sight[0].first == 0);
    }
    {   /* cls == 0 is the first `on` condition */
        struct sis_player_rec *p = player(0x00);

        p->cls = 0x00;
        p->unk_59 = 0x00;
        p->shadow = 1;
        sis_sight((struct sis_mob_head *)p, 0);
        assert(p->shadow == 1);
    }
    {   /* unk_59 == $FF is the second */
        struct sis_player_rec *p = player(0x00);

        p->cls = 0x07;
        p->unk_59 = 0xFF;
        p->shadow = 1;
        sis_sight((struct sis_mob_head *)p, 0);
        assert(p->shadow == 1);
    }
    {   /* cls == $0A is the third */
        struct sis_player_rec *p = player(0x00);

        p->cls = 0x0A;
        p->unk_59 = 0x00;
        p->shadow = 1;
        sis_sight((struct sis_mob_head *)p, 0);
        assert(p->shadow == 1);
    }
    {   /* and the mode is the other three, $09, $0B and $0A */
        static const uint8_t modes[3] = { 0x09u, 0x0Bu, 0x0Au };
        int i;

        for (i = 0; i < 3; i++) {
            struct sis_player_rec *p = player(modes[i]);

            p->cls = 0x07;
            p->unk_59 = 0x00;
            p->shadow = 1;
            sis_sight((struct sis_mob_head *)p, 0);
            assert(p->shadow == 1);
        }
    }

    /* F: THE GATE IS MODE 0 ONLY, from $26500's `tst.w D3w`. The same
     * record that gets its flag cleared under mode 0 keeps it under mode
     * 1. Dropping the mode test passes every case in E and fails here. */
    {
        struct sis_player_rec *p = player(0x00);

        p->cls = 0x07;
        p->unk_59 = 0x00;
        p->shadow = 1;
        sis_sight((struct sis_mob_head *)p, 1);
        assert(p->shadow == 1);
    }

    /* G: THREE MODES RETURN WITHOUT CLEARING THE FLAG, $26542 to $26556.
     * They reach the gate's `on` side through the mode test above and
     * then stop, so the flag stands. A record whose flag is already zero
     * cannot tell this from the clearing path, which is why each of
     * these sets it first. */
    {
        static const uint8_t modes[3] = { 0x04u, 0x06u, 0x0Au };
        int i;

        for (i = 0; i < 3; i++) {
            struct sis_player_rec *p = player(modes[i]);

            p->cls = 0x00; /* through the gate */
            p->shadow = 1;
            sis_sight((struct sis_mob_head *)p, 0);
            assert(p->shadow == 1);
        }
    }


    /* H: A BLOCKED COLUMN EMITS THE FLAT SHAPE and marks its bit. The
     * probe answers far above the window's top, which is the first of the
     * three ways a column reports blocked. A five-wide window with every
     * column blocked clears the shadow flag.
     *
     * MODE 1 RATHER THAN 0, so the terrain lists are still consulted but
     * the span stays 3 and the record's own mode cannot widen it. */
    {
        struct sis_player_rec *p = player(0x01);
        int i;

        p->trail[0].w.col = 8 * 8;  /* column 8 after the >> 3 */
        p->trail[0].w.row = 0;
        for (i = 0; i < 36; i++) {
            set_row(i, 0);          /* every column answers row 0 */
        }
        for (i = 0; i < PROBES_MAX; i++) {
            probe_answer[i] = 0x400;  /* far above ybound + $10 */
        }
        p->shadow = 1;

        sis_sight((struct sis_mob_head *)p, 1);

        /* Three columns, three triples, the steep shape in each. */
        for (i = 0; i < 3; i++) {
            assert(p->sight[i].first == SIS_SIGHTSHAPE_STEEP);
            assert(p->sight[i].off_x == (uint16_t)((7 + i) << 3));
        }
        /* The window starts one column back from 8 for a span of 3. */
        assert(p->sight[0].off_x == (uint16_t)(7 << 3));
        /* Every column blocked, so the flag goes. */
        assert(p->shadow == 0);
        /* And the cursor advanced three words per column. */
        assert(sis_sightcur == (uint16_t *)(void *)&p->sight[3]);
    }

    /* I: ONE COLUMN SHORT OF ALL-FOUND LEAVES THE FLAG. The middle
     * column answers low enough to fall through every arm, so its bit
     * stays clear and the all-found test fails. An `|=` that set the bit
     * regardless, or a test against a constant mask, passes H and fails
     * here. */
    {
        struct sis_player_rec *p = player(0x01);
        int i;

        p->trail[0].w.col = 8 * 8;
        p->trail[0].w.row = 0;
        for (i = 0; i < 36; i++) {
            set_row(i, 0);
        }
        probe_answer[0] = 0x400;   /* column 7 blocked */
        probe_answer[1] = -0x400;  /* column 8 well below: no report */
        probe_answer[2] = 0x400;   /* column 9 blocked */
        p->shadow = 1;

        sis_sight((struct sis_mob_head *)p, 1);
        assert(p->shadow == 1);
    }

    /* J: THE PROBE PARITY FLIPS BETWEEN THE TWO CALLS, and the first one
     * is (row ^ column) & 1. $177F8 reads that cell, so this is a real
     * input to the answer and not bookkeeping. A port that set the bias
     * once would show the same parity twice here. */
    {
        struct sis_player_rec *p = player(0x01);
        int i;

        p->trail[0].w.col = 8 * 8;
        p->trail[0].w.row = 0;
        for (i = 0; i < 36; i++) {
            set_row(i, 1);          /* an odd row, so the parity varies */
        }
        /* Inside the band, so the second probe is asked. */
        for (i = 0; i < PROBES_MAX; i++) {
            probe_answer[i] = 0;
        }

        sis_sight((struct sis_mob_head *)p, 1);

        assert(n_probe >= 2);
        assert(probe_row[0] == 1);
        assert(probe_col[0] == 7);
        assert(probe_mode[0] == 0);
        assert(probe_bias[0] == (uint32_t)((1 ^ 7) & 1));
        /* The second asks the row above, under the opposite parity. */
        assert(probe_row[1] == 2);
        assert(probe_col[1] == 7);
        assert(probe_mode[1] == 2);
        assert(probe_bias[1] == (probe_bias[0] ^ 1u));
    }

    /* K: THE BITMAP SCAN WALKS PAST A MASKED BYTE. Starting at row 3
     * with only row 20 set, the first byte is masked to nothing and the
     * scan has to step bytes until one is nonzero, then find the bit
     * inside it. The probe's row argument is what that produced.
     *
     * A scan that stopped at the first byte would ask about row 3. */
    {
        struct sis_player_rec *p = player(0x01);

        p->trail[0].w.col = 8 * 8;
        p->trail[0].w.row = 0;
        set_row(7, 20);
        set_row(8, 20);
        set_row(9, 20);

        sis_sight((struct sis_mob_head *)p, 1);
        assert(n_probe >= 1);
        assert(probe_row[0] == 20);
    }

    /* L: SIS_RAM_45C SHIFTS THE TABLE IN BYTES. With it set to one
     * column's worth, every column reads its neighbor's bitmap, so a
     * row set only in column 8 answers for column 7. THE CELL IS ZERO
     * EVERYWHERE THE BOARD HAS BEEN WATCHED, so dropping the term from
     * the port passes every other group in this file. */
    {
        struct sis_player_rec *p = player(0x01);

        p->trail[0].w.col = 8 * 8;
        p->trail[0].w.row = 0;
        sis_ram_45c = 4;            /* one long: shift by one column */
        set_row(8, 20);             /* column 7 will read this */
        set_row(9, 24);
        set_row(10, 24);

        sis_sight((struct sis_mob_head *)p, 1);
        assert(n_probe >= 1);
        assert(probe_row[0] == 20);
    }


    /* M: THE WINDOW IS CLAMPED AT BOTH ENDS, and neither end is reachable
     * from the board row. The upper bound only fires with the marble at
     * the level's right edge, which the oracle's window never visits, so
     * raising $24 to $25 there leaves the row green.
     *
     * COUNTED IN TRIPLES, because the span is otherwise a local: a window
     * clamped from 3 columns to 1 emits one triple instead of three. */
    {
        struct sis_player_rec *p = player(0x01);
        int i;

        /* ON THE BOUNDARY AND NOT PAST IT. Column 35 steps back to 34,
         * and 34 + 3 is exactly 37: the first value the test rejects.
         * A window summing to 38 is clamped whether the threshold reads
         * $24 or $25, because the subtraction below uses $24 either way,
         * so a fixture out there cannot see the test at all. */
        p->trail[0].w.col = 35 * 8;
        p->trail[0].w.row = 0;
        for (i = 0; i < 36; i++) {
            set_row(i, 0);
        }
        for (i = 0; i < PROBES_MAX; i++) {
            probe_answer[i] = 0x400;  /* every column reports blocked */
        }

        sis_sight((struct sis_mob_head *)p, 1);

        /* 37 > 36, so the span becomes 36 - 34 and two columns report. */
        assert(sis_sightcur == (uint16_t *)(void *)&p->sight[2]);
        assert(p->sight[0].off_x == (uint16_t)(34 << 3));
        assert(p->sight[1].off_x == (uint16_t)(35 << 3));
    }

    /* N: AND THE LOW END WALKS THE PATTERN FORWARD. A window starting
     * before column 0 loses columns off the front, and the step pattern
     * advances by as many as it lost rather than restarting: $266B8
     * subtracts the negative column from the pattern cursor. A clamp that
     * only fixed the column would read the pattern from the wrong place
     * and pass M. */
    {
        struct sis_player_rec *p = player(0x01);
        int i;

        /* THE SPAN IS THE EASY HALF and the pattern cursor is the other.
         * Column 0 steps back to -1, so the span drops to 2 and the
         * cursor advances by the one column that was lost.
         *
         * THE PATTERN ONLY SHOWS IN THE STARTING ROW, so this needs a
         * height above zero: with hsplit floored at zero every pattern
         * byte produces the same scan and a port that never moved the
         * cursor would agree. Twenty-five eighths of a unit puts hsplit
         * at 4, and pos_x stays zero so hjoint matches it and the parity
         * arm picks pattern 0, { 0, 1, 1, 0, 0 }. */
        p->pos_y.all = 25L << 19;
        p->trail[0].w.col = 0;
        p->trail[0].w.row = 0;
        for (i = 0; i < 36; i++) {
            set_row(i, 20);
        }
        /* A BIT BETWEEN THE TWO CANDIDATE ROWS. Column 1 starts at 4 when
         * the cursor advanced and at 5 when it did not, so a bit at 4 is
         * found in the first case and missed in the second. */
        set_row(1, 4);
        probe_answer[0] = 0x400;      /* column 0 blocked: one probe */

        sis_sight((struct sis_mob_head *)p, 1);

        /* Span 3 starting at -1 becomes span 2 starting at 0. */
        assert(p->sight[0].off_x == 0);
        /* And the cursor landed on the pattern's third byte, a zero, so
         * column 1 scans from row 4 and finds the bit set there. */
        assert(n_probe >= 2);
        assert(probe_col[1] == 1);
        assert(probe_row[1] == 4);
        /* AND THE SPAN REALLY DROPPED TO TWO: no column past 1 is ever
         * probed. Counting emitted triples cannot see this, because the
         * extra column reports nothing either way. */
        for (i = 0; i < n_probe && i < PROBES_MAX; i++) {
            assert(probe_col[i] <= 1);
        }
    }

    /* ---- $150D0, sis_actor_sight -----------------------------------
     *
     * THE BUILDER IS REAL HERE, not stubbed: it is in this same file's
     * object. So each group stages a level first and then reads the
     * projection out of the record, which the builder does not touch. */
    {
        struct sis_actor_rec *a = &sis_actorrec[1];

        stage_level(SIGHT_EMPTY_LEVEL);
        memset(a, 0, sizeof *a);
        /* AND A CURSOR: the span arm follows one, and a record the
         * game runs always carries it. */
        sightlist[0] = &sightframe;
        a->anim = sightlist;
        a->pos_x.w.whole = 100;
        a->pos_y.w.whole = 160;
        a->ground.w.whole = 7;
        sis_camtotal = 30;
        sis_pub_x = 0x5A5A;
        sis_pub_y = 0x5A5A;

        sis_actor_sight(a);

        /* P1: BOTH AXES ARE PUBLISHED, and to the cells rather than to
         * locals. A port that kept them in registers leaves the poison
         * here and the rest of the frame reads where the actor WAS. */
        assert(sis_pub_x == 100);  /* P1 x is published */
        assert(sis_pub_y == 160);  /* P1 y is published */

        /* P2: THE COLUMN IS y LESS x PLUS $88. Swapping the subtraction
         * gives -60 + $88 rather than 60 + $88, which is the same
         * distance the wrong way and is exactly the slip a projection
         * invites. */
        assert(a->screen.w.col == (int16_t)(160 - 100 + 0x88));  /* P2 the column is y less x */

        /* P3: THE ROW IS THE SCROLL PLUS THE HEIGHT PLUS $54, LESS THE
         * MEAN of the two axes. Each term is checked by moving it
         * below; here the whole sum is pinned once. */
        assert(a->screen.w.row == (int16_t)(30 + 7 + 0x54 - (160 + 100) / 2));  /* P3 the row is the scroll and height less the mean */
    }
    {
        /* P4: THE HEIGHT MOVES THE ROW AND NOT THE COLUMN, which is
         * what makes it a height rather than a third axis. */
        struct sis_actor_rec *a = &sis_actorrec[1];
        int16_t row0;
        int16_t col0;

        stage_level(SIGHT_EMPTY_LEVEL);
        memset(a, 0, sizeof *a);
        /* AND A CURSOR: the span arm follows one, and a record the
         * game runs always carries it. */
        sightlist[0] = &sightframe;
        a->anim = sightlist;
        a->pos_x.w.whole = 100;
        a->pos_y.w.whole = 160;
        sis_camtotal = 0;
        sis_actor_sight(a);
        row0 = a->screen.w.row;
        col0 = a->screen.w.col;

        stage_level(SIGHT_EMPTY_LEVEL);
        memset(a, 0, sizeof *a);
        /* AND A CURSOR: the span arm follows one, and a record the
         * game runs always carries it. */
        sightlist[0] = &sightframe;
        a->anim = sightlist;
        a->pos_x.w.whole = 100;
        a->pos_y.w.whole = 160;
        a->ground.w.whole = 11;
        sis_camtotal = 0;
        sis_actor_sight(a);
        assert(a->screen.w.row == (int16_t)(row0 + 11));  /* P4 the height moves the row */
        assert(a->screen.w.col == col0);  /* P4 and leaves the column alone */
    }
    {
        /* P5: THE MEAN IS TAKEN AS A LONG. Two axes whose sum passes a
         * word; the ROM sign-extends both before adding, so the mean is
         * 20000 and the row is a long way negative. Added as words the
         * sum wraps to -25536 and the mean comes out NEGATIVE, which
         * makes the row positive instead. The sign of the answer is the
         * discriminator, so this cannot pass by accident.
         *
         * 20000 AND NOT 32000, which this used while the builder it ends
         * in did nothing here. Now that $264AA reads the projection, the
         * axes decide where its bitmap scan starts: 32000 puts that 997
         * bytes into a 30-byte column, which is past this fixture's
         * image, and 20000 keeps it inside while the sum still wraps. */
        struct sis_actor_rec *a = &sis_actorrec[1];

        stage_level(SIGHT_EMPTY_LEVEL);
        memset(a, 0, sizeof *a);
        /* AND A CURSOR: the span arm follows one, and a record the
         * game runs always carries it. */
        sightlist[0] = &sightframe;
        a->anim = sightlist;
        a->pos_x.w.whole = 20000;
        a->pos_y.w.whole = 20000;
        sis_camtotal = 0;
        sis_actor_sight(a);
        assert(a->screen.w.row == (int16_t)(0x54 - 20000));  /* P5 the mean is summed as a long */
    }


    printf("test_sight: ok\n");
    return 0;
}
