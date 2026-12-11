/* Round preparation: the first half of $10504, $1050C to $1079C.
 *
 * The ROM holds $400394 in A2, $400396 in D2 and the $142
 * trampoline in A4 for its whole length, so those three reads
 * recur throughout; here they come off the cells each time, which
 * is the same thing because nothing in this half writes them.
 */
#include "round.h"

#include "delay.h"
#include "frame.h"
#include "rand.h"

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

static void wr_l(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
}

/* $1067E, $10650 and the rest: ask for a frame and wait for it.
 * The byte goes up before every wait in this half. */
static void ask_frame(const struct sis_round_prep *t)
{
    t->mem[t->at.f39a] = 1;
    sis_frame_wait(t->tick, t->counter);
}

/* $1061A and $1065E: the same two-part gate, on the menu word
 * being clear AND the master state not being 1. */
static int quiet_round(const struct sis_round_prep *t)
{
    return rd_w(t->mem, t->at.w394) == 0 &&
        rd_w(t->mem, t->at.w390) != 1u;
}

void sis_round_prep(const struct sis_round_prep *t)
{
    uint8_t *mem = t->mem;
    uint16_t count;
    uint16_t i;

    sis_palclear(t->pal);
    sis_283c2(mem, t->pen);
    sis_armreset(t->arm);

    /* $10530 to $105B2. D0 is cleared as a BYTE at $10530 and
     * again at $1054C, and $1053E widens it in between, so the
     * two word stores take 0 either way. */
    mem[t->at.f75c] = 0;
    mem[t->at.f39c] = 0;
    wr_w(mem, t->at.w000, 0);
    wr_w(mem, t->at.w002, 0);
    mem[t->at.f008] = 0;
    mem[t->at.f006] = 0;
    mem[t->at.f00a] = 0;
    wr_l(mem, t->at.l978, 0);
    wr_l(mem, t->at.l974, 0);
    wr_l(mem, t->at.l970, 0);
    wr_l(mem, t->at.l408, t->at.l40c);
    mem[t->at.f75e] = 1;
    mem[t->at.f762] = 0;
    wr_w(mem, t->at.w45c, 0);
    mem[t->at.f760] = 0;
    mem[t->at.f45e] = 0;
    mem[t->at.f460] = 0xFF;
    wr_w(mem, t->at.w768, 0xFFFF);
    mem[t->at.f76a] = 0;

    if (rd_w(mem, t->at.w394) == 2u)
        sis_wordcopy(t->wcopy);

    /* $105C8: level 4 frames the transition 25 ABOVE the $40097C
     * long, every other level 25 below. Both push that long as the
     * second argument and the shifted one as the first. */
    {
        int32_t anchor = (int32_t)rd_l(mem, t->at.l97c);
        int32_t shifted = rd_w(mem, t->at.w394) == 4u
            ? anchor + 25 : anchor - 25;

        sis_144e4(mem, (int)shifted, (int)anchor, t->trans);
    }

    sis_12fd0(t->helper);
    ask_frame(t);
    (void)sis_upload(t->play, t->tiles, t->lvl6, t->upreq, t->d6);

    /* $10628: a quiet round starts the playfield $F0 off-screen,
     * which the scroll loop at the bottom walks back to zero. */
    if (quiet_round(t)) {
        wr_w(mem, t->at.w000, 0xFF10);
        wr_w(mem, t->at.w002, 0xFF10);
    }

    sis_16f6c(t->play, t->tiles, t->paint, t->d6);
    sis_setup(t->setup);
    /* $10644 and $1064A: twice, which fills both display pages. */
    (void)sis_build(t->build, t->list, t->opt_ae, 1, t->ext, t->pages,
                    t->count);
    (void)sis_build(t->build, t->list, t->opt_ae, 1, t->ext, t->pages,
                    t->count);
    ask_frame(t);

    if (quiet_round(t)) {
        t->cur->param = (int32_t)(int16_t)rd_w(mem, t->at.w000);
        sis_curseed(t->cur);
    }
    ask_frame(t);

    /* $1068C to $106C8. The first two banners always go; the
     * second pair only in a two-player round. $2572 reads just the
     * descriptor and the attribute, so the "pea $5A" the ROM
     * pushes ahead of the $107FA call has no counterpart here. */
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->banner.desc[0],
                    t->banner.attr[0]);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->banner.desc[1],
                    t->banner.attr[1]);
    if (rd_w(mem, t->at.w396) == 2u) {
        bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->banner.desc[2],
                        t->banner.attr[2]);
        bios_stage_blit(t->blit, BIOS_BLIT_WORDS, t->banner.desc[3],
                        t->banner.attr[3]);
    }

    /* $106CE: both halves of this are the count word's LOW byte,
     * one of them decremented, and the whole thing is a byte
     * operation - so a count of 1 gives 0 | 1 and a count of 2
     * gives 1 | 2. */
    {
        uint8_t lo = mem[t->at.w396 + 1u];

        mem[t->at.f39c] = (uint8_t)((uint8_t)(lo - 1u) | lo);
    }

    sis_28624(mem, t->score);

    /* $106EE: one slot word per player, walking $400018 at stride
     * $E2. The index is the count plus the loop counter less one,
     * narrowed to a byte. */
    count = rd_w(mem, t->at.w396);
    for (i = 0; i != count; i++) {
        uint32_t slot = t->at.slots + (uint32_t)i * 0xE2u;

        sis_286ee(mem, t->sword, slot + 0x6Au,
                  (int8_t)(int32_t)((int32_t)(int16_t)count +
                                    (int32_t)(int16_t)i - 1));
    }

    sis_frame_wait(t->tick, t->counter);
    t->lvl->level = rd_w(mem, t->at.w394);
    sis_lvltable(t->lvl);

    /* $1073C: level 0 gets its own jingle, whose id sits as a long
     * at $1EF7A. */
    if (rd_w(mem, t->at.w394) == 0)
        (void)sis_sound(mem, t->snd_dis, t->snd_latch,
                        (uint8_t)rd_l(mem, t->at.snd7a));

    /* $1075A: the scroll-in. Four pixels a frame until the word
     * reaches -$20, then two, and the loop ends when it hits 0 -
     * $10760 tests for zero, not for sign, so a word that steps
     * past zero would run away. It cannot: -$F0 is a multiple of
     * both steps and the switch happens at -$20. */
    if (quiet_round(t)) {
        while (rd_w(mem, t->at.w000) != 0) {
            int16_t v = (int16_t)rd_w(mem, t->at.w000);
            int8_t step = (int8_t)(-32 <= v ? 2 : 4);

            wr_w(mem, t->at.w000,
                 (uint16_t)(rd_w(mem, t->at.w000) +
                            (uint16_t)(int16_t)step));
            t->cur->param = (int32_t)(int16_t)step;
            sis_curseed(t->cur);
            ask_frame(t);
        }
    }
}


