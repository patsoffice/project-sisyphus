/* The VBLANK publish chain: the per-player animation publishers. */
#include "vblank.h"

#include "boot.h"

#include "membus.h"
#include "memmap.h"
#include "records.h"

#include "slots.h"

/* A signed displacement applied to an address the way adda.l does
 * it: two's complement, wrapping, so a negative index addresses
 * below the table rather than far above it. */
static uint32_t at_disp(uint32_t base, int32_t disp)
{
    uint32_t u = (uint32_t)disp;

    return base + u;
}

/* The word offset both routines build: sign-extend the index byte,
 * shift it right, then double. $26C2A is asr.l #2 and $26CAC is
 * asr.l #1; the add.l that follows each is the doubling. A right
 * shift of a negative value is arithmetic on every target this
 * port builds for, which is what the ROM does too. */
static int32_t anim_off(uint8_t idx, unsigned int shift)
{
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    int32_t si = (int8_t)idx;

    return (si >> shift) * 2;
}

/* The shared record walk. $26BF8 clears a byte counter and the test
 * at the bottom sign-extends it to a word before comparing with the
 * count, for INEQUALITY. */
static int anim_more(const uint8_t *mem, const struct sis_anim *a,
                     uint8_t p)
{
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    int16_t cur = (int8_t)p;

    return cur != (int16_t)rd_w(mem, a->nplay);
}

void sis_26bee(uint8_t *mem, const struct sis_anim *a)
{
    uint8_t p = 0;

    while (anim_more(mem, a, p)) {
        uint32_t r = a->rec + (uint32_t)p * SIS_ANIM_STRIDE;
        uint8_t idx = mem[r + 112u];

        /* $26BFE skips an inactive slot, $26C08 a gated one. The
         * gate is $26BEE's alone; $26C78 has no counterpart. */
        if (idx != 0xFFu && mem[r + 216u] == 0) {
            int hi = mem[r + 25u] != 0;
            uint32_t tab = hi ? a->tab_hi : a->tab_lo;
            uint32_t out = hi ? a->out_hi : a->out_lo;
            uint8_t next;

            wr_w(mem, out, rd_w(mem, at_disp(tab, anim_off(idx, 2))));

            /* $26C4E compares against 63 with a signed ble, so a
             * negative index falls through and never wraps. */
            next = (uint8_t)(idx + 1u);
            // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
            if ((int8_t)next > 63)
                next = 0;
            mem[r + 112u] = next;
        }
        p++;
    }
}

void sis_26c78(uint8_t *mem, const struct sis_anim *a)
{
    uint8_t p = 0;

    while (anim_more(mem, a, p)) {
        uint32_t r = a->rec + (uint32_t)p * SIS_ANIM_STRIDE;
        uint8_t idx = mem[r + 113u];

        /* $26C88 has the inactive test and nothing else: the +216
         * gate above does not exist here. */
        if (idx != 0xFFu) {
            int hi = mem[r + 25u] != 0;
            uint32_t tab = hi ? a->tab_hi : a->tab_lo;
            uint32_t out = hi ? a->out_hi : a->out_lo;
            uint8_t next;

            wr_w(mem, out, rd_w(mem, at_disp(tab, anim_off(idx, 1))));

            /* $26CD0 bounds at 31, not 63, and signed as above. */
            next = (uint8_t)(idx + 1u);
            // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
            if ((int8_t)next > 31)
                next = 0;
            mem[r + 113u] = next;
        }
        p++;
    }
}

/* `mem` is const now: the only write this made went through
 * sis_sound, which reaches the latch itself. */
void sis_288f8(const uint8_t *mem, const struct sis_sndpick *s)
{
    int16_t t = (int16_t)rd_w(mem, s->timer);
    uint8_t id;

    /* $288FA and $28914 both put the constant in D0 and compare
     * against the timer, so the branch is "constant > timer". */
    if (24 > t)
        id = (12 > t) ? 0x61u : 0x65u;
    else
        id = 0x67u;

    (void)sis_sound(s->snd_dis, s->snd_latch, id);
}

