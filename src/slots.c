/* Slot index stamper: index byte plus zeroed status for every slot
 * in each bank. The marble bank additionally zeroes the two longs
 * and the flag byte the orientation code fills in. */
#include "slots.h"

#include "biosabi.h"
#include "cpuops.h"
#include "dchain.h"
#include "membus.h"
#include "memmap.h"
#include "rand.h"
#include "records.h"
#include "respawn.h"
#include "sysctl.h"
#include "collide.h"
#include "text.h"

/* Thin wrappers over src/membus.h, matching the dchain move:
 * the byte assembly used to opt this TU out of
 * SIS_NATIVE_MEMBUS at every one of its 582 call sites.
 * Names stay so the diff stays reviewable; they inline
 * to one load or store.
 *
 * Over the POINTER forms (rd_be16/rd_be32) rather than the
 * base-plus-offset ones: most call sites pass the image
 * base, but many pass a slot or work pointer instead, and
 * the plain forms would audit only the small offset there
 * instead of the true address. */
static inline uint16_t setup_u16(const uint8_t *mem, uint32_t off)
{
    return rd_be16(mem + off);
}

static inline uint32_t setup_u32(const uint8_t *mem, uint32_t off)
{
    return rd_be32(mem + off);
}

static uint16_t absdiff(int16_t a, int16_t b)
{
    uint16_t d = (uint16_t)(a - b);

    if ((int16_t)d < 0)
        d = (uint16_t)(-(int32_t)(int16_t)d);
    return d;
}

/* |v| >> 12 kept in a word, the tst/neg/swap pair the waypoint
 * chaser uses to turn a signed fixed-point distance into the
 * magnitude it compares and scores with. */
static uint16_t mag12(int32_t v)
{
    uint32_t a = (uint32_t)v;

    if (v < 0)
        a = (uint32_t)(0u - a);
    return (uint16_t)(a >> 12);
}

/* The octagonal distance both waypoint scorers use: sixteen
 * times the larger axis delta plus six times the smaller, kept
 * in sixteen bits. The ROM scales each delta left by four
 * first, then takes the six by shifting that product right
 * three and tripling it, so a delta past $FFF wraps BEFORE it
 * is tripled rather than after - which is what the mask keeps.
 * $14DEC and $15C46 both score this way and differ only in
 * their reject threshold. */
static uint16_t octdist(uint16_t dx, uint16_t dy)
{
    if ((uint16_t)(dy * 0x10u) < (uint16_t)(dx * 0x10u))
        return (uint16_t)(dx * 0x10u + (dy & 0xFFFu) * 6u);
    return (uint16_t)(dy * 0x10u + (dx & 0xFFFu) * 6u);
}

static inline void setup_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    wr_be16(mem + off, v);
}

static inline void setup_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    wr_be32(mem + off, v);
}

void sis_setup(struct sis_setup *t)
{
    uint8_t *pu = t->mem + t->slot_base;
    uint16_t n = setup_u16(t->mem, t->count_addr);
    uint16_t s;

    for (s = 0; s != n; s++) {
        if (pu[0x18] != 3)
            pu[0x18] = 0;
        if (pu[0x18] != 0) {
            uint16_t u1 =
                setup_u16(t->mem, t->pos_base + 0x14u + (uint32_t)s * 2u);
            int32_t g;

            pu[0x70] = 0xFF;
            pu[0x71] = 0xFF;
            setup_put32(pu, 0x0C,
                        (uint32_t)((int32_t)((u1 >> 8) & 0xFFu) * 0x80000 + 0x40000));
            setup_put32(pu, 0x10,
                        (uint32_t)((int32_t)(u1 & 0xFFu) * 0x80000 + 0x40000));
            setup_put16(t->mem, t->hi_addr, 0xFFFF);
            setup_put16(t->mem, t->lo_addr, 0xFFFF);
            sis_publish(pu, t->pst, t->wt);
            g = sis_ground(t->pst, 0, t->wt);
            setup_put32(pu, 0x14, (uint32_t)g);
            setup_put16(pu, 0xC4, 0);
            pu[0x1B] = 0;
            setup_put32(pu, 0x08, 0);
            setup_put32(pu, 0x04, 0);
            setup_put32(pu, 0x00, 0);
            pu[0x57] = 0;
            pu[0x56] = 0;
            pu[0x1A] = 0;
            pu[0x18] = 1;
            setup_put32(pu, 0x5A, 0);
            pu[0x36] = 0;
            pu[0x58] = 0;
            pu[0xCB] = 0;
            pu[0xD8] = 0;
            pu[0x67] = 0;
            pu[0xD1] = 0;
            setup_put32(pu, 0x26, 0);
            setup_put32(pu, 0x22, 0);
            sis_windrose((struct sis_player_rec *)pu, t->d4, t->d5);
            sis_scroll(pu, 0, t->pst, t->scroll_ref, t->wt);
            sis_orient((struct sis_player_rec *)pu);
            sis_gate(pu, s < 2, t->sst, t->sight);
            sis_spawn(t->slots, t->list, 1, pu[0x19], t->ext);
            if ((int16_t)setup_u16(t->mem, t->state_addr) < 2)
                setup_put16(pu, 0x6A, 0);
            pu[0x6C] = 9;
            pu[0x6E] = 0xFF;
            if (setup_u16(t->mem, t->state_addr) == 3) {
                pu[0x58] = pu[0x19] == 0 ? 0x17 : 0x18;
                pu[0x59] = 0xFF;
            }
        }
        pu += 0xE2;
    }
}

/* Player-slot reset: two stride-0xE2 slots, then the tail
 * cells. The count word compares signed, matching the
 * 68010 CMP.W; the dead arm leaves +0x1A alone. Lands in
 * .text.atl: chunk B holds the rest of slots.o and is
 * nearly full, so sys1.ld deals this routine a slice of
 * the chunk G slack. */
/* NO ARGUMENTS AT ALL, WHICH IS WHAT THE ROM HAS. $10456 reads
 * nothing off its frame: $1045A loads $400018 as an immediate and
 * every one of the thirteen cells after it is a literal too. The
 * context was the largest left in the port and ALL of it was ours, so
 * dropping it leaves `void` in and out and rom3_10456 a bare jmp.
 *
 * NAMING THE CELLS IS WHAT MADE THIS POSSIBLE, and it was the work:
 * only $400018 and $40098C were in the map, so eight cells went in
 * first, each sized by the instruction that establishes its width and
 * described by the routines that xref it. Two pairs fell out of that
 * - $4003DC with $4003E0, and the three at $400654 - because they
 * abut their neighbours exactly. See tools/memmap.py.
 *
 * THE COUNT COMPARES SIGNED, matching $10472's CMP.W, and the dead
 * arm leaves +$1A alone. Lands in .text.atl: chunk B holds the rest
 * of slots.o and is nearly full, so sys1.ld deals this routine a
 * slice of the chunk G slack. */
SIS_PLACE(".text.atl")
void sis_slotreset(void)
{
    int16_t n = (int16_t)setup_u16(SIS_AT(SIS_NSLOTS_ADDR), 0);
    unsigned int c;

    for (c = 0; c < 2; c++) {
        uint8_t *s = SIS_AT(SIS_SLOTS_ADDR + c * 0xE2u);

        setup_put32(s, 0xBC, 0);
        setup_put16(s, 0xD2, 0);
        s[0x19] = (uint8_t)c;
        if ((int16_t)c < n) {
            s[0x18] = 3;
            s[0x1A] = 6;
        } else {
            s[0x18] = 0;
        }
        /* +$A AND NOT +0, WHICH THIS PORT HAD WRONG. $104AA is
         * `move.b #-1,(0xa,A0,D0.l)` with A0 = $40098C and D0 = c*12,
         * so the bytes written are $400996 and $4009A2 - the
         * displacement is in the extension word $080A, which is easy
         * to read past. The port wrote $40098C and $400998 instead,
         * and NOTHING CAUGHT IT: diff_10456 drives the ROM entry and
         * has the right pair, while the host vectors staged and
         * asserted at the port's offset. A fixture written from the
         * port agrees with the port. */
        *SIS_AT(SIS_HUDREC_ADDR + 0xAu + c * 12u) = 0xFF;
    }
    *SIS_AT(SIS_RAM_3A4_ADDR) = 0xFF;
    *SIS_AT(SIS_RAM_3BA_ADDR) = 0;
    *SIS_AT(SIS_RAM_3DC_ADDR + 4u) = 0;
    setup_put32(SIS_AT(SIS_RAM_010_ADDR), 0, 0);
    *SIS_AT(SIS_RAM_3E8_ADDR) = 1;
    *SIS_AT(SIS_RAM_398_ADDR) =
        (uint8_t)(*SIS_AT(SIS_RAM_3DC_ADDR) & 0x30u);
    *SIS_AT(SIS_RAM_654_ADDR) = 0;
    *SIS_AT(SIS_RAM_654_ADDR + 2u) = 0;
    *SIS_AT(SIS_RAM_654_ADDR + 4u) = 0;
}

/* Display-arm record reset (FUN_00010392): six passes, each
 * clearing a record's status byte at +0x18 and stamping its own
 * index at +0x19. The bases are the same six arm-record arrays
 * $26F3E dispatches through, which is why the fields carry the
 * sis_btables names; the strides and counts below are the ROM's
 * own, read off $103A0, $103BE, $103DC, $103FA, $10418 and
 * $10444 and their cmpi.b bounds. The last pass also clears the
 * +0x0C and +0x10 longs and the +0x1F byte ($1043A, $10436 and
 * $1043E), before the index stamp, on the same record. */
SIS_PLACE(".text.setup")
void sis_armreset(const struct sis_armreset *t)
{
    const uint32_t base[6] = {
        t->f0ba, t->f096, t->f07a, t->f006, t->effe, t->f016
    };
    /* The $60 entry is the actor struct's own size rather than a
     * fourth spelling of it: records.h asserts that against the
     * immediate $1493C holds, so a stride that drifted from the
     * layout would not build. The other five have no struct yet. */
    static const uint8_t stride[6] = {
        0x38, 0x28, 0x42, (uint8_t)SIS_ACTOR_STRIDE, 0x7C,
        (uint8_t)SIS_DRIVE_STRIDE
    };
    static const uint8_t count[6] = { 10, 9, 7, 4, 2, 25 };
    uint8_t *mem = t->mem;
    unsigned int p;

    /* THE TABLES ARE HOISTED AND THE SIXTH ARRAY IS ITS OWN LOOP,
     * because the ROM has no tables at all: $10392 is six unrolled
     * walks, each with its base as an immediate and its count as a
     * literal compare. Reading stride[p] and count[p] back on every
     * one of the 57 iterations, and testing `p == 5` there too, is
     * what this port was paying for the table it keeps. */
    for (p = 0; p < 5; p++) {
        uint32_t r = base[p];
        uint32_t st = stride[p];
        unsigned int n = count[p];
        unsigned int i;

        for (i = 0; i < n; i++) {
            mem[r + SIS_REC_AT(status)] = 0;
            mem[r + SIS_REC_AT(index)] = (uint8_t)i;
            r += st;
        }
    }

    /* The sixth clears four more fields per record, which is the
     * only reason the loop above was ever asking which array it was
     * on. */
    {
        uint32_t r = base[5];
        unsigned int i;

        for (i = 0; i < SIS_DRIVE_COUNT; i++) {
            mem[r + SIS_REC_AT(status)] = 0;
            setup_put32(mem, r + SIS_REC_AT(pos_y), 0);
            setup_put32(mem, r + SIS_REC_AT(pos_x), 0);
            /* +$1F IS THIS KIND'S FLAVOR, which is why only this
             * loop clears it: $13068 dispatches on (0x1F,A2)
             * against 3, 6 and $19. The prefix still ends at +$1B,
             * since type 4 has an animation pointer over +$1C to
             * +$1F - the byte is the drive record's own. */
            mem[r + SIS_DRIVE_AT(flavor)] = 0;
            mem[r + SIS_REC_AT(index)] = (uint8_t)i;
            r += SIS_DRIVE_STRIDE;
        }
    }
}

/* Display cursor seeder: page-select the cursors, replay the
 * display words with pen packing, and write the cursors back
 * past every entry written. The shift truncates to a word
 * first, matching the 68010 ASL.L plus MOVE.W pair. Lands in
 * .text.setup: chunk B is full, so sys1.ld deals the setup
 * leaves a slice of their own. */
SIS_PLACE(".text.setup")
void sis_curseed(struct sis_curseed *t)
{
    uint8_t *mem = t->mem;
    uint16_t b0 = (uint16_t)(setup_u16(mem, t->ae_addr) ^ 8u);
    uint32_t wpg = ((uint32_t)(b0 & 8u) << 5) * 2u;
    uint32_t rpg = 0x200u - wpg;
    uint32_t wbase = t->play_addr + wpg;
    uint32_t rbase = t->play_addr + rpg;
    uint32_t sh = ((uint32_t)t->param << 5) & 0xFFFFu;
    int k;
    int n = 0;

    setup_put16(mem, t->b0_addr, b0);
    setup_put32(mem, t->c402_addr, wbase + 0x180u);
    setup_put32(mem, t->cf6_addr, wbase);
    setup_put32(mem, t->cfe_addr, wbase + 0x100u);
    setup_put32(mem, t->cfa_addr, wbase + 0x80u);
    for (k = 0; k < 60; k++) {
        uint16_t w0 = setup_u16(mem, rbase + (uint32_t)k * 2u);
        uint16_t sum = (uint16_t)(w0 + sh);
        int16_t r3;

        setup_put16(mem, wbase + (uint32_t)k * 2u,
                    (uint16_t)((sum & 0x3FFFu) | (w0 & 0xC000u)));
        setup_put16(mem, wbase + 0x80u + (uint32_t)k * 2u,
                    setup_u16(mem, rbase + 0x80u + (uint32_t)k * 2u));
        setup_put16(mem, wbase + 0x100u + (uint32_t)k * 2u,
                    setup_u16(mem, rbase + 0x100u + (uint32_t)k * 2u));
        setup_put16(mem, wbase + 0x180u + (uint32_t)k * 2u,
                    setup_u16(mem, rbase + 0x180u + (uint32_t)k * 2u));
        n = k + 1;
        r3 = (int16_t)setup_u16(mem, rbase + 0x180u + (uint32_t)k * 2u);
        if (k == r3)
            break;
    }
    setup_put32(mem, t->c402_addr, wbase + 0x180u + (uint32_t)n * 2u);
    setup_put32(mem, t->cf6_addr, wbase + (uint32_t)n * 2u);
    setup_put32(mem, t->cfe_addr, wbase + 0x100u + (uint32_t)n * 2u);
    setup_put32(mem, t->cfa_addr, wbase + 0x80u + (uint32_t)n * 2u);
}

/* First-free record scan: 25 table longs, first clear +0x18
 * byte wins, -1 when none does. The do-once tail matches the
 * ROM's CMPI.B loop, which also runs the body once for a zero
 * trip count. Lands in .text.setup with the other setup
 * leaves. */
SIS_PLACE(".text.setup")
/* NO CONTEXT AND NO `mem`. The struct held exactly two members and one
 * was the image pointer; the other, the table base, VARIES by caller -
 * $12D6E scans the drive table and sis_plantrec whichever its own
 * context names - so it stays, as the argument it always was in
 * substance. A two-member context whose only real member is a
 * parameter is a parameter with extra steps. */
int32_t sis_freescan(uint32_t tab_addr)
{
    unsigned int c = 0;

    for (;;) {
        uint32_t rec = at_u32(tab_addr + c * 4u);

        if (at_b(rec + 0x18u) == 0)
            return (int32_t)rec;
        c++;
        if (c == 25u)
            break;
    }
    return -1;
}

/* Marble free-slot scan: 2 table longs, last clear +0x18
 * byte wins, -1 when none does. The BNE counter makes 2
 * the exact trip total. Lands in .text.setup with the
 * other setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_marbfree(const struct sis_marbfree *t)
{
    const uint8_t *mem = t->mem;
    int32_t found = -1;
    unsigned int c;

    for (c = 0; c < SIS_MARBLE_COUNT; c++) {
        uint32_t rec = setup_u32(mem, t->tab_addr + c * 4u);

        if (mem[rec + SIS_REC_AT(status)] == 0)
            found = (int32_t)rec;
    }
    return found;
}

/* Foe free-slot scan: 4 table longs, last clear +0x18
 * byte wins, -1 when none does. The BNE counter makes 4
 * the exact trip total. Lands in .text.setup with the
 * other setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_foefree(const struct sis_foefree *t)
{
    const uint8_t *mem = t->mem;
    int32_t found = -1;
    unsigned int c;

    for (c = 0; c < 4u; c++) {
        uint32_t rec = setup_u32(mem, t->tab_addr + c * 4u);

        if (mem[rec + 0x18u] == 0)
            found = (int32_t)rec;
    }
    return found;
}

/* Foe holder check: 4 stride-$60 records, a live
 * record holding the caller long reports 1, else 0. The
 * BNE counter makes 4 the exact trip total, with an early
 * return on a hit. Lands in .text.setup with the other
 * setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_foeheld(const struct sis_foeheld *t)
{
    const uint8_t *mem = t->mem;
    uint32_t want = setup_u32(mem, t->rec_addr + 2u);
    unsigned int i;

    for (i = 0; i < 4u; i++) {
        uint32_t s = t->base_addr + i * 0x60u;

        if (mem[s + 0x18u] != 0 && setup_u32(mem, s + 0x4Eu) == want)
            return 1;
    }
    return 0;
}

/* Acid holder check: 7 stride-$42 records, a live
 * record holding the caller long reports 1, else 0. The
 * BNE counter makes 7 the exact trip total, with an early
 * return on a hit. Lands in .text.setup with the other
 * setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_acidheld(const struct sis_acidheld *t)
{
    const uint8_t *mem = t->mem;
    uint32_t want = setup_u32(mem, t->rec_addr + 2u);
    unsigned int i;

    for (i = 0; i < 7u; i++) {
        uint32_t s = t->base_addr + i * 0x42u;

        if (mem[s + 0x18u] != 0 && setup_u32(mem, s + 0x30u) == want)
            return 1;
    }
    return 0;
}

/* Acid free-slot scan: 7 stride-$42 records, last
 * clear +0x18 byte wins, -1 when none does. The byte BNE
 * counter makes 7 the exact trip total. Lands in
 * .text.setup with the other setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_acidfree(const struct sis_acidfree *t)
{
    const uint8_t *mem = t->mem;
    int32_t found = -1;
    unsigned int c;

    for (c = 0; c < 7u; c++) {
        uint32_t rec = t->base_addr + c * 0x42u;

        if (mem[rec + 0x18u] == 0)
            found = (int32_t)rec;
    }
    return found;
}

/* Scroll packer: publish the slot point, then pack the
 * kind-2 scroll long the $150D0 packer emits. The word
 * arithmetic matches the ROM exactly; the sight walk is
 * the caller's job. Lands in .text.setup with the other
 * setup leaves. */
SIS_PLACE(".text.setup")
/* NO `mem` AND NO CONTEXT. Its three cells were the display pair and
 * the height word, and EVERY shipped closure passed the same three:
 * board.c's {B_G690, B_G692, B_H97E} and rom3.c's rom3_acidpack are the
 * same addresses in two spellings, which is the tell that they are
 * facts about the board rather than a caller's choice. The order pair
 * this computes is the game's one shape for it, the same hi/lo that
 * sis_textpos and $18972 build - see sis_hud_rec's `order`. */
void sis_1778e(const struct sis_rec_head *slot)
{
    uint16_t gx = rd_be16(slot->pos_x);
    uint16_t gy = rd_be16(slot->pos_y);
    int16_t hi = (int16_t)(uint16_t)((int)(int16_t)gy - (int)(int16_t)gx + 0x88);
    int16_t avg = (int16_t)(((int32_t)(int16_t)gx + (int32_t)(int16_t)gy) >> 1);
    int16_t lo = (int16_t)(uint16_t)((int)rd_be16(slot->ground) +
                                     (int)at_u16(SIS_H97E_ADDR) + 0x54 - avg);
    uint32_t v = ((uint32_t)(uint16_t)hi << 16) | (uint16_t)lo;

    /* THROUGH THE STRUCT, NOT THE OFFSET. $400690 and $400692 are
     * `pub.pub_x` and `pub.pub_y` of struct sis_dispblock, which
     * records.h annotates as "outer +$26" and "outer +$28" - the two
     * cells a HUD record's pos pair is copied to and the two sis_pubreq
     * writes. Spelling them as $26 and $28 said where they are; this
     * says what they are, and a block that moves takes them with it. */
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x), gx);
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y), gy);
    /* +$28 IS PAST THE HEAD, and it is `clear_28` in both the acid and
     * the actor record - both kinds this routine runs on carry it at
     * that offset, which is why the parameter is the PREFIX and the
     * write is an offset from it.
     *
     * Written as an address rather than as wr_be32((uint8_t *)slot +
     * 0x28). The two say the same thing and measure the same, but the
     * pointer form is a write 40 bytes into a 28-byte field as far as
     * the analyzer can see, and it is right to say so: only the
     * CALLER's record type knows the cell is there.
     *
     * THE OFFSET STILL COMES FROM A STRUCT, which is the part a bare
     * $28 was getting wrong. records.h asserts clear_28 at $28 in BOTH
     * kinds this runs on - acid_rec and actor_rec - so naming it here
     * is what ties the write to the field, and either assert failing
     * would stop the build rather than moving the write. */
    at_put32(SIS_OFF(slot) + SIS_ACID_AT(clear_28), v);
}

/* Acid stepper: velocity step toward the target
 * record, direction frame stamp, follow-cell link, and
 * player-slot index flag. The byte BNE counter makes the
 * scan length exact. Lands in .text.setup with the other
 * setup leaves. */
SIS_PLACE(".text.setup")
/* ONE ARGUMENT, WHICH IS WHAT $1D242 TAKES: $1D246 reads the record
 * from $18(A7) and that is the whole stack. `mem` was ours, and so were
 * `base` and `cnt_addr` - the decompile shows `&DAT_00400018` and
 * `_DAT_00400396` as absolutes inside the routine, which are
 * SIS_SLOTS_ADDR and SIS_NSLOTS_ADDR. The same pair sis_seek was
 * carrying, found the same way. */
void sis_acidstep(struct sis_acid_rec *rec)
{
    int16_t x = (int16_t)((int32_t)rd_be32(rec->h.pos_x) >> 19);
    int16_t y = (int16_t)((int32_t)rd_be32(rec->h.pos_y) >> 19);
    uint32_t tgt = rd_be32(rec->def_cur);
    int16_t tx = (int16_t)(int8_t)at_b(tgt);
    int16_t ty = (int16_t)(int8_t)at_b(tgt + 1u);
    int8_t dx = 0;
    int8_t dy = 0;
    uint16_t n = at_u16(SIS_NSLOTS_ADDR);
    uint8_t c = 0;

    if (rd_be32(rec->h.vel_x) == 0) {
        if (x > tx)
            dx = -8;
        else if (x < tx)
            dx = 8;
        else if (y > ty)
            dy = -8;
        else if (y < ty)
            dy = 8;
    } else {
        if (y > ty)
            dy = -8;
        else if (y < ty)
            dy = 8;
        else if (x > tx)
            dx = -8;
        else if (x < tx)
            dx = 8;
    }
    /* THE FOUR SCRIPTS ARE THE ROM'S OWN - the decompile shows each as a
     * pointer to a fixed ROM address, so they are immediates and not
     * context. They were four bare literals here until somebody asked
     * what $20EC4 was; each is a list of longs ending in $FFFFFFFF, and
     * memmap.py names all four with the extents read off the running
     * ROM. They are named for the SIGN that selects them rather than
     * for a direction, because dx > 0 is not "right" in an isometric
     * game.
     *
     * The script goes to `seq_head` and is copied into `seq_cur` after,
     * which is the order $1D242 does it in. */
    if (dy > 0)
        wr_be32(rec->seq_head, SIS_ACIDSEQ_YPOS_ADDR);
    else if (dy < 0)
        wr_be32(rec->seq_head, SIS_ACIDSEQ_YNEG_ADDR);
    else if (dx > 0)
        wr_be32(rec->seq_head, SIS_ACIDSEQ_XPOS_ADDR);
    else
        wr_be32(rec->seq_head, SIS_ACIDSEQ_REST_ADDR);
    wr_be32(rec->h.vel_x, (uint32_t)(int32_t)dx << 16);
    wr_be32(rec->h.vel_y, (uint32_t)(int32_t)dy << 16);
    wr_be32(rec->seq_cur, rd_be32(rec->seq_head));
    rec->counter = 0;
    rec->limit = 2;
    while ((uint16_t)c != n) {
        uint32_t s = SIS_SLOTS_ADDR + (uint32_t)c * SIS_PLAYER_STRIDE;

        if (at_b(s + SIS_REC_AT(status)) == 1 &&
            at_b(s + SIS_REC_AT(spawn_attr)) == rec->h.spawn_attr &&
            at_b(s + SIS_REC_AT(spawn_attr)) == 6) {
            rec->limit = 1;
            break;
        }
        c++;
    }
}

/* Acid mover: advance the target record on arrival,
 * then step toward it. The advance compares the slot tile
 * against the record head bytes, indexing the record table
 * by the record index byte. Lands in .text.setup with the
 * other setup leaves. */
SIS_PLACE(".text.setup")
/* ONE ARGUMENT, as $1D1EE's `movea.l $8(a7),a0` says, and the sub-call
 * needs no context either - sis_acidstep reads SIS_SLOTS_ADDR and
 * SIS_NSLOTS_ADDR itself now. So `struct sis_acidmove` and `struct
 * sis_acidstep` are both gone, and so is the four-field copy that used
 * to stage the second from the first. */
void sis_acidmove(struct sis_acid_rec *rec)
{
    uint32_t tgt = rd_be32(rec->def_cur);
    int16_t x = (int16_t)((int32_t)rd_be32(rec->h.pos_x) >> 19);
    int16_t y = (int16_t)((int32_t)rd_be32(rec->h.pos_y) >> 19);

    /* ON ARRIVAL, ADVANCE THE CURSOR. The third byte of the entry is a
     * signed step scaled by 4 off `def_base`, which is the same
     * base-plus-cursor pair the marble records carry under these
     * names. */
    if ((int16_t)(int8_t)at_b(tgt) == x &&
        (int16_t)(int8_t)at_b(tgt + 1u) == y)
        wr_be32(rec->def_cur,
                rd_be32(rec->def_base) +
                (uint32_t)((int32_t)(int8_t)at_b(tgt + 2u) * 4));
    sis_acidstep(rec);
}

/* Marble placer: level-table straddle planting plus the
 * stale-record kill sweep. A spent free-slot scan ends
 * planting early; the BNE trip totals stay exact on both
 * the free scan and the sweep. Lands in .text.setup with
 * the other setup leaves. */
SIS_PLACE(".text.setup")
void sis_marbplace(int p1, int p2, const struct sis_marbplace *t)
{
    uint8_t *mem = t->mem;
    uint16_t idx = setup_u16(mem, t->lvl_idx);
    uint32_t e = setup_u32(mem, t->lvl_tab + (uint32_t)idx * 4u);
    int8_t c1 = (int8_t)p1;
    int8_t c2 = (int8_t)p2;
    struct sis_marbfree find;
    struct sis_marbmatch held;
    unsigned int k;

    find.mem = mem;
    find.tab_addr = t->free_tab;
    held.mem = mem;
    held.base_addr = t->marb_base;
    while ((int8_t)mem[e] != -1) {
        int32_t rec = sis_marbfree(&find);

        if (rec == -1)
            break;
        held.rec_addr = e;
        if (sis_marbmatch(&held) == 0) {
            int8_t b0 = (int8_t)mem[e];
            int8_t b1 = (int8_t)mem[e + 1u];

            if ((c2 == b0 || c2 == b1) && (c1 < b0 || b1 < c1)) {
                uint32_t s = (uint32_t)rec;
                uint32_t ptr = setup_u32(mem, e + SIS_SPAWN_AT(def));
                int8_t px = (int8_t)mem[ptr + SIS_NODE_AT(x)];
                int8_t py = (int8_t)mem[ptr + SIS_NODE_AT(y)];
                int32_t g;
                unsigned int j;

                setup_put32(mem, s + SIS_MARBLE_AT(def_cur), ptr);
                setup_put32(mem, s + SIS_MARBLE_AT(def_base), ptr);
                mem[s + SIS_REC_AT(spawn_attr)] = mem[e + SIS_SPAWN_AT(attr)];
                setup_put16(mem, s + SIS_MARBLE_AT(span_lo),
                            (uint16_t)(int16_t)b0);
                setup_put16(mem, s + SIS_MARBLE_AT(span_hi),
                            (uint16_t)(int16_t)b1);
                /* ONE GRAPH IS SPECIAL-CASED BY ADDRESS at $15A9A,
                 * level 2's first entry and no other. */
                if (setup_u32(mem, s + SIS_MARBLE_AT(def_base)) == 0x2276Eu) {
                    int16_t w78 =
                        (int16_t)((int)setup_u16(mem,
                                                 s + SIS_MARBLE_AT(span_hi)) -
                                  0x10);

                    setup_put16(mem, s + SIS_MARBLE_AT(span_hi),
                                (uint16_t)w78);
                }
                /* `<< $13` plus $40000 at $15AAC: the node's tile
                 * becomes a position centred in its cell. */
                setup_put32(mem, s + SIS_REC_AT(pos_x),
                            (uint32_t)((int32_t)px * 0x80000 + 0x40000));
                setup_put32(mem, s + SIS_REC_AT(pos_y),
                            (uint32_t)((int32_t)py * 0x80000 + 0x40000));
                setup_put16(mem, t->hi_addr, 0xFFFFu);
                setup_put16(mem, t->lo_addr, 0xFFFFu);
                sis_rbab2(&((const struct sis_marble_rec *)(mem + s))->h);
                g = sis_rground(0);
                setup_put32(mem, s + SIS_REC_AT(ground), (uint32_t)g);
                setup_put16(mem, s + SIS_MARBLE_AT(word6C), 0xFFFFu);
                setup_put32(mem, s + SIS_REC_AT(vel_y), 0);
                setup_put32(mem, s + SIS_REC_AT(vel_x), 0);
                mem[s + SIS_REC_AT(status)] = 1;
                mem[s + SIS_MARBLE_AT(flag36)] = 0;
                mem[s + SIS_REC_AT(mode)] = 0x20;
                setup_put32(mem, s + SIS_MARBLE_AT(clear_22), 0);
                setup_put32(mem, s + SIS_MARBLE_AT(clear_1E), 0);
                mem[s + SIS_MARBLE_AT(flag67)] = 0;
                mem[s + SIS_MARBLE_AT(flag56)] = 0;
                mem[s + SIS_MARBLE_AT(flag58)] = 0;
                /* FIVE SLOTS ON A GRAPH NODE'S STRIDE, leading word
                 * only, which is what `mulu #6` at $15B32 does. */
                for (j = 0; j < 5u; j++)
                    setup_put16(mem,
                                s + SIS_MARBLE_AT(trail) + j * SIS_NODE_STRIDE,
                                0);
                sis_rscroll((struct sis_scroll_rec *)(mem + s), 0);
                sis_spawnrec(2, (int)(int8_t)mem[s + SIS_REC_AT(index)],
                             t->spawn);
            }
        }
        e += SIS_SPAWN_STRIDE;
    }
    /* $15B72: the span is a QUERY KEY, not a position - sweep the
     * live records and kill the one the marble has walked out of. */
    for (k = 0; k < SIS_MARBLE_COUNT; k++) {
        uint32_t s = t->marb_base + k * SIS_MARBLE_STRIDE;

        if (mem[s + SIS_REC_AT(status)] != 0) {
            int16_t w76 =
                (int16_t)setup_u16(mem, s + SIS_MARBLE_AT(span_lo));
            int16_t w78 =
                (int16_t)setup_u16(mem, s + SIS_MARBLE_AT(span_hi));
            int16_t q1 = (int16_t)c1;
            int16_t q2 = (int16_t)c2;

            if ((q1 == w76 && q2 < w76) || (q1 == w78 && w78 < q2))
                /* 1, 0 from $15BAC's `pea $0001` / `clr.l`. This site
                 * used the wiring's fields untweaked, so it inherited
                 * whatever the board happened to set - which was 0, 0 -
                 * and never modelled its own modes at all. The host
                 * fixture set clear = 1, grant = 0 and was right. */
                sis_killslot((struct sis_rec_head *)(mem + s), 1, 0);
        }
    }
}

/* Marble holder check: 2 stride-$7C records, a live
 * record holding the caller long reports 1, else 0. The
 * BNE counter makes 2 the exact trip total, with an early
 * return on a hit. Lands in .text.setup with the other
 * setup leaves. */
SIS_PLACE(".text.setup")
int32_t sis_marbmatch(const struct sis_marbmatch *t)
{
    const uint8_t *mem = t->mem;
    uint32_t want = setup_u32(mem, t->rec_addr + SIS_SPAWN_AT(def));
    unsigned int i;

    for (i = 0; i < SIS_MARBLE_COUNT; i++) {
        uint32_t s = t->base_addr + i * SIS_MARBLE_STRIDE;

        if (mem[s + SIS_REC_AT(status)] != 0 &&
            setup_u32(mem, s + SIS_MARBLE_AT(def_base)) == want)
            return 1;
    }
    return 0;
}

