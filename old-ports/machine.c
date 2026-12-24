/* Setup-machine leaves: the clears and resets $11452 runs on its
 * way into a round. */
#include "level.h"
#include "machine.h"

#include "memmap.h"

#include "membus.h"

#include "biosabi.h"
#include "delay.h"
#include "frame.h"
#include "rand.h"
#include "setup.h"

void sis_12174(uint32_t base)
{
    unsigned int i;

    /* $1217A counts 2047 down through a dbf, so 2048 longs. */
    for (i = 0; i < 2048u; i++)
        at_put32(base + i * 4u, 0);
}

void sis_12186(uint32_t base)
{
    unsigned int row;
    unsigned int i;

    /* Both dbf counters run one past their immediate: 64 rows of
     * 18 longs. $1219A's $38 skip makes the row stride 128, so 56
     * bytes of every row are deliberately left alone. */
    for (row = 0; row < 64u; row++) {
        for (i = 0; i < 18u; i++)
            at_put32(base + row * 128u + i * 4u, 0);
    }
}

void sis_17044(uint32_t src, uint32_t dst)
{
    unsigned int row;
    unsigned int k;

    for (row = 0; row < 6u; row++) {
        for (k = 0; k < 20u; k++)
            at_put16(dst + k * 2u, at_u16(src + k * 2u));
        src += 20u * 2u;
        /* $28 moved by the copy plus the $58 added after it. */
        dst += 20u * 2u + 0x58u;
    }
}

/* NO `mem`: the only thing it reached was bios_tpoke, which writes
 * its text-layer word absolutely. */
void sis_28c7e(uint32_t base, int16_t row)
{
    /* $28C84 shifts the row left six as a WORD, and $28C9C tests
     * for inequality rather than for passing the end. */
    int16_t i = (int16_t)((uint16_t)row << 6);

    while (i != 1920) {
        bios_tpoke(base, i, 0);
        ++i;
    }
}

void sis_28580(const struct sis_28580 *t)
{
    unsigned int i;

    bios_vinit(&t->v);
    for (i = 0; i < 4u; i++)
        at_put32(t->cells[i], t->strings[i]);
}

void sis_28ca6(const struct sis_28ca6 *t)
{
    unsigned int i;

    /* $28CD2 compares 31 against the counter, so 31 records. */
    for (i = 0; i < 31u; i++) {
        uint32_t rec = t->recs + i * 14u;

        *SIS_AT(rec) = 0;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
        /* Records are even-aligned in work RAM, so this stays
         * aligned - the same cast sis_build's own pre-pass makes. */
        sis_extents((struct sis_extent_head *)(SIS_AT(rec)));
#pragma GCC diagnostic pop
        *SIS_AT(t->queue + i) = 0xFF;
    }
    /* $28CD6 and $28CE2: the counter goes up before each build,
     * which is what $28DEA would otherwise have done. */
    /* Read per call, because that is where the ROM reads it: the
     * read is $26FC6, inside $26F3E, and both of these are a bare
     * `jsr $26f3e`. $26F3E writes $4003B0 and never $4003AE, so
     * both passes do see the same option word and the same page -
     * the second build is not a flip. Spelling it as two reads
     * keeps the cell as the source of truth rather than hoisting a
     * value this routine has no business caching. */
    *SIS_AT(t->f3f0) = (uint8_t)(at_b(t->f3f0) + 1u);
    (void)sis_build(t->list, at_u16(t->opt_ae), 1,
                    t->pages, t->count);
    *SIS_AT(t->f3f0) = (uint8_t)(at_b(t->f3f0) + 1u);
    (void)sis_build(t->list, at_u16(t->opt_ae), 1,
                    t->pages, t->count);
    *SIS_AT(t->f39a) = 1;
    sis_frame_wait(t->tick, t->counter);
}

void sis_11428(const struct sis_11428 *t)
{
    sis_frame_wait(t->tick, t->counter);
    sis_palclear();
    sis_12174(t->play);
    sis_28580(t->desc);
    /* $11440 pushes a zero long, so the blank starts at row 0. */
    sis_28c7e(t->text, 0);
    sis_28ca6(t->olist);
}

/* -O2 FOR THIS ONE FUNCTION, the third to earn it after sis_1a9cc and
 * the painter. The inner loop is a word store per iteration and -Os
 * will not spend a callee-saved register on it. Measured, in order:
 * 1.44x against the ROM with both cursors as offsets, 1.17x once they
 * are pointers and the inner loop counts to an end rather than a
 * count, and 0.83x at -O2, which collapses that loop to a store and a
 * branch. The small routines do not move at any level, because call
 * overhead dominates them. The tree stays -Os; see sis_1a9cc.
 *
 * Dropping the `mem` base afterwards bought 38 cycles of 4495 and left
 * the ratio at 0.83x: both cursors were already pointers, so the base
 * only ever paid for the two loads that resolve them. It went anyway,
 * because a routine in ROM3 reaching memory through a parameter is one
 * a board cannot call without a shim. */
__attribute__((optimize("O2")))
/* NO ARGUMENTS EITHER, now, which is the ROM's own signature and what
 * collapsed rom3_18fd0. The two cells were the last thing the shim
 * pushed - 73 cycles of wrapper for two constants - and BOTH CALLERS
 * NAMED THE SAME PAIR: rom3.c passed SIS_LVLREC_ADDR and
 * SIS_REFS_ADDR, and board.c wires `.lvlrec = SIS_LVLREC_ADDR` at
 * $16ED0 and `.refs = SIS_REFS_ADDR` at $1A466. The context fields stay
 * where they are, because terrain.c's other routines still read them;
 * only this routine stopped being handed them.
 *
 * 4457 CYCLES TO 4373, 0.83x to 0.81x. TEETH: pointing the header cell
 * at the destination fails check-sub and the host test both. */
void sis_18fd0(void)
{
    const uint32_t hdrcell = SIS_LVLREC_ADDR;
    const uint32_t dst = SIS_REFS_ADDR;

    /* POINTERS, NOT OFFSETS, and the reason is the inner loop. With
     * `src` as an offset every read is a base plus an offset, so the
     * base stays live across the whole routine and holds a register;
     * GCC ran out and spilled the run's VALUE to the stack, reloading
     * it with a `move.w %sp@(6),%a2@+` on every store where the ROM
     * holds it in d1. Converting both cursors once lets the base die
     * at the top and the value live in a register, which is the same
     * fix $1ABD4's header records for the same cause. */
    const struct sis_level_header *lvl = (const struct sis_level_header *)
        SIS_AT(at_u32(hdrcell));
    const uint8_t *src = SIS_AT(rd_be32(lvl->ref_stream));
    uint8_t *out = SIS_AT(dst);
    int16_t n;

    while ((n = (int16_t)rd_be16(src)) != 0) {
        uint16_t v = rd_be16(src + 2);

        src += 4;
        /* AN END POINTER, NOT A COUNTER, so the inner loop carries one
         * live value fewer and the run's value can stay in a register.
         * $18FF2 compares signed, so a negative count writes nothing
         * while still consuming its value word - which `end` reproduces
         * by simply not being above `out`. */
        if (n > 0) {
            /* Widened BEFORE the multiply, so the product is computed
             * at pointer width rather than in `unsigned` and widened
             * after. `n` is positive here, so the conversion keeps its
             * value. */
            const uint8_t *end = out + (uintptr_t)n * 2u;

            while (out < end) {
                wr_be16(out, v);
                out += 2;
            }
        }
    }
}

/* $12010 to $1205E. The flag starts set and the loop only clears
 * it, so this answers whether record 0 matched and the other nine
 * passes cannot change that - see the header. */
static int hiscore_match(const struct sis_11ff8 *t)
{
    int flag = 1;
    unsigned int i;

    for (i = 0; i < 10u; i++) {
        uint32_t rec = t->recs + i * 8u;
        uint32_t got = bios_hiscore(t->bios_ctl, t->bios_rec,
                                    (int32_t)i);
        unsigned int k;

        for (k = 0; k < 3u; k++)
            if (at_b(got + 4u + k) != at_b(rec + 4u + k))
                flag = 0;
        if (at_u32(got) != at_u32(rec))
            flag = 0;
        if (flag != 0)
            break;
    }
    return flag;
}

