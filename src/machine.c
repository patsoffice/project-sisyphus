/* Setup-machine leaves: the clears and resets $11452 runs on its
 * way into a round. */
#include "machine.h"

#include "membus.h"

#include "delay.h"
#include "frame.h"
#include "rand.h"

void sis_12174(uint8_t *mem, uint32_t base)
{
    unsigned int i;

    /* $1217A counts 2047 down through a dbf, so 2048 longs. */
    for (i = 0; i < 2048u; i++)
        wr_l(mem, base + i * 4u, 0);
}

void sis_12186(uint8_t *mem, uint32_t base)
{
    unsigned int row;
    unsigned int i;

    /* Both dbf counters run one past their immediate: 64 rows of
     * 18 longs. $1219A's $38 skip makes the row stride 128, so 56
     * bytes of every row are deliberately left alone. */
    for (row = 0; row < 64u; row++) {
        for (i = 0; i < 18u; i++)
            wr_l(mem, base + row * 128u + i * 4u, 0);
    }
}

void sis_17044(uint8_t *mem, uint32_t src, uint32_t dst)
{
    unsigned int row;
    unsigned int k;

    for (row = 0; row < 6u; row++) {
        for (k = 0; k < 20u; k++)
            wr_w(mem, dst + k * 2u, rd_w(mem, src + k * 2u));
        src += 20u * 2u;
        /* $28 moved by the copy plus the $58 added after it. */
        dst += 20u * 2u + 0x58u;
    }
}

void sis_28c7e(uint8_t *mem, uint32_t base, int16_t row)
{
    /* $28C84 shifts the row left six as a WORD, and $28C9C tests
     * for inequality rather than for passing the end. */
    int16_t i = (int16_t)((uint16_t)row << 6);

    while (i != 1920) {
        bios_tpoke(mem, base, i, 0);
        ++i;
    }
}

void sis_28580(uint8_t *mem, const struct sis_28580 *t)
{
    unsigned int i;

    bios_vinit(mem, &t->v);
    for (i = 0; i < 4u; i++)
        wr_l(mem, t->cells[i], t->strings[i]);
}

void sis_28ca6(const struct sis_28ca6 *t)
{
    uint8_t *mem = t->mem;
    unsigned int i;

    /* $28CD2 compares 31 against the counter, so 31 records. */
    for (i = 0; i < 31u; i++) {
        uint32_t rec = t->recs + i * 14u;

        mem[rec] = 0;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
        /* Records are even-aligned in work RAM, so this stays
         * aligned - the same cast sis_build's own pre-pass makes. */
        sis_extents((struct sis_extent_head *)(mem + rec), t->ext);
#pragma GCC diagnostic pop
        mem[t->queue + i] = 0xFF;
    }
    /* $28CD6 and $28CE2: the counter goes up before each build,
     * which is what $28DEA would otherwise have done. */
    mem[t->f3f0] = (uint8_t)(mem[t->f3f0] + 1u);
    (void)sis_build(t->build, t->list, t->opt_ae, 1, t->ext, t->pages,
                    t->count);
    mem[t->f3f0] = (uint8_t)(mem[t->f3f0] + 1u);
    (void)sis_build(t->build, t->list, t->opt_ae, 1, t->ext, t->pages,
                    t->count);
    mem[t->f39a] = 1;
    sis_frame_wait(t->tick, t->counter);
}

void sis_11428(const struct sis_11428 *t)
{
    sis_frame_wait(t->tick, t->counter);
    sis_palclear(t->pal);
    sis_12174(t->mem, t->play);
    sis_28580(t->mem, t->desc);
    /* $11440 pushes a zero long, so the blank starts at row 0. */
    sis_28c7e(t->mem, t->text, 0);
    sis_28ca6(t->olist);
}

void sis_18fd0(uint8_t *mem, uint32_t hdrcell, uint32_t dst)
{
    uint32_t src = rd_l(mem, rd_l(mem, hdrcell) + 0x0Cu);
    int16_t n;

    while ((n = (int16_t)rd_w(mem, src)) != 0) {
        uint16_t v;
        int16_t i;

        src += 2u;
        v = rd_w(mem, src);
        src += 2u;
        for (i = 0; i < n; i++) {
            wr_w(mem, dst, v);
            dst += 2u;
        }
    }
}

