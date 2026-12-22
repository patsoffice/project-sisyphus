/* Sisyphus cartridge/BIOS seam.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * bios_fmt_dec mirrors the decimal path of BIOS $3874 closely
 * enough to compare byte for byte, because $28F28 scans the field
 * it writes and a ROM differential reads the same cells. The
 * structure below follows the ROM's own: pick the first divisor
 * from the width, fill the field with the pad byte, then walk the
 * divisor table emitting one digit per entry with the units digit
 * after the loop.
 */
#include "bios.h"

#include "membus.h"

/* On the cartridge the staged services call the real BIOS through
 * its jump table; on the host they only keep the record. */
#include "biosabi.h"

#ifndef __m68k__
/* THE MODEL'S OWN WORKINGS, host-only now that bios_fmt_dec calls
 * $112 on the cartridge. They are the divisor table and separator
 * rule $3874 uses, and nothing else reaches them, so on m68k they
 * would be an unused table and an unused function - which -Werror
 * catches rather than quietly carrying. */

/* The $3850 divisor table, 1e9 down to 10. The units digit has no
 * divisor: it is the remainder the loop leaves behind. */
static const int32_t BIOS_POW10[9] = {
    1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10,
};

#define BIOS_POW10_N 9

/* $39F0: a thousands separator follows the digit from the 1e9,
 * 1e6 and 1e3 divisors, which the ROM spells as the table
 * addresses $3850, $385C and $3868. */
static int bios_is_sep(int idx)
{
    return idx == 0 || idx == 3 || idx == 6;
}
#endif /* !__m68k__ */

/* NO `mem` HERE EITHER, and the cartridge arm never wanted one - it
 * carried `(void)mem;` because `buf` was already absolute, which is the
 * clue that the parameter was only ever the host arm's. Both arms reach
 * the buffer through SIS_AT now. */
void bios_fmt_dec(uint32_t buf, int32_t value,
                  uint8_t flags, uint8_t width)
{
#ifdef __m68k__
    /* $3874 IS NOT A DECIMAL FORMATTER, it is a printf-like one, and
     * that is why this call has an argument the model does not: a
     * CONVERSION CHARACTER at index 2, which $3890 compares against
     * 'd' and then 's' - and 's' adds one to the width at $389C.
     * bios_fmt_dec is the 'd' specialization, so the literal belongs
     * here and nowhere else.
     *
     * THE LAYOUT IS READ OFF $3874 ITSELF, which saves four longs
     * before touching its arguments: value at (0x14,SP), buf at
     * (0x18,SP), then three bytes taken from the LOW ends of longs
     * at (0x1C,SP), (0x20,SP) and (0x24,SP). $286EE's call site
     * pushes exactly that and pops $14.
     *
     * IT REPLACES THE MODEL rather than adding to it: $112 does the
     * whole job, and a second formatting would be a second answer.
     * `mem` is NULL on the cartridge, so `buf` is already absolute
     * and is handed over as it stands. */
    const uint32_t args[5] = {
        (uint32_t)value, buf, (uint32_t)'d', flags, width
    };

    bios_perform(BIOS_THUNK_3874, 5u, args);
#else
    /* $38A4: the width picks the first divisor rather than
     * bounding the field. Widths below 2 send the ROM off the
     * front of its own table, so they are out of domain. */
    int idx = 10 - (int)width;
    uint8_t pad;
    uint8_t fw;
    uint8_t latched = flags;
    uint32_t at;
    uint8_t i;

    if (flags == BIOS_FMT_ZEROS) {
        /* $38AC: the zero-pad path skips the separator columns. */
        pad = 0x30;
        fw = width;
    } else {
        /* $38B2: (width - 1) / 3 columns for the separators, with
         * the ROM's byte wrap on the subtract and byte-wide field
         * width. */
        pad = 0x20;
        fw = (uint8_t)(width + (uint8_t)(((uint8_t)(width - 1u)) / 3u));
    }

    /* $38CE: NUL first, then the pad from the last column down. */
    *SIS_AT(buf + fw) = 0;
    for (i = fw; i != 0; --i)
        *SIS_AT(buf + i - 1u) = pad;

    at = buf;
    do {
        uint8_t digit = 0;

        /* $3980: signed compare, so the divisor loop never runs on
         * a negative value and the remainder falls through to the
         * units digit below. The index guard is ours: a width
         * under 2 walks the ROM off the front of its table and
         * reads its own code bytes as a divisor, which C may not
         * do, so such a width yields no digit here instead. */
        while (idx >= 0 && idx < BIOS_POW10_N && value >= BIOS_POW10[idx]) {
            value -= BIOS_POW10[idx];
            ++digit;
        }

        if (digit == 0 && latched == BIOS_FMT_LEFT) {
            /* $398E: close the column up instead of holding it. */
            ++idx;
            continue;
        }
        if (digit == 0 && latched == BIOS_FMT_BLANK) {
            /* $3998: hold the digit column, and the separator
             * column with it, leaving the pad in place. */
            ++at;
            if (bios_is_sep(idx))
                ++at;
            ++idx;
            continue;
        }

        /* $39B2: once a digit lands, later zeros are no longer
         * leading ones. */
        latched = (uint8_t)(latched | 4u);
        *SIS_AT(at++) = (uint8_t)(0x30u + digit);
        if ((latched & 1u) == 0 && bios_is_sep(idx))
            *SIS_AT(at++) = 0x2C;
        ++idx;
    } while (idx < BIOS_POW10_N);

    /* $39E4: the units digit is whatever the divisors left, added
     * into the low byte the way the ROM's addi.b does. */
    *SIS_AT(at) = (uint8_t)(0x30u + (uint32_t)value);
#endif /* __m68k__ */
}

