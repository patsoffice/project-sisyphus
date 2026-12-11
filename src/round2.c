/* The two-player continue offer, $10AC0 to $10F00.
 *
 * This is the second half of $10504's port and it lives in its
 * own translation unit for one reason: the cartridge image is
 * nearly full, round.o already owns the whole $1248 gap above
 * chunk A, and no other gap is big enough for both halves. The
 * $968 that opened at the end of chunk I when round.o moved out
 * is where this one goes.
 */
#include "round.h"

/* $10D8A is a bare $28DEA, not a $28DB8, so no delay.h. */
#include "frame.h"

static uint16_t rd_w(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void wr_w(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

static uint32_t rd_l(const uint8_t *mem, uint32_t off)
{
    return ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off + 1u] << 16) |
        ((uint32_t)mem[off + 2u] << 8) | mem[off + 3u];
}

/* $10D36 and $10D90: the same sum both times. The coin word times
 * what the classifier answered, divided by twelve, less the price
 * being asked. */
static int16_t margin(const struct sis_round_offer *t, int16_t units,
                      int16_t price)
{
    int32_t coins = (int32_t)(int16_t)rd_w(t->mem, t->w3ea);

    return (int16_t)((int16_t)(coins * (int32_t)units / 12) - price);
}

/* $10D4A to $10D58, and the same test again at $10E46: a
 * non-negative margin is affordable, and so is a coin word of -1
 * whatever the margin. */
static int affordable(const struct sis_round_offer *t, int16_t m)
{
    return m >= 0 || (int16_t)rd_w(t->mem, t->w3ea) == -1;
}

static void offer_sound(const struct sis_round_offer *t, int16_t m)
{
    (void)sis_sound(t->mem, t->snd_dis, t->snd_latch,
                    affordable(t, m) ? 0x67u : 0x65u);
}

/* $10AE6 to $10B0C: the first of the two slots whose +$18 byte is
 * clear. Answers the slot's address, or 0 when both are live. */
static uint32_t dead_slot(const struct sis_round_offer *t)
{
    unsigned int i;

    for (i = 0; i < 2u; i++) {
        uint32_t slot = t->slots + (uint32_t)i * 0xE2u;

        if (t->mem[slot + 0x18u] == 0)
            return slot;
    }
    return 0;
}

