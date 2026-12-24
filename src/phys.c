/* Marble physics and scroll core: quantize, publish, ground
 * query, height walker, direction init, and scroll tracker.
 * Slot words read big-endian so the host test and the 68010
 * agree; shifts on signed shorts round the 68010 way, which
 * gcc matches. The walker threads table state exactly like the
 * ROM: step rows of three shorts, word-granular scroll sums,
 * and byte-granular cache strides. */
#include <stddef.h>

#include "level.h"
#include "phys.h"
#include "cpuops.h"
#include "records.h"
#include "romdata.h"

#include "membus.h"
#include "interp.h"
#include "memmap.h"

/* Thin wrappers over src/membus.h, matching the moves in t6g,
 * dchain, slots, respawn, script, bios, text and tile: the byte
 * assembly used to opt this TU out of SIS_NATIVE_MEMBUS at every
 * one of its 43 call sites. Names stay so the diff stays
 * reviewable.
 *
 * The POINTER forms, as slots.c and tile.c use, because everything
 * here holds a pointer rather than a base and an offset - a record,
 * a slot, a cursor - so the pointer form is what audits the true
 * address. The base-plus-offset forms would have inspected the
 * small offset instead. */
static inline uint16_t p_be16(const uint8_t *p)
{
    return rd_be16(p);
}

static int16_t p_s16(const uint8_t *p)
{
    return (int16_t)p_be16(p);
}

static inline uint32_t p_be32(const uint8_t *p)
{
    return rd_be32(p);
}

/* `slot_put16` AND `slot_s32` BOTH STOOD HERE and both lost their last
 * caller. Every write sis_sight and sis_gate made through the first -
 * the +$1C visibility byte and the emit triples - is a named field now,
 * and the second went with sis_scroll, the last routine in this file
 * that took a bare byte pointer. */

/* `sis_quantize`, `sis_walk`, `sis_publish` AND `sis_ground` STOOD HERE
 * AND ALL FOUR WERE DUPLICATE PORTS, retired with sis_scroll because
 * they are the same chain. The ROM routines are $1BB50, $1CABA, $1BAB2
 * and $1CC62, and every one of them is already ported in
 * src/respawn.c - sis_pubsplit, sis_rcaba, sis_rbab2 and sis_rground -
 * where they are substituted, cycle-measured and watched on the board.
 *
 * sis_rbab2's OWN HEADER NAMES THE DEFECT, and it was written before
 * anyone noticed the second port: "Fusing the quantize in here - which
 * this port did, as a private copy of $1BB50 - would have made that
 * comparison read our own arithmetic instead of the shared cells the
 * ROM compares." That is sis_publish exactly. $1BAB2 writes pub_x,
 * pub_y and pub_norm into the display block and CALLS $1BB50; the
 * retired pair did the quantize inline on a `struct sis_pstate`, so the
 * tile comparison that decides whether $1CABA runs was made against a
 * caller's struct instead of $400696/$400698.
 *
 * THE WHOLE CHAIN RAN ON A PRIVATE ADDRESS SPACE. $1CABA reads the
 * level record through $400474 and writes four height words into
 * sis_cells; $1CC62 reads those four back and the slope and sub pair
 * out of the display block. The retired versions took all of it as
 * `struct sis_wtables` - eleven table bases and a `bound` - and kept
 * the heights in `st->cache`, a sixteen-word array with no address at
 * all. phys.h's note on `bound` recorded the consequence: three
 * fixtures spelled one ROM quantity three ways, 40 decimal, 0 and $40,
 * each self-consistent against its own staged terrain and none of them
 * the board's.
 *
 * ONE PRODUCTION CALLER held the four of them up - sis_setup, three
 * lines of it - and it now calls the substituted set. */

/* $25B40: seed the windrose. Clear the selector, then fill the x
 * and y component arrays from the two ROM tables and zero the z -
 * eight words each, so the rose starts flat and $1771E's rotation
 * tilts it.
 *
 * THE SIGN EXTENSION IS THE PART A PORT DROPS. Each table byte has
 * to arrive NEGATIVE before the shift, not after: an entry with bit
 * 4 set is a negative component, and shifting an unsigned byte left
 * eleven loses that. slots.h's header flagged it and the cast chain
 * below is what keeps it. */
void sis_windrose(struct sis_player_rec *slot, const int8_t *d4,
                  const int8_t *d5)
{
    int i;

    slot->rose_sel = 0;
    for (i = 0; i < 8; ++i) {
        int16_t a = (int16_t)((int16_t)d4[i] << 11);
        int16_t b = (int16_t)((int16_t)d5[i] << 11);
        slot->rose[SIS_ROSE_X][i] = (uint16_t)a;
        slot->rose[SIS_ROSE_Y][i] = (uint16_t)b;
        slot->rose[SIS_ROSE_Z][i] = 0;
    }
}

/* `sis_scroll` STOOD HERE AND WAS A FIFTH DUPLICATE PORT. $1B9CC is
 * sis_rscroll in src/respawn.c - substituted, cycle-measured, carried
 * by cycles_planted.rhai and routines.rhai, and watched on the board
 * through diff_2591a - and this was the same routine written a second
 * time against the same disassembly. Instruction for instruction the
 * two agreed on the history shift at +$1E/+$22/+$26, the velocity long
 * at +$0 against $4000, the $88 and $54 biases and the >>1 average.
 * They disagreed on the one field that decides whether the speed bonus
 * fires at all.
 *
 * THE CLASS BYTE IS AT +$58, not +$16: $1B9FE is `move.b (0x58,A2),D2b`
 * and the three compares that follow it are $2F, $30 and $31 - the ids
 * sis_scroll_rec spells `cls`. +$16 is the LOW HALF OF `ground`, the
 * long at +$14 whose HIGH word this same routine reads two instructions
 * earlier as the height. So the retired port asked a height for a class
 * id, matched $2F/$30/$31 against sub-tile height bits, and added its
 * two-unit speed bonus on that. Nothing caught it: tests/test_phys.c
 * staged `slot[0x16] = '/'` to reach the branch, which is a fixture
 * written from the port confirming the port, and coverage.py listed
 * sis_scroll in UNTAGGED_OK, so the duplicate check saw one claimant
 * for $1B9CC and stayed quiet. The fourth time that ratchet has hidden
 * a second port of a routine we already had.
 *
 * ITS OTHER FOUR INPUTS WERE THE CALLER'S, where the ROM reads cells.
 * $1B9D8 loads A3 with $400690 and never lets go: the odd-x test is
 * `btst.b #0x0,(0x1,A3)` on $400691, and both halves of the projection
 * come from (A3) and $400692. The height reference is `move.w
 * (0x0040097e).l,D2w`, not an argument, and the flag clear writes
 * $400698 and $400696. sis_scroll took `st`, `ref` and `t` in their
 * place - a pstate, a scroll_ref and a table block - which is three
 * more ways for a caller to supply a value the routine is supposed to
 * fetch. sis_rscroll reads all four where the ROM reads them. */

/* Sight-image readers (same big-endian layout as the p_ set). */

/* `sight_u16` STOOD HERE and lost its last caller when the extent
 * walk became a struct: every word it read is a named field now, read
 * through rd_be16 like every other record field in the tree. */
