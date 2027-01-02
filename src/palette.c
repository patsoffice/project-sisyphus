/* The palette: the update queue, and the per-slot color pulse.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "cpuops.h"  /* SIS_REG, to keep the clear's counter in a register */
#include "memmap.h"
#include "membus.h"
#include "palette.h"
#include "players.h" /* struct sis_player_rec, for the pulse cursor */
#include "recmap.h"  /* the typed cells: the cycle's counters, sis_slots */

/* THE QUEUE IS A CURSOR AND FOUR BYTES: uint8_t *sis_dispq walking
 * uint8_t sis_dispq_buf[4]. The cap it clamps to is the last of them. */
#define SIS_DISPQ_CAP (&sis_dispq_buf[3])

/* $26B66, tagged for tools/audit.py (FUN_00026b66).
 *
 * PUSH ONE PALETTE SET NUMBER. The byte goes where the cursor points,
 * the cursor advances one, and a cursor past the last queued byte is
 * pulled back to it.
 *
 * THE CURSOR IS A POINTER, so it is declared as one and dereferenced as
 * one. This used to read the cell with at_u32 and write through it with
 * at_putb, on the argument that a C array would need the stored pointer
 * converted back into an index. It does not: sis_dispq IS the pointer,
 * so `*p`, `p++` and `p > &sis_dispq_buf[3]` are the whole of it and the
 * compiler answers for the width on whichever target it is building.
 *
 * THE CLEAR AT $26B72 IS A LOCK, not dead code, and it is the reason
 * this is not three lines. $26B88, the drain, opens with `tst.l` on this
 * same cursor and returns at once when it is zero. So the push BLANKS
 * the cursor, writes, and puts it back: a drain arriving from an
 * interrupt in that window does nothing instead of walking a queue whose
 * cursor is mid-update.
 *
 * THAT CLEAR NEEDS at_put32_live AND NOT at_put32, which this comment
 * claimed the other way round until the disassembly was read. A plain
 * store is dead by any reading of this function alone, and GCC dropped
 * it: the emitted code stored the UNCLAMPED cursor early instead, which
 * is a different hazard rather than a smaller one.
 *
 * NO GATE CAN SEE THE CLEAR. Nothing in this tree runs the drain from an
 * interrupt inside the push, so dropping it passes the differential, the
 * host group, the effects oracle and the cycle rows alike. It is kept
 * because the ROM keeps it and because the hazard it closes is real, not
 * because a check would fail without it.
 *
 * THE FOURTH PUSH IS LOST. The floor is $40040C and the drain pops while
 * the cursor is ABOVE it, taking the byte below the cursor each time. A
 * third push leaves the cursor at the cap, a fourth writes at the cap and
 * the clamp holds it there, and the drain's first decrement steps to
 * $40040E: the byte at $40040F is written by every push past the third
 * and read by nothing. Three deep, with a dead letter box on top.
 *
 * THE CLAMP IS AN UNSIGNED COMPARE, which is simply what `p > &buf[3]`
 * is: pointers are unsigned. $26B7A being `bls` rather than `ble` was
 * read as a quirk to preserve for as long as the cursor was spelled as
 * an integer here. No vector can tell the two apart anyway: they differ
 * only for a cursor with the high bit set, and the push writes through
 * the cursor before the compare, so reaching the disagreement means
 * writing to $80000000 first. */
void sis_palette_push(int16_t set)
{
    uint8_t *p = sis_dispq;

    sis_dispq = NULL;
    *p = (uint8_t)set;
    p++;
    /* AND THE LAST STORE IS LIVE TOO, FOR A SECOND REASON. With a plain
     * at_put32 here, GCC used the cell as the merge point for the clamp:
     * it stored the UNCLAMPED cursor, compared, and stored the clamped
     * one over the top. Both an `if` and a ternary compiled that way,
     * and pinning the cursor to a register with SIS_REG did not move it.
     * The ROM stores once, and on the fourth push the extra store is a
     * cursor of $400410 visible to a drain that the ROM never shows it:
     * the drain would walk one byte further down than the queue holds.
     * A volatile store cannot be duplicated, which settles it. */
    sis_dispq = p > SIS_DISPQ_CAP ? SIS_DISPQ_CAP : p;
}