/* $12010 to $1205E. The flag starts set and the loop only clears
 * it, so this answers whether record 0 matched and the other nine
 * passes cannot change that - see the header. */
static int hiscore_match(const struct sis_11ff8 *t)
{
    uint8_t *mem = t->mem;
    int flag = 1;
    unsigned int i;

    for (i = 0; i < 10u; i++) {
        uint32_t rec = t->recs + i * 8u;
        uint32_t got = bios_hiscore(mem, t->bios_ctl, t->bios_rec,
                                    (int32_t)i);
        unsigned int k;

        for (k = 0; k < 3u; k++)
            if (mem[got + 4u + k] != mem[rec + 4u + k])
                flag = 0;
        if (rd_l(mem, got) != rd_l(mem, rec))
            flag = 0;
        if (flag != 0)
            break;
    }
    return flag;
}

void sis_11ff8(const struct sis_11ff8 *t, uint8_t rank)
{
    uint8_t *mem = t->mem;
    int matched = hiscore_match(t);
    int two = rd_w(mem, t->w390) == 2u;
    int16_t row;
    unsigned int i;

    /* $12062 and $12066: the matched header only goes up when the
     * master word is not 2. */
    if (matched && !two) {
        bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->hdr_ok, 0x1400);
    } else {
        sis_286b0(mem, t->text, t->hdr_no, 0x0F, two ? 3 : 9,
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
        got = bios_hiscore(mem, t->bios_ctl, t->bios_rec, pick);
        buf = rd_l(mem, t->rowbuf);
        /* $120EC to $12114: "# n " for rows 0 to 8, and "#10 " for
         * the last, which is why the leading space is skipped
         * there - the two digits take its column. */
        if (i != 9u)
            mem[buf++] = 0x20;
        mem[buf++] = 0x23;
        if (i == 9u) {
            mem[buf++] = 0x31;
            mem[buf++] = 0x30;
        } else {
            mem[buf++] = (uint8_t)(0x30u + i + 1u);
        }
        mem[buf++] = 0x20;
        /* $1211C copies until the byte it just moved was zero, so
         * the terminator goes across too. */
        {
            uint32_t s = got + 4u;
            uint8_t ch;

            do {
                ch = mem[s++];
                mem[buf++] = ch;
            } while (ch != 0);
        }
        sis_28f62(mem, t->text, 0x0D, row, (int16_t)0x1000);
        sis_28e3c(mem, t->text, (int32_t)rd_l(mem, got), 0, 0x14, row, 7,
                  (int16_t)0x1000);
        row = (int16_t)(row + 1);
    }
}

/* Both flavours write the same three destinations and differ only
 * in their descriptors. */
static const uint16_t sis_11654_dst[3] = {0x3800u, 0x3000u, 0x3C00u};

void sis_11654(const struct sis_11654 *t)
{
    uint8_t *mem = t->mem;
    int16_t state = (int16_t)rd_w(mem, t->state);
    int16_t ea = (int16_t)rd_w(mem, t->ea);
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
        (void)bios_register(mem, t->reg, t->blit, desc[i],
                            (uint16_t)(sis_11654_dst[i] - shift), 0x1E);
        /* $0116EA and $01170A pace ten frames BETWEEN the copies,
         * with none after the third. */
        if (i < 2u)
            sis_delay(10, t->tick, t->counter, mem + t->w390);
    }
    mem[t->ee] = flav;
}

/* $01156E: state 2's full clear. */
static void sis_11452_clear(const struct sis_11452 *t)
{
    uint8_t *mem = t->mem;

    sis_11428(t->clear);
    t->lvl->level = 0;
    sis_lvltable(t->lvl);
    sis_qpush(mem, t->qc, t->qcap, 0x13);

    /* $011586: two words then three bytes, all zero. */
    wr_w(mem, t->w0, 0);
    wr_w(mem, t->w0 + 2u, 0);
    mem[t->w0 + 8u] = 0;
    mem[t->w0 + 6u] = 0;
    mem[t->w0 + 0x0Au] = 0;

    sis_frame_wait(t->tick, t->counter);
    sis_18cd2(mem, 3, -2, t->scatter);
    sis_11ff8(t->hs, 0xFF);
    sis_17044(mem, t->row_src, t->row_dst);
    wr_w(mem, t->timer, 300);

    /* $0115D4: the jingle tail, only when the flag is set. */
    if (mem[t->jingle] != 0) {
        uint16_t pick = sis_rand(t->rng, 3);
        uint32_t id = rd_l(mem, t->sndtab + (uint32_t)pick * 4u);

        /* $158AC reads $7(A7), so only the low byte reaches it. */
        (void)sis_sound(mem, t->snd_dis, t->snd_latch, (uint8_t)id);
        mem[t->jingle] = 0;
    }
}