static uint32_t sight_u32(const uint8_t *p)
{
    return p_be32(p);
}

/* THE ENTRY IS A STRUCT, which is the point of this signature. It took
 * `uint8_t **` and advanced by a literal 6, so every caller was doing
 * the ROM's `addq.l #6,A0` by hand and nothing connected it to the
 * five-entry runs the records declare. The three words are value, row
 * and height - records.h's struct sis_sight_entry - and a cursor over
 * that array is what Atari's source had. */
static void emit3(struct sis_sight_entry **cur, uint16_t a, uint16_t b,
                  uint16_t c)
{
    uint8_t *p = (uint8_t *)*cur;

    /* Three consecutive WORDS, not six loose bytes, which is why
     * this maps onto the membus form at all. */
    wr_be16(p, a);
    wr_be16(p + 2, b);
    wr_be16(p + 4, c);
    /* ONE ENTRY, not six bytes: the advance is the array's stride now,
     * so the literal the ROM spells as `addq.l #6` is `+ 1` here and
     * cannot drift from sizeof the entry. */
    *cur = *cur + 1;
}

/* `sis_height` STOOD HERE AND WAS A SECOND PORT OF $177F8, which
 * src/slots.c already had as sis_177f8 - the FOURTH time this repo has
 * carried one routine twice, after sis_1281c beside sis_gate,
 * sis_hitbox beside sis_extents and sis_25b40 beside sis_windrose. It
 * is retired the way those three were, and sis_sight below calls the
 * survivor.
 *
 * THE TWO HAD DRIFTED, exactly as the sis_hitbox note warned they do,
 * and the ROM settles every difference against this one:
 *
 *   - THE BIAS. $17818 adds the LONG at sis_probebias to the direction
 *     and $17822 adds its LOW WORD to the row - one cell read twice.
 *     This port took the long as a `parity` PARAMETER and the row half
 *     from `s98a`, a context field wired to 0 everywhere, so on every
 *     row where sis_sight set the parity to 1 the ROM biased BOTH and
 *     this biased only the direction. boardsight.c flagged the field
 *     "UNCONFIRMED: ROM reads ($40098A); unread here" and was right.
 *   - THE TILE MASK. $178E8 and $17918 are `andi.w #0x7f`; this port
 *     had `v & 0xFF7F` on both, which keeps the $F000 nibble the test
 *     above it just matched on.
 *   - THE CORNER BASE. $1789C is `movea.l (A0),A1`, the level record
 *     dereferenced, where this port added `terrain` - wired to 0, with
 *     its own note calling the ROM's longs "already complete".
 *
 * SO IT WAS NOT A ONE-BYTE DIFFERENCE and the collapse is the only
 * thing that could have found that. sis_177f8 reads all eleven of its
 * addresses out of the map and is the substituted entry, so Atari's
 * own callers have been getting the faithful one all along; only OUR
 * sight scan reached this. */

/* $264AA's own two state cells, both ROM immediates in its prologue:
 * $264BA loads the cursor's address into A3 and $264C0 stores the
 * parity cell's address into the frame. Neither has a map cell. */
#define SIS_SIGHT_CUR_ADDR 0x40074Eu
#define SIS_SIGHT_PARITY_ADDR 0x400988u

/* `struct sis_sstate *st` STOOD HERE AND WAS A PORT INVENTION TWICE
 * OVER, which is why it is a local now and not a parameter.
 *
 * ITS `cur` FIELD WAS WRITE-ONLY. Nothing in this file ever read it:
 * the working pointer is the `cur` local below and the cell at $40074E
 * takes it through SIS_OFF, so the field recorded a value no code
 * consulted. Three callers set it to NULL and one copied it.
 *
 * AND NO CALLER NEEDS TO CARRY THE PARITY. The ROM has no such object
 * - $264C0 puts $400988's address in the frame and works through it -
 * and the carried value is never read on either side, because both
 * recompute `(l6 ^ r) & 1` at the top of the row ($26902, and the
 * assignment below) before any use. A fresh local and a carried cell
 * are therefore indistinguishable to the game, which is what makes
 * dropping the parameter a no-op rather than a change.
 *
 * STILL WRITE-THROUGH, AND THAT IS DELIBERATE. Both stores to the
 * cells stay, because $19E42's row proved they belong in RAM. What
 * does NOT happen is a read back: seeding the parity from $400988 at
 * entry was tried and rejected, and the note at the store below has
 * the reason - a cell the port only writes cannot confound a probe
 * through it, and one it reads can. */
/* THE BARE `uint8_t *slot` IS GONE, and `kind` is what made it
 * removable: it is not a mode, it is the TYPE TAG for the record the
 * caller handed over, and each value names exactly one record kind.
 *
 *   kind 0   a PLAYER record   - sis_gate's primary, from sis_setup
 *                                and w121b8
 *   kind 1   a MARBLE record   - sis_gate's non-primary, from sis_158f6
 *   kind 2   an ACTOR record   - sis_150d0
 *   kind 3   a type-$0F record - sis_19e42, which also passes it in the
 *                                second parameter because the ROM takes
 *                                that one in A1
 *
 * So the shared head is the parameter and each arm casts to its own
 * record ONCE, under the tag that justifies it. That matters here
 * beyond tidiness: +$58 is `cls` in a player record and `seq_cur` in
 * an actor record, and this routine reads BOTH - which is exactly the
 * kind of collision a byte pointer cannot show you and a cast under a
 * tag can. */
void sis_sight(struct sis_rec_head *hd, int kind,
               struct sis_f0f_rec *f0f, const struct sis_sight *t)
{
    /* THE TWO VIEWS EVERY KIND UNDER 3 AGREES ON. records.h asserts
     * sis_scroll_rec against both the marble and the player record at
     * +$1C, +$1E and +$58, which is the whole of what the kind-0 guard
     * and the kind-under-2 block reach past the head. */
    struct sis_scroll_rec *sc = (struct sis_scroll_rec *)hd;
    int parity = 0;
    struct sis_sight_entry *cur;
    int count;
    int s7base;
    int16_t s8;
    int16_t local_c;
    int32_t sx;
    int32_t sy;
    uint16_t u4;
    uint16_t u5;
    uint16_t u13;
    const int8_t *rowtbl;
    int r;
    uint16_t l1e = 0;