void sis_11ff8(const struct sis_11ff8 *t, uint8_t rank)
{
    int matched = hiscore_match(t);
    int two = at_u16(t->w390) == 2u;
    int16_t row;
    unsigned int i;

    /* $12062 and $12066: the matched header only goes up when the
     * master word is not 2. */
    if (matched && !two) {
        bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->hdr_ok, 0x1400);
    } else {
        sis_286b0(t->text, t->hdr_no, 0x0F, two ? 3 : 9,
                  (int16_t)0x1400);
    }
    /* $120A4: where the ten rows start. */
    row = two ? 13 : 11;

    for (i = 0; i < 10u; i++) {
        /* $120B4 and $120B8: rows past the player's own rank come
         * from one entry earlier, which is what leaves its gap -
         * unless the rank is $FF, meaning there is no new entry.
         * The comparison is SIGNED. */
        int32_t pick = (int32_t)i;
        uint32_t got;
        uint32_t buf;

        if ((int8_t)(uint8_t)i > (int8_t)rank && rank != 0xFFu) // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
            pick = (int32_t)i - 1;
        got = bios_hiscore(t->bios_ctl, t->bios_rec, pick);
        buf = at_u32(t->rowbuf);
        /* $120EC to $12114: "# n " for rows 0 to 8, and "#10 " for
         * the last, which is why the leading space is skipped
         * there - the two digits take its column. */
        if (i != 9u)
            *SIS_AT(buf++) = 0x20;
        *SIS_AT(buf++) = 0x23;
        if (i == 9u) {
            *SIS_AT(buf++) = 0x31;
            *SIS_AT(buf++) = 0x30;
        } else {
            *SIS_AT(buf++) = (uint8_t)(0x30u + i + 1u);
        }
        *SIS_AT(buf++) = 0x20;
        /* $1211C copies until the byte it just moved was zero, so
         * the terminator goes across too. */
        {
            uint32_t s = got + 4u;
            uint8_t ch;

            do {
                ch = at_b(s++);
                *SIS_AT(buf++) = ch;
            } while (ch != 0);
        }
        sis_28f62(t->text, 0x0D, row, (int16_t)0x1000);
        sis_28e3c(t->text, (int32_t)at_u32(got), 0, 0x14, row, 7,
                  (int16_t)0x1000);
        row = (int16_t)(row + 1);
    }
}

/* Both flavours write the same three destinations and differ only
 * in their descriptors. */
static const uint16_t sis_11654_dst[3] = {0x3800u, 0x3000u, 0x3C00u};

void sis_11654(const struct sis_11654 *t)
{
    int16_t state = (int16_t)at_u16(t->state);
    int16_t ea = (int16_t)at_u16(t->ea);
    uint16_t shift = (state == 2) ? 0x2000u : 0u;
    const uint32_t *desc;
    uint8_t flav;
    unsigned int i;

    /* $011680: a set shift SKIPS this copy rather than moving it. */
    if (shift == 0u)
        bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->lead0, 0x1800);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->lead1,
                    (uint16_t)(0x3000u - shift));

    /* $0116B8 */
    if (state == 3)
        return;

    /* $0116BE catches -1 exactly, before the range test, so every
     * other negative falls through to flavour B's lower bound and
     * is dropped there. */
    if (ea == -1 || ea >= 0x18) {
        desc = t->fa;
        flav = 2;
    } else if (ea >= 0x0C) {
        desc = t->fb;
        flav = 1;
    } else {
        return;
    }

    for (i = 0; i < 3u; i++) {
        /* The answer is discarded: $11654 never looks at whether a
         * slot was free. */
        (void)bios_register(t->reg, t->blit, desc[i],
                            (uint16_t)(sis_11654_dst[i] - shift), 0x1E);
        /* $0116EA and $01170A pace ten frames BETWEEN the copies,
         * with none after the third. */
        if (i < 2u)
            sis_delay(10, t->tick, t->counter, SIS_AT(t->w390));
    }
    *SIS_AT(t->ee) = flav;
}

/* $01156E: state 2's full clear. */
static void sis_11452_clear(const struct sis_11452 *t)
{

    if (t->clear != NULL)
        sis_11428(t->clear);
    else
        sis_pend(t->pend, SIS_PEND_11428);
    sis_lvltable(0);
    sis_qpush(t->qc, t->qcap, 0x13);

    /* $011586: two words then three bytes, all zero. */
    at_put16(t->w0, 0);
    at_put16(t->w0 + 2u, 0);
    *SIS_AT(t->w0 + 8u) = 0;
    *SIS_AT(t->w0 + 6u) = 0;
    *SIS_AT(t->w0 + 0x0Au) = 0;

    sis_frame_wait(t->tick, t->counter);
    if (t->scatter != NULL)
        sis_18cd2(3, -2, t->scatter);
    else
        sis_pend(t->pend, SIS_PEND_18CD2);
    if (t->hs != NULL)
        sis_11ff8(t->hs, 0xFF);
    else
        sis_pend(t->pend, SIS_PEND_11FF8);
    sis_17044(t->row_src, t->row_dst);
    at_put16(t->timer, 300);

    /* $0115D4: the jingle tail, only when the flag is set. */
    if (at_b(t->jingle) != 0) {
        uint16_t pick = sis_rand(t->rng, 3);
        uint32_t id = at_u32(t->sndtab + (uint32_t)pick * 4u);

        /* $158AC reads $7(A7), so only the low byte reaches it. */
        (void)sis_sound(t->snd_dis, t->snd_latch, (uint8_t)id);
        *SIS_AT(t->jingle) = 0;
    }
}

/* $011604: state 3's two copies and the option check. */
static void sis_11452_copies(const struct sis_11452 *t)
{

    sis_lvltable(0);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->copy0, 0x3000);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->copy1, 0x3400);
    at_put16(t->timer, 200);

    /* $011630 sign-extends the option word and masks bit 14. */
    if ((at_u16(t->opt) & 0x4000u) != 0u)
        *SIS_AT(t->jingle) = 1;
}

/* $01151A: the under-eight half of state 0. */
static void sis_11452_pass(const struct sis_11452 *t)
{
    uint16_t pick;

    at_put16(t->timer, 0);
    /* $01151C toggles bit 0 in place. */
    pick = (uint16_t)(at_u16(t->toggle) ^ 1u);
    at_put16(t->toggle, pick);
    at_put32(t->ptrcell, at_u32(t->ptrtab + (uint32_t)pick * 4u));
    at_put16(t->f396, 1);

    /* NO LONGER DECLINABLE, and that is a consequence rather than a
     * choice. The call was guarded on `t->reset != NULL` so an arm
     * whose context was not wired recorded itself through sis_pend
     * instead of running with a null one. sis_slotreset needs nothing
     * wired now - all thirteen cells come from the map - so there is
     * no state in which it has to be declined, and SIS_PEND_10456 has
     * no remaining use here. */
    sis_slotreset();
    /* $1154A. BOTH are required, which an earlier version of this
     * gate got wrong by testing only `level`: sis_16ec6 dereferences
     * `b->refs` for its $18FD0 call and hands `b` straight to
     * sis_1a444, neither of them guarded. A wired level beside a null
     * build would have read a context from address zero. */
    if (t->level != NULL && t->build != NULL)
        sis_16ec6(t->level, t->build);
    else
        sis_pend(t->pend, SIS_PEND_16EC6);

    /* $011552: $10504 runs only for a master word of exactly 1,
     * while the two above it run either way. */
    if (at_u16(t->master) == 1u) {
        if (t->prep != NULL)
            sis_10504(t->prep);
        else
            sis_pend(t->pend, SIS_PEND_10504);
    }
}

/* $0114E4: the eighth-pass fill, two slots $E2 apart. */
static void sis_11452_fill(const struct sis_11452 *t)
{
    uint32_t slot = t->slots;
    unsigned int i;

    for (i = 0; i < 2u; i++) {
        /* High to low, as $0114EE through $0114F6 has it. */
        *SIS_AT(slot + 0xC2u) = 0x41;
        *SIS_AT(slot + 0xC1u) = 0x41;
        *SIS_AT(slot + 0xC0u) = 0x41;
        slot += 0xE2u;
    }
}