void sis_2893c(void)
{
    uint8_t cur = at_b(SIS_IN_PORT);
    uint8_t prev = at_b(SIS_IN_PREV);
    uint8_t old = at_b(SIS_IN_STATE);
    uint8_t now = old;

    /* $28954 to $2895C. Both folds read the SAME prev: the new
     * sample is not stored until $2895E, after both. */
    now = (uint8_t)(now | (uint8_t)(prev & cur));
    now = (uint8_t)(now & (uint8_t)(prev | cur));
    *SIS_AT(SIS_IN_STATE) = now;
    *SIS_AT(SIS_IN_PREV) = cur;

    /* $28964 and $28966: bits that changed, masked by the OLD
     * state, so only set-to-clear counts. */
    *SIS_AT(SIS_IN_EDGES) = (uint8_t)(at_b(SIS_IN_EDGES) |
                                      (uint8_t)((uint8_t)(now ^ old) & old));
}

/* NO `mem` ARGUMENT, and that is the point of this shape: 2.74x
 * against the ROM with one, 1.25x without, which is 253 cycles down to
 * 79 on a routine the ROM does in 63. The threading WAS the cost.
 *
 * The ROM addresses its record absolutely; threading a base through
 * costs a pushed long on every shim call and an indexed access on
 * every read, for a value that is always null on the board. SIS_AT
 * resolves to the bare address under __m68k__ and to sis_host_image on
 * a host, so the board pays nothing and the host keeps its relocatable
 * image.
 *
 * THE HOST PRICE IS A BINDING PER TEST BLOCK: any block reaching this
 * routine has to set sis_host_image to its own buffer first. A missing
 * one is a loud SEGV under ASan; a STALE one left by an earlier block
 * is a quiet wrong answer, which is why the blocks say so in a comment.
 */
int32_t sis_28c38(struct sis_clock *r)
{
    uint8_t flags = 0;

    /* $28C3E: $FF disables the whole countdown. */
    if (r->tick != 0xFFu) {
        r->tick = (uint8_t)(r->tick - 1u);

        /* $28C4E tests for SIGN, not zero, so 5 gives six steps. */
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        if ((int8_t)r->tick < 0) {
            r->tick = 5;
            r->tenths = (uint8_t)(r->tenths - 1u);

            // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
            if ((int8_t)r->tenths < 0) {
                r->tenths = 9;
                wr_be16(r->count, (uint16_t)(rd_be16(r->count) - 1u));

                /* $28C6E ORs bit 0 and FALLS THROUGH to bit 1. */
                if ((int16_t)rd_be16(r->count) == -1)
                    flags = (uint8_t)(flags | 1u);
                flags = (uint8_t)(flags | 2u);
            }
        }
    }

    /* $28C76 sign-extends the byte into the answer. */
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    return (int32_t)(int8_t)flags;
}

void sis_26d4e(uint8_t *mem, const struct sis_tick *t)
{
    /* $26D5A is tst.b then blt: the guard is on sign. */
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    if ((int8_t)mem[t->inner] < 0)
        return;

    mem[t->inner] = (uint8_t)(mem[t->inner] + 1u);
    /* $26D62: ble against 6, so seven values before the carry. */
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    if ((int8_t)mem[t->inner] <= 6)
        return;
    mem[t->inner] = 0;

    mem[t->outer] = (uint8_t)(mem[t->outer] + 1u);
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    if ((int8_t)mem[t->outer] > 5)
        mem[t->outer] = 0;

    /* $26D74 pushes the outer's new value plus 12. */
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    sis_qpush(t->qc, t->cap,
              (uint8_t)((int32_t)(int8_t)mem[t->outer] + 12));
}