    /* THE THREE RUNS ARE NAMED FIELDS, one per record kind, and `kind`
     * is the discriminator that says which record the caller handed
     * over. The ROM picks the same three at $264D0, $264E0 and
     * $264E8 - `lea (0x38,A2)`, `lea (0x2c,A4)` and `lea (0x26,A1)` -
     * and every one of them is a `struct sis_sight_entry` array that
     * records.h declares and asserts:
     *
     *   kind < 2   a player or marble record's sight[5] at +$38
     *   kind == 2  an actor record's sight[5] at +$2C
     *   kind > 2   a type-$0F record's sight[3] at +$26
     *
     * The casts stay because the parameter is still a byte pointer -
     * four record kinds reach here and only the shared head is common -
     * but the OFFSET is the field's now, so a run cannot be entered at
     * the wrong place or walked past its end without the struct saying
     * so. */
    /* THE RUN AND ITS LENGTH IN ONE BRANCH, which `count = kind > 2 ?
     * 3 : 5` on its own line used to separate - and clang-tidy caught
     * that the moment these became arrays: "Access of the field
     * 'sight' at index 3, while it holds only 3 elements". The bound
     * was always right, because the same `kind` picked both, but an
     * analyser could not see the pairing across two statements and
     * neither could a reader. They are one fact. */
    if (kind == 0) {
        cur = ((struct sis_player_rec *)hd)->sight;
        count = 5;
    } else if (kind == 1) {
        cur = ((struct sis_marble_rec *)hd)->sight;
        count = 5;
    } else if (kind == 2) {
        cur = ((struct sis_actor_rec *)hd)->sight;
        count = 5;
    } else {
        cur = f0f->sight;
        count = 3;
    }
    /* THE CURSOR IS A RAM CELL, not a register: $264BA loads $40074E
     * into A3 and $264D4, $264E4 and $264EC each store the chosen
     * destination through it. Holding it only in a local left those
     * four bytes unwritten, which is half of what a planted $19E42
     * disagreed with the ROM about. */
    at_put32(SIS_SIGHT_CUR_ADDR, SIS_OFF(cur));
    /* NOT SEEDED FROM THE CELL, and that was tried. Reading $400988
     * into parity at entry is arguably the faithful thing - the ROM
     * has no local, $264C0 puts that cell's address in the frame and
     * nothing initialises it - but it closed nothing, and it makes the
     * cell an INPUT, which cost a diagnosis: probing the write sequence
     * by writing marker values into it then fed those markers back as
     * the next call's parity, and the row window moved between runs
     * because of it. A cell the port only ever writes cannot confound a
     * probe through it; one it reads can. */
    /* ONE WORD PER ENTRY, STEPPING SIX, and the ROM says so at $264F6:
     * `clr.w (A0)` then `addq.l #6,A0`. emit3(&cur, 0, 0, 0) cleared
     * all THREE words of each triple, which wrote the 2nd and 3rd of
     * each - bytes the ROM never touches, and what a planted $19E42
     * disagreed with it about.
     *
     * THROUGH A COPY, AND `cur` STAYS AT THE RUN BASE. The note here
     * used to say the opposite - "the ROM's zero loop leaves A0 past
     * the run too, and the emits below continue from there" - and
     * called it checked rather than assumed. It was neither: the ROM
     * keeps its cursor in the CELL and the clear loop walks a REGISTER
     * COPY of it.
     *
     *   $264D4  move.l A0,(A3)   ; the cell takes the run base
     *   $264F0  movea.l (A3),A0  ; A0 is a COPY
     *   $264F6  clr.w (A0) / addq.l #6,A0
     *
     * and every emit then re-reads the cell - `move.l (A3),D0` with
     * `addq.l #0x2,(A3)` per word - so the emits start AT THE BASE and
     * overwrite the words the clear just zeroed. diff_264aa.rhai
     * measures exactly that on the board: for kind 0 mode 1 the ROM
     * writes triples 0 through 3 and leaves the fifth poisoned, with
     * the cursor ending at base + 24.
     *
     * ADVANCING `cur` HERE COST A CRASH. It left the emits starting
     * thirty bytes past a kind-2 run, so a three-emit scan wrote
     * slot+$4A through slot+$7D - way_head, target and seq_cur - and
     * sis_extents' type-4 arm then dereferenced the clobbered seq_cur
     * at $1B1E4/$1B1E8 and took an address error in attract.
     *
     * AND THE EVIDENCE THAT REVERTED IT WAS THE WRONG EVIDENCE. The
     * old note says zeroing through a copy "took every emit row in
     * test_sight to zero" - which is true, and which only means the
     * fixture's rows were staged against a port that read the heights
     * wrongly. A host fixture cannot adjudicate this; the board can,
     * and does. */
    for (r = 0; r < count; ++r) {
        cur[r].value = 0;
    }
    if (kind == 0) {
        /* A PLAYER RECORD, and its own fields: `cls` at +$58 is the
         * class byte sis_gate and $160F6 both read, and the byte after
         * it is the one this guard pairs with it. */
        const struct sis_player_rec *p =
            (const struct sis_player_rec *)hd;
        uint8_t mode = hd->mode;

        if (p->cls != 0 && p->unk_59 != 0xFF &&
            p->cls != 0x0A && mode != 9 && mode != 0x0B &&
            mode != 0x0A) {
            wr_be16(sc->unk_1C, 0);
            return;
        }
        if (mode == 4 || mode == 6 || mode == 0x0A) {
            return;
        }
    }
    if (kind < 2) {
        /* THE PACKED SCREEN PAIR, which is hist[0] - $1BA6A packs d4
         * into the high word and d2 into the low, and sis_rscroll
         * writes the same long. Both kinds under 2 place it here, which
         * is what sis_scroll_rec asserts. */
        uint8_t mode = hd->mode;
        int32_t pair = (int32_t)rd_be32(sc->hist[0]);

        local_c = (int16_t)((uint32_t)pair & 0xFFFFu);
        s8 = (int16_t)(pair >> 16);
        count = 3;
        s7base = 0x0E;
        if (kind == 0 &&
            (mode == 1 || mode == 2 || mode == 5 || mode == 9)) {
            count = 5;
            s7base = 0x20;
        }
    } else if (kind == 2) {
        /* AN ACTOR RECORD, and +$58 is its `seq_cur` - the SAME OFFSET
         * the kind-0 guard above reads as a player's `cls`. Two record
         * kinds, two fields, one displacement; the tag is what tells
         * them apart and a byte pointer never could. */
        const struct sis_actor_rec *a =
            (const struct sis_actor_rec *)hd;
        uint32_t ref = rd_be32(a->seq_cur);
        const uint8_t *pc = SIS_AT(at_u32(ref));

        count = 3;
        if (pc[2] > 2) {
            count = 5;
        }
        s7base = (int16_t)((int8_t)pc[3] << 3);
        /* +$28 and +$2A are the two words of the actor's clear_28. */
        s8 = (int16_t)((int16_t)rd_be16(a->clear_28) +
                       (int16_t)(int8_t)*pc);
        local_c = (int16_t)((int16_t)rd_be16(a->clear_28 + 2) +
                            (int16_t)(int8_t)pc[1]);
    } else {
        count = 3;
        s7base = 0x10;
        /* The type-$0F record's publish pack at +$20, both halves. */
        s8 = (int16_t)((int16_t)rd_be16(f0f->order) + 3);
        local_c = (int16_t)((int16_t)rd_be16(f0f->order + 2) - 8);
    }
    sx = (int32_t)hd->pos_x.all;
    sy = (int32_t)hd->pos_y.all;
    {
        int s7 = (int)local_c + s7base;
        int32_t x19 = sx >> 19;
        int32_t y19 = sy >> 19;
        int32_t xysum =
            (int32_t)((uint32_t)sx + (uint32_t)sy) >> 19;

        u4 = (uint16_t)((int16_t)x19 + (int16_t)y19 - 0x15);
        u5 = (uint16_t)((int16_t)xysum - 0x15);
        u13 = (uint16_t)((uint16_t)s8 >> 3);
        if (kind == 2) {
            u13 = (uint16_t)(u13 + (count == 3 ? 1 : 2));
        }
        /* WHICH OF THE THREE RUNS: off the diagonal first, then on
         * parity, the order $26672's compare and $26690's btst take
         * them in. One table and an index, where the port had three
         * addresses. */
        {
            unsigned run = 0u;

            if (u4 != u5) {
                run = 2u;
            } else if (((u4 ^ u13) & 1u) != 0) {
                run = 1u;
            }
            rowtbl = (const int8_t *)SIS_AT(t->steps +
                                            run * SIS_SIGHT_STEP_RUN);
        }
        if (count == 3) {
            ++rowtbl;
            u13 = (uint16_t)(u13 - 1);
        } else {
            u13 = (uint16_t)(u13 - 2);
        }
        if ((int16_t)u13 < 0) {
            count += (int16_t)u13;
            rowtbl += -(int16_t)u13;
            u13 = 0;
        } else if ((int16_t)u13 + count > 0x24) {
            count = 0x24 - (int16_t)u13;
        }
        {
            /* THE ROW TABLE IS THE LEVEL HEADER'S, AND BOTH HALVES OF
             * ITS ADDRESS WERE WIRED TO ZERO. $266DC through $266FA
             * builds it as
             *
             *   w($40045C) + (($400474) + $2E + idx * 4) - 4
             *
             * which is the level header plus $2A once the subq folds
             * in, and the two cells are `lvl` and `var45c` - context
             * fields boardsight.c set to 0 because their writers were
             * declined. With both at zero this walked `mem + $2A`,
             * reading whatever sits near address 0 as a row table. */
            const uint8_t *mrow =
                SIS_AT(at_u32(SIS_LVLREC_ADDR) +
                       at_u16(SIS_RAM_45C_ADDR) + 0x2Au +
                       (uint16_t)(u13 << 2));
            int16_t s19;

            r = (int16_t)u13;
            for (;;) {
                uint16_t l6;
                uint32_t mlong;

                if ((int16_t)(u13 + (uint16_t)count) <= (int16_t)r) {
                    if (kind < 2 &&
                        (l1e == (uint16_t)((1u << count) - 1u) ||
                         (kind == 0 && count == 5 &&
                          (l1e & 0x0Eu) == 0x0Eu))) {
                        wr_be16(sc->unk_1C, 0);
                    }
                    return;
                }
                l6 = (uint16_t)(u4 + (int16_t)*rowtbl);
                mrow += 4;
                if ((int16_t)l6 < 0) {
                    l6 = 0;
                }
                if (kind < 2) {
                    const uint8_t *rows =
                        SIS_AT(at_u32(t->rowdir + (uint32_t)r * 4u));
                    /* THE LEVEL WORD, READ LIVE, which `t->opt394`
                     * could only snapshot. $26776 is
                     * `move.w ($00400394).l,D0w` two instructions
                     * after the row pointer is loaded, so the ROM
                     * indexes with whatever the cell holds at that
                     * moment. boardsight.c's note already said the
                     * field was "STILL THE WRONG SHAPE" and that a
                     * stale value "reads one word past the right
                     * entry", harmless only while this interior was
                     * declined. It is not declined any more. */
                    int16_t tidx =
                        p_s16(rows +
                              (size_t)((uint32_t)at_u16(SIS_LEVEL_ADDR) *
                                       2u));

                    if (tidx != 0) {
                        /* AN ARRAY WALK, NOT POINTER ARITHMETIC. This
                         * stepped a byte pointer by a literal ten and
                         * read p + 2, p + 4, p + 6 and p + 8, which is
                         * a struct the ROM already holds - `e++` and
                         * five named fields say the same thing and
                         * cannot drift from each other. */
                        const struct sis_extent *e =
                            (const struct sis_extent *)
                            (rows + (size_t)((uint16_t)tidx * 2u));

                        for (;; e++) {
                            uint16_t col = rd_be16(e->col);
                            int16_t span;
                            uint16_t ekind;
                            int i15;

                            if (col == 0xFFFFu) {
                                break;
                            }
                            if (l6 > col) {
                                continue;
                            }
                            span = (int16_t)rd_be16(e->span);
                            if (l6 < (uint16_t)(col - span)) {
                                break;
                            }
                            ekind = rd_be16(e->kind);
                            i15 = (int)s8 + (int)rd_be16(e->rise);
                            if ((int16_t)ekind < 0 ||
                                (int16_t)ekind > 7) {
                                if (ekind == 8) {
                                    if (s7 <= i15) {
                                        goto next;
                                    }
                                } else if ((int16_t)ekind < 1) {
                                    if (ekind == 0xFFFEu) {
                                        if ((int32_t)rd_be16(e->shape) <=
                                            ((int32_t)hd->ground.all >> 16)) {
                                            goto next;
                                        }
                                        goto fallback;
                                    }
                                    if (l6 == col && u5 == col) {
                                        goto next;
                                    }
                                }
                            } else if ((int)local_c - (int)(int16_t)ekind <=
                                       i15) {
                                goto fallback;
                            } else {
                                emit3(&cur, rd_be16(e->shape),
                                      (uint16_t)((uint16_t)r << 3),
                                      (uint16_t)i15);
                                goto next;
                            }
                        }
                    }
                }
                mlong = sight_u32(mrow);
                {
                    uint16_t u11 = (uint16_t)(l6 & 7u);
                    const uint8_t *pb =
                        SIS_AT(mlong + (l6 >> 3));
                    const uint8_t *pb3 = pb;
                    uint16_t u16;

                    l6 = (uint16_t)(l6 & 0xFFF8u);
                    u11 = (uint16_t)(*pb &
                                     at_b(t->cornermask + u11));
                    if (u11 == 0) {
                        do {
                            ++pb;
                        } while (*pb == 0);
                        u11 = *pb;
                        l6 = (uint16_t)(l6 +
                                                 (uint16_t)(pb - pb3) *
                                                 8u);
                    }
                    for (u16 = 1; !(u16 & u11);
                         u16 = (uint16_t)(u16 << 1)) {
                        l6 = (uint16_t)(l6 + 1u);
                    }
                    parity = (int)((l6 ^ (uint16_t)r) & 1u);
                    /* THE PARITY IS A RAM CELL TOO - $264C0 puts
                     * $400988's address in the frame and the ROM works
                     * through it, so every change to it lands in RAM.
                     * `parity` stays the working copy; this keeps
                     * the cell in step with it.
                     *
                     * A LONG, AND THE BOARD SAID SO: written as a word
                     * first, the row still differed on three bytes -
                     * the ROM writing $400989 where ours wrote nothing
                     * and $40098B where ours put the 1. Four bytes at
                     * $400988 with the value in the last of them is a
                     * long, which is also what `int parity` is. */
                    at_put32(SIS_SIGHT_PARITY_ADDR,
                             (uint32_t)parity);
                    /* THE HEIGHT REFERENCE, READ WHERE THE ROM READS
                     * IT. $26918 is `sub.w ($0040097E).l,D7w` - the
                     * cell itself, inside the row loop - and this was
                     * `t->scroll`, a context field boardsight.c wired
                     * to 0 under its own warning: "UNCONFIRMED: ROM
                     * subtracts w($40097E); unread here."
                     *
                     * ZERO IS NOT A HARMLESS DEFAULT HERE. $40097E is
                     * the low word of the camera total at $40097C,
                     * which the level entry seeds from the header's
                     * origin at +$10 - about -$3F10, a large NEGATIVE
                     * number. Subtracting 0 instead left s19 some
                     * sixteen thousand too small, so `h` came out that
                     * much too large, `s7 + $10 < h` fired on rows the
                     * ROM passes, and every one of them emitted the
                     * $6CE0 fallback marker into the record's sight
                     * run. docs/level-format.md has the cell. */
                    s19 = (int16_t)((int16_t)l6 * 4 -
                                    (int16_t)at_u16(SIS_H97E_ADDR));
                }
                {
                    /* THE PARITY IS NOT PASSED ANY MORE. sis_177f8
                     * reads sis_probebias itself, which is what $177F8
                     * does and what the write above puts there - so
                     * the direction bias is unchanged and the ROW bias
                     * the old port dropped now applies. */
                    int16_t h = (int16_t)(sis_177f8((int32_t)l6,
                                                    (int32_t)r, 0) -
                                          s19);

                    if (s7 + 0x10 < (int)h) {
                        goto fallback;
                    }
                    /* THIS TEST IS WHERE $19E42's LAST BYTE LIVES: our
                     * side never enters the arm, where the ROM's
                     * $26972 BLT falls through on all three rows. That
                     * much is counted, not reasoned - see
                     * oracle_effects.rhai.
                     *
                     * THE ROM'S SIDE IS MEASURED. Stepping its planted
                     * call to $26600 and $26970: A1 is the record
                     * itself ($401A68), w(+$20) is $00D0 and w(+$22)
                     * $0146, giving local_c 318 and h 310, and the arm
                     * is taken all three rows.
                     *
                     * OURS IS NOT YET COMPARABLE, and that is the trap
                     * to avoid repeating. Probed values of local_c 267
                     * and h -448 were read at the effects oracle's
                     * probe 3, which counts only calls that WRITE - a
                     * different call instance in a different game
                     * state. Setting them beside the ROM's as though
                     * paired is what produced a "both operands differ"
                     * reading that the oracle contradicts: it reports
                     * only $40098B, so rec+$22 AGREES, so the packs
                     * agree, so 267 was simply measured somewhere else.
                     *
                     * THE FORMULAS ARE RIGHT either way - $265FE..
                     * $26612 is count 3, s7base $10, s8 = w(rec+$20)+3,
                     * local_c = w(rec+$22)-8, exactly the kind-3 block
                     * above.
                     *
                     * NEXT: take both operands from ONE snapshot, the
                     * way the oracle takes its writes. Anything else
                     * compares two moments. project-sisyphus-zuc7. */
                    if ((int)local_c - 0x10 <= (int)h) {
                        int16_t h2;
                        int i15;

                        /* THE TOGGLE BELONGS HERE, unconditionally, and
                         * the ROM is unambiguous: $26972's BLT is this
                         * very test, and $26976 through $2697C flip the
                         * parity through the frame pointer immediately
                         * after it, before anything else. The port had
                         * it two conditions deeper, inside the
                         * `local_c < i15` arm and past the fallback
                         * test, so on any row that took neither it
                         * never happened.
                         *
                         * AND IT FEEDS THE SECOND HEIGHT CALL. $26982
                         * computes h2 AFTER the flip, so the ROM passes
                         * the TOGGLED parity where the port passed the
                         * old one.
                         *
                         * IT DID NOT MOVE $19E42's REMAINING BYTE, and
                         * that is worth recording: this was changed
                         * expecting to close $40098B holding 1 against
                         * the ROM's 0, and the row reported the same
                         * byte on the same probes afterwards. The ROM's
                         * instruction order is what justifies this, not
                         * the probe.
                         *
                         * $2697E's `addq.w #4` raises s19 itself rather
                         * than the port's inline `s19 + 4`, which is the
                         * same arithmetic here and is spelled the ROM's
                         * way so the two read alike. */
                        parity ^= 1;
                        at_put32(SIS_SIGHT_PARITY_ADDR,
                                 (uint32_t)parity);
                        h2 = sis_177f8((int32_t)(uint32_t)(l6 + 1u),
                                       (int32_t)r, 2);
                        i15 = (int)h2 - ((int)s19 + 4);

                        if ((int)local_c < i15 ||
                            (int)local_c < (int)h) {
                            if (s7 <= i15 && s7 <= (int)h) {
                                goto fallback;
                            }
                            {
                                int16_t le = h;
                                int16_t se = (int16_t)i15;

                                /* The flip happened on entry, where the
                                 * ROM puts it - see the note above.
                                 * This arm only READS it. */
                                if (parity == 0) {
                                    le = (int16_t)i15;
                                    se = h;
                                }
                                if (se < le) {
                                    uint16_t d =
                                        (uint16_t)(le - se);

                                    emit3(&cur,
                                          (uint16_t)(at_u16(t->shape +
                                                            d * 2u) +
                                                     0x8000u),
                                          (uint16_t)((uint16_t)r << 3),
                                          (uint16_t)((int)se +
                                                     at_u16(t->rise +
                                                            d * 2u)));
                                } else {
                                    uint16_t d =
                                        (uint16_t)(se - le);

                                    emit3(&cur,
                                          at_u16(t->shape + d * 2u),
                                          (uint16_t)((uint16_t)r << 3),
                                          (uint16_t)((int)le +
                                                     at_u16(t->rise +
                                                            d * 2u)));
                                }
                            }
                        }
                    }
                    goto next;
                fallback:
                    l1e = (uint16_t)(l1e |
                                     (uint16_t)(1u << (((uint16_t)r -
                                                        u13) &
                                                       0x3Fu)));
                    emit3(&cur, 0x6CE0u,
                          (uint16_t)((uint16_t)r << 3),
                          (uint16_t)(s7 - 0x2F));
                next:
                    ++r;
                    ++rowtbl;
                }
            }
        }
    }
}