void sis_11452(const struct sis_11452 *t)
{
    static const uint32_t zeros[BIOS_AUDIT_ARGS] = {0, 0, 0, 0, 0, 0, 0};
    int again = 1;

    /* $011468: seven zero longs, then the $FF. Gated with the rest:
     * the staging record is 36 bytes of writable RAM and .bss has no
     * room for it below the stack's $200 headroom, so this board
     * declines the fold rather than moving the stack - which is what
     * sys1.ld's own note says to do. */
    if (t->audit != NULL)
        bios_stage_audit(t->audit, zeros);
    else
        sis_pend(t->pend, SIS_PEND_2A24);
    *SIS_AT(t->f460) = 0xFF;

    /* $011516 jumps back here after the eighth-pass fill, so this
     * dispatch runs at most twice. */
    while (again != 0) {
        int16_t state = (int16_t)at_u16(t->state);

        again = 0;

        /* $011498 and $0114A4 bound the table signed. */
        if (state < 0 || state > 3)
            break;

        if (state == 1) {
            at_put16(t->timer, 1);
        } else if (state == 2) {
            sis_11452_clear(t);
        } else if (state == 3) {
            sis_11452_copies(t);
        } else {
            uint8_t n;

            (void)sis_sound(t->snd_dis, t->snd_latch, 1);
            *SIS_AT(t->e2) = 0;
            sis_11428(t->clear);
            n = (uint8_t)(at_b(t->count) + 1u);
            *SIS_AT(t->count) = n;

            /* CMPI.B #7 then BLE: signed, and 7 itself is under. */
            if ((int8_t)n <= 7) {
                sis_11452_pass(t);
            } else {
                sis_11452_fill(t);
                at_put16(t->state, 3);
                *SIS_AT(t->count) = 0;
                again = 1;
            }
        }
    }

    /* $011648: the tail, on every path. */
    sis_11654(t->loader);
}

/* $01468A: one pass over both record sets at once - the two
 * stride-$E2 player slots and the two stride-$7C marble records. */
static void sis_1464a_slots(const struct sis_1464a *t)
{
    uint32_t slot = t->slots;
    unsigned int i;

    for (i = 0; i < 2u; i++) {
        *SIS_AT(slot + 0x18u) = 0;
        *SIS_AT(slot + 0x6Eu) = 0xFF;
        /* $014698 and $01469C, high byte first. */
        *SIS_AT(slot + 0x71u) = 0xFF;
        *SIS_AT(slot + 0x70u) = 0xFF;
        *SIS_AT(slot + 0xC2u) = 0x41;
        *SIS_AT(slot + 0xC1u) = 0x41;
        *SIS_AT(slot + 0xC0u) = 0x41;
        slot += 0xE2u;
        /* $0146B8 computes i*$7C as (i<<5)-(i<<2) on i*4. */
        *SIS_AT(t->marb + i * 0x7Cu + 0x18u) = 0;
    }
}

/* $01477E: the state-0 block, skipped entirely for a negative
 * $40000E. `full` is true only when the byte is exactly zero. */
static void sis_1464a_state0(const struct sis_1464a *t, int full)
{

    at_put16(t->master, 0);
    sis_lvltable(0);

    /* $014794: a non-zero byte skips the registration. */
    if (full != 0) {
        sis_28580(t->desc);
        (void)bios_register(t->reg, t->blit, t->desc0, 0x3400,
                            0x28);
    }

    *SIS_AT(t->f3ac) = 0;
    at_put16(t->f39e, 0x1E);
    *SIS_AT(t->f39e + 2u) = 0;
    *SIS_AT(t->f39e + 4u) = 0;

    /* $0147C6: wait until $4003AC gets one of its low two bits, or
     * $40039E goes to -1. Nothing in the loop moves either, so on
     * the board this is waiting for an interrupt. */
    while ((at_b(t->f3ac) & 3u) == 0u &&
           (int16_t)at_u16(t->f39e) != -1)
        sis_frame_wait(t->tick, t->counter);

    /* $0147EA: likewise skipped for a non-zero byte. */
    if (full != 0)
        (void)bios_dereg(t->dreg, t->desc0);
    sis_palclear();
}

/* $014816: the second block, entered only for a non-zero $4003B8.
 * See the header: the drain's own countdown cannot end it. */
static void sis_1464a_drain(const struct sis_1464a *t)
{

    sis_lvltable(0);
    (void)bios_register(t->reg, t->blit, t->desc1, 0x3400, 0x28);

    while (at_u16(t->f3b8) != 0u) {
        sis_frame_wait(t->tick, t->counter);
        /* $014842: the only way out, and it needs the cell to have
         * been brought to zero from outside. */
        if (at_u16(t->f3b8) == 0u)
            continue;
        at_put16(t->f3b8, (uint16_t)(at_u16(t->f3b8) - 1u));
        if (at_u16(t->f3b8) != 0u)
            continue;
        /* $01484A re-arms the cell this loop just drained. */
        sis_100e0(t->boot, t->vstage);
    }

    (void)bios_dereg(t->dreg, t->desc1);
    sis_palclear();
}

void sis_1464a(const struct sis_1464a *t)
{
    int8_t we;
    uint16_t cred;
    uint16_t opt;
    uint32_t rec;

    at_put16(t->w0, 0);
    at_put16(t->w2, 0);
    at_put16(t->mirror0, 0);
    at_put16(t->mirror1, 0);
    at_put16(t->wdog, 0);
    sis_1464a_slots(t);
    /* $0146D6 kicks the watchdog a second time. */
    at_put16(t->wdog, 0);
    /* $0146DC: 4(A3), cleared again inside the state-0 block. */
    *SIS_AT(t->f39e + 4u) = 0xFF;
    sis_ram_006[2] = 0;
    sis_ram_006[0] = 0;
    sis_ram_006[4] = 0;
    at_put16(t->f396, 1);
    *SIS_AT(t->f39c) = 0;
    *SIS_AT(t->f3a8) = 0xFF;
    *SIS_AT(t->f3aa) = 0xFF;
    *SIS_AT(t->f3ac) = 0;
    at_put16(t->f45c, 0);
    *SIS_AT(t->f3e2) = 0;
    *SIS_AT(t->f45e) = 0;
    *SIS_AT(t->f460) = 0xFF;
    *SIS_AT(t->f3b4) = 0;
    *SIS_AT(t->f3b2) = 0;
    *SIS_AT(t->f3ee) = 0;
    /* $01474A sign-extends the zero it just stored. */
    at_put16(t->f3ea, 0);
    *SIS_AT(t->f3e6) = 0;
    at_put32(t->f408, t->f408val);

    sis_irq_unmask();
    *SIS_AT(t->f3f0) = (uint8_t)(at_b(t->f3f0) + 1u);
    sis_armreset();

    /* $01477A: a negative byte skips the whole block. */
    we = (int8_t)at_b(t->we);
    if (we >= 0)
        sis_1464a_state0(t, (we == 0) ? 1 : 0);

    sis_28580(t->desc);
    sis_delay(0x3C, t->tick, t->counter, SIS_AT(t->master));

    if (at_u16(t->f3b8) != 0u)
        sis_1464a_drain(t);

    /* $014866: counter $B, masked to a BYTE before anything else. */
    cred = (uint16_t)((uint32_t)bios_counter(t->ctr, 0x0B) & 0xFFu);
    at_put16(t->f3de, cred);
    /* $014876 is a cmpi.w with blt, so the bound is SIGNED. */
    if ((int16_t)cred >= 0x00E0) {
        at_put16(t->f3ea, 0xFFFF);
        at_put16(t->f3de, 0xFFFF);
    } else {
        at_put16(t->f3de, (uint16_t)(cred & 3u));
    }

    *SIS_AT(t->f3f0) = (uint8_t)(at_b(t->f3f0) + 1u);

    /* $014894: counter $C, kept whole. */
    opt = (uint16_t)bios_counter(t->ctr, 0x0C);
    at_put16(t->f3dc, opt);
    /* $0148AC tests bit 15 of the sign-extended word. */
    if ((opt & 0x8000u) != 0u) {
        at_put16(t->f3dc, (uint16_t)(opt & 0x7FFFu));
        sis_pend(t->pend, SIS_PEND_4420);
        sis_pend(t->pend, SIS_PEND_428E);
    }

    /* $0148E6: the two checks are EXCLUSIVE. An empty first record
     * ends the routine's high-score work; only an occupied one
     * leads to the second. */
    rec = bios_hiscore(t->bios_ctl, t->bios_rec, 0);
    if (at_u32(rec) == 0u) {
        sis_pend(t->pend, SIS_PEND_11AD8);
    } else {
        rec = bios_hiscore(t->bios_ctl, t->bios_rec, 4);
        if (at_u32(rec) == 0u)
            sis_pend(t->pend, SIS_PEND_11AD8);
    }

    *SIS_AT(t->f3f0) = (uint8_t)(at_b(t->f3f0) + 1u);
    (void)sis_sound(t->snd_dis, t->snd_latch, 0x61);
}