void sis_26d8a(uint8_t *mem, const struct sis_scroll *s)
{
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    int16_t sp = (int8_t)mem[s->speed];
    uint16_t fold;
    uint32_t sel;
    uint32_t pg;
    uint32_t ls;
    uint16_t i;

    /* $26D96 is asr.w, so the halving rounds toward minus
     * infinity rather than toward zero. */
    sp = (int16_t)(sp >> 1);

    /* $26D98 compares against $FF exactly; anything else keeps the
     * sign the speed already had. */
    if (mem[s->dir] == 0xFFu)
        sp = (int16_t)(-(int32_t)sp);

    wr_w(mem, s->acc, (uint16_t)(rd_w(mem, s->acc) + (uint16_t)sp));
    wr_w(mem, s->reg, rd_w(mem, s->acc));

    /* $26DBC: asl.w #5 on the halved speed. */
    fold = (uint16_t)((uint16_t)sp << 5);

    /* $26DC0 to $26DEA: bit 3 of the option word becomes $100 and
     * is then doubled into a byte offset of 0 or $200. */
    sel = ((uint32_t)rd_w(mem, s->opt) & 8u) << 5;
    pg = s->page + sel * 2u;
    ls = s->list + sel * 2u;

    for (i = 0; i < 60u; i++) {
        uint32_t at = pg + (uint32_t)i * 2u;
        uint16_t w = rd_w(mem, at);

        /* $26DF2 and $26DF8: the sum keeps only $3FE0 and the
         * original word supplies $C01F. */
        wr_w(mem, at,
             (uint16_t)((uint16_t)((uint16_t)(w + fold) & 0x3FE0u) |
                        (uint16_t)(w & 0xC01Fu)));

        /* $26E04 tests the index against list[i] AFTER the fold. */
        if (rd_w(mem, ls + (uint32_t)i * 2u) == i)
            return;
    }
}

/* NO `mem`, which took this from 1.72x against the ROM to 1.50x, 247
 * cycles to 215. Every one of its accesses was a base plus an offset
 * and the copy loop paid for two of them per word moved. It is still
 * the second-dearest routine in the table: the drain is usually one
 * byte, so what is left is call overhead rather than work. */
/* NO ARGUMENTS, WHICH IS THE ROM'S OWN SIGNATURE and what makes
 * rom3_26b88 one `jmp`. The four addresses were a context, and
 * rom3.c pushed a pointer to it for a measured 53 cycles of wrapper on
 * a 143-cycle routine. BOTH WIRINGS AGREED ALREADY and both spelled the
 * same map cells: board.c's board_patch is {B_F408, B_F40C, B_RECTAB,
 * B_DSTTAB}, which are SIS_DISPQ_ADDR, that plus four, SIS_RECTAB_ADDR
 * and SIS_DSTTAB_ADDR - the same four rom3.c named. memmap.py records
 * both tables as ROM cells at Atari's addresses and says board.c names
 * the same cell.
 *
 * 215 CYCLES TO 113, 1.50x to 0.79x, and only 41 of that is the
 * wrapper: the body went 162 to 101 because four context reads became
 * immediates. TEETH: moving the destination table four bytes fails
 * check-sub AND the host test, so both gates hold these addresses. */
void sis_26b88(void)
{
    /* The stack cell is one fixed address the ROM keeps in a
     * register across the whole drain, so it is read and written
     * through one pointer rather than rebuilt per pass. */
    uint8_t *spcell = SIS_AT(SIS_DISPQ_ADDR);

    for (;;) {
        uint32_t top = rd_be32(spcell);
        uint32_t rec;
        const uint8_t *dcur;
        const uint8_t *src;
        int16_t count;
        int16_t i;
        int16_t ridx;

        /* $26B92: a zero pointer ends the drain. */
        if (top == 0)
            return;

        /* $26B9E is cmpa.l then bcc, so the test is UNSIGNED. */
        if (SIS_DISPQ_ADDR + 4u >= top)
            return;

        top--;
        wr_be32(spcell, top);

        /* $26BA6: the popped byte is sign-extended to a WORD and
         * scaled by four as a word, so a byte over 127 indexes
         * below the table. */
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        ridx = (int16_t)((int16_t)(int8_t)*SIS_AT(top) << 2);
        /* $26BB2 is "movea.l a0@(0,d0:w),a3": the table holds
         * POINTERS, so this is a load through it, not the address
         * of the entry. */
        rec = rd_be32(SIS_AT(at_disp(SIS_RECTAB_ADDR, ridx)));

        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        count = (int16_t)(int8_t)*SIS_AT(rec);
        /* CURSORS, NOT OFFSETS, for the same register-pressure reason
         * $18FD0 records: the copy below is the whole cost of this
         * routine, and reaching each word as a base plus an offset
         * keeps the base live through it. */
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        dcur = SIS_AT(at_disp(SIS_DSTTAB_ADDR,
                              (int32_t)(int8_t)*SIS_AT(rec + 1u) * 4));
        src = SIS_AT(rec + 2u);

        /* $26BE2 is cmp.w then bge, signed: a negative count copies
         * nothing at all. */
        for (i = 0; i < count; i++) {
            uint8_t *dst = SIS_AT(rd_be32(dcur));

            dcur += 4;
            wr_be16(dst, rd_be16(src));
            src += 2;
        }
    }
}