/* THE ONE SIGHT OBJECT, MOVED HERE FROM src/board.c, which is the
 * full-cartridge wiring and CANNOT BE COMPILED FOR A HOST: its static
 * initializers reach through SIS_AT, which on a host is
 * `sis_host_image + a` and not an address constant. That made the
 * object unreachable from every host test, so each one grew its own
 * mutable copy and sis_setup could not call sis_gate at all without
 * pulling in a file that does not build. The five fields below are
 * plain address macros, so this object does build either way.
 *
 * IT BELONGS WITH THE ROUTINE THAT READS IT. $1281C takes only the
 * record and reads $264AA's tables itself, so this struct is a context
 * of addresses - ours, not Atari's - and it dissolves when sis_gate
 * stops taking it and reads the tables as typed globals. Until then one
 * object beats a copy per caller.
 *
 * board.h called this "ONE OBJECT in boardsight.c". There is no
 * boardsight.c and there has not been one; the note outlived the file.
 *
 * `.mem` IS GONE: sis_sight reaches every address through SIS_AT, the
 * way $264AA's own immediates do.
 *
 * `.eabf` AND `.eac4` WERE NOT ROM ADDRESSES. $26666 loads $1EABA once
 * and the ROM adds 5 or $A to the pointer; the port folded both
 * displacements in and gave each result a name, which is how one table
 * came to look like three. `.ea6a` went too, on its own note: "never
 * read by the port". Sixteen values came off this initializer in all,
 * and four of them were a bug the wiring had described and not
 * believed - `.scroll = 0` is what made the Marble Munchers vanish from
 * attract. src/board.c carries the full account of the other twelve. */