/* Record planter: scan for the first free record, then run
 * sub 0 with the caller pointer; a full table skips the
 * call. Lands in .text.setup with the other setup leaves. */
SIS_PLACE(".text.setup")
void sis_plantrec(const struct sis_plantrec *t)
{
    int32_t rec = sis_freescan(t->ftab_addr);

    if (rec != -1)
        sis_recctl((uint32_t)rec, 0, t->ptr_addr);
}

/* Word-table copy: ascending word copy, the DBF tail making
 * count the exact word total. Lands in .text.atl with the
 * other setup-pair ports. */
SIS_PLACE(".text.atl")
void sis_wordcopy(const struct sis_wordcopy *t)
{
    uint8_t *mem = t->mem;
    uint32_t d = t->dst_addr;
    uint32_t s = t->src_addr;
    unsigned int i;

    for (i = 0; i < t->count; i++) {
        setup_put16(mem, d, setup_u16(mem, s));
        d += 2u;
        s += 2u;
    }
}

/* Palette clear: ascending long clear, the DBF tail making
 * longs the exact long total.
 *
 * NO LONGER IN .text.atl, and the reason is substitution. That
 * attribute is a cartridge PLACEMENT decision - sys1.ld puts the group
 * in hole A2 - but a named section is INDIVISIBLE, so -ffunction-
 * sections cannot split it and --gc-sections pulls every routine in
 * the group along with this one. Linking it into ROM3 dragged in
 * sis_121b8, sis_rstep, sis_rscroll and sis_gate, none of which this
 * reaches. Placement is the paused work; separability is the live
 * work, so it goes to the catch-all hole instead. */
void sis_palclear(void)
{
    uint8_t *p = SIS_AT(SIS_PALETTE_ADDR);
    unsigned int i;

    /* The unrolled loop below writes thirty-two bytes a turn, so a cell
       length that is not a multiple of thirty-two would clear short. A
       negative array size is the C99 way to fail that at compile time
       rather than on the board. */
    typedef char sis_palette_len_is_a_multiple_of_32[
        (SIS_PALETTE_LEN % 32u) == 0u ? 1 : -1];
    (void)sizeof(sis_palette_len_is_a_multiple_of_32);

    /* $0121AC counts $1FF down through a dbf, so 512 longs - which is
     * SIS_PALETTE_LEN / 4, taken from the cell rather than retyped
     * here. The context this used to take held the base, the count and
     * the image, and all three are now facts the map states once.
     *
     * EIGHT LONGS AN ITERATION, and the arithmetic is the reason. GCC
     * already emits the ROM's own store, `clrl %a0@+`, so the clears
     * cost the same on both sides; the entire gap was LOOP CONTROL.
     * The ROM's dbf decrements and branches in one instruction, where
     * GCC tests the pointer against the end with `cmpal #11536384,%a0`
     * - an immediate long compare, about 14 cycles, which it prefers
     * at -Os because it costs no register. 14 by 512 iterations is
     * 7,168 against a measured gap of 7,162.
     *
     * Counting DOWN does not help: GCC recognises the counter as a
     * redundant induction variable beside the pointer and eliminates
     * it, emitting the same compare. Tried, measured, unchanged.
     *
     * So the test is paid an eighth as often instead, and that is
     * enough to BEAT the ROM: 18,457 cycles to 10,009, or 0.88x. The
     * writes are the same 512 longs in the same ascending order, which
     * is what the A/B compares and what the colour RAM sees.
     *
     * WHY EIGHT AND NOT MORE. Measured: 4x is 11,801 cycles at 34
     * bytes, 8x is 10,009 at 50, 16x is 9,113 at 82. Each doubling
     * halves the loop control but leaves more of the clears on a
     * displacement - seven in eight rather than three in four - so the
     * curve flattens. 16x buys nine percent for sixteen lines of
     * near-identical copy, which is a readability price rather than a
     * size one. Eight is where it stops paying.
     *
     * A postincrement store would beat a displaced one, but that is
     * not reachable from C: writing it as eight `p += 4` steps makes
     * GCC fold them straight back into displacements plus one lea.
     * Tried, byte-identical output. */
    for (i = SIS_PALETTE_LEN / 32u; i != 0u; i--) {
        wr_be32(p, 0);
        wr_be32(p + 4, 0);
        wr_be32(p + 8, 0);
        wr_be32(p + 12, 0);
        wr_be32(p + 16, 0);
        wr_be32(p + 20, 0);
        wr_be32(p + 24, 0);
        wr_be32(p + 28, 0);
        p += 32;
    }
}

/* Table tail: 32-word ascending copy, the ROM's byte
 * counter making 32 the exact trip total. Lands in
 * .text.setup with the other setup leaves.
 *
 * -O2 FOR THIS ONE FUNCTION, measured: 1.62x against the ROM at -Os
 * and 0.95x at -O2, which is 1811 cycles against 1063. At -Os the one
 * move compiled to `movew %a0@(0,%d1:l),%a1@(0,%a0:l)`, indexed on BOTH
 * operands so two effective addresses are rebuilt every word, with a
 * `moveq #64` reloaded inside the loop on top. -O2 walks an end
 * pointer with postincrement instead, which is the ROM's own idiom and
 * one instruction shorter than its byte-counter version.
 *
 * A HAND REWRITE TO POINTERS WAS TRIED AND DROPPED: GCC strength-
 * reduced the two cursors straight back into one shared index at -Os,
 * and at -O2 it reached 1063 cycles either way. So the source stays as
 * it reads best and the flag does the work, which is the same answer
 * the palette clear's header reports for its own rewrites. */
/* NO ARGUMENTS, WHICH THE ROM HAS NONE OF EITHER. $26B10 reads nothing
 * off its frame: $26B10 loads $B00000 into A1 and $26B16 loads $1FBD0
 * into A0, both immediates, and the trip count is a byte compared
 * against $20. The context carried a base and those two addresses, so
 * dropping it leaves `void` in and out and rom3_26b10 a bare jmp -
 * 53 cycles of wrapper gone.
 *
 * IT ALSO FREES TWO CALLERS' FIELDS. sis_lvltable and sis_tablecopy
 * each embedded a `tail` sub-struct purely to hand it over, and
 * sis_lvltable's context was NON-CONST and in .bss partly because of
 * what it had to carry. Neither needs the member now.
 *
 * AND no-tree-loop-distribute-patterns IS NOT OPTIONAL HERE. The
 * moment both addresses became compile-time constants, GCC recognized
 * the loop as a block copy and emitted a call to `memcpy` - which the
 * ROM3 link has no libc to satisfy, so the image failed to link. It is
 * also the wrong instruction stream: $26B1E is `move.w (A0)+,(A1)+`
 * under a byte counter, which is what the word loop compiles to with
 * the pattern off. Taking the addresses as parameters had hidden this
 * because GCC could not prove the ranges did not overlap. */
SIS_PLACE(".text.setup")
__attribute__((optimize("O2", "no-tree-loop-distribute-patterns")))
void sis_tabtail(void)
{
    /* PINNED, because the constants let GCC merge the two cursors into
     * one with an indexed destination - `move.w %a0@,%a0@(0,%d0:l)` -
     * and that mode costs the body 27 cycles a call over the ROM's
     * `move.w (A0)+,(A1)+`. Two address registers is the ROM's own
     * shape and tile.c's painter pins the same way for the same
     * reason.
     *
     * BOTH PINS ARE NEEDED, measured: pinning only the destination
     * lets the allocator merge the cursors again and the body goes
     * straight back to 1625. With both, 1389. */
    SIS_REG(const uint8_t *, s, "a0") = SIS_AT(SIS_PALTAB_ADDR);
    SIS_REG(uint8_t *, d, "a1") = SIS_AT(SIS_PALETTE_ADDR);
    unsigned int i;

    for (i = 0; i < 32u; i++) {
        setup_put16(d, 0, setup_u16(s, 0));
        d += 2u;
        s += 2u;
    }
}

/* Level-table copy: $C3-word ascending copy from the level
 * slice through the pointer table, then the fixed table
 * tail. The slice doubles the unsigned word multiply,
 * matching the ROM's MULU plus ADD pair; the word counter
 * makes $C3 the exact trip total. Lands in .text.setup
 * with the other setup leaves. */
/* ONE ARGUMENT, WHICH IS THE ROM'S OWN, and it used to travel as a
 * context FIELD. $26B2C reads the level as a word off the frame and
 * both tables are instruction literals - `movea.l #0x1fc10,A0` at
 * $26B3A and `move.l #0x20534,D1` at $26B44 - so the only thing a
 * caller ever chose was the level. Threading it through `t->level` is
 * what kept this context non-const and in .bss while its siblings sat
 * in ROM.
 *
 * THE LEVEL NARROWS TO A WORD because $26B2C is `move.w (0xa,SP),D0w`
 * on a pushed long, and the stride is derived the ROM's way: an
 * unsigned word multiply by $C3 then a doubling, not a multiply by
 * $186. */
SIS_PLACE(".text.setup")
void sis_lvltable(int32_t level)
{
    uint32_t p = SIS_LVLTAB_ADDR;
    uint32_t s = SIS_LVLSLICE_ADDR +
                 (uint32_t)(uint16_t)(int16_t)level * 0xC3u * 2u;
    unsigned int i;

    for (i = 0; i < 0xC3u; i++) {
        /* The destination is whatever the table names, so it is
         * reached through SIS_AT per word rather than off a base. */
        uint32_t dst = setup_u32(SIS_AT(p), 0);

        setup_put16(SIS_AT(dst), 0, setup_u16(SIS_AT(s), 0));
        p += 4u;
        s += 2u;
    }
    sis_tabtail();
}

/* Fixed-table copy: $C0-word ascending copy from the
 * fixed base through the pointer table, then the fixed
 * table tail. The word counter makes $C0 the exact trip
 * total. Lands in .text.setup with the other setup
 * leaves. */
SIS_PLACE(".text.setup")
void sis_tablecopy(struct sis_tablecopy *t)
{
    uint8_t *mem = t->mem;
    uint32_t p = t->tab_addr;
    uint32_t s = t->base_addr;
    unsigned int i;

    for (i = 0; i < 0xC0u; i++) {
        setup_put16(mem, setup_u32(mem, p), setup_u16(mem, s));
        p += 4u;
        s += 2u;
    }
    sis_tabtail();
}

/* Record clearer: clear +0x18 over the 9 records, then
 * unqueue each record's entry. The BNE counter makes 9
 * the exact trip total. Lands in .text.setup with the
 * other setup leaves. */
SIS_PLACE(".text.setup")
/* `const`, AND THAT IS WHAT KILLED A memcpy. This routine never writes
 * through `t` - it reads two fields - but the parameter was mutable, so
 * dchain.c's one caller held a `const struct sis_...*` and could only
 * reach it by COPYING the sub-context to a local to drop the const.
 * That copy lowered to memcpy, which a freestanding link cannot
 * resolve; it survived only because --gc-sections drops this routine
 * while nothing reaches it. Found by tools/libcalls.py's object pass,
 * added the same day. */
void sis_recclr(const struct sis_recclr *t)
{
    uint8_t *mem = t->mem;
    uint32_t s = t->base_addr;
    unsigned int i;

    for (i = 0; i < 9u; i++) {
        int bank;
        int iden;

        mem[s + 0x18u] = 0;
        bank = (int)(int8_t)mem[s + 0x25u];
        iden = (int)(int8_t)mem[s + 0x19u];
        sis_unqueue(bank, iden);
        s += 0x28u;
    }
}

/* Pointer matcher: report whether a live drive record
 * holds the caller pointer. Lands in .text.setup with
 * the other setup leaves.
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN. $12DB0 takes the caller
 * record at (8,SP) behind one pushed D2 and that is the whole of its
 * frame; the table it walks is an INSTRUCTION LITERAL, `movea.l
 * #0x400a9c,A1` at $12DB6, which the map already names
 * SIS_CELLS_ADDR. The context carried all three - a base, the record
 * and the table - where the ROM is handed one, so the struct is gone
 * and rom3_12dae is a bare jump.
 *
 * THE TABLE GEOMETRY IS THE ROM'S TOO: 25 records of stride $56,
 * which $12DE4 counts with `cmpi.b #0x19,D1b` against a $56 added to
 * A1 each pass. The one caller left in src/ supplies nothing but the
 * record.
 *
 * BOTH SIDES ARE TYPED, and they are DIFFERENT kinds, which is the
 * whole of what this routine does. What it scans is the drive array -
 * SIS_DRIVE_COUNT and the $56 stride are that record's own sizeof, so
 * the geometry above is now asserted rather than restated. What it is
 * HANDED is a SPAWN LIST ENTRY, not a record at all: `rec` was a name
 * for the thing $12DFA walks, and the only field read is its `def`
 * pointer at +$2, the same one sis_transplant reaches through
 * SIS_SPAWN_AT(def) two routines down.
 *
 * SIX BYTES, NOT EIGHT, on this one list. sis_spawn_entry is declared
 * $8 because every other spawner's entries are, and $12DFA's carry no
 * attr - so only the first six bytes of what this points at exist.
 * Reading `def` stays inside them; reading `attr` would not, and
 * nothing here does. */
SIS_PLACE(".text.setup")
int32_t sis_ptrmatch(const struct sis_spawn_entry *e)
{
    uint32_t want = rd_be32(e->def);
    const struct sis_drive_rec *tab =
        (const struct sis_drive_rec *)SIS_AT(SIS_CELLS_ADDR);
    unsigned int i;

    for (i = 0; i < SIS_DRIVE_COUNT; i++) {
        const struct sis_drive_rec *s = tab + i;

        if (s->h.status == 1 &&
            (rd_be32(s->script_src) == want ||
             (want == 0 && s->flavor == 0x0Cu)))
            return 1;
    }
    return 0;
}

/* Transition planter: plant every unheld straddling
 * entry, then sweep the stale drive records. A missed
 * free scan ends planting early; the BNE counter makes
 * 25 the exact sweep trip total. Lands in .text.setup
 * with the other setup leaves. */
SIS_PLACE(".text.setup")
/* $12DFA's cells, named here rather than carried. The level word is
 * the map's, as all four sibling spawners read it; the three ROM
 * tables and the LFSR seed are the addresses rom3.c and board.c both
 * spelled. `mem` goes with the context - sis_freescan losing its own
 * is what made that possible, since this routine built one per
 * iteration of the walk. */
#define TRANS_LVLTAB 0x1DEC0u   /* $12E0E, the per-level spawn lists */
#define TRANS_SUBTAB 0x1DED8u   /* $12E5E, four sixteen-byte tables */
#define TRANS_PTAB 0x1F016u     /* $12D7C, the free scan's pointers */
#define TRANS_RAND 0x4003A6u    /* the LFSR seed, as $17346 has it */

void sis_transplant(int c1, int c2)
{
    uint16_t lvoff =
        (uint16_t)((unsigned int)at_u16(SIS_LEVEL_ADDR) * 4u);
    uint32_t e = at_u32(TRANS_LVLTAB + lvoff);
    int done = 0;
    uint32_t k;

    while ((int8_t)at_b(e) != -1 && !done) {
        int8_t b0 = (int8_t)at_b(e);
        int8_t b1 = (int8_t)at_b(e + 1u);

        if (sis_ptrmatch((const struct sis_spawn_entry *)SIS_AT(e)) == 0 &&
            (c2 == (int)b0 || c2 == (int)b1) &&
            (c1 < (int)b0 || (int)b1 < c1)) {
            /* SIX-BYTE ENTRIES, the only spawner's that are: two
             * span bytes and a pointer, with no attr. */
            uint32_t ptr = at_u32(e + SIS_SPAWN_AT(def));

            if (ptr == 0) {
                /* A NULL POINTER TAKES THE RANDOM ARM: the flip
                 * picks one of FOUR sixteen-byte sub-tables and the
                 * loop plants all four of its longs, so one entry
                 * arms four scripts at once. */
                uint16_t st = at_u16(TRANS_RAND);
                uint32_t sub =
                    TRANS_SUBTAB + (uint32_t)sis_rand(&st, 4u) * 16u;
                unsigned int j;

                at_put16(TRANS_RAND, st);
                for (j = 0; j < 4u; j++) {
                    int32_t rec = sis_freescan(TRANS_PTAB);

                    if (rec == -1) {
                        done = 1;
                        break;
                    }
                    at_put16(
                                (uint32_t)rec + SIS_DRIVE_AT(span_lo),
                                (uint16_t)(int16_t)b0);
                    at_put16(
                                (uint32_t)rec + SIS_DRIVE_AT(span_hi),
                                (uint16_t)(int16_t)b1);
                    sis_recctl((uint32_t)rec, 0,
                               at_u32(sub + (uint32_t)j * 4u));
                }
            } else {
                int32_t rec = sis_freescan(TRANS_PTAB);

                if (rec == -1) {
                    done = 1;
                } else {
                    at_put16(
                                (uint32_t)rec + SIS_DRIVE_AT(span_lo),
                                (uint16_t)(int16_t)b0);
                    at_put16(
                                (uint32_t)rec + SIS_DRIVE_AT(span_hi),
                                (uint16_t)(int16_t)b1);
                    sis_recctl((uint32_t)rec, 0, ptr);
                }
            }
        }
        e += 6u;
    }
    /* The sweep: sub-op 1 unplants what the marble has left. */
    for (k = 0; k < SIS_DRIVE_COUNT; k++) {
        uint32_t s = SIS_CELLS_ADDR + k * SIS_DRIVE_STRIDE;
        int lo = (int)(int16_t)at_u16(s + SIS_DRIVE_AT(span_lo));
        int hi = (int)(int16_t)at_u16(s + SIS_DRIVE_AT(span_hi));

        if (at_b(s + SIS_REC_AT(status)) == 1 &&
            ((c1 == lo && c2 < lo) || (c1 == hi && hi < c2)))
            sis_recctl(s, 1, 0);
    }
}

/* Space-scan terminator: byte counter against the signed
 * long limit, stopping at the first space, then NUL it
 * when it still fits. Lands in .text.setup with the other
 * setup leaves. */
/* TWO ARGUMENTS, WHICH ARE BOTH THE ROM'S OWN, and no third thing to
 * drop but the base. $28F2A and $28F2E read the string and the count
 * off the frame as longs and the routine has NO instruction literals
 * at all - nothing in it is a fact about the board - so the context
 * carried exactly one field that was ours. Reaching the string through
 * SIS_AT leaves rom3_28f28 a bare jump.
 *
 * THE COUNTER IS A BYTE COMPARED AS A SIGNED LONG, which is the one
 * thing worth keeping explicit: $28F3C through $28F42 sign-extend the
 * byte twice before `cmp.l`, so a count above $7F stops the walk by
 * going NEGATIVE rather than by running out. */
SIS_PLACE(".text.setup")
void sis_spcterm(uint32_t str, int32_t n)
{
    uint8_t *p = SIS_AT(str);
    int8_t c = 0;

    for (;;) {
        if (*p == 0x20u)
            break;
        if ((int32_t)c >= n)
            break;
        p++;
        c = (int8_t)(c + 1);
    }
    if ((int32_t)c < n && *p == 0x20u)
        *p = 0;
}

/* The shared body of $28F62 and $28FA0: the two differ only in
 * the blitter entry they finish on. This and the five entries
 * below land in .text.setup with the other setup leaves, since
 * chunk B is full: adding them to it overflows the $1FFFE
 * checksum fixup and fails the link. */
SIS_PLACE(".text.setup")
static void textblit(const struct sis_textblit *t, int16_t x,
                     int16_t y, int16_t attr, uint32_t entry)
{
    bios_desc(t->desc, (uint8_t)x, (uint8_t)y);
    bios_stage_blit(t->stage, entry, t->desc, (uint16_t)attr);
}

SIS_PLACE(".text.setup")
void sis_28f62(const struct sis_textblit *t, int16_t x,
               int16_t y, int16_t attr)
{
    textblit(t, x, y, attr, BIOS_BLIT_WORDS);
}

SIS_PLACE(".text.setup")
void sis_28fa0(const struct sis_textblit *t, int16_t x,
               int16_t y, int16_t attr)
{
    textblit(t, x, y, attr, BIOS_BLIT_GLYPH);
}

/* The shared body of $28E3C and $28EB2. */
SIS_PLACE(".text.setup")
static void textfield(const struct sis_textblit *t, int32_t value,
                      int16_t flags, int16_t x, int16_t y, int16_t width,
                      int16_t attr, uint32_t entry)
{
    /* $28E5E: the field is the descriptor's +2 string pointer.
     * The ROM reads that cell again for the terminate step, which
     * the formatter cannot have changed, so read it twice here
     * too rather than cache what the ROM does not. */
    bios_fmt_dec(at_u32(t->desc + 2u), value, (uint8_t)flags,
                 (uint8_t)width);

    /* $28E6E: a word compare, unlike the byte the formatter saw. */
    if (flags == 2)
        sis_spcterm(at_u32(t->desc + 2u), width);

    textblit(t, x, y, attr, entry);
}

SIS_PLACE(".text.setup")
void sis_28e3c(const struct sis_textblit *t, int32_t value,
               int16_t flags, int16_t x, int16_t y, int16_t width,
               int16_t attr)
{
    textfield(t, value, flags, x, y, width, attr, BIOS_BLIT_WORDS);
}

SIS_PLACE(".text.setup")
void sis_28eb2(const struct sis_textblit *t, int32_t value,
               int16_t flags, int16_t x, int16_t y, int16_t width,
               int16_t attr)
{
    textfield(t, value, flags, x, y, width, attr, BIOS_BLIT_GLYPH);
}

SIS_PLACE(".text.setup")
void sis_286b0(const struct sis_textblit *t, uint32_t srcptr,
               int16_t x, int16_t y, int16_t attr)
{
    uint32_t src = at_u32(srcptr);
    uint32_t dst = at_u32(t->desc + 2u);
    uint8_t c;

    /* $286CA: a MOVE.B/BNE pair, so the terminator is copied and
     * the loop ends on it. Nothing bounds the length. */
    do {
        c = at_b(src++);
        *SIS_AT(dst++) = c;
    } while (c != 0);

    bios_desc(t->desc, (uint8_t)x, (uint8_t)y);
    bios_stage_blit(t->stage, BIOS_BLIT_WORDS, t->desc, (uint16_t)attr);
}

SIS_PLACE(".text.setup")
void sis_286ee(const struct sis_slotword *t, uint32_t wordaddr,
               int8_t idx)
{
    int16_t v = (int16_t)at_u16(wordaddr);
    int16_t attr;
    int8_t x;

    /* $28704: a signed word compare, clamping only the top. */
    if (v > 99)
        v = 99;
    bios_fmt_dec(at_u32(t->desc + 2u), v, BIOS_FMT_ZEROS, 2);

    if (idx == 2)
        attr = 0x2C00;
    else if (idx == 3)
        attr = 0x3400;
    else
        attr = 0x2800;

    /* $2875E: the column is a signed byte out of the live ROM
     * table. The ROM sign-extends the index before the add, but
     * every caller passes 0 to 3, where that extension is the
     * identity, so the add stays unsigned here rather than
     * casting past the host build's sign-conversion check. A
     * negative index is out of domain on both sides. */
    x = (int8_t)at_b(t->xtab + (uint8_t)idx);
    bios_desc(t->desc, (uint8_t)x, (uint8_t)(idx == 3 ? 0 : 1));
    bios_stage_blit(t->stage, BIOS_BLIT_GLYPH, t->desc, (uint16_t)attr);
}

SIS_PLACE(".text.setup")
/* THE FORWARDING HANDLE IS GONE. Every access here was already
 * absolute through SIS_AT, and the parameter survived only for
 * sis_28e3c - which has lost its own now, along with the rest of the
 * text-blit family. The root was bios_desc and bios_fmt_dec: those two
 * were what the whole family threaded a base down to, and `mem[desc]`
 * with the NULL base a board passes is arithmetic on a null pointer. */
void sis_28624(struct bios_blit *stage)
{
    struct sis_textblit tb;
    uint32_t slot = SIS_SLOTS_ADDR;
    uint8_t b = 0;

    tb.desc = SIS_TEXTDESC_ADDR;
    tb.stage = stage;

    /* $28698: the condition is tested first, and it compares the
     * sign-extended counter byte against the count word. */
    while ((uint16_t)(int16_t)(int8_t)b != at_u16(SIS_NSLOTS_ADDR)) {
        /* $2863A: the request byte is sign-extended to a long
         * before the mask, so bit 7 reads as bits 7 and up. */
        uint32_t mask =
            (uint32_t)(int32_t)(int8_t)at_b(SIS_SCORE_REQUEST_ADDR);
        /* $28638: an ASL.L by a byte count is zero at 32 and up,
         * which cpuops.h spells so the loop pays no branch. */
        uint32_t bit = asl_l(1u, b);

        if ((bit & mask) != 0) {
            /* The ROM sign-extends the counter byte for this
             * index too. The loop's own compare keeps the count
             * inside -128..127, so the counter stays under 128
             * here and the extension is the identity. */
            int8_t x = (int8_t)at_b(SIS_SCOREX_ADDR + b);

            sis_28e3c(&tb, (int32_t)at_u32(slot + 0xBCu), 2, x, 2,
                      7, b == 0 ? 0x2000 : 0x2400);
        }
        /* $2868C: the slot advances whether or not the bit was
         * set. */
        slot += SIS_PLAYER_STRIDE;
        ++b;
    }

    /* $286A4: cleared as a byte. */
    *SIS_AT(SIS_SCORE_REQUEST_ADDR) = 0;
}

/* The six word offsets $283C2 blanks on every row: the first
 * three columns and the last three of a $2A wide screen. */
static const uint8_t PEN_BLANK[6] = { 0, 1, 2, 0x27, 0x28, 0x29 };

#define PEN_ROWS 0x1E
#define PEN_FILL 0x3400
#define PEN_ATTR 0x1C00
#define PEN_ONE 12
#define PEN_TWO 24

SIS_PLACE(".text.setup")
/* $283C2's four tables. The count is the map's slot count and the
 * rest are ROM tables at the addresses rom3.c spelled; the video
 * cells went into bios.h, which is what lets this take nothing at all
 * and rom3_283c2 be a bare jmp. */
#define PEN_COLS1 0x23C2Cu      /* $2841A, twelve entries */
#define PEN_COLS2 0x23CA4u      /* $28424, twenty-four */
#define PEN_ROWS_TAB 0x23C44u   /* $28404 */
#define PEN_VALS 0x23C74u       /* $2840A */

void sis_283c2(void)
{
    uint8_t row;
    uint8_t i;
    uint32_t cols;
    uint8_t n;

    /* $283C8: thirty rows, six words each, taken as raw word
     * offsets from the row's base rather than as columns. */
    for (row = 0; row != PEN_ROWS; ++row) {
        uint32_t at = bios_vaddr(0, (int8_t)row);
        size_t k;

        /* wr_w AND NOT A BYTE PAIR: the pair compiled to two byte
         * stores through (d8,An,Xn.L) twice over, ten instructions
         * a word and 180 words, which was the whole of this
         * routine's 2x against the ROM. wr_w has a native arm that
         * is one move.w, and the offsets here are always even -
         * bios_vaddr returns base + (...)*2 and the table offset
         * doubles - so SIS_EVEN is a free check on the host. */
        for (k = 0; k < sizeof PEN_BLANK; ++k)
            at_put16(at + (uint32_t)PEN_BLANK[k] * 2u, PEN_FILL);
    }

    /* $28412: a word compare picks the run and its column table.
     * The rows and values come from the same tables either way. */
    if (at_u16(SIS_NSLOTS_ADDR) == 1u) {
        cols = PEN_COLS1;
        n = PEN_ONE;
    } else {
        cols = PEN_COLS2;
        n = PEN_TWO;
    }

    for (i = 0; i != n; ++i) {
        uint32_t k = (uint32_t)i * 2u;

        bios_vpoke((int8_t)at_u16(cols + k),
                   (int8_t)at_u16(PEN_ROWS_TAB + k),
                   at_u16(PEN_VALS + k), PEN_ATTR);
    }
}

void sis_syncpos(uint8_t *slot)
{
    uint16_t tx;
    uint16_t ty;

    if (slot[0x36] != 0)
        return;
    tx = (uint16_t)((int32_t)setup_u32(slot, 0x0C) >> 19);
    ty = (uint16_t)((int32_t)setup_u32(slot, 0x10) >> 19);
    setup_put16(slot, 0x32, tx);
    setup_put16(slot, 0x34, ty);
    setup_put32(slot, 0x2A, setup_u32(slot, 0x14));
    slot[0x1D] = slot[0x1B];
}

/* -Os, AND -O2 WAS TRIED AND LOST on both axes: 3145 cycles against
 * 3079, with rom3.elf 210 bytes larger. The loop is already a tight
 * compare-and-branch over a 6-byte stride, so there is nothing for the
 * unroller to buy and it only lengthens the body. Measured at 0.69x
 * against the ROM's 4455 cycles - faster than Atari before any tuning,
 * because the ROM recomputes the shifted position pair nowhere but
 * pays for `movem.l d2-d6` on every call. */
void sis_nearest(struct sis_marble_rec *rec)
{
    uint32_t p = rd_be32(rec->def_base);
    int16_t x = (int16_t)((int32_t)rd_be32(rec->h.pos_x) >> 19);
    int16_t y = (int16_t)((int32_t)rd_be32(rec->h.pos_y) >> 19);
    uint16_t best = 0x400u;
    /* The ROM's D6 is UNINITIALISED on this path - see sis_nearest's
     * header for the 24-call measurement that says the window never
     * reaches it. */
    uint32_t at = 0;

    for (;;) {
        int16_t rx = (int16_t)(int8_t)at_b(p);
        int16_t ry = (int16_t)(int8_t)at_b(p + 1u);
        uint16_t d1;
        uint16_t d2;
        uint16_t d;

        if (rx == -1 || ry == -1)
            break;
        d1 = absdiff(x, rx);
        d2 = absdiff(y, ry);
        if ((uint16_t)(d2 * 0x10u) < (uint16_t)(d1 * 0x10u))
            d = (uint16_t)(d1 * 0x10u + (d2 & 0xFFFu) * 6u);
        else
            d = (uint16_t)(d2 * 0x10u + (d1 & 0xFFFu) * 6u);
        if (d < best) {
            best = d;
            at = p;
        }
        p += 6u;
    }
    wr_be32(rec->def_cur, at);
}

/* -Os, AND -O2 CHANGED NOTHING: 2857 cycles either way against the
 * ROM's 3797, which is 0.75x. Three statements leave the optimiser
 * nothing to do, and the cost is almost entirely sis_nearest's walk
 * over the def_base table - which has its own measurement saying -Os
 * wins there too. The attribute is left off rather than carried for a
 * tie. */
void sis_retarget(struct sis_marble_rec *rec)
{
    rec->h.mode = 0x23;
    sis_nearest(rec);
    wr_be32(rec->unk_68, 0x70000u);
}

void sis_chase(uint8_t *slot, int flag, const struct sis_mover *t)
{
    const uint8_t *mem = t->mem;
    int8_t c1 = (int8_t)slot[0x1A];
    uint32_t pu = t->wbase;
    uint32_t found = 0;
    uint8_t c = t->cslots;
    int i;

    for (i = 0; (uint16_t)i != t->nslots; i++) {
        if (mem[pu + 0x18] == 1 && slot[0x1B] == mem[pu + 0x1B] &&
            mem[pu + 0x36] != 2 &&
            (mem[pu + 0x1A] == 0 || mem[pu + 0x1A] == 1 || mem[pu + 0x1A] == 5)) {
            c = (uint8_t)(c - 1u);
            found = pu;
        }
        pu += 0xE2u;
    }
    if (c != t->nslots) {
        int32_t d2;
        int32_t d3;
        uint32_t u6;

        if (t->nslots == 2 && c == 0) {
            if (sis_paircmp(mem + t->wbase + 0xE2u, mem + t->wbase) == 0)
                found = t->wbase;
            else
                found = t->wbase + 0xE2u;
        }
        d2 = (int32_t)setup_u32(mem, found + 0x0Cu) - (int32_t)setup_u32(slot, 0x0C);
        if (d2 < 0)
            d2 = -d2;
        d3 = (int32_t)setup_u32(mem, found + 0x10u) - (int32_t)setup_u32(slot, 0x10);
        if (d3 < 0)
            d3 = -d3;
        u6 = (uint32_t)d3 >> 12;
        if ((uint16_t)u6 < (uint16_t)((uint32_t)d2 >> 12))
            u6 = (((uint32_t)d2 >> 12) & 0xFFFFu) + (uint32_t)(int16_t)((u6 & 0xFFFFu) >> 3) * 3u;
        else
            u6 = (u6 & 0xFFFFu) + (uint32_t)(int16_t)(((uint16_t)((uint32_t)d2 >> 12)) >> 3) * 3u;
        setup_put16(slot, 0x7A, (uint16_t)(int16_t)(int8_t)mem[found + 0x19]);
        if (u6 < 0x280u &&
            (setup_u16(slot, 0x6C) != 0 || slot[0x1B] == 7 || slot[0x1B] == 9) &&
            slot[0x36] == 0) {
            slot[0x1A] = 0x21;
            goto tail;
        }
        if (setup_u16(slot, 0x6C) != 0) {
            slot[0x1A] = 0x22;
            goto tail;
        }
    }
    if (slot[0x1A] != 0x23)
        slot[0x1A] = 0x20;
tail:
    if (c1 != (int8_t)slot[0x1A]) {
        if (c1 == 0x21)
            sis_retarget((struct sis_marble_rec *)slot);
        else
            flag = 1;
    }
    if (flag) {
        int16_t s5 = 0;

        if (slot[0x1A] == 0x21)
            s5 = 0xC0;
        else if (slot[0x1A] == 0x22)
            s5 = 0x80;
        else if (slot[0x1A] == 0x20 || slot[0x1A] == 0x23)
            s5 = 0x70;
        setup_put32(slot, 0x68, (uint32_t)s5 << 12);
    }
    /* Intentional: two unrelated actions share the flag, not
     * one duplicated condition (2al verdict). */
    // cppcheck-suppress duplicateCondition
    if (flag)
        sis_modeset((struct sis_marble_rec *)slot);
}