void sis_pend(struct sis_pending *p, uint32_t entry)
{
    if (p->n < SIS_PEND_MAX)
        p->entry[p->n] = entry;
    ++p->n;
}

/* $011070: the sound sequence. Every callee is ported. */
static __attribute__((noinline)) void sis_1101e_s5(const struct sis_1101e *restrict t)
{

    *SIS_AT(t->slots + 0x6Eu) = 0xFF;
    (void)sis_sound(t->snd_dis, t->snd_latch, 2);
    (void)sis_sound(t->snd_dis, t->snd_latch, 0);
    *SIS_AT(t->f3e2) = 0;
    sis_11428(t->clear);
    /* $01109C: 1 against $400396, so exactly 1 picks $62. */
    (void)sis_sound(t->snd_dis, t->snd_latch,
                    (at_u16(t->master + 6u) == 1u) ? 0x62u : 0x63u);
    /* $0110C4 sign-extends the ROM byte into the word. */
    at_put16(t->master + 4u, (uint16_t)(int16_t)(int8_t)at_b(t->seed));
    sis_slotreset();
    sis_16ec6(t->level, t->build);
    sis_10504(t->prep);
    at_put16(t->master, 0);
}

/* $0110EA: attract. All of the logic is this routine's own; only
 * $28232 and $10FCE are missing and neither answer is used. */
static __attribute__((noinline)) void sis_1101e_s1(const struct sis_1101e *restrict t)
{
    int16_t ea = (int16_t)at_u16(t->f3e2 + 8u);

    /* $0110EA: flavour 1 with the threshold at or above $18 drops
     * the three flavour-B descriptors and forces the kick. */
    if (at_b(t->f3e2 + 0xCu) ==1u && ea >= 0x18) {
        unsigned int i;

        for (i = 0; i < 3u; i++)
            (void)bios_dereg(t->dreg, t->dereg[i]);
        at_put16(t->timer, 0xFFFF);
    } else if (at_b(t->f3e2 + 0xCu) ==0u && ea >= 0x0C) {
        /* $01112C: flavour 0 forces the kick with no dereg. */
        at_put16(t->timer, 0xFFFF);
    }

    /* $011142 */
    if ((int16_t)at_u16(t->timer) == -1) {
        if (at_u16(t->master + 2u) == 2u) {
            sis_11654(t->loader);
        } else {
            *SIS_AT(t->slots + 0x6Eu) = 0xFF;
            at_put16(t->master + 2u, 2);
            /* Gated like every other sub-context in this file; this
             * one was not, and arm 1 only started running once
             * $117B2 moved the master word off 0. A null here is a
             * context AT ADDRESS ZERO, so sis_11452 would have read
             * its thirty fields out of BIOS ROM and carried on -
             * silently, since the 68010 has no MMU to object. */
            if (t->setupm != NULL)
                sis_11452(t->setupm);
            else
                sis_pend(t->pend, SIS_PEND_11452);
        }
        at_put16(t->timer, 0);
    }

    sis_pend(t->pend, SIS_PEND_28232);

    /* $011176: a positive timer counts down, and reaching zero
     * rotates the setup word. $011188's CMP.W against 2 with BGE
     * leaves 2 alone and clears only once it has passed 2. */
    if ((int16_t)at_u16(t->timer) > 0) {
        uint16_t n = (uint16_t)(at_u16(t->timer) - 1u);

        at_put16(t->timer, n);
        if (n == 0u) {
            uint16_t s = (uint16_t)(at_u16(t->master + 2u) + 1u);

            if ((int16_t)s > 2)
                s = 0;
            at_put16(t->master + 2u, s);
            /* The sibling of the gate above. clang-analyzer found
             * this one as soon as that gate taught it the field can
             * be null, which is a better reviewer than I was. */
            if (t->setupm != NULL)
                sis_11452(t->setupm);
            else
                sis_pend(t->pend, SIS_PEND_11452);
        }
    }

    /* $01119C: the frame driver runs only with the setup word at
     * zero and the master word still 1. */
    if (at_u16(t->master + 2u) == 0u && at_u16(t->master) == 1u)
        sis_10fce(t->frame);
}

/* $011202: the end of a game. */
static __attribute__((noinline)) void sis_1101e_s2(const struct sis_1101e *restrict t)
{
    uint32_t args[BIOS_AUDIT_ARGS];
    int32_t first;

    *SIS_AT(t->master + 0x1Cu) = 0;
    /* $01120A: $4003A4 of exactly 1 makes the index 2. */
    first = (at_b(t->master + 0x14u) == 1u) ? 2 : 1;

    args[0] = at_u32(t->slots + 0xBCu);
    args[2] = at_u32(t->slots + 0x19Eu);
    if (at_u16(t->master + 6u) == 1u) {
        /* $011218 and $01122C: both indices collapse to zero. */
        args[1] = 0;
        args[3] = 0;
    } else {
        args[1] = (uint32_t)first;
        args[3] = (uint32_t)(3 - first);
    }
    /* The three tallies are sign-extended bytes. */
    args[4] = (uint32_t)(int32_t)(int8_t)at_b(t->t54);
    args[5] = (uint32_t)(int32_t)(int8_t)at_b(t->t56);
    args[6] = (uint32_t)(int32_t)(int8_t)at_b(t->t58);
    bios_stage_audit(t->audit, args);

    *SIS_AT(t->f3e2 + 0xEu) = (uint8_t)(at_b(t->f3e2 + 0xEu) + 1u);
    if (t->clear != NULL)
        sis_11428(t->clear);
    else
        sis_pend(t->pend, SIS_PEND_11428);
    sis_lvltable(0);

    /* The two $4686 answers feed only the block at $0112B6, which
     * $0112AE's compare against 9 makes unreachable. The calls are
     * recorded because the ROM makes them; nothing acts on them. */
    sis_pend(t->pend, SIS_PEND_4686);
    sis_pend(t->pend, SIS_PEND_4686);

    /* These two answers DO matter - they gate the trailing $11452 -
     * so that call is the one thing this arm cannot do yet. */
    sis_pend(t->pend, SIS_PEND_11B18);
    sis_pend(t->pend, SIS_PEND_11B18);

    at_put16(t->master + 4u, 1);
    at_put16(t->master, 1);
    /* $0112EE: a threshold of -1 is left alone and the budget call
     * is skipped entirely. */
    if ((int16_t)at_u16(t->f3e2 + 8u) != -1)
        at_put16(t->f3e2 + 8u, (uint16_t)bios_budget(t->bios));
    sis_288f8(t->sndpick);
    *SIS_AT(t->f3e2 + 2u) = 0;
    at_put16(t->master + 2u, 2);
    at_put16(t->timer, 0x96);
}

/* $011332: transition and cleanup. */
static __attribute__((noinline)) void sis_1101e_s3(const struct sis_1101e *restrict t)
{
    uint16_t n;

    sis_diesound();
    at_put16(t->f768, 0xFFFF);
    /* $011342: exactly 3 adds the $11 jingle. */
    if (at_u16(t->master + 4u) == 3u)
        (void)sis_sound(t->snd_dis, t->snd_latch, 0x11);
    sis_ram_006[2] = 0;
    sis_ram_006[0] = 0;
    sis_ram_006[4] = 0;
    *SIS_AT(t->master + 0xAu) = 1;
    *SIS_AT(t->f3e2 + 0xEu) = (uint8_t)(at_b(t->f3e2 + 0xEu) + 1u);
    n = (uint16_t)(at_u16(t->master + 4u) + 1u);
    at_put16(t->master + 4u, n);

    sis_pend(t->pend, SIS_PEND_118D2);

    *SIS_AT(t->f460) = 0xFF;
    sis_frame_wait(t->tick, t->counter);
    sis_palclear();
    sis_12186(t->vclear);
    sis_28580(t->desc);
    sis_28c7e(t->text, 0);
    sis_28ca6(t->olist);

    /* $0113B6 is a CMP.W against 5 with BGE, so 5 itself is still
     * under the bound. */
    if ((int16_t)n <= 5) {
        sis_10504(t->prep);
        at_put16(t->master, 0);
    } else {
        at_put16(t->master, 6);
    }
}