/* NO `mem`. The descriptor address is absolute on both arms and always
 * was: every caller passes a map cell or a context field holding one,
 * and on the cartridge `mem` is NULL, so `mem[desc]` was arithmetic on
 * a null pointer - the exact thing SIS_AT exists to avoid, and what
 * cppcheck calls when it sees it. Three call sites, all in the
 * text-blit family, and dropping it here is what lets that family drop
 * its own: it is the root they all thread `mem` down to. */
void bios_desc(uint32_t desc, uint8_t x, uint8_t y)
{
    /* $2566: two position bytes, then the +6 link byte cleared. */
    *SIS_AT(desc) = x;
    *SIS_AT(desc + 1u) = y;
    *SIS_AT(desc + 6u) = 0;
}

#ifdef __m68k__
/* Which trampoline reaches a given routine. The record keeps the
 * ROUTINE address, because that is what a host vector asserts and
 * what reads plainly in a differential; the cartridge needs the
 * trampoline, so the two are mapped here rather than confused. */
/* How many longs the routine behind a trampoline reads. The two
 * blitters take a descriptor and a length; $28788's pair takes
 * nothing at all - the ROM's `jsr $148` and `jsr $15A` push no
 * arguments - and handing them two would leave eight bytes of
 * stack the callee never looks at. */
static uint32_t bios_nargs_for(uint32_t entry)
{
    switch (entry) {
    case BIOS_VBL_A:
    case BIOS_VBL_B:
        return 0u;
    default:
        return 2u;
    }
}

/* `entry` IS A LOGICAL ID, NOT AN ADDRESS, and the two are easy to
 * confuse because they are named after the same routines: the id for
 * the word blitter is BIOS_BLIT_WORDS ($2572, where it lives in the
 * BIOS) and its thunk is BIOS_THUNK_2572 ($142, where the cartridge
 * calls it). Passing the THUNK here matches no case, returns 0, and
 * bios_stage_blit then skips the call - the record is still staged, so
 * every host vector still passes while the board draws nothing.
 *
 * THAT IS NOT HYPOTHETICAL. Eleven call sites passed BIOS_THUNK_2572
 * and BIOS_THUNK_3520 as `entry`. $28232 was the one of them already
 * substituted, and it put 1680 wrong pixels on the attract screen -
 * the "1 COIN PER PLAY" and "CREDITS:" strings missing, their blits
 * staged and never performed - while its host tests passed and the
 * effects oracle reported 40 probes in agreement, because the oracle
 * compared no address above $401B00 and video RAM is at $A03000.
 *
 * THE GUARD IS IN audit.py RATHER THAN HERE, because every `entry` at
 * every call site is a compile-time constant: a source check sees all
 * eleven at once, including the sites not yet substituted, where a
 * runtime trap would wait for a substitution to fire and a shipping
 * ROM would carry the trap. The silent 0 stays for a genuinely unknown
 * id; what is no longer silent is spelling the id as a thunk. */