void sis_match(uint8_t *slot, const struct sis_mover *t)
{
    const uint8_t *mem = t->mem;
    uint32_t rec = setup_u32(slot, 0x6E);
    int u = 0;

    if ((int32_t)(int16_t)(int8_t)mem[rec] == ((int32_t)setup_u32(slot, 0x0C) >> 19) &&
        (int32_t)(int16_t)(int8_t)mem[rec + 1u] == ((int32_t)setup_u32(slot, 0x10) >> 19)) {
        if (slot[0x1A] == 0x23)
            slot[0x1A] = 0x20;
        u = 1;
    }
    if (slot[0x1A] == 0x23)
        sis_nearest((struct sis_marble_rec *)slot);
    else
        sis_chase(slot, u, t);
}

void sis_mover(uint8_t *slot, const struct sis_mover *t)
{
    const uint8_t *mem = t->mem;

    sis_match(slot, t);
    if (slot[0x36] == 0x02) {
        /* Faithful-dead: the ROM re-tests here (TST at $1841a,
         * skip-if-zero at $1841e, verified by disassembly),
         * so the port keeps the redundant check. */
        // cppcheck-suppress knownConditionTrueFalse
        if (slot[0x36] != 0) {
            int32_t v = (int32_t)setup_u32(slot, 0x08) - 0x6000;
            setup_put32(slot, 0x08, (uint32_t)v);
            if (v < -0x50000)
                setup_put32(slot, 0x08, (uint32_t)-0x50000);
        }
    } else {
        uint32_t rs = setup_u32(mem, t->eff6 + (uint32_t)(int16_t)setup_u16(slot, 0x7A) * 4u);
        int16_t cz = (int16_t)(int8_t)mem[rs + 0x1Au];
        int32_t i6;
        int32_t i8;
        uint16_t u3;
        uint16_t u4;
        int16_t s7;
        int16_t s10;
        int16_t s5;
        int32_t i2;
        int32_t i9;

        if (slot[0x1A] == 0x21 && mem[rs + 0x18] == 1 && slot[0x1B] == mem[rs + 0x1B] &&
            (cz == 0 || cz == 1 || cz == 5)) {
            i6 = (int32_t)setup_u32(mem, rs + 0x0Cu) - (int32_t)setup_u32(slot, 0x0C);
            i8 = (int32_t)setup_u32(mem, rs + 0x10u) - (int32_t)setup_u32(slot, 0x10u);
        } else {
            uint32_t rp = setup_u32(slot, 0x6E);

            i6 = ((int32_t)(int16_t)(int8_t)mem[rp] * 0x80000 - (int32_t)setup_u32(slot, 0x0C)) + 0x40000;
            i8 = ((int32_t)(int16_t)(int8_t)mem[rp + 1u] * 0x80000 - (int32_t)setup_u32(slot, 0x10)) + 0x40000;
        }
        u3 = (uint16_t)((i6 < 0 ? 0u - (uint32_t)i6 : (uint32_t)i6) >> 12);
        u4 = (uint16_t)((i8 < 0 ? 0u - (uint32_t)i8 : (uint32_t)i8) >> 12);
        if (u4 < u3)
            u3 = (uint16_t)(u3 + (uint16_t)((u4 >> 3) * 3u));
        else
            u3 = (uint16_t)(u4 + (uint16_t)((u3 >> 3) * 3u));
        if (u3 == 0) {
            s7 = 0;
            s10 = 0;
        } else {
            s7 = (int16_t)(i6 / (int32_t)u3);
            s10 = (int16_t)(i8 / (int32_t)u3);
        }
        if (u3 < 0x40)
            setup_put32(slot, 0x68, 0x10000u);
        s5 = (int16_t)(setup_u32(slot, 0x68) >> 8);
        i2 = (s5 * s7 >> 4) - (int32_t)setup_u32(slot, 0x00);
        i9 = (s5 * s10 >> 4) - (int32_t)setup_u32(slot, 0x04);
        i2 >>= 5;
        i9 >>= 5;
        if (slot[0x1A] == 0x24) {
            int16_t e = (int16_t)(0x1F - (int32_t)(int8_t)slot[0x56]);

            if (e < 0)
                e = 0;
            i2 = (int32_t)(int16_t)(i2 >> 13) * (int32_t)e * 8;
            i9 = (int32_t)(int16_t)(i9 >> 13) * (int32_t)e * 8;
        }
        setup_put32(slot, 0x00, (uint32_t)((int32_t)setup_u32(slot, 0x00) + i2));
        setup_put32(slot, 0x04, (uint32_t)((int32_t)setup_u32(slot, 0x04) + i9));
    }
    sis_dampen((struct sis_rec_head *)slot);
}

int sis_paircmp(const uint8_t *a, const uint8_t *b)
{
    int16_t ax = (int16_t)((int32_t)setup_u32(a, 0x0C) >> 19);
    int16_t ay = (int16_t)((int32_t)setup_u32(a, 0x10) >> 19);
    int16_t bx = (int16_t)((int32_t)setup_u32(b, 0x0C) >> 19);
    int16_t by = (int16_t)((int32_t)setup_u32(b, 0x10) >> 19);
    int out = 0;

    if (a[0x18] == 1 && b[0x18] == 1) {
        if (b[0x1B] == a[0x1B]) {
            if ((int16_t)(bx + by) < (int16_t)(ax + ay))
                out = 1;
        } else if ((int8_t)b[0x1B] < (int8_t)a[0x1B]) {
            out = 1;
        }
    }
    return out;
}

/* NO `mem`, for the reason sis_28c38's header records: a threaded
 * base costs a pushed long on every shim call and an indexed access on
 * every read, for a value that is always null on the board. The ROM
 * has $40039C as an instruction literal. SIS_AT gives the bare address
 * under __m68k__ and sis_host_image on a host, so any host block or
 * oracle run reaching this has to bind its own image first. */
/* `delta` BEFORE `flag`, so the first two arguments are the ROM's
 * two. $28608 takes (slot, delta) and nothing else; the flag cell is
 * context we carry and it has to come last, or a row watching this
 * symbol reads the flag where the ROM put the delta. That is exactly
 * what blinded $28608's row the moment $261BC was substituted and its
 * own call site stopped executing - the same ABI trap sis_1c61e has
 * and sis_table_lookup does not. */
void sis_accum(struct sis_player_rec *slot, int32_t delta, uint32_t flag)
{
    uint8_t *f = SIS_AT(flag);
    /* ONLY BITS 0 TO 7 CAN REACH THE CELL, and saying so outright is
     * the point. $28616 shifts a long by the index mod 64 and then ORs
     * the LOW BYTE, so an index of 8 or more contributes nothing at
     * all: confirmed on the board, where +$19 of 8, 10 and 63 each
     * leave $40039C untouched.
     *
     * Written as a shift-then-truncate this compiled to `bset %d0,%a1@`
     * on the m68k, and a bset to MEMORY takes its bit number modulo 8 -
     * so an index of 10 set bit 2 where the ROM sets nothing. The host
     * build, running the C rather than that instruction, agreed with
     * the ROM, which is why the oracle never saw it and the game, whose
     * index is 0, never provoked it. */
    unsigned int idx = slot->h.index & 0x3Fu;

    wr_be32(slot->score, rd_be32(slot->score) + (uint32_t)delta);
    if (idx < 8u)
        *f = (uint8_t)(*f | (unsigned int)(1u << idx));
}

/* NO `mem`: `slot` is already a pointer the caller walks, so the base
 * was only ever carrying the curve table. That reads through SIS_AT
 * now, and $261D4 names it with an ADDRESS rather than a pointer cell
 * - checked, because two ports got that wrong today.
 *
 * `primary` STAYS A PARAMETER and the shim derives it. $261D4 tests
 * the slot pointer against $400018 and $4000FA, the two player bases,
 * which a port taking a bare pointer cannot do without knowing them;
 * the caller does. rom3_261bc makes exactly that comparison. */
/* 1.21x against the ROM, from 1.50x, and the 342 cycles came off by
 * USING THE INSTRUCTIONS THE ROM USES. Written in plain 32-bit C this
 * compiled to __udivsi3 and __mulsi3 - a software divide and a
 * software multiply - where the 68010 has divu.w and muls.w. Both are
 * narrower than the C operator, which is why GCC would not emit them
 * and why src/cpuops.h has to say so explicitly. 1029 cycles to 833.
 *
 * -O2 WAS MEASURED AND REJECTED TWICE, which is the point of saying
 * so: 1.60x on the old shape and 1.26x on this one, against 1.21x
 * without it. The second measurement was worth taking - the body
 * changed from two libcalls to four instructions, and a flag's
 * verdict on the old shape says nothing about the new one. The
 * pattern across four routines is that -O2 earns its place on a LOOP
 * ($18FD0, $1A9CC, the painter) and loses on straight-line
 * arithmetic, where it spends more on entry than it saves. */
void sis_rescale(struct sis_rec_head *slot, uint32_t eef8,
                 int primary, uint32_t thresh, uint32_t flag)
{
    uint32_t v0 = rd_be32(slot->vel_x);
    uint32_t v1 = rd_be32(slot->vel_y);
    uint32_t u2 = (int32_t)v0 < 0 ? -v0 : v0;
    uint32_t u3 = (int32_t)v1 < 0 ? -v1 : v1;

    if (u3 < u2)
        u2 = u2 + ((u3 >> 3) & 0xFFFFu) * 3u;
    else
        u2 = u3 + ((u2 >> 3) & 0xFFFFu) * 3u;
    if (primary) {
        /* THE PLAYER VIEW IS WHAT `primary` PROVES. score_acc and score
         * live at +$C4 and +$BC, past the marble record's +$7C end, so
         * only a player base has them - and `primary` IS the identity
         * test against the two player bases, which is why the cast is
         * sound exactly here and nowhere else in this routine. Every
         * marble caller passes 0 and never enters this arm; the note
         * above sis_dampen records how that was confirmed. */
        struct sis_player_rec *p = (struct sis_player_rec *)slot;
        uint16_t k = (uint16_t)((u2 >> 15) & 0xFu);
        int16_t cur = (int16_t)rd_be16(p->score_acc);
        int16_t t0 = (int16_t)at_u16(eef8 + (uint32_t)k * 2u);
        int16_t t1 = (int16_t)at_u16(eef8 + (uint32_t)k * 2u + 2u);
        int16_t fr = (int16_t)((u2 >> 12) & 7u);

        /* A WORD DIFFERENCE, as $261F8 has it: the ROM subtracts the
         * two table entries and keeps a word before multiplying, so a
         * pair straddling the 16-bit wrap gives a wrapped delta. Done
         * in 32 bits this was both a different answer on that pair
         * and a __mulsi3 call, because GCC cannot prove a 32-bit
         * difference of two words fits back in one. */
        int16_t d = (int16_t)(t1 - t0);

        cur = (int16_t)((((int32_t)t0 + (muls_w(d, fr) >> 3)) >> 9) + cur);
        wr_be16(p->score_acc, (uint16_t)cur);
        if (cur > 0xA0) {
            wr_be16(p->score_acc, (uint16_t)(cur - 0xA0));
            sis_accum(p, 10, flag);
        }
    }
    if (thresh < u2) {
        /* THE DIVIDE IS THE COST. $26294 is one `divu.w`; written as
         * a C `/` it became __udivsi3, because the instruction
         * overflows above a word of quotient and the types cannot
         * rule that out. src/cpuops.h carries both arms. */
        int16_t s = (int16_t)divu_w(thresh << 6, (uint16_t)(u2 >> 8));
        int16_t h0 = (int16_t)(rd_be32(slot->vel_x) >> 8);
        int16_t h1 = (int16_t)(rd_be32(slot->vel_y) >> 8);

        wr_be32(slot->vel_x, (uint32_t)(muls_w(h0, s) >> 6));
        wr_be32(slot->vel_y, (uint32_t)(muls_w(h1, s) >> 6));
    }
}

/* $26196's base went with sis_rescale's: this only ever passed it
 * through, and the curve is reached absolutely now.
 *
 * THE OTHER THREE ARGUMENTS WENT TOO, and that is what makes rom3_26196
 * a single `jmp`. The shim pushed the curve and the request cell as
 * constants and DERIVED `primary` from the slot - two cmpi/seq/neg
 * pairs with a register saved around them - for a measured 207 cycles
 * of wrapper on a routine the ROM runs in 815.
 *
 * THE NOTE ABOVE sis_rescale ARGUED AGAINST MOVING THE TEST IN HERE, on
 * the grounds that a port taking a bare pointer cannot compare it
 * against $400018 and $4000FA. SIS_AT is the answer it did not have:
 * on a board the macro is a cast and this compiles to the ROM's own
 * cmpi.l against each base, while on a host it is the image pointer,
 * which is the same comparison in the same terms. It does mean
 * sis_host_image must be bound before any call reaches here, where
 * before only the `primary` arm needed it.
 *
 * EVERY CALLER AGREED ALREADY, which is what made this safe rather than
 * merely possible. board_rsp.c passed `.primary = 0` for the marble
 * mover with the note that marble slots never equal a player base - so
 * the test computes 0 for exactly the slots it walks - and the host
 * fixtures pass 0 for the same reason. Nothing passed 1 anywhere.
 * `eef8` and `flag` are read ONLY inside sis_rescale's primary arm, so
 * no fixture that passes 0 ever dereferenced either, which is why
 * fixing them to map cells restages nothing.
 *
 * THE SUBSTITUTION HOLDS BOTH HALVES HERE, which is the reverse of
 * $177F8 and $1C014, where the live window could not see the narrowing
 * or the level word. Inverting the identity test fails check-sub, and
 * so does moving the curve two bytes - so the real game DOES reach
 * this with a player slot and the primary arm does run. The host
 * fixtures hold neither: `make check` passes with the curve wrong,
 * because every one of them walks marble slots at primary 0.
 *
 * AND THE BODY RATIO BECAME HONEST BY MOVING IT. The derivation used
 * to be counted in the shim's wrapper while Atari's $26196 does it
 * inside the routine, so the old split read 788 cycles of body at
 * 0.97x against a ROM that was doing more work. Both sides include it
 * now: 823 at 1.01x. The total still fell, 995 to 835. */
void sis_dampen(struct sis_rec_head *slot)
{
    int primary = slot == (struct sis_rec_head *)SIS_AT(SIS_SLOTS_ADDR) ||
                  slot == (struct sis_rec_head *)SIS_AT(SIS_SLOTS_ADDR +
                                                        0xE2u);
    uint32_t thresh = slot->mode == 0 ? 0x40000u : 0x50000u;

    sis_rescale(slot, SIS_RESCALE_CURVE_ADDR, primary, thresh,
                SIS_SCORE_REQUEST_ADDR);
}

/* ONE ARGUMENT, THE SLOT, and neither of the other two was ever the
 * ROM's. $15C4A takes the slot at (0x20,SP) behind a seven-register
 * movem and reads every other address out of the machine: the target
 * table is an INSTRUCTION LITERAL at $15C56, `movea.l #0x1eff6,A0`,
 * and the base was the zero one. Both come through SIS_AT here, which
 * is what leaves rom3_15c46 a bare jump.
 *
 * THE TABLE INDEX IS SIGNED AND SCALES BY FOUR: $15C4E reads the word
 * at +$7A, $15C52 sign-extends it and $15C54 shifts left two, so a
 * negative +$7A reads BELOW $1EFF6. The wrap is the 68000's own, which
 * is why the address is computed in uint32_t rather than as a pointer
 * the host would run off the front of.
 *
 * THE SELECTOR AND THE BASE ARE READ ONCE, where $15C80 and $15C96
 * re-read +$6E and +$72 on each of the four passes. Nothing in the
 * loop writes the slot, so the reads are invariant and hoisting them
 * is not a behavior difference; it is also not measurable here,
 * because this routine can have no cycle row - see rom3.c. */
int sis_waypick(const struct sis_marble_rec *slot)
{
    uint32_t base = rd_be32(slot->def_base);
    const uint8_t *sel = SIS_AT(rd_be32(slot->def_cur) + 2u);
    const uint8_t *tab = SIS_AT(SIS_EXTAB_T1_ADDR +
                                (uint32_t)(int16_t)rd_be16(slot->ext_idx) * 4u);
    const uint8_t *e = SIS_AT(setup_u32(tab, 0));
    int16_t x = (int16_t)((int32_t)setup_u32(e, 0x0Cu) >> 19);
    int16_t y = (int16_t)((int32_t)setup_u32(e, 0x10u) >> 19);
    uint16_t best = 0x800u;
    int pick = 0;
    int s;

    for (s = 0; s < 4; s++) {
        const uint8_t *r =
            SIS_AT(base + (uint32_t)(uint16_t)(int16_t)(int8_t)sel[s] * 6u);
        uint16_t d = octdist(absdiff(x, (int16_t)(int8_t)r[0]),
                             absdiff(y, (int16_t)(int8_t)r[1]));

        if (d < best) {
            best = d;
            pick = s;
        }
    }
    return pick;
}

void sis_waynear(uint8_t *slot, const uint8_t *mem, uint32_t none)
{
    int16_t x = (int16_t)((int32_t)setup_u32(slot, 0x0Cu) >> 19);
    int16_t y = (int16_t)((int32_t)setup_u32(slot, 0x10u) >> 19);
    uint32_t wp = setup_u32(slot, 0x4Eu);
    uint16_t best = 0x400u;
    uint32_t pick = none;

    /* Either byte ending the list is the ROM's test, not both:
     * the loop top branches to the exit twice. */
    while (mem[wp] != 0xFFu && mem[wp + 1u] != 0xFFu) {
        uint16_t d = octdist(absdiff(x, (int16_t)(int8_t)mem[wp]),
                             absdiff(y, (int16_t)(int8_t)mem[wp + 1u]));

        if (d < best) {
            best = d;
            pick = wp;
        }
        wp += 4u;
    }
    setup_put32(slot, 0x4Au, pick);
}

/* NO `mem`, AND THE INDEX IS A LONG. The ROM passes two stack
 * arguments and no base: $160AE takes the slot at 4(SP) and reads the
 * index at $160B2 as `move.w (0xa,SP),D0w`, which is the LOW WORD of a
 * pushed long - $16086 pushes it with `clr.l -(SP)` and $1609E pushes
 * $15C46's answer whole. So the parameter is int32_t and narrows here,
 * which is what leaves rom3_160ae a bare jump, and the record is
 * reached through SIS_AT rather than through a base the shim would
 * have to fill with null.
 *
 * THE NARROWED INDEX IS SIGNED, because `move.b (0,A1,D0w*1)` at
 * $160BE sign-extends the word. It was `uint16_t` while the base was a
 * parameter, which differs from the ROM above $7FFF. No caller can
 * reach that - $1605C passes 0, or a pick of 0 to 3 - and no host
 * vector may stage it either, because a negative index reads behind
 * the staged record and ASan is right to stop it. The instruction is
 * the authority for this one, not a vector. */
void sis_recadv(struct sis_marble_rec *slot, int32_t idx)
{
    const uint8_t *sel = SIS_AT(rd_be32(slot->def_cur) + 2u);
    uint16_t step = (uint16_t)(int16_t)(int8_t)sel[(int16_t)idx];
    uint32_t base = rd_be32(slot->def_base);

    wr_be32(slot->def_cur, base + (uint32_t)step * 6u);
}

void sis_modeset(struct sis_marble_rec *slot)
{
    /* THE SLOT IS ALL THE ROM PASSES, at (8,SP) behind one pushed
     * A2. It holds no address of its own: `mem` was the zero base,
     * which SIS_AT(0) is, and `eff6` is a literal in the routine
     * this one CALLS - `movea.l #0x1eff6,A0` at $15C56 inside
     * $15C46 - which reads it there itself now. Both callees are
     * substituted and reach memory through SIS_AT, so this frame no
     * longer carries a base at all: nothing is handed the null that
     * `mem` used to be, which is the state AGENTS asks for and the
     * reason all three of these shims are single jumps. */
    int8_t mode = (int8_t)slot->h.mode;

    if (0x1F < mode) {
        if (mode < 0x21) {
            sis_recadv(slot, 0);
        } else if (mode == 0x22) {
            sis_recadv(slot, sis_waypick(slot));
        }
    }
}

void sis_stamp_slots(const struct sis_slot_bank *banks, size_t n)
{
    for (; n != 0; --n, ++banks) {
        uint8_t *p = banks->base;
        unsigned int i;

        for (i = 0; i < banks->count; ++i) {
            p[0x18] = 0;
            if (banks->marble) {
                for (unsigned int k = 0; k < 4; ++k) {
                    p[0x0C + k] = 0;
                    p[0x10 + k] = 0;
                }
                p[0x1F] = 0;
            }
            p[0x19] = (uint8_t)i;
            p += banks->stride;
        }
    }
}

int sis_sound(uint32_t dis, uint32_t latch, uint8_t id)
{
    const uint8_t *d = SIS_AT(dis);

    /* $158B0 is "tst.w", not "tst.b". The byte test this used to do
     * agreed with the ROM only while the high byte was non-zero: on
     * the board the cell is $4003B8, which $100E0 arms at 300 and
     * something counts down, so every value from 255 to 1 suppressed
     * on the board and played here. Confirmed on the board by
     * breaking at the $23C call with the cell set to 1.
     *
     * $23C is a BIOS jump table slot and jumps to $4C6E, which hands
     * the id to the 6502 sound board. Verified by disassembling the
     * slot in the booted TTL Rev 2 BIOS.
     *
     * THIS ROUTINE PERFORMS THE DELIVERY NOW, AND THAT IS A BUG FIX.
     * It used to stage the id and stop, leaving the call to src/rom3.c's
     * shim - and that only works for a sound raised by ATARI's code,
     * which arrives at the patched $158AC entry and runs the shim. A
     * sound raised by OUR OWN C never goes near it: there are 126 such
     * call sites, every one of them a plain `sis_sound(...)` statement
     * that staged a byte nobody read. Nine of the thirty-four ROM
     * routines that raise sound are substituted, so deaths, bounces and
     * collisions went silent while the menu and score sounds kept
     * playing. biosabi.h wrote the warning for this exact shape: a
     * staged blit that nobody performs draws nothing.
     *
     * THROUGH bios_perform, NOT A FUNCTION POINTER. The shim called the
     * trampoline directly, which was defensible while it was a leaf -
     * but this routine is called from inside $29CCE and $160F6, which
     * hold plenty of state in d2-d7 and a2-a5, and biosabi.S saves
     * exactly that set around the JSR. Same trampoline, same single
     * long, same D0 answer; the register save is new and is why the
     * move is safe rather than merely equivalent.
     *
     * THE ANSWER IS D0 ON THE BOARD AND 1 ON A HOST, matching what the
     * shim returned before: the ROM's enabled path answers whatever the
     * BIOS left in D0 and its suppressed path answers 0, which $158B8's
     * moveq sets. Host vectors read the latch, not this. */
    if (d[0] != 0 || d[1] != 0)
        return 0;
    *SIS_AT(latch) = id;
#ifdef __m68k__
    {
        /* Sign-extended as the ROM does it, through ext.w and ext.l,
         * so an id above $7F reaches the BIOS negative. */
        const uint32_t args[1] = { (uint32_t)(int32_t)(int8_t)id };

        return (int)bios_perform(BIOS_SLOT_23C_ADDR, 1u, args);
    }
#else
    return 1;
#endif
}

/* `mem` is const: the writes went through sis_sound, which reaches the
 * latch itself now. */
void sis_diesound(void)
{
    /* $15884 compares the $400394 word, not its high byte. */
    sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x3A);
    if (at_u16(SIS_LEVEL_ADDR) != 2u)
        sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x3B);
}

/* THIS ROUTINE IS WHY THE BUILD CARRIES -fno-tree-loop-distribute-
 * patterns. At -O2 the loop-distribution pass recognised the queue
 * shift at the bottom as a move and emitted a call to memmove, which a
 * freestanding link has no libc to resolve - see the Makefile note.
 * The fix is the flag, not a worse spelling of the loop.
 *
 * MEASURED BY cycles_planted ONLY: attract never enters this routine,
 * so ab_cycles cannot pair two builds on it. */
__attribute__((optimize("O2")))
int sis_unqueue(int bank, int iden)
{
    /* BOTH ADDRESSES ARE IMMEDIATES, so `mem`, `q` and `t1` are gone:
     * $18F52 is `movea.l #$004003BC,a2` and $18F70 is `movea.l
     * #$0001F0E2,a0`, and the two stack arguments at $13(A7) and
     * $17(A7) are the only things the caller supplies. Both cells were
     * already in the map - sis_dlist and sis_idmap - so unlike
     * sis_award's tables this needed no new names. */
    uint32_t e = SIS_DLIST_ADDR;
    uint32_t entry;
    uint32_t p1;
    uint32_t p2;
    uint32_t p3;

    for (;;) {
        int qb = (int)(int8_t)at_b(e);

        /* $18F60's `lea $1F(a2),a0`: the scan stops one byte short of
         * the queue's end, so the bound is that literal. */
        if (qb == -1 || e >= SIS_DLIST_ADDR + 0x1Fu)
            return 0;
        entry = at_u32(SIS_IDMAP_ADDR + (uint32_t)((int32_t)qb * 4));
        if (bank == (int)(int8_t)at_b(entry) &&
            iden == (int)(int8_t)at_b(entry + 1))
            break;
        e++;
    }
    *SIS_AT(entry) = 0;
    p3 = e;
    for (;;) {
        p1 = p3;
        p3 = p1 + 1;
        if ((int8_t)at_b(p3) == -1)
            break;
        if (!(p3 < SIS_DLIST_ADDR + 0x1Fu))
            break;
    }
    for (p2 = e; p2 < p1; p2++)
        *SIS_AT(p2) = at_b(p2 + 1);
    *SIS_AT(p2) = 0xFF;
    return 1;
}

/* -O2, AND THIS IS THE ONE WHERE IT MATTERED. At -Os the port is
 * SLOWER than Atari - 465 cycles against 419, 1.10x - and -O2 takes it
 * to 307, 0.73x, for FOUR bytes of rom3.elf (38002 against 37998). The
 * standing rule to try -O2 after measuring earned its keep here: three
 * routines in a row before this one gained nothing from it, and this
 * one would have shipped as a regression without it.
 *
 * Where it goes is the sis_accum call: -Os leaves it a real call with
 * the delta widened and pushed, and -O2 is free to keep the index in a
 * register across both table reads. */
__attribute__((optimize("O2")))
void sis_award(struct sis_player_rec *slot, unsigned int idx)
{
    /* BOTH TABLES ARE IMMEDIATES IN THE ROM, not context, which is what
     * the call sites settle: $15C1A pushes `pea $0003` and the slot and
     * nothing else, so $285B0 takes TWO arguments. $285C2 and $285DE
     * then load $23CD4 and $23CF6 with `movea.l #imm`. They rode as
     * `t2` and `t3` through four wiring contexts that had no business
     * carrying them. `accflag` went the same way and was never even
     * this routine's - $285D2 pushes only the delta and the slot, so
     * the flag belongs to sis_accum, which names it itself. */
    int16_t delta =
        (int16_t)at_u16(SIS_AWARDDELTA_ADDR + (uint32_t)idx * 2u);

    sis_accum(slot, (int32_t)delta, SIS_SCORE_REQUEST_ADDR);
    wr_be32(slot->award, at_u32(SIS_AWARDLONG_ADDR + (uint32_t)idx * 4u));
    /* +$70 IS THE THIRD BYTE OF def_cur, AND THAT IS NOT A SLIP. $285EC
     * writes `move.b d0,$70(a2)` with D0 zero, and def_cur spans +$6E
     * through +$71, so the ROM is clearing one byte inside the
     * navigation cursor rather than a field of its own. A player's
     * def_cur bytes are already known to be touched individually -
     * $181D0 writes $FF over the FIRST one to terminate a chase in
     * place - so this is consistent with that, not against it. Spelled
     * as the index it is, because inventing a `flag70` beside def_cur
     * would hide an overlap that the next reader needs to see. */
    slot->def_cur[2] = 0;
    slot->flag68 = 0;
    slot->flag69 = 0xFF;
    slot->flag_d8 = 1;
}

void sis_killslot(struct sis_rec_head *rec, int clear, int grant)
{
    if (clear) {
        rec->status = 0;
        sis_unqueue(2, (int)(int8_t)rec->index);
    }
    if (grant) {
        /* THE SWEPT ARRAY IS THE PLAYER SLOTS AND NOT A CONTEXT
         * FIELD. $15BD0 holds both ends as instruction literals -
         * `&DAT_00400018` for the base and `_DAT_00400396` for the
         * count - which are SIS_SLOTS_ADDR and SIS_NSLOTS_ADDR. The
         * `cnt` and `base` fields that carried them were the last two
         * struct sis_kill ever had a reader for.
         *
         * $15BD0 exits when its wrapping byte counter hits the count
         * word, so every reachable word value is just a trip count. */
        struct sis_player_rec *s =
            (struct sis_player_rec *)SIS_AT(SIS_SLOTS_ADDR);
        int n = (int)(int16_t)at_u16(SIS_NSLOTS_ADDR);
        int i;

        /* $15C2A is `addi.l #0xe2,D3`, and $E2 is sizeof *s - records.h
         * asserts it - so this is the array it always was. */
        for (i = 0; i < n; i++, s++) {
            if (s->h.status != 2 && s->h.status != 0)
                sis_award(s, 3);
        }
    }
}

static int support_marble_class(int c)
{
    return c == 0 || c == 0x12 || c == 0x20 || c == 0x10 ||
           c == 0x17 || c == 0x18 || c == 0x3B || c == 0x32 ||
           c == 0x33 || c == 0x34 || c == 0x35 || c == 0x36 ||
           c == 0x37 || c == 0x2D || c == 0x2E || c == 0x38 ||
           c == 0x39 || c == 0x3A || c == 0x2F || c == 0x30 ||
           c == 0x31;
}

/* -O2 HERE, as sis_supflags below and four others already do.
 * 1.36x to 1.26x, 1069 cycles to 989, for 708 bytes of ROM3 - it
 * has 34K of its 128K. game.elf will not link at this size, which
 * is project-sisyphus-d5wu and not this function's problem. */
__attribute__((optimize("O2")))
/* THE SUPPORT-RANK TABLE IS IN ROM, AND THIS NAMED THE WRONG THING.
 * $165C6 and $165D6 each load it as an immediate - `movea.l #0x2398c,A0`
 * followed by `move.b (0,A0,D0w)` - so the byte the loop ranks a
 * direction by comes from $2398C in the cartridge, indexed by the
 * sub-tile 0 to 7.
 *
 * IT USED TO READ `SIS_CELLS_ADDR + $118C`, which is $401C28: RAM, and
 * specifically the $1CABA height block. The note here claimed that was
 * "the extent table $16112 loads into A1", but A1 in this routine holds
 * `best` - `movea.w D7w,A1` at $16484 - and never a table. So the rank
 * lookup indexed scratch memory whose contents depend on how deep the
 * stack happened to be.
 *
 * WHAT IT COST: at frame 2155 of the tube recording the garbage byte
 * read -120 where the ROM's table gives a value that loses the compare,
 * so `besth - best` came out +120 instead of <= 0 and the marble's
 * ground at +$14 jumped $3F88 -> $4000 - up, by the height of the tube
 * it should have gone down. The ROM leaves the cell alone on that call.
 * Every host vector passed because they stage this table themselves. */
#define SUPPORT_T0 SIS_SUPPORT_RANK_ADDR