/* One axis of $1AC18: delta against the previous sample, then the
 * wrap correction. Both axes are the same code in the ROM, once at
 * $1AC34 and once at $1AC86. */
static void ball_axis(uint32_t prevcell, uint32_t deltacell,
                      uint8_t sample)
{
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    int8_t d = (int8_t)(uint8_t)(sample - at_b(prevcell));

    *SIS_AT(prevcell) = sample;

    /* $1AC4A and $1AC52: the window is inclusive at both ends. */
    if (d > 96 || d < -96) {
        /* $1AC5E: bit 7 of the XOR, so "the signs differ". */
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        if ((int8_t)(uint8_t)(at_b(deltacell) ^ (uint8_t)d) < 0) {
            /* $1AC64 sends a NON-negative delta to -128. */
            d = (d >= 0) ? (int8_t)-128 : (int8_t)127;
        }
    }

    *SIS_AT(deltacell) = (uint8_t)d;
}

void sis_1ac18(void)
{
    uint8_t p;

    /* $1ACD2 compares against a literal 2: the player count word
     * has no say here. */
    for (p = 0; p != 2u; p++) {
        uint32_t r = SIS_BALL_REC + (uint32_t)p * SIS_ANIM_STRIDE;
        uint32_t port = SIS_BALL_PORT + (uint32_t)p * 4u;

        ball_axis(r + 201u, r + 199u, at_b(port + 1u));
        ball_axis(r + 200u, r + 198u, at_b(port + 3u));
    }
}

/* -O2 FOR THIS ONE FUNCTION, measured in order: 1.49x against the ROM
 * with the record reached by index, 1.26x once it is a pointer walked
 * by ten, 1.07x at -O2, and 0.90x once the `mem` base went and both
 * the record and the count byte were reached through SIS_AT - 973
 * cycles to 817, which is the largest single drop any of these four
 * steps bought. See sis_1a9cc for why the tree is -Os and why the flag
 * is spent per routine rather than across the port. */
__attribute__((optimize("O2")))
/* NO ARGUMENTS, WHICH IS THE ROM'S OWN. The two addresses were a
 * context and rom3.c pushed a pointer to it for 53 cycles of wrapper.
 * BOTH WIRINGS AGREED: board.c's board_bobj is {B_BOBJ, B_F3E2}, which
 * are SIS_CELLS_ADDR and SIS_BOBJ_COUNT_ADDR - the two rom3.c named.
 *
 * 817 CYCLES TO 765, 0.90x to 0.84x. TEETH: moving the record base two
 * bytes fails check-sub and the host test both. */
void sis_18dca(void)
{
    uint8_t i = 0;

    /* $18E5C re-reads the count byte every pass, so the loop is
     * written to re-read it too. */
    /* A POINTER WALKED BY TEN, not an index multiplied by it. With `r`
     * as an offset the compiler rebuilt the record address every pass -
     * five adds to synthesize i * 10, then a separate `lea` for each of
     * the four fields, with a base in every effective address - where
     * the ROM keeps the record in an address register and reaches the
     * fields as displacements. Same cause as $1ABD4's header records. */
    uint8_t *r = SIS_AT(SIS_CELLS_ADDR);
    const uint8_t *count = SIS_AT(SIS_BOBJ_COUNT_ADDR);

    while (i != *count) {
        int16_t dx = (int16_t)rd_be16(r + 4);
        int16_t dy = (int16_t)rd_be16(r + 6);
        int16_t cx = (int16_t)(uint16_t)(rd_be16(r + 4) + rd_be16(r));
        int16_t cy = (int16_t)(uint16_t)(rd_be16(r + 6) + rd_be16(r + 2));
        int16_t px = (int16_t)(cx >> 4);
        int16_t py = (int16_t)(cy >> 4);

        /* $18DF0 to $18E12: a wall only turns a velocity that is
         * heading into it. */
        if ((px < 8 && dx < 0) || (px > 328 && dx > 0))
            wr_be16(r + 4, (uint16_t)(-(int32_t)dx));

        /* $18E16 to $18E36. The top edge is 0, tested with tst.w
         * rather than against a constant. */
        if ((py < 0 && dy < 0) || (py > 224 && dy > 0))
            wr_be16(r + 6, (uint16_t)(-(int32_t)dy));

        /* $18E3A: one gate over both coordinates, and against the
         * candidate built from the ORIGINAL velocity - so a bounce
         * frame holds the position on both axes. */
        if (px >= 8 && px <= 328 && py >= 0 && py <= 224) {
            wr_be16(r, (uint16_t)cx);
            wr_be16(r + 2, (uint16_t)cy);
        }

        r += 10;
        i++;
    }
}