static uint32_t bios_thunk_for(uint32_t entry)
{
    switch (entry) {
    case BIOS_BLIT_WORDS:
        return BIOS_THUNK_2572;
    case BIOS_BLIT_GLYPH:
        return BIOS_THUNK_3520;
    case BIOS_VBL_A:
        return BIOS_THUNK_2E18;
    case BIOS_VBL_B:
        return BIOS_THUNK_4CA0;
    default:
        return 0;
    }
}
#endif

void bios_stage_blit(struct bios_blit *stage, uint32_t entry,
                     uint32_t desc, uint16_t arg)
{
    stage->entry = entry;
    stage->desc = desc;
    stage->arg = arg;
    ++stage->n;

#ifdef __m68k__
    /* The record is kept on both targets, so every host vector and
     * every board differential still asserts the same thing. On the
     * cartridge the call is then actually made: the BIOS is sitting
     * in ROM and a blit nobody performs draws nothing.
     *
     * $11654's `PEA length; PEA descriptor; JSR $142; ADDQ.L #8`
     * is the layout - descriptor first, length second, caller pops. */
    {
        uint32_t thunk = bios_thunk_for(entry);

        if (thunk != 0) {
            uint32_t args[2];

            args[0] = desc;
            args[1] = arg;
            bios_perform(thunk, bios_nargs_for(entry), args);
        }
    }
#endif
}

void bios_stage_audit(struct bios_audit *stage,
                      const uint32_t args[BIOS_AUDIT_ARGS])
{
    unsigned int i;

    stage->entry = BIOS_AUDIT;
    for (i = 0; i < BIOS_AUDIT_ARGS; ++i) {
        stage->arg[i] = args[i];
    }
    ++stage->n;

#ifdef __m68k__
    /* $11272 pushes the seven and pops $1C. Nothing in the cartridge
     * reads the audit block back, so the host side stays a pure
     * witness - but the operator's coin accounting is real, and only
     * the BIOS can write it. */
    bios_perform(BIOS_THUNK_4790, BIOS_AUDIT_ARGS, args);
#endif
}

void bios_stage_sound(struct sis_2b50_call *stage, uint32_t a,
                      uint32_t b, uint32_t c)
{
    stage->a = a;
    stage->b = b;
    stage->c = c;
    ++stage->n;

#ifdef __m68k__
    /* THE LAYOUT IS READ OFF $1815A'S CALL SITE, which pushes in
     * reverse and pops twelve: `pea (0x5a).w` then `pea (0x3400).w`
     * then the long from $242AA, so a is the sound-table entry, b
     * is $3400 and c is $5A. $181FA is the jsr and $18200 the lea.
     *
     * The record is kept on both targets, so every host vector
     * still asserts the same thing - but a sound nobody performs
     * plays nothing, which is why this arm exists. */
    {
        const uint32_t args[3] = { a, b, c };

        bios_perform(BIOS_THUNK_2B50, 3u, args);
    }
#endif
}

/* Thin wrappers over src/membus.h, matching the moves in t6g,
 * dchain, slots, respawn and script: the byte assembly used to opt
 * this TU out of SIS_NATIVE_MEMBUS at every one of its 35 call
 * sites. Names stay so the diff stays reviewable.
 *
 * The base-plus-offset forms, because every call site passes the
 * image base with a context field as the offset - bios_u16(mem,
 * v->mode), bios_u32(mem, s->ctl) - and those fields carry the
 * whole address, so the audit sees it. */