__attribute__((section(".text.offer")))
int sis_round_offer(const struct sis_round_offer *t)
{
    uint8_t *mem = t->mem;
    uint32_t slot;
    unsigned int side;
    uint32_t other;
    int16_t score;
    int16_t units;
    int16_t price;
    int16_t m;
    int16_t blink;
    uint32_t shown;
    uint8_t charged = 0;
    uint16_t seen;
    unsigned int k;

    /* $10AC0's own store is NOT here. $10ABE branches to $10AC8,
     * so the level text falls into this body past it, and only
     * the master-state path that $107A4 sends to $10AC0 sets
     * $400082 - which makes it the entry's business, not this
     * phase's. */

    /* $10AD0, $10ADA and $10AE2. */
    if (rd_w(mem, t->w396) != 2u)
        return 0;
    if (mem[t->f398] == 0)
        return 0;
    if (rd_w(mem, t->w394) <= 1u)
        return 0;
    slot = dead_slot(t);
    if (slot == 0)
        return 0;

    mem[t->f398] = 0;
    /* $10B1A to $10B32: the OTHER record, which is the one at
     * 1 minus this slot's own index. */
    side = mem[slot + 0x19u] != 0 ? 1u : 0u;
    other = rd_l(mem, t->armtab +
                 (uint32_t)(1 - (int32_t)(int8_t)mem[slot + 0x19u]) * 4u); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
    score = (int16_t)rd_w(mem, other + 0x6Au);
    /* $10B38 is a bge, so 99 is the ceiling and a negative score
     * passes through. */
    if (score > 99)
        score = 99;

    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->banner, 0x3400);

    /* $10BA8 to $10CCE: nine rows at the side's own column, with
     * the set's prompt line blitted after the first of them. */
    sis_286b0(mem, t->text, t->rows[0], t->cols[side], 0x0B, 0x3400);
    shown = t->sets[side].prompt;
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, shown, 0x3400);
    for (k = 1; k < 8u; k++) {
        static const int16_t row[7] = {0x0D, 0x0F, 0x10, 0x11, 0x12,
                                       0x13, 0x14};

        sis_286b0(mem, t->text, t->rows[k], t->cols[side], row[k - 1u],
                  0x3400);
    }
    /* $10C92: the other player's score, seven rows below the
     * layout column. */
    sis_28eb2(mem, t->text, score, 1,
              (int16_t)(t->cols[side] + 7), 0x13, 2, 0x3000);
    sis_286b0(mem, t->text, t->rows[8], t->cols[side], 0x15, 0x3400);

    /* $10CD4 to $10CE4. */
    wr_w(mem, t->w39e, 15);
    mem[t->f3a0] = 9;
    mem[t->f3a2] = 5;

    /* $10CEE to $10D44: the price is asked once, and the $3000
     * bits of $4003DC halve it, rounding up. */
    seen = rd_w(mem, t->w3ea);
    blink = 39;
    units = (int16_t)bios_classify(mem, t->bios);
    price = units;
    if ((rd_w(mem, t->dc) & 0x3000u) == 0x1000u)
        price = (int16_t)((price + 1) >> 1);
    mem[t->f3ac] = 0;
    m = margin(t, units, price);
    offer_sound(t, m);

    /* $10D78: the wait. */
    while ((int16_t)rd_w(mem, t->w39e) != -1 && charged == 0) {
        sis_frame_wait(t->tick, t->counter);
        m = margin(t, units, price);
        /* $10DB4, $10DC2 and $10DCA pick which line the blink
         * will show next. */
        if (affordable(t, m))
            shown = t->sets[side].afford;
        else if (m == -1)
            shown = t->sets[side].last;
        else
            shown = t->sets[side].over;
        /* $10DD2 and $10DE8: the prompt appears on frame 40 and
         * the blank replaces it on frame 80, which restarts the
         * count. */
        ++blink;
        if (blink == 40) {
            bios_stage_blit(t->blit, BIOS_BLIT_WORDS, shown, 0x3000);
        } else if (blink == 80) {
            bios_stage_blit(t->blit, BIOS_BLIT_WORDS,
                            t->sets[side].blank, 0x3000);
            blink = 0;
        }
        /* $10DFA: charge when bit 1 is asked for, or when the
         * coin word has moved since it was last looked at. */
        if ((mem[t->f3ac] & 2u) == 0 && rd_w(mem, t->w3ea) == seen) {
            /* $10E7A: bit 0 is the way out. */
            if ((mem[t->f3ac] & 1u) != 0) {
                mem[t->f3ac] = (uint8_t)(mem[t->f3ac] & ~1u);
                break;
            }
            continue;
        }
        mem[t->f3ac] = (uint8_t)(mem[t->f3ac] & ~2u);
        charged = (uint8_t)bios_spend(mem, t->bios, price);
        if (rd_w(mem, t->w3ea) == seen)
            continue;
        /* $10E3C: the coin word moved, so re-snapshot it, restart
         * the blink one frame early, and say so. */
        seen = rd_w(mem, t->w3ea);
        blink = 39;
        offer_sound(t, m);
        charged = 0;
    }

    (void)bios_dereg(mem, t->dereg, shown);
    sis_16e8e(mem, t->video, 4);
    if (charged == 0) {
        (void)sis_sound(mem, t->snd_dis, t->snd_latch, 0x62);
        return 0;
    }

    /* $10EA8 to $10EEA. */
    (void)sis_sound(mem, t->snd_dis, t->snd_latch, 0x63);
    (void)bios_account(mem, t->bios, 3);
    wr_w(mem, slot + 0x6Au, (uint16_t)score);
    for (k = 0; k < 2u; k++) {
        uint32_t s = t->slots + (uint32_t)k * 0xE2u;

        mem[s + 0x18u] = 3;
        mem[s + 0x1Au] = 6;
    }
    sis_setup(t->setup);
    return 1;
}


__attribute__((section(".text.offer")))
void sis_10504(const struct sis_10504 *t)
{
    sis_round_prep(t->prep);
    if (rd_w(t->mem, t->w390) == 1u) {
        /* $107A4 jumps to $10AC0, whose store this is. */
        wr_w(t->mem, t->w082, 60);
    } else {
        /* The countdown's own gate decides whether it applies,
         * and either way the level text follows. */
        (void)sis_round_continue(t->cont);
        sis_round_text(t->text);
    }
    (void)sis_round_offer(t->offer);
    sis_round_tail(t->tail);
}