void sis_28d02(uint8_t *mem, const struct sis_seam *s, uint8_t mode)
{
    uint32_t a0 = s->base +
                  (uint32_t)(rd_w(mem, s->scroll) & 0xFFF8u) * 16u;
    uint32_t a1 = a0 + s->shadow;
    uint16_t row;

    /* $28D2E wraps a1 as soon as it is built. There is deliberately
     * no matching check for a0: only the per-row wrap below ever
     * moves it, so row 0 can land outside the window. */
    if (a1 > s->wrap_at)
        a1 -= s->wrap_by;

    for (row = 0; row < 16u; row++) {
        unsigned int k;

        if (mode != 0) {
            /* $28D4A: stash and stamp one word at a time, not all
             * four then all four. */
            for (k = 0; k < 4u; k++) {
                wr_w(mem, a1 + k * 2u, rd_w(mem, a0 + k * 2u));
                wr_w(mem, a0 + k * 2u,
                     (uint16_t)(row + (uint16_t)(k * 16u)));
            }
        } else {
            for (k = 0; k < 4u; k++)
                wr_w(mem, a0 + k * 2u, rd_w(mem, a1 + k * 2u));
        }

        /* Eight bytes went on the words; $28D76 and $28D92 add the
         * remaining 120 and wrap each cursor on its own. */
        a1 += 128u;
        if (a1 > s->wrap_at)
            a1 -= s->wrap_by;
        a0 += 128u;
        if (a0 > s->wrap_at)
            a0 -= s->wrap_by;
    }
}

/* The published word and cell, picked by the record's flag byte.
 * $28AF2 and $28AFC write the same two constants as $28B28 and
 * $28B32 do, which are the frame-zero entries of the tables
 * $26C78 indexes. */
static void pclock_pub(uint8_t *mem, const struct sis_pclock *p, uint8_t flag)
{
    if (flag != 0)
        wr_w(mem, p->out_hi, SIS_PCLOCK_HI);
    else
        wr_w(mem, p->out_lo, SIS_PCLOCK_LO);
}

/* The loop bound both record passes share: a byte counter sign
 * extended to a word and compared for INEQUALITY against the count,
 * re-read every pass as $28B64 does. */
static int pclock_more(const uint8_t *mem, const struct sis_pclock *p,
                       uint8_t i)
{
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    int16_t cur = (int8_t)i;

    return cur != (int16_t)rd_w(mem, p->nplay);
}

static void pclock_pass2(uint8_t *mem,
                         const struct sis_pclock *p,
                         uint32_t last);