/* $26D4E, tagged for tools/audit.py (FUN_00026d4e).
 *
 * THE PALETTE CYCLE, which is two counters and one push. The prescaler
 * at $400460 counts seven calls; on the seventh it clears and steps the
 * phase at $40045E, which counts six values and wraps; and the phase
 * plus 12 is the set number pushed. So the cycle walks sets 12 through
 * 17, one step every seven calls, and $28788 drains what it pushes.
 *
 * A NEGATIVE PRESCALER IS THE OFF SWITCH. $26D5A is `tst.b` and $26D5C
 * is `blt`, so the guard is on SIGN and not on a sentinel, and $105A2
 * is `move.b #$FF,($400460).l`: the round prep disables the cycling by
 * writing -1 rather than by clearing a flag of its own. That is why
 * both cells are int8_t in the map rather than unsigned.
 *
 * BOTH WRAP TESTS ARE SIGNED AND INCLUSIVE. `cmpi.b #6; ble` and
 * `cmpi.b #5; ble` both fall through only on GREATER, so the prescaler
 * runs the seven values 0..6 and the phase the six values 0..5. A `<`
 * in place of either `>` here costs one value off each cycle, which is
 * a sixth of the hue span and a seventh of its rate.
 *
 * THE WIDTH OF THE COUNTERS IS THE WHOLE OF THE BOUNDARY, and it lives
 * in the map rather than here. At 127 the ROM's `addq.b` wraps to -128
 * and the next call's sign guard finds the cycle switched off; our
 * `++` gets there the same way, because int8_t promotes to int, the
 * addition cannot overflow, and the narrowing back is GCC's defined
 * wrap. A counter declared ANY WIDER would step 127 to 128 instead,
 * find 128 greater than 6, and carry and push where the ROM goes
 * quiet. That is what test_palette's 127 vector pins, and it is a real
 * difference rather than a theoretical one: comparing the stepped
 * value before narrowing it reaches the same wrong branch.
 *
 * THIS COMMENT SAID THE OPPOSITE until the mutation was run. It
 * claimed a `++` here was signed overflow that UBSan would catch, and
 * the host group passed with the `++` in place, which is what a claim
 * about undefined behavior is worth without one. */
void sis_palette_cycle(void)
{
    if (sis_palcyc_pre < 0) {
        return;
    }

    sis_palcyc_pre++;
    if (sis_palcyc_pre <= 6) {
        return;
    }

    sis_palcyc_pre = 0;
    sis_palcyc_phase++;
    if (sis_palcyc_phase > 5) {
        sis_palcyc_phase = 0;
    }

    sis_palette_push((int16_t)(sis_palcyc_phase + 12));
}

