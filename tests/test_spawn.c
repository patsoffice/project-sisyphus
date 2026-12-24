/* Host tests for the drive-record spawners and the script data they
 * plant.
 *
 * NOTHING HERE INDEXES AN IMAGE. The old recctl vectors in
 * tests/test_slots.c staged a byte array and poked 0x418, 0x41A, 0x41F
 * and 0x43A by hand, which is how a test ends up agreeing with a wrong
 * offset: the assertion and the port read the same literal. Every record
 * field below is named out of src/records.h and every cell out of
 * build/memmap.h, so a field that moves fails here instead.
 *
 * THE IMAGE IS SIS_AT'S BACKING AND NOTHING ELSE. sis_recctl and
 * sis_unqueue reach the publish-request block, the counter, the drive
 * queue and the id map by absolute address, because the ROM does, so a
 * host run has to have bytes under those addresses. What it does not
 * need is a cursor into them.
 *
 * THE VECTORS ARE NOT THE OLD ONES. Those passed 5 and -1 for the sub-op
 * and never reached the byte narrowing; `ctl neg` asserted that two
 * cells its own reset had just zeroed were zero, which no edit to
 * sis_recctl can fail. Each case below sets the cell it watches to the
 * WRONG value first, so the routine has to do something.
 *
 * WHAT STAYED IN test_setup.c: the d and q vectors drive $144E4 and the
 * round-prep chain through sis_transplant_from rather than testing it
 * alone, and they lean on that file's whole staged image.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "extents.h"
#include "membus.h"
#include "memmap.h"
#include "records.h"
#include "scriptdata.h"
#include "slots.h"
#include "spawn.h"

static int failures = 0;

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
}

/* ----------------------------------------------------------------
 * The script object, read as a structure.
 *
 * THE HOST OBJECT IS NOT A BYTE IMAGE. src/scriptdata.h cuts the stream
 * into word runs at the three longs that point back into it, and those
 * three are real pointers: four bytes on the 68010, EIGHT on a host. So
 * stepping a uint16_t cursor through the object does not walk the ROM's
 * stream, and anything that wants ROM offsets has to map them onto the
 * members. That mapping is what these helpers are.
 *
 * The cuts are the offsets scriptdata.h asserts, in ROM terms, where
 * each pointer stands for the four bytes it occupied in the cartridge.
 */
#define SCR_BYTES 2740u
#define SCR_CUT0 876u   /* t0: s0 ends, 4 bytes of pointer */
#define SCR_S1 880u
#define SCR_CUT1 946u   /* t1 */
#define SCR_S2 950u
#define SCR_CUT2 2734u  /* t2 */
#define SCR_S3 2738u

/* Is this ROM offset inside one of the three relocating longs? */
static int scr_is_reloc(uint32_t off)
{
    return (off >= SCR_CUT0 && off < SCR_S1) ||
           (off >= SCR_CUT1 && off < SCR_S2) ||
           (off >= SCR_CUT2 && off < SCR_S3);
}

/* The word at a ROM offset, read through the member that holds it.
 * Offsets inside a relocating long have no word of their own - the
 * pointer there is an address, not two opcodes - so the walk below never
 * asks for one, and this answers 0 if it ever does. */
static uint16_t scr_word(uint32_t off)
{
    if (off < SCR_CUT0)
        return sis_scripts.s0[off / 2u];
    if (off >= SCR_S1 && off < SCR_CUT1)
        return sis_scripts.s1[(off - SCR_S1) / 2u];
    if (off >= SCR_S2 && off < SCR_CUT2)
        return sis_scripts.s2[(off - SCR_S2) / 2u];
    if (off >= SCR_S3 && off < SCR_BYTES)
        return sis_scripts.s3[(off - SCR_S3) / 2u];
    return 0;
}

/* A pointer into the object, back to the ROM offset it stands for.
 * Answers SCR_BYTES for anything outside, which the callers test. */
static uint32_t scr_off(const uint16_t *p)
{
    if (p == NULL)
        return SCR_BYTES;
    if (p >= sis_scripts.s0 &&
        p < sis_scripts.s0 + sizeof sis_scripts.s0 / sizeof *sis_scripts.s0)
        return (uint32_t)(p - sis_scripts.s0) * 2u;
    if (p >= sis_scripts.s1 &&
        p < sis_scripts.s1 + sizeof sis_scripts.s1 / sizeof *sis_scripts.s1)
        return SCR_S1 + (uint32_t)(p - sis_scripts.s1) * 2u;
    if (p >= sis_scripts.s2 &&
        p < sis_scripts.s2 + sizeof sis_scripts.s2 / sizeof *sis_scripts.s2)
        return SCR_S2 + (uint32_t)(p - sis_scripts.s2) * 2u;
    if (p >= sis_scripts.s3 &&
        p < sis_scripts.s3 + sizeof sis_scripts.s3 / sizeof *sis_scripts.s3)
        return SCR_S3 + (uint32_t)(p - sis_scripts.s3) * 2u;
    return SCR_BYTES;
}