void sis_28a96(uint8_t *mem, const struct sis_pclock *p)
{
    uint8_t expired = 0;
    uint8_t i;
    int32_t bits;

    /* a3. Pass 2 reads this without reloading it, so it has to
     * outlive pass 1 - see the header. The initial value is never
     * used: pass 2 runs only when pass 1 expired somebody, which
     * means pass 1 ran and set it. */
    uint32_t last = p->rec + 106u;

    for (i = 0; pclock_more(mem, p, i); i++) {
        uint32_t r = p->rec + (uint32_t)i * SIS_ANIM_STRIDE;
        int pub_slot = 0;

        last = r + 106u;

        /* $28AB2: mode 8 skips the tick, not the publish. */
        if (mem[r + 26u] == 8u) {
            pub_slot = 1;
        } else {
            bits = sis_28c38((struct sis_clock *)SIS_AT(last));

            if ((bits & 1) != 0) {
                mem[r + 24u] = 2;
                expired = 1;
                mem[last + 2u] = 0;
                wr_w(mem, last, 0);
                mem[last + 4u] = 0xFF;
                mem[r + 113u] = 0xFF;
                pclock_pub(mem, p, mem[r + 25u]);
            }

            if ((bits & 2) != 0) {
                int16_t c = (int16_t)rd_w(mem, last);

                pub_slot = 1;
                if (c == 4) {
                    mem[r + 113u] = 0;
                } else if (5 < c) {
                    mem[r + 113u] = 0xFF;
                    pclock_pub(mem, p, mem[r + 25u]);
                }
            }
        }

        if (pub_slot) {
            int32_t idx = (int32_t)rd_w(mem, p->nplay) + (int32_t)i - 1;

            sis_286ee(mem, p->sword, last, (int8_t)idx);
        }
    }

    /* $28B6A is "tst.b d3; beq $28BF0", and $28BF0 is pass THREE.
     * So an empty pass 1 skips pass 2 only - the aux clock below is
     * ticked on every call either way. Returning here instead would
     * stop the aux clock whenever nobody expired, which is almost
     * always. */
    if (expired != 0) {
        /* $28B70 */
        wr_w(mem, p->statew, 4);
        pclock_pass2(mem, p, last);
    }

    /* $28BF0: one more clock, on its own record. */
    bits = sis_28c38((struct sis_clock *)SIS_AT(p->aux));
    if ((bits & 1) != 0)
        mem[p->aux + 4u] = 0xFF;
    if ((bits & 2) != 0 &&
        (int16_t)rd_w(mem, p->aux) < 11 &&
        (int16_t)rd_w(mem, p->statew) == 2)
        sis_286ee(mem, p->sword, p->aux, 3);
}

/* The second record walk, run only when pass 1 expired somebody.
 * `last` is pass 1's carried pointer - see the header. */
static void pclock_pass2(uint8_t *mem, const struct sis_pclock *p,
                         uint32_t last)
{
    uint8_t i;

    for (i = 0; pclock_more(mem, p, i); i++) {
        uint32_t r = p->rec + (uint32_t)i * SIS_ANIM_STRIDE;
        int16_t c;

        if (mem[r + 24u] != 1u || mem[r + 26u] == 6u)
            continue;

        c = (int16_t)rd_w(mem, r + 106u);
        if (c == 0) {
            mem[r + 24u] = 2;
            /* THE STALE POINTER. These three are a3, not a2+106. */
            mem[last + 2u] = 0;
            wr_w(mem, last, 0);
            mem[last + 4u] = 0xFF;
        } else if (c < 5) {
            int32_t idx = (int32_t)rd_w(mem, p->nplay) + (int32_t)i - 1;

            wr_w(mem, r + 106u, 5);
            sis_286ee(mem, p->sword, r + 106u, (int8_t)idx);
        }
    }
}

/* One start request. The edge clears before the BIOS is asked, so
 * a refusal still consumes the press; the state test comes first,
 * so a request in the wrong state consumes nothing. */
static void svc_start(uint8_t *mem, const struct sis_svc *s, uint8_t bit,
                      int32_t n)
{
    if ((mem[SIS_IN_EDGES] & bit) == 0)
        return;
    if ((int16_t)rd_w(mem, s->statew) != 1)
        return;

    mem[SIS_IN_EDGES] = (uint8_t)(mem[SIS_IN_EDGES] & (uint8_t)~bit);
    if (bios_startgame(mem, s->bios, n) == 0)
        return;

    wr_w(mem, s->nplay, (uint16_t)n);
    wr_w(mem, s->statew, 5);
}