void sis_support(struct sis_player_rec *slot, int32_t ground)
{
    /* const: the only write through it went to the sound latch, which
       sis_sound reaches itself now. */
    /* NO `mem` AND GROUND IS AN ARGUMENT. $160FE takes the slot at
     * $8(A6) and $16102 takes GROUND at $C(A6) - two arguments, and
     * the port carried the second in the context where w121b8.c had
     * to refill it per call. Every cell it reads is absolute, so the
     * at_ family reaches them. The locals are named for their
     * fields now rather than for the low digits of their addresses;
     * memmap.py called out this very routine for naming them h74 to
     * h82 after the cells they land on.
     *
     * NO CONTEXT EITHER, so rom3_160f6 is one jmp. The remaining four
     * cells were all facts about the board: the display block, the
     * $158AC sound pair, and the extent table at $401C28 that $16112
     * loads into A1 - the same table sis_supflags reads, which is why
     * both spell it SIS_CELLS_ADDR + $118C. */
    uint32_t disp = SIS_DISPBLOCK_ADDR;
    int16_t disp_1a = (int16_t)at_u16(disp + SIS_DISP_AT(pub.disp_1A));
    int16_t disp_1c = (int16_t)at_u16(disp + SIS_DISP_AT(pub.disp_1C));
    int16_t tile_x = (int16_t)at_u16(disp + SIS_DISP_AT(pub.tile_x));
    int16_t tile_y = (int16_t)at_u16(disp + SIS_DISP_AT(pub.tile_y));
    int16_t sub_x = (int16_t)at_u16(disp + SIS_DISP_AT(pub.sub_x));
    int16_t sub_y = (int16_t)at_u16(disp + SIS_DISP_AT(pub.sub_y));
    int16_t height0 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(0));
    int16_t height1 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(1));
    int16_t height2 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(2));
    int16_t height3 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(3));
    int16_t height4 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(4));
    int16_t height5 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(5));
    int16_t height6 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(6));
    int16_t height7 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(7));
    int support = (int)at_b(disp);
    int c = (int)(int8_t)slot->cls;
    int16_t s2 = (int16_t)(disp_1a - tile_x);
    int16_t s3 = (int16_t)(disp_1c - tile_y);
    int u5 = 0;

    if (at_b(disp + SIS_DISP_AT(dir0)) != 0 && at_b(disp + SIS_DISP_AT(dir0)) < 3 &&
        sub_x < 4 && s2 != 1 && height0 < 4 && -1 < height0)
        u5 |= 1;
    if (at_b(disp + SIS_DISP_AT(dir1)) != 0 && at_b(disp + SIS_DISP_AT(dir1)) < 3 &&
        4 < sub_y && s3 != -1 && height1 < 4 && -1 < height1)
        u5 |= 2;
    if (at_b(disp + SIS_DISP_AT(dir2)) != 0 && at_b(disp + SIS_DISP_AT(dir2)) < 3 &&
        4 < sub_x && s2 != -1 && height2 < 4 && -1 < height2)
        u5 |= 4;
    if (at_b(disp + SIS_DISP_AT(dir3)) != 0 && at_b(disp + SIS_DISP_AT(dir3)) < 3 &&
        sub_y < 4 && s3 != 1 && height3 < 4 && -1 < height3)
        u5 |= 8;
    if ((support & 1) != 0 && sub_x < 4 && 4 < sub_y && s2 == -1 &&
        s3 == 1 && height4 < 4)
        u5 |= 0x10;
    if ((support & 2) != 0 && 4 < sub_x && 4 < sub_y && s2 == 1 &&
        s3 == 1 && height5 < 4)
        u5 |= 0x20;
    if ((support & 4) != 0 && 4 < sub_x && sub_y < 4 && s2 == 1 &&
        s3 == -1 && height6 < 4)
        u5 |= 0x40;
    if ((support & 8) != 0 && sub_x < 4 && sub_y < 4 && s2 == -1 &&
        s3 == -1 && height7 < 4)
        u5 |= 0x80;
    if (u5 == 0 || !support_marble_class(c)) {
        if (u5 == 0 && (int)(int8_t)slot->support_state != 2) {
            slot->support_state = 0;
            wr_be32(slot->h.unk_08, 0);
            if (0x60000 < (int32_t)rd_be32(slot->h.ground) - ground) {
                slot->support_state = 2;
                wr_be16(slot->anchor_x, (uint16_t)tile_x);
                wr_be16(slot->anchor_y, (uint16_t)tile_y);
                wr_be32(slot->h.unk_08, 0xFFFFA000u);
                if (c != 0x12 && c != 0x20)
                    sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x45);
            }
        }
    } else {
        if ((int)(int8_t)slot->support_state == 0)
            slot->support_mask = 0;
        if ((int)(int8_t)slot->support_mask != u5 &&
            (int)(int8_t)slot->support_state != 2) {
            slot->support_state = 1;
            wr_be16(slot->anchor_x, (uint16_t)tile_x);
            wr_be16(slot->anchor_y, (uint16_t)tile_y);
            slot->support_mask = (uint8_t)u5;
            wr_be32(slot->h.unk_08, 0xFFFFA000u);
        }
    }
    if ((int)(int8_t)slot->support_state == 1) {
        int16_t d2 = (int16_t)(tile_x - (int16_t)rd_be16(slot->anchor_x));
        int16_t d3 = (int16_t)(tile_y - (int16_t)rd_be16(slot->anchor_y));
        int16_t best = -1;
        int16_t besth = 0;

        if (d2 < 0)
            d2 = (int16_t)(-(int32_t)d2);
        if (d3 < 0)
            d3 = (int16_t)(-(int32_t)d3);
        if (d2 < 2 && d3 < 2) {
            for (int b = 0; b != 8; b++) {
                int u = (1 << b) & (int)(int8_t)slot->support_mask;
                int16_t h = 0;
                int s4 = 5;
                int s6 = 5;

                if (u == 1) {
                    h = height0;
                    if (d2 == 0)
                        s4 = (int)sub_x;
                } else if (u == 2) {
                    h = height1;
                    if (d3 == 0)
                        s4 = 7 - (int)sub_y;
                } else if (u == 4) {
                    h = height2;
                    if (d2 == 0)
                        s4 = 7 - (int)sub_x;
                } else if (u == 8) {
                    h = height3;
                    if (d3 == 0)
                        s4 = (int)sub_y;
                } else if (u == 0x10) {
                    h = height4;
                    if (d2 != -1 && d3 != 1) {
                        s4 = (int)sub_x;
                        s6 = 7 - (int)sub_y;
                    }
                } else if (u == 0x20) {
                    h = height5;
                    if (d2 != 1 && d3 != 1) {
                        s4 = 7 - (int)sub_x;
                        s6 = 7 - (int)sub_y;
                    }
                } else if (u == 0x40) {
                    h = height6;
                    if (d2 != 1 && d3 != -1) {
                        s4 = 7 - (int)sub_x;
                        s6 = (int)sub_y;
                    }
                } else if (u == 0x80) {
                    h = height7;
                    if (d2 != -1 && d3 != -1) {
                        s4 = (int)sub_x;
                        s6 = (int)sub_y;
                    }
                }
                if (s4 < 5 || s6 < 5) {
                    int cv;

                    if ((s6 < s4 && s4 < 5) || 4 < s6)
                        cv = (int)(int8_t)at_b(SUPPORT_T0 + (uint32_t)s4);
                    else
                        cv = (int)(int8_t)at_b(SUPPORT_T0 + (uint32_t)s6);
                    if (best == -1 || cv < best) {
                        besth = h;
                        best = (int16_t)cv;
                    }
                }
            }
        }
        if (best == -1) {
            slot->support_state = 2;
            wr_be32(slot->h.unk_08, 0xFFFFA000u);
            if (c != 0x12 && c != 0x20)
                sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x45);
        } else if (0 < (int)besth - (int)best) {
            wr_be32(slot->h.ground,
                    (uint32_t)((int32_t)(besth - best) * 0x10000 +
                               (int32_t)rd_be32(slot->h.ground)));
        }
    }
}

static int16_t sup_interp(int16_t dx, int16_t sub)
{
    return (int16_t)(((int32_t)dx * (int32_t)sub + 4) >> 3);
}

/* NO `mem`, and TWO POINTERS rather than two offsets. Every one of
 * this routine's 35 accesses is to one of two fixed blocks, and the
 * ROM reaches all of them absolutely; with a base parameter each was a
 * base plus an offset, which is 35 adds the ROM does not do. `e` is
 * the sixteen extent words, `d` the display block.
 *
 * The locals are named for the ADDRESSES they land on with the real
 * arguments - e28 is $401C28, sub9e is $40069E - which is how
 * sis_support beside it spells the same block, and how this port was
 * checked against the ROM in the first place.
 *
 * -O2 FOR THIS ONE FUNCTION, the fifth to earn it: 1.40x against the
 * ROM at -Os and 1.28x here, 1449 cycles to 1327. Sixteen extent words
 * are live at once across the whole body, which is more than the
 * 68010 has registers for, and -Os will not spend what it takes to
 * schedule them. 944 bytes, against 7,266 for the whole ROM3 image in
 * a 64K window, so the size this costs is not a constraint. The tree
 * stays -Os; see sis_1a9cc for why the flag is spent per routine.
 *
 * THE RATIO IS FOR THE DORMANT PATH. Every measured call has a uniform
 * extent table, so none of the eight branches fires - the same reason
 * routines.rhai gives for what its row does not prove. A call that
 * takes four branches and lights mask bits has not been measured. */
__attribute__((optimize("O2")))
void sis_supflags(void)
{
    /* NO ARGUMENTS, so rom3_1c676 is one jmp. Both cells are facts
     * about the board rather than anything a caller chooses: $1C67C
     * loads the display block absolutely and $1C682 the extents at
     * $401C28, which is SIS_CELLS_ADDR + $118C and the same table
     * sis_support reaches as its `t0`. The wrapper was 73 cycles of
     * pushing two constants a callee already knew. */
    const uint8_t *e = SIS_AT(SIS_CELLS_ADDR + 0x118Cu);
    uint8_t *d = SIS_AT(SIS_DISPBLOCK_ADDR);
    int16_t e28 = (int16_t)rd_be16(e);
    int16_t e2a = (int16_t)rd_be16(e + 0x02);
    int16_t e2c = (int16_t)rd_be16(e + 0x04);
    int16_t e2e = (int16_t)rd_be16(e + 0x06);
    int16_t e30 = (int16_t)rd_be16(e + 0x08);
    int16_t e32 = (int16_t)rd_be16(e + 0x0A);
    int16_t e34 = (int16_t)rd_be16(e + 0x0C);
    int16_t e36 = (int16_t)rd_be16(e + 0x0E);
    int16_t e38 = (int16_t)rd_be16(e + 0x10);
    int16_t e3a = (int16_t)rd_be16(e + 0x12);
    int16_t e3c = (int16_t)rd_be16(e + 0x14);
    int16_t e3e = (int16_t)rd_be16(e + 0x16);
    int16_t e40 = (int16_t)rd_be16(e + 0x18);
    int16_t e42 = (int16_t)rd_be16(e + 0x1A);
    int16_t e44 = (int16_t)rd_be16(e + 0x1C);
    int16_t e46 = (int16_t)rd_be16(e + 0x1E);
    int16_t sub9e = (int16_t)rd_be16(d + 0x34);
    int16_t suba0 = (int16_t)rd_be16(d + 0x36);
    int16_t p94 = (int16_t)rd_be16(d + 0x2A);
    uint32_t o;
    int b = 0;

    d[0] = 0;
    d[0x02] = 0;
    d[0x04] = 0;
    d[0x06] = 0;
    d[0x08] = 0;
    if (e2c != e2e || e42 != e40) {
        int f;
        int16_t h;

        if (e2c < e2e || e42 < e40) {
            f = 1;
            h = e40;
        } else {
            f = 3;
            h = e42;
        }
        if (e40 == e2e)
            f++;
        if (f == 1)
            h = (int16_t)(h + sup_interp((int16_t)(e2e - e40), suba0));
        else if (f == 3)
            h = (int16_t)(h + sup_interp((int16_t)(e2c - e42), suba0));
        d[0x02] = (uint8_t)f;
        wr_be16(d + 0x0A, (uint16_t)h);
    }
    if (e2c != e2a || e36 != e30) {
        int f;
        int16_t h;

        if (e2c < e2a || e36 < e30) {
            f = 1;
            h = e2a;
        } else {
            f = 3;
            h = e2c;
        }
        if (e30 == e2a)
            f++;
        if (f == 1)
            h = (int16_t)(h + sup_interp((int16_t)(e30 - e2a), sub9e));
        else if (f == 3)
            h = (int16_t)(h + sup_interp((int16_t)(e36 - e2c), sub9e));
        d[0x04] = (uint8_t)f;
        wr_be16(d + 0x0C, (uint16_t)h);
    }
    if (e38 != e3a || e36 != e34) {
        int f;
        int16_t h;

        if (e38 < e3a || e36 < e34) {
            f = 1;
            h = e34;
        } else {
            f = 3;
            h = e36;
        }
        if (e34 == e3a)
            f++;
        if (f == 1)
            h = (int16_t)(h + sup_interp((int16_t)(e34 - e3a), suba0));
        else if (f == 3)
            h = (int16_t)(h + sup_interp((int16_t)(e36 - e38), suba0));
        d[0x06] = (uint8_t)f;
        wr_be16(d + 0x0E, (uint16_t)h);
    }
    if (e38 != e3e || e42 != e44) {
        int f;
        int16_t h;

        if (e38 < e3e || e42 < e44) {
            f = 1;
            h = e3e;
        } else {
            f = 3;
            h = e38;
        }
        if (e44 == e3e)
            f++;
        if (f == 1)
            h = (int16_t)(h + sup_interp((int16_t)(e3e - e44), sub9e));
        else if (f == 3)
            h = (int16_t)(h + sup_interp((int16_t)(e38 - e42), sub9e));
        d[0x08] = (uint8_t)f;
        wr_be16(d + 0x10, (uint16_t)h);
    }
    if (e2c < e28 && e2e < e28 && e2a < e28) {
        b |= 1;
        wr_be16(d + 0x12, (uint16_t)e28);
    }
    if (e36 < e32 && e30 < e32 && e34 < e32) {
        b |= 2;
        wr_be16(d + 0x14, (uint16_t)e32);
    }
    if (e38 < e3c && e3a < e3c && e3e < e3c) {
        b |= 4;
        wr_be16(d + 0x16, (uint16_t)e3c);
    }
    if (e42 < e46 && e44 < e46 && e40 < e46) {
        b |= 8;
        wr_be16(d + 0x18, (uint16_t)e46);
    }
    if (e28 < e2c && e2e < e2c && e2a < e2c) {
        b |= 0x10;
        wr_be16(d + 0x12, (uint16_t)e2c);
    }
    if (e30 < e36 && e32 < e36 && e34 < e36) {
        b |= 0x20;
        wr_be16(d + 0x14, (uint16_t)e36);
    }
    if (e3c < e38 && e3a < e38 && e3e < e38) {
        b |= 0x40;
        wr_be16(d + 0x16, (uint16_t)e38);
    }
    if (e44 < e42 && e46 < e42 && e40 < e42) {
        b |= 0x80;
        wr_be16(d + 0x18, (uint16_t)e42);
    }
    d[0] = (uint8_t)b;
    for (o = 0x0Au; o <= 0x18u; o += 2u)
        wr_be16(d + o, (uint16_t)(int16_t)((int16_t)rd_be16(d + o) - p94));
}

void sis_swapvel(struct sis_rec_head *slot)
{
    uint32_t v0 = rd_be32(slot->vel_x);
    uint32_t v1 = rd_be32(slot->vel_y);

    wr_be32(slot->vel_x, v1);
    wr_be32(slot->vel_y, v0);
}

void sis_turnvel(uint8_t *slot)
{
    uint32_t v0 = setup_u32(slot, 0);
    uint32_t v1 = setup_u32(slot, 4);

    /* Unsigned negation, so $80000000 comes back as itself the
     * way NEG.L leaves it rather than overflowing. */
    setup_put32(slot, 0, (uint32_t)(0u - v1));
    setup_put32(slot, 4, (uint32_t)(0u - v0));
}

int32_t sis_abs32(int32_t v)
{
    if (v < 0)
        return (int32_t)(0u - (uint32_t)v);
    return v;
}

int32_t sis_negabs32(int32_t v)
{
    if (v > 0)
        return -v;
    return v;
}

/* THE VELOCITY-CHANGED FLAGS, and they have no map name because they
 * are two bare bytes below the display block. $1B8CE writes them and
 * $1B8E2/$1B8EC test them before the $158AC request. NOT $40069E and
 * $4006A0, which are the fold's comparison inputs, read with CMP.W at
 * $1B708 and written as WORDS by $1BB5A/$1BB6A - wiring those here was
 * wrong once and the A/B row could not catch it, because the publish
 * never fired at the warmup the row used. */
#define BOUNCE_F66 0x400666u
#define BOUNCE_F68 0x400668u

void sis_bounce(struct sis_rec_head *slot)
{
    /* THE LOCALS ARE NAMED FOR THEIR FIELDS NOW, not their addresses.
     * They were g9a, g96, g9e, h74 and so on - a letter plus the low
     * two hex digits of the cell each one loads, which says where the
     * value came from and nothing about what it is. memmap.py records
     * the same habit in sis_support, "names its locals h74 to h82 for
     * the addresses they land on". With struct sis_dispblock in place
     * the names can say which field instead, and `sub_x`/`sub_y` in
     * particular stop reading as anonymous globals: they are the
     * interpolation scales $1BB50 writes and $1C676 reads.
     *
     * d_x AND d_y ARE DELTAS, disp_1a less tile_x and disp_1c less
     * tile_y, and the folds below test them against 1, -1 and 0. */
    /* NO CONTEXT AT ALL, so rom3_1b5c2 is one jmp. Every cell this
     * touches is a fact about the board rather than a caller's choice:
     * the display block at $40066A, which $1B5CA loads into A3 and
     * keeps there, and the two velocity-changed flags at $400666 and
     * $400668. The host fixture used to relocate the block to $100 and
     * that was the only reason `disp` stayed a field; it stages the
     * real addresses now, the way every other absolute-reading block
     * in the suite does. */
    uint32_t disp = SIS_DISPBLOCK_ADDR;
    int16_t disp_1a = (int16_t)at_u16(disp + SIS_DISP_AT(pub.disp_1A));
    int16_t disp_1c = (int16_t)at_u16(disp + SIS_DISP_AT(pub.disp_1C));
    int16_t tile_x = (int16_t)at_u16(disp + SIS_DISP_AT(pub.tile_x));
    int16_t tile_y = (int16_t)at_u16(disp + SIS_DISP_AT(pub.tile_y));
    int16_t sub_x = (int16_t)at_u16(disp + SIS_DISP_AT(pub.sub_x));
    int16_t sub_y = (int16_t)at_u16(disp + SIS_DISP_AT(pub.sub_y));
    int16_t height0 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(0));
    int16_t height1 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(1));
    int16_t height2 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(2));
    int16_t height3 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(3));
    int16_t height4 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(4));
    int16_t height5 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(5));
    int16_t height6 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(6));
    int16_t height7 = (int16_t)at_u16(disp + SIS_DISP_HEIGHT(7));
    int support = (int)at_b(disp);
    int16_t d_x = (int16_t)(disp_1a - tile_x);
    int16_t d_y = (int16_t)(disp_1c - tile_y);
    int32_t vx = (int32_t)rd_be32(slot->vel_x);
    int32_t vy = (int32_t)rd_be32(slot->vel_y);

    if ((at_b(disp + SIS_DISP_AT(dir0)) != 0 && at_b(disp + SIS_DISP_AT(dir0)) < 3 &&
         sub_x < 4 && 3 < height0) ||
        (2 < (int)at_b(disp + SIS_DISP_AT(dir2)) && d_x == 1 && 3 < height2))
        vx = sis_abs32(vx);
    if ((at_b(disp + SIS_DISP_AT(dir1)) != 0 && at_b(disp + SIS_DISP_AT(dir1)) < 3 &&
         4 < sub_y && 3 < height1) ||
        (2 < (int)at_b(disp + SIS_DISP_AT(dir3)) && d_y == -1 && 3 < height3))
        vy = sis_negabs32(vy);
    if ((at_b(disp + SIS_DISP_AT(dir2)) != 0 && at_b(disp + SIS_DISP_AT(dir2)) < 3 &&
         4 < sub_x && 3 < height2) ||
        (2 < (int)at_b(disp + SIS_DISP_AT(dir0)) && d_x == -1 && 3 < height0))
        vx = sis_negabs32(vx);
    if ((at_b(disp + SIS_DISP_AT(dir3)) != 0 && at_b(disp + SIS_DISP_AT(dir3)) < 3 &&
         sub_y < 4 && 3 < height3) ||
        (2 < (int)at_b(disp + SIS_DISP_AT(dir1)) && d_y == 1 && 3 < height1))
        vy = sis_abs32(vy);
    if (((support & 1) != 0 && d_x != -1 && d_y != 1 && sub_x < 4 &&
         4 < sub_y && 3 < height4) ||
        (((support & 0x40) != 0 && d_x != 0 && d_y != 0) && 3 < height6)) {
        vy = sis_negabs32(vy);
        vx = sis_abs32(vx);
    }
    if (((support & 2) != 0 && d_x != 1 && d_y != 1 && 4 < sub_x &&
         4 < sub_y && 3 < height5) ||
        (((support & 0x80) != 0 && d_x != 0 && d_y != 0) && 3 < height7)) {
        vy = sis_negabs32(vy);
        vx = sis_negabs32(vx);
    }
    if (((support & 4) != 0 && d_x != 1 && d_y != -1 && 4 < sub_x &&
         sub_y < 4 && 3 < height6) ||
        (((support & 0x10) != 0 && d_x != 0 && d_y != 0) && 3 < height4)) {
        vy = sis_abs32(vy);
        vx = sis_negabs32(vx);
    }
    if (((support & 8) != 0 && d_x != -1 && d_y != -1 && sub_x < 4 &&
         sub_y < 4 && 3 < height7) ||
        (((support & 0x20) != 0 && d_x != 0 && d_y != 0) && 3 < height5)) {
        vy = sis_abs32(vy);
        vx = sis_abs32(vx);
    }
    if (vx != (int32_t)rd_be32(slot->vel_x)) {
        *SIS_AT(BOUNCE_F66) = 1;
        wr_be32(slot->pos_x, at_u32(disp + SIS_DISP_AT(pub.save_x)));
        wr_be32(slot->vel_x, (uint32_t)vx);
    }
    if (vy != (int32_t)rd_be32(slot->vel_y)) {
        *SIS_AT(BOUNCE_F68) = 1;
        wr_be32(slot->pos_y, at_u32(disp + SIS_DISP_AT(pub.save_y)));
        wr_be32(slot->vel_y, (uint32_t)vy);
    }
    if (at_b(BOUNCE_F66) != 0 || at_b(BOUNCE_F68) != 0)
        sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x34);
}

/* Enemy movement implementation. The pattern below is probe,
 * restore, and remember: a step function moves the slot, the
 * collision test inspects that stepped position, and a retry loop
 * restores the stored position before trying another facing. */
/* -Os, AND -O2 MADE NO DIFFERENCE AT ALL: the same 105 cycles, for 28
 * more bytes of rom3.elf - 38036 against 38008. The
 * body is a decision tree over three scalars with one store per leaf,
 * so there is no loop to unroll and nothing to hoist. 0.82x against the
 * ROM's 127, measured by check-cycles-planted rather than ab_cycles -
 * attract never enters this routine, so there is no pair of builds to
 * run side by side. */
void sis_seqpick(struct sis_t789_rec *rec)
{
    /* THE HIGH WORDS OF THE TWO VELOCITIES, which is what picks the
     * facing: $19546 reads a word at the record base and $1954C a word
     * at +$4, and rec_head puts vel_x at +$0 and vel_y at +$4. Only the
     * sign is consulted, three ways each - negative, zero, positive. */
    int16_t s1 = (int16_t)rd_be16(rec->h.vel_x);
    int16_t s2 = (int16_t)rd_be16(rec->h.vel_y);
    int c = (int)(int8_t)rec->kind;

    if (c > 6) {
        if (c < 8)
            wr_be32(rec->seq_cur, 0x00021F72u);
        else if (c == 8) {
            if (s2 < 1) {
                if (s2 < 0)
                    wr_be32(rec->seq_cur, 0x00021A32u);
                else if (s1 < 1) {
                    if (s1 < 0)
                        wr_be32(rec->seq_cur, 0x000219EAu);
                    else
                        wr_be32(rec->seq_cur, 0x0002194Eu);
                } else {
                    wr_be32(rec->seq_cur, 0x0002197Au);
                }
            } else {
                wr_be32(rec->seq_cur, 0x000219B2u);
            }
        } else if (c == 9) {
            if (s2 < 1) {
                if (s2 < 0)
                    wr_be32(rec->seq_cur, 0x00021EB6u);
                else if (s1 < 1) {
                    if (s1 < 0)
                        wr_be32(rec->seq_cur, 0x00021DC6u);
                    else
                        wr_be32(rec->seq_cur, 0x00021F06u);
                } else {
                    wr_be32(rec->seq_cur, 0x00021D4Eu);
                }
            } else {
                wr_be32(rec->seq_cur, 0x00021E3Eu);
            }
        }
    }
}

/* THREE ARGUMENTS AND A TYPED RECORD. $193DC reads the record pointer,
 * $193E0 and $193E4 the two coordinates, and $193E8 loads the array as
 * `movea.l #$00401890,a1` - so `mem` and `rec` were ours. The array is
 * the nine t789 records, which is why the walk is a struct pointer and
 * the $28 stride comes from sizeof rather than a literal: sis_facing
 * reaches this through sis_collide with a record of that array, the
 * same one sis_seqpick takes.
 *
 * $401890 IS NOT ITS OWN MAP CELL, and the overlap check is what said
 * so: it falls inside sis_cells, $400A9C + $11AC, so the base is spelled
 * cells-relative the way sis_support's extent table is. SIS_T789_BASE
 * stood here saying exactly that and duplicating dchain.c's
 * SIS_T789_ADDR; records.h carries the one spelling now. */

/* -O2: 1.03x to 0.90x, 845 cycles to 741 against the ROM's 817. The
 * nine-record walk is where it goes - -O2 keeps the record address in a
 * register across the two absdiff compares. */
__attribute__((optimize("O2")))
int sis_foe_overlap(const struct sis_t789_rec *slot, int16_t x, int16_t y)
{
    uint8_t i;

    for (i = 0; i < 9; i++) {
        uint32_t r = SIS_T789_ADDR + (uint32_t)i * SIS_T789_STRIDE;

        if (slot == (const struct sis_t789_rec *)SIS_AT(r) ||
            at_b(r + SIS_REC_AT(status)) == 0 ||
            at_b(r + SIS_REC_AT(mode)) == 2)
            continue;
        /* UNSIGNED AT THE COMPARE, which is what the ROM does and
         * what this spelled out wrongly. It took the difference into
         * an int16_t, negated it, and compared SIGNED against $C, so
         * a difference of -$8000 - the one value negation cannot
         * flip - read as less than $C and reported a hit. The ROM
         * negates in a word and compares that word to $C unsigned,
         * where $8000 is the larger and the record misses. absdiff
         * is that, and the second port of this routine had it right
         * while this one did not. */
        if (absdiff((int16_t)at_u16(r + SIS_REC_AT(pos_x)), x) < 0x0Cu &&
            absdiff((int16_t)at_u16(r + SIS_REC_AT(pos_y)), y) < 0x0Cu)
            return 1;
    }
    return 0;
}

/* TWO ARGUMENTS, WHICH IS WHAT THE ROM TAKES: $19462 and $19466 read
 * the two coordinates and $1949C loads the map as `movea.l
 * #$00024496,a0`. `mem` and `t0` were ours; sis_solidmap names it. */
/* -O2: 1.12x to 0.97x, 157 cycles to 135 against the ROM's 139. At -Os
 * the port was slower than Atari, the same way sis_award was. */
__attribute__((optimize("O2")))
int sis_bitmap(int16_t x, int16_t y)
{
    int8_t bx = (int8_t)((int8_t)(x >> 3) + 0xA7);
    int8_t by = (int8_t)((int8_t)(y >> 3) - 0x5A);

    if (bx < 0 || bx > 0x0F || by < 0 || by > 0x0F)
        return 1;
    if ((uint16_t)(1u << (unsigned int)bx) &
        at_u16(SIS_SOLIDMAP_ADDR + (uint32_t)(uint16_t)by * 2u))
        return 1;
    return 0;
}

/* ONE ARGUMENT. $19380 reads the record from $10(A7) and nothing else
 * comes off the stack; `mem`, `rec` and `t0` were the two callees'
 * tables threaded through this one, and both callees load them as
 * immediates themselves. So dropping them here was forced by dropping
 * theirs, which is the whole shape of this change. */
int sis_collide(const struct sis_t789_rec *rec)
{
    int16_t s1 = (int16_t)rd_be16(rec->h.pos_x);
    int16_t s2 = (int16_t)rd_be16(rec->h.pos_y);

    if (sis_foe_overlap(rec, s1, s2) != 0)
        return 1;
    if (sis_bitmap(s1, s2) != 0)
        return 1;
    return 0;
}

void sis_stepvel(struct sis_t789_rec *rec)
{
    /* ONE ARGUMENT AND A TYPED RECORD. $19978 reads the record from
     * $8(A7) and that is the whole stack; $19984 and $1999C load the
     * two tables as `movea.l #$000244B6,a1` and `#$000244D6,a1`, which
     * sis_stepx and sis_stepy name. `facing` indexes BOTH, which is
     * what says the byte is a direction - and `kind` below is the same
     * +$25 type number sis_seqpick switches on, so the record is a
     * t789 one on both counts. */
    int16_t idx = (int16_t)(int8_t)rec->facing;
    int32_t i2 =
        (int32_t)(int16_t)at_u16(SIS_STEPX_ADDR + (uint32_t)idx * 2u) * 0x100;
    int32_t i1 =
        (int32_t)(int16_t)at_u16(SIS_STEPY_ADDR + (uint32_t)idx * 2u) * 0x100;

    wr_be32(rec->h.pos_x, (uint32_t)((int32_t)rd_be32(rec->h.pos_x) + i2));
    wr_be32(rec->h.pos_y, (uint32_t)((int32_t)rd_be32(rec->h.pos_y) + i1));
    /* Type 7 moves at a quarter of the table's step; $199B8 is the
     * `cmpi.b #$07,$25(a0)` that says so. */
    if ((int8_t)rec->kind == 7) {
        i2 >>= 2;
        i1 >>= 2;
    }
    wr_be32(rec->h.vel_x, (uint32_t)i2);
    wr_be32(rec->h.vel_y, (uint32_t)i1);
}

/* THE SEED IS THE RAND ROUTINE'S OWN. $13AA2 is `move.w
 * $004003A6.L,d0` and the store comes back to the same absolute, so
 * every context that carried an `rng` address was carrying a cell the
 * callee already owns. sis_rng names it. */
static uint16_t foe_rand(uint16_t n)
{
    uint16_t seed = at_u16(SIS_RNG_ADDR);
    uint16_t r = sis_rand(&seed, n);

    at_put16(SIS_RNG_ADDR, seed);
    return r;
}

/* NO CONTEXT AT ALL NOW, and the compiler is what proved it: once
 * sis_stepvel and sis_collide stopped taking tables, `t->mem` went
 * unread and then `t` itself went unused. $19696 agrees - it reads the
 * record from $18(A7) and that is the whole stack.
 *
 * The body keeps a byte cursor, the way sis_158f6 does, so the API is
 * typed without rewriting every offset in one go. */
void sis_retry12(struct sis_t789_rec *rec)
{
    uint8_t *slot = (uint8_t *)rec;
    uint32_t u1 = setup_u32(slot, 0x0C);
    uint32_t u2 = setup_u32(slot, 0x10);
    int c;
    unsigned int b;

    if (slot[0x26] == 0x10)
        return;
    c = slot[0x25] == 7 ? 1 : 4;
    sis_stepvel((struct sis_t789_rec *)slot);
    if (sis_collide((const struct sis_t789_rec *)slot) == 0) {
        setup_put32(slot, 0x0C, u1);
        setup_put32(slot, 0x10, u2);
        return;
    }
    b = 0;
    for (;;) {
        if (slot[0x25] == 7 || (b & 3u) == 0) {
            setup_put32(slot, 0x0C, u1);
            setup_put32(slot, 0x10, u2);
            slot[0x26] = (uint8_t)((c + slot[0x26]) & 0xF);
            sis_stepvel((struct sis_t789_rec *)slot);
            if (sis_collide((const struct sis_t789_rec *)slot) == 0)
                break;
        }
        b++;
        if (b == 12) {
            slot[0x26] = 0x10;
            setup_put32(slot, 4, 0);
            setup_put32(slot, 0, 0);
            break;
        }
    }
    setup_put32(slot, 0x0C, u1);
    setup_put32(slot, 0x10, u2);
}

/* Same as sis_retry12: the context emptied out and $198BC takes one
 * argument. */
void sis_retry9(struct sis_t789_rec *rec)
{
    uint8_t *slot = (uint8_t *)rec;
    uint32_t u1 = setup_u32(slot, 0x0C);
    uint32_t u2 = setup_u32(slot, 0x10);
    int c6;

    if (slot[0x26] == 0x10)
        return;
    c6 = slot[0x25] == 7 ? 1 : 4;
    sis_stepvel((struct sis_t789_rec *)slot);
    if (sis_collide((const struct sis_t789_rec *)slot) != 0) {
        int8_t c3 = (int8_t)slot[0x26];
        unsigned int b = 0;
        slot[0x26] = (uint8_t)((int8_t)slot[0x26] - 4);
        for (;;) {
            if (slot[0x25] == 7 || (b & 3u) == 0) {
                setup_put32(slot, 0x0C, u1);
                setup_put32(slot, 0x10, u2);
                slot[0x26] = (uint8_t)((c6 + slot[0x26]) & 0xF);
                if ((int8_t)slot[0x26] != c3) {
                    sis_stepvel((struct sis_t789_rec *)slot);
                    if (sis_collide((const struct sis_t789_rec *)slot) == 0)
                        break;
                }
            }
            b++;
            if (b == 9) {
                slot[0x26] = 0x10;
                setup_put32(slot, 4, 0);
                setup_put32(slot, 0, 0);
                break;
            }
        }
    }
    setup_put32(slot, 0x0C, u1);
    setup_put32(slot, 0x10, u2);
}

/* NO CONTEXT. $19612 reads one record off the stack and $19616 loads
 * the rand routine as an immediate, whose seed is its own - so the
 * `mem` and `rng` this took were both ours. */