/* $1080A and $10874: the same six arguments both times, with the
 * countdown value the only thing that changes. */
static void draw_count(const struct sis_round_cont *t, int32_t n,
                       unsigned int side, uint16_t pen)
{
    sis_28eb2(t->mem, t->text, n, 2,
              (int16_t)(int8_t)t->mem[t->xtab + side], // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
              3, 1, (int16_t)pen);
}

__attribute__((section(".text.setup")))
int sis_round_continue(const struct sis_round_cont *t)
{
    uint8_t *mem = t->mem;
    unsigned int side;
    uint16_t pen;
    uint32_t str;
    uint32_t rec;
    int8_t n;

    /* $107B0, $107BC and $107C8: two players, the byte at 2, and
     * an index that is not $FF. */
    if (rd_w(mem, t->w396) != 2u)
        return 0;
    if (mem[t->e0] != 2u)
        return 0;
    if (mem[t->a4] == 0xFFu)
        return 0;

    /* $107CC and $107E4 both test the same byte for zero, so one
     * side index serves for the pen and the string. */
    side = mem[t->a4] != 0 ? 1u : 0u;
    pen = t->pens[side];
    str = t->strings[side];
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, str, pen);

    /* $10808: five, rendered before the first wait. */
    n = 5;
    draw_count(t, n, side, pen);
    sis_delay(0x3C, t->tick, t->counter, mem + t->w390);

    /* $10852 tests BEFORE decrementing and $10854 is a ble, so a
     * count of 0 renders once and stops, and 5 renders six times
     * in all. */
    rec = rd_l(mem, t->armtab + (uint32_t)side * 4u);
    while (n > 0) {
        --n;
        /* $10870: the player's own +$6A word, one per tick. */
        wr_w(mem, rec + 0x6Au, (uint16_t)(rd_w(mem, rec + 0x6Au) + 1u));
        draw_count(t, n, side, pen);
        sis_286ee(mem, t->sword, rec + 0x6Au,
                  (int8_t)(int32_t)((int32_t)(int16_t)rd_w(mem, t->w396) +
                                    (int32_t)side - 1));
        sis_delay(0x14, t->tick, t->counter, mem + t->w390);
    }

    sis_delay(0x1E, t->tick, t->counter, mem + t->w390);
    /* $10900 re-picks the string from the same byte, so it is the
     * one just blitted. */
    (void)bios_dereg(mem, t->dereg, t->strings[side]);
    sis_283c2(mem, t->pen);
    return 1;
}