/* $26B88, tagged for tools/audit.py (FUN_00026b88).
 *
 * DRAIN THE QUEUE AND APPLY ONE RECORD PER SET NUMBER. Each pop names a
 * record in sis_rectab, which carries a word count, a first index into
 * sis_dsttab, and the words. Each word is stored through its own
 * destination long, so one record scatters its words to wherever that
 * stretch of sis_dsttab points, which is color RAM: all 67 of them are
 * palette words, pens 305 to 639.
 *
 * THE FIRST GUARD IS SUBSUMED BY THE SECOND, AND NO VECTOR CAN SEE IT.
 * $26B92 is `tst.l` on the cursor and returns on zero, which is the
 * other half of the lock sis_palette_push takes above. But $26B9E is
 * `cmpa.l (a2),a1` with the floor in a1 followed by `bcc`, UNSIGNED, so
 * a zero cursor is already below the floor and already returns. The two
 * agree on every input, a zero cursor included, because disagreeing
 * would need a floor below zero. Deleting the `tst.l` from this port
 * passes the differential's own "a zero pointer writes nothing" vector,
 * which was measured rather than assumed. It is kept because the ROM
 * keeps it and because it is the faster half of a lock that is real;
 * what is NOT claimed is that anything here checks it.
 *
 * The floor compare is re-read at the top of every pop rather than
 * once, which is what makes the drain a loop.
 *
 * THE CURSOR IS DECREMENTED IN MEMORY, not in a register: $26BA2 is
 * `subq.l #1,(a2)` and $26BA4 reads it straight back. So the cell is
 * correct after every pop rather than only at the end, which is what
 * the lock above is built on.
 *
 * THREE SIGN-EXTENSIONS, AND THEY ARE NOT ALIKE. The set number is a
 * byte sign-extended to a WORD and shifted left two AS A WORD ($26BA8
 * `ext.w`, $26BAA `asl.w`), so a negative id indexes backward from the
 * table. The list index is sign-extended all the way to a LONG before
 * its shift ($26BC0 `ext.w`, $26BC2 `ext.l`, $26BC4 `asl.l`). And the
 * count is sign-extended to a word and compared with `bge`, which is
 * SIGNED: a count byte with bit 7 set is negative and copies NOTHING.
 * The records the game uses are all small positive counts, so none of
 * the three is reachable from the live tables; they are written the
 * ROM's way because an id is a byte and nothing clamps it. */
void sis_palette_drain(void)
{
    if (sis_dispq == NULL) {
        return;
    }

    for (;;) {
        uint8_t *cur = sis_dispq;
        const struct sis_palpatch *rec;
        uint16_t *const *dsts;
        int16_t count;
        int16_t i;

        /* UNSIGNED, as `bcc`: the drain stops when the floor is at or
         * above the cursor. */
        if (sis_dispq_buf >= cur) {
            return;
        }

        cur--;
        sis_dispq = cur;

        /* The set number, as a word index: sign-extended, then shifted
         * two AS A WORD. */
        {
            const int16_t set = (int16_t)(int8_t)*cur;
            const int16_t off = (int16_t)((uint16_t)set << 2);

            rec = sis_rectab[off / 4];
        }

        count = (int16_t)rec->count;

        /* The list index, sign-extended to a long BEFORE its shift.
         * Taken as a POINTER INTO sis_dsttab and not as an index on
         * each read, because that is the ROM's shape: $26BC4 forms the
         * list base once and $26BCE walks it. A negative index points
         * before the array, which is what the ROM does too and what
         * the note on the three sign-extensions says nothing reaches. */
        dsts = &sis_dsttab[rec->slot];

        /* SIGNED, as `bge`: a negative count copies nothing. */
        for (i = 0; i < count; i++) {
            *dsts[i] = rec->word[i];
        }
    }
}