/* OPERAND WORDS PER OPCODE, WRITTEN OUT HERE ON PURPOSE. This is the one
 * fact tools/scriptgen.py needs that the data does not carry, and a test
 * that imported the generator's table would be agreeing with itself. Each
 * count below is read off src/script.c's switch - every scr_word,
 * scr_lowbyte and scr_u32 there advances the program counter, so the
 * fetches ARE the length - and src/script.c in turn is a verified port of
 * $12896. If the interpreter and the data ever disagree, the walk stops
 * landing on the end of the region.
 *
 * $08 IS THE ONE THAT NEEDS SAYING, because its static length and the
 * interpreter's advance genuinely differ. The instruction is a flag word
 * plus a jump long, four words; but $12896's not-taken arm adds 2 rather
 * than 4, leaving the counter two bytes INTO the long. The VM's range
 * test then rejects the low half as an opcode and returns, which parks
 * the script. Compare case $12, whose not-taken arm steps a long pointer
 * and skips all four bytes. Our port reproduces both, and the walk below
 * wants the STATIC length. */
static const uint8_t scr_nops[19] = {
    5,  /* $00 SPAWN, or 9 - see scr_len */
    2,  /* $01 ANIM_ALT  */
    2,  /* $02 ANIM      */
    1,  /* $03 WAIT      */
    1,  /* $04 LOOP_A    */
    0,  /* $05 NEXT_A    */
    1,  /* $06 LOOP_B    */
    0,  /* $07 NEXT_B    */
    3,  /* $08 IF_NEAR    flag word, then a jump long */
    2,  /* $09 JUMP       a long */
    2,  /* $0A CALL       a long */
    0,  /* $0B RET       */
    2,  /* $0C FRAMES     a long, into a frame list */
    2,  /* $0D FRAMES_ALT a long */
    2,  /* $0E VEL        two words */
    0,  /* $0F KILL      */
    0,  /* $10 MOVE      */
    1,  /* $11 SLEEP     */
    2   /* $12 IF_ALONE   a long */
};

#define SCR_SPAWN_OP 0x00u
#define SCR_MAX_OP 0x12u
#define SCR_SPAWN_PUB_FLAG 1u
#define SCR_SPAWN_PUB_EXTRA 4u

/* Instruction length in BYTES at a ROM offset, 0 if the opcode is not
 * one of the nineteen. SPAWN is the only variable one: its flag word
 * sits three operands in, and a flag of exactly 1 adds four words. */
static uint32_t scr_len(uint32_t off, int *pub)
{
    uint16_t op = scr_word(off);
    uint32_t n;

    *pub = 0;
    if (op > SCR_MAX_OP)
        return 0;
    n = scr_nops[op];
    if (op == SCR_SPAWN_OP && scr_word(off + 8u) == SCR_SPAWN_PUB_FLAG) {
        n += SCR_SPAWN_PUB_EXTRA;
        *pub = 1;
    }
    return (1u + n) * 2u;
}

/* ----------------------------------------------------------------
 * sis_recctl, against the record type.
 */

/* THE RECORD IS THE REAL ONE. sis_recctl takes a struct sis_drive_rec,
 * and the array it belongs to is at SIS_DRIVEREC_ADDR on the $56 stride
 * records.h asserts, so index 0 of that array is what these cases use.
 * The old vectors put it at a bare 0x400, which is nothing's address. */
#define RC_REC (SIS_AS(struct sis_drive_rec, SIS_DRIVEREC_ADDR))

/* The queue sis_unqueue scans is a plain byte run terminated by -1, and
 * $18F60's `lea $1F(a2),a0` is the bound it stops one short of. There is
 * no type to name here: the bytes are id-map indices. */
#define RC_QLEN 0x1Fu

/* The id map is a table of longs, one per queue byte, each pointing at a
 * 14-byte record. records.h settles what kind: struct sis_extent_head,
 * the 31 at SIS_OLIST_ADDR, whose first two bytes are the (type, index)
 * pair sis_unqueue matches on. */
