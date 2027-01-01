#include "rlink.h"

#include <stddef.h>

#include "memmap.h"
#include "recmap.h"
#include "cpuops.h"
#include "romdata.h"

/* $1D06A, tagged for tools/audit.py (FUN_0001d06a).
 *
 * NAMED FOR THE BUFFER AND NOT FOR THE MEANING, deliberately. The
 * differential this replaced called the routine `sis_emitpen` and
 * build/memmap.h still calls what it writes "pen triplets", but nothing
 * in the ROM supports the word: the rows hold runs like $9F84 to $9FA2
 * and $0154 to $0170 whose use is decided by $1CABA, three thousand
 * bytes away, which reads the same buffer for something else entirely.
 * sis_rlinks is a committed name, so naming the filler after it claims
 * only what is already claimed.
 *
 * FILL sis_rlinks WITH TRIPLETS. One number in; out come up to four
 * groups of three words, written consecutively from the triplet the
 * number names.
 *
 * THE NUMBER IS REMAPPED FIRST, and which way depends on how big it is.
 * $1D080 compares against 12: at or under, the number indexes a
 * thirteen-byte table that compresses 0..12 onto 0..6; over, six is
 * subtracted outright. Both land in the same small space, which is what
 * the arithmetic below assumes.
 *
 * THEN IT SPLITS IN TWO. The low two bits pick one of four selector
 * groups, and the rest picks both where in sis_rlinks to write and
 * where in the opcode run to start. $1D09A..$1D0A2 compute
 * `(((n - 7) & 3) + 7) * 4`: the `+ 7` is what puts the result in the
 * eighth group onward, and the seven groups before those cannot be
 * reached by any argument. THE `- 7` DOES NOT CANCEL. It rotates the
 * choice by one, so group 0 here belongs to n of 7, 11, 3 and not to n
 * of 0, 4, 8: writing the index as `n & 3` picks the wrong group for
 * every n, which is the first thing this port got wrong.
 *
 * THE OPCODE SAYS WHICH ROW THE THIRD WORD COMES FROM. The first two
 * words of every triplet come from the same pair of rows, 2 and 0;
 * opcodes 0 to 3 take the third from rows 4, 6, 7 and 8. ANY OTHER
 * OPCODE IS THE LAST STEP: it takes all three words from the other
 * three rows, 3, 1 and 5, and returns rather than going round again.
 * Only opcode 4 reaches that arm from live data.
 *
 * A NEGATIVE OPCODE ENDS THE WALK WITHOUT WRITING. $1D0D4's `tst.b`
 * with a `blt` runs before anything else in the body, which is how a
 * run shorter than four steps stops: the eight $FF bytes after the
 * twenty-two live ones are read, not padding.
 *
 * THE SELECTOR AND THE OPCODE ADVANCE TOGETHER, one byte each per step,
 * so a four-step walk reads a selector group's four bytes exactly. The
 * ROM re-reads the selector byte before each of the three words rather
 * than holding it; three reads of a byte nothing writes are one read.
 *
 * TWO THINGS HERE ARE NOT CHECKED BY ANYTHING, and the ROM's own
 * tables are why. The compare against 12 could be written `>=` and
 * nothing would notice: the remap's thirteenth entry is 6, which is
 * exactly 12 - 6, so both paths answer the same at the boundary. And
 * the `return` in the last arm could be a `break`: in every opcode run
 * there is, that arm is either the fourth step or is followed by a
 * terminator, so going round again writes nothing. Both were MEASURED
 * by breaking them and watching diff_1d06a.rhai still pass. They stay
 * written the ROM's way because a table read differently later would
 * separate them.
 *
 * ITS DOMAIN IS NOT GUARDED, and the ROM does not guard it either. An
 * argument under zero indexes the remap table backwards, and one far
 * over twelve walks the opcode run past its terminators; $13334 is the
 * only caller and reaches this on a flavor 6 record alone. */