/* $26BEE, tagged for tools/audit.py (FUN_00026bee).
 *
 * STEP EVERY SLOT'S MARBLE COLOR PULSE. One word per slot per call,
 * written straight into the palette rather than through the queue
 * above: this routine and the drain both end up in color RAM, by
 * different routes.
 *
 * TWO GUARDS, AND THEY MEAN DIFFERENT THINGS. $26BFE skips a slot whose
 * cursor is $FF, which is the off state setup.c seeds at $259DE; $26C08
 * skips one whose +$D8 is set, which sis_award sets in the same breath
 * as it clears the cursor, so a score award suppresses the pulse while
 * its own animation runs. Either guard alone would read as "the slot is
 * not pulsing" and they are not the same slots.
 *
 * +$19 CHOOSES BOTH THE TABLE AND THE DESTINATION, and it is read
 * TWICE: $26C0E picks sis_pulsetab0 or sis_pulsetab1, and $26C32 picks
 * palette word 3 or word 7. Two branches on one field rather than one
 * branch setting both, which is what the ROM wrote and what keeps each
 * choice next to the literal it selects.
 *
 * THE CURSOR IS QUARTERED. $26C2A is `asr.l #2` and $26C2C is `add.l
 * D0,D0`, so the 64 cursor values walk 16 words and each word is held
 * for four calls. An `asr` and not an `lsr`, on a byte sign-extended
 * all the way to a long, so the shift rounds toward minus infinity for
 * a negative cursor; the $FF guard above takes the only negative value
 * anything writes.
 *
 * THE WRAP IS SIGNED AND INCLUSIVE, `cmpi.b #$3F` with `ble`, so $3F is
 * a value the cursor takes and $40 is the one it never reaches.
 *
 * COST: 613 cycles against the ROM's 717, 0.85x. IT WALKS A POINTER
 * AND NOT AN INDEX, and that is the whole difference: written as
 * `&sis_slots[i]` this measured 861 cycles, 1.20x, because the slot
 * stride is $E2 and GCC reaches the record by MULTIPLYING on every
 * iteration. The ROM adds $E2 to A1 at $26C5C, which is what `rec++`
 * on a record pointer compiles to, and 248 cycles of the 861 were that
 * one difference. A loop over sis_slots is worth writing this way
 * wherever the body is this small. */
void sis_pulse_slow_step(void)
{
    struct sis_player_rec *rec = &sis_slots[0];
    int8_t i = 0;

    while ((int16_t)i != (int16_t)sis_nslots) {
        if (rec->pulse_slow != 0xFFu && rec->flag_d8 == 0u) {
            const uint16_t *tab =
                rec->index != 0u ? sis_pulsetab1 : sis_pulsetab0;
            /* TWO POINTERS AND NOT TWO ADDRESSES, which costs bytes
             * here and is still right. $26C38 forms the destination as
             * `move.l #$B0000E,D0` then `movea.l D0,A0`, and a
             * uint32_t pair matched that instruction for instruction;
             * this emits `lea sis_palette+$E,A2` instead and the two
             * pulse steps grew 18 bytes between them. The cell cannot
             * be half typed: src/countdown.c seizes these same colors
             * by name, so an address here would write the image while
             * its neighbour wrote the array, and on a host those are
             * different storage. Measured net on the whole image is
             * +12 bytes, since sis_palette_clear went the other way. */
            uint16_t *const dst =
                rec->index != 0u ? &sis_palette[7] : &sis_palette[3];
            const int32_t word = (int32_t)(int8_t)rec->pulse_slow >> 2;

            *dst = tab[word];

            rec->pulse_slow++;
            if ((int8_t)rec->pulse_slow > 0x3F) {
                rec->pulse_slow = 0;
            }
        }

        rec++;
        i = (int8_t)(i + 1);
    }
}

/* $26C78, tagged for tools/audit.py (FUN_00026c78).
 *
 * THE SECOND PULSE, AND A NEAR-TWIN OF THE ONE ABOVE. Same walk, same
 * $FF guard, same two-branches-on-+$19 shape. Five things differ, and
 * every one of them is a single instruction:
 *
 *   cursor      +$71 rather than +$70      $26C88 against $26BFE
 *   gate        NONE                       $26BEE also tests +$D8
 *   shift       asr.l #1 rather than #2     $26CAC against $26C2A
 *   tables      sis_pulsetab2 and 3        $26C96 against $26C14
 *   publish     palette words 11 and 15    $26CBA against $26C38
 *   wrap        $1F rather than $3F        $26CD0 against $26C4E
 *
 * THE MISSING GATE IS THE ONE WORTH NOTICING. $26BEE skips a slot
 * whose +$D8 is set, which sis_award sets while a score animates; this
 * routine does not, so the two pulses part company exactly then. A
 * port that factored these two into one function with flags would have
 * to carry that asymmetry as a parameter, which is how the difference
 * stops being visible.
 *
 * THE RATE FOLLOWS FROM THE SHIFT AND THE WRAP TOGETHER, not from
 * either alone: a cursor of 32 values shifted by one indexes the same
 * 16 words a cursor of 64 shifted by two does, so both tables are the
 * same length and this one is walked at twice the speed. The tables
 * are byte-identical copies of the first pair, which the map's cells
 * say and which is the reason this cannot be told apart from $26BEE by
 * the published VALUE alone: the differential separates them by the
 * cursor, the destination and the rate.
 *
 * COST: written with the pointer walk from the start, for the reason
 * measured on $26BEE above. */
