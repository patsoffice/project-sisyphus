/* Extent writer: fill rec->v (offsets 2..12) from the type-indexed
 * tables. The final stores are minimum corner then minimum plus
 * size, and every path follows that shape: set the mins and the
 * three sizes, add the table base offsets to the mins, then add the
 * sizes for the max corner.
 *
 * EVERY READ GOES THROUGH SIS_AT, so a table address means the same
 * thing to a board and to a host test - see extents.h for why this
 * stopped being a pointer walk and what the repo carried while it was
 * one. */
#include "extents.h"

#include "membus.h"
#include "memmap.h"

/* The address a table's index names. */
static uint32_t entry(uint32_t tab, uint8_t idx)
{
    return rd_be32(SIS_AT(tab + (uint32_t)idx * 4u));
}

/* The box a record names, through the two indirections the ROM takes:
 * the record holds a cell address and the cell holds the box. */
static int32_t rd_inner(uint32_t rec, unsigned int off)
{
    return (int32_t)rd_be32(SIS_AT(rd_be32(SIS_AT(rec + off))));
}

static int16_t ext_w(uint32_t at)
{
    return (int16_t)rd_be16(SIS_AT(at));
}

static int16_t rd_sb(uint32_t at)
{
    return (int16_t)(int8_t)*SIS_AT(at);
}

static uint8_t rd_b(uint32_t at)
{
    return *SIS_AT(at);
}

/* THE SEVEN TABLES $1B12A INDEXES, each an instruction operand in
 * it and in nothing else's gift. Five are the extent pointer
 * tables the map already names; the other two are work-RAM record
 * arrays this routine reads directly.
 *
 * THE TYPE-$29 BASE IS $401650 AND NOT $401654. $1B272 is
 * `movea.l #0x401650,A4` and the three reads are its +4, +5 and
 * +6 displacements, so a base of $401654 is the ROM's base plus
 * one of its displacements folded in - which is how board_rsp.c
 * ended up with a THIRD spelling of the same block at $401658.
 * The displacements stay where the ROM has them.
 *
 * FLAT LITERAL rather than SIS_DRIVEREC_ADDR + $BB4: the ROM spells
 * it whole, and a derived base is what lets a fixture stage
 * somewhere the machine never reads. */
#define EXT_T29_RECS 0x401650u   /* $1B272, stride 16 */