#define RC_IDMAP_SLOTS 32u

/* THE DRAW REQUEST. This test used to reach it as +4 and +8 off a
 * 12-byte block, under two macros named for a record field and a
 * mystery, and the note here said it wanted a struct. It did not need
 * one: every access in the ROM is absolutely addressed, so these are
 * three of Atari's global variables and the block was the map's
 * invention. The map names all three, so the cases below name them too,
 * and the "aux" long turned out to be sis_drawn_frame - the frame
 * $1344C last blitted, which sis_recctl clears first. */

/* The image spans the drive array, which is the highest thing these
 * routines touch. calloc leaves it demand-paged, so the four megabytes
 * cost only the pages the cases write. */
#define RC_IMAGE_END (SIS_DRIVEREC_ADDR + 25u * 0x56u)

static struct sis_extent_head *rc_entry(void)
{
    return SIS_AS(struct sis_extent_head, SIS_OLIST_ADDR);
}

static uint8_t *rc_queue(void)
{
    return SIS_AT(SIS_DLIST_ADDR);
}

static void rc_reset(void)
{
    unsigned int i;

    memset(RC_REC, 0, sizeof(struct sis_drive_rec));
    memset(rc_entry(), 0, sizeof(struct sis_extent_head));
    at_put32(SIS_DRAW_FRAME_ADDR, 0);
    at_put32(SIS_DRAW_REC_ADDR, 0);
    at_put32(SIS_DRAWN_FRAME_ADDR, 0);
    *SIS_AT(SIS_RECCOUNT_ADDR) = 0;
    memset(rc_queue(), 0xFF, RC_QLEN + 1u);
    for (i = 0; i < RC_IDMAP_SLOTS; i++)
        at_put32(SIS_IDMAP_ADDR + i * 4u, 0);
}

/* Stage the queue so sis_unqueue has something to find: one entry whose
 * id-map slot points at the olist record carrying this record's own
 * (flavor, index) pair. */
static void rc_enqueue(uint8_t slot)
{
    rc_queue()[0] = slot;
    rc_queue()[1] = 0xFF;
    at_put32(SIS_IDMAP_ADDR + (uint32_t)slot * 4u, SIS_OFF(rc_entry()));
    rc_entry()->type = RC_REC->flavor;
    rc_entry()->index = RC_REC->h.index;
}