void sis_jitter(struct sis_t789_rec *rec)
{
    uint8_t *slot = (uint8_t *)rec;
    uint16_t r;

    /* No mode test: $1961C goes straight to the subtype compare
     * and nothing in $1960E's body reads +0x1A. The mode gate is
     * real but it lives in the caller, $194BA, which only routes
     * mode 0 here. */
    if (slot[0x25] == 7) {
        r = foe_rand(5);
        slot[0x26] = (uint8_t)((slot[0x26] + r - 2) & 0xF);
    } else {
        if ((int32_t)setup_u32(slot, 0) == 0) {
            r = foe_rand(2);
            slot[0x26] = (uint8_t)((r << 3) & 0xFF);
        } else {
            r = foe_rand(2);
            slot[0x26] = (uint8_t)(r * 8u + 4u);
        }
        r = foe_rand(4);
        if (r == 0 && slot[0x25] == 9) {
            slot[0x26] = 0x10;
            setup_put32(slot, 4, 0);
            setup_put32(slot, 0, 0);
        }
    }
    sis_retry12((struct sis_t789_rec *)slot);
}

/* NO CONTEXT. `cnt` was $400396 and `base` was $400018, both already
 * named, and `mem` had no other reader - so all three were ours. */
__attribute__((optimize("O2")))
void sis_seek(struct sis_t789_rec *rec)
{
    uint8_t *slot = (uint8_t *)rec;
    uint16_t best = 0x140;
    uint8_t bi = 0;
    /* $197D0 compares the counter against the WORD at $400396
     * with a bne, which is the same cell and the same loop shape
     * sis_chase uses. A byte read here would see the word's high
     * half. */
    uint16_t n = at_u16(SIS_NSLOTS_ADDR);
    uint8_t i;
    int16_t sdx;
    int16_t sdy;

    for (i = 0; (uint16_t)i != n; i++) {
        const uint8_t *s =
            SIS_AT(SIS_SLOTS_ADDR + (uint32_t)i * SIS_PLAYER_STRIDE);
        uint16_t ux;
        uint16_t uy;
        uint16_t ax;
        uint16_t ay;
        uint16_t m;

        if (s[0x18] == 0)
            continue;
        ux = (uint16_t)((int16_t)setup_u16(slot, 0x0C) -
                        (int16_t)setup_u16(s, 0x0C));
        if ((int16_t)ux < 0)
            ux = (uint16_t)(0u - ux);
        uy = (uint16_t)((int16_t)setup_u16(slot, 0x10) -
                        (int16_t)setup_u16(s, 0x10));
        if ((int16_t)uy < 0)
            uy = (uint16_t)(0u - uy);
        ax = (uint16_t)(((uint32_t)ux * 0x10u) & 0xFFFFu);
        ay = (uint16_t)(((uint32_t)uy * 0x10u) & 0xFFFFu);
        if (ax < ay)
            m = (uint16_t)((uint16_t)(ay + (uint16_t)(((uint32_t)(ux & 0xFFFu) * 6u) & 0xFFFFu)) & 0xFFFFu);
        else
            m = (uint16_t)((uint16_t)(ax + (uint16_t)(((uint32_t)(uy & 0xFFFu) * 6u) & 0xFFFFu)) & 0xFFFFu);
        if (m < best) {
            best = m;
            bi = i;
        }
    }
    {
        const uint8_t *bs =
            SIS_AT(SIS_SLOTS_ADDR + (uint32_t)bi * SIS_PLAYER_STRIDE);

        sdx = (int16_t)((int16_t)setup_u16(slot, 0x0C) -
                        (int16_t)setup_u16(bs, 0x0C));
        sdy = (int16_t)((int16_t)setup_u16(slot, 0x10) -
                        (int16_t)setup_u16(bs, 0x10));
    }
    if (slot[0x25] == 7) {
        uint16_t ax = (uint16_t)(sdx < 0 ? (int16_t)(-(int32_t)sdx) : sdx);
        uint16_t ay = (uint16_t)(sdy < 0 ? (int16_t)(-(int32_t)sdy) : sdy);
        uint16_t q = (uint16_t)(ay >> 4);

        if (q == 0)
            slot[0x26] = 0;
        else if (q < (uint16_t)(ax >> 4))
            slot[0x26] = 1;
        else if ((uint16_t)(ax >> 4) < q)
            slot[0x26] = 3;
        else
            slot[0x26] = 2;
        if (sdx < 1 || sdy > -1) {
            if (sdx < 0 && sdy < 0)
                slot[0x26] = (uint8_t)(slot[0x26] + 8);
            else if (sdx < 0 && sdy > 0)
                slot[0x26] = (uint8_t)(slot[0x26] + 4);
        } else {
            slot[0x26] = (uint8_t)(slot[0x26] + 12);
        }
    } else {
        int d = (int)sdy >> 4;

        if (d < 1) {
            if (d < 0)
                slot[0x26] = 12;
            else if ((int)sdx >> 4 < 1)
                slot[0x26] = 8;
            else
                slot[0x26] = 0;
        } else {
            slot[0x26] = 4;
        }
    }
    sis_retry9((struct sis_t789_rec *)slot);
}

/* NO CONTEXT, and struct sis_foe IS GONE WITH IT. $194BC reads one
 * record off the stack and this routine only routes by mode; the
 * context it carried was for sis_jitter and sis_seek, which both empty
 * out, and before that for sis_stepvel, sis_collide, sis_retry12 and
 * sis_retry9. Eight fields, none of them this family's. */
__attribute__((optimize("O2")))
void sis_facing(struct sis_t789_rec *rec)
{
    uint8_t *slot = (uint8_t *)rec;
    int mode = (int)(int8_t)rec->h.mode;

    if (mode < 0)
        return;
    if (mode == 0) {
        sis_jitter(rec);
        sis_seqpick(rec);
    } else if (mode == 1) {
        sis_seek(rec);
        sis_seqpick(rec);
    } else if (mode == 2) {
        int sub = (int)(int8_t)rec->kind;

        if (sub == 7)
            setup_put32(slot, 0x1C, 0x00021F8Au);
        else if (sub == 8)
            setup_put32(slot, 0x1C, 0x00021A62u);
        else
            setup_put32(slot, 0x1C, 0x00021EFEu);
    }
}

/* NO CONTEXT AND NO `mem`: struct sis_snatch's nine fields are gone,
 * and the ROM names every cell they were carrying. $19258 is
 * `cmp.w (0x00400394).l,D0w` for the level word and $1926C is
 * `movea.l #0x401890,A3` for the enemy record table - both IMMEDIATES
 * inside the routine, so no caller ever chose them. $19292 and $192B0
 * are `move.w (0x00400690).l` and `(0x00400692).l`, which is the
 * display block's pub_x/pub_y pair, and the sound seam and the
 * score-request cell are map constants too.
 *
 * `t2` and `t3` WERE ALREADY DEAD - the two award tables they named
 * had no reader left in the body at all, because $19352 and $1935E
 * hand the record to sis_award and sis_accum and those two reach
 * their own tables. The staging confirms it from the other side:
 * NOTHING OUTSIDE THE HOST TEST EVER FILLED `.snt`. $121B8's
 * container declares it, w121b8.c passes it, and no board_* staging
 * writes a single member - so every live call was reading a zeroed
 * struct, and the test's own values were the only ones the port had
 * ever seen. The addresses above come from the disassembly, not from
 * tests/test_collide.c.
 *
 * THE ARGUMENT IS THE PLAYER RECORD, not a slot: A2 is the caller's
 * pointer, +$1B is spawn_attr, +$6A is bonus_units, and $19350/$1935C
 * push A2 itself to sis_award and sis_accum.
 *
 * NO -O2 HERE, AND IT WAS MEASURED BOTH WAYS: 1.08x at the default and
 * 1.22x at -O2, 4279 cycles against 4805 on the ROM's 3929. -O2 makes
 * this one WORSE, which is the opposite of the t789 walk next door, so
 * the attribute is left off deliberately rather than forgotten.
 *
 * THE 350 CYCLES THAT REMAIN ARE NOT THE LOOP. The generated advance
 * is three instructions against the ROM's five, and the two absolute
 * differences are shorter too; what costs is sis_sound, which performs
 * the delivery now and reaches $23C through bios_perform, and that
 * saves ten registers around the JSR where the ROM's $158AC just
 * jumps. Every substituted routine that raises a sound pays it. */
void sis_snatch(struct sis_player_rec *rec)
{
    uint8_t i;

    /* $19258 compares the $400394 WORD against 4, not its high
     * byte - same read as sis_holes and sis_caught. */
    if (at_u16(SIS_LEVEL_ADDR) != 4u || rec->h.spawn_attr != 1)
        return;
    for (i = 0; i < 9; i++) {
        uint32_t r = SIS_T789_ADDR + (uint32_t)i * SIS_T789_STRIDE;
        uint16_t ux;
        uint16_t uy;
        uint8_t c;

        if (at_b(r + 0x18u) == 0 || at_b(r + 0x1Au) == 2)
            continue;
        c = at_b(r + 0x25u) == 7 ? 5 : 4;
        ux = (uint16_t)((int16_t)at_u16(SIS_DISPBLOCK_ADDR +
                                        SIS_DISP_AT(pub.pub_x)) -
                        (int16_t)at_u16(r + 0x0Cu));
        if ((int16_t)ux < 0)
            ux = (uint16_t)(0u - ux);
        uy = (uint16_t)((int16_t)at_u16(SIS_DISPBLOCK_ADDR +
                                        SIS_DISP_AT(pub.pub_y)) -
                        (int16_t)at_u16(r + 0x10u));
        if ((int16_t)uy < 0)
            uy = (uint16_t)(0u - uy);
        if (ux >= c || uy >= c)
            continue;
        *SIS_AT(r + 0x1Au) = 2;
        at_put32(r, 0);
        at_put32(r + 4, 0);
        sis_facing((struct sis_t789_rec *)SIS_AT(r));
        if (at_b(r + 0x25u) == 9) {
            at_put32(r + 0x1Cu, 0x00021EFEu);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x5C);
        } else if (at_b(r + 0x25u) == 7) {
            at_put32(r + 0x1Cu, 0x00021F7Au);
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x5B);
        } else {
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x5A);
        }
        wr_be16(rec->bonus_units,
                (uint16_t)((int16_t)rd_be16(rec->bonus_units) + 3));
        sis_award(rec, 0xE);
        sis_accum(rec, 500, SIS_SCORE_REQUEST_ADDR);
        /* No early exit: $19364's stack adjust falls through to
         * the loop advance at $19368, so every record in range
         * snatches in one call, each adding its own 3 to +0x6A
         * and 500 to +0xBC. ($14E92 does stop at its first
         * catch, so the two scans genuinely differ.) */
    }
}

/* Marble-catch scan: on levels 1, 2, and 5, test the marble
 * against four stride-0x60 enemy records. A catch copies the
 * marble velocity into the record and parks the marble with
 * zeroed velocity. A fully dead table returns 0; the ROM
 * instead returns whatever the stack holds, which no caller
 * can use deterministically. */
/* NO CONTEXT AND NO `mem`, the third of this shape in a row and the
 * one with the most cells to account for. $14E9E is
 * `movea.l #0x400394,A0` for the level word, $14EE8 is
 * `movea.l #0x401302,A3` for the four actor records, $14EB8, $14EC4
 * and $14ED4 read $400690, $400692 and $400694 absolutely, and
 * $1503A/$15042 are `move.l (0x00400684).l` and `(0x00400688).l` -
 * which is save_x and save_y, the display block's own pair.
 *
 * SO `disp` WAS $400684 AND NOT A BLOCK BASE. The context's six
 * offsets were counted from there - +$0C, +$0E, +$10 reaching the
 * publish pair and norm - which is the trap records.h warns about:
 * a true address under a false name. Every one of the five is a
 * SIS_DISP_AT field now.
 *
 * THE RETURN IS A BYTE SIGN-EXTENDED TWICE, by $150C2's
 * `move.b D2b,D0b; ext.w; ext.l`, and D2 is either the 1 a catch
 * sets or the low byte of the last record's ground word. A fully
 * dead table leaves it 0.
 *
 * 0.82x, 1337 cycles against the ROM's 1615, AND -O2 WAS MEASURED:
 * 1331, which is six cycles and the same ratio. So the attribute buys
 * nothing here - unlike sis_snatch and sis_holes next door, where it
 * cost - and it is left off because there is no gain to carry it. */
#define CAUGHT_SAVE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_x))
#define CAUGHT_SAVE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_y))
#define CAUGHT_PUB_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x))
#define CAUGHT_PUB_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y))
#define CAUGHT_NORM (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.norm))

int sis_caught(struct sis_player_rec *rec)
{
    int16_t x0;
    int16_t y0;
    int16_t x1;
    int16_t y1;
    int16_t z0;
    int16_t z;
    uint8_t i;

    /* $14E9E loads A0 with $400394 and compares the WORD against
     * 1, 2 and 5. A byte read sees the high half, which is 0 for
     * every level the game has, so the gate would never open.
     * Same mistake as sis_holes and sis_diesound.
     *
     * The 5 is faithful, not a guess: $14EB4 branches past the
     * return at $150C2 straight to the epilogue, with D0 still
     * holding the 5 that $14EB0's moveq put there. */
    if (at_u16(SIS_LEVEL_ADDR) != 1u && at_u16(SIS_LEVEL_ADDR) != 2u &&
        at_u16(SIS_LEVEL_ADDR) != 5u)
        return 5;
    x0 = (int16_t)((int16_t)at_u16(CAUGHT_PUB_X) - 3);
    y0 = (int16_t)((int16_t)at_u16(CAUGHT_PUB_Y) - 3);
    x1 = (int16_t)(x0 + 6);
    y1 = (int16_t)(y0 + 6);
    z0 = (int16_t)at_u16(CAUGHT_NORM);
    z = 0;
    for (i = 0; i < SIS_ACTOR_COUNT; i++) {
        struct sis_actor_rec *a =
            (struct sis_actor_rec *)SIS_AT(SIS_ACTOR_ADDR) + i;

        if (a->h.status != 0) {
            /* +$58 is a pointer TO A POINTER: $14EF8 loads it
             * and $14EFC loads again through the result. Only
             * that second value is tested against -1. */
            int32_t idx = (int32_t)at_u32(rd_be32(a->seq_cur));
            int16_t bx;
            int16_t by;
            int16_t bw;
            int16_t bh;
            int16_t qx;
            int16_t qy;
            int16_t qz;

            if (idx == -1) {
                bx = -4;
                by = -4;
                bw = 8;
                bh = 8;
            } else {
                bx = (int16_t)(int8_t)at_b((uint32_t)idx + 4u);
                by = (int16_t)(int8_t)at_b((uint32_t)idx + 5u);
                bw = (int16_t)(int8_t)at_b((uint32_t)idx + 6u);
                bh = (int16_t)(int8_t)at_b((uint32_t)idx + 7u);
            }
            qx = (int16_t)((int16_t)rd_be16(a->h.pos_x) + bx);
            qy = (int16_t)((int16_t)rd_be16(a->h.pos_y) + by);
            qz = (int16_t)rd_be16(a->h.ground);
            z = qz;
            if (((qx <= x0 && x0 <= (int16_t)(qx + bw)) ||
                 (qx <= x1 && x1 <= (int16_t)(qx + bw))) &&
                ((qy <= y0 && y0 <= (int16_t)(qy + bh)) ||
                 (qy <= y1 && y1 <= (int16_t)(qy + bh))) &&
                ((qz <= z0 && z0 <= (int16_t)(qz + 0x10)) ||
                 (qz <= (int16_t)(z0 + 0x0E) &&
                  (int16_t)(z0 + 0x0E) <= (int16_t)(qz + 0x10)))) {
                uint8_t rmode = a->h.mode;
                int smode = (int)(int8_t)rec->h.mode;
                int16_t sidx = (int16_t)(int8_t)rec->h.index;

                /* The four velocity copies are INSIDE this
                 * block. $14FBC branches past them to $14FE2
                 * for every mode that is neither 0 nor 3.
                 *
                 * +$1C AND +$20 TAKE THE SAME TWO LONGS, which is
                 * where sis_seqstep's mode-4 arm reads them from. */
                if (rmode == 0 || rmode == 3) {
                    a->h.mode = 2;
                    sis_seqstep(a);
                    wr_be32(a->h.vel_x, rd_be32(rec->h.vel_x));
                    wr_be32(a->anim, rd_be32(rec->h.vel_x));
                    wr_be32(a->h.vel_y, rd_be32(rec->h.vel_y));
                    wr_be32(a->unk_20, rd_be32(rec->h.vel_y));
                }
                if (((rmode == 1 || rmode == 5 || rmode == 6) &&
                     sidx != (int16_t)rd_be16(a->target)) ||
                    (rmode != 1 && rmode != 6)) {
                    if (smode != 5 && rmode != 5)
                        wr_be16(a->target, (uint16_t)sidx);
                    wr_be32(rec->h.pos_x, at_u32(CAUGHT_SAVE_X));
                    wr_be32(rec->h.pos_y, at_u32(CAUGHT_SAVE_Y));
                    wr_be32(rec->h.vel_y, 0);
                    wr_be32(rec->h.vel_x, 0);
                    if (smode == 1) {
                        rec->script_count = 0;
                        rec->script_limit = 2;
                        wr_be32(rec->script_5A, 0x00020FB6u);
                    } else if (smode != 5) {
                        sis_sound(SIS_SND_DISABLE_ADDR,
                                  SIS_SND_LATCH_ADDR, 0x39);
                        rec->script_count = 0;
                        rec->script_limit = 2;
                        wr_be32(rec->script_5A, 0x00020FAAu);
                    }
                    if (smode != 5 && smode != 7) {
                        rec->h.mode = 5;
                        rec->drag = 0x32;
                    }
                }
                return 1;
            }
        }
    }
    return (int)(int16_t)(int8_t)z;
}

/* NO `mem`, NO CONTEXT AND THE SUB-OP NARROWS INSIDE, which is what
 * makes rom3_12f44 one `jmp`. It pushed four longs and a struct pointer
 * - the base as a literal zero, the sub-op narrowed from a byte through
 * an address register - for a measured 149 cycles of wrapper on a
 * routine the ROM runs in 155. The gap was more wrapper than routine.
 *
 * THE NOTE AT THE SHIM CALLED THE `mem` DROP A DELIBERATE EXCEPTION, on
 * the grounds that sis_unqueue has six other call sites and keeps its
 * base. It still does: this hands it SIS_AT(0), which is that base
 * exactly - a null pointer the offsets make absolute on a board, the
 * image pointer on a host - so the wider refactor is still not needed
 * and this routine stops carrying a parameter for it.
 *
 * THE FOUR CELLS WERE ALREADY SINGLE-VALUED in shipped code, and both
 * board wirings SPELLED THEM AS LITERALS - board.c's `.plant` ran
 * $400974 and $40075C positionally and board_rsp.c's `.rec` named all
 * four. Six literal addresses left those files with this change. The
 * host fixtures supplied their own low addresses and are restaged on
 * the real cells.
 *
 * WHAT WITNESSES WHAT, measured by breaking each. Moving the plant from
 * +$3A fails check-sub at once. MOVING THE COUNTER CELL DOES NOT, and
 * the row does witness sis_reccount both before and after: the
 * decrement needs the record's +$1F to read 6, and none of the nine
 * live calls has it, so that witness is VACUOUS for this path. The
 * host test is what holds the counter's address, and it does - the
 * same break fails `make check`. */
void sis_recctl(uint32_t rec, int32_t sub, uint32_t ptr)
{
    /* ONE CURSOR FOR THE RECORD, not an at_ call per field: the ROM
     * keeps it in an address register and reads the rest at
     * displacements, and src/membus.h's own note says an address
     * recomputed per access is the indexed-mode cost $18FD0 and $1ABD4
     * both measured. The map cells either side are single accesses and
     * stay as at_ calls. */
    uint8_t *r = SIS_AT(rec);
    int s = (int)(int8_t)sub;

    if (s < 0)
        return;
    if (s == 0) {
        wr_be32(r + 0x3A, ptr);
        r[0x1A] = 3;
        r[0x18] = 1;
    } else if (s == 1) {
        if (rec == at_u32(SIS_PUBREQ_CELLS_ADDR + 4u)) {
            at_put32(SIS_PUBREQ_CELLS_ADDR + 8u, 0);
            at_put32(SIS_PUBREQ_CELLS_ADDR + 4u, 0);
        }
        r[0x18] = 0;
        r[0x1A] = 0;
        if ((int8_t)r[0x1F] == 6) {
            uint8_t *c = SIS_AT(SIS_RECCOUNT_ADDR);

            c[0] = (uint8_t)(c[0] - 1u);
        }
        if ((int8_t)r[0x1E] != 1)
            sis_unqueue((int)(int8_t)r[0x1F], (int)(int8_t)r[0x19]);
    }
}

/* NO `mem`: this enters ROM3 behind $13334, its only caller. Every
 * one of its thirteen tables is an ADDRESS in the ROM's own
 * instructions - checked against $1D06A's decompile before it went
 * near a board, because sis_rcaba's t65a was a pointer cell read as a
 * table and cost every enemy that spawns on terrain. */
void sis_emitpen(int pen, const struct sis_emitpen *t)
{
    uint32_t coltab;
    uint32_t rowtab;
    uint32_t out;
    int n;

    if (pen < 0x0D)
        pen = (int)(int8_t)at_b(t->map + (uint32_t)pen);
    else
        pen -= 6;
    coltab = t->col + (uint32_t)(((pen - 7) & 3) + 7) * 4u;
    rowtab = t->row + (uint32_t)(pen >> 2);
    /* THE TWO (pen >> 2) OFFSETS EXTEND DIFFERENTLY, and the ROM is
     * explicit about it. $1D0C4 sign extends the word into A3, so the
     * row selector walks backwards for a negative pen; $1D0B6 reaches
     * A2 through `mulu.w #3`, an UNSIGNED multiply of the low word, so
     * the same pen puts the output buffer $5FFCA above the base rather
     * than six bytes below it. Spelled as a zero extended word for
     * that reason - a plain signed multiply agrees on every positive
     * pen and silently differs on the rest. */
    out = t->buf + (uint32_t)(uint16_t)(int16_t)(pen >> 2) * 3u * 2u;
    n = 0;
    for (;;) {
        int row = (int)(int8_t)at_b(rowtab);
        /* READ FRESH FROM THE TABLE, never stepped as a value. $1D1D8
         * advances A1, the POINTER into the column selector, and every
         * `move.b (A1),D0` re-reads it, so the four rows take four
         * unrelated indices. The arms are arcs - $24CB4 reads
         * 02 0D 12 0C and its mirror 0C 12 0D 02 - and a port that
         * stepped the VALUE emitted 2, 3, 4, 5 instead, flattening
         * every arc into a ramp. */
        uint32_t col = (uint32_t)(int8_t)at_b(coltab);

        if (row < 0)
            return;
        if (row == 0) {
            at_put16(out, at_u16(t->w0 + col * 2u));
            at_put16(out + 2u, at_u16(t->w1 + col * 2u));
            at_put16(out + 4u, at_u16(t->w2 + col * 2u));
        } else if (row == 1) {
            at_put16(out, at_u16(t->w0 + col * 2u));
            at_put16(out + 2u, at_u16(t->w1 + col * 2u));
            at_put16(out + 4u, at_u16(t->w3a + col * 2u));
        } else if (row == 2) {
            at_put16(out, at_u16(t->w0 + col * 2u));
            at_put16(out + 2u, at_u16(t->w1 + col * 2u));
            at_put16(out + 4u, at_u16(t->w3b + col * 2u));
        } else {
            if (row != 3) {
                at_put16(out, at_u16(t->welse + col * 2u));
                at_put16(out + 2u, at_u16(t->w3e + col * 2u));
                at_put16(out + 4u, at_u16(t->w3f + col * 2u));
                return;
            }
            at_put16(out, at_u16(t->w0 + col * 2u));
            at_put16(out + 2u, at_u16(t->w1 + col * 2u));
            at_put16(out + 4u, at_u16(t->w3c + col * 2u));
        }
        out += 6u;
        coltab += 1u;
        rowtab += 1u;
        n++;
        if (n >= 4)
            return;
    }
}

/* The push itself, shared by the general entry below and $26B66's own
 * specialization after it.
 *
 * `static inline` AND NOT A PLAIN CALL, which is the difference between
 * the wrapper going away and merely moving. sis_26b66 first called
 * sis_qpush directly; at -Os GCC left that as a call and emitted three
 * pushes and a jsr inside it, so the 113 cycles the shim used to spend
 * reappeared one frame deeper and the routine was no faster for any of
 * it. A static body both entries expand lets the specialization fold
 * its two constants into the stores. */
static inline void qpush_into(uint32_t qc, uint32_t cap, int32_t v)
{
    uint8_t *cell = SIS_AT(qc);
    uint32_t cur = rd_be32(cell);

    /* $26B72 clears the cell before $26B84 writes the new cursor back.
     * The clear is transient and nothing here can observe it - the two
     * instructions are straight-line - so it is not reproduced. The one
     * difference it could make is to an interrupt handler that read the
     * cursor between them and saw zero. */
    /* NARROWED HERE, not at the call. The ROM reads a byte off its own
     * stack frame and so does this - `move.b %sp@(15)` - so a caller
     * masking the value first is 26 cycles spent on bits nobody reads.
     * Taking an int32_t and narrowing at the store is what lets the
     * byte store do it for free. */
    /* ONE STORE, FED BY A TERNARY. Written as a store after an `if`,
     * GCC hoisted a store of the UNCLAMPED cursor above the branch and
     * then overwrote it on the clamping path - two writes to the cell
     * where the ROM makes one (its other write is the transient clear
     * above). Cheap to fix and worth 20-odd cycles on a 97-cycle
     * routine. */
    *SIS_AT(cur) = (uint8_t)v;
    if (cur >= cap)
        wr_be32(cell, cap);
    else
        wr_be32(cell, cur + 1u);
}

void sis_qpush(uint32_t qc, uint32_t cap, int32_t v)
{
    qpush_into(qc, cap, v);
}

/* $26B66 ITSELF, which is the SPECIALIZATION rather than the general
 * push, and the distinction is the whole point of this function
 * existing beside sis_qpush.
 *
 * THE QUEUE IS THE ROUTINE'S OWN, not a caller's. $26B6A is
 * `movea.l #0x400408,A0` and $26B76 is `cmpa.l #0x40040f,A1`: both
 * addresses are instruction literals inside $26B66, and the only thing
 * on its stack is the value, read at $26B66 as `move.w (0x6,SP),D0w` -
 * the low word of one pushed long.
 *
 * WHICH IS WHY THE SHIM COULD NOT COLLAPSE AND NOW CAN. sis_qpush is a
 * generalization over SIX call sites, and wirecheck settles that it has
 * to stay one: the board wires two genuinely different queues through
 * it, $400408 with its cap at $40040F and the $4003BC one $18F52
 * hardcodes, so no map constant serves them all. The shim therefore
 * re-pushed two longs it did not receive - 113 cycles of wrapper on a
 * 97-cycle routine, most of its 2.23x. Moving the specialization HERE
 * leaves rom3_26b66 a bare jump and lets the push inline, because both
 * are in this translation unit.
 *
 * IT RETURNS THE VALUE because the ROM leaves D0 holding the byte it
 * was handed and the shim's signature has to line up for the jump.
 * Nothing reads it: ab_sub compares the cell and the written byte. */
int32_t sis_26b66(int32_t v)
{
    qpush_into(SIS_DISPQ_ADDR, SIS_DISPQ_ADDR + 7u, v);
    return v;
}

void sis_pubsplit(void)
{
    /* THE BLOCK BASE ONCE, not an offset per field. Reaching each of
     * the seven words as (mem, disp + k) compiled every one of them to
     * `%a0@(k,%d0:l)`, the indexed mode, rebuilding the effective
     * address from two registers each time; the ROM reaches its cells
     * absolutely. One pointer turns them into displacements off a
     * register, which is the same fix $18DCA's loop needed.
     *
     * IT BUYS LESS HERE, and the reason is worth keeping: 1.41x to
     * 1.36x, twelve cycles, where the same change moved $18DCA from
     * 1.49x to 1.26x. This routine pays the indexed-mode penalty seven
     * times ONCE; a loop pays it seven times per iteration.
     *
     * -O2 was measured too and changed nothing at all - byte-identical
     * output, 72 bytes and the same 321 cycles - so no attribute here.
     * There is no loop for it to work on, and -Os already emits the
     * straight line this is.
     *
     * NO `mem`: the block base comes through SIS_AT instead, which took
     * 1.36x to 1.22x, 321 cycles to 289. The routine does the same
     * work on every call, so those numbers are exact rather than a
     * median - see ab_cycles.rhai.
     *
     * `disp` IS NOT THE DISPLAY BLOCK'S BASE, and the difference is
     * $16. This routine and the two publish routines beside it index
     * from $400680, while sis_support, sis_supflags, sis_bounce and
     * sis_tilt index the same block from sis_dispblock at $40066A - so
     * `disp + $10` here and `disp + $10` in sis_support are DIFFERENT
     * CELLS, the publish word and the height h7a. Both reach the right
     * address and the disagreement cancels out.
     *
     * `disp` IS GONE NOW, AND SO IS $400680. The ROM takes no argument
     * at all here - every one of these seven cells is an instruction
     * literal, $1BB50 reads $400690 and $400692 and writes $400696,
     * $400698, $40069E, $4006A0 and $4006A2 - so the base the four
     * contexts were threading was never anything but the one display
     * block, offset by $16. Reaching it through sis_dispblock's own
     * fields puts a true address under a true name: $400690 is
     * pub.pub_x at outer +$26 and the CT_ASSERTs in records.h hold
     * that, where the old +$10 was a publish word wearing a height's
     * offset. */
    uint8_t *p = SIS_AT(SIS_DISPBLOCK_ADDR);
    int16_t x = (int16_t)rd_be16(p + SIS_DISP_AT(pub.pub_x));
    int16_t y = (int16_t)rd_be16(p + SIS_DISP_AT(pub.pub_y));

    wr_be16(p + SIS_DISP_AT(pub.sub_x), (uint16_t)(x & 7));
    wr_be16(p + SIS_DISP_AT(pub.sub_y), (uint16_t)(y & 7));
    wr_be16(p + SIS_DISP_AT(pub.tile_x), (uint16_t)(int16_t)(x >> 3));
    wr_be16(p + SIS_DISP_AT(pub.tile_y), (uint16_t)(int16_t)(y >> 3));
    wr_be16(p + SIS_DISP_AT(pub.slope),
            (uint16_t)((x & 7) <= (y & 7) ? 1 : 0));
}

/* `mem` IS GONE AND THE RECORD IS A ROW RECORD. $1BB2C and $1BB3A read
 * `move.b (0x4,A0)` and `(0x5,A0)` off the one pointer on the frame,
 * sign-extend each through ext.w and shift left 3 - and records.h
 * already calls those two bytes tile_x and tile_y, at exactly +$4 and
 * +$5 of struct sis_row_rec, with a CT_ASSERT on each. The caller
 * agrees from the other side: sis_spawn3 fills +$4 and +$5 from its t8
 * and t9 tables before calling, on a $10 stride, which is this record's
 * size.
 *
 * THE SHIFT IS WHY THE BYTES ARE SIGNED. `ext.w` then `asl.w #3`
 * means a tile at $F0 publishes as a negative pixel coordinate, which
 * is what puts a row off the left edge rather than at $780. */
/* -O2 AND A LARGE WIN FOR THREE STATEMENTS: 0.91x to 0.61x, 351
 * cycles down to 237 against the ROM's 383. The gain is not in the
 * arithmetic, which is two byte reads and two shifts - it is that -O2
 * INLINES sis_pubsplit into this, removing a call and letting the
 * publish words it writes be reused by the quantize that reads them
 * back. sis_pubsplit measured no gain on its own; the win only exists
 * where the two meet. */
__attribute__((optimize("O2")))
void sis_pubrec(const struct sis_row_rec *rec)
{
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x),
             (uint16_t)(int16_t)((int16_t)(int8_t)rec->tile_x << 3));
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y),
             (uint16_t)(int16_t)((int16_t)(int8_t)rec->tile_y << 3));
    sis_pubsplit();
}

/* 1.67x against the ROM, and -O2 was MEASURED AND REJECTED: it takes
 * it to 1.77x. There is no loop here for it to work on, and the
 * measured path is the early exit - read the request byte, follow the
 * +$3E pointer, compare, store two longs, return - where -Os already
 * emits the straight line and -O2 only spends more on entry. The
 * remaining gap over the ROM is mostly the shim's own call. */
/* The pen emitter's twelve table slices and its buffer. Still a
 * context because sis_emitpen takes one; a static const here is what
 * lets sis_pubreq stop carrying it, and the values are the ones
 * board.h spelled as BOARD_EMIT and rom3.c as rom3_pubreq.emit -
 * identical, because they are the same tables. */
static const struct sis_emitpen pubreq_emit = {
    .map = SIS_PENTAB_ADDR + 0x1A0u,
    .col = SIS_PENTAB_ADDR + 0x01Eu,
    .row = SIS_PENTAB_ADDR,
    .w0 = SIS_PENTAB_ADDR + 0x096u,
    .w1 = SIS_PENTAB_ADDR + 0x04Au,
    .w2 = SIS_PENTAB_ADDR + 0x0E2u,
    .w3a = SIS_PENTAB_ADDR + 0x12Eu,
    .w3b = SIS_PENTAB_ADDR + 0x154u,
    .w3c = SIS_PENTAB_ADDR + 0x17Au,
    .welse = SIS_PENTAB_ADDR + 0x0BCu,
    .w3e = SIS_PENTAB_ADDR + 0x070u,
    .w3f = SIS_PENTAB_ADDR + 0x108u,
    .buf = SIS_RLINKS_ADDR
};