void sis_28972(uint8_t *mem, const struct sis_svc *s)
{
    uint8_t i;

    sis_2893c();

    svc_start(mem, s, 1u, 1);
    svc_start(mem, s, 2u, 2);

    /* $289E6 reads the LIVE port, not the debounced state. A set
     * bit means service is released. */
    if ((mem[SIS_IN_PORT] & 0x40u) != 0)
        return;

    /* $289F2 and $289FA: both start bits SET means neither is
     * held, which is the reset-into-self-test case. */
    if ((mem[SIS_IN_STATE] & 1u) != 0 && (mem[SIS_IN_STATE] & 2u) != 0) {
        sis_halt();
        return;
    }

    /* $28A02: the seam is stamped only while START1 is held. */
    if ((mem[SIS_IN_STATE] & 1u) == 0)
        sis_28d02(mem, s->seam, 1);

    sis_irq_mask();
    /* $28A1A: spin on the live port, petting the watchdog every
     * pass - which is exactly what sis_halt does not do. */
    while ((mem[SIS_IN_PORT] & 0x40u) == 0)
        sis_watchdog_pet(mem, s->watchdog);
    sis_irq_unmask();

    /* $28A3A: twice, whatever the count word says. */
    for (i = 0; i != 2u; i++) {
        uint32_t r = s->rec + (uint32_t)i * SIS_ANIM_STRIDE;

        if (mem[r + 24u] != 0 && mem[r + 24u] != 2u) {
            uint16_t c = (uint16_t)(rd_w(mem, r + 106u) + 60u);

            wr_w(mem, r + 106u, c);
            /* $28A4E is a signed ble, so 360 itself stands. */
            if ((int16_t)c > 360)
                wr_w(mem, r + 106u, 360);
        }
    }

    if ((mem[SIS_IN_STATE] & 1u) == 0)
        sis_28d02(mem, s->seam, 0);

    mem[s->flagb] = 64;
}

void sis_28788(uint8_t *mem, const struct sis_vblank *v)
{
    /* $2879E */
    if (mem[v->latch] != 0) {
        wr_l(mem, v->frames, rd_l(mem, v->frames) + 1u);
        wr_w(mem, v->hscroll, rd_w(mem, v->vscroll));
        wr_w(mem, v->opt, rd_w(mem, v->flip));
        mem[v->latch] = 0;
    }

    wr_w(mem, v->reg_h, rd_w(mem, v->hscroll));
    wr_w(mem, v->reg_v, 0);
    wr_w(mem, v->reg_opt, rd_w(mem, v->opt));

    /* $287D8: three gates, and the middle one is SIGNED. */
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    if (mem[v->scr_arm] != 0 && (int8_t)mem[v->scr_dir] >= 2 &&
        mem[v->scr_tick] == 1)
        sis_26d8a(mem, v->scroll);

    sis_26bee(mem, v->anim_a);
    sis_26c78(mem, v->anim_b);
    sis_26d4e(mem, v->tick);
    sis_26b88();
    bios_stage_blit(v->vstage, BIOS_VBL_A, 0, 0);
    bios_stage_blit(v->vstage, BIOS_VBL_B, 0, 0);
    sis_28a96(mem, v->pclock);
    sis_1ac18();
    sis_28972(mem, v->svc);

    /* $28830 */
    sis_watchdog_pet(mem, v->watchdog);

    /* $28836: the deadman. */
    if (mem[v->seen] != mem[v->heart]) {
        mem[v->seen] = mem[v->heart];
        mem[v->dead] = 0;
    } else {
        mem[v->dead] = (uint8_t)(mem[v->dead] + 1u);
        /* $28854 is a signed ble, so 20 itself is still safe. */
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        if ((int8_t)mem[v->dead] > 20) {
            sis_deadman();
            return;
        }
    }

    sis_10146(mem, v->boot);

    /* $28866: a word of -1 skips the whole arm. */
    if ((int16_t)rd_w(mem, v->sndw) != -1) {
        int16_t answer = (int16_t)bios_budget(mem, v->bios);
        int16_t cell;

        if (answer == 0)
            mem[v->sndflag] = 0;

        cell = (int16_t)rd_w(mem, v->sndw);
        if (answer < cell) {
            /* $28882: a lower answer just stores. */
            wr_w(mem, v->sndw, (uint16_t)answer);
        } else if (answer > cell) {
            (void)sis_sound(v->snd_dis, v->snd_latch, 0x41);
            wr_w(mem, v->sndw, (uint16_t)answer);

            if ((int16_t)rd_w(mem, v->statew) == 1) {
                int16_t w392 = (int16_t)rd_w(mem, v->w392);

                /* $288A4 to $288C0: three ways to reach the -1,
                 * and $288F8 runs on every one of them. */
                if ((int16_t)rd_w(mem, v->w75a) > 0 || w392 == 0 ||
                    w392 == 3)
                    wr_w(mem, v->w75a, 0xFFFF);
                sis_288f8(mem, v->sndpick);
            }
        }
        /* answer == cell does neither. */
    }

    /* $288D0 */
    if (mem[v->build] != 0) {
        uint16_t flip = rd_w(mem, v->flip);

        wr_w(mem, v->opt, flip);
        wr_w(mem, v->reg_opt, flip);
        sis_18dca();
        (void)sis_build(v->bt, v->list, rd_w(mem, v->opt),
                        mem[v->build], v->xt, v->pg, v->count);
    }
}