static void run_recctl(void)
{
    const uint16_t *script = sis_script_plant;

    /* SUB 0 PLANTS AND WAKES. mode and status are set to the wrong
     * values first: a routine that did nothing would leave them. */
    rc_reset();
    RC_REC->h.mode = 9;
    RC_REC->h.status = 9;
    sis_recctl(RC_REC, 0, script);
    check(RC_REC->script_src == SIS_OFF(script), "sub0 plants the script");
    check(RC_REC->h.mode == 3, "sub0 sets mode 3");
    check(RC_REC->h.status == 1, "sub0 wakes");

    /* A NULL SCRIPT STORES ZERO, not SIS_OFF(NULL), which on a host
     * would subtract the image base from nothing. */
    rc_reset();
    RC_REC->script_src = 0x1234u;
    sis_recctl(RC_REC, 0, NULL);
    check(RC_REC->script_src == 0u, "sub0 null clears the script");
    check(RC_REC->h.mode == 3 && RC_REC->h.status == 1, "sub0 null wakes");

    /* THE SUB-OP IS A BYTE. $12F48 reads `move.b (0xb,SP)` and sign
     * extends, so $100 has a low byte of 0 and PLANTS while $1FF has -1
     * and returns.
     *
     * $100 IS THE ONE WITH TEETH, measured: replacing the narrowing with
     * `(int)sub` fails that check and NOT the $1FF one, because 511
     * matches no arm either and returning is the right answer for the
     * wrong reason. The pair is kept because the two arms differ, but
     * only the first can condemn the cast. */
    rc_reset();
    sis_recctl(RC_REC, 0x100, script);
    check(RC_REC->script_src == SIS_OFF(script) && RC_REC->h.status == 1,
          "sub $100 plants on the low byte");
    rc_reset();
    RC_REC->h.status = 9;
    RC_REC->h.mode = 9;
    sis_recctl(RC_REC, 0x1FF, script);
    check(RC_REC->h.status == 9 && RC_REC->h.mode == 9 &&
              RC_REC->script_src == 0u,
          "sub $1FF returns on the low byte");

    /* A NEGATIVE SUB-OP RETURNS, and the record it was handed is left
     * exactly as it was. */
    rc_reset();
    RC_REC->h.status = 1;
    RC_REC->h.mode = 2;
    RC_REC->script_src = 0x1234u;
    sis_recctl(RC_REC, -1, NULL);
    check(RC_REC->h.status == 1 && RC_REC->h.mode == 2 &&
              RC_REC->script_src == 0x1234u,
          "sub -1 changes nothing");

    /* SUB 1 IDLES THE RECORD and clears a request that names it. The
     * cell holds the record's own address, which is the one number
     * sis_recctl still needs: sis_pubreq wrote SIS_OFF(slot) there. */
    rc_reset();
    RC_REC->h.status = 1;
    RC_REC->h.mode = 1;
    at_put32(SIS_DRAW_REC_ADDR, SIS_OFF(RC_REC));
    at_put32(SIS_DRAWN_FRAME_ADDR, 0x5555u);
    sis_recctl(RC_REC, 1, NULL);
    check(at_u32(SIS_DRAW_REC_ADDR) == 0u, "sub1 clears its own request");
    check(at_u32(SIS_DRAWN_FRAME_ADDR) == 0u, "sub1 clears the drawn frame");
    check(RC_REC->h.status == 0 && RC_REC->h.mode == 0, "sub1 idles");

    /* A REQUEST NAMING ANOTHER RECORD IS LEFT ALONE, which is what makes
     * the comparison above worth making. Record 1 of the same array is
     * a real other address rather than an invented one. */
    rc_reset();
    RC_REC->h.status = 1;
    at_put32(SIS_DRAW_REC_ADDR, SIS_OFF(RC_REC + 1));
    at_put32(SIS_DRAWN_FRAME_ADDR, 0x5555u);
    sis_recctl(RC_REC, 1, NULL);
    check(at_u32(SIS_DRAW_REC_ADDR) == SIS_OFF(RC_REC + 1),
          "sub1 keeps another record's request");
    check(at_u32(SIS_DRAWN_FRAME_ADDR) == 0x5555u, "sub1 keeps the drawn frame");

    /* THE COUNTER DROPS FOR FLAVOR 6 ONLY. Both arms are checked: the
     * old vectors only ever passed 6, so a port that decremented
     * unconditionally would have passed. */
    rc_reset();
    RC_REC->flavor = 6;
    RC_REC->flag1e = 1;         /* exempt, so only the counter moves */
    *SIS_AT(SIS_RECCOUNT_ADDR) = 5;
    sis_recctl(RC_REC, 1, NULL);
    check(*SIS_AT(SIS_RECCOUNT_ADDR) == 4, "sub1 flavor 6 drops the count");
    rc_reset();
    RC_REC->flavor = 3;
    RC_REC->flag1e = 1;
    *SIS_AT(SIS_RECCOUNT_ADDR) = 5;
    sis_recctl(RC_REC, 1, NULL);
    check(*SIS_AT(SIS_RECCOUNT_ADDR) == 5, "sub1 flavor 3 keeps the count");

    /* UNQUEUE UNLESS EXEMPT. flag1e of exactly 1 skips it; anything else
     * takes it, and sis_unqueue zeroes the matched record's type byte
     * and closes the gap in the queue. */
    rc_reset();
    RC_REC->flavor = 6;
    RC_REC->h.index = 2;
    RC_REC->flag1e = 1;
    rc_enqueue(7);
    sis_recctl(RC_REC, 1, NULL);
    check(rc_queue()[0] == 7 && rc_entry()->type == 6, "sub1 exempt stays");
    rc_reset();
    RC_REC->flavor = 6;
    RC_REC->h.index = 2;
    RC_REC->flag1e = 0;
    rc_enqueue(7);
    sis_recctl(RC_REC, 1, NULL);
    check(rc_entry()->type == 0, "sub1 unqueues the entry");
    check(rc_queue()[0] == 0xFF, "sub1 closes the queue gap");

    /* EVERY OTHER SUB-OP DOES NOTHING. */
    rc_reset();
    RC_REC->h.status = 1;
    RC_REC->h.mode = 2;
    sis_recctl(RC_REC, 5, NULL);
    check(RC_REC->h.status == 1 && RC_REC->h.mode == 2, "sub5 changes nothing");
}

/* ----------------------------------------------------------------
 * The script data, dereferenced.
 */

/* Every root the tables name: the live entries of the six level lists
 * plus the sixteen sub-table pointers. */