/* NO CONTEXT, so rom3_13334 is one jmp. All nine cells are facts
 * about the board, and the proof is that board.h's BOARD_PUBREQ and
 * rom3.c's rom3_pubreq held the SAME addresses in two spellings -
 * 0x400970 against SIS_PUBREQ_CELLS_ADDR, 0x1DF18 against
 * SIS_AWARDMAP_ADDR, and so on for all of them. */
#define PUBREQ_DISP (SIS_DISPBLOCK_ADDR + 0x16u)
#define PUBREQ_REQ970 SIS_PUBREQ_CELLS_ADDR
#define PUBREQ_REQ974 (SIS_PUBREQ_CELLS_ADDR + 4u)

void sis_pubreq(struct sis_drive_rec *slot)
{
    uint32_t disp = PUBREQ_DISP;
    int req = (int)(int8_t)slot->flag1e;

    if (req == 1 || req == 2) {
        /* TWO DEREFERENCES, which $13344 spells `movea.l` then `cmpi.l
         * (a0)`: the slot's +$3E holds a POINTER, and the terminator
         * test is on the long it points AT, not on the pointer. This
         * compared the pointer itself and so never returned early,
         * which the differential caught on its first call - the ROM
         * had taken the early exit and left the request cells alone
         * while our port overwrote them. Same shape as sis_rcaba's
         * t65a; the only difference is that a test found this one. */
        if ((int32_t)at_u32(rd_be32(slot->cursor)) == -1)
            return;
        if (req != 2 ||
            (int)(int8_t)slot->h.mode == 2 ||
            (int)(int8_t)slot->h.mode == 1) {
            at_put32(PUBREQ_REQ970, rd_be32(slot->cursor));
            /* THE SLOT PUBLISHES ITS OWN ADDRESS, which is what SIS_OFF
             * is for: $1335E stores the A0 it was handed, and a typed
             * pointer has to go back to the board's long to match. */
            at_put32(PUBREQ_REQ974, SIS_OFF(slot));
            if (req != 2)
                return;
        }
    }
    at_put16(disp + SIS_DISPPUB_AT(pub_x), rd_be16(slot->h.pos_x));
    at_put16(disp + SIS_DISPPUB_AT(pub_y), rd_be16(slot->h.pos_y));
    {
        int16_t dx = (int16_t)at_u16(disp + SIS_DISPPUB_AT(pub_x));
        int16_t dy = (int16_t)at_u16(disp + SIS_DISPPUB_AT(pub_y));
        int half = ((int)dx + (int)dy) >> 1;
        int16_t hi = (int16_t)(dy - dx + 0x88);
        int16_t lo = (int16_t)((int16_t)rd_be16(slot->h.ground) +
                               (int16_t)at_u16(SIS_H97E_ADDR) + 0x54 - half);

        wr_be32(slot->unk_4E,
                ((uint32_t)(uint16_t)hi << 16) | (uint16_t)lo);
    }
    if ((int)(int8_t)slot->flavor == 6)
        sis_emitpen((int)(int8_t)slot->tick, &pubreq_emit);
    if ((int)(int8_t)slot->flavor == 3) {
        /* LOGICAL, NOT ARITHMETIC: $13404 shifts the pointer gap as
         * an unsigned long before truncating, so a slot whose +$46 is
         * above its +$3E indexes from the top of the award map rather
         * than below its base. This read `int32_t sv; sv >>= 3;`,
         * which differs on exactly that case. */
        uint32_t gap = rd_be32(slot->cursor) - rd_be32(slot->head);
        int16_t sv = (int16_t)(gap >> 3);
        uint32_t idx;

        if (rd_be32(slot->head) == SIS_IDENTITY_ADDR)
            sv = (int16_t)(sv + 7);
        /* Sign-extended then taken modulo 2^32, which is the adda.l
         * the ROM does: a negative index reaches below the map. */
        idx = (uint32_t)(int32_t)sv;
        sis_qpush(SIS_DISPQ_ADDR, (SIS_DISPQ_ADDR + 7u), (int32_t)at_b(SIS_AWARDMAP_ADDR + idx));
    }
    wr_be32(slot->unk_42, rd_be32(slot->cursor));
}

/* NO `mem`, the same argument sis_spawnrec's note makes below: every
 * one of this context's fifteen fields holds an ABSOLUTE ADDRESS, so
 * `mem[t->go]` on the board was `NULL[0x400xxx]` - null pointer
 * arithmetic dressed as indexing - and the at_ accessors compile to
 * the ROM's own absolute moves.
 *
 * ITS THREE CALLEES ALREADY TOOK NO BASE, which script.c's note had
 * stopped being true about: `foe_rand` is a static on the rand state,
 * sis_unqueue is `(int bank, int iden)`, and sis_pubrec takes a row
 * record. That note said dropping `mem` here "means dropping it down a
 * whole tier"; there is no tier left. */
void sis_spawn3(const struct sis_spawn3 *t)
{
    /* $186BE compares the $400394 WORD against 3, not its high
     * byte - the last of the five level gates that read this
     * cell. See sis_holes, sis_caught and sis_snatch. */
    if (at_u16(t->lvl) != 3u)
        return;
    {
        int found = 0;

        for (unsigned int i = 0; i < (unsigned int)at_u16(t->nslots); i++) {
            uint32_t s = t->slots + i * 0xE2u;

            if (at_b(s + 0x18u) == 1 &&
                (at_b(s + 0x1Bu) == 4 || at_b(s + 0x1Bu) == 5)) {
                found = 1;
                break;
            }
        }
        if (at_b(t->go) == 0 && found) {
            int r = (int)foe_rand(4);

            at_put32(t->go64, at_u32(t->t6 + (uint32_t)r * 4u));
            for (unsigned int i = 0; i < 0x24u; i++) {
                uint32_t rec = t->rec + i * 0x10u;

                *SIS_AT(rec) = (uint8_t)i;
                if (i < 0x18u) {
                    at_put16(rec + 2u, at_u16(t->t7 + i * 2u));
                } else {
                    at_put16(rec + 2u,
                             at_u16(at_u32(t->go64) +
                                    (i - 0x18u) * 2u));
                }
                *SIS_AT(rec + 4u) = at_b(t->t8 + i);
                *SIS_AT(rec + 5u) = at_b(t->t9 + i);
                sis_pubrec((const struct sis_row_rec *)SIS_AT(rec));
                at_put16(rec + 6u, at_u16(t->t11 + i * 2u));
            }
            at_put32(t->go64, at_u32(t->t9b + (uint32_t)r * 4u));
            *SIS_AT(t->go) = 1;
        } else if (!found && at_b(t->go) != 0) {
            for (unsigned int i = 0; i < 0x24u; i++) {
                uint32_t rec = t->rec + i * 0x10u;
                unsigned int k;

                if ((int16_t)at_u16(rec + 2u) == -1)
                    sis_unqueue(0x29, (int)(int8_t)at_b(rec));
                for (k = 2u; k < 8u; k++)
                    *SIS_AT(rec + k) = 0;
            }
            *SIS_AT(t->go) = 0;
        }
    }
}

/* NO `mem`, which the box note below already half-argued: every
 * remaining access went through a CONTEXT FIELD HOLDING AN ABSOLUTE
 * ADDRESS, so `mem[t->go]` on the board was `NULL[0x400xxx]` - null
 * pointer arithmetic dressed as indexing. The at_ accessors say the
 * same thing and compile to the ROM's own absolute moves. The only
 * reader that already knew this was the sis_boxover call, which was
 * forming SIS_AT itself while everything around it threaded a base. */
void sis_spawnrec(int a, int b, const struct sis_spawn *t)
{
    /* A LOCAL, THE WAY $18E6C KEEPS IT. `link.w A6,-0xe` opens
     * fourteen bytes, which is this struct exactly, and $18E90 pushes
     * `pea (-0xe,A6)` into $1B12A - so the ROM names no address for
     * this box at all. The port used to need one because it reached
     * the box as `mem + t->scratch`, and the address we invented for
     * it, $400A00, lands $5C inside Atari's marble records at
     * $4009A4. Neither was a map cell, so the overlap check could not
     * see the collision.
     *
     * AND THE CAST GOES WITH IT. Casting a byte pointer to this struct
     * is what needed the -Wcast-align pragma that used to sit here; a
     * declared object is aligned by construction. */
    struct sis_extent_head box;
    uint32_t q = t->q;

    box.type = (uint8_t)a;
    box.index = (uint8_t)b;
    sis_extents(&box, &t->ext);
    while (q < t->qend && (int8_t)at_b(q) != -1 &&
           sis_boxover(
                       SIS_AT(at_u32(t->btab +
                                     (uint32_t)(int8_t)at_b(q) * 4u)),
                       (const uint8_t *)&box) == 0)
        q++;
    if (q >= t->qend)
        return;
    {
        uint32_t s = t->spawn;
        uint32_t n = 0;

        while (s < t->send && at_b(s) != 0) {
            s += 0x0Eu;
            n++;
        }
        if (s >= t->send)
            return;
        *SIS_AT(s) = (uint8_t)a;
        *SIS_AT(s + 1u) = (uint8_t)b;
        if ((int8_t)at_b(q) != -1) {
            uint32_t p = q;

            while (p < t->qend && (int8_t)at_b(p) != -1)
                p++;
            p--;
            while (p >= q) {
                if (p < t->qend - 1u)
                    *SIS_AT(p + 1u) = at_b(p);
                if (p == q)
                    break;
                p--;
            }
        }
        *SIS_AT(q) = (uint8_t)n;
    }
}

/* NO `mem`, AND IT WAS THE WHOLE BLOCKER ON $14E92. The base was read
 * in exactly two places - the waypoint pair at the far end of
 * way_head - and on a board that pointer is an absolute address, so
 * `mem` had to be the image base and nothing else. Every one of the
 * nine call sites passed the same base its first argument was taken
 * from, which is what makes dropping it a no-op rather than a change.
 *
 * TYPED ON struct sis_actor_rec, the four stride-$60 records at
 * $401302. Every offset this reached by hand is one of that record's
 * fields, foe_step already cast to it at $1BB08, and the ROM's own
 * `movea.l #0x401302,A3` in $14E92 and $1493C is the citation for the
 * array.
 *
 * +$1C AND +$20 ARE A VELOCITY PAIR IN MODE 4, not the animation
 * pointer their names suggest, and that is the record's doing and not
 * a mistake here: $14FCC through $14FDC copies the caught marble's
 * vel_x into both +$00 and +$1C and its vel_y into both +$04 and
 * +$20. Mode 4 then compares the two copies to pick a sequence. The
 * names stay as records.h has them - the field is `anim` everywhere
 * else - with this note for why the mode-4 arm reads them as
 * magnitudes. */
void sis_seqstep(struct sis_actor_rec *rec)
{
    int mode = (int)(int8_t)rec->h.mode;

    if (mode == 0 || mode == 3) {
        int s3 = (int16_t)((int32_t)rd_be32(rec->h.pos_x) >> 19);
        int s4 = (int16_t)((int32_t)rd_be32(rec->h.pos_y) >> 19);
        uint32_t tgt = rd_be32(rec->way_head);
        int s7 = (int)(int8_t)at_b(tgt);
        int s5 = (int)(int8_t)at_b(tgt + 1u);
        int c11 = 0;
        int c9 = 0;

        if ((int32_t)rd_be32(rec->h.vel_x) == 0) {
            if (s7 < s3)
                c11 = -8;
            else if (s3 < s7)
                c11 = 8;
            else if (s5 < s4)
                c9 = -8;
            else if (s4 < s5)
                c9 = 8;
        } else if (s5 < s4) {
            c9 = -8;
        } else if (s4 < s5) {
            c9 = 8;
        } else if (s7 < s3) {
            c11 = -8;
        } else if (s3 < s7) {
            c11 = 8;
        }
        if (c9 < 1) {
            if (c9 < 0)
                wr_be32(rec->seq_head, 0x00020C90u);
            else if (c11 < 1) {
                if (c11 < 0)
                    wr_be32(rec->seq_head, 0x00020CB4u);
                else
                    wr_be32(rec->seq_head, 0x00020C18u);
            } else {
                wr_be32(rec->seq_head, 0x00020C48u);
            }
        } else {
            wr_be32(rec->seq_head, 0x00020C6Cu);
        }
        wr_be32(rec->h.vel_x, (uint32_t)c11 << 16);
        wr_be32(rec->h.vel_y, (uint32_t)c9 << 16);
        rec->step = 1;
    } else if (mode == 1) {
        wr_be32(rec->seq_head, 0x00020CD8u);
        rec->chase = 0;
        rec->step = 1;
    } else if (mode == 2) {
        if (rd_be32(rec->seq_head) != 0x00020D64u) {
            if (rd_be32(rec->seq_cur) == rd_be32(rec->seq_head)) {
                wr_be32(rec->seq_head, 0x00020D64u);
                rec->step = 1;
            } else {
                int16_t d = (int16_t)(((int32_t)rd_be32(rec->seq_cur) -
                                       (int32_t)rd_be32(rec->seq_head)) >> 2);

                rec->step = (uint8_t)(d < 4 ? 0xFF : 1);
            }
        }
    } else if (mode == 4) {
        /* THE VELOCITY PAIR, see the note above: $14FD0 and $14FDC put
         * the caught marble's two velocity longs here. */
        int32_t i1 = (int32_t)rd_be32(rec->anim);
        int32_t i2 = (int32_t)rd_be32(rec->unk_20);
        int32_t a10 = i1 < 0 ? -i1 : i1;
        int32_t a8 = i2 < 0 ? -i2 : i2;

        if (a8 < a10) {
            if (i1 < 1)
                wr_be32(rec->seq_head, 0x00020E14u);
            else
                wr_be32(rec->seq_head, 0x00020DD8u);
        } else if (i2 < 1) {
            wr_be32(rec->seq_head, 0x00020E00u);
        } else {
            wr_be32(rec->seq_head, 0x00020DECu);
        }
        rec->step = 1;
    } else if (mode == 5) {
        wr_be32(rec->seq_head, 0x00020E28u);
    } else if (mode == 6) {
        wr_be32(rec->seq_head, 0x00020D6Cu);
    }
    wr_be32(rec->seq_cur, rd_be32(rec->seq_head));
    rec->counter = 0;
    rec->limit = (uint8_t)(mode == 0 || mode == 4 ? 2 : 1);
}

/* Is any OTHER live foe already chasing this player index? The
 * scan skips the caller's own record, which is what lets a foe
 * keep a target it already holds. */
static int way_taken(const uint8_t *mem, const struct sis_foetarget *t,
                     uint32_t idx_at)
{
    int taken = 0;
    int k;

    for (k = 0; k < 4; k++) {
        uint32_t f = t->foes + (uint32_t)k * 0x60u;

        if (f != t->rec && mem[f + 0x18u] == 1u && mem[f + 0x1Au] == 1u
            && (int16_t)(int8_t)mem[idx_at]
                   == (int16_t)setup_u16(mem, f + 0x56u))
            taken = 1;
    }
    return taken;
}

void sis_foetarget(const struct sis_foetarget *t)
{
    uint8_t *mem = t->mem;
    uint32_t rec = t->rec;
    int16_t count = (int16_t)setup_u16(mem, t->count);
    int8_t avail = (int8_t)mem[t->avail];
    uint32_t pick = 0;
    uint16_t dx;
    uint16_t dy;
    int32_t score;
    uint32_t d;
    uint8_t i = 0;

    /* The walk counts in a BYTE against a WORD, so a count past
     * 127 never matches and the ROM spins. Kept as it is. */
    while ((int16_t)(int8_t)i != count) {
        uint32_t p = t->slots + (uint32_t)i * 0xE2u;
        uint32_t ax = setup_u32(mem, p);
        uint32_t ay = setup_u32(mem, p + 4u);

        if ((int32_t)ax < 0)
            ax = (uint32_t)(0u - ax);
        if ((int32_t)ay < 0)
            ay = (uint32_t)(0u - ay);
        if (mem[p + 0x18u] == 1u
            && mem[rec + 0x1Bu] == mem[p + 0x1Bu]
            && (int32_t)(ay + ax) > 0xC000
            && mem[p + 0x36u] != 2u
            && (mem[p + 0x1Au] == 0u || mem[p + 0x1Au] == 1u
                || mem[p + 0x1Au] == 5u)
            && !way_taken(mem, t, p + 0x19u)) {
            /* The LAST passing slot wins: no distance is weighed
             * here, unlike the waypoint pickers. */
            avail = (int8_t)(avail - 1);
            pick = p;
        }
        i = (uint8_t)(i + 1u);
    }
    /* avail unchanged means nothing passed. On the board it
     * cannot start out unequal, being the count word's own low
     * byte, which is what keeps `pick` from being used at 0. */
    if ((int16_t)avail == count)
        return;
    if (count == 2 && avail == 0)
        pick = sis_paircmp(mem + t->slots + 0xE2u, mem + t->slots) != 0
                   ? t->slots + 0xE2u
                   : t->slots;

    /* $15794 recomputes sis_paircmp's answer into D0 here and the
     * next instruction overwrites D0, so it is omitted. */
    d = setup_u32(mem, pick + 0x0Cu) - setup_u32(mem, rec + 0x0Cu);
    if ((int32_t)d < 0)
        d = (uint32_t)(0u - d);
    dx = (uint16_t)((int32_t)d >> 12);
    d = setup_u32(mem, pick + 0x10u) - setup_u32(mem, rec + 0x10u);
    if ((int32_t)d < 0)
        d = (uint32_t)(0u - d);
    dy = (uint16_t)((int32_t)d >> 12);
    /* Octagonal again, but NOT octdist's scale: these deltas are
     * shifted right 12 and scored max + 3*(min>>3), where $14DEC
     * shifts right 19, scales by 16 and scores 16*max + 6*min. */
    if (dx > dy)
        score = (int32_t)(((uint32_t)dy >> 3) * 3u + dx);
    else
        score = (int32_t)(((uint32_t)dx >> 3) * 3u + dy);
    setup_put16(mem, rec + 0x56u,
                (uint16_t)(int16_t)(int8_t)mem[pick + 0x19u]);
    if (score > 0x180 && score < 0x280) {
        mem[rec + 0x1Au] = 1u;
        sis_seqstep((struct sis_actor_rec *)(mem + rec));
    }
}

/* The target +0x56 names, through the $1EFF6 pointer table. */
static uint32_t foe_target(const uint8_t *mem, uint32_t slot,
                           const struct sis_foestep *t)
{
    uint32_t i = (uint32_t)(int32_t)(int16_t)setup_u16(mem, slot + 0x56u);

    return setup_u32(mem, t->eff6 + (i << 2));
}

/* Modes 0 and 3: walk the waypoint list. The first test is
 * against the list HEAD and resets the whole sequence; the
 * second is against the CURRENT entry and only advances. Both
 * advance the same way and both clear a mode of 3. */
static void foe_walk(uint8_t *mem, uint32_t slot,
                     const struct sis_foestep *t)
{
    int16_t tx = (int16_t)((int32_t)setup_u32(mem, slot + 0x0Cu) >> 19);
    int16_t ty = (int16_t)((int32_t)setup_u32(mem, slot + 0x10u) >> 19);
    uint32_t head = setup_u32(mem, slot + 0x4Eu);
    uint32_t cur = setup_u32(mem, slot + 0x4Au);
    uint32_t next = head
                    + ((uint32_t)(int32_t)(int8_t)mem[cur + 2u] << 2);

    if ((int16_t)(int8_t)mem[head] == tx
        && (int16_t)(int8_t)mem[head + 1u] == ty
        && setup_u32(mem, slot + 0x5Cu) != 0x00020C18u) {
        if (mem[slot + 0x1Au] == 3u)
            mem[slot + 0x1Au] = 0;
        setup_put32(mem, slot + 0x5Cu, 0x00020C18u);
        setup_put32(mem, slot + 4u, 0);
        setup_put32(mem, slot, 0);
        mem[slot + 0x26u] = 1;
        setup_put32(mem, slot + 0x58u, setup_u32(mem, slot + 0x5Cu));
        mem[slot + 0x24u] = 0;
        mem[slot + 0x25u] = 2;
        setup_put32(mem, slot + 0x4Au, next);
    } else if ((int16_t)(int8_t)mem[cur] == tx
               && (int16_t)(int8_t)mem[cur + 1u] == ty) {
        if (mem[slot + 0x1Au] == 3u)
            mem[slot + 0x1Au] = 0;
        setup_put32(mem, slot + 0x4Au, next);
        sis_seqstep((struct sis_actor_rec *)(mem + slot));
    } else {
        sis_seqstep((struct sis_actor_rec *)(mem + slot));
    }
    if (mem[slot + 0x1Au] == 0u) {
        struct sis_foetarget tg;

        tg.mem = mem;
        tg.rec = slot;
        tg.slots = t->slots;
        tg.count = t->count;
        tg.avail = t->avail;
        tg.foes = t->foes;
        sis_foetarget(&tg);
    }
}

/* Mode 1: chase the target named by +0x56. */
static void foe_chase(uint8_t *mem, uint32_t slot,
                      const struct sis_foestep *t)
{
    uint32_t tgt = foe_target(mem, slot, t);
    uint32_t dx = setup_u32(mem, tgt + 0x0Cu) - setup_u32(mem, slot + 0x0Cu);
    uint32_t dy = setup_u32(mem, tgt + 0x10u) - setup_u32(mem, slot + 0x10u);
    uint32_t a = dx;
    int16_t m1;
    int16_t m2;

    if ((int32_t)a < 0)
        a = (uint32_t)(0u - a);
    m1 = (int16_t)((int32_t)a >> 12);
    a = dy;
    if ((int32_t)a < 0)
        a = (uint32_t)(0u - a);
    m2 = (int16_t)((int32_t)a >> 12);
    if (m1 > 0x100 || m2 > 0x100) {
        mem[slot + 0x1Au] = 6;
    } else {
        /* Signed here, where sis_foetarget's compare and shift
         * are unsigned. The ROM scores this in 16 bits, but both
         * axes are already gated to $100 above, so the widest
         * reachable score is 352 and the int form cannot differ
         * from the word one. */
        int sc = m1 > m2 ? (m2 >> 3) * 3 + m1 : (m1 >> 3) * 3 + m2;

        if (sc < 0x70) {
            setup_put32(mem, tgt + 0x0Cu, setup_u32(mem, slot + 0x0Cu));
            setup_put32(mem, tgt + 0x10u, setup_u32(mem, slot + 0x10u));
            mem[tgt + 0x1Au] = 7;
            mem[slot + 0x1Au] = 5;
            sis_sound(t->sdis, t->slatch, 0x33);
        } else {
            if (sc < 0xC0) {
                /* $153BE and $153C4 are the same `divs.w` $14B32 is,
                 * so the same helper: it keeps __divsi3 out of the
                 * window, which `make audit` is what caught, and it
                 * carries the instruction's overflow rule. `sc` is
                 * bounded to $70..$BF by the two tests above, so the
                 * narrowing cast cannot lose anything. */
                int16_t qx = divs_w((int32_t)dx, (int16_t)sc);
                int16_t qy = divs_w((int32_t)dy, (int16_t)sc);

                setup_put32(mem, tgt,
                            (uint32_t)(((int32_t)(0x400 * qx)) >> 4));
                setup_put32(mem, tgt + 4u,
                            (uint32_t)(((int32_t)(0x400 * qy)) >> 4));
            }
            mem[slot + 0x1Au] = 6;
        }
    }
    sis_seqstep((struct sis_actor_rec *)(mem + slot));
}

/* Mode 2: fold velocity, take the step, and keep it only when
 * the ground under the slot did not change.
 *
 * NO CONTEXT LEFT. `t` carried exactly one thing by the end - the
 * publish cells sis_1bb08 names itself now - so the arm reaches
 * everything it touches through the record. */
static void foe_step(uint8_t *mem, uint32_t slot)
{
    /* THERE IS NOTHING LEFT TO DECLINE. This stood behind
     * `if (t->d != NULL)` with an else that counted the decline,
     * because reaching $25E7C meant wiring a whole struct sis_121b8 -
     * thirty-three fields for the one that carried $1EEF8. The
     * routine reaches the curve itself now, so the guard, the counter
     * and the pointer are all gone, and with them the bug the decline
     * caused: $14E92's catch scan copies the marble's velocity into a
     * foe and sets mode 2, so a declined fold left the foe carrying
     * undamped marble velocity and Marble Munchers flew. */
    sis_25e7c((struct sis_rec_head *)(mem + slot), 2);
    if (setup_u32(mem, slot) == 0 && setup_u32(mem, slot + 4u) == 0) {
        mem[slot + 0x1Au] = 4;
    } else {
        uint32_t x = setup_u32(mem, slot + 0x0Cu);
        uint32_t y = setup_u32(mem, slot + 0x10u);
        uint32_t z = setup_u32(mem, slot + 0x14u);
        int32_t g;

        setup_put32(mem, slot + 0x0Cu, x + setup_u32(mem, slot));
        setup_put32(mem, slot + 0x10u, y + setup_u32(mem, slot + 4u));
        sis_1bb08(&((const struct sis_actor_rec *)(mem + slot))->h);
        g = sis_rground(1);
        setup_put32(mem, slot + 0x14u, (uint32_t)g);
        if ((int32_t)z != g) {
            mem[slot + 0x1Au] = (uint8_t)((int32_t)z > g ? 4 : 1);
            setup_put32(mem, slot + 0x0Cu, x);
            setup_put32(mem, slot + 0x10u, y);
            setup_put32(mem, slot + 0x14u, z);
        }
    }
    sis_seqstep((struct sis_actor_rec *)(mem + slot));
}

/* Modes 5 and 6: snap to the $40000 grid, and from 5 only, run
 * the death jingle and respawn the target before re-aiming. */
static void foe_snap(uint8_t *mem, uint32_t slot,
                     const struct sis_foestep *t)
{
    setup_put32(mem, slot + 0x0Cu,
                (setup_u32(mem, slot + 0x0Cu) & 0xFFF80000u) + 0x40000u);
    setup_put32(mem, slot + 0x10u,
                (setup_u32(mem, slot + 0x10u) & 0xFFF80000u) + 0x40000u);
    if (mem[slot + 0x1Au] == 5u) {
        uint32_t tgt = foe_target(mem, slot, t);

        sis_diesound();
        mem[tgt + 0x57u] = 0x65;
        sis_rspawn((struct sis_player_rec *)(mem + tgt), 4, t->rsp);
    }
    mem[slot + 0x1Au] = 3;
    sis_waynear(mem + slot, mem, t->none);
    sis_seqstep((struct sis_actor_rec *)(mem + slot));
}

void sis_foestep(uint32_t slot, const struct sis_foestep *t)
{
    uint8_t *mem = t->mem;
    int mode = (int)(int8_t)mem[slot + 0x1Au];

    if (mode < 0 || mode > 6)
        return;
    switch (mode) {
    case 0:
    case 3:
        foe_walk(mem, slot, t);
        break;
    case 1:
        foe_chase(mem, slot, t);
        break;
    case 2:
        foe_step(mem, slot);
        break;
    case 4:
        mem[slot + 0x1Au] = 1;
        sis_seqstep((struct sis_actor_rec *)(mem + slot));
        break;
    default:
        foe_snap(mem, slot, t);
        break;
    }
}

/* The chase half of sis_foetick: aim at the target, take the
 * step, and put the position back when the ground changed. */
static void foe_ground(uint32_t slot, const struct sis_foetick *t)
{
    const struct sis_foestep *s = t->step;
    uint8_t *mem = s->mem;
    int32_t g;
    int32_t b;
    uint32_t tgt;

    sis_1bb08(&((const struct sis_actor_rec *)(mem + slot))->h);
    g = sis_rground(1);
    /* The ROM indexes with the WORD, so the table offset is the
     * low half of the counter less 6. */
    b = (int32_t)(int8_t)mem[t->tab
                            + (uint32_t)(uint16_t)(int16_t)(
                                  (int32_t)act_chase_s(mem, slot) - 6)];
    act_set_ground(mem, slot, (uint32_t)(b << 16) + (uint32_t)g);
    tgt = foe_target(mem, slot, s);
    if (mem[tgt + 0x18u] == 1u
        && act_spawn_attr(mem, slot) == mem[tgt + 0x1Bu]
        && mem[tgt + 0x36u] == 0u
        && g == (int32_t)setup_u32(mem, tgt + 0x14u)
        && (mem[tgt + 0x1Au] == 0u || mem[tgt + 0x1Au] == 1u
            || mem[tgt + 0x1Au] == 5u || mem[tgt + 0x1Au] == 7u)) {
        uint32_t dx = setup_u32(mem, tgt + 0x0Cu) - act_pos_x(mem, slot);
        uint32_t dy = setup_u32(mem, tgt + 0x10u) - act_pos_y(mem, slot);
        uint32_t a = dx;
        uint16_t m1;
        uint16_t m2;
        uint16_t sc;
        int16_t qx;
        int16_t qy;
        int32_t vx;
        int32_t vy;

        act_set_vel_x(mem, slot, (uint32_t)((int32_t)dx >> 4));
        act_set_vel_y(mem, slot, (uint32_t)((int32_t)dy >> 4));
        if ((int32_t)a < 0)
            a = (uint32_t)(0u - a);
        m1 = (uint16_t)((int32_t)a >> 12);
        a = dy;
        if ((int32_t)a < 0)
            a = (uint32_t)(0u - a);
        m2 = (uint16_t)((int32_t)a >> 12);
        /* Word ops here, where sis_foetarget's are long. */
        sc = m1 > m2 ? (uint16_t)(m1 + (uint16_t)((m2 >> 3) * 3u))
                     : (uint16_t)(m2 + (uint16_t)((m1 >> 3) * 3u));
        if (sc == 0u) {
            qx = 0;
            qy = 0;
        } else {
            qx = divs_w((int32_t)dx, (int16_t)sc);
            qy = divs_w((int32_t)dy, (int16_t)sc);
        }
        vx = (int32_t)(0x800 * qx) >> 4;
        vy = (int32_t)(0x800 * qy) >> 4;
        act_set_vel_x(mem, slot,
                    act_vel_x(mem, slot)
                        + (uint32_t)((vx - (int32_t)act_vel_x(mem, slot))
                                     >> 5));
        act_set_vel_y(mem, slot,
                    act_vel_y(mem, slot)
                        + (uint32_t)((vy
                                      - (int32_t)act_vel_y(mem, slot))
                                     >> 5));
    } else {
        act_set_vel_x(mem, slot, 0);
        act_set_vel_y(mem, slot, 0);
    }
    setup_put32(mem, t->savex, act_pos_x(mem, slot));
    setup_put32(mem, t->savey, act_pos_y(mem, slot));
    act_set_pos_x(mem, slot, act_pos_x(mem, slot) + act_vel_x(mem, slot));
    act_set_pos_y(mem, slot, act_pos_y(mem, slot) + act_vel_y(mem, slot));
    sis_1bb08(&((const struct sis_actor_rec *)(mem + slot))->h);
    if (g != sis_rground(1)) {
        act_set_pos_x(mem, slot, setup_u32(mem, t->savex));
        act_set_pos_y(mem, slot, setup_u32(mem, t->savey));
    }
}

/* THE TEST COMES BEFORE THE CONTEXT, because every call the row
 * measured leaves by it: all 60 of them, the row having warmed up in
 * level 1. NOT because attract lacks live records - attract's level 2
 * demo runs three of the four, measured on the genuine ROM at frame
 * 2700. $1496A loads the slot and $1496E tests its +$18 at once,
 * where this port used to chase `t->step` and then `s->mem` first -
 * two dereferences the ROM does not make. Worth 30 cycles, 2.72x to
 * 2.51x, and the lazy read is the $1706C shape.
 *
 * THE REST OF THE GAP IS THE PROLOGUE and it did not come out. GCC
 * saves what the whole routine needs even on a path that returns at
 * once, which is why the ROM's 143 cycles meet 359 of ours. Splitting
 * the body into its own static was MEASURED and dropped: at -Os GCC
 * inlined it straight back and the count did not move one cycle, and
 * cpuops.h's rule is to drop a structure that reads like it is doing
 * something when it is not. A `noinline` would force it, at the cost
 * of a real call on the live path - which attract never takes but a
 * played game does, so that trade wants a measurement in a game
 * rather than in attract. */