static inline uint16_t bios_u16(const uint8_t *mem, uint32_t off)
{
    return rd_w(mem, off);
}

uint32_t bios_vaddr(int8_t col, int8_t row)
{
    uint16_t mode = at_u16(BIOS_VMODE_CELL);
    int32_t rterm;
    int32_t cterm;
    uint8_t sh;

    /* $379A: the mode word picks the layout. */
    if (mode != 0)
        rterm = 0x29 - (int32_t)row;
    else
        rterm = (int32_t)row << 6;

    /* $37C4: the shift byte sits one past the table base, which
     * is why the ROM spells the base as $72A5 rather than $72A4. */
    sh = at_b(BIOS_VSHTAB + (uint32_t)mode * 2u);
    /* An ASL.L by a byte count is zero at 32 and above. */
    cterm = sh < 32u ? (int32_t)((uint32_t)(int32_t)col << sh) : 0;

    /* $37D2: the word index doubles into a byte offset. */
    return BIOS_VBASE + (uint32_t)((rterm + cterm) * 2);
}

void bios_vpoke(int8_t col, int8_t row, uint16_t value, uint16_t attr)
{
    uint32_t at = bios_vaddr(col, row);
    uint16_t w = (uint16_t)(value | attr);

    *SIS_AT(at) = (uint8_t)(w >> 8);
    *SIS_AT(at + 1u) = (uint8_t)w;
}


static inline void bios_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    wr_w(mem, off, v);
}

static inline uint32_t bios_u32(const uint8_t *mem, uint32_t off)
{
    return rd_l(mem, off);
}

static inline void bios_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    wr_l(mem, off, v);
}

SIS_PLACE(".text.setup")
/* The three $401Fxx services below land in .text.setup: the
 * catch-all chunk C at $20000 filled up when they were added, so
 * sys1.ld deals them a slice of the chunk I slack alongside the
 * other setup leaves. */
int32_t bios_classify(const uint8_t *mem, const struct bios_state *s)
{
    uint32_t rec = bios_u32(mem, s->ctl);
    /* $3F4C and $3F54: the pair is read as bytes, and $3F56 takes
     * the one's complement of the second before $3F58 compares. */
    uint8_t v = mem[rec + 0x0Au];
    uint8_t chk = (uint8_t)~mem[rec + 0x0Bu];

    if (v != chk)
        v = 0;
    /* $3F5E is a cmpi.b and $3F62 a bcs, so the bound is UNSIGNED
     * and the branch is taken BELOW it: $E0 and over answer 0,
     * and everything below answers (v & 3) + 1. A mismatched pair
     * therefore answers 1, not 0 - it is forced to 0 first, and 0
     * is below the bound. */
    if (v >= 0xE0u)
        return 0;
    return (int32_t)((v & 3u) + 1u);
}

SIS_PLACE(".text.setup")
int32_t bios_spend(uint8_t *mem, const struct bios_state *s, int32_t n)
{
    uint32_t total;

    /* $401C: no control descriptor, nothing to charge. */
    if (bios_classify(mem, s) == 0)
        return 1;
    total = (uint32_t)mem[s->cred] + mem[s->spare];
    /* $4032 compares as longs with $4034 a bcc, so this bound is
     * unsigned too. */
    if (total < (uint32_t)n)
        return 0;
    /* $403A/$403C tests the count SIGNED (tst.l then ble). The
     * byte's test at $403E/$4040 is tst.b then bls, and tst.b
     * CLEARS the carry, so bls there reduces to beq: the loop runs
     * while the byte is non-zero, which includes $80 and over. */
    while (n > 0 && mem[s->cred] != 0) {
        --n;
        mem[s->cred] = (uint8_t)(mem[s->cred] - 1u);
    }
    /* $4048 narrows the remainder to a byte before subtracting. */
    mem[s->spare] = (uint8_t)(mem[s->spare] - (uint8_t)n);
    return 1;
}