void sis_rlink_fill(int16_t n)
{
    int16_t idx = (int16_t)(n > 12 ? n - 6 : (int16_t)sis_rlink_remap[n]);
    /* $1D09A..$1D0A2 compute `(((n - 7) & 3) + 7) * 4`, and the
     * `+ 7` is in the index rather than in the array's base now
     * that sis_rlink_sel carries all eleven groups. */
    const int8_t *sel =
        sis_rlink_sel[((uint16_t)(idx - 7) & 3u) + 7u];
    const int8_t *op = &sis_rlink_op[idx >> 2];
    /* $1D0B6's `mulu.w #3` takes a SIXTEEN-bit operand and leaves a
     * thirty-two bit product, so the widening belongs before the
     * multiply and not after it. */
    uint16_t *dst = &sis_rlinks[(size_t)(uint16_t)(idx >> 2) * 3u];
    /* $1D072 and $1D078 keep these two in D2 and A4 across the whole
     * walk, because every arm but the last reads them. Naming them here
     * is what stops GCC recomputing both bases per word. */
    const uint16_t *row0 = sis_rlink_word[0];
    const uint16_t *row2 = sis_rlink_word[2];
    uint16_t step;

    for (step = 0u; step != 4u; step++) {
        int16_t c = (int16_t)sel[step];

        if (op[step] < 0) {
            return;
        }
        switch (op[step]) {
        case 0:
            *dst++ = row2[c];
            *dst++ = row0[c];
            *dst++ = sis_rlink_word[4][c];
            break;
        case 1:
            *dst++ = row2[c];
            *dst++ = row0[c];
            *dst++ = sis_rlink_word[6][c];
            break;
        case 2:
            *dst++ = row2[c];
            *dst++ = row0[c];
            *dst++ = sis_rlink_word[7][c];
            break;
        case 3:
            *dst++ = row2[c];
            *dst++ = row0[c];
            *dst++ = sis_rlink_word[8][c];
            break;
        default:
            *dst++ = sis_rlink_word[3][c];
            *dst++ = sis_rlink_word[1][c];
            *dst++ = sis_rlink_word[5][c];
            return;
        }
    }
}

/* $11AC2, tagged for tools/audit.py (FUN_00011ac2).
 *
 * ONE CALL SITE, GATED. $1303C is a bare `jsr` sitting between a
 * `tst.b` and a `move.l` of a literal, reached from $12FD0 when
 * sis_reccount is nonzero, so nothing is pushed and nothing is read
 * back.
 *
 * SEED sis_rlinks FROM ROM. Six instructions: two address registers
 * loaded with literals, a `moveq #$41`, a `move.w (A1)+,(A0)+` and a
 * `dbf`. 66 words, start to finish, with nothing read and nothing
 * decided.
 *
 * THE COUNT IS 66 AND NOT 65. `dbf` tests AFTER it decrements, so a
 * `moveq #$41` runs the body $42 times, which is what makes the copied
 * extent $84 bytes and lands its end exactly on sis_windrose_x. The
 * do-while below has the same shape for the same reason: the body runs
 * before anything is tested.
 *
 * IT COPIES WORDS AND NOT RECORDS, which is worth saying because the
 * data is 22 records of three words and sis_rlink_fill above works in
 * exactly those triplets. The structure belongs to the readers; this
 * routine moves a block and cannot see a record boundary. Giving it a
 * triplet loop would state a shape the ROM does not have here.
 *
 * THE LOOP IS ASSEMBLY, AND THREE C VERSIONS ARE WHY. Indexing both
 * ends off one counter cost 2.23x: GCC formed the destination as
 * `%a0@(0,%a1:l)`, an indexed mode with a long index register, once per
 * word. Walking pointers did not fix it either, the two induction
 * variables being merged into one pointer plus the DIFFERENCE of the
 * literals held in D0, which is the same addressing mode and the same
 * 2.23x. Pinning both to address registers with SIS_REG bought the
 * `move.w (A1)+,(A0)+` and 1.17x, leaving four cycles a pass: exactly
 * the ROM's one `dbf` against our `subq.w` and `bne`. Asking for dbf in
 * C, by counting a signed word down to -1, produces the subtract AND a
 * `cmpi.w #-1` on top, which is worse again.
 *
 * So the instruction is unreachable from C and the loop body is the
 * whole routine. Two lines of asm say what four attempts at the C could
 * not, and a block copy is the case where that trade is clearest: there
 * is no logic here to hide in the asm, only an addressing mode and a
 * decrement-and-branch.
 *
 * THE HOST ARM IS THE SAME COPY IN C, because tests/test_rlink.c
 * compiles this file and a host has no `dbf`. It counts from 66 where
 * the asm counts from 65, which is not a discrepancy: `dbf` tests after
 * it decrements, so it runs its body n+1 times.
 *
 * IT SEEDS ONLY THE FIRST $84 OF $202. The rest of sis_rlinks is left
 * as it was, so whatever this routine does not reach is either stale or
 * never read, and $1CABA's $7FE index mask could reach far past both. */
void sis_rlink_seed(void)
{
    const uint8_t *src = sis_rlinkseed;
    uint8_t *dst = SIS_AT(SIS_RLINKS_ADDR);

#ifdef __m68k__
    uint16_t n = (uint16_t)(sizeof sis_rlinkseed / 2u) - 1u;

    __asm__ __volatile__ (
        "1:\n\t"
        "move.w (%1)+,(%0)+\n\t"
        "dbf %2,1b"
        : "+a" (dst), "+a" (src), "+d" (n)
        :
        : "memory", "cc");
#else
    uint16_t n = (uint16_t)(sizeof sis_rlinkseed / 2u);

    do {
        wr_be16(dst, rd_be16(src));
        src += 2;
        dst += 2;
        n--;
    } while (n != 0u);
#endif
}