const struct sis_sight sis_board_sight = {
    .rowdir = SIS_SIGHT_ROWDIR,
    .steps = SIS_SIGHT_STEPS,
    .cornermask = SIS_SIGHT_CORNERMASK,
    .shape = SIS_SIGHT_SHAPE,
    .rise = SIS_SIGHT_RISE
};

/* `st` WAS A PURE PASS-THROUGH HERE, forwarded to sis_sight and
 * touched by nothing in between, so it went with that routine's. */
void sis_gate(struct sis_rec_head *hd, int primary,
              const struct sis_sight *t)
{
    /* THE SAME TWO VIEWS sis_sight takes, and for the same reason:
     * +$1C and the scroll pair at +$1E are where sis_scroll_rec
     * asserts them for both kinds this gate is handed. `primary`
     * picks which, exactly as it picks sis_sight's tag. */
    struct sis_scroll_rec *sc = (struct sis_scroll_rec *)hd;
    int16_t y;

    sc->unk_1C[0] = 0;
    /* +$20 is the low half of hist[0], the pair's screen y. */
    y = (int16_t)rd_be16(sc->hist[0] + 2);
    if (-0x10 < y && y < 0x100) {
        sc->unk_1C[0] = 1;
        sis_sight(hd, primary ? 0 : 1, NULL, t);
    }
}