/* $011604: state 3's two copies and the option check. */
static void sis_11452_copies(const struct sis_11452 *t)
{
    uint8_t *mem = t->mem;

    t->lvl->level = 0;
    sis_lvltable(t->lvl);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->copy0, 0x3000);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->copy1, 0x3400);
    wr_w(mem, t->timer, 200);

    /* $011630 sign-extends the option word and masks bit 14. */
    if ((rd_w(mem, t->opt) & 0x4000u) != 0u)
        mem[t->jingle] = 1;
}

/* $01151A: the under-eight half of state 0. */
static void sis_11452_pass(const struct sis_11452 *t)
{
    uint8_t *mem = t->mem;
    uint16_t pick;

    wr_w(mem, t->timer, 0);
    /* $01151C toggles bit 0 in place. */
    pick = (uint16_t)(rd_w(mem, t->toggle) ^ 1u);
    wr_w(mem, t->toggle, pick);
    wr_l(mem, t->ptrcell, rd_l(mem, t->ptrtab + (uint32_t)pick * 4u));
    wr_w(mem, t->f396, 1);

    sis_slotreset(t->reset);
    sis_16ec6(mem, t->level, t->build);

    /* $011552: $10504 runs only for a master word of exactly 1,
     * while the two above it run either way. */
    if (rd_w(mem, t->master) == 1u)
        sis_10504(t->prep);
}

/* $0114E4: the eighth-pass fill, two slots $E2 apart. */
static void sis_11452_fill(const struct sis_11452 *t)
{
    uint8_t *mem = t->mem;
    uint32_t slot = t->slots;
    unsigned int i;

    for (i = 0; i < 2u; i++) {
        /* High to low, as $0114EE through $0114F6 has it. */
        mem[slot + 0xC2u] = 0x41;
        mem[slot + 0xC1u] = 0x41;
        mem[slot + 0xC0u] = 0x41;
        slot += 0xE2u;
    }
}

void sis_11452(const struct sis_11452 *t)
{
    uint8_t *mem = t->mem;
    static const uint32_t zeros[BIOS_AUDIT_ARGS] = {0, 0, 0, 0, 0, 0, 0};
    int again = 1;

    /* $011468: seven zero longs, then the $FF. */
    bios_stage_audit(t->audit, zeros);
    mem[t->f460] = 0xFF;

    /* $011516 jumps back here after the eighth-pass fill, so this
     * dispatch runs at most twice. */
    while (again != 0) {
        int16_t state = (int16_t)rd_w(mem, t->state);

        again = 0;

        /* $011498 and $0114A4 bound the table signed. */
        if (state < 0 || state > 3)
            break;

        if (state == 1) {
            wr_w(mem, t->timer, 1);
        } else if (state == 2) {
            sis_11452_clear(t);
        } else if (state == 3) {
            sis_11452_copies(t);
        } else {
            uint8_t n;

            (void)sis_sound(mem, t->snd_dis, t->snd_latch, 1);
            mem[t->e2] = 0;
            sis_11428(t->clear);
            n = (uint8_t)(mem[t->count] + 1u);
            mem[t->count] = n;

            /* CMPI.B #7 then BLE: signed, and 7 itself is under. */
            if ((int8_t)n <= 7) {
                sis_11452_pass(t);
            } else {
                sis_11452_fill(t);
                wr_w(mem, t->state, 3);
                mem[t->count] = 0;
                again = 1;
            }
        }
    }

    /* $011648: the tail, on every path. */
    sis_11654(t->loader);
}
