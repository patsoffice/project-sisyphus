/* Host parity tests for src/extents.c. Fixture bytes and expected
 * extents come from the independent Python model.
 *
 * ONE IMAGE, NOT C ARRAYS. The tables hold addresses now and every
 * read goes through SIS_AT, so the fixture is a single buffer with
 * sis_host_image pointing at it and the tables holding offsets into
 * it - which is what makes a CHASED path reachable from a host test at
 * all. It could not be while an entry was a native pointer squeezed
 * into four bytes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "extents.h"

#include "membus.h"
#include "memmap.h"

static int failures = 0;

/* The image, and where things sit in it. */
/* PAST $1EFFE, because the two type tables are not fields any more:
 * all nine of $1B12A's tables are its own instruction operands -
 * $1EFF6, $1EFFE, $1F006, $1F07A, $1F096, $1F0BA, $1F016, $401650
 * and $40098C. $800 covered this fixture's own addresses, which is
 * what $300, $310, $320 and $200 below were; the last two reach work
 * RAM, hence $401000. */
#define IMG_SIZE 0x401000u
static uint8_t image[IMG_SIZE];

#define R1 0x100u   /* a type 1 record */
#define R2 0x140u   /* a type 2 record */
#define R3 0x180u   /* a type $0F record, +$1A clear */
#define R4 0x1C0u   /* a type $0F record, +$1A of 2 */
#define W1 SIS_HUDREC_ADDR   /* $40098C, the type $2A records */
#define T1 SIS_EXTAB_T1_ADDR   /* $1EFF6, type 1's record pointers */
#define T2 SIS_EXTAB_T2_ADDR   /* $1EFFE, type 2's */
#define TF SIS_EXTAB_T0F_ADDR   /* $1F0BA, two entries */

static void put16(unsigned int off, uint16_t v)
{
    image[off] = (uint8_t)(v >> 8);
    image[off + 1] = (uint8_t)(v & 0xFFu);
}

static void put32(unsigned int off, uint32_t v)
{
    image[off] = (uint8_t)(v >> 24);
    image[off + 1] = (uint8_t)((v >> 16) & 0xFFu);
    image[off + 2] = (uint8_t)((v >> 8) & 0xFFu);
    image[off + 3] = (uint8_t)(v & 0xFFu);
}

static void check(const char *label, uint8_t type, uint8_t index,
                  const int16_t want[6])
{
    struct sis_extent_head rec;
    int i;

    memset(&rec, 0xAA, sizeof rec);
    rec.type = type;
    rec.index = index;
    sis_extents(&rec);
    for (i = 0; i < 6; i++) {
        /* BIG-ENDIAN, as the image holds them - see extents.c's
         * stores. Reading rec.v[i] directly was right while the
         * stores were struct writes and is byte-swapped now. */
        int16_t got = (int16_t)rd_be16((const uint8_t *)rec.v +
                                       (ptrdiff_t)i * 2);

        if (got != want[i]) {
            printf("FAIL %s: v[%d]=%d want %d\n", label, i,
                   got, want[i]);
            failures++;
            return;
        }
    }
    printf("ok %s\n", label);
}

int main(void)
{
    static const int16_t exp1[6] = {13, 29, 5, 19, 35, 11};
    static const int16_t exp2[6] = {5, 13, 3, 11, 19, 9};
    static const int16_t expF[6] = {0, 4, 6, 8, 12, 10};
    static const int16_t expF2[6] = {4, 8, 6, 4, 8, 6};
    static const int16_t expS[6] = {3, 5, 4, 3, 5, 4};
    static const int16_t exp0[6] = {0x7FFF, 0x7FFF, 0x7FFF,
                                    0x7FFF, 0x7FFF, 0x7FFF};
    static const int16_t expC[6] = {0, 0, 0, 0, 0, 0};

    memset(image, 0, sizeof image);
    sis_host_image = image;

    image[R4 + 0x1A] = 2;
    put16(R4 + 0x0C, 0x0004);
    put16(R4 + 0x10, 0x0008);
    put16(R4 + 0x14, 0x0006);
    put16(R1 + 0x0C, 0x0010);
    put16(R1 + 0x10, 0x0020);
    put16(R1 + 0x14, 0x0004);
    put16(R2 + 0x0C, 0x0008);
    put16(R2 + 0x10, 0x0010);
    put16(R2 + 0x14, 0x0002);
    put16(R3 + 0x0C, 0x0004);
    put16(R3 + 0x10, 0x0008);
    put16(R3 + 0x14, 0x0006);
    image[W1 + 0] = 0x00;
    image[W1 + 1] = 0x03;
    image[W1 + 2] = 0x00;
    image[W1 + 3] = 0x05;
    image[W1 + 4] = 0x00;
    image[W1 + 5] = 0x0C;
    put32(T1, R1);
    put32(T2, R2);
    put32(TF, R3);
    put32(TF + 4u, R4);

    check("type-0", 0, 0, exp0);
    check("type-1", 1, 0, exp1);
    check("type-2", 2, 0, exp2);
    check("type-comma", ',', 0, expC);
    check("type-star", '*', 0, expS);
    check("type-F", 0x0F, 0, expF);
    check("type-F-eq2", 0x0F, 1, expF2);

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all extents tests pass\n");
    return 0;
}