void sis_extents(struct sis_extent_head *rec)
{
    int16_t mn0;
    int16_t mn1;
    int16_t mn2;
    int16_t sz0;
    int16_t sz1;
    int16_t sz2;
    uint32_t r;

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
        r = entry(rec->type == 1 ? SIS_EXTAB_T1_ADDR
                                 : SIS_EXTAB_T2_ADDR, rec->index);
        mn0 = (int16_t)(ext_w(r + 0x0Cu) - 3);
        mn1 = (int16_t)(ext_w(r + 0x10u) - 3);
        mn2 = (int16_t)(ext_w(r + 0x14u) + 1);
        sz0 = 6;
        sz1 = 6;
        sz2 = 6;
        break;
    case 4:
    case 0x0E: {
        int32_t inner;
        int16_t base;

        r = entry(rec->type == 4 ? SIS_EXTAB_T4_ADDR
                                 : SIS_EXTAB_T0E_ADDR, rec->index);
        inner = rd_inner(r, rec->type == 4 ? 0x58u : 0x3Au);
        base = rec->type == 4 ? (int16_t)0 : (int16_t)-8;
        sz2 = rec->type == 4 ? (int16_t)0x10 : (int16_t)0;
        if (inner == -1) {
            mn0 = -4;
            mn1 = -4;
            sz0 = 8;
            sz1 = 8;
        } else {
            uint32_t q = (uint32_t)inner;

            mn0 = rd_sb(q + 4u);
            mn1 = rd_sb(q + 5u);
            sz0 = rd_sb(q + 6u);
            sz1 = rd_sb(q + 7u);
        }
        mn0 = (int16_t)(mn0 + ext_w(r + 0x0Cu));
        mn1 = (int16_t)(mn1 + ext_w(r + 0x10u));
        mn2 = (int16_t)(base + ext_w(r + 0x14u));
        break;
    }
    case 0x29: {
        uint32_t i = (uint32_t)rec->index * 16u;

        /* Signed bytes: the ROM reads (char) before scaling.
         * The displacements are $1B282, $1B2A0 and $1B2AA: +4, +5
         * and +6 off the record this index names. */
        mn0 = (int16_t)(rd_sb(EXT_T29_RECS + i + 4u) * 8 + 2);
        mn1 = (int16_t)(rd_sb(EXT_T29_RECS + i + 5u) * 8 + 2);
        mn2 = ext_w(EXT_T29_RECS + i + 6u);
        sz0 = 4;
        sz1 = 4;
        sz2 = 0x14;
        break;
    }
    case 0x2A: {
        uint32_t i = (uint32_t)rec->index * 12u;

        mn0 = ext_w(SIS_HUDREC_ADDR + i);
        mn1 = ext_w(SIS_HUDREC_ADDR + i + 2u);
        mn2 = (int16_t)(ext_w(SIS_HUDREC_ADDR + i + 4u) - 8);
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
        uint32_t q;

        r = entry(SIS_EXTAB_T789_ADDR, rec->index);
        q = (uint32_t)rd_inner(r, 0x1Cu);
        if (rd_b(r + 0x1Au) == 2) {
            mn2 = -8;
            sz2 = 0;
        } else {
            mn2 = 0;
            sz2 = 6;
        }
        mn0 = rd_sb(q + 4u);
        mn1 = rd_sb(q + 5u);
        sz0 = rd_sb(q + 6u);
        sz1 = rd_sb(q + 7u);
        mn0 = (int16_t)(mn0 + ext_w(r + 0x0Cu));
        mn1 = (int16_t)(mn1 + ext_w(r + 0x10u));
        mn2 = (int16_t)(mn2 + ext_w(r + 0x14u));
        break;
    }
    case 0x0F:
        r = entry(SIS_EXTAB_T0F_ADDR, rec->index);
        if (rd_b(r + 0x1Au) == 2) {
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
        mn0 = (int16_t)(mn0 + ext_w(r + 0x0Cu));
        mn1 = (int16_t)(mn1 + ext_w(r + 0x10u));
        mn2 = ext_w(r + 0x14u);
        break;
    default: {
        /* Each arm chases its own record pointer, exactly like the
         * ROM; unlisted types never dereference. */
        uint32_t q;

        r = entry(SIS_DRIVETAB_ADDR, rec->index);
        mn0 = 0;
        mn1 = 0;
        mn2 = 0;
        switch (rec->type) {
        case 3:
        case 5:
        case 0x0A:
            q = (uint32_t)rd_inner(r, 0x3Eu);
            mn0 = rd_sb(q + 4u);
            mn1 = rd_sb(q + 5u);
            sz0 = rd_sb(q + 6u);
            sz1 = rd_sb(q + 7u);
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
            q = (uint32_t)rd_inner(r, 0x3Eu);
            mn0 = 0;
            mn1 = rd_sb(q + 4u);
            sz0 = 0x20;
            sz1 = rd_sb(q + 6u);
            mn2 = 0;
            sz2 = 0x28;
            break;
        case 0x0B:
        case 0x0C:
        case 0x0D: {
            int32_t inner = rd_inner(r, 0x3Eu);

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
                q = (uint32_t)inner;
                mn0 = rd_sb(q + 4u);
                mn1 = rd_sb(q + 5u);
                sz0 = rd_sb(q + 6u);
                sz1 = rd_sb(q + 7u);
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
        mn0 = (int16_t)(mn0 + ext_w(r + 0x0Cu));
        mn1 = (int16_t)(mn1 + ext_w(r + 0x10u));
        mn2 = (int16_t)(mn2 + ext_w(r + 0x14u));
        break;
    }
    }

    /* BIG-ENDIAN, NOT NATIVE, because a record is image bytes. These
     * were struct stores once, which is exact on a 68010 and wrong on
     * a little-endian host - and it mattered: sis_spawnrec fills a
     * scratch record here and then compares it against a ROM-WRITTEN
     * record through sis_boxover, which reads big-endian. One operand
     * from each convention cannot be compared off a board.
     *
     * The repo had a matched pair for each convention: sis_hitbox
     * with sis_boxover wrote and read big-endian, sis_extents with
     * sis_overlap wrote and read native. Retiring sis_hitbox left
     * this one mismatched, so the convention is settled here instead:
     * records are what the machine stores, and the machine is
     * big-endian. */
    wr_be16((uint8_t *)rec->v + 0, (uint16_t)mn0);
    wr_be16((uint8_t *)rec->v + 2, (uint16_t)mn1);
    wr_be16((uint8_t *)rec->v + 4, (uint16_t)mn2);
    wr_be16((uint8_t *)rec->v + 6, (uint16_t)(int16_t)(mn0 + sz0));
    wr_be16((uint8_t *)rec->v + 8, (uint16_t)(int16_t)(mn1 + sz1));
    wr_be16((uint8_t *)rec->v + 10, (uint16_t)(int16_t)(mn2 + sz2));
}
