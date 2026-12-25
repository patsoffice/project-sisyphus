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
#include "sight.h"

/* $264AA's prologue calls nothing, so the only stub here is the one
 * sis_gate reaches in the same translation unit. */
void sis_rom_264aa(struct sis_player_rec *rec, int32_t notslot)
{
    (void)rec;
    (void)notslot;
}

/* MODE 2 DEREFERENCES A POINTER TWICE, so its frame has to live where
 * SIS_OFF and SIS_AT round-trip: inside the image, not on the stack. A
 * stack address minus sis_host_image does not fit a uint32_t, so staging
 * the frame as a local truncates and the port reads somewhere else
 * entirely. The two offsets below are this fixture's own choice and mean
 * nothing on the board. */
#define IMAGE_LEN 0x400
#define SLOT_AT 0x100  /* holds a long pointing at FRAME_AT */
#define FRAME_AT 0x200
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* Every triple of every buffer, filled with a pattern no clear produces,
 * so a word that reads back as $5A5A was not written. */
#define FILL 0x5A5Au

static void fill(struct sis_sight_tri *t, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        t[i].first = FILL;
        t[i].unk_02 = FILL;
        t[i].unk_04 = FILL;
    }
}

/* A player record that passes mode 0's gate, so the tail runs. Its cls
 * is 0, which is the first condition's `on` side. */
static struct sis_player_rec *player(uint8_t mode)
{
    struct sis_player_rec *p = &sis_slots[0];

    memset(sis_slots, 0, sizeof(sis_slots));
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
        assert((uint8_t *)sis_sightcur - (uint8_t *)p == 0x38);
    }
    {
        struct sis_player_rec *p = player(0x01);

        sis_sight((struct sis_mob_head *)p, 1);
        assert(sis_sightcur == (uint16_t *)(void *)&p->sight[0]);
    }
    {
        struct sis_actor_rec *a = &sis_actorrec[2];

        memset(sis_actorrec, 0, sizeof(sis_actorrec));
        memset(image, 0, sizeof(image));
        sis_host_image = image;
        wr_be32(&image[SLOT_AT], FRAME_AT);
        a->anim = SLOT_AT;
        fill(a->sight, 5);

        sis_sight((struct sis_mob_head *)a, 2);
        assert(sis_sightcur == (uint16_t *)(void *)&a->sight[0]);
        assert((uint8_t *)sis_sightcur - (uint8_t *)a == 0x2C);
    }
    {
        struct sis_f0f_rec *g = &sis_f0frec[3];

        memset(sis_f0frec, 0, sizeof(sis_f0frec));
        fill(g->sight, 3);

        sis_sight((struct sis_mob_head *)g, 3);
        assert(sis_sightcur == (uint16_t *)(void *)&g->sight[0]);
        assert((uint8_t *)sis_sightcur - (uint8_t *)g == 0x26);
    }

    /* B: ONE WORD PER TRIPLE AND NOT THREE. $264F6 clears the first word
     * and steps six bytes, so the other two keep whatever was there.
     * Clearing the whole triple passes A and fails here, which is the
     * bug the comment in mobrec.h names. */
    {
        struct sis_player_rec *p = player(0x01);
        int i;

        sis_sight((struct sis_mob_head *)p, 0);
        for (i = 0; i < 5; i++) {
            assert(p->sight[i].first == 0);
            assert(p->sight[i].unk_02 == FILL);
            assert(p->sight[i].unk_04 == FILL);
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
        struct sis_f0f_rec *g = &sis_f0frec[3];
        int i;

        memset(sis_f0frec, 0, sizeof(sis_f0frec));
        fill(g->sight, 3);
        memset(sis_f0frec[4].res_00, 0x5A, sizeof(sis_f0frec[4].res_00));

        sis_sight((struct sis_mob_head *)g, 3);
        assert(g->sight[0].first == 0);
        assert(g->sight[1].first == 0);
        assert(g->sight[2].first == 0);
        for (i = 0; i < (int)sizeof(sis_f0frec[4].res_00); i++) {
            assert(sis_f0frec[4].res_00[i] == 0x5A);
        }
    }

    /* D: THE CURSOR IS NOT ADVANCED BY THE CLEAR. $264F6 walks a copy in
     * A0 and never stores it, so after five triples the cursor is still
     * on the first. Storing the walked copy back passes A, passes B and
     * fails here. */
    {
        struct sis_player_rec *p = player(0x01);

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

    printf("test_sight: ok\n");
    return 0;
}
