/* Extent writer: fill rec->v (offsets 2..12) from the type-indexed
 * tables. The final stores are minimum corner then minimum plus
 * size, and every path follows that shape: set the mins and the
 * three sizes, add the table base offsets to the mins, then add the
 * sizes for the max corner.
 *
 * Tables hold records as big-endian bytes; pointer tables hold one
 * record address per index. Chasing paths (4, 6, 7, 8, 9, 0xB, 0xC,
 * 0xD, 0xE, 3, 5, 0xA) dereference those addresses and need live
 * ROM, so the host test covers only the direct paths (0, 1, 2,
 * ',', '*', 0xF, 0x29). */
#include "extents.h"

#include "membus.h"

static const uint8_t *chase(const uint8_t *p)
{
    return (const uint8_t *)(uintptr_t)rd_be32(p);
}

static int32_t rd_inner(const uint8_t *rec, unsigned int off)
{
    return (int32_t)rd_be32(chase(rec + off));
}

void sis_extents(struct sis_extent_head *rec, const struct sis_ext_tables *t)
{
    int16_t mn0;
    int16_t mn1;
    int16_t mn2;
    int16_t sz0;
    int16_t sz1;
    int16_t sz2;
    const uint8_t *r;

    switch (rec->type) {
    case 0:
        mn0 = 0x7FFF;
        mn1 = 0x7FFF;
        mn2 = 0x7FFF;
        sz0 = 0;
        sz1 = 0;
        sz2 = 0;
        break;
    case 1:
    case 2:
        r = rec->type == 1 ? t->eff6[rec->index] : t->effe[rec->index];
        mn0 = (int16_t)(rd_be16(r + 0x0C) - 3u);
        mn1 = (int16_t)(rd_be16(r + 0x10) - 3u);
        mn2 = (int16_t)(rd_be16(r + 0x14) + 1u);
        sz0 = 6;
        sz1 = 6;
        sz2 = 6;
        break;
    case 4:
    case 0x0E: {
        int32_t inner;
        int16_t base;

        r = rec->type == 4 ? t->f006[rec->index] : t->f07a[rec->index];
        inner = rd_inner(r, rec->type == 4 ? 0x58u : 0x3Au);
        base = rec->type == 4 ? (int16_t)0 : (int16_t)-8;
        sz2 = rec->type == 4 ? (int16_t)0x10 : (int16_t)0;
        if (inner == -1) {
            mn0 = -4;
            mn1 = -4;
            sz0 = 8;
            sz1 = 8;
        } else {
            const uint8_t *q = (const uint8_t *)(uintptr_t)inner;

            mn0 = (int16_t)(int8_t)q[4];
            mn1 = (int16_t)(int8_t)q[5];
            sz0 = (int16_t)(int8_t)q[6];
            sz1 = (int16_t)(int8_t)q[7];
        }
        mn0 = (int16_t)(mn0 + (int16_t)rd_be16(r + 0x0C));
        mn1 = (int16_t)(mn1 + (int16_t)rd_be16(r + 0x10));
        mn2 = (int16_t)(base + (int16_t)rd_be16(r + 0x14));
        break;
    }
    case 0x29: {
        unsigned int i = (unsigned int)rec->index * 16u;

        /* Signed bytes: the ROM reads (char) before scaling. */
        mn0 = (int16_t)((int16_t)(int8_t)t->w1658[i] * 8 + 2);
        mn1 = (int16_t)((int16_t)(int8_t)t->w1658[i + 1u] * 8 + 2);
        mn2 = (int16_t)rd_be16(t->w1658 + 2u + i);
        sz0 = 4;
        sz1 = 4;
        sz2 = 0x14;
        break;
    }
    case 0x2A: {
        unsigned int i = (unsigned int)rec->index * 12u;

        mn0 = (int16_t)rd_be16(t->w098c + i);
        mn1 = (int16_t)rd_be16(t->w098c + i + 2u);
        mn2 = (int16_t)(rd_be16(t->w098c + i + 4u) - 8u);
        sz0 = 0;
        sz1 = 0;
        sz2 = 0;
        break;
    }
    case 0x2C:
        mn0 = 0;
        mn1 = 0;
        mn2 = 0;
        sz0 = 0;
        sz1 = 0;
        sz2 = 0;
        break;
    case 7:
    case 8:
    case 9: {
        /* No -1 fallback on this path. */
        const uint8_t *q =
            (const uint8_t *)(uintptr_t)rd_inner(t->f096[rec->index],
                                                 0x1Cu);

        r = t->f096[rec->index];
        if (r[0x1A] == 2) {
            mn2 = -8;
            sz2 = 0;
        } else {
            mn2 = 0;
            sz2 = 6;
        }
        mn0 = (int16_t)(int8_t)q[4];
        mn1 = (int16_t)(int8_t)q[5];
        sz0 = (int16_t)(int8_t)q[6];
        sz1 = (int16_t)(int8_t)q[7];
        mn0 = (int16_t)(mn0 + (int16_t)rd_be16(r + 0x0C));
        mn1 = (int16_t)(mn1 + (int16_t)rd_be16(r + 0x10));
        mn2 = (int16_t)(mn2 + (int16_t)rd_be16(r + 0x14));
        break;
    }
    case 0x0F:
        r = t->f0ba[rec->index];
        if (r[0x1A] == 2) {
            mn0 = 0;
            mn1 = 0;
            sz0 = 0;
            sz1 = 0;
            sz2 = 0;
        } else {
            mn0 = -4;
            mn1 = -4;
            sz0 = 8;
            sz1 = 8;
            sz2 = 4;
        }
        /* The base adds run in both arms; +0x14 assigns. */
        mn0 = (int16_t)(mn0 + (int16_t)rd_be16(r + 0x0C));
        mn1 = (int16_t)(mn1 + (int16_t)rd_be16(r + 0x10));
        mn2 = (int16_t)rd_be16(r + 0x14);
        break;
    default: {
        /* Each arm chases its own record pointer, exactly like the
         * ROM; unlisted types never dereference. Chased arms need
         * live ROM (see header note) and stay out of host tests. */
        const uint8_t *q;

        r = t->f016[rec->index];
        mn0 = 0;
        mn1 = 0;
        mn2 = 0;
        switch (rec->type) {
        case 3:
        case 5:
        case 0x0A:
            q = (const uint8_t *)(uintptr_t)rd_inner(r, 0x3E);
            mn0 = (int16_t)(int8_t)q[4];
            mn1 = (int16_t)(int8_t)q[5];
            sz0 = (int16_t)(int8_t)q[6];
            sz1 = (int16_t)(int8_t)q[7];
            if (rec->type == 3) {
                mn2 = -0x10;
                sz2 = 0x10;
            } else if (rec->type == 5) {
                mn2 = 0;
                sz2 = 0x18;
            } else {
                mn2 = -8;
                sz2 = 0;
            }
            break;
        case 6:
            q = (const uint8_t *)(uintptr_t)rd_inner(r, 0x3E);
            mn0 = 0;
            mn1 = (int16_t)(int8_t)q[4];
            sz0 = 0x20;
            sz1 = (int16_t)(int8_t)q[6];
            mn2 = 0;
            sz2 = 0x28;
            break;
        case 0x0B:
        case 0x0C:
        case 0x0D: {
            int32_t inner = rd_inner(r, 0x3E);

            /* rd_inner spans the full int32 range, so -1 is
             * reachable; cppcheck's unsigned rd_be32 model
             * rules it out. */
            // cppcheck-suppress knownConditionTrueFalse
            if (inner == -1) {
                mn0 = 0;
                mn1 = 0;
                sz0 = 8;
                sz1 = 8;
                mn2 = -8;
                sz2 = 0;
            } else {
                q = (const uint8_t *)(uintptr_t)inner;
                mn0 = (int16_t)(int8_t)q[4];
                mn1 = (int16_t)(int8_t)q[5];
                sz0 = (int16_t)(int8_t)q[6];
                sz1 = (int16_t)(int8_t)q[7];
                mn2 = rec->type == 0x0C ? (int16_t)0 : (int16_t)-8;
                sz2 = rec->type == 0x0C ? (int16_t)0x10 : (int16_t)0x18;
            }
            break;
        }
        default:
            /* AN UNKNOWN TYPE IS NOT A ZERO BOX. The ROM sets its
             * first size from the index byte BEFORE the dispatch -
             * `sVar1 = param_1[1] * 4` ahead of a switch with no
             * default - so a type none of the cases name keeps that
             * width, and only the width.
             *
             * THE OTHER TWO SIZES ARE WHATEVER WAS IN THE REGISTERS.
             * Nothing writes them on this path, so +$A and +$C carry
             * the caller's leftovers; Ghidra names them unaff_D2w and
             * unaff_D3w, which is what an incoming register looks like
             * to a decompiler. Zero is as faithful as any other choice
             * and cannot be compared, so an unknown type is OUT OF
             * DOMAIN for a differential rather than a thing to match.
             * The width is reproducible and is reproduced. */
            sz0 = (int16_t)((int16_t)(int8_t)rec->index * 4);
            sz1 = 0;
            sz2 = 0;
            break;
        }
        mn0 = (int16_t)(mn0 + (int16_t)rd_be16(r + 0x0C));
        mn1 = (int16_t)(mn1 + (int16_t)rd_be16(r + 0x10));
        mn2 = (int16_t)(mn2 + (int16_t)rd_be16(r + 0x14));
        break;
    }
    }

    rec->v[0] = mn0;
    rec->v[1] = mn1;
    rec->v[2] = mn2;
    rec->v[3] = (int16_t)(mn0 + sz0);
    rec->v[4] = (int16_t)(mn1 + sz1);
    rec->v[5] = (int16_t)(mn2 + sz2);
}