void sis_10116(uint8_t *mem, const struct sis_vbl_entry *e)
{
    /* $1011A: any write acknowledges. */
    wr_w(mem, e->ack, 0);

    /* $10120 and $10126 are addq.b, so both wrap at 255. */
    mem[e->c16] = (uint8_t)(mem[e->c16] + 1u);
    mem[e->c14] = (uint8_t)(mem[e->c14] + 1u);

    sis_28788(mem, e->v);

    sis_stack_mark(mem, e->spmark);
}

/* A tilt word's clamp: one step toward the range, not a loop. */
static void tiltclamp(uint32_t cell)
{
    int16_t v = (int16_t)at_u16(cell);

    if (v > 0x40)
        at_put16(cell, 0x40);
    else if (v < -0x40)
        at_put16(cell, (uint16_t)-0x40);
}

/* And its wrap, which clears a flag bit when it fires. Bit `up`
 * answers a word over $18 and bit `down` one under -$18. */
static uint16_t tiltwrap(uint32_t cell, uint16_t flags,
                         uint16_t up, uint16_t down)
{
    int16_t v = (int16_t)at_u16(cell);

    if (v > 0x18) {
        at_put16(cell, (uint16_t)(v - 0x18));
        flags = (uint16_t)(flags & ~up);
    } else if (v < -0x18) {
        at_put16(cell, (uint16_t)(v + 0x18));
        flags = (uint16_t)(flags & ~down);
    }
    return flags;
}

int32_t sis_28468(void)
{
    uint16_t flags = 0xF003u;
    int8_t d1;
    int8_t d2;
    uint8_t m1;
    uint8_t m2;

    tiltclamp(SIS_TILT_W0);
    tiltclamp(SIS_TILT_W1);
    sis_2893c();
    if ((at_b(SIS_TILT_FOLD) & 1u) == 0u)
        flags = (uint16_t)(flags & 0xFFFEu);
    if ((at_b(SIS_TILT_FOLD) & 2u) == 0u)
        flags = (uint16_t)(flags & 0xFFFDu);
    sis_1ac18();
    sis_180be();

    /* The rotation: one word takes -(a+b) and the other a-b,
     * both as byte arithmetic that wraps mod 256. */
    d1 = (int8_t)((uint8_t)(0u - at_b(SIS_TILT_DA)) - at_b(SIS_TILT_DB));
    d2 = (int8_t)(at_b(SIS_TILT_DA) - at_b(SIS_TILT_DB));
    m1 = d1 < 0 ? (uint8_t)(0u - (uint8_t)d1) : (uint8_t)d1;
    m2 = d2 < 0 ? (uint8_t)(0u - (uint8_t)d2) : (uint8_t)d2;
    /* The snap. Both doublings are byte shifts, so a magnitude
     * past $80 doubles into a small number and the test reads
     * the other way round - which is the ROM's behavior, not a
     * rounding of it. */
    if (m1 > (uint8_t)(m2 * 2u) || m2 > (uint8_t)(m1 * 2u)) {
        if (m1 >= m2)
            d2 = 0;
        else
            d1 = 0;
    }
    at_put16(SIS_TILT_W0, (uint16_t)((int16_t)at_u16(SIS_TILT_W0) + d1));
    at_put16(SIS_TILT_W1, (uint16_t)((int16_t)at_u16(SIS_TILT_W1) + d2));

    flags = tiltwrap(SIS_TILT_W1, flags, 0x8000u, 0x4000u);
    flags = tiltwrap(SIS_TILT_W0, flags, 0x1000u, 0x2000u);
    return (int32_t)(int16_t)flags;
}