void sis_foetick(uint32_t slot, const struct sis_foetick *t)
{
    const struct sis_foestep *s;
    uint8_t *mem;
    uint8_t mode;

    if (at_b(slot + SIS_REC_AT(status)) == 0u)
        return;
    s = t->step;
    mem = s->mem;
    act_set_counter(mem, slot, (uint8_t)(act_counter(mem, slot) + 1u));
    if ((int8_t)act_limit(mem, slot) > (int8_t)act_counter(mem, slot)) {
        if (act_mode(mem, slot) == 2u)
            sis_foestep(slot, s);
    } else {
        uint32_t nxt = act_seq_cur(mem, slot)
                       + ((uint32_t)(int32_t)act_step_s(mem, slot) << 2);

        act_set_counter(mem, slot, 0);
        act_set_seq_cur(mem, slot, nxt);
        if (setup_u32(mem, nxt) == 0xFFFFFFFFu
            || act_seq_head(mem, slot) == nxt) {
            act_set_seq_cur(mem, slot, act_seq_head(mem, slot));
            if (act_step_s(mem, slot) > 0
                && (act_mode(mem, slot) == 0u || act_mode(mem, slot) == 3u)) {
                act_set_pos_x(mem, slot,
                              act_pos_x(mem, slot) + act_vel_x(mem, slot));
                act_set_pos_y(mem, slot,
                              act_pos_y(mem, slot) + act_vel_y(mem, slot));
            }
            sis_foestep(slot, s);
        } else if (act_mode(mem, slot) == 2u) {
            sis_foestep(slot, s);
        }
    }
    mode = act_mode(mem, slot);
    if (mode == 1u || mode == 5u || mode == 6u) {
        if (act_chase_s(mem, slot) > 5 && act_chase_s(mem, slot) < 0x26)
            foe_ground(slot, t);
        act_set_chase(mem, slot, (uint8_t)(act_chase(mem, slot) + 1u));
    }
    sis_150d0(mem, slot, t->pack);
}

/* THE ACID POOL'S TICK, on the record records.h now names in full. Its
 * four previously-unnamed cells are the actor record's counter/limit
 * pair at +$24 and +$25, and the animation cursor/head at +$3A and
 * +$3E that docs/record-format.md's divergence table had already placed
 * for type $0E without anything naming them.
 *
 * NO `mem`: this routine's own reads are all through the record, and
 * sis_1778e takes no base any more either. What is left in the context
 * is sis_acidmove's own - a base and two cells - and that is the whole
 * reason the shim still has to push a pointer. The wrapper is 77 cycles
 * on a routine the ROM does in 69; collapsing it needs sis_acidmove's
 * context to go, which is its own change. */
/* -O2 EARNS ITS PLACE, measured: 233 cycles without it and 219 with,
 * against the ROM's 69. */
__attribute__((optimize("O2")))
void sis_1725a(struct sis_acid_rec *rec)
{
    if (rec->h.status == 0u)
        return;
    rec->counter = (uint8_t)(rec->counter + 1u);
    if ((int8_t)rec->limit <= (int8_t)rec->counter) {
        uint32_t s;

        rec->counter = 0;
        /* The clamp rewrites the limit the compare just used. */
        if ((int8_t)rec->limit > 2)
            rec->limit = 1;
        s = rd_be32(rec->seq_cur) + 4u;
        wr_be32(rec->seq_cur, s);
        if (at_u32(s) == 0xFFFFFFFFu) {
            /* THE FIELD-BY-FIELD COPY IS GONE WITH THE CONTEXT. It read
             * "FIELD BY FIELD, NOT `mv = t->move`. The struct copy
             * lowered to a memcpy call once the record became typed,
             * and the freestanding link has no libc to resolve it."
             * That was the right fix for a copy that had to happen;
             * the better one was for the thing being copied to stop
             * existing, which is what sis_acidmove taking a record
             * did. */
            wr_be32(rec->seq_cur, rd_be32(rec->seq_head));
            wr_be32(rec->h.pos_x,
                    rd_be32(rec->h.pos_x) + rd_be32(rec->h.vel_x));
            wr_be32(rec->h.pos_y,
                    rd_be32(rec->h.pos_y) + rd_be32(rec->h.vel_y));
            sis_acidmove(rec);
        }
    }
    sis_1778e(&rec->h);
}

void sis_foeall(uint32_t foes, const struct sis_foetick *t)
{
    int i;

    for (i = 0; i < 4; i++)
        sis_foetick(foes + (uint32_t)i * 0x60u, t);
}

/* One wave record's own step. Returns the group it fired in,
 * or -1 when it did not fire. */
/* The 36 row records and the byte that arms their walk. The base is
 * inside sis_cells at +$BB4, which is the offset that note already
 * gives for them, and 36 x $10 from there ends exactly at the type
 * 7/8/9 array. $400760 has no map cell of its own. */
#define SIS_ROW_ADDR (SIS_CELLS_ADDR + 0xBB4u)
#define SIS_ROW_ARM_ADDR 0x400760u

/* TYPED ON THE ROW RECORD, and `mem` is only still here for
 * sis_unqueue, which is its own port with its own base. Every cell this
 * reaches through the record is now a field, and the two tables it
 * resolves an id through are the context's. */
/* `mem` IS GONE, and the compiler proved it was never needed: once
 * sis_unqueue stopped taking a base, -Wunused-parameter flagged this
 * immediately. The note about a forwarding handle was exactly right. */
static int wave_rec(struct sis_row_rec *r, int i,
                    const struct sis_1844a *t)
{
    int16_t w = (int16_t)rd_be16(r->timer);
    int fired = -1;

    if (w < 0) {
        if (w == -1) {
            uint32_t s = rd_be32(r->seq_cur) + 4u;

            wr_be32(r->seq_cur, s);
            /* The sequence is in ROM - seq0 is $21342 - so the
             * terminator read is absolute. */
            if (at_u32(s) == 0xFFFFFFFFu) {
                int id = (int)(int16_t)(int8_t)r->id;

                (void)sis_unqueue(0x29, id);
                /* Under $18 the id indexes the ROM table; at $18
                 * and over it indexes the pointed-to one, LESS
                 * $18, which is the easy bias to drop. */
                if ((int8_t)r->id < 0x18)
                    wr_be16(r->timer,
                            at_u16(t->idtab + (uint32_t)(id * 2)));
                else
                    wr_be16(r->timer,
                            at_u16(at_u32(t->ptr764)
                                   + (uint32_t)((id - 0x18) * 2)));
            }
        }
    } else {
        w = (int16_t)(w - 1);
        wr_be16(r->timer, (uint16_t)w);
        if (w <= 0) {
            wr_be32(r->seq_cur, t->seq0);
            wr_be16(r->timer, 0xFFFFu);
            sis_spawnrec(0x29, (int)(int16_t)(int8_t)r->id, t->spawn);
            fired = i < 0x0C ? 0 : (i < 0x18 ? 1 : 2);
            sis_18972(r);
        }
    }
    /* And again, because firing just made this true. */
    if ((int16_t)rd_be16(r->timer) == -1)
        sis_18972(r);
    return fired;
}

/* The three characters a remainder spells, or three spaces. Takes the
 * buffer ADDRESS rather than a base and an offset: its one caller
 * reaches that buffer through a pointer the descriptor holds, which is
 * an address either way, and passing SIS_AT(0) as a base to keep the
 * old shape is exactly the thing that is not done here. */
static void banner_frac(uint32_t buf, int16_t rem)
{
    static const char tab[5][4] = {
        { 3, '1', '/', '4' }, { 4, '1', '/', '3' },
        { 6, '1', '/', '2' }, { 8, '2', '/', '3' },
        { 9, '3', '/', '4' },
    };
    int k;

    for (k = 0; k < 5; k++) {
        if (rem == (int16_t)tab[k][0]) {
            at_putb(buf, (uint8_t)tab[k][1]);
            at_putb(buf + 1u, (uint8_t)tab[k][2]);
            at_putb(buf + 2u, (uint8_t)tab[k][3]);
            at_putb(buf + 3u, 0);
            return;
        }
    }
    at_putb(buf, 0x20);
    at_putb(buf + 1u, 0x20);
    at_putb(buf + 2u, 0x20);
    at_putb(buf + 3u, 0);
}

void sis_28fde(const struct sis_textblit *t, int16_t x,
               int16_t y)
{
    sis_28f62(t, x, y, 0x3400);
}

/* .text.setup: chunk B filled up when the two particle
 * routines landed, so sys1.ld deals them to region B1 with the
 * other overflow. Both are leaves, so nothing follows them
 * across the region boundary. */
SIS_PLACE(".text.setup")
int sis_13d38(uint32_t rec, const struct sis_13d38 *t)
{
    uint8_t *mem = t->mem;
    int16_t phase = (int16_t)(0x20 - (int16_t)(int8_t)mem[rec + 0x57u]);
    uint32_t slot;
    int32_t dst;
    int16_t dx;
    int16_t dy;
    int16_t mx;
    int16_t my;
    int16_t hx;
    int16_t hy;
    int16_t la;
    int16_t lb;
    int16_t lc;
    int16_t ld;
    int32_t pos;
    uint32_t off;
    int idx = 0;
    int i;

    mem[rec + 0x57u] = (uint8_t)(mem[rec + 0x57u] - 1u);
    slot = setup_u32(mem, t->ptrs
                          + (uint32_t)((int32_t)(int8_t)mem[rec + 0x58u] * 4));
    dst = (int32_t)setup_u32(mem, slot + 0x4Eu);
    dx = (int16_t)(dst >> 16);
    dy = (int16_t)dst;
    pos = (int32_t)setup_u32(mem, rec + 0x1Eu);
    hx = (int16_t)(pos >> 16);
    hy = (int16_t)pos;
    if (mem[slot + 0x1Fu] == 0x0Du) {
        dx = (int16_t)(dx - 5);
        dy = (int16_t)(dy + 5);
        mx = (int16_t)(dx - 0x1C);
    } else {
        dx = (int16_t)(dx + 3);
        dy = (int16_t)(dy + 5);
        mx = (int16_t)(dx + 0x1C);
    }
    my = (int16_t)(dy - 0x0E);
    la = (int16_t)(mx - hx);
    lb = (int16_t)(my - hy);
    lc = (int16_t)(dx - mx);
    ld = (int16_t)(dy - my);
    for (i = 0; i < 4; i++) {
        setup_put16(mem, rec + 0x38u + (uint32_t)(i * 6), 0);
        setup_put16(mem, rec + 0xA4u + (uint32_t)(i * 6), 0);
    }
    off = t->offs;
    for (i = 0; i < 8; i++) {
        int16_t d1 = (int16_t)(phase - (int16_t)(i * 2));
        int16_t px;
        int16_t py;
        int place = 1;

        if (d1 < 0) {
            px = hx;
            py = hy;
        } else if (d1 >= 8) {
            place = 0;
            px = 0;
            py = 0;
        } else if (d1 < 4) {
            px = (int16_t)((int16_t)(((int32_t)d1 * la) >> 2) + hx);
            py = (int16_t)((int16_t)(((int32_t)d1 * lb) >> 2) + hy);
        } else {
            int16_t e = (int16_t)(d1 - 4);

            px = (int16_t)((int16_t)(((int32_t)e * lc) >> 2) + mx);
            py = (int16_t)((int16_t)(((int32_t)e * ld) >> 2) + my);
        }
        if (place) {
            uint32_t at = idx < 4
                              ? rec + 0xA4u + (uint32_t)(idx * 6)
                              : rec + 0x38u + (uint32_t)((idx - 4) * 6);

            setup_put16(mem, at, (uint16_t)(0x10B + i));
            setup_put16(mem, at + 2u,
                        (uint16_t)(int16_t)((int16_t)(int8_t)mem[off] + px));
            setup_put16(mem, at + 4u,
                        (uint16_t)(int16_t)((int16_t)(int8_t)mem[off + 1u]
                                            + py));
            idx++;
        }
        /* The table advances whether or not the particle was
         * placed. */
        off += 2u;
    }
    mem[rec + 0x1Cu] = 1;
    return mem[rec + 0x57u] == 0u ? 1 : 0;
}

/* One sine-table word, negated the way the ROM negates it: ext
 * to a long, NEG.L, then keep the word, so $8000 answers
 * itself. */
static int16_t ring_neg(uint32_t at)
{
    return (int16_t)(-(int32_t)at_s16(at));
}

/* The quadrant fold. `c` and `s` are the two table reads the
 * step needs, which quadrant decides the sign and order of.
 * The table is read at its own address - the `mem` these two
 * carried went with sis_13ade's. */
static void ring_fold(uint32_t tab, int16_t d3, int16_t *c, int16_t *s)
{
    if (d3 <= 0x64) {
        *c = at_s16(tab + (uint32_t)(d3 * 2));
        *s = at_s16(tab + (uint32_t)((0x64 - d3) * 2));
    } else if (d3 < 0xC9) {
        *c = ring_neg(tab + (uint32_t)((0xC8 - d3) * 2));
        *s = at_s16(tab + (uint32_t)((d3 - 0x64) * 2));
    } else if (d3 <= 0x12D) {
        *c = ring_neg(tab + (uint32_t)((d3 - 0xC9) * 2));
        *s = ring_neg(tab + (uint32_t)((0x12D - d3) * 2));
    } else {
        *c = at_s16(tab + (uint32_t)((0x191 - d3) * 2));
        *s = ring_neg(tab + (uint32_t)((d3 - 0x12D) * 2));
    }
}