__attribute__((section(".text.setup")))
void sis_round_tail(const struct sis_round_tail *t)
{
    uint8_t *mem = t->mem;
    uint16_t menu;
    uint16_t count;
    uint16_t i;

    mem[t->f3f0] = (uint8_t)(mem[t->f3f0] + 1u);
    menu = rd_w(mem, t->w394);
    /* $10F0A indexes the table by the menu word and $10F1A pushes
     * the long it holds, so the id is that long's low byte. */
    if (menu != 0)
        (void)sis_sound(mem, t->snd_dis, t->snd_latch,
                        (uint8_t)rd_l(mem, t->sndtab +
                                      (uint32_t)menu * 4u));

    mem[t->e0] = 0;
    count = rd_w(mem, t->w396);
    for (i = 0; i != count; i++) {
        uint32_t slot = t->slots + (uint32_t)i * 0xE2u;

        /* $10F38 skips only the clears - the upload below runs for
         * every slot, live or not. */
        if (mem[slot + 0x18u] != 0) {
            mem[slot + 0x6Eu] = 5;
            mem[slot + 0x1Au] = 0;
            wr_l(mem, slot + 4u, 0);
            wr_l(mem, slot, 0);
            mem[t->e0] = (uint8_t)(mem[t->e0] + 1u);
        }
        sis_286ee(mem, t->sword, slot + 0x6Au,
                  (int8_t)(int32_t)((int32_t)(int16_t)count +
                                    (int32_t)(int16_t)i - 1));
    }

    if (menu == 3u)
        (void)sis_sound(mem, t->snd_dis, t->snd_latch, 0x43);
    if (menu == 5u)
        mem[t->f460] = 0;
    mem[t->a4] = 0xFF;
    mem[t->f76c] = 1;
    /* $10FB4 asks for a bound of $100, and $10FBE keeps the low
     * byte of the answer. */
    mem[t->f444] = (uint8_t)sis_rand(t->state, 0x100);
}


/* $1092A and $10A6C both ask the same question, and $1092C and
 * $10A70 are both bles - so the banner blitted is the banner
 * erased. */
static uint32_t level_banner(const struct sis_round_text *t,
                             uint16_t menu)
{
    return t->banners[menu >= 2u ? 1u : 0u];
}

/* $109A8 and $109E0: the same six arguments both times. */
static void draw_bonus(const struct sis_round_text *t, int8_t n)
{
    sis_28eb2(t->mem, t->text, n, 0, 0x1D, 9, 2, (int16_t)0x3400);
}

__attribute__((section(".text.setup")))
void sis_round_text(const struct sis_round_text *t)
{
    uint8_t *mem = t->mem;
    uint16_t menu = rd_w(mem, t->w394);
    uint32_t s11e = rd_l(mem, t->tab11e + (uint32_t)menu * 4u);
    uint32_t s136 = rd_l(mem, t->tab136 + (uint32_t)menu * 4u);
    uint8_t pick;
    int8_t n;
    int8_t start;

    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, level_banner(t, menu),
                    t->battr);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, s11e, t->battr);
    bios_stage_blit(t->blit, BIOS_BLIT_WORDS, s136, 0x3400);

    /* $1097E to $109A6: the difficulty bits pick a byte, the byte
     * picks a long, and the menu word indexes what that long
     * points at. */
    pick = mem[t->tab16c + (rd_w(mem, t->dc) & 7u)];
    n = (int8_t)mem[rd_l(mem, t->tab174 + (uint32_t)pick * 4u) + // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                    (uint32_t)menu];
    start = n;

    draw_bonus(t, n);
    sis_delay(0x3C, t->tick, t->counter, mem + t->w390);

    /* $109D8 tests before subtracting and $109DA is a ble, so a
     * bonus of 0 or less is rendered once and handed out never,
     * and one that is not a multiple of five ends below zero. */
    while (n > 0) {
        uint16_t count = rd_w(mem, t->w396);
        uint16_t i;

        n = (int8_t)(n - 5);
        draw_bonus(t, n);
        for (i = 0; i != count; i++) {
            uint32_t rec = rd_l(mem, t->armtab + (uint32_t)i * 4u);

            /* $10A18 is a cmpi.b against 1, not a test for
             * non-zero. */
            if (mem[rec + 0x18u] != 1u)
                continue;
            wr_w(mem, rec + 0x6Au,
                 (uint16_t)(rd_w(mem, rec + 0x6Au) + 5u));
            sis_286ee(mem, t->sword, rec + 0x6Au,
                      (int8_t)(int32_t)((int32_t)(int16_t)count +
                                        (int32_t)(int16_t)i - 1));
        }
        sis_delay(0x0A, t->tick, t->counter, mem + t->w390);
    }

    /* $10A58: sixty frames less the bonus it started with, so the
     * phase costs about the same whatever the bonus was. */
    sis_delay((int16_t)(60 - (int32_t)start), t->tick, t->counter,
              mem + t->w390);

    (void)bios_dereg(mem, t->dereg, level_banner(t, menu));
    (void)bios_dereg(mem, t->dereg, s11e);
    (void)bios_dereg(mem, t->dereg, s136);
}