/* $0113D0: the re-entry clear. */
static __attribute__((noinline)) void sis_1101e_s6(const struct sis_1101e *restrict t)
{

    sis_ram_006[2] = 0;
    sis_ram_006[0] = 0;
    sis_ram_006[4] = 0;
    sis_12174(t->play);
    sis_lvltable(0);
    (void)sis_sound(t->snd_dis, t->snd_latch, 0x1B);
    *SIS_AT(t->f3e2 + 6u) = 0;
    sis_pend(t->pend, SIS_PEND_18A88);
    sis_delay(0xB4, t->tick, t->counter, SIS_AT(t->master));
    *SIS_AT(t->f3e2) = 0;
    at_put16(t->master, 2);
}

/* $10FCE. See machine.h: the order is the routine. */
void sis_1a236(const struct sis_1a236 *t)
{
    const uint8_t (*levels)[4] =
        (const uint8_t (*)[4])SIS_AT(SIS_LEVEL_DIR_ADDR);
    int16_t idx;
    int d6 = 0;

    /* THE FIVE CELLS ARE THE MAP'S. $1A238, $1A23E and $1A244 are
     * three `clr.w`/`move.w` instructions with the address in the
     * instruction, and $1A258 adds the directory base as an immediate;
     * none of the five was ever a caller's. */
    at_put16(SIS_LEVEL_ADDR, 0);
    at_put16(SIS_ACCESS_IDX_ARG_ADDR, 0);
    at_put16(SIS_ACCESS_FIXED_ARG_ADDR, 1);
    /* Re-read of the word just cleared, so the index is always
     * zero. Kept as the read the ROM makes. */
    idx = (int16_t)at_u16(SIS_LEVEL_ADDR);
    /* THE DIRECTORY INDEXED BY THE LEVEL, which is the whole of
     * $1A24C through $1A260: `levels[idx]` is the four-byte entry and
     * rd_be32 decodes it. The ROM does not bound the index and
     * neither does this. */
    at_put32(SIS_LVLREC_ADDR, rd_be32(levels[idx]));
    sis_28c7e(t->textbase, 0);
    sis_12174(t->play);
    sis_16f6c(t->playw, t->tiles, &d6);
    sis_tablecopy(t->copy);
}

void sis_11ad8(uint32_t tab, int8_t first, struct sis_428e_calls *stage)
{
    uint8_t i = (uint8_t)first;
    uint32_t p = tab + (uint32_t)((int32_t)first * 8);

    /* The test comes BEFORE the body, so an argument of 10 hands
     * over nothing at all. */
    while (i != 10u) {
        if (stage->n < 10u) {
            stage->idx[stage->n] = (uint32_t)(int32_t)(int8_t)i;
            stage->ptr[stage->n] = p;
        }
        ++stage->n;
        p += 8u;
        i = (uint8_t)(i + 1u);
    }
}

void sis_10fce(const struct sis_10fce *t)
{

    if (t->scroll != NULL)
        sis_13ee6(t->scroll);
    else
        sis_pend(t->pend, SIS_PEND_13EE6);
    if (t->sup != NULL)
        sis_251de(t->sup);
    else
        sis_pend(t->pend, SIS_PEND_251DE);
    /* NO LONGER DECLINABLE, the same consequence sis_slotreset's call
     * above records: the guard existed so an arm whose context was not
     * wired reported itself through sis_pend rather than running with a
     * null one, and sis_189e2 has no context to wire. Its three cells -
     * the level word, sis_hudrec and the slot count - are all map cells
     * the ROM holds as immediates, so there is no state in which it has
     * to be declined. SIS_PEND_189E2 has no remaining use here. */
    sis_189e2();
    if (t->marb != NULL)
        sis_158cc(1, t->marb);
    else
        sis_pend(t->pend, SIS_PEND_158CC);
    if (t->foe != NULL)
        sis_foeall(t->foes, t->foe);
    else
        sis_pend(t->pend, SIS_PEND_1493C);
    /* $10FEC */
    *SIS_AT(t->heart) = (uint8_t)(at_b(t->heart) + 1u);
    /* NO GATE, as for sis_1912c just below: sis_acidall takes no
     * context now - the array base, the count and the stride are all
     * $17230's and $1725A's own - so there is nothing a board could
     * fail to wire and nothing to decline. */
    sis_acidall();
    /* NO GATE: sis_1912c takes no context, so there is nothing left to
     * decline. The `recs` pointer existed to be NULL on a board that
     * had not wired struct sis_1912c's one field, and that field went
     * when sis_facing stopped needing one. Called the way sis_palclear
     * is. */
    sis_1912c();
    if (t->pub != NULL)
        sis_19baa(t->pub);
    else
        sis_pend(t->pend, SIS_PEND_19BAA);
    if (t->wave != NULL)
        sis_1844a(t->wave);
    else
        sis_pend(t->pend, SIS_PEND_1844A);
    if (t->helper != NULL)
        sis_12fd0(t->helper);
    else
        sis_pend(t->pend, SIS_PEND_12FD0);
    /* $11010 */
    *SIS_AT(t->heart) = (uint8_t)(at_b(t->heart) + 1u);
    if (t->score != NULL)
        sis_28624(t->score);
    else
        sis_pend(t->pend, SIS_PEND_28624);
}

void sis_1101e(const struct sis_1101e *restrict t)
{
    int16_t state = (int16_t)at_u16(t->master);

    /* $011034 and $01104C bound the table signed, and the tail is a
     * bare rts, so out of range does nothing at all. */
    if (state < 0 || state > 6)
        return;

    switch (state) {
    case 0:
        sis_10fce(t->frame);
        break;
    case 1:
        sis_1101e_s1(t);
        break;
    case 2:
        sis_1101e_s2(t);
        break;
    case 3:
        sis_1101e_s3(t);
        break;
    case 4:
        /* $0111C2: the byte is saved before the clear, and the
         * restore belongs to the master-word-zero tail. That tail
         * branches on what $16A20 did to the master word, so this
         * arm stops at the record - see the header. */
        sis_ram_006[2] = 0;
        *SIS_AT(t->master + 0xAu) = 1;
        sis_frame_wait(t->tick, t->counter);
        sis_pend(t->pend, SIS_PEND_16A20);
        break;
    case 5:
        sis_1101e_s5(t);
        break;
    default:
        sis_1101e_s6(t);
        break;
    }
}

/* The row index both halves derive the same way: the camera
 * total less the record's +0x10 word, shifted down three, with
 * the low bit of the direction adding a page. */
static int16_t scroll_row(const struct sis_13ee6 *t)
{
    uint32_t pib = at_u32(t->pib);
    int32_t d = (int32_t)at_u32(t->total)
                - (int32_t)(int16_t)at_u16(pib + 0x10u);
    uint32_t shifted = (uint32_t)(d >> 3) & 0x7FFFu;
    int16_t row = (int16_t)(shifted - 1u);

    if (at_b(t->dir) == 1u)
        row = (int16_t)(row + 0x20);
    return row;
}

/* The paint half. Build one row into `rowbuf` and blit it into
 * the playfield at the camera's row. */
static void scroll_paint(const struct sis_13ee6 *t)
{
    int16_t row;
    uint32_t dest;
    unsigned int i;

    (void)sis_2ffb8(t->bank, (int16_t)at_u16(SIS_ACCESS_FIXED_ARG_ADDR));
    row = scroll_row(t);
    if (row >= 0) {
        uint32_t pib = at_u32(t->pib);
        int d6 = 0;

        if (t->tiles != NULL) {
            uint32_t off = (uint32_t)(int32_t)row;
            uint32_t w = (uint32_t)(int32_t)(int16_t)
                             at_u16(at_u32(pib + 4u) + off * 2u);
            uint32_t bits = w + t->bits;
            uint32_t pen = at_b(at_u32(pib + 0x2Au) + off) + t->pens;

            sis_decode_tile(t->rowbufp, SIS_AT(bits), SIS_AT(pen),
                            t->tiles->tA, t->tiles->tB, &d6);
        } else {
            ++t->calls->paint;
        }
    }

    /* $14094: the destination walks a page either side of the
     * camera row, wrapping within the two pages. */
    dest = t->vram
           + (uint32_t)((((int32_t)(int16_t)at_u16(t->scroll) >> 3) << 6)
                        * 2)
           - 0x7Au;
    if (at_b(t->dir) == 1u) {
        dest += 0x1000u;
        if ((int32_t)dest > (int32_t)(t->vram + 0x1FFFu))
            dest -= 0x2000u;
    } else if ((int32_t)dest < (int32_t)t->vram) {
        dest += 0x2000u;
    }
    for (i = 0; i < 0x24u; i++)
        at_put16(dest + i * 2u, at_u16(t->rowbuf + i * 2u));

    *SIS_AT(t->rowreq) = 0;
    (void)sis_2ffb8(t->bank, (int16_t)at_u16(SIS_ACCESS_IDX_ARG_ADDR));
}