/* 1EDA2 tilt lerp: signed two-word window lookup.
 *
 * READS OUR OWN TABLE AND NOT ATARI'S, which is why the base parameter
 * went. sis_sine is computed from round($4000 * cos(i / 64)) and checked
 * against $1EDA2 entry by entry, so this reaches an array in the ROM3
 * image rather than through SIS_AT into the cartridge's program space -
 * one less thing that stops working when our cartridge replaces theirs.
 *
 * THE INDEX IS NOT BOUNDS-CHECKED, deliberately: the ROM does not check
 * it either, and a clamp here would be our behavior and not the game's.
 * Both callers mask to the quadrant before arriving. */
static int16_t orient_tilt(int32_t idx, int32_t frac)
{
    int16_t lo = sis_sine[idx];
    int16_t hi = sis_sine[idx + 1];
    int32_t d = (int32_t)hi - (int32_t)lo;

    return (int16_t)((int32_t)lo + ((frac * d) >> 6));
}

void sis_orient(struct sis_player_rec *slot)
{
    /* THE SIX CONTEXT FIELDS ARE GONE, and that is what makes this
     * routine's shim one `jmp`. They were a `mem` base, three table
     * addresses, an interpolation table pointer and the level word,
     * and rom3_1c014 BUILT ALL SIX INTO BSS AT EVERY CALL - five
     * stores plus a two-byte read widened through A1 - for a measured
     * 297 cycles of wrapper on a routine the ROM runs in 9,259. The
     * tables are map cells read through the at_ accessors now, and the
     * level word is read where the ROM reads it.
     *
     * THE SLOT IS THE PLAYER RECORD. The ROM passes one long and a
     * pointer IS that long on this target, so the parameter already
     * matched the ROM's signature as a bare uint8_t *; what it did not
     * carry was WHICH RECORD. The reach settles it - rose_x, rose_y
     * and rose_z, rose_sel, shape at +$CC and the four descriptors at
     * +$A4 all live past the marble record's +$7C end.
     *
     * THE BODY GOT FASTER TOO, by more than the wrapper explains: 6849
     * cycles to 6301 where the wrapper was only 297 of it. Reading a
     * table at an absolute address is movea.l #imm where reading it
     * through the context was a base plus a displacement, and this
     * routine does that in an eight-iteration loop and a four-triplet
     * one. 0.89x against the ROM to 0.85x.
     *
     * WHICH GATE WITNESSES WHICH HALF, measured by breaking each.
     * Pointing the orientation table at the sine table fails check-sub
     * on call 0, so the substitution holds the four addresses down.
     * READING THE LEVEL WORD ONE CELL OVER DOES NOT FAIL IT - attract
     * never sets $400394 to 4, which docs/reachability-census.md
     * records as gating thirteen dark routines - and is caught by this
     * routine's own F4-state4-fill fixture instead. */
    const int state = (int)at_s16(SIS_LEVEL_ADDR);
    const uint8_t *etable = SIS_AT(SIS_INTERPTAB_ADDR);

    uint16_t u1;
    uint16_t u6;
    uint16_t u2;
    uint16_t u3;
    uint32_t u14 = 0;
    int16_t s7 = 0;
    int16_t s8 = 0;
    int16_t s11 = 0;
    int i;
    int j;

    if (slot->cls == 0x0A) {
        u1 = 0;
        u6 = 0;
    } else {
        u1 = (uint16_t)((int32_t)slot->h.vel_x.all >> 4);
        u6 = (uint16_t)((int32_t)slot->h.vel_y.all >> 4);
    }
    u2 = (uint16_t)((int16_t)u1 < 0 ? -(int32_t)(int16_t)u1 : (int32_t)(int16_t)u1);
    u3 = (uint16_t)((int16_t)u6 < 0 ? -(int32_t)(int16_t)u6 : (int32_t)(int16_t)u6);
    if (u2 == 0 && u3 == 0 && state != 4)
        goto descs;
    if (u2 == 0 && u3 == 0) {
        u1 = 0x10;
        u6 = 0x10;
        u2 = 0x10;
        u3 = 0x10;
    }
    if (u2 == 0 || u3 == 0) {
        if (u2 == 0) {
            s7 = 0;
            s8 = 0x4000;
        } else {
            s7 = 0x4000;
            s8 = 0;
            u3 = u2;
        }
        u14 = u3;
        if ((int16_t)u1 >= 0)
            s7 = (int16_t)(-(int32_t)s7);
        if ((int16_t)u6 < 0)
            s8 = (int16_t)(-(int32_t)s8);
    } else {
        uint16_t e;
        uint32_t q;

        if (u3 < u2)
            e = divu_w((uint32_t)u3 << 14, u2);
        else
            e = divu_w((uint32_t)u2 << 14, u3);
        q = (uint32_t)e * (uint32_t)e;
        u14 = sis_table_lookup((uint16_t)(((q >> 14) + 0x4000u) & 0xFFFFu), etable);
        {
            uint16_t inv = divu_w(0x10000000u, (uint16_t)u14);

            if (u3 < u2) {
                s7 = (int16_t)divu_w(0x10000000u, (uint16_t)u14);
                s8 = (int16_t)(((uint32_t)e * inv >> 14) & 0xFFFFu);
            } else {
                s8 = (int16_t)divu_w(0x10000000u, (uint16_t)u14);
                s7 = (int16_t)(((uint32_t)e * inv >> 14) & 0xFFFFu);
            }
        }
        if ((int16_t)u1 >= 0)
            s7 = (int16_t)(-(int32_t)s7);
        if ((int16_t)u6 < 0)
            s8 = (int16_t)(-(int32_t)s8);
        if (u3 < u2)
            u14 = (u2 * u14 >> 14) & 0xFFFFu;
        else
            u14 = (u3 * u14 >> 14) & 0xFFFFu;
    }
    {
        uint16_t w = divu_w(u14, 7u);
        int16_t s9;
        int16_t s5;
        int16_t s12;
        int16_t local_12;
        int16_t local_14;
        int16_t local_16;
        int16_t local_18;
        int16_t local_1a;
        int16_t local_1c;
        int16_t s18;

        if (state == 4) {
            w = (uint16_t)(0x600u - w);
            if ((int16_t)w < 0)
                w = 0;
        }
        {
            int32_t w2 = 0x1922 - (int32_t)w;

            s18 = orient_tilt((int32_t)(int16_t)w >> 6,
                              (int32_t)(w & 0x3Fu));
            s11 = orient_tilt((int32_t)(int16_t)w2 >> 6, w2 & 0x3F);
        }
        s9 = (int16_t)((int32_t)s8 * (int32_t)s8 >> 14);
        s5 = (int16_t)((int32_t)s7 * (int32_t)s7 >> 14);
        s12 = (int16_t)((int32_t)s7 * (int32_t)(int16_t)((int32_t)s8 * (int32_t)(0x4000 - s18) >> 14) >> 14);
        local_12 = (int16_t)(-((int32_t)s11 * (int32_t)s7) >> 14);
        local_1c = s12;
        local_14 = (int16_t)((int32_t)s11 * (int32_t)s8 >> 14);
        local_1a = (int16_t)(-(int32_t)local_12);
        local_18 = (int16_t)(-(int32_t)local_14);
        local_16 = s18;
        for (i = 0; i < 2; i++) {
            int16_t v0 = (int16_t)slot->rose[SIS_ROSE_X][i];
            int16_t v1 = (int16_t)slot->rose[SIS_ROSE_Y][i];
            int16_t v2 = (int16_t)slot->rose[SIS_ROSE_Z][i];
            int16_t n0 = (int16_t)(((int32_t)(int16_t)(s9 + (int16_t)((int32_t)s18 * (int32_t)s5 >> 14)) * (int32_t)v0 +
                                    (int32_t)s12 * (int32_t)v1 + (int32_t)local_12 * (int32_t)v2) >> 14);
            int16_t n1 = (int16_t)(((int32_t)local_1c * (int32_t)v0 +
                                    (int32_t)(int16_t)(s5 + (int16_t)((int32_t)s18 * (int32_t)s9 >> 14)) * (int32_t)v1 +
                                    (int32_t)local_14 * (int32_t)v2) >> 14);
            int16_t n2 = (int16_t)(((int32_t)local_1a * (int32_t)v0 + (int32_t)local_18 * (int32_t)v1 +
                                    (int32_t)local_16 * (int32_t)v2) >> 14);

            if (slot->rose_sel == (uint8_t)i) {
                uint32_t len = (uint32_t)((int32_t)n0 * (int32_t)n0 +
                                          (int32_t)n1 * (int32_t)n1 + (int32_t)n2 * (int32_t)n2);

                if (len < 0x1F80000u || len > 0x2080000u) {
                    uint16_t g = sis_table_lookup(
                        divu_w(0x2000000u, (uint16_t)((len >> 14) & 0xFFFFu)),
                        etable);
                    n0 = (int16_t)((int32_t)(int16_t)g * (int32_t)n0 >> 14);
                    n1 = (int16_t)((int32_t)(int16_t)g * (int32_t)n1 >> 14);
                    n2 = (int16_t)((int32_t)(int16_t)g * (int32_t)n2 >> 14);
                }
            }
            slot->rose[SIS_ROSE_X][i] = (uint16_t)n0;
            slot->rose[SIS_ROSE_Y][i] = (uint16_t)n1;
            slot->rose[SIS_ROSE_Z][i] = (uint16_t)n2;
        }
        /* THE ROM WALKS THESE AS ONE BLOCK, advancing `b` by 16 from
         * $74 through $84 to $94, and `i` IS that walk now that the
         * rose is one 3 by 8 array. What stood here was a three-way
         * ternary picking one of three named arrays, then six writes
         * through the pointer it produced; with the axes as an index
         * the selection is the loop variable and the six writes name
         * the slots they fill. The earlier note recorded 32 cycles on
         * 6333 for selecting rather than striding out of rose_x: that
         * cost was the pointer, and the subscript does not pay it. */
        for (i = 0; i < 3; i++) {
            int16_t a = (int16_t)slot->rose[i][0];
            int16_t c = (int16_t)slot->rose[i][1];

            slot->rose[i][2] = (uint16_t)(-(int32_t)a);
            slot->rose[i][3] = (uint16_t)(-(int32_t)c);
            slot->rose[i][4] = (uint16_t)((int32_t)a + (int32_t)c);
            slot->rose[i][5] = (uint16_t)(-(int32_t)c - (int32_t)a);
            slot->rose[i][6] = (uint16_t)((int32_t)a - (int32_t)c);
            slot->rose[i][7] = (uint16_t)((int32_t)c - (int32_t)a);
        }
        slot->rose_sel = (uint8_t)(slot->rose_sel + 1u);
        if (slot->rose_sel == 8)
            slot->rose_sel = 0;
    }
descs:
    {
        uint32_t dd[8];
        int16_t local_1e = (int16_t)slot->scr_x;
        int16_t s7b = (int16_t)slot->scr_y;
        int c10 = 0;

        if (slot->h.mode == 0x08) {
            uint32_t p = slot->shape;
            /* The slot's +$CC holds an ABSOLUTE address and this reads
             * the long there as two words, the way the ROM does. */
            uint32_t v = ((uint32_t)at_u16(p) << 16) | (uint32_t)at_u16(p + 2u);

            if (v == 0x215C6u)
                c10 = 1;
            else if (v == 0x215EAu)
                c10 = 2;
        }
        for (j = 0; j < 8; j++) {
            int16_t a = (int16_t)slot->rose[SIS_ROSE_X][j];
            int16_t b = (int16_t)slot->rose[SIS_ROSE_Y][j];
            int16_t c = (int16_t)slot->rose[SIS_ROSE_Z][j];
            int16_t hi;
            int16_t lo;

            if (c10 == 1)
                c = (int16_t)((int32_t)c - ((int32_t)c >> 2));
            else if (c10 == 2)
                c = (int16_t)(((int32_t)c >> 1) + (int32_t)c);
            hi = (int16_t)(((((int32_t)b - (int32_t)a) >> 10) + (int32_t)local_1e * 2) >> 1);
            lo = (int16_t)(((((int32_t)c - (((int32_t)a + (int32_t)b) >> 1)) >> 10) +
                            (int32_t)(s7b + 7) * 2) >> 1);
            dd[j] = ((uint32_t)(uint16_t)hi << 16) | (uint16_t)lo;
        }
        for (j = 0; j < 7; j++) {
            for (i = j + 1; i < 8; i++)
                if ((int16_t)(dd[i] >> 16) < (int16_t)(dd[j] >> 16)) {
                    uint32_t t2 = dd[j];

                    dd[j] = dd[i];
                    dd[i] = t2;
                }
        }
        for (j = 0; j < 4; j++) {
            int16_t s8b = (int16_t)(dd[(ptrdiff_t)(2 * j)] >> 16);
            int16_t s11b = (int16_t)(dd[(ptrdiff_t)(2 * j)] & 0xFFFFu);
            int16_t s9 = (int16_t)((int16_t)(dd[2 * j + 1] >> 16) - s8b);
            int16_t s12 = (int16_t)((int16_t)(dd[2 * j + 1] & 0xFFFFu) - s11b);
            int16_t s5;
            int16_t s18;

            if (s9 > 2)
                s9 = 2;
            s5 = (int16_t)(s12 < 0 ? -(int32_t)s12 : (int32_t)s12);
            if (s5 > 0x0C)
                s5 = 0x0C;
            s18 = at_s16((uint32_t)((int32_t)SIS_ORITAB_ADDR +
                                    (s9 + s5 * 3) * 2));
            if (s12 < 0) {
                s18 = (int16_t)((int32_t)s18 - 0x8000);
                s8b = (int16_t)(s9 - 6 + s8b);
                s11b = (int16_t)(s12 + s11b);
            }
            slot->desc[j].angle = (uint16_t)s18;
            slot->desc[j].x = (uint16_t)s8b;
            slot->desc[j].y =
                    (uint16_t)((int32_t)s11b +
                               (int32_t)(int8_t)at_b(
                                   (uint32_t)((int32_t)SIS_ORIBIAS_ADDR +
                                              s5)));
        }
    }
}