SIS_PLACE(".text.setup")
void sis_1815a(struct sis_player_rec *slot, const struct sis_1815a *t)
{
    uint8_t *mem = t->mem;

    for (;;) {
        uint32_t a3 = setup_u32(mem, t->ptr);
        int32_t dx;
        int32_t dy;
        int32_t spd;
        uint16_t m1;
        uint16_t m2;
        uint16_t sc;
        int16_t qx;
        int16_t qy;
        int16_t k;

        if (mem[a3] == 0u)
            return;
        /* (tile << 19) less the position plus $40000, so a slot
         * on tile n sits at (n << 19) + $40000. */
        dx = (int32_t)((uint32_t)((int32_t)(int8_t)mem[a3] << 19)
                       - rd_be32(slot->h.pos_x) + 0x40000u);
        dy = (int32_t)((uint32_t)((int32_t)(int8_t)mem[a3 + 1u] << 19)
                       - rd_be32(slot->h.pos_y) + 0x40000u);
        spd = (int32_t)(int8_t)mem[a3 + 2u] << 16;
        m1 = mag12(dx);
        m2 = mag12(dy);
        if (m1 < 0x20u && m2 < 0x20u) {
            /* Arrived. Fire the sound unless the byte is
             * negative, step on, and go round again. */
            if ((int8_t)mem[a3 + 3u] >= 0) {
                uint32_t i = (uint32_t)(mem[a3 + 3u] * 4u);

                bios_stage_sound(t->snd, setup_u32(mem, t->sndtab + i),
                                 0x3400u, 0x5Au);
            }
            a3 += 4u;
            if (mem[a3] == 0u) {
                setup_put16(mem, t->timer, 1);
                /* A BYTE, terminating the cursor in place: $181D0
                 * writes $FF over def_cur's first byte rather than
                 * clearing the long. */
                slot->def_cur[0] = 0xFF;
            }
            setup_put32(mem, t->ptr, a3);
            continue;
        }
        /* Chasing. The score is the usual octagonal one, in word
         * ops, and a short hop is given a fixed speed. */
        sc = m1 > m2 ? (uint16_t)(m1 + (uint16_t)((m2 >> 3) * 3u))
                     : (uint16_t)(m2 + (uint16_t)((m1 >> 3) * 3u));
        if (sc == 0u) {
            qx = 0;
            qy = 0;
        } else {
            /* $18242 and $18248 are `divs.w D1w,D0`, so this is
             * cpuops.h's divs_w and not C's `/`. Two reasons, and
             * only the first is visible without running anything:
             * `make audit` fails the libcall, since the 68010 has
             * the instruction. The second is the OVERFLOW - the
             * 68010 sets V and leaves the DESTINATION UNCHANGED
             * when the quotient will not fit in a word, so the
             * caller reads the dividend's low word where a
             * truncating divide hands it the quotient's. */
            qx = divs_w(dx, (int16_t)sc);
            qy = divs_w(dy, (int16_t)sc);
        }
        if (sc < 0x40u)
            spd = 0xC000;
        k = (int16_t)(spd >> 8);
        dx = ((int32_t)k * qx) >> 4;
        dy = ((int32_t)k * qy) >> 4;
        wr_be32(slot->h.vel_x,
                rd_be32(slot->h.vel_x)
                    + (uint32_t)((dx - (int32_t)rd_be32(slot->h.vel_x)) >> 3));
        wr_be32(slot->h.vel_y,
                rd_be32(slot->h.vel_y)
                    + (uint32_t)((dy - (int32_t)rd_be32(slot->h.vel_y)) >> 3));
        if (slot->support_state != 0u) {
            int32_t z = (int32_t)rd_be32(slot->h.unk_08) - 0x6000;

            if (z < -0x50000)
                z = -0x50000;
            wr_be32(slot->h.unk_08, (uint32_t)z);
        }
        sis_dampen(&slot->h);
        return;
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
    uint32_t a0 = at_u32(SIS_LVLREC_ADDR);
    int32_t d3;
    uint16_t ridx;
    uint32_t spot;
    uint16_t tile;
    int16_t h;

    if (lane >= (int16_t)at_u16(a0 + 0x18u))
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
            uint32_t base = at_u32(a0) + (uint32_t)tile;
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

/* One slot's respawn: everything $251DE does past its gate. */
SIS_PLACE(".text.setup")
static void respawn_slot(uint32_t slot, const struct sis_251de *t)
{
    uint8_t *mem = t->mem;
    int16_t left;

    sis_17934(mem, slot, t->land);
    setup_put32(mem, slot + 0x0Cu, setup_u32(mem, t->scrollx) << 16);
    setup_put32(mem, slot + 0x10u, setup_u32(mem, t->scrolly) << 16);
    setup_put16(mem, t->g698, 0xFFFFu);
    setup_put16(mem, t->g696, 0xFFFFu);
    sis_rbab2(&((const struct sis_player_rec *)(mem + slot))->h);
    setup_put32(mem, slot + 0x14u, (uint32_t)sis_rground(0));
    mem[slot + 0x1Bu] = mem[t->f472];
    setup_put32(mem, slot + 8u, 0);
    setup_put32(mem, slot + 4u, 0);
    setup_put32(mem, slot, 0);
    mem[slot + 0x57u] = 0;
    mem[slot + 0x56u] = 0;
    mem[slot + 0x36u] = 0;
    mem[slot + 0x58u] = 0;
    setup_put32(mem, slot + 0x26u, 0);
    setup_put32(mem, slot + 0x22u, 0);
    sis_rscroll((struct sis_scroll_rec *)(mem + slot), 0);

    /* Written back BEFORE it is tested, so the floor is a second
     * write and not a clamp on the first. */
    left = (int16_t)(setup_u16(mem, slot + 0x6Au) - 5u);
    setup_put16(mem, slot + 0x6Au, (uint16_t)left);
    if (left < 0) {
        setup_put16(mem, slot + 0x6Au, 1);
        mem[slot + 0x6Cu] = 0;
        mem[slot + 0x6Eu] = 0;
    }
    (void)sis_sound(t->snd_dis, t->snd_latch, 0x3C);
    setup_put32(mem, slot + 0x5Au, 0);
    mem[slot + 0x1Au] = 4;
    setup_put16(mem, slot + 0xD2u,
                (uint16_t)(setup_u16(mem, slot + 0xD2u) + 1u));
    mem[slot + 0x57u] = 0x65;
    sis_award((struct sis_player_rec *)(mem + slot), 0x0F);
}

/* The gate: past $EC off level 4, or below -8 on it. Not a
 * window - see the header. */
static int respawn_due(const uint8_t *mem, uint32_t slot,
                       const struct sis_251de *t)
{
    int16_t w = (int16_t)setup_u16(mem, slot + 0x20u);
    int16_t lvl = (int16_t)setup_u16(mem, t->level);

    if (w > 0xEC && lvl != 4)
        return 1;
    if (w < -8 && lvl == 4)
        return 1;
    return 0;
}

SIS_PLACE(".text.setup")
void sis_251de(const struct sis_251de *t)
{
    uint8_t *mem = t->mem;
    uint8_t idle = 0;
    uint8_t done = 0;
    uint8_t p = 0;

    sis_1bbaa();
    while ((int16_t)(int8_t)p != (int16_t)setup_u16(mem, t->nplay)) {
        uint32_t s = t->slots + (uint32_t)p * 0xE2u;

        if (mem[s + 0x18u] == 0u) {
            idle++;
        } else {
            if ((int16_t)setup_u16(mem, s + 0x6Au) > 0x190)
                sis_deadman();
            t->calls->tick_slot = s;
            ++t->calls->ticks;
            if (mem[s + 0x18u] == 2u) {
                idle++;
            } else if (mem[s + 0x18u] == 3u) {
                done++;
            } else if (setup_u16(mem, t->nplay) == 2u &&
                       respawn_due(mem, s, t) && mem[s + 0x36u] != 2u &&
                       (mem[s + 0x1Au] == 0u || mem[s + 0x1Au] == 1u ||
                        mem[s + 0x1Au] == 5u)) {
                if (t->land != NULL) {
                    respawn_slot(s, t);
                } else {
                    t->calls->resp_slot = s;
                    ++t->calls->declined;
                }
            }
        }
        p++;
    }

    /* Two paths, and the second needs BOTH tallies. */
    if ((int16_t)(int8_t)done == (int16_t)setup_u16(mem, t->nplay) ||
        (done != 0u &&
         (int32_t)(int8_t)idle ==
             (int32_t)(int16_t)setup_u16(mem, t->nplay) - 1)) {
        if (setup_u16(mem, t->state) != 1u)
            setup_put16(mem, t->state, 3);
    }
}


/* One tile toward a target: -1 above it, 1 below, 0 on it. */
static int16_t toward(int16_t pos, int16_t target)
{
    if (pos > target)
        return -1;
    if (pos < target)
        return 1;
    return 0;
}

SIS_PLACE(".text.setup")
void sis_176d2(uint32_t slot, const struct sis_176d2 *t)
{
    uint8_t *mem = t->mem;
    uint32_t e = t->tab
                 + (uint32_t)((int32_t)(int8_t)mem[slot + 0x58u] * 0x42);
    uint32_t rec = setup_u32(mem, setup_u32(mem, e + 0x3Au));
    int16_t ox = -2;
    int16_t oy = -2;
    int16_t ex = 0x0C;
    int16_t ey = 0x0C;
    int16_t cx;
    int16_t cy;
    int16_t px;
    int16_t py;

    if (rec != 0xFFFFFFFFu) {
        ox = (int16_t)(int8_t)mem[rec + 4u];
        oy = (int16_t)(int8_t)mem[rec + 5u];
        ex = (int16_t)(int8_t)mem[rec + 6u];
        ey = (int16_t)(int8_t)mem[rec + 7u];
    }
    cx = (int16_t)((int16_t)(ex >> 1) + ox
                   + (int16_t)setup_u16(mem, e + 0x0Cu));
    cy = (int16_t)((int16_t)(ey >> 1) + oy
                   + (int16_t)setup_u16(mem, e + 0x10u));
    px = (int16_t)setup_u16(mem, slot + 0x0Cu);
    py = (int16_t)setup_u16(mem, slot + 0x10u);
    setup_put32(mem, slot + 0x0Cu,
                (uint32_t)((int32_t)px + toward(px, cx)) << 16);
    setup_put32(mem, slot + 0x10u,
                (uint32_t)((int32_t)py + toward(py, cy)) << 16);
}

/* The mode bytes that steer: zero plus nine scattered ones. A
 * range would be wrong in both directions - $32 is one past the
 * top of the list and drops, and the list has a hole at $32
 * through $37. */
static int steers(uint8_t mode)
{
    switch (mode) {
    case 0x00:
    case 0x2D:
    case 0x2E:
    case 0x2F:
    case 0x30:
    case 0x31:
    case 0x38:
    case 0x39:
    case 0x3A:
    case 0x3B:
        return 1;
    default:
        return 0;
    }
}

SIS_PLACE(".text.setup")
void sis_17f66(struct sis_player_rec *slot, const struct sis_17f66 *t)
{
    int32_t vx;
    int32_t vy;

    if (slot->h.status == 2u || slot->h.status == 3u)
        return;
    if (at_u16(SIS_MASTER_ADDR) == 1u) {
        sis_1815a(slot, t->attract);
        return;
    }
    if (slot->support_state == 2u || !steers(slot->cls)) {
        /* Falling. The drop is the same one the chaser applies,
         * and the clamp is the floor of the whole game. */
        if (slot->support_state != 0u) {
            int32_t z = (int32_t)rd_be32(slot->h.unk_08) - 0x6000;

            if (z < -0x50000)
                z = -0x50000;
            wr_be32(slot->h.unk_08, (uint32_t)z);
        }
        sis_dampen(&slot->h);
        return;
    }
    if (at_u16(SIS_NSLOTS_ADDR) == 1u) {
        sis_180be();
    } else {
        SIS_AT(SIS_EFFORTPAIR_ADDR + 2u)[0] = slot->steer_y;
        SIS_AT(SIS_EFFORTPAIR_ADDR)[0] = slot->steer_x;
    }
    /* READ BACK FROM THE CELL, NOT FROM THE RECORD. $18018 and $18022
     * re-read sis_effortpair, which is the only way the two-player arm
     * above can feed this at all - sis_180be writes the cell and never
     * the record. */
    vx = (int32_t)(int16_t)(int8_t)SIS_AT(SIS_EFFORTPAIR_ADDR)[0] * 0x160;
    vy = -(int32_t)(int16_t)(int8_t)SIS_AT(SIS_EFFORTPAIR_ADDR + 2u)[0] * 0x160;
    if (slot->h.mode == 1u || slot->h.mode == 5u) {
        int16_t f = (int16_t)(0x1F - (int16_t)(int8_t)slot->drag);

        if (slot->h.mode == 5u && f < 4)
            f = 4;
        vx = (int32_t)(int16_t)(vx >> 8) * f * 8;
        vy = (int32_t)(int16_t)(vy >> 8) * f * 8;
    }
    wr_be32(slot->h.vel_x, rd_be32(slot->h.vel_x) + (uint32_t)vx);
    wr_be32(slot->h.vel_y, rd_be32(slot->h.vel_y) + (uint32_t)vy);
    sis_dampen(&slot->h);
}

SIS_PLACE(".text.setup")
int sis_1ace0(const struct sis_1ace0 *t)
{
    uint8_t *mem = t->mem;
    uint8_t sum = 0;
    int bank;
    int i;

    for (bank = 0; bank < 4; bank++) {
        uint32_t w = t->window + (uint32_t)bank * t->bankstep;

        /* $1ACF4: the pass asks for its bank before reading a byte
         * of it. diff_1ace0.rhai pins the shape - four selects, bank
         * counting 0 to 3, each returning past this call. */
        if (t->select != NULL)
            t->select(bank);

        /* Both bounds exclusive, and the gap at $7C through $E3
         * is skipped rather than summed. */
        for (i = 4; i < 0x7C; i++) {
            setup_put16(mem, t->watchdog, 0);
            sum = (uint8_t)(sum + mem[w + (uint32_t)i]);
        }
        for (i = 0xE4; i < 0x2000; i++) {
            setup_put16(mem, t->watchdog, 0);
            sum = (uint8_t)(sum + mem[w + (uint32_t)i]);
        }
    }
    return sum == 0xFBu ? 1 : 0;
}

/* One slot's effort: the absolute values of its two bytes,
 * summed in sixteen bits. */
static uint16_t effort(const uint8_t *mem, uint32_t slot)
{
    int16_t a = (int16_t)(int8_t)mem[slot + 0xC6u];
    int16_t b = (int16_t)(int8_t)mem[slot + 0xC7u];
    uint16_t x = a < 0 ? (uint16_t)(-(int32_t)a) : (uint16_t)a;
    uint16_t y = b < 0 ? (uint16_t)(-(int32_t)b) : (uint16_t)b;

    return (uint16_t)(x + y);
}

/* NO ARGUMENTS AT ALL, which is what the ROM has. $180BE reads nothing
 * off its frame: `movem.l {D3 D2},-(SP)` and then every address is an
 * immediate - $180C2 loads $400018 into A0, $180C8 loads $4000FA into
 * A1, and the two stores at $18132 and $1813A name $4006AA and
 * $4006A8 outright. The context held all four plus a base, so dropping
 * it leaves `void` in and `void` out and rom3_180be is a bare jmp with
 * nothing to marshal, like $121A6 and $1CABA.
 *
 * THE TWO SLOTS ARE THE PLAYER PAIR, $400018 and $400018+$E2, which is
 * the same identity sis_dampen tests - so the stride is the map's
 * rather than this routine's invention.
 *
 * IT ALSO RETIRES A NULL DEREFERENCE. Both callers passed `t->eff`,
 * and NOTHING on the board ever wired that field: board.c and
 * board_rsp.c have no `.eff =` at all, so any board arm reaching
 * either call site would have read four addresses off a null pointer.
 * There is no field left to leave unwired. */
void sis_180be(void)
{
    const uint8_t *s0 = SIS_AT(SIS_SLOTS_ADDR);
    const uint8_t *s1 = SIS_AT(SIS_SLOTS_ADDR + 0xE2u);
    /* Signed, and the LARGER wins: slot 1 only when slot 0 is
     * strictly less, so a tie keeps slot 0. */
    const uint8_t *win = (int16_t)effort(s0, 0) < (int16_t)effort(s1, 0)
                             ? s1
                             : s0;

    *SIS_AT(SIS_EFFORTPAIR_ADDR + 2u) = win[0xC6];
    *SIS_AT(SIS_EFFORTPAIR_ADDR) = win[0xC7];
}

/* NO `mem`, AND NO WAY TO MEASURE IT. The $1C61E row in routines.rhai
 * watches sis_table_lookup rather than rom3_1c61e, because $1C014 is
 * substituted and both of this routine's call sites are inside it - so
 * the shim is entered zero times and the table interpolation the game
 * actually runs is the OTHER port of this same routine. The row read
 * 1.41x before this change and 1.41x after, which was the measurement
 * saying nothing rather than the change costing nothing.
 *
 * THE DUPLICATE IS WHERE THE CYCLES WERE. That row later went to
 * 0.72x - 487 cycles to 247 - by narrowing sis_table_lookup's
 * subtract to a word so its multiply became muls.w instead of
 * __mulsi3. THIS routine already had the word subtract, which is the
 * clearest statement yet of what a duplicate costs: the two
 * spellings had drifted into different arithmetic, and the one the
 * game runs was the slower and the less faithful. They are the pair
 * UNTAGGED_OK records in tools/coverage.py. */
int32_t sis_1c61e(uint32_t tab, int16_t v)
{
    /* Logical on the way down, signed on the bias. */
    int16_t idx = (int16_t)(((uint16_t)v >> 10) - 0xCu);
    int16_t frac = (int16_t)(v & 0x3FF);
    /* One address for the pair, which is what the ROM does: the
     * next entry is this one plus two whether or not the index
     * went negative, because both are formed modulo 2^32. */
    const uint8_t *p = SIS_AT(tab + (uint32_t)((int32_t)idx * 2));
    int16_t base = (int16_t)rd_be16(p);
    int16_t next = (int16_t)rd_be16(p + 2);
    /* A word subtract, so a straddling pair wraps. */
    int16_t d = (int16_t)((uint16_t)next - (uint16_t)base);

    return (int32_t)(int16_t)((int16_t)(((int32_t)frac * d) >> 10) + base);
}

SIS_PLACE(".text.setup")
/* NO `mem` AND NO CONTEXT, which is what makes rom3_13ade one `jmp`.
 * It pushed a struct pointer beside the record for 77 cycles of
 * wrapper, and the struct held a base and two ROM tables that were
 * already named in the map - the sine table $1EDA2 that sis_orient
 * also reads, and the ring offsets $1EF32.
 *
 * THE RECORD IS A CURSOR, as the ROM keeps it in an address register:
 * nineteen of this routine's accesses are to it, and src/membus.h's
 * note is that an address recomputed per access is the indexed-mode
 * cost. Only the two tables are reached by address.
 *
 * NO CALLER IN THE PORT AT ALL - the shim and the host fixture are the
 * whole set - so the signature change touches nothing else.
 *
 * 5843 CYCLES TO 4851, 0.91x to 0.76x, and only 65 of that is the
 * wrapper: the body went 5766 to 4839 because nineteen record accesses
 * stopped recomputing their address and the two table reads became
 * absolute. The largest body gain any of these collapses has given,
 * and a hundred of it came from the clang-tidy fix below - hoisting
 * the stride into one `off` dropped a redundant multiply per row.
 *
 * TEETH: pointing the sine table at the ring offsets fails check-sub.
 * It fails the host test too, but READ WHY - both tables are zero in
 * that fixture, so there is no value to differ; what ASan catches is
 * the fold reading $C8 past a table placed too near the end of the
 * array. The live comparison is what checks the address. */
int sis_13ade(uint32_t rec)
{
    uint8_t *r = SIS_AT(rec);
    int16_t cnt = (int16_t)(int8_t)r[0x57];
    int16_t ang;
    int16_t d6;
    int16_t d3;
    int16_t hx;
    int16_t lx;
    int32_t pos;
    int idx = 0;
    int i;

    /* A request rather than a count. */
    if (cnt == 0x64 || cnt == 0x65 || cnt == 0x66) {
        r[0x57] = cnt == 0x64 ? 0x30u : (cnt == 0x65 ? 0x18u : 0x24u);
        wr_be16(r + 0x2E, 0);
    }
    cnt = (int16_t)(int8_t)r[0x57];
    r[0x57] = (uint8_t)(r[0x57] - 1u);
    /* Split rather than a ternary: the two arms have different
     * widths and the conditional would promote both. */
    if (r[0x1A] == 0x0Bu)
        ang = (int16_t)(0x24 - cnt);
    else
        ang = cnt;
    d6 = (int16_t)(ang >> 1);
    d3 = (int16_t)((int16_t)rd_be16(r + 0x2E) + 0x0A);
    if (d3 >= 0x192)
        d3 = (int16_t)(d3 - 0x192);
    wr_be16(r + 0x2E, (uint16_t)d3);
    pos = (int32_t)rd_be32(r + 0x1E);
    hx = (int16_t)(pos >> 16);
    lx = (int16_t)pos;
    for (i = 0; i < 4; i++) {
        /* THE STRIDE MULTIPLIES AT POINTER WIDTH. These became pointer
         * offsets when the record became a cursor, and a product in a
         * narrower type widened afterwards is what
         * bugprone-implicit-widening-of-multiplication-result catches.
         * size_t is 32 bits on the 68010, so this costs nothing there. */
        size_t off = (size_t)i * 6u;

        wr_be16(r + 0x38 + off, 0);
        wr_be16(r + 0xA4 + off, 0);
    }
    for (i = 0; i < 8; i++) {
        int16_t c;
        int16_t s;
        int16_t a1;
        int16_t d0;
        int16_t x;
        int16_t y;

        ring_fold(SIS_SINETAB_ADDR, d3, &c, &s);
        a1 = (int16_t)(((int32_t)d6 * c) >> 12);
        d0 = (int16_t)(((int32_t)d6 * s) >> 12);
        x = (int16_t)((int16_t)(int8_t)at_b(SIS_RINGOFFS_ADDR +
                                           (uint32_t)(i * 2))
                      + (int16_t)(d0 + hx - a1));
        y = (int16_t)((int16_t)(int8_t)at_b(SIS_RINGOFFS_ADDR +
                                           (uint32_t)(i * 2 + 1))
                      + (int16_t)(ang + lx
                                  - (int16_t)(((int32_t)d0 + a1) >> 1)));
        if (x > -8 && x < 0x120 && y > -8 && y < 0xF0) {
            /* Crossed: the first four go to the SECOND array. */
            size_t at_off = idx < 4
                                ? 0xA4u + (size_t)idx * 6u
                                : 0x38u + (size_t)(idx - 4) * 6u;
            uint8_t *at = r + at_off;

            wr_be16(at, (uint16_t)(0x10B + i));
            wr_be16(at + 2, (uint16_t)x);
            wr_be16(at + 4, (uint16_t)y);
            idx++;
        }
        d3 = (int16_t)(d3 + 0x32);
        if (d3 >= 0x192)
            d3 = (int16_t)(d3 - 0x192);
    }
    r[0x1C] = 1;
    return r[0x57] == 0u ? 1 : 0;
}

void sis_28e00(const struct sis_28e00 *t, uint32_t a, int16_t b,
               int16_t x, int16_t y)
{
    t->svc->a = a;
    t->svc->b = setup_u32(t->mem, t->cell);
    t->svc->c = (uint32_t)(int32_t)b;
    ++t->svc->n;
    sis_28fde(t->tb, x, y);
}

/* $28232's eight addresses, each read off the routine's own
 * instructions. Only the fraction word has a map cell, under another
 * name - sis_snd_timer - and the two readings CORROBORATE rather than
 * collide: that note has $288F8 thresholding it at 24 and 12 to pick a
 * sound id, and this divides it by 12 to render N and N-twelfths. One
 * cell counted in twelfths, read by both. Which makes "timer" the part
 * that is not established; see the map's note. */
#define SIS_BANNER_SETUP_ADDR 0x400392u  /* $2824A cmp.w */
#define SIS_BANNER_IDX_ADDR 0x4003DEu    /* $2823C into A4 */
#define SIS_BANNER_FRAC_ADDR 0x4003EAu   /* $282CE, divs.w #12 */
#define SIS_BANNER_DESC_ADDR 0x400428u   /* $28242 into A3 */
#define SIS_BANNER_TAB0_ADDR 0x23C04u    /* $2826C into A0 */
#define SIS_BANNER_TAB1_ADDR 0x23C18u    /* $28290 into A0 */
#define SIS_BANNER_STR0_ADDR 0x228CAu    /* $282AE pea */
#define SIS_BANNER_STR1_ADDR 0x228D6u    /* $282C6 pea */

/* NO `mem` AND NO CELLS. All eight addresses are ROM immediates, read
 * off $28232 itself rather than inherited: $2823C loads $4003DE into
 * A4, $28242 loads $400428 into A3, $2824A compares $400392, $2826C and
 * $28290 load the two tables, $282AE and $282C6 push the two strings,
 * and $282CE reads $4003EA. What is left in the context is the blit
 * witness, which is ours and not an address at all. */
/* -O2 EARNS ITS PLACE, measured against the ROM's 18503 cycles: 9665 at
 * the file's -Os and 8931 with it, so 0.52x becomes 0.48x. Both are
 * comfortably under Atari, which is what a routine that spends its time
 * in four BIOS blits looks like - the win is in the arithmetic around
 * them, not the blits. */
__attribute__((optimize("O2")))
void sis_28232(const struct sis_28232 *t)
{
    struct sis_textblit tb;
    int16_t base = at_u16(SIS_BANNER_SETUP_ADDR) == 2u
                       ? (int16_t)0x2000
                       : (int16_t)0;
    int16_t v = (int16_t)at_u16(SIS_BANNER_IDX_ADDR);
    /* The scale is a WORD shift, so the index wraps in 16 bits
     * rather than growing. */
    uint32_t off = (uint32_t)(uint16_t)(int16_t)((int16_t)(v + 1) * 4);
    int16_t attr = (int16_t)(0x3400 - base);
    int16_t n;
    int16_t rem;
    uint32_t buf;

    /* TWO DESCRIPTORS, ONE PER CALL, and the board is what established
     * it. The ROM writes $40041C with $21/$1C and $400428 with $23/$1C
     * - which are sis_28e3c's own (0x21, 0x1C) arguments and
     * sis_28f62's (0x23, 0x1C). They are consecutive twelve-byte
     * entries in one array, and $400428 is also the record whose +2
     * holds the fraction buffer.
     *
     * The port shared ONE `tb` across both calls, so whichever address
     * it held, one of the two descriptors went unwritten: with $400428
     * the ROM's $40041C and $4006D0 writes were missing entirely, and
     * with $40041C the second call overwrote the first's $21 with its
     * own $23 and $400428 stayed untouched. `tb.desc` moves between
     * the calls instead. */
    tb.desc = SIS_TEXTDESC_ADDR;
    tb.stage = t->stage;
    if (base == 0)
        bios_stage_blit(t->stage, BIOS_BLIT_WORDS,
                        at_u32(SIS_BANNER_TAB0_ADDR + off), 0x1800u);
    bios_stage_blit(t->stage, BIOS_BLIT_WORDS,
                    at_u32(SIS_BANNER_TAB1_ADDR + off), (uint16_t)attr);
    if (v == -1)
        return;
    if (base == 0)
        bios_stage_blit(t->stage, BIOS_BLIT_WORDS,
                        SIS_BANNER_STR0_ADDR, 0x1800u);
    bios_stage_blit(t->stage, BIOS_BLIT_WORDS, SIS_BANNER_STR1_ADDR,
                    (uint16_t)attr);
    n = (int16_t)((int16_t)at_u16(SIS_BANNER_FRAC_ADDR) / 12);
    rem = (int16_t)((int16_t)at_u16(SIS_BANNER_FRAC_ADDR) % 12);
    sis_28e3c(&tb, (int32_t)n, 0, 0x21, 0x1C, 2, attr);
    /* Through the pointer the descriptor holds, not into it. */
    buf = at_u32(SIS_BANNER_DESC_ADDR + 2u);
    at_putb(buf, 0x20);
    banner_frac(buf + 1u, rem);
    /* The second descriptor, per the note at tb.desc above. */
    tb.desc = SIS_BANNER_DESC_ADDR;
    sis_28f62(&tb, 0x23, 0x1C, attr);
}

/* `mem` STAYS A FORWARDING HANDLE and nothing more: sis_unqueue is the
 * only reader left, through wave_rec. The gate, the arm byte and the
 * record base are map cells and are reached absolutely.
 *
 * LEVEL 4 ONLY, gated on the level word holding 3 AND on the arm byte,
 * so attract never enters it and no row in routines.rhai can - the same
 * shape as $1912C on level 5. oracle_effects covers it from the
 * recording. */
/* -O2 IS WRONG HERE, measured against the ROM's 205 cycles: 281 at the
 * file's -Os and 313 with it. Both lose to Atari on a routine that is
 * mostly a 36-record scan finding nothing to do, and -O2 loses by more.
 *
 * MEASURED AT ALL ONLY BY cycles_planted.rhai: this is gated on the
 * level word holding 3, so ab_cycles cannot reach it and the figure did
 * not exist when the routine shipped. */
void sis_1844a(const struct sis_1844a *t)
{
    /* `t->mem` IS NO LONGER READ: it was here to reach sis_unqueue,
     * which takes no base now. The field stays in struct sis_1844a for
     * a later sweep. */
    struct sis_row_rec *tab =
        (struct sis_row_rec *)SIS_AT(SIS_ROW_ADDR);
    uint32_t lo[3];
    int g;
    int i;

    if (at_u16(SIS_LEVEL_ADDR) != 3u || at_b(SIS_ROW_ARM_ADDR) == 0u)
        return;
    for (g = 0; g < 3; g++)
        lo[g] = 0x402000u;
    for (i = 0; i < SIS_ROW_COUNT; i++) {
        struct sis_row_rec *r = tab + i;
        int fired = wave_rec(r, i, t);

        /* The ROM compares the addresses unsigned. */
        if (fired >= 0 && SIS_OFF(r) < lo[fired])
            lo[fired] = SIS_OFF(r);
    }
    for (g = 0; g < 3; g++) {
        if (lo[g] != 0x402000u) {
            uint16_t rv = sis_rand(t->rng, 2);
            /* +$0E IS `order`'s LOW HALF, not a field of its own: the
             * sound table is chosen on the packed scroll low word
             * sis_18972 just wrote. */
            int16_t d = (int16_t)at_u16(lo[g] + 0x0Eu);
            uint32_t tab2 = (d < -0x17 || d > 0xE0) ? t->snd_hi : t->snd_lo;

            uint8_t id = (uint8_t)at_u32(tab2 + ((uint32_t)rv
                                                 + (uint32_t)(g * 2))
                                                    * 4u);

            /* THROUGH `play` WHERE THERE IS ONE, because the ROM's own
             * jsr to $158AC ends in the BIOS and writes the sound cells
             * behind it. sis_sound alone stages the latch and stops.
             * See the field's note in slots.h. */
            if (t->play != NULL)
                (void)t->play((int32_t)(int8_t)id);
            else
                (void)sis_sound(t->sdis, t->slatch, id);
        }
    }
}

/* NO BASE EITHER: $17234 is `move.l #0x401482,D3`, an immediate, so the
 * array's address is the ROM's own statement and not a caller's choice -
 * the three callers all passed that same long. Spelled as an offset
 * from sis_cells because that is where it lives: the map's note for
 * that region already lists this run as "$42 x 7", between type 4's
 * four Munchers at +$866 and the $10 row records at +$BB4. */
#define SIS_ACIDS_ADDR (SIS_CELLS_ADDR + 0x9E6u)

/* -O2 EARNS ITS PLACE, measured against the ROM's 1189 cycles:
 *
 *   -Os                     1793   1.50x   loses to Atari
 *   -O2, leaf noinline      1755   1.47x   loses to Atari
 *   -O2                      847   0.71x   beats it
 *
 * THE WIN IS ENTIRELY THE INLINING, which the middle row is there to
 * prove: hold the leaf out of line and -O2 buys 38 cycles out of 946.
 *
 * AND THE INLINING COSTS $1725A ITS BOARD ROW, which is a real trade
 * and not an oversight. With the leaf inlined seven times nothing ever
 * enters sis_1725a, so ab_sub reports it unreachable rather than
 * passing - routines.rhai marks it so and says what still covers it.
 * Taken because that row was already vacuous: no acid pool is ever
 * live in attract, so what it witnessed was ours leaving seven dead
 * records alone, and $17230's row witnesses exactly that through the
 * same inlined code. The live arms were never the row's to prove -
 * diff_1725a's six vectors and ten host cases carry those.
 *
 * ALL THREE NUMBERS WERE RE-MEASURED after a first pass read 283,
 * which was a stale ROM: SIS_ACID_COUNT had been set to 1 for the
 * teeth test and a records.h edit did not rebuild rom3.elf. The
 * Makefile's -include now reads the rom3 .d files, which is what let
 * that through. */
__attribute__((optimize("O2")))
void sis_acidall(void)
{
    struct sis_acid_rec *tab = (struct sis_acid_rec *)SIS_AT(SIS_ACIDS_ADDR);
    int i;

    /* THE COUNT AND THE STRIDE ARE THE RECORD'S OWN NOW, where they
     * were a 7 and a $42 beside each other: $1723E's `moveq #0x42,D0`
     * is sizeof and $1724E's `cmpi.b #0x7,D2b` is SIS_ACID_COUNT. */
    for (i = 0; i < SIS_ACID_COUNT; i++)
        sis_1725a(tab + i);
}

/* The three display-block reads $1706C's gates make, named so each
 * gate can make its own at the point the ROM makes it. `tilt_flag`
 * is the raw byte for a tst.b or a btst, `tilt_sflag` the same byte
 * signed for the cmpi.b, and `tilt_h` a height word for a tst.w. */
static inline uint8_t tilt_flag(uint32_t off)
{
    return at_b(SIS_DISPBLOCK_ADDR + off);
}

static inline int tilt_sflag(uint32_t off)
{
    return (int)(int8_t)at_b(SIS_DISPBLOCK_ADDR + off); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
}

static inline int16_t tilt_h(uint32_t off)
{
    return at_s16(SIS_DISPBLOCK_ADDR + off);
}

void sis_tilt(struct sis_rec_head *slot)
{
    /* THE ONLY THING THE ROM PASSES IS THE SLOT, at (8,A6) behind
     * the link.w. Both of the addresses this used to be handed are
     * instruction literals: A3 takes $23D40 at $17078 and A2 takes
     * $40066A at $1707E, and every display-block cell below is then
     * read as an absolute long rather than through A2 - only the
     * mask byte uses the register. So every read below is at_b or
     * at_s16 on an address, the table included: see the note there
     * for why a cursor pointer is wrong for it. */
    /* Every byte below reaches a signed compare or a sign-
     * extending index, so none of them is read unsigned.
     * $170EE tests a flag with cmpi.b #3 and a bge, $170F8 an
     * index with cmpi.b #4 and a bge, and the table index at
     * $170A6 is an ext.w of the same byte. The flag's non-zero
     * test is a plain tst.b, which is sign-independent, so it
     * stays on the raw byte. The ROM really does read each flag
     * TWICE, a tst.b then a cmpi.b on the same address - but only
     * when the first test passes, and the gates below are written
     * to short-circuit the same way. */
    int f9f = (int)(int8_t)at_b(SIS_DISPBLOCK_ADDR + 0x35u); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
    int fa1 = (int)(int8_t)at_b(SIS_DISPBLOCK_ADDR + 0x37u); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
    /* $17092 and $1709A subtract with sub.b, so the complement
     * wraps in a byte before the ext.w: a sub-tile of $88 gives
     * +$7F here, not -129. */
    int c3 = (int)(int8_t)(uint8_t)(7 - fa1);
    int c4 = (int)(int8_t)(uint8_t)(7 - f9f);
    /* THE ADDRESS IS COMPUTED IN 32 BITS AND ONLY THEN RESOLVED,
     * which is not a style choice. The index is NOT masked - the
     * complement of a sub-tile of $80 is -121 - and the ROM reaches
     * that through `move.w (0,A0,D0w)`, where A-register arithmetic
     * WRAPS at 32 bits: $23D40 plus $FFFFFF0E is $23C4E, 242 bytes
     * BACK. A cursor pointer cannot do that. `mem + $FFFFFF0E` on a
     * host is four gigabytes forward and ASan says SEGV, which is
     * how this was found. at_s16 takes the wrapped address, so the
     * arithmetic stays the width the 68010 does it in.
     *
     * A sub-tile over 4 therefore reads past the five words into
     * the long table at $23D4A, and under 0 reads before them -
     * both of which the ROM does, and the vectors pin. */
    int16_t s1 = at_s16(SIS_TILTTAB_ADDR + (uint32_t)f9f * 2u);
    int16_t s5 =
        (int16_t)(-(int32_t)at_s16(SIS_TILTTAB_ADDR + (uint32_t)c3 * 2u));
    int16_t s6 =
        (int16_t)(-(int32_t)at_s16(SIS_TILTTAB_ADDR + (uint32_t)c4 * 2u));
    int16_t s2 = at_s16(SIS_TILTTAB_ADDR + (uint32_t)fa1 * 2u);
    int32_t vx = (int32_t)rd_be32(slot->vel_x);
    int32_t vy = (int32_t)rd_be32(slot->vel_y);

    /* EACH GATE READS WHAT IT NEEDS, WHEN IT NEEDS IT, and the order
     * is the ROM's: $170E6 is tst.b/beq on the flag, $170EE the
     * cmpi.b re-read of the SAME byte, $170F8 the index, $170FE the
     * height. A clear flag reaches none of the three reads after it,
     * and in attract every flag IS clear - so precomputing them cost
     * four flag re-reads and four height reads on every call, 208
     * cycles of the 913 this routine first measured. C's && gives
     * the ROM's short circuit exactly.
     *
     * The heights are re-read per site rather than kept, because the
     * ROM re-reads them: $400674 is read at $170FE and again at
     * $17194 in the mask arm, and so on for the other three. */
    if (tilt_flag(0x02u) != 0 && tilt_sflag(0x02u) < 3 && f9f < 4 &&
        0 < tilt_h(0x0Au))
        vx += s1;
    if (tilt_flag(0x04u) != 0 && tilt_sflag(0x04u) < 3 && c3 < 4 &&
        0 < tilt_h(0x0Cu))
        vy += s5;
    if (tilt_flag(0x06u) != 0 && tilt_sflag(0x06u) < 3 && c4 < 4 &&
        0 < tilt_h(0x0Eu))
        vx += s6;
    if (tilt_flag(0x08u) != 0 && tilt_sflag(0x08u) < 3 && fa1 < 4 &&
        0 < tilt_h(0x10u))
        vy += s2;
    if ((tilt_flag(0) & 1) != 0 && f9f < 4 && c3 < 4 && 0 < tilt_h(0x0Au)) {
        vx += s1;
        vy += s5;
    }
    if ((tilt_flag(0) & 2) != 0 && c3 < 4 && c4 < 4 && 0 < tilt_h(0x0Cu)) {
        vy += s5;
        vx += s6;
    }
    if ((tilt_flag(0) & 4) != 0 && c4 < 4 && fa1 < 4 && 0 < tilt_h(0x0Eu)) {
        vx += s6;
        vy += s2;
    }
    if ((tilt_flag(0) & 8) != 0 && fa1 < 4 && f9f < 4 && 0 < tilt_h(0x10u)) {
        vy += s2;
        vx += s1;
    }
    wr_be32(slot->vel_x, (uint32_t)vx);
    wr_be32(slot->vel_y, (uint32_t)vy);
}

/* NO CONTEXT AND NO `mem`, and sis_snatch's citation list applies here
 * almost line for line - the two are the same scan over a different
 * array. $19D9E is `cmp.w (0x00400394).l,D0w` for the level word,
 * $19DA8 is `movea.l #0x4019f8,A3` for the type-$0F array, and $19DDC
 * through $19DF4 compare against $400690 and $400692 four times, so
 * every one of struct sis_holes's six fields was a constant the shell
 * was copying in.
 *
 * THE ARRAY IS struct sis_f0f_rec, ten on the $38 stride, which is what
 * lets the box test name +$0C, +$10, +$18, +$1A, +$1C, +$24 and +$25 as
 * fields; $10392's `clear(0x4019F8, 0x38, 10)` is the geometry and
 * records.h carries the rest.
 *
 * THE ARGUMENT IS THE PLAYER RECORD, read at $19D98 as
 * `movea.l (0x18,SP),A2`, and the only two things it writes through it
 * are the mode at +$1A and the byte at +$57.
 *
 * 0.76x AT THE DEFAULT, 1081 cycles against the ROM's 1405, and -O2
 * takes it to 1.13x - a bigger swing the wrong way than sis_snatch's,
 * and in the same direction. TWO MEASUREMENTS IS NOT A LAW, but the
 * generated code suggests the reason: -O2 hoists the callee addresses
 * into address registers at the top of the function, which widens the
 * `movem.l` from five registers to seven, and both of these routines
 * take a gate that sends most calls straight back out through that
 * same prologue. Measure before reaching for the attribute on the
 * next one of this shape. */
void sis_holes(struct sis_player_rec *rec)
{
    int16_t px;
    int16_t py;
    uint8_t i;

    /* $19D9E compares the $400394 WORD against 4, not its high
     * byte - the same read sis_diesound already gets right. A
     * byte read here sees the high half, which is 0 for level 4,
     * so the gate would never open on the board. */
    if (at_u16(SIS_LEVEL_ADDR) != 4u)
        return;
    px = (int16_t)at_u16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x));
    py = (int16_t)at_u16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y));
    for (i = 0; i < SIS_F0F_COUNT; i++) {
        struct sis_f0f_rec *h =
            (struct sis_f0f_rec *)SIS_AT(SIS_F0F_ADDR) + i;
        int16_t x0 = (int16_t)rd_be16(h->h.pos_x);
        int16_t y0 = (int16_t)rd_be16(h->h.pos_y);

        if (h->h.status != 0 && h->h.mode == 0 &&
            x0 - 6 <= px && px < x0 + 6 && y0 - 4 <= py && py < y0 + 8) {
            h->h.mode = 2;
            wr_be32(h->seq_cur, 0x00022546u);
            h->limit = 4;
            h->counter = 0;
            rec->h.mode = 0x0B;
            rec->unk_57 = 0x66;
            sis_sound(SIS_SND_DISABLE_ADDR, SIS_SND_LATCH_ADDR, 0x3E);
            /* No early exit: $19E2C falls through to the loop
             * advance at $19E2E, so every one of the ten records
             * is tested and all the ones containing the point
             * fire in a single call. */
        }
    }
}

/* Marble-slot dispatcher and table walk: $158F6 over one
 * slot and the $158CC two-entry walk. Signed compares
 * match the 68010 exactly; the status-2 test reads the
 * status byte sign-extended. Both land in .text.atl: chunk
 * B holds the rest of slots.o and has no room left, so
 * sys1.ld deals these two a slice of the first-pass
 * slack. */
SIS_PLACE(".text.atl")
/* TYPED ON THE MARBLE RECORD, which is the one the caller walks: two on
 * a $7C stride at sis_marbrec, the steel marbles. Every offset this
 * reached by hand is a field - +$18 and +$1A out of the shared head,
 * +$6C the countdown and +$56 the other one.
 *
 * `mem` STAYS a forwarding handle: sis_retarget, sis_rstep, sis_rscroll
 * and sis_121b8 are each their own port and each still takes a base. */
void sis_158f6(struct sis_marble_rec *rec, int flag,
               const struct sis_158cc *t)
{
    uint8_t *mem = t->mem;
    uint8_t *s = (uint8_t *)rec;

    if (rec->h.status == 0u)
        return;
    if ((int16_t)rd_be16(rec->word6C) > 0) {
        uint16_t left =
            (uint16_t)((int16_t)rd_be16(rec->word6C) - 1);

        wr_be16(rec->word6C, left);
        if (left == 0 && (rec->h.mode == 0x21u || rec->h.mode == 0x22u))
            sis_retarget(rec);
    }
    if (rec->h.mode == 0x24u) {
        if (rec->flag56 != 0)
            rec->flag56--;
        if (rec->flag56 == 0)
            sis_retarget(rec);
    } else if ((int8_t)rec->h.status == 2) {
        uint32_t slot = SIS_OFF(rec);

        sis_rstep(mem, slot, t->rsp);
        sis_rscroll((struct sis_scroll_rec *)rec, flag);
        /* Primary stays 0: marble slots never equal the
         * player bases, so the ROM slot-identity test
         * never fires on this path. */
        sis_gate(s, 0, t->sst, t->sight);
        return;
    }
    sis_syncpos(s);
    sis_mover(s, &t->mv);
    if (t->shell != NULL) {
        sis_121b8(mem, SIS_OFF(rec), t->shell);
    } else {
        t->declined->slot = SIS_OFF(rec);
        ++t->declined->n;
    }
}

SIS_PLACE(".text.atl")
/* NO `marb`: the base is sis_marbrec, a map cell, and the records are
 * reached rather than handed over - which is also what makes the walk
 * read as a walk over an ARRAY instead of pointer arithmetic on a
 * long. */
void sis_158cc(int flag, const struct sis_158cc *t)
{
    struct sis_marble_rec *tab =
        (struct sis_marble_rec *)SIS_AT(SIS_MARBREC_ADDR);
    int i;

    /* TWO ON A $7C STRIDE, which records.h already names: these are
     * the steel marbles, and $158CC hardcodes the count rather than
     * reading $400396 the way every player walk does. */
    for (i = 0; i < (int)SIS_MARBLE_COUNT; i++)
        sis_158f6(tab + i, flag, t);
}

/* $253EC's oscillator, $25440 to $2548A. Both clamps are INCLUSIVE:
 * $25444's `ble` leaves 2 alone and trips only on 3, and $2545A's
 * `bge` leaves -22 alone, so each end is reached and held for one
 * call before the direction flips. */
/* .text.setup, which sys1.ld maps to .text_i at $251DE - the region
 * the ROM itself puts $253EC in. Without it this lands in .text_b and
 * overflows it into .rodata at $1C000, which is how the placement
 * announced itself. */
SIS_PLACE(".text.setup")
static void tick_osc(uint8_t *mem, uint32_t slot)
{
    int8_t acc = (int8_t)(mem[slot + 0x68u] + mem[slot + 0x69u]);

    if (acc > 2) {
        acc = 2;
        mem[slot + 0x69u] = 0xFFu;
    } else if (acc < -22) {
        acc = -22;
        mem[slot + 0x69u] = 1u;
    }
    mem[slot + 0x68u] = (uint8_t)acc;

    /* $2546E: only an odd accumulator moves the tick, so it advances
     * on half the calls. */
    if ((mem[slot + 0x68u] & 1u) != 0u) {
        int8_t n = (int8_t)(mem[slot + 0x70u] + 1u);

        mem[slot + 0x70u] = (uint8_t)n;
        if (n > 40) {
            mem[slot + 0x70u] = 0xFFu;
            /* The only place this routine turns itself off. */
            mem[slot + 0xD8u] = 0;
        }
    }
}

/* $256D2, arm 0. A three-test guard chain either runs a one-shot
 * transition to mode 8 or falls to the common path - $253BC, $17F66
 * and $121B8, each handed the slot. The common path is the one that
 * reaches the attract chaser, so which way the guard falls decides
 * whether attract can advance at all; docs/ab-ram.md has the trail.
 *
 * THE +$58 TEST ACCEPTS THREE VALUES, each its own compare: zero at
 * $256DE, 53 at $256E6 and 52 at $256F0. 51 and 54 bracket the pair
 * and both fall through, which diff_253ec pins. */
SIS_PLACE(".text.setup")
static void arm0(uint8_t *mem, uint32_t slot, const struct sis_253ec *t)
{
    uint8_t v58 = mem[slot + 0x58u];

    if (mem[slot + 0xCBu] != 0u && mem[slot + 0x36u] == 0u &&
        (v58 == 0u || v58 == 53u || v58 == 52u)) {
        mem[slot + 0x56u] = 9u;
        mem[slot + 0x57u] = 10u;
        /* Clears its own flag, so the transition is one-shot. */
        mem[slot + 0xCBu] = 0;
        mem[slot + 0x1Au] = 8u;
        setup_put32(mem, slot + 0xCCu, 0x216AAu);
        mem[slot + 0xD0u] = 0;
        /* $2571A pushes $53 and calls through D2, which $253FA
         * loaded with $158AC. Only the low byte is read. */
        (void)sis_sound(t->snd_dis, t->snd_latch, 0x53u);
        mem[slot + 0xD1u] = 1u;
        return;
    }

    sis_syncpos(mem + slot);
    if (t->chase != NULL)
        sis_17f66((struct sis_player_rec *)(mem + slot), t->chase);
    else if (t->calls != NULL)
        ++t->calls->chase_declined;
    if (t->shell != NULL)
        sis_121b8(mem, slot, t->shell);
    else if (t->calls != NULL)
        ++t->calls->shell_declined;
}

/* Arms 1 and 5 open with the same four calls and close with the same
 * teardown, so they are spelled once here. The ROM repeats both
 * sequences inline, which is what a compiler does with two arms of a
 * switch that happen to share code. */
SIS_PLACE(".text.setup")
static void arm15_pre(uint8_t *mem, uint32_t slot,
                      const struct sis_253ec *t)
{
    if (t->step != NULL)
        sis_rstep(mem, slot, t->step);
    else if (t->calls != NULL)
        ++t->calls->step_declined;
    sis_syncpos(mem + slot);
    if (t->chase != NULL)
        sis_17f66((struct sis_player_rec *)(mem + slot), t->chase);
    else if (t->calls != NULL)
        ++t->calls->chase_declined;
    if (t->shell != NULL)
        sis_121b8(mem, slot, t->shell);
    else if (t->calls != NULL)
        ++t->calls->shell_declined;
}

SIS_PLACE(".text.setup")
/* NO CONTEXT, NO `mem` AND NO SLOT OFFSET. Its only reach through `t`
 * was the sound pair and the level word it handed sis_diesound, which
 * reads all three itself now; with that gone the remaining two
 * arguments were a base and an offset for a record sis_orient already
 * wanted as a record. The two cells it clears are the mode out of the
 * shared head and the long at +$5A. */
static void arm15_down(struct sis_player_rec *rec)
{
    sis_diesound();
    rec->h.mode = 0;
    wr_be32(rec->script_5A, 0);
    sis_orient(rec);
}

/* $2574C and $257BA. The mode is RE-READ after the prologue and the
 * arm bails unless it is still its own, because those four calls can
 * change it - arm 0's transition sets it to 8, for one.
 *
 * Arm 5 counts +$56 down; a +$56 already zero is not decremented,
 * since $257E4 tests before stepping, so it tears down on that same
 * call. Arm 1 runs TWO counters: +$57 steps down when non-zero, then
 * +$57 at or above +$56 sends +$56 UP and returns, and below it sends
 * +$56 down with zero tearing down. One chases the other. */
SIS_PLACE(".text.setup")
static void arm1(uint8_t *mem, uint32_t slot, const struct sis_253ec *t)
{
    arm15_pre(mem, slot, t);
    if (mem[slot + 0x1Au] != 1u)
        return;
    if (mem[slot + 0x57u] != 0u)
        mem[slot + 0x57u] = (uint8_t)(mem[slot + 0x57u] - 1u);
    if ((int8_t)mem[slot + 0x57u] >= (int8_t)mem[slot + 0x56u]) {
        mem[slot + 0x56u] = (uint8_t)(mem[slot + 0x56u] + 1u);
        return;
    }
    mem[slot + 0x56u] = (uint8_t)(mem[slot + 0x56u] - 1u);
    if (mem[slot + 0x56u] != 0u)
        return;
    arm15_down((struct sis_player_rec *)(mem + slot));
}

SIS_PLACE(".text.setup")
static void arm5(uint8_t *mem, uint32_t slot, const struct sis_253ec *t)
{
    arm15_pre(mem, slot, t);
    if (mem[slot + 0x1Au] != 5u)
        return;
    if (mem[slot + 0x56u] != 0u)
        mem[slot + 0x56u] = (uint8_t)(mem[slot + 0x56u] - 1u);
    if (mem[slot + 0x56u] != 0u)
        return;
    arm15_down((struct sis_player_rec *)(mem + slot));
}

SIS_PLACE(".text.setup")
void sis_253ec(uint32_t slot, const struct sis_253ec *t)
{
    uint8_t *mem = t->mem;
    int16_t mode = (int16_t)(int8_t)mem[slot + 0x1Au];
    int skip;

    /* $2540E through $2543A: the gate first, then FIVE SEPARATE
     * compares against 2, 4, $A, $B and 7. They are not a range -
     * 3, 5, 6, 8 and 9 all fall through to the oscillator - and the
     * ROM spends a compare and a branch on each. */
    skip = mem[slot + 0xD8u] == 0u || mode == 2 || mode == 4 ||
           mode == 10 || mode == 11 || mode == 7;
    if (!skip)
        tick_osc(mem, slot);

    /* $25492 and $2549E bound the mode through an address register,
     * signed, so a negative one or one past 11 returns having done
     * only the oscillator. */
    if (mode < 0 || mode > 11)
        return;

    /* $254A8: the mode doubles into an index, the word at $254BA is
     * an offset from $254BA, and `jmp %pc@($254BA,%d0:w)` takes it.
     * Decoding the twelve words gives the arms; arm 0 is $256D2 and
     * holds one of this routine's three calls to $17F66. */
    if (mode == 0) {
        arm0(mem, slot, t);
        return;
    }
    if (mode == 1) {
        arm1(mem, slot, t);
        return;
    }
    if (mode == 5) {
        arm5(mem, slot, t);
        return;
    }

    /* The other eleven reach $1B9CC, $216AA and nineteen more whose
     * contexts are not built. Witnessed with the arm it would have
     * taken, so a board is visibly short of the switch rather than
     * quietly running none of it. */
    if (t->calls != NULL) {
        t->calls->arm = (unsigned int)mode;
        t->calls->slot = slot;
        ++t->calls->n;
    }
}