void sis_pulse_fast_step(void)
{
    struct sis_player_rec *rec = &sis_slots[0];
    int8_t i = 0;

    while ((int16_t)i != (int16_t)sis_nslots) {
        if (rec->pulse_fast != 0xFFu) {
            const uint16_t *tab =
                rec->index != 0u ? sis_pulsetab3 : sis_pulsetab2;
            uint16_t *const dst =
                rec->index != 0u ? &sis_palette[15] : &sis_palette[11];
            const int32_t word = (int32_t)(int8_t)rec->pulse_fast >> 1;

            *dst = tab[word];

            rec->pulse_fast++;
            if ((int8_t)rec->pulse_fast > 0x1F) {
                rec->pulse_fast = 0;
            }
        }

        rec++;
        i = (int8_t)(i + 1);
    }
}

/* $121A6, tagged for tools/audit.py (FUN_000121a6).
 *
 * CLEAR COLOR RAM. Five call sites and one loop: $200 longs from
 * $B00000, which is the whole 1024-entry palette the board reads a
 * 10-bit index into.
 *
 * THE BOUND IS SIS_PALETTE_LEN AND NOT A LITERAL $1FF, because the
 * count is a fact about the hardware rather than about this routine.
 * The map's note on the cell says exactly that, so a board whose color
 * RAM were some other size would move this loop by moving the cell.
 *
 * LONGS AND NOT BYTES. $121B0 is `clr.l (A0)+`, so the clear reaches
 * color RAM four bytes at a time. A byte or word loop writes the same
 * zeros in twice or four times the bus cycles, and a memset writes
 * them in whatever order the library likes. */
void sis_palette_clear(void)
{
    /* THE `void *` HOP IS NOT DECORATION, for the reason src/membus.h
     * gives at SIS_AT: color RAM is an array of words, and casting that
     * straight to a long cursor raises -Wcast-align, which this build
     * treats as an error. $B00000 is long-aligned in fact; the hop is
     * how that is said to a compiler that cannot see the address. */
    SIS_REG(uint32_t *, a, "a0") = (uint32_t *)(void *)sis_palette;
    SIS_REG(uint16_t, n, "d0") = (uint16_t)(SIS_PALETTE_LEN / 4u);

    do {
        *a = 0;
        a++;
        n--;
    } while (n != 0u);
}

