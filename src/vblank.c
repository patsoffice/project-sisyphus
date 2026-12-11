/* The VBLANK publish chain: the per-player animation publishers. */
#include "vblank.h"

static uint16_t rd_w(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void wr_w(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

/* The word offset both routines build: sign-extend the index byte,
 * shift it right, then double. $26C2A is asr.l #2 and $26CAC is
 * asr.l #1; the add.l that follows each is the doubling. A right
 * shift of a negative value is arithmetic on every target this
 * port builds for, which is what the ROM does too. */
static uint32_t anim_off(uint8_t idx, unsigned int shift)
{
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    int32_t si = (int8_t)idx;

    return (uint32_t)((si >> shift) * 2);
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

            wr_w(mem, out, rd_w(mem, tab + anim_off(idx, 2)));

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

            wr_w(mem, out, rd_w(mem, tab + anim_off(idx, 1)));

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