/* The step the ramp picks, or 0 for "inside the band". `up`
 * says which way the camera is heading, which flips every
 * comparison and swaps which threshold pairs with which. */
static uint8_t scroll_step(const struct sis_13ee6 *t,
                           int16_t acc, int up)
{
    int16_t hi = (int16_t)at_u16(t->tab + 6u);   /* 72 */
    int16_t lo = (int16_t)at_u16(t->tab + 8u);   /* 168 */
    int16_t near = (int16_t)at_u16(t->tab + 0xAu);
    int16_t far = (int16_t)at_u16(t->tab + 0xCu);

    if (up) {
        if ((int32_t)acc < (int32_t)hi - far)
            return at_b(t->tab + 4u);
        if ((int32_t)acc < (int32_t)hi - near)
            return at_b(t->tab + 2u);
        if (acc > hi)
            return at_b(t->tab);
    } else {
        if ((int32_t)acc > (int32_t)far + lo)
            return at_b(t->tab + 4u);
        if ((int32_t)acc > (int32_t)near + lo)
            return at_b(t->tab + 2u);
        if (acc < lo)
            return at_b(t->tab);
    }
    return 0;
}

void sis_13ee6(const struct sis_13ee6 *t)
{
    int16_t hi;
    int16_t lo;
    int16_t seed;
    int16_t acc;
    int16_t d5;
    int16_t d6;
    int8_t d4 = 0;
    uint8_t p;
    int up;
    int moved;

    if (at_b(t->rowreq) != 0u)
        scroll_paint(t);

    /* Two tests, not one: a gated frame still runs when armed. */
    if ((at_u32(t->gate) & 7u) != 0u && at_b(t->armed) == 0u)
        return;

    hi = (int16_t)at_u16(t->tab + 6u);
    lo = (int16_t)at_u16(t->tab + 8u);
    seed = at_u16(t->state) == 4u ? (int16_t)0x9000 : (int16_t)0x7000;
    acc = seed;
    for (p = 0; (int16_t)(int8_t)p != (int16_t)at_u16(t->nplay); p++) {
        uint32_t s = t->slots + (uint32_t)p * 0xE2u;
        int16_t w = (int16_t)at_u16(s + 0x20u);
        uint8_t md = at_b(s + 0x1Au);

        if (at_b(s + 0x18u) != 1u)
            continue;
        if (at_b(s + 0x36u) == 2u && (int32_t)at_u32(s + 8u) <= 0)
            continue;
        if (md != 0u && md != 1u && md != 4u && md != 5u && md != 3u)
            continue;
        /* State 4 keeps the largest, everything else the
         * smallest. */
        if (at_u16(t->state) == 4u) {
            if (w > acc)
                acc = w;
        } else if (w < acc) {
            acc = w;
        }
    }

    if (acc == seed && at_b(t->armed) == 0u)
        return;
    if (acc == seed) {
        /* Armed and unmoved: fall back on the latched target,
         * picking one off the table when there is none. */
        if (at_u16(t->pendw) == 0u) {
            int one = at_b(t->step) == at_b(t->tab + 4u);
            int two = at_b(t->step) == at_b(t->tab + 2u);
            int16_t far = (int16_t)at_u16(t->tab + 0xCu);
            int16_t near = (int16_t)at_u16(t->tab + 0xAu);
            int32_t v;

            if (one)
                v = at_b(t->dir) == 1u ? (int32_t)hi - far
                                      : (int32_t)far + lo;
            else if (two)
                v = at_b(t->dir) == 1u ? (int32_t)hi - near
                                      : (int32_t)near + lo;
            else
                v = at_b(t->dir) == 1u ? (int32_t)hi : (int32_t)lo;
            at_put16(t->pendw, (uint16_t)v);
        }
        acc = (int16_t)at_u16(t->pendw);
    } else {
        at_put16(t->pendw, 0);
    }

    d5 = (int16_t)at_u16(t->scroll);
    d6 = (int16_t)at_u16(t->h97e);
    /* Which way: below the high threshold climbs, above it
     * falls, and an armed frame keeps whichever way it was
     * already going. */
    up = acc < hi || (at_b(t->armed) != 0u && at_b(t->dir) == 1u);
    if (acc >= hi && at_b(t->armed) != 0u && at_b(t->dir) != 1u)
        up = 0;
    moved = 0;
    if (up) {
        uint8_t s = scroll_step(t, acc, 1);

        if (s != 0u)
            *SIS_AT(t->step) = s;
        d5 = (int16_t)(d5 + (int16_t)(int8_t)at_b(t->step));
        if (d5 > 0x1FF)
            d5 = (int16_t)(d5 - 0x200);
        d6 = (int16_t)(d6 + (int16_t)(int8_t)at_b(t->step));
        d4 = 1;
        moved = 1;
    } else if (acc > lo || (at_b(t->armed) != 0u && at_b(t->dir) == 0xFFu)) {
        uint8_t s = scroll_step(t, acc, 0);

        if (s != 0u)
            *SIS_AT(t->step) = s;
        d5 = (int16_t)(d5 - (int16_t)(int8_t)at_b(t->step));
        if (d5 < 0)
            d5 = (int16_t)(d5 + 0x200);
        d6 = (int16_t)(d6 - (int16_t)(int8_t)at_b(t->step));
        d4 = -1;
        moved = 1;
    }

    if (moved) {
        uint32_t pib = at_u32(t->pib);

        /* The ROM keeps these two bounds in separate arms, one
         * per direction, and both arms do the same three
         * things: disarm and put the camera back where it was.
         * One test here, which is the same behavior. */
        int over = up
            ? (int32_t)d6 > (int32_t)(int16_t)at_u16(pib + 0x12u)
                                + (int32_t)(int16_t)at_u16(pib + 0x10u)
            : d6 < (int16_t)at_u16(pib + 0x10u);

        if (over) {
            *SIS_AT(t->armed) = 0;
            d6 = (int16_t)at_u16(t->h97e);
            d5 = (int16_t)at_u16(t->scroll);
        } else if (((int16_t)at_u16(t->scroll) >> 3) != (d5 >> 3)) {
            *SIS_AT(t->rowreq) = 1;
        }
    }

    /* The move test compares the word against the long that
     * contains it, so it only fires when the camera actually
     * stepped. */
    if ((int32_t)d6 != (int32_t)at_u32(t->total)) {
        if (t->trans != NULL)
            sis_144e4((int)d6, (int)at_u32(t->total), t->trans);
        else
            ++t->calls->trans;
        at_put16(t->scroll, (uint16_t)d5);
        at_put32(t->total, (uint32_t)(int32_t)d6);
        if (at_u16(t->pendw) != 0u) {
            int16_t v = (int16_t)at_u16(t->pendw);
            int16_t s = (int16_t)(int8_t)at_b(t->step);

            at_put16(t->pendw, (uint16_t)(at_b(t->dir) == 1u ? v + s : v - s));
        }
        *SIS_AT(t->armed) = 1;
        *SIS_AT(t->dir) = (uint8_t)d4;
    }

    if (acc == seed)
        return;
    /* Past either threshold by $10, heading that way, disarms.
     * The ROM spells the two directions as separate arms with
     * the same body, as above. */
    if (((int32_t)acc > (int32_t)hi + 0x10 && at_b(t->dir) == 1u) ||
        ((int32_t)acc < (int32_t)lo - 0x10 && at_b(t->dir) == 0xFFu))
        *SIS_AT(t->armed) = 0;
}