/* $26B10 (FUN_00026b10): copy our 32-word table into the base of color
 * RAM.
 *
 * THE BOUND IS A LITERAL 32 AND NOT sizeof sis_paltab / 2, which is the
 * opposite of sis_palette_clear above and for the same reason it gives
 * there. The palette's length is a fact about the board. This table's
 * length is a fact about THIS LOOP: the map's note on sis_paltab says
 * outright that its 64 bytes came from the counter at $26B22 tripping
 * at $20, so deriving the bound back out of the cell would compare two
 * numbers the same reading wrote and could only catch a typo between
 * them.
 *
 * WORDS AND NOT LONGS, where the clear uses longs. $26B1E is
 * `move.w (A0)+,(A1)+` and the count is a BYTE counter compared against
 * $20, so the routine moves 32 words rather than 16 longs: writing it
 * as longs would halve the bus cycles the board sees and is the kind of
 * difference only a write trace would show. diff_26b10's T2 is what
 * catches it, and only because the loop still runs 32 times: as longs
 * it overruns to 128 bytes, which the sentinels past the table see.
 *
 * THE SOURCE POINTER IS PINNED SO THE WALK STAYS `(A0)+`, and that is
 * the whole reason a1 and d0 are not enough. Carrying the words made
 * `sis_paltab[n]` the obvious spelling and it costs 2.11x, 2369 cycles
 * against 1125: n is the BYTE counter in d0, so GCC recomputes the
 * element address from it every iteration instead of walking. Pinning a
 * `const uint16_t *` to a0 and stepping it gives back the ROM's
 * `move.w (A0)+,(A1)+`, `addq.b`, `cmpi.b #$20`, `bne`.
 *
 * 1.02x, 1149 cycles against 1125. It was 1.01x and 1137 while the
 * source was a bus address: the twelve further cycles are the `lea` for
 * the array against the `movea.l #$1FBD0` it replaced.
 *
 * SO CARRYING DATA DOES NOT MEAN DROPPING PINS. $1A41E above went the
 * other way - carrying its two tables removed a cursor and let three
 * pins go, reading 0.91x - and the difference is that this loop has a
 * destination to walk as well, so index arithmetic has nothing to fold
 * into. Measure, do not generalize from the neighbor. */
void sis_paltab_load(void)
{
    SIS_REG(const uint16_t *, src, "a0") = sis_paltab;
    SIS_REG(uint16_t *, dst, "a1") = sis_palette;
    SIS_REG(uint8_t, n, "d0") = 0;

    do {
        *dst = *src;
        src++;
        dst++;
        n++;
    } while (n != 0x20u);
}

/* $1A41E, tagged for tools/audit.py (FUN_0001a41e).
 *
 * 192 WORDS SCATTERED THROUGH A POINTER TABLE, then the 32-word table
 * copy above. $1A41E is the palette step of the setup sequence in
 * sis_round_open - clear the alpha, clear the tiles, paint the rows,
 * then this - and it is the only routine here that reaches the palette
 * INDIRECTLY.
 *
 * WHY IT INDIRECTS AT ALL. Every one of the 192 destinations is inside
 * sis_palette, and the first 128 step through $B00400 by twos, so the
 * obvious reading is a straight block copy with the table as
 * decoration. It is not: the remaining 64 are eight banks of eight on a
 * stride of 32 from $B00200, a kilobyte below where the run began, so
 * the table has to be read. emit_palscatter() checks that shape, and
 * checks the table's LENGTH against the long past its end rather than
 * against a constant of its own.
 *
 * THE TABLE CURSOR LIVES IN A DATA REGISTER, which is the one odd thing
 * about Atari's loop: $1A42C copies D1 into A0 to dereference and
 * $1A42E advances D1, rather than keeping the cursor in an address
 * register and walking it with (A0)+.
 *
 * THE THREE SIS_REG ARE GONE, AND SO IS THE REASON FOR THEM. While both
 * tables were still Atari's, this walked two BUS ADDRESSES and a
 * counter, and GCC strength-reduced all three into one: it walked the
 * source, derived the table address as `tab = base + 2 * (src - src0)`,
 * and spent a reloaded constant, an `addal` and a double-indexed
 * `movea.l (A1,A1.l)` every iteration doing it, four instructions where
 * Atari has two. That read 1.37x, 16901 cycles against 12321. Pinning
 * a1, d1 and d0 bought Atari's instruction sequence back at 1.00x,
 * 12335 cycles.
 *
 * CARRYING THE TABLES REMOVED THE SECOND CURSOR INSTEAD OF PINNING IT.
 * sis_palscatter_src and sis_palscatter_dst are indexed by the same n,
 * so there is one induction variable and nothing for GCC to reduce.
 * That reads 0.91x, 11191 cycles against the same 12321, which beats
 * both of the forms above. The 1.37x finding was about the bus-address
 * spelling and does NOT argue for pinning this loop again.
 *
 * THE COUNT IS A SIGNED WORD COMPARE, $1A436's `cmpi.w #$C0,D0` with
 * `blt`, which at 192 iterations is the same loop a `!=` would give.
 * The signedness is not reachable: nothing passes a count.
 *
 * THE SIS_REG LIVENESS EXEMPTION THIS ROUTINE NEEDED WENT WITH THE
 * PINS. The reasoning is kept because it still holds wherever a pinned
 * local meets a call: what the rule tests is LIVENESS and not whether a
 * call appears, and sis_paltab_load pins a0, a1 and d0 of its own, so a
 * pinned value that did live across this call could be clobbered by
 * name. Nothing here is pinned now, so nothing here rests on it. */