SIS_PLACE(".text.setup")
int16_t sis_177f8(int32_t lane32, int32_t row32, int32_t dir32)
{
    /* SIS_REG WAS TRIED HERE AND DECLINED. The allocator makes the same
     * choices it made in the tile decoder - `lane` sits in an ADDRESS
     * register and is copied to a data register for each use, and
     * widening the word row index for an address costs a
     * moveq/move.w/movea round trip - but pinning the lane to D2 and
     * the direction to D3, as $177F8 itself does, produced BYTE
     * IDENTICAL code and the same 775 cycles. GCC only guarantees an
     * explicit register variable's binding for asm operands; elsewhere
     * it is a hint, honoured in sis_decode_tile and refused here.
     *
     * WHERE THE 244-CYCLE GAP ACTUALLY IS, since guessing got it wrong
     * once: the context struct was the obvious suspect and is 5% of it.
     * Replacing all thirteen `t->` reads with the map constants gave
     * 763 against 775, TWELVE cycles - GCC keeps `t` in A2 and a
     * displacement read costs 16 against movea.l #imm's 12, on about
     * three taken paths.
     *
     * THE WRAPPER WAS 135 CYCLES AND IS NOW 12, which is what this
     * signature is for. The row used to measure 775 against the ROM's
     * 531 and the decomposition put 135 of that gap in rom3_177f8: it
     * re-pushed three narrowed arguments and a struct pointer to call
     * across a translation unit, where Atari's $177F8 simply IS the
     * entry. Dropping the struct for map constants and taking longs
     * made the shim one `jmp`, the way rom3_1b5a6 always was.
     *
     * THE STRUCT ITSELF WAS NEVER THE COST, which is worth keeping
     * straight: replacing all thirteen `t->` reads with map constants
     * on its own gave 763 against 775, TWELVE cycles, because GCC kept
     * `t` in A2 and a displacement read costs 16 against movea.l
     * #imm's 12. The struct had to go to make the SIGNATURE match, not
     * because reading through it was slow. The collapse landed at 633
     * against 775, and 19 of that 142 is this effect.
     *
     * WHICH GATE WITNESSES WHICH HALF, measured by breaking each:
     * pointing the column table at SIS_RSHIFT_ADDR fails check-sub on
     * call 0, so the substitution is what holds the eleven addresses
     * down. Taking the HIGH word of `dir` instead of the low one does
     * NOT fail it - all sixty live calls pass direction 0, the same
     * reason the shim's note gives for the fan-out being unexercised -
     * and is caught by the host fixture on three vectors instead. The
     * narrowing is a host-test property; the addresses are a live
     * one. */
    int16_t lane = (int16_t)lane32;
    int16_t row = (int16_t)row32;
    int16_t dir = (int16_t)dir32;
    const struct sis_level_header *lvl = (const struct sis_level_header *)
        SIS_AT(at_u32(SIS_LVLREC_ADDR));
    int32_t d3;
    uint16_t ridx;
    uint32_t spot;
    uint16_t tile;
    int16_t h;

    if (lane >= (int16_t)rd_be16(lvl->rows))
        return 0;
    /* One cell, read twice: the long biases the direction and
     * its own low word biases the row. */
    d3 = (int32_t)dir + (int32_t)at_u32(SIS_PROBEBIAS_ADDR);
    ridx = (uint16_t)(((int16_t)(row + (int16_t)at_u16(SIS_PROBEBIAS_ADDR + 2u))
                       >> 1) + 2);
    if ((lane & 1) != 0)
        ridx = (uint16_t)(ridx + 0x16u);
    {
        uint32_t col = (uint32_t)(int32_t)(int16_t)
                           at_u16(SIS_RWINDOW_ADDR
                                  + (uint32_t)(uint16_t)(lane & 0xFE));

        spot = SIS_PLAYFIELD_ADDR + col + at_b(SIS_RSHIFT_ADDR + ridx) - 2u;
    }
    tile = at_u16(at_u32(SIS_TSEARCH_BOUNDS_ADDR)
                  + (uint16_t)((at_u32(spot)
                                >> at_b(SIS_RSHIFT_ADDR + 0x2Cu + ridx))
                               & 0x7FEu));
    for (;;) {
        if ((tile & 0xF000u) != 0u) {
            uint32_t eo = (uint32_t)(int32_t)(int16_t)(d3 * 2);
            uint16_t mask = at_u16(SIS_CORNERMASK_ADDR + eo);

            if (((tile & 0xF000u) & mask) != 0u) {
                h = (int16_t)((tile & 0x7Fu) - 0x40u);
            } else {
                uint16_t dr = at_u16(SIS_RBIAS_ADDR
                                     + (uint32_t)((tile & 0xF80u) >> 6));

                if (dr == 0x1000u)
                    return 0;
                h = (int16_t)((tile & 0x7Fu) - 0x40u - dr);
            }
            break;
        }
        if ((tile & 0x0FFFu) == 0u)
            return 0;
        if ((tile & 0x0800u) != 0u) {
            tile = at_u16(SIS_RLINKS_ADDR + (uint32_t)(tile & 0x7FEu));
            continue;
        }
        {
            uint32_t base = rd_be32(lvl->keytab_ptr) + (uint32_t)tile;
            uint32_t pr = SIS_CORNERPAIR_ADDR + (uint32_t)d3 * 8u;
            uint8_t b0 = at_b(base + at_u32(pr));
            uint8_t b1 = at_b(base + at_u32(pr + 4u));
            uint8_t mx = b0 >= b1 ? b0 : b1;

            if (mx == 0u)
                return 0;
            h = (int16_t)((int16_t)mx - 0x80);
        }
        break;
    }
    {
        uint32_t lo = (uint32_t)(int32_t)(int16_t)(lane * 2);

        return (int16_t)(h + (int16_t)at_u16(SIS_REFS_ADDR + lo));
    }
}