void sis_18a88(const struct sis_18a88 *t)
{
    uint8_t p = 0;

    sis_18cd2(0x1C, -1, t->scatter);
    *SIS_AT(t->heart) = (uint8_t)(at_b(t->heart) + 1u);
    while ((int16_t)(int8_t)p != (int16_t)at_u16(t->nplay)) {
        uint32_t s = t->slots + (uint32_t)p * 0xE2u;
        uint16_t a1;
        uint16_t a2;
        int16_t v;
        int32_t bonus;

        if (at_b(s + 0x18u) != 3u) {
            p++;
            continue;
        }
        *SIS_AT(t->rounds) = (uint8_t)(at_b(t->rounds) + 1u);
        sis_28c7e(t->textbase, 0);
        *SIS_AT(t->heart) = (uint8_t)(at_b(t->heart) + 1u);

        /* Swapped by +0x19, not chosen by it. */
        a1 = at_b(s + 0x19u) != 0u ? 0x1400u : 0x1000u;
        a2 = at_b(s + 0x19u) != 0u ? 0x1000u : 0x1400u;
        bios_stage_blit(t->blit, BIOS_BLIT_GLYPH, t->desc_a, a1);
        bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->desc_b, a2);
        if (at_u16(t->nplay) == 2u)
            sis_286b0(t->text,
                      at_u32(t->strtab + (uint32_t)p * 4u), 0x0C, 5,
                      (int16_t)(p != 0u ? 0x2400u : 0x2000u));

        bonus = 0x4E20;
        v = (int16_t)at_u16(s + 0x6Au);
        if (v > 0x63)
            v = 0x63;
        sis_28e3c(t->text, v,1, 0x0A, 0x0F, 2, (int16_t)a1);
        bonus += (int32_t)v * 0x3E8;
        sis_28e3c(t->text, (int32_t)v * 0x3E8, 0, 0x21, 0x0F, 5,
                  (int16_t)a2);
        *SIS_AT(t->heart) = (uint8_t)(at_b(t->heart) + 1u);

        v = (int16_t)at_u16(s + 0xD2u);
        if (v > 0x14)
            v = 0x14;
        sis_28e3c(t->text, v,0, 0x0C, 0x11, 2, (int16_t)a1);
        bonus -= (int32_t)v * 0x3E8;
        sis_28e3c(t->text, (int32_t)v * 0x3E8, 0, 0x21, 0x11, 5,
                  (int16_t)a2);
        sis_28e3c(t->text, bonus,0, 0x20, 0x13, 6, (int16_t)a2);
        *SIS_AT(t->heart) = (uint8_t)(at_b(t->heart) + 1u);
        bios_stage_blit(t->blit, BIOS_BLIT_GLYPH, t->desc_c, a1);
        bios_stage_blit(t->blit, BIOS_BLIT_GLYPH, t->desc_d, a1);

        /* Subtract first, credit the full 250 either way. */
        while (bonus > 0) {
            bonus -= 250;
            sis_accum((struct sis_player_rec *)(void *)(SIS_AT(s)), 250, t->accflag);
            sis_28e3c(t->text, bonus,0, 0x20, 0x13, 6, (int16_t)a2);
            sis_28eb2(t->text, (int32_t)at_u32(s + 0xBCu), 0, 0x17,
                      0x18, 7, (int16_t)a1);
            sis_delay(2, t->tick, t->counter, t->master);
        }
        sis_delay(0x5A, t->tick, t->counter, t->master);
        p++;
    }
}

/* The player walk both halves of $118D2 make: the ROM compares
 * the sign-extended index byte against the count word with a
 * `bne`, which is not a less-than. */
static int score_next(uint32_t nplay, uint8_t p)
{
    return (int16_t)(int8_t)p != (int16_t)at_u16(nplay);
}

void sis_118d2(const struct sis_118d2 *t)
{
    int32_t score[2];
    uint8_t p;

    at_put16(t->cram + 0x00u, 0);
    at_put16(t->cram + 0x08u, 0);
    at_put16(t->cram + 0x3Au, 0);
    at_put16(t->cram + 0x10u, 0);
    at_put16(t->cram + 0x18u, 0);
    at_put16(t->cram + 0x12u, 0xAFFFu);
    at_put16(t->cram + 0x1Au, 0xAFFFu);
    at_put16(t->cram + 0x16u, 0xF00Fu);
    at_put16(t->cram + 0x1Eu, 0xAF00u);

    score[0] = 0;
    score[1] = 0;
    for (p = 0; score_next(t->nplay, p); p++) {
        uint32_t s = t->slots + (uint32_t)p * 0xE2u;
        uint16_t attr = p != 0u ? 0x2400u : 0x2000u;
        int16_t v;
        int32_t sc;

        if (at_b(s + 0x18u) != 3u)
            continue;
        *SIS_AT(s + 0xD8u) = 0;
        *SIS_AT(s + 0x71u) = 0xFF;
        *SIS_AT(s + 0x70u) = 0;
        bios_stage_blit(t->blit, BIOS_BLIT_WORDS,
                        p != 0u ? t->desc1 : t->desc0, attr);
        v = (int16_t)at_u16(s + 0x6Au);
        if (v > 0x63)
            v = 0x63;
        sc = (int32_t)v * 0x64;
        /* Two locals, two scores: see the header on the third. */
        if (p < 2u)
            score[p] = sc;
        sis_28e3c(t->text, sc,0,
                  (int16_t)(int8_t)at_b(t->coltab + (uint32_t)p), 4, 5,
                  (int16_t)attr);
    }

    sis_delay(0x28, t->tick, t->counter, t->master);
    {
        uint32_t i = (uint32_t)(int32_t)((int16_t)at_u16(t->level) - 1);

        (void)sis_sound(t->snd_dis, t->snd_latch,
                        (uint8_t)at_u32(t->sndtab + i * 4u));
    }
    if ((int16_t)at_u16(t->level) < 6) {
        if (t->lvl != NULL)
            sis_16ec6(t->lvl, t->build);
        else
            sis_pend(t->pend, SIS_PEND_16EC6);
    }

    for (p = 0; score_next(t->nplay, p); p++) {
        uint32_t s = t->slots + (uint32_t)p * 0xE2u;

        if (at_b(s + 0x18u) != 3u)
            continue;
        *SIS_AT(s + 0x70u) = 0xFF;
        sis_accum((struct sis_player_rec *)(void *)(SIS_AT(s)),
                  p < 2u ? score[p] : 0, t->accflag);
    }

    at_put16(t->cram + 0x00u, 0xAFFFu);
    at_put16(t->cram + 0x08u, 0xAFFFu);
    at_put16(t->cram + 0x3Au, 0xAFFFu);
    at_put16(t->cram + 0x06u, 0xF00Fu);
    at_put16(t->cram + 0x0Eu, 0xAF00u);
    at_put16(t->cram + 0x10u, 0xAFFFu);
    at_put16(t->cram + 0x18u, 0xAFFFu);
    at_put16(t->cram + 0x12u, 0);
    at_put16(t->cram + 0x1Au, 0);
}

void sis_117b2_boot(const struct sis_117b2 *t)
{

    *SIS_AT(t->f3f4) = 0;
    *SIS_AT(t->f3f2) = 0;
    *SIS_AT(t->heart) = 0;
    if (t->cold != NULL)
        sis_1464a(t->cold);
    else
        sis_pend(t->pend, SIS_PEND_1464A);
    at_put16(t->attract, 1);
    *SIS_AT(t->f3e4) = 0;
    at_put16(t->round, 1);
    at_put16(t->f392, 0);
    if (t->setup != NULL)
        sis_11452(t->setup);
    else
        sis_pend(t->pend, SIS_PEND_11452);
}