SIS_PLACE(".text.setup")
uint32_t bios_account(uint8_t *mem, const struct bios_state *s,
                      uint8_t newflags)
{
    uint32_t now = bios_u32(mem, s->ticks);
    uint32_t prev = bios_u32(mem, s->stamp);
    uint32_t gap = now - prev;
    uint8_t old = mem[s->flags];

    bios_put32(mem, s->stamp, now);
    /* $43F6 and $4402 test the OLD flag byte, which $4414 only
     * replaces afterwards. */
    if ((old & 1u) != 0)
        bios_put32(mem, s->stamp + 4u,
                   bios_u32(mem, s->stamp + 4u) + gap);
    if ((old & 2u) != 0)
        bios_put32(mem, s->stamp + 8u,
                   bios_u32(mem, s->stamp + 8u) + gap);
    bios_put32(mem, s->stamp + 12u,
               bios_u32(mem, s->stamp + 12u) + gap);
    mem[s->flags] = newflags;
    /* $4416: the answer is the address of the first counter. */
    return s->stamp + 4u;
}


SIS_PLACE(".text.setup")
void bios_erase(uint8_t *mem, const struct bios_erase *e, uint32_t desc)
{
    for (;;) {
        /* $2AD0: the string pointer, before the address is built. */
        uint32_t str = bios_u32(mem, desc + 2u);
        uint32_t at = bios_vaddr((int8_t)mem[desc], // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                                 (int8_t)mem[desc + 1u]); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
        uint16_t mode = at_u16(BIOS_VMODE_CELL);
        /* $2B20: a word from the table, then doubled into bytes.
         * The ROM re-reads it every pass; nothing in the loop
         * writes the mode, so hoisting it is the same thing. */
        uint32_t step =
            (uint32_t)bios_u16(mem, e->adv + (uint32_t)mode * 2u) * 2u;
        int32_t more;

        /* $2B0E tests the byte and post-increments before $2B12
         * clears, so one word goes per non-NUL character. */
        while (mem[str] != 0) {
            ++str;
            mem[at] = 0;
            mem[at + 1u] = 0;
            at += step;
        }
        /* $2B40 is a cmp.l of 1 against the sum with $2B42 a bge,
         * so the chain continues only while the sum exceeds 1. */
        more = (int32_t)(int8_t)mem[desc + 6u] + // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
            (int32_t)(int16_t)bios_u16(mem, e->limit);
        if (more <= 1)
            return;
        desc = bios_u32(mem, desc + 8u);
    }
}

SIS_PLACE(".text.setup")
int32_t bios_dereg(uint8_t *mem, const struct bios_dereg *d, uint32_t desc)
{
    unsigned int i;

    for (i = 0; i < 4u; i++) {
        if (bios_u32(mem, d->tab + i * 4u) == desc) {
            mem[d->flags + i] = 0;
            bios_put32(mem, d->tab + i * 4u, 0);
        }
    }
    bios_erase(mem, &d->er, desc);
    /* $26BA: the answer is always 1. */
    return 1;
}


SIS_PLACE(".text.setup")
/* NO `mem`: the destination is `base + index * 2` and `base` is an
 * absolute text-layer address, so the word goes out through at_put16. */
void bios_tpoke(uint32_t base, int32_t index, uint16_t value)
{
    at_put16(base + (uint32_t)(index * 2), value);
}

SIS_PLACE(".text.setup")
void bios_vinit(uint8_t *mem, const struct bios_vinit *t)
{
    uint32_t at;
    unsigned int i;

    /* $31D2 and $31E6: the config byte picks the layout, and a
     * missing cartridge signature forces the row-major one. */
    bios_put16(mem, t->mode, mem[t->cfg] != 0 ? 1u : 0u);
    if (bios_u16(mem, t->sig) != 0x4EF9u)
        bios_put16(mem, t->mode, 0);
    for (i = 0; i < 5u; i++)
        bios_put16(mem, t->cells[i], 0);
    /* $3216: the four registration slots and their flag bytes. */
    for (i = 0; i < 4u; i++) {
        mem[t->flags + i] = 0;
        bios_put32(mem, t->tab + i * 4u, 0);
    }
    /* $323E: words up to but not including the end address. */
    for (at = t->vid; at < t->vidend; at += 2u)
        bios_put16(mem, at, 0);
}


SIS_PLACE(".text.setup")
uint32_t bios_hiscore(uint8_t *mem, uint32_t ctl, uint32_t rec,
                      int32_t index)
{
    uint32_t base;
    uint32_t e;
    uint16_t packed;
    int i;

    /* $41E4 is a cmpl with a bcc, so the bound is UNSIGNED and a
     * negative index fails it. */
    if ((uint32_t)index > 9u)
        return 0;
    base = bios_u32(mem, ctl) + 30u;
    e = base + (uint32_t)index * 5u;
    /* $41FE through $4220: three bytes, most significant first. */
    bios_put32(mem, rec,
               ((uint32_t)mem[e] << 16) | ((uint32_t)mem[e + 1u] << 8) |
               mem[e + 2u]);
    /* $422C: the initials are one base-40 value across the last
     * two bytes, high byte first. */
    packed = (uint16_t)(((uint16_t)mem[e + 3u] << 8) | mem[e + 4u]);
    for (i = 2; i >= 0; i--) {
        uint16_t digit = (uint16_t)(packed % 40u);

        /* $4250, $4258 and $425C. The 26 bound is unsigned too. */
        if (digit == 0)
            digit = 32;
        else if (digit <= 26u)
            digit = (uint16_t)(digit + 64u);
        else
            digit = (uint16_t)(digit + 21u);
        mem[rec + 4u + (uint32_t)i] = (uint8_t)digit;
        packed = (uint16_t)(packed / 40u);
    }
    return rec;
}

int32_t bios_popev(uint8_t *mem, const struct bios_slice *s)
{
    uint32_t b = s->base;
    uint8_t head = mem[b + 0x12u];

    /* $4D72: equal is empty, and $4D94 answers -1. */
    if (head == mem[b + 0x13u])
        return -1;

    /* $4D7A advances the head before $4D7E decides the wrap, and
     * $4D7E tests the value the head had on entry. */
    mem[b + 0x12u] = (uint8_t)(head + 1u);
    if (head >= 15u)
        mem[b + 0x12u] = 0;

    /* $4D8A sign-extends the byte, so a head over 127 indexes
     * below the ring. Modelled, not clamped: the wrap is the
     * 68010's own address arithmetic. */
    {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        int32_t idx = (int8_t)head;
        uint32_t addr = b + 0x02u;

        addr += (uint32_t)idx;
        return (int32_t)mem[addr];
    }
}

void bios_vmode(uint8_t *mem, const struct bios_slice *s,
                struct bios_vmode *stage, uint16_t mode, uint16_t aux)
{
    /* The staged record is kept on both targets, so every host
     * vector and every board differential still asserts the same
     * thing. The word is recorded as the caller passed it, before
     * either bit-7 edit. */
    stage->entry = BIOS_VMODE;
    stage->mode = mode;
    stage->aux = aux;
    stage->n++;

#ifdef __m68k__
    /* On the cartridge the service is PERFORMED, and the difference
     * is not cosmetic: $4D98 posts a 255 event into the slice's
     * event ring, and that event is the only thing that clears
     * $4003B8. $1464A arms that cell through $100E0 and then gates
     * its second drain on it - a drain whose own countdown re-arms
     * the cell and so cannot end it. Modelled, the mode byte looked
     * right and no event was ever posted, so the cold boot drained
     * forever and main's frame loop never ran. Measured on the real
     * board: ring head 0, tail 1, ring[0] = 255, in the same frame
     * as the $100E0 call, and $4003B8 going 300 -> 0 with it.
     * See project-sisyphus-main-loop-never-runs-qwjx.
     *
     * $100E0's `MOVEQ #0,D0; MOVE.L D0,-(SP); MOVE.W $4003AE,D0;
     * MOVE.L D0,-(SP); JSR $254; ADDQ.L #8,SP` is the layout: the
     * option word is pushed LAST and so lands at the routine's
     * sp+4, which is args[0]; the zero is args[1]. The caller pops.
     *
     * The model below is replaced rather than added to, as with
     * $2A24: the real service writes the mode byte and clears those
     * cells itself, and doing both would be writing twice. */
    {
        uint32_t args[2];

        args[0] = mode;
        args[1] = aux;
        (void)bios_perform(BIOS_THUNK_4D98, 2u, args);
    }
    (void)mem;
    (void)s;
#else
    /* $4DB4 sets bit 7 again after $4DA2 cleared it, and $4DB8
     * stores only the low byte. */
    {
        uint32_t b = s->base;

        mem[b] = (uint8_t)(mode | 0x80u);
        mem[b + 0x01u] = 0;
        mem[b + 0x16u] = 0;
        mem[b + 0x17u] = 0;
        mem[b + 0x18u] = 0;
        mem[b + 0x19u] = 0;
    }
#endif
}

SIS_PLACE(".text.setup")
int32_t bios_budget(uint8_t *mem, const struct bios_state *s)
{
    int16_t cost = (int16_t)bios_classify(mem, s);

    /* $3F88: a cost of zero answers 24 and touches nothing. */
    if (cost == 0)
        return 24;

    /* $3F96 is cmp.w then bcs: the test is UNSIGNED. */
    while ((uint16_t)mem[s->cred] >= (uint16_t)cost) {
        mem[s->cred] = (uint8_t)(mem[s->cred] - (uint8_t)cost);
        mem[s->spare] = (uint8_t)(mem[s->spare] + (uint8_t)cost);
    }

    /* $3FAC is cmpi.b then bls, so 25 itself is left as it is. */
    if (mem[s->spare] > 25u)
        mem[s->spare] = 25;

    /* $3FB6 is muls.w #12 into a long, then divs.w by the cost,
     * and the quotient comes back zero-extended from the low
     * word. */
    return (int32_t)(uint16_t)(((int16_t)mem[s->spare] * 12) / cost);
}

SIS_PLACE(".text.setup")
int32_t bios_afford(uint8_t *mem, const struct bios_state *s, int32_t n)
{
    int16_t cost = (int16_t)bios_classify(mem, s);
    /* $3FD6 is mulu.w and $3FD8 truncates the product to a word
     * before the zero test. */
    uint16_t need = (uint16_t)((uint16_t)n * (uint16_t)cost);
    int32_t budget;

    if (need == 0)
        return 1;

    budget = bios_budget(mem, s);

    /* $3FF0 is cmp.l then blt: signed, against n * 12. */
    if (budget < (int32_t)(int16_t)n * 12)
        return 0;

    /* $3FF6 subtracts only the LOW BYTE of the product. */
    mem[s->spare] = (uint8_t)(mem[s->spare] - (uint8_t)need);
    return 1;
}

SIS_PLACE(".text.setup")
int32_t bios_startgame(uint8_t *mem, const struct bios_state *s, int32_t n)
{
    uint32_t rec;
    uint32_t base;
    uint32_t ticks;

    /* $4730 */
    if (n == 0)
        return bios_budget(mem, s);

    /* $4740 is cmp.l then bcc, so the bound is UNSIGNED. */
    if ((uint32_t)n > 2u)
        return 0;

    if (bios_afford(mem, s, n) == 0)
        return 0;

    /* $4754: two players latch flags of 3, anything else 1. */
    rec = bios_account(mem, s, (n == 2) ? 3u : 1u);

    /* $476A: everything below is written through the answer MINUS
     * four, which is `stamp` itself. */
    base = rec - 4u;
    ticks = bios_u32(mem, s->ticks);
    bios_put32(mem, base, ticks);
    bios_put32(mem, base + 4u, 0);
    bios_put32(mem, base + 8u, 0);
    return 1;
}

SIS_PLACE(".text.setup")
int32_t bios_register(uint8_t *mem, const struct bios_reg *r,
                      struct bios_blit *stage, uint32_t desc,
                      uint16_t dst, uint16_t attr)
{
#ifdef __m68k__
    /* $2A24 does BOTH halves itself - the blit and the slot - so on
     * the cartridge the port must NOT also model the registration,
     * or the descriptor would take two slots. The record is still
     * kept, so what a host vector asserts and what the board does
     * stay the same shape, but the work is the BIOS's.
     *
     * The record names $2572 because that is the request inside
     * $2A24 that a differential watches for; the trampoline called
     * is $100, which is $2A24 itself.
     *
     * Its answer is the one BIOS result the cartridge acts on, so it
     * comes back through D0 rather than being recomputed here. */
    {
        uint32_t args[3];

        args[0] = desc;
        args[1] = dst;
        args[2] = attr;
        stage->entry = BIOS_BLIT_WORDS;
        stage->desc = desc;
        stage->arg = dst;
        ++stage->n;
        (void)mem;
        (void)r;
        return (int32_t)bios_perform(BIOS_THUNK_2A24, 3u, args);
    }
#else
    unsigned int i;

    /* $2A3C: the blit is asked for before the table is looked at,
     * so it happens whether or not a slot is free. The record keeps
     * the word; the long $2A34 pushes is its sign extension. */
    bios_stage_blit(stage, BIOS_BLIT_WORDS, desc, dst);

    for (i = 0; i < 4u; i++) {
        /* $2A4E tests for NON-ZERO, so any value busies a slot. */
        if (mem[r->flags + i] != 0) {
            continue;
        }
        bios_put32(mem, r->tab + i * 4u, desc);
        mem[r->flags + i] = 2;
        bios_put16(mem, r->attr + i * 2u, attr);
        bios_put16(mem, r->dest + i * 2u, dst);
        mem[r->live + i] = 1;
        bios_put16(mem, r->zero + i * 2u, 0);
        return 1;
    }
    /* $2AB4: a full table answers 0, with the blit already made. */
    return 0;
#endif /* __m68k__ */
}

SIS_PLACE(".text.setup")
int32_t bios_counter(const uint8_t *mem, const struct bios_counter *c,
                     int32_t n)
{
    uint32_t ctl;
    uint32_t off;
    uint32_t fmt;
    uint32_t idx;
    uint32_t v;
    uint8_t d0;

    /* $0040F2: counter $D answers the config byte sign-extended,
     * and reads no block at all. */
    if (n == 13)
        return (int32_t)(int8_t)mem[c->cfg];

    /* $004106 is a cmp.l with bcc, so the bound is UNSIGNED. */
    if ((uint32_t)n > 13u)
        return -1;

    ctl = bios_u32(mem, c->ctl);
    d0 = mem[c->tab + (uint32_t)n * 2u];
    off = (uint32_t)(d0 & 0x1Fu);
    fmt = (uint32_t)(d0 & 0xE0u);
    idx = mem[c->tab + (uint32_t)n * 2u + 1u];
    v = mem[ctl + off];

    /* The BTST chain tests the MASKED byte, so these are bits 7,
     * 6 and 5 of (byte & $E0). */
    if ((fmt & 0x80u) != 0u)
        v = (v << 8) | mem[ctl + off + 1u];
    else if ((fmt & 0x40u) != 0u)
        v = (v << 4) | (uint32_t)(mem[ctl + off + 1u] >> 4);
    else if ((fmt & 0x20u) != 0u)
        v = ((v & 0x0Fu) << 8) + mem[ctl + off + 1u];

    /* $0041A0: an index below $40 appends one byte from ctl+$14. */
    if (idx < 0x40u)
        v = (v << 8) | mem[ctl + 0x14u + idx];

    /* $0041B4: counter $B alone shifts back down, leaving the data
     * half of its value and dropping the check byte. */
    if (n == 11)
        v >>= 8;

    return (int32_t)v;
}
