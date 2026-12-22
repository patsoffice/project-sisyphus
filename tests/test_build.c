/* Host parity tests for the sis_build display compiler. The
 * fixture image mirrors /tmp/build_model.py: five list entries
 * covering types 2, 0xF, 0x29, a culled type 2, and 0x2C. The
 * seven expected triplets come from that model, which implements
 * the same switch from the decompile. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "display.h"

#include "membus.h"
#include "memmap.h"

static int failures = 0;

/* The type-$29 wave records at +8, which $27EC4 reaches as the
 * absolute $401658. This was `t.t1658` and `ct.t1658`, staged at
 * $440 and $2200 - two addresses nothing reads. */
#define BT_T29 0x401658u

static void put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1] = (uint8_t)v;
}

static void put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1] = (uint8_t)(v >> 16);
    mem[off + 2] = (uint8_t)(v >> 8);
    mem[off + 3] = (uint8_t)v;
}

int main(void)
{
    /* 4KB rather than 2: the extent tables are staged in here now,
     * above the offsets the rest of the fixture uses.
     *
     * AND NOW PAST THE QUEUE AT $4003BC, because sis_sort_by reads it
     * and the $1F0E2 compare table out of the map rather than taking
     * them. Only the sorting run below reaches that - the rest pass
     * nosort = 1 - but the image has to carry it. .bss rather than
     * calloc so `sizeof mem` stays right; the single memset below is
     * bounded to the low region on purpose. */
    /* PAST $401658, because none of $26F3E's thirteen addresses is
     * a field any more: five ROM tables below $1F0BA, the page word,
     * sis_cells, the HUD records and the type-$29 records - and the
     * last four are work RAM. */
    static uint8_t mem[0x402000u];
#define B_MEMLOW 4096u
    /* Sized to survive a WRONG port, not just a right one. A
     * sprite whose count byte is 0 appends 256 times (the byte
     * is decremented before the test, so it wraps the whole way
     * round), and the entry cap is checked once per queue entry
     * rather than per append - so one bad record can push the
     * total past 256. A fixture that overflows here aborts under
     * ASan before any assertion can report, which turns a clear
     * failure into an unreadable one. */
    static uint16_t fa[512];
    static uint16_t fe[512];
    static uint16_t f6[512];
    static int16_t ix[64];
    /* One entry per APPEND, so this has to be as long as fa and
     * friends, not as long as the 56-word index fill. A sprite
     * whose count byte is 0 appends 256 times - the byte is
     * decremented before the test, so it wraps the whole way
     * round - and ib[64] overflowed before this was widened. */
    static int16_t ib[512];
    /* const since sis_build's `list` became const: the sort no longer
     * writes through it, because it permutes the map's own queue. */
    static const uint8_t list[8] = { 1, 2, 3, 0, 4, 0xFF, 0xFF, 0xFF };
    struct sis_bpage pg[2];
    static const uint8_t erec[24] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x00, 0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x10,
        0x00, 0x00
    };
    static const uint8_t frec[32] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x00, 0x00, 0x10,
        0x00, 0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00,
        0, 0, 0, 0, 0, 0, 0, 0
    };
    static const uint8_t wram[16] = {
        0x00, 0x10, 0x00, 0x20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    static const uint16_t want[][3] = {
        { 0x2A01, 0x07A0, 0x0963 },
        { 0x0101, 0x8340, 0x0260 },
        { 0x3A03, 0x07C0, 0x0584 },
        { 0x0102, 0x8320, 0x0240 },
        { 0x2205, 0x07E0, 0x05A5 },
        { 0x0401, 0x0300, 0x0801 },
        { 0x0403, 0x0400, 0x0801 },
        /* The second type-2 record, at y $518. Its arm has no
         * coordinate window - the port used to cull this on
         * -$40..$100 and emit nothing. Same sprite and pen as
         * row 0, which is the other type-2 record, so only the
         * vertical word differs. */
        { 0x2A01, 0x23A0, 0x0963 }
    };
    uint16_t count = 0;
    int status;
    int i;

    /* The low region only: the image spans the queue now and clearing
     * four megabytes here would touch every page .bss leaves alone. */
    memset(mem, 0, B_MEMLOW);
    /* THE ID MAP MOVED TO $1F0E2, its own address, because both its
     * readers - this builder's emitter and sis_sort_by - take it from
     * the map now instead of one of them taking it from a context. The
     * RECORDS it points at stay in the low region; only the table of
     * pointers moved. */
    memset(mem + SIS_IDMAP_ADDR, 0, 0x240u);
    put32(mem, SIS_IDMAP_ADDR + 0x00, 0x100);
    put32(mem, SIS_IDMAP_ADDR + 0x04, 0x140);
    put32(mem, SIS_IDMAP_ADDR + 0x08, 0x180);
    put32(mem, SIS_IDMAP_ADDR + 0x0C, 0x1C0);
    put32(mem, SIS_IDMAP_ADDR + 0x10, 0x1E0);
    mem[0x100] = 0x2C;
    mem[0x140] = 2;
    mem[0x180] = 0x0F;
    mem[0x1C0] = 0x29;
    mem[0x1E0] = 2;
    mem[0x1E1] = 1;
    /* ONE TYPE-2 TABLE, where both its readers read it. This was
     * staged twice: `t.effe` at $200 named 0x240 and 0x250 while
     * `xt.effe` at $9A0 named 0x900 for both indices, so one queue
     * entry resolved to two different records. $277C6 and $1B18E
     * both carry $1EFFE as an instruction operand.
     *
     * THE INPUTS ARE UNCHANGED, which is why no expectation moves:
     * the records are the builder's own two, and the three words
     * sis_extents read out of erec are staged on each of them. */
    put32(mem, SIS_EXTAB_T2_ADDR, 0x240);
    put32(mem, SIS_EXTAB_T2_ADDR + 4u, 0x250);
    put16(mem, 0x240 + 0x0C, 0x0010);
    put16(mem, 0x240 + 0x10, 0x0010);
    put16(mem, 0x240 + 0x14, 0x0010);
    put16(mem, 0x250 + 0x0C, 0x0010);
    put16(mem, 0x250 + 0x10, 0x0010);
    put16(mem, 0x250 + 0x14, 0x0010);
    mem[0x240 + 0x1C] = 1;
    mem[0x240 + 0x18] = 2;
    put16(mem, 0x240 + 0x1E, 0x20);
    put16(mem, 0x240 + 0x20, 0x30);
    /* Every sprite cell but type 1's rr+$D4 is reached
     * through TWO loads, so these hold a pointer to a
     * pointer. Routing each through a spare cell to the
     * same record keeps the expected triplets unchanged. */
    put32(mem, 0x240 + 0x5A, 0x450);
    put32(mem, 0x450, 0x300);
    put16(mem, 0x240 + 0x38, 0x101);
    put16(mem, 0x240 + 0x3A, 0x02);
    put16(mem, 0x240 + 0x3C, 0x03);
    mem[0x250 + 0x1C] = 1;
    mem[0x250 + 0x18] = 2;
    put16(mem, 0x250 + 0x1E, 0x500);
    put16(mem, 0x250 + 0x20, 0x30);
    put32(mem, 0x250 + 0x5A, 0x454);
    put32(mem, 0x454, 0x300);
    put32(mem, SIS_EXTAB_T0F_ADDR, 0x2C0);
    put16(mem, 0x2C0 + 0x22, 0x10);
    put16(mem, 0x2C0 + 0x20, 0x20);
    put32(mem, 0x2C0 + 0x1C, 0x458);
    put32(mem, 0x458, 0x340);
    put16(mem, 0x2C0 + 0x26, 0x102);
    put16(mem, 0x2C0 + 0x28, 0x01);
    put16(mem, 0x2C0 + 0x2A, 0x02);
    put16(mem, SIS_DRIVEREC_ADDR, 0x200);
    put16(mem, SIS_DRIVEREC_ADDR + 2u, 0x300);
    put16(mem, SIS_DRIVEREC_ADDR + 8u, 0x400);
    /* The type-0x29 sprite is reached through TWO loads
     * ($27EC4 then $27EC8), so this cell holds a pointer to a
     * pointer. Routing it through 0x430 to the same record at
     * 0x380 keeps the expected triplet unchanged. */
    put32(mem, 0x430, 0x380);
    put32(mem, BT_T29, 0x430);
    put16(mem, BT_T29 + 4u, 0x20);
    put16(mem, BT_T29 + 6u, 0x10);
    mem[0x300] = 4;
    mem[0x301] = 6;
    put32(mem, 0x308, 0x3A0);
    mem[0x340] = 4;
    mem[0x341] = 6;
    put32(mem, 0x348, 0x3B0);
    mem[0x380] = 4;
    mem[0x381] = 6;
    put32(mem, 0x388, 0x3C0);
    mem[0x3A0] = 1;
    mem[0x3A1] = 1;
    mem[0x3A2] = 3;
    mem[0x3A3] = 5;
    mem[0x3A4] = 0x02;
    mem[0x3A5] = 0x01;
    mem[0x3B0] = 1;
    mem[0x3B1] = 2;
    mem[0x3B2] = 4;
    mem[0x3B3] = 6;
    mem[0x3B4] = 0x02;
    mem[0x3B5] = 0x03;
    mem[0x3C0] = 1;
    mem[0x3C1] = 3;
    mem[0x3C2] = 5;
    mem[0x3C3] = 7;
    mem[0x3C4] = 0x02;
    mem[0x3C5] = 0x05;

    /* NOTHING TO BUILD: sis_build takes no table context, so the
     * image base below is the whole of the wiring. */
    /* The page word's cell. Every address field here is one the
     * caller picks, so this names a free slot in the image
     * rather than the board's own $4003B0. */
    /* t.idmap went with the field: both readers take $1F0E2 from the
     * map, and the entries are staged there above. */
    /* STAGED IN THE IMAGE, because the tables hold addresses that
     * sis_extents reads through SIS_AT. The records and the entries
     * that name them go above everything this fixture already uses. */
    sis_host_image = mem;
    memcpy(mem + 0x900, erec, sizeof erec);
    memcpy(mem + 0x940, frec, sizeof frec);
    memcpy(mem + 0x980, wram, sizeof wram);
    put32(mem, 0x9C0, 0x940);
    pg[0].fa = fa;
    pg[0].fe = fe;
    pg[0].f6 = f6;
    pg[0].ix = ix;
    pg[0].ib = ib;
    /* The other page. The assertions below only read the page
     * word, so aliasing page 0's buffers is enough - but it has
     * to be set at all: an option word whose bit 3 is clear
     * selects pg[1], and leaving it uninitialised stores through
     * a null ix. Only 0x08 was ever passed before, which always
     * chose pg[0]. */
    pg[1] = pg[0];

    put16(mem, SIS_PAGEWORD_ADDR, 0x5A5A);
    status = sis_build(list, 0x08, 1, pg, &count);
    /* $26FD0 publishes the option word with bit 3 flipped, and
     * $287B6 forwards that to the $860000 video register - so
     * this is the write that actually flips the displayed page.
     * 0x08 ^ 8 is 0. */
    if (mem[SIS_PAGEWORD_ADDR] != 0 ||
        mem[SIS_PAGEWORD_ADDR + 1u] != 0) {
        printf("FAIL page word: got %02x%02x want 0000\n",
               mem[SIS_PAGEWORD_ADDR], mem[SIS_PAGEWORD_ADDR + 1u]);
        failures++;
    } else {
        printf("ok page word published\n");
    }
    if (count != 8) {
        printf("FAIL count: got %u want 8\n", count);
        failures++;
    } else {
        printf("ok count 8\n");
    }
    /* The 0x2C path's own 0x40|count is visible mid-run in the
     * triplets. */
    if (status != -64) {
        printf("FAIL status: got %x want ffffffc0\n", status);
        failures++;
    } else {
        printf("ok status ffffffc0\n");
    }
    for (i = 0; i < 8; ++i) {
        if (fa[i] != want[i][0] || fe[i] != want[i][1] ||
            f6[i] != want[i][2]) {
            printf("FAIL row %d: got %04x %04x %04x want %04x %04x %04x\n",
                   i, fa[i], fe[i], f6[i],
                   want[i][0], want[i][1], want[i][2]);
            failures++;
        } else {
            printf("ok row %d -> %04x %04x %04x\n", i, fa[i], fe[i],
                   f6[i]);
        }
        if (ib[i] != i) {
            printf("FAIL index %d: got %d\n", i, ib[i]);
            failures++;
        }
    }
    for (i = 0; i < 56; ++i) {
        if (ix[i] != i) {
            printf("FAIL ix %d: got %d\n", i, ix[i]);
            failures++;
            break;
        }
    }
    if (failures == 0) {
        printf("ok index words\n");
    }

    /* The sort path, which the run above skips with nosort = 1.
     * That omission is how project-sisyphus-r8ic survived: this
     * was the only sis_build test and it disabled the sort, so
     * the inverted swap condition in sis_sort_by never ran here.
     *
     * This asserts only that the path is live: the sorted build
     * must leave a different list order than the unsorted one.
     * The passes' exact behavior is pinned next door in
     * test_olist.c against the orders
     * tests/phosphor/diff_1a7a8.rhai measured on the board.
     *
     * It is deliberately not asserting that the sort settles.
     * Three bubble passes at strides 1, 2 and 3 are a partial
     * sort network, and the board shows it does not: the same
     * five-entry order needs a second sequence to finish. */
    {
        /* THE SORTED LIST IS THE QUEUE ITSELF. sis_sort_by permutes
         * $4003BC, so handing sis_build a local array and expecting
         * the sort to reorder it would compare two different objects -
         * which is what the board does NOT do: board_rsp.c records
         * that olist's queue and sis_build's list name one table.
         * `plain` stays local because its run passes nosort = 1 and
         * nothing permutes it. The compare table goes to $1F0E2 for
         * the same reason, beside the records it points at. */
        static const uint8_t seed[8] = { 1, 2, 3, 0, 4, 0xFF, 0xFF, 0xFF };
        uint8_t *sorted = mem + SIS_DLIST_ADDR;
        static const uint8_t plain[8] = { 1, 2, 3, 0, 4, 0xFF, 0xFF, 0xFF };
        int moved = 0;

        memcpy(sorted, seed, sizeof seed);
        count = 0;
        (void)sis_build(plain, 0x08, 1, pg, &count);
        count = 0;
        (void)sis_build(sorted, 0x08, 0, pg, &count);
        for (i = 0; i < 8; ++i) {
            if (plain[i] != sorted[i]) {
                moved = 1;
            }
        }
        if (!moved) {
            printf("FAIL sort path left the list untouched\n");
            failures++;
        } else {
            printf("ok sort path reorders the list\n");
        }
    }

    /* The flip both ways, so the write is not just a zero
     * store: an option word of 0 publishes 8, and one with
     * other bits set keeps them. */
    {
        static const uint16_t pw[][2] = {
            { 0x0000, 0x0008 }, { 0x0008, 0x0000 },
            { 0x0001, 0x0009 }, { 0xFFF7, 0xFFFF },
            { 0xFFFF, 0xFFF7 }
        };
        int k;

        for (k = 0; k < 5; ++k) {
            put16(mem, SIS_PAGEWORD_ADDR, 0x5A5A);
            count = 0;
            (void)sis_build(list, pw[k][0], 1, pg, &count);
            if (((unsigned)mem[SIS_PAGEWORD_ADDR] << 8 |
                 mem[SIS_PAGEWORD_ADDR + 1u]) !=
                pw[k][1]) {
                printf("FAIL page word %04x: got %02x%02x want %04x\n",
                       pw[k][0], mem[SIS_PAGEWORD_ADDR],
                       mem[SIS_PAGEWORD_ADDR + 1u], pw[k][1]);
                failures++;
            }
        }
        if (failures == 0) {
            printf("ok page word flips bit 3 and keeps the rest\n");
        }
    }

    /* The type-0x29 sprite is reached through TWO loads.
     * $27EC4 is "movea.l $8(A1),A0" and $27EC8 is
     * "move.l (A0),-(A7)", so the argument is the long AT the
     * long that cell holds. Measured on the board: $26F3E's
     * output is byte-identical to calling $1A8D2 with the
     * doubly-dereferenced address and nothing like the singly-
     * dereferenced one.
     *
     * The main fixture above cannot show this - routing its
     * chain through an extra cell to the same record keeps its
     * triplets identical either way, so it does not
     * discriminate. This block makes the two readings land on
     * sprite data with DIFFERENT entry counts, which the total
     * count then separates: one entry for the right answer, two
     * for the wrong one. */
    {
        /* Past $1F0E2: the id map is read from the map now, not from
         * ct.idmap, so every image a builder runs over has to carry
         * it. The records it points at stay in the low region. */
        static uint8_t d29[0x402000u];
        static uint8_t w1658[0x40];
        static uint16_t cfa[64];
        static uint16_t cfe[64];
        static uint16_t cf6[64];
        static int16_t cix[64];
        static int16_t cib[64];
        static const uint8_t q29[4] = { 0, 0xFF, 0xFF, 0xFF };
        struct sis_bpage cp[2];
        uint16_t cn = 0;

        memset(d29, 0, sizeof d29);
        memset(w1658, 0, sizeof w1658);
        /* A zeroed region of this fixture's own image, which is what
         * the zeroed w1658 array was. */
        sis_host_image = d29;
        /* id 0 names a type-0x29 record with index 0. At $1F0E2 now,
         * the id map's own address. */
        put32(d29, SIS_IDMAP_ADDR, 0x2100);
        d29[0x2100] = 0x29;
        d29[0x2101] = 0;
        /* row = t1658. Its coordinates sit past the pointer. */
        put32(d29, BT_T29, 0x2300);
        put16(d29, BT_T29 + 4u, 0x0020);
        put16(d29, BT_T29 + 6u, 0x0020);
        /* Two loads land on the record at 0x2400, whose sprite
         * data emits ONE entry. */
        put32(d29, 0x2300, 0x2400);
        put32(d29, 0x2408, 0x2500);
        d29[0x2500] = 1;
        /* One load would land on 0x2300 itself, whose +8 points
         * at data emitting TWO. */
        put32(d29, 0x2308, 0x2600);
        d29[0x2600] = 2;
        cp[0].fa = cfa;
        cp[0].fe = cfe;
        cp[0].f6 = cf6;
        cp[0].ix = cix;
        cp[0].ib = cib;
        cp[1] = cp[0];

        (void)sis_build(q29, 0x08, 1, cp, &cn);
        if (cn != 1) {
            printf("FAIL 0x29 deref: got %u entries want 1\n", cn);
            failures++;
        } else {
            printf("ok 0x29 sprite is reached through two loads\n");
        }
    }

    /* An out-of-range id does not end the walk. $2705E's loop
     * head tests the -1 terminator, the queue-pointer bound and
     * the 60-entry cap, and nothing else - so an id past the
     * table's 31 entries is dispatched on whatever long follows
     * $1F0E2 and the walk CONTINUES. The port used to break
     * there, which abandoned every later entry in the queue too.
     *
     * Asserted by equivalence rather than against triplets: a
     * queue of {40, 1} must leave exactly what {1} leaves, since
     * id 40 resolves to a type-0 record here and emits nothing.
     * With the old guard the first list emitted nothing at all. */
    {
        static const uint8_t with_bad[4] = { 40, 1, 0xFF, 0xFF };
        static const uint8_t without[4] = { 1, 0xFF, 0xFF, 0xFF };
        static uint16_t afa[512];
        /* BACK TO THIS BLOCK'S IMAGE. The $29 case above repoints
         * sis_host_image at its own, and sis_build reads absolutely
         * now rather than through t->mem, so the base has to say
         * which image this block means. */
        static uint16_t afe[512];
        static uint16_t af6[512];
        uint16_t na = 0;
        uint16_t nb = 0;
        int same = 1;
        int k;

        sis_host_image = mem;
        /* Give id 40 a record of its own, clear of everything
         * else in the image. Pointing it at offset 0 - which is
         * what an unstaged slot resolves to here - would make
         * the pre-pass write that record's extent shorts over
         * the idmap itself and corrupt entries 1 to 3. On the
         * cartridge the idmap is ROM at $1F0E2 and the records
         * are in work RAM, so nothing overlaps; the collision is
         * an artefact of a fixture that keeps both in one array.
         * Type 0 so the dispatch skips it, as a record past the
         * table's 31 entries does. */
        put32(mem, 0xA0, 0x600);
        mem[0x600] = 0;
        mem[0x601] = 0;

        count = 0;
        (void)sis_build(without, 0x08, 1, pg, &count);
        nb = count;
        memcpy(afa, fa, sizeof afa);
        memcpy(afe, fe, sizeof afe);
        memcpy(af6, f6, sizeof af6);

        count = 0;
        (void)sis_build(with_bad, 0x08, 1, pg, &count);
        na = count;
        for (k = 0; k < (int)nb; ++k) {
            if (afa[k] != fa[k] || afe[k] != fe[k] ||
                af6[k] != f6[k]) {
                same = 0;
            }
        }
        if (nb == 0) {
            printf("FAIL bad-id fixture emits nothing to compare\n");
            failures++;
        } else if (na != nb || !same) {
            printf("FAIL bad-id: %u entries against %u, same=%d\n",
                   na, nb, same);
            failures++;
        } else {
            printf("ok an out-of-range id does not end the walk\n");
        }
    }

    /* The index byte is SIGNED. Every use of it in the ROM goes
     * through ext.w and ext.l before scaling, so a byte of 0x80
     * is -128 and the record lands BELOW the table: $27114's
     * twelve-byte stride puts it 0x600 under t098c, not 0x600
     * over.
     *
     * This needs its own image because the fixture above is 2 KB
     * with its tables near the bottom, where a negative index
     * has nowhere to land. Two records are staged - the real one
     * at the negative offset and a DECOY at the positive one -
     * so an unsigned read cannot agree with a signed one by
     * accident.
     *
     * The type-0x2A arm is the vector because it appends its
     * words directly, with no sprite record to stage: the only
     * thing separating the two readings is the record address. */
    {
        static uint8_t big[0x402000u];
        static uint16_t bfa[16];
        static uint16_t bfe[16];
        static uint16_t bf6[16];
        static int16_t bix[64];
        static int16_t bib[64];
        static const uint8_t one[4] = { 0, 0xFF, 0xFF, 0xFF };
        /* The pre-pass runs sis_extents on the same record, and
         * ITS type-0x2A arm scales the index UNSIGNED - 0x80
         * times 12 is 0x600 - so this needs room at the positive
         * offset even though sis_build reads the negative one.
         * Whether $1B12A sign-extends there is a question for
         * that routine's own bead, not this one. */
        static uint8_t w098c[0x800];
        struct sis_bpage bp[2];
        uint16_t bcount = 0;

        memset(big, 0, sizeof big);
        memset(w098c, 0, sizeof w098c);
        sis_host_image = big;
        /* One queue entry, id 0, whose record carries type 0x2A
         * and index 0x80. */
        put32(big, SIS_IDMAP_ADDR, 0x80);
        big[0x80] = 0x2A;
        big[0x81] = 0x80;
        /* The real record, 0x600 BELOW sis_hudrec: the index is
         * $80 read SIGNED, so -128 * 12. The base was `bt.t098c`
         * at $1000 and the +$A byte `bt.t0996` at $100A - one
         * array under two fields, and now one address. */
        put16(big, SIS_HUDREC_ADDR - 0x600u + 6u, 0x0040);
        put16(big, SIS_HUDREC_ADDR - 0x600u + 8u, 0x0020);
        big[SIS_HUDREC_ADDR - 0x600u + 0x0Au] = 0;
        /* The decoy, 0x600 above, with different coordinates. */
        put16(big, SIS_HUDREC_ADDR + 0x600u + 6u, 0x0005);
        put16(big, SIS_HUDREC_ADDR + 0x600u + 8u, 0x0007);
        big[SIS_HUDREC_ADDR + 0x600u + 0x0Au] = 0;
        bp[0].fa = bfa;
        bp[0].fe = bfe;
        bp[0].f6 = bf6;
        bp[0].ix = bix;
        bp[0].ib = bib;
        bp[1] = bp[0];

        (void)sis_build(one, 0x08, 1, bp, &bcount);
        /* y17 = word[h+6] + 0x0C = 0x4C, y14 = word[h+8] + 0x0B
         * = 0x2B, and the pen is (uint16_t)(-128 << 11) = 0. */
        if (bcount != 2) {
            printf("FAIL signed idx count: got %u want 2\n", bcount);
            failures++;
        } else if (bfa[0] != 0x0100u ||
                   bfe[0] != (uint16_t)((0x4C & 0x1FF) << 5) ||
                   bf6[0] != (uint16_t)((0x2B * 0x20) & 0x3FE0u)) {
            printf("FAIL signed idx row0: got %04x %04x %04x\n",
                   bfa[0], bfe[0], bf6[0]);
            failures++;
        } else if (bfa[1] != 0x0101u ||
                   bfe[1] != (uint16_t)(((0x4C + 8) * 0x20) & 0x3FE0u)) {
            printf("FAIL signed idx row1: got %04x %04x\n",
                   bfa[1], bfe[1]);
            failures++;
        } else {
            printf("ok signed index reads below the table\n");
        }
    }

    /* Type 1 reads c, the pen and both coordinates from the ARM
     * record at eff6[idx], NOT from the queue record. $2726C,
     * $27280, $27298, $27318 and $2733E each reload A5 from D3,
     * and $2725C set D3 to $1EFF6[idx]; A1, the queue record, is
     * touched exactly once in this arm - at $2724C, for the index
     * - and never again.
     *
     * Rather than hand-compute a triplet, this stages the two
     * records with DIFFERENT values and asserts two relations: the
     * output does not change when the queue record's copies are
     * made to agree with the arm record's (so it never read them),
     * and it does change when the arm record's coordinate moves by
     * one (so it did read those). A port reading the queue record
     * fails both.
     *
     * c is 2, which skips all three append blocks and the rr+$CC
     * and rr+$D4 emits, leaving exactly one sprite - the rr+$5A
     * one at $2761A. The decoy c of 0 takes the append blocks
     * instead, so a wrong base changes the count as well. */
    {
        static uint8_t img[0x402000u];
        static uint16_t cfa[64];
        static uint16_t cfe[64];
        static uint16_t cf6[64];
        static int16_t cix[64];
        static int16_t cib[64];
        static const uint8_t one[4] = { 0, 0xFF, 0xFF, 0xFF };
        static uint16_t afa[64];
        static uint16_t afe[64];
        static uint16_t af6[64];
        struct sis_bpage cp[2];
        uint16_t ca = 0;
        uint16_t cb = 0;
        uint16_t cc = 0;
        int run;
        int same_ab = 1;
        int same_ac = 1;
        int k;

        sis_host_image = img;
        memcpy(img + 0x900, erec, sizeof erec);
        put32(img, SIS_EXTAB_T1_ADDR, 0x900);
        put32(img, SIS_EXTAB_T1_ADDR + 4u, 0x900);
        cp[0].fa = cfa;
        cp[0].fe = cfe;
        cp[0].f6 = cf6;
        cp[0].ix = cix;
        cp[0].ib = cib;
        cp[1] = cp[0];

        for (run = 0; run < 3; ++run) {
            memset(img, 0, sizeof img);
            /* One queue entry, id 0, whose record is type 1 with
             * index 1. The entry sits at $1F0E2, the id map's own
             * address, which both its readers take from the map. */
            put32(img, SIS_IDMAP_ADDR, 0x80);
            img[0x80] = 1;
            img[0x81] = 1;
            /* sis_extab_t1[1] -> the arm record at 0x400. */
            put32(img, SIS_EXTAB_T1_ADDR + 4u, 0x400);
            img[0x400 + 0x1C] = 1;
            img[0x400 + 0x1A] = 2;
            img[0x400 + 0x19] = 1;
            put16(img, 0x400 + 0x1E, 0x0020);
            put16(img, 0x400 + 0x20, run == 2 ? 0x0031 : 0x0030);
            /* rr+$5A reaches the sprite through two loads. */
            put32(img, 0x400 + 0x5A, 0x600);
            put32(img, 0x600, 0x620);
            img[0x620] = 4;
            img[0x621] = 6;
            put32(img, 0x628, 0x640);
            img[0x640] = 1;
            img[0x641] = 1;
            img[0x642] = 3;
            img[0x643] = 5;
            img[0x644] = 0x02;
            img[0x645] = 0x01;
            /* The queue record's own copies of the four fields. In
             * run 1 they agree with the arm record's; otherwise
             * they are decoys, with a c that takes a different
             * path. */
            if (run == 1) {
                img[0x80 + 0x1A] = 2;
                img[0x80 + 0x19] = 1;
                put16(img, 0x80 + 0x1E, 0x0020);
                put16(img, 0x80 + 0x20, 0x0030);
            } else {
                img[0x80 + 0x1A] = 0;
                img[0x80 + 0x19] = 0x7F;
                put16(img, 0x80 + 0x1E, 0x0400);
                put16(img, 0x80 + 0x20, 0x0500);
            }
            count = 0;
            (void)sis_build(one, 0x08, 1, cp, &count);
            if (run == 0) {
                ca = count;
                memcpy(afa, cfa, sizeof afa);
                memcpy(afe, cfe, sizeof afe);
                memcpy(af6, cf6, sizeof af6);
            } else if (run == 1) {
                cb = count;
                if (cb != ca) {
                    same_ab = 0;
                }
                for (k = 0; k < (int)ca; ++k) {
                    if (afa[k] != cfa[k] || afe[k] != cfe[k] ||
                        af6[k] != cf6[k]) {
                        same_ab = 0;
                    }
                }
            } else {
                cc = count;
                if (cc != ca) {
                    same_ac = 0;
                }
                for (k = 0; k < (int)ca; ++k) {
                    if (afa[k] != cfa[k] || afe[k] != cfe[k] ||
                        af6[k] != cf6[k]) {
                        same_ac = 0;
                    }
                }
            }
        }
        if (ca != 1) {
            printf("FAIL type1 base: want 1 entry got %u\n", ca);
            failures++;
        } else if (!same_ab) {
            printf("FAIL type1 base: output changed when the queue "
                   "record's copies were made to agree (%u vs %u) - "
                   "it is reading the queue record\n", ca, cb);
            failures++;
        } else if (same_ac) {
            printf("FAIL type1 base: output unchanged when the arm "
                   "record's coordinate moved (%u vs %u) - it is not "
                   "reading the arm record\n", ca, cc);
            failures++;
        } else {
            printf("ok type 1 reads its fields from the arm record\n");
        }
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all build tests pass\n");
    return 0;
}