void sis_palette_scatter(void)
{
    int16_t n = 0;

    do {
        at_put16(sis_palscatter_dst[n], sis_palscatter_src[n]);
        n = (int16_t)(n + 1);
    } while (n < 0xC0);

    sis_paltab_load();
}

/* $26B2A (FUN_00026b2a): load one level's palette, then the base block.
 *
 * THE DESTINATIONS ARE A SCATTER TABLE AND NOT A RANGE. sis_lvltab's
 * $C3 longs are color RAM addresses and they are NOT consecutive: they
 * run up from $B00400, break from $B002CE to $B002E0 near the end, and
 * the last three are $B00686, $B007E6 and $B007E4, which descends. So
 * the walk has to read a pointer per word; computing the destination
 * from the index would agree with the table for the first 180-odd
 * entries and diverge over the rest, which is the kind of port that
 * passes a window picked at the front.
 *
 * THE SELECTOR IS MULTIPLIED AS AN UNSIGNED WORD, AND NO VECTOR REACHES
 * IT. $26B30's `ext.l` sign extends the level and $26B32's `mulu.w
 * #0xc3` then reads only the low 16 bits, unsigned, so the sign
 * extension changes nothing: a negative level would step forward by
 * $FFFF slices rather than back by one. The uint16_t spelling is what
 * those two instructions do and that is the whole reason it is written
 * that way. It is NOT covered: diff_26b2a drives levels 0 through 5,
 * which is every slice the cell holds, and the signed and unsigned
 * forms agree on all six. Spelling it as an int32_t multiply passes the
 * differential, and the honest statement is that nothing can fail on it
 * rather than that something does.
 *
 * $26B10's COPY IS THE TAIL AND NOT A SEPARATE STEP. $26B5C is a `jsr`
 * with no argument and nothing after it but the register restore, so
 * the base block always follows the level's own slice.
 *
 * 0.79x, 9905 cycles against 12611 over the $C3 words and the tail,
 * measured on all six levels and identical on each. It was 11433 while
 * the two tables were still read through the bus; carrying them took
 * the destination read from a long through SIS_AT to an indexed load,
 * and the slice word from at_u16 to a subscript. The ROM reloads its
 * table cursor into A1 and the destination into A0 every iteration
 * where GCC keeps the cursor in a register across the loop. */
void sis_lvlpal_load(int16_t level)
{
    /* THE SLICE INDEX IS STILL THE UNSIGNED WORD $26B32 COMPUTES, now
     * as a subscript rather than an address: six slices indexed by the
     * level is what the multiply means. Nothing reaches a negative
     * level, as the note above says, so the two spellings cannot be
     * told apart by any vector. */
    const uint16_t *const src = sis_lvlslice[(uint16_t)level];
    int16_t n = 0;

    /* $26B4C-$26B5A. A do-while, because $26B5A's `blt` tests after the
     * body: the first word is copied before the counter is compared. */
    do {
        at_put16(sis_lvltab[n], src[n]);
        n = (int16_t)(n + 1);
    } while (n < 0xC3);

    /* $26B5C. */
    sis_paltab_load();
}