void sis_117b2_frame(const struct sis_117b2 *t)
{
    const struct sis_boot *b = t->boot;
    int16_t w;

    *SIS_AT(t->heart) = (uint8_t)(at_b(t->heart) + 1u);
    *SIS_AT(t->c16) = 0;
    *SIS_AT(t->c14) = 0;
    if (t->master != NULL)
        sis_1101e(t->master);
    else
        sis_pend(t->pend, SIS_PEND_1101E);

    /* The step ONTO -1 is what fires, so a word already negative
     * is left where it is. */
    w = (int16_t)at_u16(t->snd);
    if (w >= 0) {
        w = (int16_t)(w - 1);
        at_put16(t->snd, (uint16_t)w);
        if (w < 0) {
            (void)sis_sound(t->snd_dis, t->snd_latch, 0x13);
            *SIS_AT(t->flags) = (uint8_t)(at_b(t->flags) | 4u);
        }
    }

    if (at_b(b->flag) != 0u) {
        *SIS_AT(b->flag) = (uint8_t)(at_b(b->flag) - 1u);
        if (at_b(b->flag) == 0u)
            *SIS_AT(b->count) = (uint8_t)(at_b(b->count) + 1u);
    } else if ((at_u32(t->coin) & 7u) == 0u) {
        /* The branch IS the sound call's answer: latched sets the
         * flag, suppressed bumps the count. */
        if (sis_sound(t->snd_dis, t->snd_latch, 7) != 0)
            *SIS_AT(b->flag) = 4;
        else
            *SIS_AT(b->count) = (uint8_t)(at_b(b->count) + 1u);
    }

    /* Signed, and `ble`, so 8 does not trip it. */
    if ((int8_t)at_b(b->count) > 8) {
        if (t->vstage != NULL)
            sis_100e0(b, t->vstage);
        else
            sis_pend(t->pend, SIS_PEND_100E0);
        *SIS_AT(b->flag) = 0;
        *SIS_AT(b->count) = 0;
    }

    if (at_u16(b->timer) != 0u) {
        at_put16(b->timer, (uint16_t)(at_u16(b->timer) - 1u));
        if (at_u16(b->timer) == 0u) {
            if (t->vstage != NULL)
                sis_100e0(b, t->vstage);
            else
                sis_pend(t->pend, SIS_PEND_100E0);
        }
    }

    /* $11A8A pushes one bound and does not pop it until after the
     * builder, so both calls see it; only the PRNG reads it. */
    (void)sis_rand(t->rand_state, 0x100);
    /* THE GATE MOVED FROM `bt` TO `pg`, because `bt` is gone:
     * struct sis_btables held thirteen instruction operands and
     * nothing a caller chooses. The page cursors are the thing a
     * caller must still supply - they are POINTER CELLS the
     * builder writes through - so a context without them is the
     * one that cannot build. */
    if (t->pg != NULL)
        (void)sis_build(t->list, at_u16(t->opt), at_b(t->buildb),
                        t->pg, t->count);
    else
        sis_pend(t->pend, SIS_PEND_26F3E);

    if (at_b(t->c16) == 0u)
        sis_frame_wait(t->tick, t->counter);
    *SIS_AT(t->f39a) = 1;
    sis_frame_wait(t->tick, t->counter);
}

/* There is deliberately no sis_117b2() joining the two halves. It
 * existed, unreachable - nothing in src/ or tests/ called it, since
 * a board cannot enter an infinite loop and return - and an
 * unreachable symbol at a ROM-named address misrepresents the
 * port's entry to anything mapping names to addresses.
 * tests/phosphor/ab_calls.rhai reported $117B2 as a routine only the
 * real ROM runs for exactly that reason, while sis_117b2_boot and
 * sis_117b2_frame were running all along. The shape it documented is
 * in machine.h above struct sis_117b2. */

/* The frame counter, read through volatile a byte at a time so
 * the compiler cannot lift the whole long out of the wait. */
static uint32_t frame_long(volatile const uint8_t *p)
{
    uint32_t a = p[0];
    uint32_t b = p[1];
    uint32_t c = p[2];
    uint32_t d = p[3];

    return (a << 24) | (b << 16) | (c << 8) | d;
}

void sis_1a286(const struct sis_1a286 *t)
{
    uint32_t seen;
    unsigned int i;

    /* The entry spin wants the bit SET; the tail below wants it
     * clear. Same bit, opposite senses. */
    while ((*t->sw & 1u) == 0u) {
    }
    sis_28c7e(t->textbase, 0);
    sis_tablecopy(t->copy);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->desc0, 0x2000u);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->desc1, 0x2000u);
    /* Pointers, not trampolines: the words BEHIND $1D8 and $1DC
     * are what gets cleared. */
    at_put16(at_u32(t->cell1dc), 0);
    at_put16(at_u32(t->cell1d8), 0);

    seen = frame_long(t->frames);
    while (frame_long(t->frames) == seen) {
    }

    at_put16(t->latch, 0);
    for (i = 0; i < 8u; i++) {
        at_put16(t->mobx + i * 2u, (uint16_t)(0x400u + 0x200u * i));
        at_put16(t->mob + i * 2u, 0x1401u);
        at_put16(t->mobc + i * 2u, (uint16_t)(0x800u * i + 1u));
        /* 1 through 7, and then 7 again. */
        at_put16(t->moby + i * 2u, (uint16_t)(i < 7u ? i + 1u : 7u));
    }
    for (i = 0; i < 4u; i++)
        at_put16(t->slip + i * 8u, (uint16_t)(0x1000u * i + 0x10u));

    while ((*t->sw & 1u) != 0u) {
        seen = frame_long(t->frames);
        while (frame_long(t->frames) == seen) {
        }
    }
}

void sis_2ff28(void)
{
    at_put16(SIS_SLAP_DST, at_u16(SIS_SLAP_SRC));
}

void sis_2ff40(int16_t sel)
{
    uint32_t off = (uint32_t)(int32_t)(int16_t)(sel * 2);

    at_put16(SIS_SLAP_DST + off, at_u16(SIS_SLAP_SRC));
}

uint16_t sis_2ffb8(const struct sis_accessword *t, int16_t sel)
{
    /* The window read is the first thing the ROM does and its
     * value is thrown away on the next instruction. It is the
     * ACCESS that matters, so it goes through rd_w_io: as
     * `(void)rd_w(...)` the compiler deleted it outright at -Os and
     * this routine lost its first instruction. */
    uint32_t off = (uint32_t)(int32_t)(int16_t)(sel * 32);

    at_rd16_io(t->window);
    return at_u16(t->table + off);
}

uint16_t sis_2bc5c(int16_t flags)
{
    uint16_t v;

#ifdef __m68k__
    /* INLINE ASM, because every C spelling of this routine differed from
     * the ROM somewhere that might matter. The accesses are what the
     * Slapstic sees, so they are written as instructions rather than
     * left to the compiler: `move.w 0x80000,%d0` assembles to the
     * ROM's own `3039 0008 0000`, and volatile means it cannot be
     * elided the way a plain read was.
     *
     * THE SR WRITES ARE INLINE TOO, where the ROM calls $10110 and
     * $1010A. Those are two-instruction leaves doing exactly this,
     * and inlining them removes the call boundary that forced the
     * answer out of D0 into callee-saved D2. */
    __asm__ volatile("move.w #0x2700,%%sr" : : : "memory");
    __asm__ volatile("move.w 0x80000,%%d0" : : : "d0", "memory");
    if ((flags & 0x01) != 0)
        __asm__ volatile("move.w 0x86984,%%d0" : : : "d0", "memory");
    if ((flags & 0x02) != 0)
        __asm__ volatile("move.w 0x80000,%%d0" : : : "d0", "memory");
    if ((flags & 0x10) != 0)
        sis_2ff40((int16_t)((flags & 0x0C) >> 2));
    if ((flags & 0x80) != 0)
        __asm__ volatile("move.w 0x80000,%%d0" : : : "d0", "memory");
    v = at_u16(SIS_SLAP_TABLE + (uint32_t)(flags & 0x60));
    __asm__ volatile("move.w #0x2000,%%sr" : : : "memory");
#else
    /* The host arm keeps the portable spelling: at_rd16_io is still
     * a volatile access, and sis_irq_mask/unmask are the counted
     * stubs the fixture checks. */
    sis_irq_mask();
    at_rd16_io(SIS_SLAP_WINDOW);
    if ((flags & 0x01) != 0)
        at_rd16_io(SIS_SLAP_ALT);
    if ((flags & 0x02) != 0)
        at_rd16_io(SIS_SLAP_WINDOW);
    if ((flags & 0x10) != 0)
        sis_2ff40((int16_t)((flags & 0x0C) >> 2));
    if ((flags & 0x80) != 0)
        at_rd16_io(SIS_SLAP_WINDOW);
    v = at_u16(SIS_SLAP_TABLE + (uint32_t)(flags & 0x60));
    sis_irq_unmask();
#endif
    return v;
}