static void run_script_tables(void)
{
    static const unsigned int want[SIS_SCRIPT_LEVELS] = {13, 9, 4, 12, 5, 23};
    unsigned int lv;
    unsigned int live = 0;
    unsigned int nulls = 0;
    unsigned int outside = 0;
    int counts_ok = 1;

    for (lv = 0; lv < SIS_SCRIPT_LEVELS; lv++) {
        const struct sis_script_entry *e;
        unsigned int n = 0;

        for (e = sis_script_levels[lv]; e->lo != SIS_SCRIPT_END; e++) {
            n++;
            if (e->script == NULL) {
                nulls++;
            } else {
                live++;
                if (scr_off(e->script) >= SCR_BYTES)
                    outside++;
            }
            if (n > 64u)        /* a missing terminator must not hang */
                break;
        }
        if (n != want[lv])
            counts_ok = 0;
    }
    check(counts_ok, "tab level counts");
    /* 65 live level scripts and one null, which is the level 4 entry
     * that takes the random arm. */
    check(live == 65u, "tab live entries");
    check(nulls == 1u, "tab one null");
    check(outside == 0u, "tab scripts in range");

    {
        unsigned int s;
        unsigned int j;
        unsigned int bad = 0;

        for (s = 0; s < SIS_SCRIPT_SUBTABS; s++)
            for (j = 0; j < SIS_SCRIPT_SUBTAB_LEN; j++)
                if (scr_off(sis_script_subtabs[s][j]) >= SCR_BYTES)
                    bad++;
        check(bad == 0u, "tab subtabs in range");
    }
}

/* WALK THE WHOLE REGION AS INSTRUCTIONS. The operand counts come from
 * scr_nops above, not from the generator, so this disagrees with a
 * mis-emitted stream rather than agreeing with it. Three things have to
 * hold at once and only a correct stream makes them: every opcode is one
 * of the nineteen, the walk lands EXACTLY on the end, and the count is
 * the 376 instructions the generator reports.
 *
 * A wrong SPAWN length is what this really catches. 43 of the 83 take
 * the long form and nothing in the data marks which, so a decoder that
 * reads the flag as a boolean desynchronizes and never reaches 2740. */
static void run_script_walk(void)
{
    uint32_t off = 0;
    unsigned int insns = 0;
    unsigned int spawns = 0;
    unsigned int pubs = 0;
    unsigned int bad_op = 0;
    uint8_t *starts = calloc(SCR_BYTES, 1u);

    if (starts == NULL) {
        printf("FAIL no memory for the instruction-start map\n");
        failures++;
        return;
    }

    while (off < SCR_BYTES) {
        int pub;
        uint32_t len;

        if (scr_is_reloc(off)) {
            /* Should never happen: a relocating long is always an
             * operand, so the walk steps over it inside an instruction.
             * Reaching one as an opcode means the lengths are wrong. */
            bad_op++;
            break;
        }
        starts[off] = 1;
        if (scr_word(off) == SCR_SPAWN_OP)
            spawns++;
        len = scr_len(off, &pub);
        if (len == 0) {
            printf("    walk stopped at +%u on opcode $%04X\n",
                   (unsigned int)off, scr_word(off));
            bad_op++;
            break;
        }
        pubs += (unsigned int)pub;
        insns++;
        off += len;
        if (insns > 2000u)
            break;
    }

    check(bad_op == 0u, "walk opcodes valid");
    check(off == SCR_BYTES, "walk lands on the end");
    check(insns == 376u, "walk instruction count");
    check(spawns == 83u, "walk spawn count");
    check(pubs == 43u, "walk extended spawns");

    /* EVERY ROOT IS AN INSTRUCTION BOUNDARY, and so is every internal
     * jump. The roots come from the tables and the three jumps are
     * pointers the linker resolved; the boundary set comes from the walk
     * above. Nothing here restates the generator: a table entry or a
     * relocation pointing one word off lands mid-operand and fails. */
    {
        unsigned int lv;
        unsigned int off_root = 0;

        for (lv = 0; lv < SIS_SCRIPT_LEVELS; lv++) {
            const struct sis_script_entry *e;
            unsigned int n = 0;

            for (e = sis_script_levels[lv]; e->lo != SIS_SCRIPT_END; e++) {
                uint32_t o = scr_off(e->script);

                if (e->script != NULL && (o >= SCR_BYTES || !starts[o]))
                    off_root++;
                if (++n > 64u)
                    break;
            }
        }
        check(off_root == 0u, "roots are boundaries");
    }
    {
        unsigned int s;
        unsigned int j;
        unsigned int bad = 0;

        for (s = 0; s < SIS_SCRIPT_SUBTABS; s++)
            for (j = 0; j < SIS_SCRIPT_SUBTAB_LEN; j++) {
                uint32_t o = scr_off(sis_script_subtabs[s][j]);

                if (o >= SCR_BYTES || !starts[o])
                    bad++;
            }
        check(bad == 0u, "subtab roots are boundaries");
    }
    {
        uint32_t a = scr_off(sis_scripts.t0);
        uint32_t b = scr_off(sis_scripts.t1);
        uint32_t c = scr_off(sis_scripts.t2);

        check(a < SCR_BYTES && starts[a], "jump t0 is a boundary");
        check(b < SCR_BYTES && starts[b], "jump t1 is a boundary");
        check(c < SCR_BYTES && starts[c], "jump t2 is a boundary");
    }

    free(starts);
}

/* The port's three named entry points land on instructions too, and one
 * of them carries the only claim we make about WHICH instruction:
 * sis_plantrec plants sis_script_plant into a record, so it has to be a
 * SPAWN or the record wakes up mid-operand. */
static void run_script_ports(void)
{
    check(scr_word(scr_off(sis_script_plant)) == SCR_SPAWN_OP,
          "port plant is a spawn");
    check(scr_off(sis_script_scr0b) < SCR_BYTES, "port scr0b in range");
    check(scr_off(sis_script_scr0d) < SCR_BYTES, "port scr0d in range");
}

/* $1599A, which takes NO ARGUMENT: it loads #$1EFFE itself and answers
 * from the two records that table names. So there is nothing to stage
 * but the two table longs and the two status bytes, and the four cases
 * below are the whole of the function: the LAST clear record wins, and
 * -1 when neither is clear.
 *
 * THIS REPLACES test_setup.c's v0-v3, which staged a table at $3620 and
 * passed its address in a context. Those cases could not survive the
 * context going away: with the table at its real $1EFFE and the records
 * at $4009A4, both lie far outside that file's deliberate $8000 image,
 * so every access there runs off the end. This file already spans the
 * map, which is why the cases belong here and not there.
 *
 * NAME THE EDIT THAT MAKES THEM FAIL: return on the first clear record
 * instead of the last (t0 and t2 fail), walk one entry instead of two
 * (t0), read a field other than +$18 (all four), or answer 0 rather
 * than -1 on a full table (t3). */
#define T2_R0 SIS_MARBREC_ADDR
#define T2_R1 (SIS_MARBREC_ADDR + SIS_MARBLE_STRIDE)

static void stage_t2(uint8_t s0, uint8_t s1)
{
    struct sis_marble_rec *r0 = SIS_AS(struct sis_marble_rec, T2_R0);
    struct sis_marble_rec *r1 = SIS_AS(struct sis_marble_rec, T2_R1);

    at_put32(SIS_EXTAB_T2_ADDR, T2_R0);
    at_put32(SIS_EXTAB_T2_ADDR + 4u, T2_R1);
    r0->h.status = s0;
    r1->h.status = s1;
}

static void run_steeliefree(void)
{
    /* BOTH CLEAR: the second, because a later clear entry overwrites an
     * earlier one rather than returning at the first. */
    stage_t2(0, 0);
    check(sis_steeliefree() == (int32_t)T2_R1, "t0 both clear, second");

    /* ONLY THE FIRST. */
    stage_t2(0, 1);
    check(sis_steeliefree() == (int32_t)T2_R0, "t1 first clear, first");

    /* ONLY THE SECOND. */
    stage_t2(1, 0);
    check(sis_steeliefree() == (int32_t)T2_R1, "t2 second clear, second");

    /* NEITHER: a full table answers -1, which is what stops the
     * placer's planting loop. */
    stage_t2(1, 1);
    check(sis_steeliefree() == -1, "t3 none clear, -1");
}

int main(void)
{
    uint8_t *image = calloc(RC_IMAGE_END, 1u);

    if (image == NULL) {
        printf("FAIL no memory for the host image\n");
        return 1;
    }
    sis_host_image = image;

    run_recctl();
    run_steeliefree();
    run_script_tables();
    run_script_walk();
    run_script_ports();

    sis_host_image = NULL;
    free(image);

    if (failures == 0)
        printf("all spawn tests pass\n");
    else
        printf("%d spawn checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
