/* Host tests for src/slots.c. Scratch buffers stand in for the
 * work-RAM tables; the test checks counts, strides, indices, and
 * the marble extras. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dchain.h"
#include "memmap.h"
#include "records.h"   /* the record types, for fixtures that hold one */
#include "respawn.h"
#include "slots.h"
#include "collide.h"
#include "sysctl.h"    /* sis_watchdog_hook, for the $1ACE0 block */

/* THE PRESUPPORT BASES. sis_supflags takes no arguments, so its two
 * cells are wherever the map puts them: the display block, and the
 * extents at SIS_DRIVEREC_ADDR + $118C, which is $401C28.
 *
 * SF_T0 IS A ROM ADDRESS AND THAT IS THE POINT. sis_support ranks a
 * direction by a byte from the table $165C6 and $165D6 load as the
 * immediate $2398C. This fixture used to stage those eight bytes at
 * SF_EXT instead, because the port read them from there - so the
 * fixture and the port agreed with each other and not with the ROM,
 * and every `sup` vector passed while the board read scratch memory.
 * Staging at the ROM's own address is what stops the pair agreeing
 * privately. */
#define SF_DISP SIS_DISPBLOCK_ADDR
#define SF_EXT (SIS_HEIGHTGRID_ADDR)
#define SF_T0 SIS_SUPPORT_RANK_ADDR

/* The graph head the def_base walks start from. $2276E is a REAL one -
 * level 2's first entry, the address sis_marbplace singles out at
 * $15A9A - and the nearest/retarget blocks below stage their synthetic
 * six-byte entries there rather than at a fixture offset. They used to
 * use $40 inside a 256-byte array standing in for the whole address
 * space, which cannot tell a routine that reaches an absolute from one
 * that truncates it to a byte. */
#define SF_NODES 0x2276Eu
#define SF_ORDER (SF_EXT + 0x20u)
#define SF_IMAGE (SF_ORDER + 0x20u)

/* The cells sis_bounce reaches besides the display block: the sound
 * pair, and the two velocity-changed flags. $400666 and $400668 have
 * no map name - they are two bare bytes below the block - so they are
 * spelled here the way src/slots.c spells them. */
/* The nine cells sis_pubreq reaches, plus the pen emitter's twelve
 * table slices and its buffer. These replace a staged context whose
 * bases were chosen for convenience - the queue cursor at 0x130 and
 * its clamp at 0x310, two hundred bytes apart, where the board has
 * the clamp SEVEN bytes above the cursor. That spacing was only
 * possible while a context let the routine be pointed anywhere, which
 * is the same thing the extents-and-order pair was doing in the
 * support fixture. */
#define PT_DISP (SIS_DISPBLOCK_ADDR + 0x16u)
#define PT_REQ970 SIS_PUBREQ_CELLS_ADDR
#define PT_REQ974 (SIS_PUBREQ_CELLS_ADDR + 4u)
#define PT_H97E SIS_H97E_ADDR
#define PT_Q SIS_DISPQ_ADDR
#define PT_QCAP (SIS_DISPQ_ADDR + 7u)
#define PT_AW SIS_AWARDMAP_ADDR
#define PT_MAP (SIS_PENTAB_ADDR + 0x1A0u)
#define PT_COL (SIS_PENTAB_ADDR + 0x01Eu)
#define PT_ROW SIS_PENTAB_ADDR
#define PT_W0 (SIS_PENTAB_ADDR + 0x096u)
#define PT_W1 (SIS_PENTAB_ADDR + 0x04Au)
#define PT_W2 (SIS_PENTAB_ADDR + 0x0E2u)
#define PT_W3A (SIS_PENTAB_ADDR + 0x12Eu)
#define PT_W3B (SIS_PENTAB_ADDR + 0x154u)
#define PT_W3C (SIS_PENTAB_ADDR + 0x17Au)
#define PT_WELSE (SIS_PENTAB_ADDR + 0x0BCu)
#define PT_W3E (SIS_PENTAB_ADDR + 0x070u)
#define PT_W3F (SIS_PENTAB_ADDR + 0x108u)
#define PT_BUF SIS_RLINKS_ADDR

#define BNC_DIS SIS_SND_DISABLE_ADDR
#define BNC_LATCH SIS_SND_LATCH_ADDR
#define BNC_F66 0x400666u
#define BNC_F68 0x400668u

static int failures = 0;

/* A no-op watchdog, for a block whose image is smaller than $880000.
 * sis_watchdog_pet calls the hook INSTEAD of writing the cell, which is
 * exactly what a fixture with its own small buffer needs. */
static void cs_nowatch(void)
{
}

/* THE FULL HOST IMAGE, which every routine that lost its context now
 * needs: with no base to relocate, SIS_AT resolves to the real map
 * address and a small staged array cannot span it. calloc rather than
 * a static so `sizeof` is never tempting and the untouched pages cost
 * address space instead of memory, which is the reasoning the other
 * test files already write out.
 *
 * ABORTS ON FAILURE rather than returning. A per-block NULL check was
 * seven lines of boilerplate repeated a dozen times, and two of those
 * copies went in wrong on the way here - one into a struct
 * declaration, one into the wrong block entirely. A test binary that
 * cannot get four megabytes has nothing useful to report anyway. */
static uint8_t *host_image(void)
{
    uint8_t *m = calloc(SF_IMAGE, 1u);

    if (m == NULL) {
        printf("FAIL no memory for the host image\n");
        exit(1);
    }
    sis_host_image = m;
    return m;
}

static void host_release(uint8_t *m)
{
    free(m);
    sis_host_image = NULL;
}

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
}

static void put32(uint8_t *p, uint32_t off, uint32_t v)
{
    p[off] = (uint8_t)(v >> 24);
    p[off + 1] = (uint8_t)(v >> 16);
    p[off + 2] = (uint8_t)(v >> 8);
    p[off + 3] = (uint8_t)v;
}

static uint32_t get32(const uint8_t *p, uint32_t off)
{
    return ((uint32_t)p[off] << 24) | ((uint32_t)p[off + 1] << 16) |
           ((uint32_t)p[off + 2] << 8) | p[off + 3];
}

static void put16(uint8_t *p, uint32_t off, uint16_t v)
{
    p[off] = (uint8_t)(v >> 8);
    p[off + 1] = (uint8_t)v;
}

static uint16_t get16(const uint8_t *p, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)p[off] << 8) | p[off + 1]);
}

/* Support-scan fixture: zeroed display block with heights 3,
 * positions 100/200, sub-tiles 7, a zeroed marble-class slot
 * at height 0x100000, and the live order-table bytes. */
static void sup_base(uint8_t *mem, uint32_t disp, uint8_t *slot,
                     uint32_t t0)
{
    static const uint8_t order[8] = { 0, 0, 1, 2, 4, 0, 0x60, 0 };
    unsigned int i;

    memset(mem + disp, 0, 0x40);
    put16(mem, disp + 0x0A, 3);
    put16(mem, disp + 0x0C, 3);
    put16(mem, disp + 0x0E, 3);
    put16(mem, disp + 0x10, 3);
    put16(mem, disp + 0x12, 3);
    put16(mem, disp + 0x14, 3);
    put16(mem, disp + 0x16, 3);
    put16(mem, disp + 0x18, 3);
    put16(mem, disp + 0x2C, 100);
    put16(mem, disp + 0x2E, 200);
    put16(mem, disp + 0x30, 100);
    put16(mem, disp + 0x32, 200);
    put16(mem, disp + 0x34, 7);
    put16(mem, disp + 0x36, 7);
    memset(slot, 0, 0x100);
    slot[0x58] = 0x12;
    put32(slot, 0x14, 0x100000u);
    for (i = 0; i < 8; i++)
        mem[t0 + i] = order[i];
}

/* Bounce fixture: zeroed display block with heights 5,
 * positions 100/200, sub-tiles 7, snapshot sentinels, and
 * a slot carrying the given velocities. */
static void bnc_base(uint8_t *mem, uint32_t disp, uint8_t *slot,
                     int32_t vx, int32_t vy)
{
    unsigned int i;

    memset(mem + disp, 0, 0x40);
    for (i = 0; i < 8; i++)
        put16(mem, disp + 0x0A + i * 2, 5);
    put16(mem, disp + 0x2C, 100);
    put16(mem, disp + 0x2E, 200);
    put16(mem, disp + 0x30, 100);
    put16(mem, disp + 0x32, 200);
    put16(mem, disp + 0x34, 7);
    put16(mem, disp + 0x36, 7);
    put32(mem, disp + 0x1A, 0xAAAAAAAAu);
    put32(mem, disp + 0x1E, 0xBBBBBBBBu);
    memset(slot, 0, 0x20);
    put32(slot, 0, (uint32_t)vx);
    put32(slot, 4, (uint32_t)vy);
}

/* Foe-engine fixture: live display bitmap, step, and
 * award tables at fixed offsets. Layout: disp 0x100,
 * bitmap 0x200, step X 0x220, step Y 0x240, award shorts
 * 0x260, award longs 0x280. */
/* THE NINE t789 RECORDS AT THEIR REAL BASE. $193E8 loads $401890 as an
 * immediate, so sis_foe_overlap and sis_collide no longer take the
 * array and a fixture cannot put it at $800. The base falls inside
 * sis_cells, which the memmap overlap check established when a
 * separate cell was tried for it, so it is spelled cells-relative. */
#define F_T789 (SIS_T789REC_ADDR)

static void foe_tables(uint8_t *mem)
{
    static const uint8_t t0[32] = {
        0xFF, 0xFF, 0xC7, 0x39, 0xC3, 0x99, 0xC3, 0x89,
        0xC0, 0x8F, 0xC0, 0x0F, 0xC7, 0x0F, 0xC3, 0x01,
        0xC1, 0x71, 0xC0, 0x31, 0xC7, 0xF1, 0xC3, 0xF1,
        0xC0, 0x11, 0xC0, 0x01, 0xFF, 0xFF, 0xFF, 0xFF,
    };
    static const uint8_t t1[32] = {
        0x04, 0x00, 0x03, 0xB3, 0x02, 0xCD, 0x01, 0x88,
        0x00, 0x00, 0xFE, 0x78, 0xFD, 0x33, 0xFC, 0x4D,
        0xFC, 0x00, 0xFC, 0x4D, 0xFD, 0x33, 0xFE, 0x78,
        0x00, 0x00, 0x01, 0x88, 0x02, 0xCD, 0x03, 0xB3,
    };
    static const uint8_t t2[32] = {
        0x00, 0x00, 0x01, 0x88, 0x02, 0xCD, 0x03, 0xB3,
        0x04, 0x00, 0x03, 0xB3, 0x02, 0xCD, 0x01, 0x88,
        0x00, 0x00, 0xFE, 0x78, 0xFD, 0x33, 0xFC, 0x4D,
        0xFC, 0x00, 0xFC, 0x4D, 0xFD, 0x33, 0xFE, 0x78,
    };
    unsigned int i;

    /* THE REAL CELLS. All three were $19460's and $19976's own
     * immediates, which those routines load themselves now: the solid
     * map at $24496 and the two step tables at $244B6 and $244D6,
     * named sis_solidmap, sis_stepx and sis_stepy. Staging at
     * $200/$220/$240 proved only that each routine reads whatever
     * table the fixture handed it. Callers need the big host image. */
    for (i = 0; i < 32; i++)
        mem[SIS_SOLIDMAP_ADDR + i] = t0[i];
    for (i = 0; i < 32; i++) {
        mem[SIS_STEPX_ADDR + i] = t1[i];
        mem[SIS_STEPY_ADDR + i] = t2[i];
    }
}

/* The award tables AT THEIR REAL ADDRESSES, split out of foe_tables
 * because only the blocks that reach sis_award need them and those are
 * the only ones that have to carry the four-megabyte image.
 *
 * They used to ride at $260 and $280, reached through struct sis_foe's
 * and struct sis_snatch's `.t2` and `.t3`. sis_award dropped `mem` and
 * its three address arguments - $15C1A pushes only an index and a slot,
 * and $285C2/$285DE load the tables as immediates - so a fixture
 * staging anywhere but $23CD4 and $23CF6 tests nothing about which
 * table the routine reads, which is the point of having moved them. */
static void award_tables(uint8_t *mem)
{
    static const uint8_t aw2[32] = {
        0x00, 0xFA, 0x01, 0xF4, 0x02, 0xEE, 0x03, 0xE8,
        0x05, 0xDC, 0x07, 0xD0, 0x09, 0xC4, 0x0B, 0xB8,
        0x0D, 0xAC, 0x0F, 0xA0, 0x11, 0x94, 0x13, 0x88,
        0x15, 0x7C, 0x17, 0x70, 0x00, 0x00, 0x00, 0x00,
    };
    static const uint32_t aw3[16] = {
        0x00022386u, 0x00022392u, 0x0002239Eu, 0x000223AAu,
        0x000223B6u, 0x000223C2u, 0x000223CEu, 0x000223DAu,
        0x000223E6u, 0x000223F2u, 0x000223FEu, 0x0002240Au,
        0x00022416u, 0x00022422u, 0x0002242Eu, 0x0002243Au,
    };
    unsigned int i;

    for (i = 0; i < 32; i++)
        mem[SIS_AWARDDELTA_ADDR + i] = aw2[i];
    for (i = 0; i < 16; i++)
        put32(mem, SIS_AWARDLONG_ADDR + i * 4, aw3[i]);
}

/* Catch-scan fixture: display longs, published marble point,
 * level byte, and one live record with a box table.
 *
 * THE REAL CELLS, as tlt_base below already does. sis_caught reaches
 * $400394, the five display cells and the four records at $401302
 * absolutely now, so the old $100/$500/$10 scratch would be staging
 * addresses nothing reads. The box descriptor stays in low scratch
 * because the record's own seq_cur is what points at it - that one IS
 * the fixture's choice, which is the whole difference. */
#define SNR_REC0 SIS_ACTOR_ADDR
#define SNR_SLOT 0x800u
#define SNR_SAVE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_x))
#define SNR_SAVE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_y))
#define SNR_PUB_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x))
#define SNR_PUB_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y))
#define SNR_NORM (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.norm))

static void snr_base(uint8_t *mem, uint16_t lvl)
{
    memset(mem + SIS_DISPBLOCK_ADDR, 0, sizeof(struct sis_dispblock));
    memset(mem + SNR_REC0, 0,
           (size_t)SIS_ACTOR_COUNT * SIS_ACTOR_STRIDE);
    memset(mem + SNR_SLOT, 0, sizeof(struct sis_player_rec));
    memset(mem, 0, 0x400);
    put32(mem, SNR_SAVE_X, 0x11111111u);
    put32(mem, SNR_SAVE_Y, 0x22222222u);
    put16(mem, SNR_PUB_X, 403);
    put16(mem, SNR_PUB_Y, 403);
    put16(mem, SNR_NORM, 505);
    /* A WORD: $158B0 tests the whole disable cell, so both bytes
     * have to be clear for a staged sound to come out. */
    put16(mem, SIS_SND_DISABLE_ADDR, 0);
    mem[SIS_SND_LATCH_ADDR] = 0;
    /* $14E9E compares the whole $400394 word, so the level
     * cell is a word here too. */
    put16(mem, SIS_LEVEL_ADDR, lvl);
}

static void snr_marble(uint8_t *mem, uint8_t mode, uint8_t idx)
{
    uint8_t *slot = mem + SNR_SLOT;

    slot[0x1A] = mode;
    slot[0x19] = idx;
    put32(slot, 0, 0x10000u);
    put32(slot, 4, 0x20000u);
    put32(slot, 0x0C, 0xAAAu);
    put32(slot, 0x10, 0xBBBu);
}

/* A record's +0x58 is a pointer TO A POINTER: $14EF8 loads it
 * and $14EFC loads again through the result, and only that
 * second value is tested against -1. So +0x58 names the cell at
 * 0x300, and 0x300 holds either the descriptor base or -1. */
static void snr_desc(uint8_t *mem, uint8_t bx, uint8_t by,
                     uint8_t bw, uint8_t bh)
{
    /* The cell points somewhere OTHER than itself, and the bytes
     * a single dereference would have read are poisoned with a
     * box far from the marble. So a port that dereferences once
     * misses every catch instead of quietly agreeing. */
    put32(mem, 0x300, 0x320u);
    mem[0x304] = 0x7F;
    mem[0x305] = 0x7F;
    mem[0x306] = 1;
    mem[0x307] = 1;
    mem[0x324] = bx;
    mem[0x325] = by;
    mem[0x326] = bw;
    mem[0x327] = bh;
}

/* The -1 sentinel lives in the indirection cell, not in +0x58. */
static void snr_nodesc(uint8_t *mem)
{
    put32(mem, 0x300, 0xFFFFFFFFu);
}

static void snr_rec(uint8_t *mem, unsigned int i, uint8_t live,
                    uint8_t mode, uint16_t px, uint16_t py,
                    uint16_t pz, uint32_t box, uint16_t l56)
{
    uint32_t r = SNR_REC0 + (uint32_t)i * SIS_ACTOR_STRIDE;

    mem[r + 0x18u] = live;
    mem[r + 0x1Au] = mode;
    put16(mem, r + 0x0Cu, px);
    put16(mem, r + 0x10u, py);
    put16(mem, r + 0x14u, pz);
    put32(mem, r + 0x58u, box);
    put16(mem, r + 0x56u, l56);
}

/* Tilt fixture: zeroed display block with heights 5,
 * sub-tiles 0, and a slot carrying the given velocities.
 *
 * BOTH CELLS ARE AT THEIR REAL ADDRESSES, because sis_tilt reads
 * them out of the map rather than off a context: the block is
 * sis_dispblock and the order table sis_tilttab, where they were
 * 0x100 and 0x300 before. It stages everything it touches, so the
 * caller does not clear the image between rows - which is the point
 * of the change, the span now reaching past four megabytes. */
static void tlt_base(uint8_t *mem, uint8_t *slot, int32_t vx, int32_t vy)
{
    /* The real $23D40 bytes, and sixteen of them deliberately: five
     * table words then the first of the long pointers at $23D4A,
     * because an unmasked index of 5 or above reads into those and
     * the port must see what the ROM sees. */
    static const uint8_t t0bytes[16] = {
        0x30, 0x00, 0x2C, 0x00, 0x28, 0x00, 0x24, 0x00,
        0x20, 0x00, 0x00, 0x02, 0x3D, 0x9A, 0x00, 0x02,
    };
    unsigned int i;

    memset(mem + SIS_DISPBLOCK_ADDR, 0, 0x40);
    for (i = 0; i < 8; i++)
        put16(mem, SIS_DISPBLOCK_ADDR + 0x0A + i * 2, 5);
    for (i = 0; i < 16; i++)
        mem[SIS_TILTTAB_ADDR + i] = t0bytes[i];
    /* The sub.b complement can land on a NEGATIVE table index,
     * which the 68k reaches by sign-extending the word index.
     * Index -121 is the one a sub-tile of $80 selects; give it a
     * value so the gate's outcome shows up in the velocity
     * instead of adding a zero. */
    put16(mem, SIS_TILTTAB_ADDR - 242, 0x1234);
    memset(slot, 0, 0x20);
    put32(slot, 0, (uint32_t)vx);
    put32(slot, 4, (uint32_t)vy);
}

/* Staging for sis_foestep, mirroring diff_15148.rhai. The foe
 * table base is the subject foe, the target player sits clear of
 * it, and the count word is pinned to 0 so the target scan arm 0
 * ends in returns at once and leaves arm 0's own stores alone. */
/* Above $2000, clear of the respawn fixture's own layout: arm 5
 * runs sis_rspawn, and a zeroed respawn context is NOT inert -
 * it reaches sis_rnear through a null and takes a SEGV - so this
 * shares atl_rsp_init's staging rather than inventing one. */
#define FS_FOE 0x2000u
#define FS_PLAY 0x2200u
/* $1EFF6 is sis_extab_t1 and sis_foestep reads it there; this was
 * `fs.eff6`, staged at $2400 where nothing reads. */
#define FS_WAY 0x2420u
#define FS_CNT 0x2440u
/* FS_EEF8 stood here at $2460 and nothing ever wrote it; sis_velfold
 * reads $1EEF8 for itself. */
#define FS_SDIS 0x24A0u
#define FS_SLATCH 0x24A2u
#define FS_LVL 0x24A4u
#define FS_TERM 0x2500u
#define FS_TAB 0x2600u
#define FS_SAVEX 0x2640u
#define FS_SAVEY 0x2644u
#define FS_SEQ 0x2660u
#define FS_PK 0x2700u
#define FS_SIGHT 0x2800u
/* sis_seqstep stores ROM sequence addresses such as $20C18 into
 * the slot, and sis_150d0's sight scan follows one as a mem
 * offset, so this image has to span that far or the follow runs
 * off the end. The bytes there are zero rather than the ROM's
 * table, which the scan reads without complaint.
 *
 * Past $400000 as well, because sis_1778e - reached here from
 * sis_1725a - publishes the display pair absolutely, and this block
 * arms sis_host_image with this array. Same shape as the $1983C
 * fixture's mem below: .bss, so the untouched middle is never paged
 * in, and the one memset is at block entry.
 *
 * The top is the ROW RECORDS' reach: sis_1844a walks 36 $10 records
 * from sis_cells+$BB4, ending at +$DF4 - which is exactly where the
 * type 7/8/9 array begins, the two arrays abutting as the map's note
 * for this region describes.
 *
 * sis_acidall's seven $42 records from +$9E6 end at +$BB4, so the
 * eighth its walk test stages to prove the walk STOPS is the first row
 * record. The two tests share that cell and each stages it. */
/* PAST THE PLAYFIELD NOW, because sis_150d0 ends in sis_sight and the
 * height query under it is sis_177f8, which reads the tile word through
 * $A00000 where the retired sis_height took a base from its context.
 * Same .bss argument as the rest of this note: the untouched middle is
 * never paged in. */
#define FS_MEMSZ (SIS_PLAYFIELD_ADDR + 0x2000u)

/* A foe slot with nothing set but the fields an arm reads. */
static void fs_foe(uint8_t *mem, uint8_t mode)
{
    memset(mem + FS_FOE, 0, 0x62);
    mem[FS_FOE + 0x18u] = 1;
    mem[FS_FOE + 0x1Au] = mode;
    put32(mem, FS_FOE + 0x4Au, FS_WAY);
    put32(mem, FS_FOE + 0x4Eu, FS_WAY);
    put16(mem, FS_CNT, 0);
}

/* A foe inside the chase window, the staging j11 and after share:
 * a mode the chase accepts, a +$27 of 6 so the hop byte is index 0,
 * and a +$56 of 0 so $1EFF6[0] names the target. */
static void fs_chase(uint8_t *mem, uint8_t mode)
{
    fs_foe(mem, mode);
    mem[FS_FOE + 0x25u] = 10;
    mem[FS_FOE + 0x27u] = 6;
    put16(mem, FS_FOE + 0x56u, 0);
}

/* A target that passes all five gates of the match, at the deltas
 * asked for. The foe's own position longs are zero out of fs_foe, so
 * the target's ARE the deltas. */
static void fs_target(uint8_t *mem, uint32_t ground, uint32_t dx,
                      uint32_t dy)
{
    memset(mem + FS_PLAY, 0, 0xE2);
    mem[FS_PLAY + 0x18u] = 1;
    mem[FS_PLAY + 0x1Au] = 0;
    mem[FS_PLAY + 0x1Bu] = 0;
    mem[FS_PLAY + 0x36u] = 0;
    put32(mem, FS_PLAY + 0x14u, ground);
    put32(mem, FS_PLAY + 0x0Cu, dx);
    put32(mem, FS_PLAY + 0x10u, dy);
}

/* A waypoint entry: x, y, and the signed link the advance
 * scales by 4 from the head. */
static void fs_way(uint8_t *mem, unsigned int i, int8_t x, int8_t y,
                   int8_t link)
{
    mem[FS_WAY + i * 4u] = (uint8_t)x;
    mem[FS_WAY + i * 4u + 1u] = (uint8_t)y;
    mem[FS_WAY + i * 4u + 2u] = (uint8_t)link;
    mem[FS_WAY + i * 4u + 3u] = 0;
}

/* Staging for sis_foetarget, laid out the way diff_15670.rhai
 * lays out the board: two player slots a $E2 stride apart, the
 * count word with its own low byte as the counter, four foe
 * slots on a $60 stride, and a waypoint pair for sis_seqstep. */
#define FT_PLAY 0x100u
#define FT_CNT 0x400u
#define FT_FOES 0x800u
#define FT_WAY 0x1000u

/* Zero every field a case reads on both player slots, so a case
 * meaning to stage one candidate stages exactly one. */
static void ft_clear_players(uint8_t *mem)
{
    unsigned int k;

    for (k = 0; k < 2; k++) {
        uint32_t p = FT_PLAY + k * 0xE2u;

        put32(mem, p, 0);
        put32(mem, p + 4u, 0);
        put32(mem, p + 0x0Cu, 0);
        put32(mem, p + 0x10u, 0);
        mem[p + 0x18u] = 0;
        mem[p + 0x19u] = 0;
        mem[p + 0x1Au] = 0;
        mem[p + 0x1Bu] = 0;
        mem[p + 0x36u] = 0;
    }
}

/* A player slot that passes every test unless an argument says
 * otherwise: live, the given class, mode, +0x36 and speed. */
static void ft_player(uint8_t *mem, uint32_t p, uint8_t idx, uint8_t mode,
                      uint8_t cls, uint8_t f36, uint32_t speed, uint32_t x)
{
    put32(mem, p, speed);
    put32(mem, p + 4u, 0);
    put32(mem, p + 0x0Cu, x);
    put32(mem, p + 0x10u, 0);
    mem[p + 0x18u] = 1;
    mem[p + 0x19u] = idx;
    mem[p + 0x1Au] = mode;
    mem[p + 0x1Bu] = cls;
    mem[p + 0x36u] = f36;
}

/* The other three foes dead, so nothing holds an index unless a
 * case says so. Foe 0 is the subject and is staged separately. */
static void ft_clear_foes(uint8_t *mem)
{
    unsigned int k;

    for (k = 1; k < 4; k++) {
        uint32_t f = FT_FOES + k * 0x60u;

        mem[f + 0x18u] = 0;
        mem[f + 0x1Au] = 0;
        put16(mem, f + 0x56u, 0);
    }
}

/* The subject foe at the origin, +0x56 poisoned so a routine
 * that stored nothing is caught, +0x1A and +0x5C clear so mode 1
 * and a sis_seqstep call both show up. */
static void ft_subject(uint8_t *mem, uint8_t cls)
{
    put32(mem, FT_FOES + 0x0Cu, 0);
    put32(mem, FT_FOES + 0x10u, 0);
    mem[FT_FOES + 0x18u] = 1;
    mem[FT_FOES + 0x1Au] = 0;
    mem[FT_FOES + 0x1Bu] = cls;
    put32(mem, FT_FOES + 0x4Au, FT_WAY);
    put16(mem, FT_FOES + 0x56u, 0x5A5Au);
    put32(mem, FT_FOES + 0x5Cu, 0);
    mem[FT_WAY] = 0;
    mem[FT_WAY + 1u] = 0;
}

/* Lay out a waypoint list for sis_waynear: n four-byte entries
 * of signed x/y at mem+off, an $FF/$FF terminator after them,
 * and the slot's +0x4E pointing at the list. */
static void way_list(uint8_t *mem, uint32_t off, uint8_t *slot,
                     const int8_t *pairs, unsigned int n)
{
    unsigned int i;

    for (i = 0; i < n; i++) {
        size_t o = (size_t)off + (size_t)i * 4u;

        mem[o] = (uint8_t)pairs[(size_t)i * 2u];
        mem[o + 1u] = (uint8_t)pairs[(size_t)i * 2u + 1u];
        mem[o + 2u] = 0;
        mem[o + 3u] = 0;
    }
    mem[(size_t)off + (size_t)n * 4u] = 0xFF;
    mem[(size_t)off + (size_t)n * 4u + 1u] = 0xFF;
    put32(slot, 0x4E, off);
}

/* Position the slot in tile units and poison +0x4A, so a port
 * that stored nothing would be caught rather than pass. */
static void way_pos(uint8_t *slot, int16_t x, int16_t y)
{
    put32(slot, 0x0C, (uint32_t)((int32_t)x << 19));
    put32(slot, 0x10, (uint32_t)((int32_t)y << 19));
    put32(slot, 0x4A, 0x5A5A5A5Au);
}

static void check_bank(const char *label, const uint8_t *base,
                       unsigned int count, unsigned int stride, int marble)
{
    unsigned int i;

    for (i = 0; i < count; ++i) {
        const uint8_t *p = base + (size_t)(i * stride);

        if (p[0x19] != (uint8_t)i) {
            printf("FAIL %s slot %u: index %u\n", label, i, p[0x19]);
            failures++;
        }
        if (p[0x18] != 0) {
            printf("FAIL %s slot %u: status %u\n", label, i, p[0x18]);
            failures++;
        }
        if (marble) {
            for (unsigned int k = 0; k < 4; ++k) {
                if (p[0x0C + k] != 0 || p[0x10 + k] != 0) {
                    printf("FAIL %s slot %u: long not zero\n",
                           label, i);
                    failures++;
                }
            }
            if (p[0x1F] != 0) {
                printf("FAIL %s slot %u: flag %u\n", label, i, p[0x1F]);
                failures++;
            }
        }
    }
    printf("ok %s\n", label);
}

/* Marble dispatch fixtures: a 0x4000 work image (marble
 * slots live at 0x2000+), the R stepper map copied from
 * tests/test_respawn.c, the H shell map from
 * tests/models/shell121b8_model.py, and the atl scratch
 * cells from tests/models/atl_model.py. Every expected
 * value below is a model vector from that file. */
#define R_BASE0 0x0800u
#define R_Q3BC 0x1300u
#define R_T1E2 0x1320u
#define R_G462 0x1340u
#define R_G466 0x1344u
#define R_G472 0x1348u
/* THE REAL PUBLISH CELLS, not fixture ones. sis_rbab2 and the
 * quantize behind it write $400690 through $4006A2 absolutely, so a
 * fixture that staged the readers somewhere else would have the
 * publish and its readers looking at two different blocks - which is
 * the split test_respawn.c's own note describes. R_G690 through
 * R_G698 were $1350..$1358. */
#define R_G690 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x))
#define R_G692 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y))
#define R_G694 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.norm))
#define R_G696 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x))
#define R_G698 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y))
/* THE REAL HEIGHT WORD, which was $135A. sis_rscroll reads $40097E
 * absolutely now, so a fixture cell here would be staged and never
 * read - and the fold would run against whatever the real cell holds,
 * which is how a stale $10C4 sent sis_sight off the end of its walk.
 * sis_1778e already reached it this way; test_respawn names it
 * SIS_H97E_ADDR for the same reason. */
#define R_H97E SIS_H97E_ADDR
#define R_IDX 0x135Eu
#define R_TABE 0x1360u
#define R_C38 0x1510u
#define R_C42 0x151Au
#define R_C36 0x150Eu
#define R_C2C 0x1504u
#define R_WIN 0x1700u
#define R_EXTB 0x1400u
#define R_E1C28 0x1500u
#define R_T65A 0x1560u
#define R_ED0A 0x1600u
#define R_EB3A 0x1620u
#define R_ED36 0x1640u
#define R_ED62 0x1660u
#define R_T76E 0x1680u
#define R_STP0 0x16A0u
#define R_STP1 0x16ACu
#define R_PIB 0x16C0u
#define R_R2B 0x1800u
#define R_R3B 0x1900u
#define R_KQ 0x1A00u
#define R_KT1 0x1A20u
#define R_KCNT 0x1A40u
#define R_KACC 0x1A42u
#define R_KT2 0x1A44u
#define R_KT3 0x1A60u
#define R_KBASE 0x1A80u
#define R_LVL 0x1AA0u
#define R_NSL 0x1AA2u
#define R_G6A2 0x1AB0u
#define R_G6A4 0x1AC2u
#define R_G6A6 0x1AC4u
#define R_M69E 0x1AC6u
#define R_DIS 0x70u
#define R_LATCH 0x71u
#define R_ROM0 0x600u
#define R_TREQ 0x900u
#define R_TRECC 0x980u
#define R_TRECT 0x940u
#define R_RSTATE 0x0A00u
#define R_RFLAGS 0x0A02u
#define R_RTIMER 0x0A04u
#define R_RREC 0x0B00u
#define R_RSTAB 0x0E00u
#define R_ANIM0 0x1100u

#define H_BASE0 0x0800u
/* H_AC6T, H_AD6T, H_C5ET, H_G684, H_G688 and H_G68C stood here at
 * $1300 through $1508. They named nothing: the fixture handed them to
 * struct sis_rsp_fwd and never wrote a byte at any of them. The struct is
 * collapsed and src/t6g.c reaches the real cells. */
/* THE REAL PUBLISH CELLS here too, for the reason R_G690 gives.
 * These were $150C..$1512, with g698 aliased onto g696 - a tell that
 * the fixture never meant them as distinct cells. */
#define H_G690 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x))
#define H_G692 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y))
#define H_G694 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.norm))
#define H_G696 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x))
#define H_G698 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y))
#define H_DISQ 0x151Cu
#define H_LATCH 0x151Au
/* H_CNT394 stood at $1514 and went the same way: the level word is
 * SIS_LEVEL_ADDR and the routines read it there. */
#define H_CNT396 0x151Eu
#define H_QTAB 0x1520u
#define H_T1TAB 0x1540u
#define H_T2TAB 0x1560u
#define H_T3TAB 0x1580u
#define H_CNT39C 0x15A0u
#define H_TABE 0x10C8u
#define H_RSTATE 0x10C0u
/* The real height word again; see R_H97E. This was $10C4. */
#define H_H97E SIS_H97E_ADDR
#define H_G462 0x10CCu
#define H_G466 0x10D0u
#define H_G472 0x10D4u
#define H_G6A2 0x10D6u
#define H_G6A4 0x1D36u
#define H_G6A6 0x1D38u
#define H_C38 0x10DCu
#define H_C42 0x10DEu
#define H_C36 0x10E0u
#define H_C2C 0x10E2u
#define H_M69E 0x10E4u
#define H_D3F4 0x10E8u
#define H_D3FC 0x10F0u
#define H_EEF8 0x1D10u
#define H_W69A 0x1D44u
#define H_W69C 0x1D46u
#define H_STATE390 0x1D48u
#define H_BA3BA 0x1D4Au
#define H_HUD 0x1D50u
#define H_EXTC 0x1D70u
#define H_IDX 0x0E24u
#define H_NSL 0x0E20u
#define H_SUPT0 0x1DB0u
#define H_F666 0x1E90u
#define H_F668 0x1E92u

/* THE REAL BASE: sis_158cc reaches its two records at sis_marbrec now
 * rather than taking the base, so a fixture address would be staged for
 * nothing. ATL_MEMSZ spans it. */
#define A_MARB0 SIS_MARBREC_ADDR
#define A_MARB1 (SIS_MARBREC_ADDR + 0x7Cu)
#define A_WBASE 0x2700u
/* The same table again - this was `mv.eff6` at $2B00. */
#define A_MEEF8 0x2B20u
#define A_ACCFLAG 0x2B42u
#define A_COUNT 0x2B43u
#define A_RECLIST 0x2400u
#define A_MOVEREC 0x3000u
#define A_MOVETAB 0x3100u
#define A_PIBREC 0x2B50u
#define A_SIGHTB 0x3D00u
/* SPANS THE DISPLAY BLOCK, because these eight images reach
 * sis_121b8 through sis_158cc and sis_tilt reads sis_dispblock at
 * $40066A absolutely now. At 0x4000 that read was four megabytes
 * past the end and ASan said SEGV - the same thing the "stale base"
 * notes below describe, arriving by a second route. GROWN RATHER
 * THAN MOVED TO CALLOC, like the $13ADE block: every `memset(
 * atl_mem, 0, sizeof atl_mem)` in those eight stays correct, where
 * a pointer would silently make each one 8. The staged cells all
 * sit under $4000 and do not move, and a zeroed block means the
 * tilt's gates all shut, so no vector here changes. */
/* The top is the MARBLE RECORDS' now, not the display block's:
 * sis_158cc reaches its two $7C records at sis_marbrec, which end where
 * sis_cells begins.
 *
 * AND THEN THE DRIVE RECORDS', one routine later. sis_proxwalk dropped
 * its `rec`/`nrec` pair and walks its own 25 records from the base of
 * sis_cells on a $56 stride, which reaches $40130A - about 2.2KB past
 * a top that stopped at $400AAC. ASan caught it as a
 * global-buffer-overflow in sis_proxwalk under sis_121b8 under
 * sis_158cc, which is the third time this bound has lagged a repoint
 * and the reason the span is now written as "the highest thing any
 * reader reaches" rather than as the last one that moved. */
/* And past the playfield, for sis_158cc's reach into sis_sight; see
 * FS_MEMSZ above. */
#define ATL_MEMSZ (SIS_PLAYFIELD_ADDR + 0x2000u)

static void atl_rsp_init(struct sis_respawn *t)
{
    memset(t, 0, sizeof *t);
    t->anim0 = R_ANIM0;
    t->scr062 = 0x1B00u;
    t->scr_fd2 = 0x1B10u;
    t->scr_faa = 0x1B20u;
    t->scr_fb6 = 0x1B30u;
    t->scr_15f = 0x1B40u;
    t->base0 = R_BASE0;
    t->q3bc = R_Q3BC;
    t->t1e2 = R_T1E2;
    t->dis = R_DIS;
    t->latch = R_LATCH;
    t->g462 = R_G462;
    t->g466 = R_G466;
    t->g472 = R_G472;
    t->tab1e = R_TABE;
    t->d3f4 = 0x1380u;
    t->d3fc = 0x1390u;
    t->g690 = R_G690;
    t->g692 = R_G692;
    t->g694 = R_G694;
    t->g696 = R_G696;
    t->g698 = R_G698;
    t->h97e = R_H97E;
    t->state = R_RSTATE;
    t->win = R_WIN;
    t->extb = R_EXTB;
    t->t65a = R_T65A;
    t->ed0a = R_ED0A;
    t->eb3a = R_EB3A;
    t->ed36 = R_ED36;
    t->ed62 = R_ED62;
    t->t76e = R_T76E;
    t->stp0 = R_STP0;
    t->stp1 = R_STP1;
    t->outb = R_E1C28;
    t->pib = R_PIB;
    t->g6a2 = R_G6A2;
    t->g6a4 = R_G6A4;
    t->g6a6 = R_G6A6;
    t->c38 = R_C38;
    t->c42 = R_C42;
    t->c36 = R_C36;
    t->c2c = R_C2C;
    t->m69e = R_M69E;
    t->idx = R_IDX;
    t->r2b = R_R2B;
    t->r3b = R_R3B;
    t->nslots = R_NSL;
    /* No kill staging: struct sis_kill is gone. See slots.h. */
    t->req.state = R_RSTATE;
    t->req.flags = R_RFLAGS;
    t->req.timer = R_RTIMER;
    t->req.rec = R_RREC;
    t->req.rstab = R_RSTAB;
    t->req.scr0b = 0x1D766u;
    t->req.scr0d = 0x1D7ACu;
    t->req.script.dis = R_DIS;
    t->req.script.latch = R_LATCH;
    t->req.script.rom0 = R_ROM0;
    t->req.script.base = R_BASE0;
    t->req.script.nslots = R_NSL;
    t->req.script.stab = 0x1500u;
    /* script.rec's four cells were wired here; sis_recctl reads them
     * out of the map now. */
    t->req.sp3.lvl = R_LVL;
}

/* H shell core: the same cells under the H map. The
 * caba tables stay zero; the fixtures never reach a
 * rebuild, matching the H world where those keys do not
 * exist. */
/* What the H shell's forward points at. */
static struct sis_respawn atl_hrsp;

static void atl_hrsp_init(struct sis_respawn *t)
{
    memset(t, 0, sizeof *t);
    t->base0 = H_BASE0;
    t->q3bc = H_QTAB;
    t->t1e2 = H_T1TAB;
    t->dis = H_DISQ;
    t->latch = H_LATCH;
    t->g462 = H_G462;
    t->g466 = H_G466;
    t->g472 = H_G472;
    t->tab1e = H_TABE;
    t->d3f4 = H_D3F4;
    t->d3fc = H_D3FC;
    t->g690 = H_G690;
    t->g692 = H_G692;
    t->g694 = H_G694;
    t->g696 = H_G696;
    /* The shell used to alias both tile words to one cell. They are
     * the display block's tile_x and tile_y now, which are adjacent
     * and distinct - the same two the quantize writes. */
    t->g698 = H_G698;
    t->h97e = H_H97E;
    t->state = H_RSTATE;
    t->pib = 0x1C00u;
    t->g6a2 = H_G6A2;
    t->g6a4 = H_G6A4;
    t->g6a6 = H_G6A6;
    t->c38 = H_C38;
    t->c42 = H_C42;
    t->c36 = H_C36;
    t->c2c = H_C2C;
    t->m69e = H_M69E;
    t->idx = H_IDX;
    t->r2b = 0x1800u;
    t->r3b = 0x1C10u;
    t->nslots = H_NSL;
    /* No kill staging: struct sis_kill is gone. See slots.h. */
}

static void atl_shell_init(struct sis_121b8 *d)
{
    memset(d, 0, sizeof *d);
    /* THE SEVEN struct sis_rsp_fwd CELLS ARE NOT STAGED HERE ANY MORE.
     * They were pointed at fixture addresses - $1300, $1500, $1514 -
     * and nothing ever wrote data there, so the routines read zeros
     * through them. src/t6g.c reaches all seven absolutely now, at the
     * display block, SIS_LEVEL_ADDR and the three named tables, which
     * this image spans. */
    /* The forward is a pointer now, so this fixture owns the object
     * it points at; see collide.h for why ROM3 needed that. */
    atl_hrsp_init(&atl_hrsp);
    d->t.rsp = &atl_hrsp;
    d->g69a = H_W69A;
    d->g69c = H_W69C;
    d->state390 = H_STATE390;
    d->ba3ba = H_BA3BA;
    d->hud98c = H_HUD;
    /* No eef8: the field left struct sis_121b8 with sis_velfold's
     * context. H_EEF8 stayed zero here too. */
    d->w29 = (struct sis_proxwalk){ 0 };
    d->w29.t = d->t;
    /* `rec`, `nrec`, `f666` and `f668` went with sis_proxwalk's context:
     * the record array is $400A9C on a $56 stride and the two reflect
     * flags are sis_bounce_x and sis_bounce_y, all four the routine's
     * own absolutes. `nrec = 0` used to switch the walk OFF for these
     * shell cases; it is a trip count now, and the records at the base
     * of sis_cells are dead in this image, so the +$18 test skips all
     * twenty-five. */
}

/* Mover tables: the slots stay non-primary on every path
 * (marble slots never equal the player bases), so
 * primary is 0 with the derivation in the port comment. */
/* The record-control image between cases: the low region the records
 * and queue targets live in, plus the four map cells by name. A memset
 * over the whole span would touch four megabytes of pages the calloc
 * deliberately leaves untouched. */
static void rc_reset(uint8_t *mem)
{
    memset(mem, 0, 0x1000u);
    memset(mem + SIS_PUBREQ_CELLS_ADDR, 0, 0x20u);
    memset(mem + SIS_IDMAP_ADDR, 0, 0x40u);
    mem[SIS_RECCOUNT_ADDR] = 0;
    mem[SIS_DLIST_ADDR] = 0;
    mem[SIS_DLIST_ADDR + 1] = 0;
}

static void atl_mv_init(struct sis_mover *t, uint8_t *mem)
{
    memset(t, 0, sizeof *t);
    sis_host_image = mem;
    t->wbase = A_WBASE;
    t->nslots = 2;
    t->cslots = 2;
    /* eef8, flag and primary went with sis_dampen's context. It
     * derives the identity test itself and computes the same 0 this
     * fixture asserted, since A_MARB0 is no player base. */
}

/* Trio fixture: countdown-armed marble, dead wbase table,
 * fixed +0x72 record list, zeroed extents, and an
 * out-of-range y for the gate arm. The +0x20 word shares
 * storage with the +0x1E history long, so the y stage
 * also plants the low history half the scroll shifts. */
static void atl_trio_stage(uint8_t *mem)
{
    uint32_t slot = A_MARB0;

    mem[slot + 0x18] = 1;
    mem[slot + 0x1A] = 0x21;
    put16(mem, slot + 0x6C, 1);
    put32(mem, slot + 0x0C, 0x00000080u);
    put32(mem, slot + 0x10, 0x00000080u);
    put32(mem, slot + 0x14, 0x00000000u);
    put32(mem, slot + 0x00, 0);
    put32(mem, slot + 0x04, 0);
    put32(mem, slot + 0x08, 0);
    put16(mem, slot + 0x20, 0x0200);
    mem[slot + 0x1B] = 7;
    mem[slot + 0x58] = 0x17;
    mem[slot + 0x59] = 3;
    put32(mem, slot + 0x72, A_RECLIST);
    mem[A_RECLIST] = 2;
    mem[A_RECLIST + 1] = 3;
    mem[A_RECLIST + 2] = 0;
    mem[A_RECLIST + 3] = 0;
    mem[A_RECLIST + 4] = 0;
    mem[A_RECLIST + 5] = 0;
    mem[A_RECLIST + 6] = 0xFF;
    put16(mem, H_G696, 16);
    put16(mem, H_H97E, 0xFEAC);
    mem[A_MARB1 + 0x18] = 0;
}

/* Scroll fixture: the quantize block with the slot high
 * words, mismatched tile indices, and an empty pi record. */
static void atl_scroll_stage(uint8_t *mem)
{
    put16(mem, R_H97E, 0x40);
    put16(mem, R_G690, 0x0080);
    put16(mem, R_G692, 0x0080);
    put16(mem, R_G696, 0);
    put16(mem, R_G698, 0);
    put32(mem, R_PIB, A_PIBREC);
    put16(mem, A_PIBREC + 0x18, 0);
}

/* Mover fixture: live same-class wbase slot, meff6
 * record, and the flat meef8 ramp. */
static void atl_mover_stage(uint8_t *mem)
{
    unsigned int i;

    mem[A_WBASE + 0x18] = 1;
    mem[A_WBASE + 0x1B] = 7;
    mem[A_WBASE + 0x1A] = 1;
    put16(mem, A_WBASE + 0x0C, 0x0080);
    put16(mem, A_WBASE + 0x10, 0x0080);
    put32(mem, SIS_EXTAB_T1_ADDR, A_MOVEREC);
    put16(mem, A_MOVEREC + 0x0C, 0x0083);
    put16(mem, A_MOVEREC + 0x10, 0x0083);
    for (i = 0; i < 17; i++)
        put16(mem, A_MEEF8 + i * 2, (uint16_t)(0x100 * (i + 1)));
}

int main(void)
{
    static uint8_t plain[4 * 0x38];
    static uint8_t marble[3 * 0x56];
    static const struct sis_slot_bank banks[] = {
        {plain, 4, 0x38, 0},
        {marble, 3, 0x56, 1},
    };

    memset(plain, 0xAA, sizeof plain);
    memset(marble, 0xAA, sizeof marble);
    sis_stamp_slots(banks, 2);
    check_bank("plain", plain, 4, 0x38, 0);
    check_bank("marble", marble, 3, 0x56, 1);

    {
        /* +0x36 clear: tile coords from the position longs,
         * ground from +0x14, mode from +0x1B. A set +0x36
         * leaves the work fields alone. */
        static uint8_t slot[0x100];
        static uint8_t held[0x100];

        memset(slot, 0, sizeof slot);
        put32(slot, 0x0C, 0x00140000u);
        put32(slot, 0x10, 0x00240000u);
        put32(slot, 0x14, 0xDEADBEEFu);
        slot[0x1B] = 7;
        sis_syncpos(slot);
        check(slot[0x32] == 0x00 && slot[0x33] == 0x02,
              "syncpos tile x");
        check(slot[0x34] == 0x00 && slot[0x35] == 0x04,
              "syncpos tile y");
        check(get32(slot, 0x2A) == 0xDEADBEEFu,
              "syncpos ground");
        check(slot[0x1D] == 7, "syncpos mode");
        memcpy(held, slot, sizeof held);
        slot[0x36] = 1;
        slot[0x1B] = 9;
        put32(slot, 0x0C, 0x00900000u);
        sis_syncpos(slot);
        check(memcmp(held + 0x1D, slot + 0x1D, 1) == 0 &&
              memcmp(held + 0x2A, slot + 0x2A, 4) == 0 &&
              memcmp(held + 0x32, slot + 0x32, 4) == 0,
              "syncpos guarded");
    }
    {
        /* Nearest record wins; ties keep the earliest; a -1
         * in either leading byte ends the scan. Distances:
         * A 220, B 338, C 22, E 22 (tie), D 338. */
        static const uint8_t rec[6][6] = {
            { 10, 10, 0, 0, 0, 0 },
            { 3, 20, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 20, 3, 0, 0, 0, 0 },
            { 0xFF, 5, 0, 0, 0, 0 },
        };
        uint8_t *mem = host_image();
        struct sis_marble_rec *m =
            (struct sis_marble_rec *)(mem + SIS_MARBREC_ADDR);
        unsigned int i;

        for (i = 0; i < 6; i++)
            memcpy(mem + SF_NODES + (size_t)(i * 6), rec[i], 6);
        m->def_base = SF_NODES;
        sis_nearest(m);
        check(m->def_cur == SF_NODES + 12u, "nearest picks third");
        host_release(mem);
    }
    {
        /* Signed record bytes: (-5,-5) at the origin scores
         * 110 and wins a one-record table. */
        uint8_t *mem = host_image();
        struct sis_marble_rec *m =
            (struct sis_marble_rec *)(mem + SIS_MARBREC_ADDR);

        mem[SF_NODES] = 0xFB;
        mem[SF_NODES + 1u] = 0xFB;
        mem[SF_NODES + 6u] = 0xFF;
        m->def_base = SF_NODES;
        sis_nearest(m);
        check(m->def_cur == SF_NODES, "nearest signed bytes");
        host_release(mem);
    }
    {
        /* Mode 0x23, refreshed record, +0x68 set.
         *
         * THROUGH THE RECORD, NOT THROUGH OFFSETS. sis_retarget takes a
         * struct sis_marble_rec * now, so the fixture holds one and the
         * checks name the fields - mode, unk_68, def_cur - rather than
         * $1A, $68 and $6E. An offset in a check is a second place the
         * layout is written down, and it is the place nothing verifies:
         * records.h already asserts every one of these. */
        uint8_t *mem = host_image();
        struct sis_marble_rec *rec =
            (struct sis_marble_rec *)(mem + SIS_MARBREC_ADDR);

        memset(rec, 0xAA, sizeof *rec);
        mem[SF_NODES] = 4;
        mem[SF_NODES + 1u] = 4;
        mem[SF_NODES + 6u] = 0xFF;
        rec->def_base = SF_NODES;
        rec->h.pos_x.all = 0;
        rec->h.pos_y.all = 0;
        rec->h.mode = 0;
        sis_retarget(rec);
        check(rec->h.mode == 0x23, "retarget mode");
        check(rec->unk_68 == 0x70000u, "retarget long");
        check(rec->def_cur == SF_NODES, "retarget record");
        host_release(mem);
    }
    {
        /* Pair comparison: equal tile sums tie at 0, a smaller
         * sum or a smaller class on the second wins, and an
         * idle slot never wins. */
        static uint8_t a[0x100];
        static uint8_t b[0x100];

        memset(a, 0, sizeof a);
        memset(b, 0, sizeof b);
        a[0x18] = 1;
        b[0x18] = 1;
        a[0x1B] = 2;
        b[0x1B] = 2;
        put32(a, 0x0C, 0x00100000u);
        put32(b, 0x10, 0x00100000u);
        check(sis_paircmp(a, b) == 0, "paircmp tie");
        put32(b, 0x0C, 0x00080000u);
        put32(b, 0x10, 0);
        check(sis_paircmp(a, b) == 1, "paircmp smaller sum");
        b[0x1B] = 1;
        check(sis_paircmp(a, b) == 1, "paircmp smaller class");
        a[0x18] = 0;
        check(sis_paircmp(a, b) == 0, "paircmp idle");
    }
    {
        /* Flag accumulator: +0xBC sums the delta, the flag
         * byte gains bit (slot+0x19 & 63). */
        static uint8_t mem[0x100];
        static uint8_t slot[0x100];

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        put32(slot, 0xBC, 100);
        slot[0x19] = 3;
        mem[0x20] = 0xF0;
        sis_accum((struct sis_player_rec *)slot, 10, 0x20);
        check(get32(slot, 0xBC) == 110, "accum sum");
        check(mem[0x20] == 0xF8, "accum flag bit");
    }
    {
        /* Table adjust without the clamp: k=2, frac=0 reads
         * 0x1200, blends to 9, stays under 0xA0 with no
         * rescale (threshold above the speed). */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00010000u);
        put16(slot, 0xC4, 0x0090u);
        slot[0x19] = 3;
        sis_rescale((struct sis_rec_head *)slot, 0x300,1, 0x100000u, 0x20);
        check(get16(slot, 0xC4) == 0x99, "rescale table");
        check(get32(slot, 0x00) == 0x00010000u, "rescale untouched");
    }
    {
        /* Full path: k=8, frac=1 blends 0x1820>>9 to 12,
         * 0xAC exceeds 0xA0 into 0x0C plus accum(10), then
         * the 0x40000 threshold clamps to 0x0003FFF0. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00041000u);
        put16(slot, 0xC4, 0x00A0u);
        slot[0x19] = 5;
        sis_rescale((struct sis_rec_head *)slot, 0x300,1, 0x40000u, 0x20);
        check(get16(slot, 0xC4) == 0x0C, "rescale over");
        check(get32(slot, 0xBC) == 10, "rescale accum");
        check(mem[0x20] == 0x20, "rescale flag");
        check(get32(slot, 0x00) == 0x0003FFF0u, "rescale clamp");
        check(get32(slot, 0x04) == 0, "rescale zero lane");
    }
    {
        /* A non-primary slot skips the table but still
         * clamps toward the threshold. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00041000u);
        put16(slot, 0xC4, 0x0055u);
        put32(slot, 0xBC, 7);
        sis_rescale((struct sis_rec_head *)slot, 0x300,0, 0x40000u, 0x20);
        check(get16(slot, 0xC4) == 0x55, "rescale noprimary");
        check(get32(slot, 0xBC) == 7, "rescale noaccum");
        check(get32(slot, 0x00) == 0x0003FFF0u, "rescale clamp2");
    }
    {
        /* Mode picks the threshold: 0x40000 in mode 0 (here
         * to 0x0003FFF0), 0x50000 elsewhere (to 0x0004FFF8). */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00041000u);
        slot[0x1A] = 0;
        /* The curve and the flag cell were arguments here and are map
         * cells now; neither is read on this path, because sis_rescale
         * touches both only under the identity test and `slot` is no
         * player base. */
        sis_dampen((struct sis_rec_head *)slot);
        check(get32(slot, 0x00) == 0x0003FFF0u, "dampen mode0");
        memset(slot, 0, sizeof slot);
        put32(slot, 0x00, 0x00060000u);
        slot[0x1A] = 5;
        sis_dampen((struct sis_rec_head *)slot);
        check(get32(slot, 0x00) == 0x0004FFF8u, "dampen mode5");
    }
    {
        /* Waypoint pick over indexed records: distances 66,
         * 22, 44, 80 pick index 1. The pointer table holds
         * the struct address; +0xC/+0x10 hold its longs. */
        /* THE TABLE IS AT ITS REAL ADDRESS, for the reason the
         * modeset block below gives: sis_waypick reads
         * sis_extab_t1 from the map now rather than taking it as
         * `eff6`, so 0x100 in a 0x500 array no longer reaches it.
         * GROWN rather than moved to calloc, so `sizeof mem`
         * stays correct. */
        static uint8_t mem[SIS_EXTAB_T1_ADDR + 0x10u];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        /* THE RECORD, so the staging names the three fields the
         * routine reads rather than the offsets it reaches them at -
         * and so the cursor and the base cannot be confused, which
         * they were in records.h until these were typed. */
        struct sis_marble_rec *rec = (struct sis_marble_rec *)slot;
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        put32(mem, SIS_EXTAB_T1_ADDR, 0x300);
        rec->ext_idx = 0;
        rec->def_base = 0x200;
        rec->def_cur = 0x400;
        mem[0x402] = 0;
        mem[0x403] = 6;
        mem[0x404] = 12;
        mem[0x405] = 18;
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + (size_t)((0 + i * 6) * 1u), recs[i], 6);
        check(sis_waypick(rec) == 1, "waypick best");
        /* THE TABLE INDEX SCALES BY FOUR, which no vector reached
         * while `eff6` was a parameter and the answer never moved
         * off slot 0. +0x7A of 1 reads the SECOND table slot, whose
         * struct sits on the waypoint that selector 2 reaches, so
         * the answer moves from 1 to 2. A scale of one would read a
         * misaligned long out of the table and land far outside the
         * staged image, which ASan reports rather than mis-picks. */
        put32(mem, SIS_EXTAB_T1_ADDR + 4u, 0x340);
        put32(mem, 0x34C, 0x00A00000u);
        put32(mem, 0x350, 0x00A00000u);
        mem[0x248] = 20;
        mem[0x249] = 20;
        rec->ext_idx = 1;
        check(sis_waypick(rec) == 2, "waypick table index");
    }
    {
        /* Nearest waypoint over the slot's own list: the ten
         * cases diff_14dec.rhai runs on the board, in the same
         * order and with the same numbers. The list sits at
         * mem+0x200. `none` is what the ROM's uninitialized D6
         * leaves at +0x4A when nothing scores under $400, which
         * j2, j3, j5 and j7 are the cases for. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        static const int8_t j0[4] = { 10, 10, 12, 10 };
        static const int8_t j1[4] = { 12, 10, 10, 10 };
        static const int8_t j3[2] = { -54, 10 };
        static const int8_t j4[2] = { -53, 10 };
        static const int8_t j5[6] = { -54, 10, 10, -54, -54, -54 };
        static const int8_t j6[4] = { 12, 10, 10, 12 };
        static const int8_t j7[4] = { 10, -1, 10, 10 };
        static const int8_t j8[4] = { 25, 10, 13, 14 };
        static const int8_t j9[2] = { 10, -5 };
        const uint32_t none = 0x11223344u;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);

        /* The nearer entry is the earlier one. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j0, 2);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == 0x200u, "waynear j0 entry 0");

        /* The same pair reversed, so the later entry wins and
         * the scan cannot be stopping at the first candidate. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j1, 2);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == 0x204u, "waynear j1 entry 1");

        /* An empty list never enters the body. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j0, 0);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == none, "waynear j2 empty keeps none");

        /* A dx of 64 scores exactly $400, which is rejected. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j3, 1);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == none, "waynear j3 $400 rejected");

        /* One less scores $3F0 and is taken: the compare is
         * strict, which j3 and j4 only pin together. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j4, 1);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == 0x200u, "waynear j4 $3F0 accepted");

        /* A list that is not empty but is wholly out of range. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j5, 3);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == none, "waynear j5 all far keeps none");

        /* Two entries scoring 32 each: the earlier is kept. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j6, 2);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == 0x200u, "waynear j6 tie keeps earlier");

        /* The list ends on the Y byte alone. Entry 0 would
         * otherwise score 0, so an && loop condition would
         * return 0x200 here instead of keeping none. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j7, 2);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == none, "waynear j7 ends on Y alone");

        /* The min/max split: 16*4 + 6*3 beats a dx of 15. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j8, 2);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == 0x204u, "waynear j8 min/max split");

        /* Waypoint bytes sign-extend: a y of -5 is 15 away. */
        way_pos(slot, 10, 10);
        way_list(mem, 0x200, slot, j9, 1);
        sis_waynear((struct sis_actor_rec *)slot, none);
        check(get32(slot, 0x4A) == 0x200u, "waynear j9 sign-extends");
    }
    {
        /* Foe target selection: the twelve cases diff_15670.rhai
         * runs on the board, same order and same numbers. $200
         * apart scores $200, inside the $180..$280 band. */
        static uint8_t mem[0x1100];
        struct sis_foetarget ft;

        memset(&ft, 0, sizeof ft);
        sis_host_image = mem;
        ft.rec = FT_FOES;
        ft.slots = FT_PLAY;
        ft.count = FT_CNT;
        ft.avail = FT_CNT + 1u;
        ft.foes = FT_FOES;

        /* j0: count 0, so the counter starts equal and the walk
         * never runs. Nothing is published. */
        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        put16(mem, FT_CNT, 0);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC001u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 0x5A5Au,
              "foetarget j0 count 0 writes nothing");

        /* j1: one candidate passing everything, inside the band,
         * so the index publishes, mode 1 is taken and seqstep
         * runs. */
        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC001u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 7,
              "foetarget j1 index reaches +0x56");
        check(mem[FT_FOES + 0x1Au] == 1, "foetarget j1 mode 1 taken");
        check(get32(mem, FT_FOES + 0x5Cu) != 0,
              "foetarget j1 seqstep ran");

        /* j2 and j3: both band edges are rejected, and the index
         * publishes either way. */
        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC001u, 0x180000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 7,
              "foetarget j2 index still published");
        check(mem[FT_FOES + 0x1Au] == 0, "foetarget j2 $180 out of band");

        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC001u, 0x280000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 7,
              "foetarget j3 index still published");
        check(mem[FT_FOES + 0x1Au] == 0, "foetarget j3 $280 out of band");

        /* j4 to j8: each rejection test on its own. */
        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC001u, 0x200000u);
        mem[FT_PLAY + 0x18u] = 0;
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 0x5A5Au,
              "foetarget j4 dead slot is no candidate");

        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 4, 0, 0xC001u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 0x5A5Au,
              "foetarget j5 class must match");

        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC000u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 0x5A5Au,
              "foetarget j6 speed $C000 rejected");

        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 2, 0xC001u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 0x5A5Au,
              "foetarget j7 +0x36 of 2 rejected");

        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 2, 3, 0, 0xC001u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 0x5A5Au,
              "foetarget j8 mode 2 rejected");

        /* j9: mode 5 IS accepted, which j8 alone cannot separate
         * from a test allowing only 0 and 1. */
        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 5, 3, 0, 0xC001u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 7,
              "foetarget j9 mode 5 accepted");

        /* j10: another live mode-1 foe already holds index 7. */
        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC001u, 0x200000u);
        mem[FT_FOES + 0x60u + 0x18u] = 1;
        mem[FT_FOES + 0x60u + 0x1Au] = 1;
        put16(mem, FT_FOES + 0x60u + 0x56u, 7);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 0x5A5Au,
              "foetarget j10 taken index is dropped");

        /* j11: the subject holding that index does not count as
         * taken, because the scan skips its own record. */
        put16(mem, FT_CNT, 1);
        ft_clear_players(mem);
        ft_clear_foes(mem);
        ft_subject(mem, 3);
        mem[FT_FOES + 0x1Au] = 1;
        put16(mem, FT_FOES + 0x56u, 7);
        ft_player(mem, FT_PLAY, 7, 0, 3, 0, 0xC001u, 0x200000u);
        sis_foetarget(&ft);
        check(get16(mem, FT_FOES + 0x56u) == 7,
              "foetarget j11 self does not take");
    }
    {
        /* Foe state machine: the fourteen cases diff_15148.rhai
         * runs on the board, same order and same numbers. */
        static uint8_t mem[FS_MEMSZ];
        struct sis_foestep fs;
        struct sis_respawn rsp;

        atl_rsp_init(&rsp);
        /* NO CURVE STAGING, AND THERE NEVER WAS ANY. `shell.eef8 =
         * FS_EEF8` stood here with a whole struct sis_121b8 behind
         * it, pointing at $2460 - and nothing in this file ever wrote
         * a word there, so the fold has always run against a table of
         * zeros. sis_velfold reads $1EEF8 now, which this image spans
         * (FS_MEMSZ reaches $40189C) and which is equally zero, so
         * these assertions measure the same arithmetic they always
         * did. sis_host_image is armed with this array below. */

        memset(&fs, 0, sizeof fs);
        sis_host_image = mem;
        fs.slots = FS_PLAY;
        fs.count = FS_CNT;
        fs.avail = FS_CNT + 1u;
        fs.foes = FS_FOE;
        fs.sdis = FS_SDIS;
        fs.slatch = FS_SLATCH;
        fs.lvl = FS_LVL;
        fs.none = 0;
        fs.rsp = &rsp;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        put32(mem, SIS_EXTAB_T1_ADDR, FS_PLAY);
        /* sis_rnear, which arm 5 reaches through sis_rspawn,
         * walks the table at tab1e until a $FF byte. An all-zero
         * image has none before the array ends, which ASan
         * reports as a global overflow, so point it at one. */
        put32(mem, R_TABE, FS_TERM);
        mem[FS_TERM] = 0xFF;

        /* j0 and j1: both rejections leave everything alone. */
        fs_foe(mem, 0xFF);
        put32(mem, FS_FOE + 0x5Cu, 0x5A5A5A5Au);
        sis_foestep(FS_FOE, &fs);
        check(get32(mem, FS_FOE + 0x5Cu) == 0x5A5A5A5Au,
              "foestep j0 negative mode rejected");
        check(mem[FS_FOE + 0x1Au] == 0xFF, "foestep j0 mode untouched");

        fs_foe(mem, 7);
        put32(mem, FS_FOE + 0x5Cu, 0x5A5A5A5Au);
        sis_foestep(FS_FOE, &fs);
        check(get32(mem, FS_FOE + 0x5Cu) == 0x5A5A5A5Au,
              "foestep j1 mode 7 rejected");

        /* j2: arm 4 takes mode 1 and runs the stepper. */
        fs_foe(mem, 4);
        sis_foestep(FS_FOE, &fs);
        check(mem[FS_FOE + 0x1Au] == 1, "foestep j2 arm 4 takes mode 1");
        check(get32(mem, FS_FOE + 0x5Cu) != 0, "foestep j2 stepper ran");

        /* j3: arm 0 with the HEAD matching resets the sequence
         * and advances by the current entry's link. */
        fs_foe(mem, 0);
        fs_way(mem, 0, 0, 0, 2);
        fs_way(mem, 1, 9, 9, 0);
        fs_way(mem, 2, 8, 8, 0);
        put32(mem, FS_FOE + 0x4Au, FS_WAY);
        sis_foestep(FS_FOE, &fs);
        check(get32(mem, FS_FOE + 0x4Au) == FS_WAY + 8u,
              "foestep j3 head hit advances by the link");
        check(mem[FS_FOE + 0x25u] == 2, "foestep j3 head hit stages +0x25");

        /* j4: the CURRENT entry matching advances without the
         * reset, which +0x25 staying clear separates from j3. */
        fs_foe(mem, 0);
        fs_way(mem, 0, 5, 5, 0);
        fs_way(mem, 1, 0, 0, 3);
        fs_way(mem, 3, 7, 7, 0);
        put32(mem, FS_FOE + 0x4Au, FS_WAY + 4u);
        put32(mem, FS_FOE + 0x5Cu, 0x00020C18u);
        sis_foestep(FS_FOE, &fs);
        check(get32(mem, FS_FOE + 0x4Au) == FS_WAY + 12u,
              "foestep j4 current hit advances");

        /* j5: neither matches, so the pointer stays put. */
        fs_foe(mem, 0);
        fs_way(mem, 0, 5, 5, 0);
        fs_way(mem, 1, 6, 6, 0);
        put32(mem, FS_FOE + 0x4Au, FS_WAY + 4u);
        sis_foestep(FS_FOE, &fs);
        check(get32(mem, FS_FOE + 0x4Au) == FS_WAY + 4u,
              "foestep j5 a miss does not advance");

        /* j6: mode 3 shares the body and clears to 0 on a hit. */
        fs_foe(mem, 3);
        fs_way(mem, 0, 0, 0, 1);
        fs_way(mem, 1, 4, 4, 0);
        put32(mem, FS_FOE + 0x4Au, FS_WAY);
        sis_foestep(FS_FOE, &fs);
        check(mem[FS_FOE + 0x1Au] == 0, "foestep j6 mode 3 clears to 0");

        /* j7: arm 1 with the target on top of the foe catches it. */
        fs_foe(mem, 1);
        memset(mem + FS_PLAY, 0, 0xE2);
        put16(mem, FS_FOE + 0x56u, 0);
        put32(mem, FS_FOE + 0x0Cu, 0x40000u);
        put32(mem, FS_FOE + 0x10u, 0x40000u);
        put32(mem, FS_PLAY + 0x0Cu, 0x40000u);
        put32(mem, FS_PLAY + 0x10u, 0x40000u);
        sis_foestep(FS_FOE, &fs);
        check(mem[FS_FOE + 0x1Au] == 5, "foestep j7 under $70 takes mode 5");
        check(mem[FS_PLAY + 0x1Au] == 7, "foestep j7 target takes mode 7");
        check(get32(mem, FS_PLAY + 0x0Cu) == 0x40000u,
              "foestep j7 target moved onto the foe");

        /* j8: the mid band divides a velocity into the target. */
        fs_foe(mem, 1);
        memset(mem + FS_PLAY, 0, 0xE2);
        put16(mem, FS_FOE + 0x56u, 0);
        put32(mem, FS_PLAY + 0x0Cu, 0x80000u);
        sis_foestep(FS_FOE, &fs);
        check(mem[FS_FOE + 0x1Au] == 6, "foestep j8 mid band takes mode 6");
        check(get32(mem, FS_PLAY) != 0, "foestep j8 mid band sets velocity");

        /* j9 and j10: the far edge and the $100 axis skip both
         * reach mode 6 with no velocity written. */
        fs_foe(mem, 1);
        memset(mem + FS_PLAY, 0, 0xE2);
        put16(mem, FS_FOE + 0x56u, 0);
        put32(mem, FS_PLAY + 0x0Cu, 0xC0000u);
        sis_foestep(FS_FOE, &fs);
        check(mem[FS_FOE + 0x1Au] == 6, "foestep j9 $C0 takes mode 6");
        check(get32(mem, FS_PLAY) == 0, "foestep j9 $C0 writes no velocity");

        fs_foe(mem, 1);
        memset(mem + FS_PLAY, 0, 0xE2);
        put16(mem, FS_FOE + 0x56u, 0);
        put32(mem, FS_PLAY + 0x0Cu, 0x200000u);
        sis_foestep(FS_FOE, &fs);
        check(mem[FS_FOE + 0x1Au] == 6, "foestep j10 over $100 takes mode 6");
        check(get32(mem, FS_PLAY) == 0,
              "foestep j10 over $100 writes no velocity");

        /* j11: arm 2 with both velocity longs zero stops at mode
         * 4, before any of the heavy callees. */
        fs_foe(mem, 2);
        put32(mem, FS_FOE, 0);
        put32(mem, FS_FOE + 4u, 0);
        sis_foestep(FS_FOE, &fs);
        check(mem[FS_FOE + 0x1Au] == 4,
              "foestep j11 zero velocity takes mode 4");

        /* j12: arm 5 snaps, stamps the target, and ends mode 3.
         * $ABCDE keeps its bit 19, so y lands on $C0000. */
        fs_foe(mem, 5);
        memset(mem + FS_PLAY, 0, 0xE2);
        put16(mem, FS_FOE + 0x56u, 0);
        put32(mem, FS_FOE + 0x0Cu, 0x123456u);
        put32(mem, FS_FOE + 0x10u, 0x0ABCDEu);
        fs_way(mem, 0, 0, 0, 0);
        sis_foestep(FS_FOE, &fs);
        check(get32(mem, FS_FOE + 0x0Cu) == 0x140000u,
              "foestep j12 x snaps to the grid");
        check(get32(mem, FS_FOE + 0x10u) == 0xC0000u,
              "foestep j12 y snaps to the grid");
        check(mem[FS_FOE + 0x1Au] == 3, "foestep j12 arm 5 ends in mode 3");
        check(mem[FS_PLAY + 0x57u] == 0x65,
              "foestep j12 arm 5 stamps the target");

        /* j13: arm 6 shares that body but does not stamp. */
        fs_foe(mem, 6);
        memset(mem + FS_PLAY, 0, 0xE2);
        put16(mem, FS_FOE + 0x56u, 0);
        put32(mem, FS_FOE + 0x0Cu, 0x123456u);
        put32(mem, FS_FOE + 0x10u, 0x0ABCDEu);
        fs_way(mem, 0, 0, 0, 0);
        sis_foestep(FS_FOE, &fs);
        check(get32(mem, FS_FOE + 0x0Cu) == 0x140000u,
              "foestep j13 x still snaps");
        check(mem[FS_FOE + 0x1Au] == 3, "foestep j13 arm 6 ends in mode 3");
        check(mem[FS_PLAY + 0x57u] == 0, "foestep j13 arm 6 does not stamp");

        /* j14 ASSERTED THE DECLINE AND IS GONE WITH IT. It checked
         * that a null `d` counted the slot rather than dereferencing
         * it, which is what let the board wire this walk without a
         * sis_121b8. sis_velfold reaches $1EEF8 itself now, so there is
         * no pointer, no null to check, and nothing to count - and
         * the decline this case blessed is exactly the one that sent
         * Marble Munchers flying. A test can be correct about a
         * mechanism that should not exist. */

        {
            /* Per-foe driver: the eleven cases diff_14966.rhai
             * runs on the board. The sequence cases use a mode
             * of 7, which sis_foestep rejects, so its stepper
             * does not land on the +0x58 store they assert. */
            struct sis_foetick ft;
            struct sis_150d0 pack;
            /* Its own sight, because the field is a POINTER now and
             * sis_board_sight is const and board-wired. A fixture
             * stages mem and eaca, so it needs a mutable one. */
            struct sis_sight fssight;
            uint32_t ground;
            unsigned int k;

            memset(&fssight, 0, sizeof fssight);
            /* No publish cells: dchain_pkpack reaches the display pair
             * and the height word absolutely, so FS_PK stages nothing
             * for sis_150d0 either - the real cells carry it, and this
             * block's mem spans them. */
            memset(&pack, 0, sizeof pack);
            /* sis_150d0 ends in sis_sight, whose context holds a
             * real mem POINTER rather than an offset; left null
             * it indexes from 0 and takes a SEGV. Its scan also
             * wants a $FF at +3, the way the attract fixtures
             * stage A_SIGHTB. */
            fssight.cornermask = FS_SIGHT;
            pack.sight = &fssight;
            mem[FS_SIGHT + 3u] = 0xFF;

            memset(&ft, 0, sizeof ft);
            ft.step = &fs;
            ft.tab = FS_TAB;
            ft.savex = FS_SAVEX;
            ft.savey = FS_SAVEY;
            ft.pack = &pack;

            /* j0: a dead slot returns before the counter bumps. */
            fs_foe(mem, 1);
            mem[FS_FOE + 0x18u] = 0;
            mem[FS_FOE + 0x24u] = 3;
            sis_foetick(FS_FOE, &ft);
            check(mem[FS_FOE + 0x24u] == 3,
                  "foetick j0 dead slot does not tick");

            /* j1: under the limit, the counter bumps and the
             * sequence pointer stays put. */
            fs_foe(mem, 7);
            for (k = 0; k < 8; k++)
                put32(mem, FS_SEQ + k * 4u, 0x1000u + k);
            put32(mem, FS_FOE + 0x58u, FS_SEQ);
            put32(mem, FS_FOE + 0x5Cu, FS_SEQ);
            mem[FS_FOE + 0x24u] = 3;
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x26u] = 1;
            sis_foetick(FS_FOE, &ft);
            check(mem[FS_FOE + 0x24u] == 4, "foetick j1 counter bumps");
            check(get32(mem, FS_FOE + 0x58u) == FS_SEQ,
                  "foetick j1 under the limit does not advance");

            /* j2: at the limit it clears and advances by the
             * step scaled by 4. */
            fs_foe(mem, 7);
            for (k = 0; k < 8; k++)
                put32(mem, FS_SEQ + k * 4u, 0x1000u + k);
            put32(mem, FS_FOE + 0x58u, FS_SEQ);
            put32(mem, FS_FOE + 0x5Cu, FS_SEQ);
            mem[FS_FOE + 0x24u] = 9;
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x26u] = 1;
            sis_foetick(FS_FOE, &ft);
            check(mem[FS_FOE + 0x24u] == 0, "foetick j2 counter clears");
            check(get32(mem, FS_FOE + 0x58u) == FS_SEQ + 4u,
                  "foetick j2 advances by the step");

            /* j3 and j4: a $FFFFFFFF entry and landing on +0x5C
             * are the two rewinds. */
            fs_foe(mem, 7);
            for (k = 0; k < 8; k++)
                put32(mem, FS_SEQ + k * 4u, 0x1000u + k);
            put32(mem, FS_SEQ + 8u, 0xFFFFFFFFu);
            put32(mem, FS_FOE + 0x58u, FS_SEQ);
            put32(mem, FS_FOE + 0x5Cu, FS_SEQ);
            mem[FS_FOE + 0x24u] = 9;
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x26u] = 2;
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE + 0x58u) == FS_SEQ,
                  "foetick j3 terminator rewinds to +0x5C");

            fs_foe(mem, 7);
            for (k = 0; k < 8; k++)
                put32(mem, FS_SEQ + k * 4u, 0x1000u + k);
            put32(mem, FS_FOE + 0x58u, FS_SEQ);
            put32(mem, FS_FOE + 0x5Cu, FS_SEQ);
            mem[FS_FOE + 0x24u] = 9;
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x26u] = 0;
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE + 0x58u) == FS_SEQ,
                  "foetick j4 landing on +0x5C rewinds");

            /* j5: the fold needs a POSITIVE step and a mode of 0
             * or 3, so j4's step of 0 must not have moved. */
            fs_foe(mem, 0);
            for (k = 0; k < 8; k++)
                put32(mem, FS_SEQ + k * 4u, 0x1000u + k);
            put32(mem, FS_SEQ + 8u, 0xFFFFFFFFu);
            put32(mem, FS_FOE + 0x58u, FS_SEQ);
            put32(mem, FS_FOE + 0x5Cu, FS_SEQ);
            mem[FS_FOE + 0x24u] = 9;
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x26u] = 2;
            put32(mem, FS_FOE, 0x10000u);
            put32(mem, FS_FOE + 0x0Cu, 0x40000u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE + 0x0Cu) == 0x50000u,
                  "foetick j5 rewind folds velocity in");

            /* j6 and j7: both edges of the chase window leave
             * the velocity alone rather than clearing it. */
            fs_foe(mem, 1);
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x27u] = 5;
            put32(mem, FS_FOE, 0x1234u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0x1234u,
                  "foetick j6 +0x27 of 5 skips the chase");
            check(mem[FS_FOE + 0x27u] == 6, "foetick j6 +0x27 still bumps");

            fs_foe(mem, 1);
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x27u] = 0x26;
            put32(mem, FS_FOE, 0x1234u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0x1234u,
                  "foetick j7 +0x27 of $26 skips the chase");

            /* j8 and j9: inside the window a failed match CLEARS
             * the velocity, which is what separates a rejected
             * chase from a skipped one, and mode 5 reaches it
             * too. */
            fs_foe(mem, 1);
            memset(mem + FS_PLAY, 0, 0xE2);
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x27u] = 6;
            put32(mem, FS_FOE, 0x1234u);
            put16(mem, FS_FOE + 0x56u, 0);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0,
                  "foetick j8 a failed match clears velocity");

            fs_foe(mem, 5);
            memset(mem + FS_PLAY, 0, 0xE2);
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x27u] = 6;
            put32(mem, FS_FOE, 0x1234u);
            put16(mem, FS_FOE + 0x56u, 0);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0,
                  "foetick j9 mode 5 reaches the chase too");

            /* j10: mode 4 is not one of the three. */
            fs_foe(mem, 4);
            mem[FS_FOE + 0x25u] = 10;
            mem[FS_FOE + 0x27u] = 6;
            put32(mem, FS_FOE, 0x1234u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0x1234u,
                  "foetick j10 mode 4 skips the chase");
            check(mem[FS_FOE + 0x27u] == 6, "foetick j10 +0x27 not bumped");

            /* j11 to j18: the chase ARITHMETIC, which j8 and j9
             * only ever watched FAIL. Every expected value below is
             * the board's, out of diff_14966 - the same deltas and
             * the same answers that script asserts against Atari.
             *
             * THE GROUND IS MEASURED, not predicted, the way the
             * script measures it: a failed match clears the
             * velocity longs so the foe cannot move, and with a
             * +$27 of 6 the hop byte is index 0 of a table this
             * fixture leaves at zero, so +$14 is left holding the
             * ground by itself. */
            fs_chase(mem, 1);
            memset(mem + FS_PLAY, 0, 0xE2);
            sis_foetick(FS_FOE, &ft);
            ground = get32(mem, FS_FOE + 0x14u);

            /* j11: the whole chain. dx $10000 and dy $8000 seed
             * $1000 and $800, magnitudes $10 and 8, and a score of
             * $10 + 3*(8>>3) = 19 - the other arm would say 14, so
             * this case decides the formula on its own. */
            fs_chase(mem, 1);
            fs_target(mem, ground, 0x10000u, 0x8000u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 17764u,
                  "foetick j11 blends the x velocity");
            check(get32(mem, FS_FOE + 4u) == 8880u,
                  "foetick j11 blends the y velocity");

            /* j12: the other arm, where the y magnitude wins and
             * the score is $18 + 3*(8>>3) = 27. */
            fs_chase(mem, 1);
            fs_target(mem, ground, 0x8000u, 0x18000u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 6836u,
                  "foetick j12 takes the y arm of the score");
            check(get32(mem, FS_FOE + 4u) == 20512u,
                  "foetick j12 y arm, y velocity");

            /* j13: a score of ZERO does not zero the velocity. The
             * quotients clear and the blend STILL RUNS, so each
             * long becomes seed + ((0 - seed) >> 5). A port that
             * zeroed here would pass j8 and fail the game. */
            fs_chase(mem, 1);
            fs_target(mem, ground, 0x800u, 0x400u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 124u,
                  "foetick j13 a zero score still blends");
            check(get32(mem, FS_FOE + 4u) == 62u,
                  "foetick j13 zero score, y");

            /* j14: THE DIVIDE OVERFLOWS. $14B32 is a `divs.w` - 32
             * bits over 16 - and the 68010 leaves the destination
             * ALONE when the quotient will not fit, which
             * diff_14966's j14 measured on the board. A dx of
             * $10000000 shifts to $10000 and reads as a magnitude
             * of zero through the word truncation at $14B00, so the
             * y delta sets the score to 5 by itself and $10000000/5
             * needs 26 bits. */
            fs_chase(mem, 1);
            fs_target(mem, ground, 0x10000000u, 0x5000u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0xF80000u,
                  "foetick j14 an overflowing divide keeps the dividend");
            check(get32(mem, FS_FOE + 4u) == 17624u,
                  "foetick j14 the y side still divides");

            /* j15 to j18: the other four ways to fail the match.
             * j8 breaks it on +$18 alone, so a port that dropped
             * any of the rest would still pass it. */
            fs_chase(mem, 1);
            fs_target(mem, ground, 0x10000u, 0x8000u);
            mem[FS_PLAY + 0x1Bu] = 1; /* the foe's is 0 */
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0,
                  "foetick j15 a +$1B mismatch fails the match");

            fs_chase(mem, 1);
            fs_target(mem, ground, 0x10000u, 0x8000u);
            mem[FS_PLAY + 0x36u] = 1;
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0,
                  "foetick j16 a set +$36 fails the match");

            fs_chase(mem, 1);
            fs_target(mem, ground, 0x10000u, 0x8000u);
            put32(mem, FS_PLAY + 0x14u, ground + 1u);
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0,
                  "foetick j17 a ground mismatch fails the match");

            fs_chase(mem, 1);
            fs_target(mem, ground, 0x10000u, 0x8000u);
            mem[FS_PLAY + 0x1Au] = 2; /* 0, 1, 5 and 7 pass */
            sis_foetick(FS_FOE, &ft);
            check(get32(mem, FS_FOE) == 0,
                  "foetick j18 a +$1A of 2 fails the match");

            /* The table walk: all four stride-$60 slots live and
             * under their limit, so every one of them comes back
             * with its frame counter bumped exactly once. */
            for (k = 0; k < 4; k++) {
                uint32_t f = FS_FOE + k * 0x60u;

                memset(mem + f, 0, 0x62);
                mem[f + 0x18u] = 1;
                mem[f + 0x1Au] = 7;
                mem[f + 0x24u] = 0;
                mem[f + 0x25u] = 10;
            }
            sis_foeall(FS_FOE, &ft);
            for (k = 0; k < 4; k++) {
                check(mem[FS_FOE + k * 0x60u + 0x24u] == 1,
                      "foeall ticks every slot once");
            }
        }

        {
            /* The acid record tick: the six cases
             * diff_1725a.rhai runs on the board. */
#define GREC 0x2A00u
#define GSEQ 0x2B00u
#define GALT 0x2B40u
/* The array's real base, which sis_acidall reaches rather than taking:
 * $17234 is `move.l #0x401482,D3`. Spelled off sis_cells because that
 * is the region it lives in, at +$9E6. */
#define GACID (SIS_ACIDREC_ADDR)
            /* The record, typed. The offsets below stay literal on
             * purpose: a fixture written from the port's field names
             * would confirm the port rather than the layout. */
            struct sis_acid_rec *grec = (struct sis_acid_rec *)(mem + GREC);
            unsigned int n;

            /* NO CONTEXT AT ALL. struct sis_1725a held one field, a
             * struct sis_acidmove, whose own four were the callees' -
             * `mem` was ours and the player base and count are
             * absolutes inside $1D242. The last thing staged here was
             * `g.move.mem = mem`, and there is nothing left to stage. */

            /* j0: a dead record does not tick. */
            memset(mem + GREC, 0, 0x44);
            mem[GREC + 0x24u] = 7;
            sis_1725a(grec);
            check(mem[GREC + 0x24u] == 7,
                  "1725a a dead record does not tick");

            /* j1: under the limit, only the counter moves. */
            memset(mem + GREC, 0, 0x44);
            mem[GREC + 0x18u] = 1;
            mem[GREC + 0x24u] = 1;
            mem[GREC + 0x25u] = 5;
            put32(mem, GREC + 0x3Au, GSEQ);
            put32(mem, GREC + 0x3Eu, GALT);
            for (n = 0; n < 8u; n++)
                put32(mem, GSEQ + n * 4u, 0x1000u + n);
            sis_1725a(grec);
            check(mem[GREC + 0x24u] == 2, "1725a the counter bumps");
            check(get32(mem, GREC + 0x3Au) == GSEQ,
                  "1725a the pointer stays put");

            /* j2: reaching the limit clears and advances. */
            memset(mem + GREC, 0, 0x44);
            mem[GREC + 0x18u] = 1;
            mem[GREC + 0x24u] = 1;
            mem[GREC + 0x25u] = 2;
            put32(mem, GREC + 0x3Au, GSEQ);
            put32(mem, GREC + 0x3Eu, GALT);
            for (n = 0; n < 8u; n++)
                put32(mem, GSEQ + n * 4u, 0x1000u + n);
            sis_1725a(grec);
            check(mem[GREC + 0x24u] == 0, "1725a the counter clears");
            check(get32(mem, GREC + 0x3Au) == GSEQ + 4u,
                  "1725a the pointer advances");

            /* j3 and j4: the clamp rewrites the limit the
             * compare just used, above 2 but not at 2. */
            memset(mem + GREC, 0, 0x44);
            mem[GREC + 0x18u] = 1;
            mem[GREC + 0x24u] = 3;
            mem[GREC + 0x25u] = 3;
            put32(mem, GREC + 0x3Au, GSEQ);
            put32(mem, GREC + 0x3Eu, GALT);
            for (n = 0; n < 8u; n++)
                put32(mem, GSEQ + n * 4u, 0x1000u + n);
            sis_1725a(grec);
            check(mem[GREC + 0x25u] == 1, "1725a a limit over 2 clamps to 1");

            memset(mem + GREC, 0, 0x44);
            mem[GREC + 0x18u] = 1;
            mem[GREC + 0x24u] = 1;
            mem[GREC + 0x25u] = 2;
            put32(mem, GREC + 0x3Au, GSEQ);
            put32(mem, GREC + 0x3Eu, GALT);
            for (n = 0; n < 8u; n++)
                put32(mem, GSEQ + n * 4u, 0x1000u + n);
            sis_1725a(grec);
            check(mem[GREC + 0x25u] == 2, "1725a a limit of 2 is kept");

            /* j5: the terminator folds the velocity in. The
             * reloaded +0x3A is not checked, since the mover it
             * then calls advances that same cell. */
            memset(mem + GREC, 0, 0x44);
            mem[GREC + 0x18u] = 1;
            mem[GREC + 0x24u] = 1;
            mem[GREC + 0x25u] = 2;
            put32(mem, GREC + 0x3Au, GSEQ);
            put32(mem, GREC + 0x3Eu, GALT);
            for (n = 0; n < 8u; n++)
                put32(mem, GSEQ + n * 4u, 0x1000u + n);
            put32(mem, GSEQ + 4u, 0xFFFFFFFFul);
            put32(mem, GREC, 0x10000u);
            put32(mem, GREC + 0x0Cu, 0x40000u);
            sis_1725a(grec);
            check(get32(mem, GREC + 0x0Cu) == 0x50000u,
                  "1725a the velocity folds in");
            check(get32(mem, GREC + 0x3Au) != GSEQ + 4u,
                  "1725a the pointer was reloaded");

            /* The table walk: all seven stride-$42 records live
             * and under their limit, so every one comes back
             * with its counter bumped exactly once.
             *
             * STAGED AT THE REAL BASE, because sis_acidall reaches it
             * rather than being handed it - $17234's own immediate.
             * THIS IS THE ONLY PROOF OF THE WALK THERE IS: the board
             * never makes an acid pool live, so ab_sub's $17230 row
             * agrees on seven dead records and still agrees with the
             * count set to 1. Teeth-tested, with the ROM rebuilt and
             * the loop confirmed unrolled in the objdump. The eighth
             * read below is the stop: 7 x $42 from +$9E6 is exactly
             * +$BB4, the first of the $10 row records, which a walk
             * that ran one too far would bump. */
            for (n = 0; n < 8u; n++) {
                uint32_t r = GACID + n * 0x42u;

                memset(mem + r, 0, 0x44);
                mem[r + 0x18u] = 1;
                mem[r + 0x24u] = 0;
                mem[r + 0x25u] = 5;
                put32(mem, r + 0x3Au, GSEQ);
                put32(mem, r + 0x3Eu, GALT);
            }
            for (n = 0; n < 8u; n++)
                put32(mem, GSEQ + n * 4u, 0x1000u + n);
            sis_acidall();
            for (n = 0; n < 7u; n++) {
                check(mem[GACID + n * 0x42u + 0x24u] == 1,
                      "acidall ticks every record once");
            }
            check(mem[GACID + 7u * 0x42u + 0x24u] == 0,
                  "acidall stops at seven");
        }

        {
            /* The wave driver: the eight cases diff_1844a.rhai
             * runs on the board. The sound picks are not
             * asserted, as on the board: they reach the latch
             * rather than work RAM. */
/* THE REAL ADDRESSES for the three sis_1844a reaches itself. The
 * records are 36 x $10 from sis_cells+$BB4, which is inside this
 * block's mem - it already spans to +$C00 for the acid walk. */
#define WRECS (SIS_ROWREC_ADDR)
#define WIDTAB 0x3300u
#define WPTR 0x3400u
#define WHTAB 0x3420u
#define WSEQ 0x3500u
#define WGATE SIS_LEVEL_ADDR
#define WARM 0x400760u
#define WSCRATCH 0x3700u
            static uint16_t wrng;
            struct sis_1844a w;
            unsigned int n;

            /* No scratch: the box is sis_spawnrec's own local now,
             * the way $18E6C keeps it on the stack. */
            /* No wpack: struct sis_18972 is gone and sis_18972 reaches
             * the display pair and the height word absolutely. */
            wrng = 1;

            memset(&w, 0, sizeof w);
            sis_host_image = mem;
            /* No gate, arm or recs: all three are reached absolutely
             * now, so WGATE/WARM/WRECS below are the real addresses. */
            w.idtab = WIDTAB;
            w.ptr764 = WPTR;
            w.seq0 = 0x21342u;
            w.snd_lo = WSCRATCH + 0x380u;
            w.snd_hi = WSCRATCH + 0x3C0u;
            w.sdis = WSCRATCH + 0x400u;
            w.slatch = WSCRATCH + 0x402u;
            w.q = WSCRATCH + 0x40u;
            w.t1 = WSCRATCH + 0x80u;
            w.rng = &wrng;

            /* Park every record in the -1 state pointing at a
             * long that is not the terminator. */
            for (n = 0; n < 36u; n++) {
                uint32_t r = WRECS + n * 0x10u;

                memset(mem + r, 0, 0x10);
                put16(mem, r + 2u, 0xFFFFu);
                put32(mem, r + 8u, WSEQ);
            }
            for (n = 0; n < 8u; n++) {
                put32(mem, WSEQ + n * 4u, 0x1000u + n);
                put16(mem, WHTAB + n * 2u, (uint16_t)(0x4400u + n));
                put16(mem, WIDTAB + n * 2u, (uint16_t)(0x3300u + n));
            }
            put32(mem, WPTR, WHTAB);
            /* The queues the spawn insert walks need terminators
             * rather than an all-zero image. */
            memset(mem + WSCRATCH, 0, 0x420);
            mem[WSCRATCH + 0x40u] = 0xFF;
            mem[WSCRATCH + 0x80u] = 0xFF;
            put16(mem, WGATE, 3);
            mem[WARM] = 1;

            /* j0 and j1: either gate shut does nothing. */
            put16(mem, WGATE, 2);
            put16(mem, WRECS + 2u, 5);
            sis_1844a(&w);
            check(get16(mem, WRECS + 2u) == 5,
                  "1844a a state other than 3 does nothing");
            put16(mem, WGATE, 3);
            mem[WARM] = 0;
            sis_1844a(&w);
            check(get16(mem, WRECS + 2u) == 5,
                  "1844a a clear arm byte does nothing");
            mem[WARM] = 1;

            /* j2: a countdown that does not reach zero. */
            put16(mem, WRECS + 2u, 5);
            put32(mem, WRECS + 8u, WSEQ);
            sis_1844a(&w);
            check(get16(mem, WRECS + 2u) == 4, "1844a the countdown steps");
            check(get32(mem, WRECS + 8u) == WSEQ,
                  "1844a the pointer is untouched");

            /* j4: the -1 state advances the pointer by one long,
             * and a non-terminator there ends it. Done before j3
             * so the record is still parked. */
            put16(mem, WRECS + 2u, 0xFFFFu);
            put32(mem, WRECS + 8u, WSEQ);
            sis_1844a(&w);
            check(get32(mem, WRECS + 8u) == WSEQ + 4u,
                  "1844a the pointer advances");
            check(get16(mem, WRECS + 2u) == 0xFFFFu, "1844a and -1 is kept");

            /* j5: the terminator with an id under $18 reloads
             * from idtab. */
            put16(mem, WRECS + 2u, 0xFFFFu);
            put32(mem, WRECS + 8u, WSEQ);
            put32(mem, WSEQ + 4u, 0xFFFFFFFFul);
            mem[WRECS] = 3;
            sis_1844a(&w);
            check(get16(mem, WRECS + 2u) == 0x3303u,
                  "1844a an id under $18 uses idtab");

            /* j6: an id of $18 or over biases by $18. */
            put16(mem, WRECS + 2u, 0xFFFFu);
            put32(mem, WRECS + 8u, WSEQ);
            mem[WRECS] = 0x1A;
            sis_1844a(&w);
            check(get16(mem, WRECS + 2u) == 0x4402u,
                  "1844a an id over $18 biases by $18");
            mem[WRECS] = 0;

            /* j7: the last of the thirty-six is walked. */
            put32(mem, WSEQ + 4u, 0x1001u);
            put16(mem, WRECS + 35u * 0x10u + 2u, 5);
            sis_1844a(&w);
            check(get16(mem, WRECS + 35u * 0x10u + 2u) == 4,
                  "1844a the last record is walked");

            /* j3: a countdown reaching zero arms the record. */
            put16(mem, WRECS + 2u, 1);
            put32(mem, WRECS + 8u, WSEQ);
            sis_1844a(&w);
            check(get16(mem, WRECS + 2u) == 0xFFFFu,
                  "1844a reaching zero sets -1");
            /* Exactly $21342: the advance lives in the -1 branch,
             * which this call does not re-enter for this record. */
            check(get32(mem, WRECS + 8u) == 0x21342u,
                  "1844a and points +8 at $21342");
        }
    }
    {
        /* Record advance by the indexed byte times six. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        /* THE RECORD, and here it earns its keep twice over: the
         * routine advances def_cur FROM def_base, which is the pair
         * records.h had named the wrong way round. */
        struct sis_marble_rec *rec = (struct sis_marble_rec *)slot;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        rec->def_base = 0x200;
        rec->def_cur = 0x400;
        mem[0x404] = 12;
        sis_recadv(rec, 2);
        check(rec->def_cur == 0x248, "recadv step");
        /* The index reaches a different byte, which diff_160ae's R5
         * pins on the board and no host row did: with no `mem` to
         * pass, the staged image is the only thing the call reads. */
        mem[0x407] = 3;
        rec->def_cur = 0x400;
        sis_recadv(rec, 5);
        check(rec->def_cur == 0x212, "recadv index");
    }
    {
        /* Mode dispatcher: 0x20 steps, 0x22 picks best
         * first, anything else holds still. */
        /* THE TARGET TABLE IS AT ITS REAL ADDRESS, because
         * sis_modeset reads sis_extab_t1 from the map now rather
         * than taking it as `eff6`. It was 0x100 in a 0x500 array;
         * the array spans $1EFF6 instead, which is 124 KB of .bss
         * and costs nothing to clear. GROWN rather than moved to
         * calloc for the $13ADE block's reason: the `sizeof mem`
         * below stays correct, where a pointer would make it 8. */
        static uint8_t mem[SIS_EXTAB_T1_ADDR + 0x10u];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        /* THE RECORD, as the waypick block above holds one. */
        struct sis_marble_rec *rec = (struct sis_marble_rec *)slot;
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        put32(mem, SIS_EXTAB_T1_ADDR, 0x300);
        rec->ext_idx = 0;
        put32(slot, 0x72, 0x200);
        put32(slot, 0x6E, 0x400);
        mem[0x402] = 0;
        mem[0x403] = 6;
        mem[0x404] = 12;
        mem[0x405] = 18;
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + (size_t)((0 + i * 6) * 1u), recs[i], 6);
        rec->h.mode = 0x20;
        sis_modeset(rec);
        check(rec->def_cur == 0x200, "modeset space");
        rec->def_cur = 0x400;
        rec->h.mode = 0x22;
        sis_modeset(rec);
        check(rec->def_cur == 0x224, "modeset quote");
        rec->def_cur = 0x400;
        rec->h.mode = 0x23;
        sis_modeset(rec);
        check(rec->def_cur == 0x400, "modeset other");
        /* THE NEGATIVE ARM, which the three rows above never
         * reached: $1606C compares the SIGN-EXTENDED byte, so a
         * mode of $80 is less than $20 and holds still, where an
         * unsigned read would see 128 and fall through to the
         * $22 test. Cheap to add and it pins the int8_t. */
        rec->def_cur = 0x400;
        rec->h.mode = 0x80;
        sis_modeset(rec);
        check(rec->def_cur == 0x400, "modeset negative");
    }
    {
        /* Chase: single live slot sets 0x21, the s5 slot,
         * and +0x7A from the match. Vectors from the
         * independent model in /tmp/mover_model.py. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(mem, 0x100 + 0x0C, 0x00180000u);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 7;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        put32(slot, 0x0C, 0x00100000u);
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        put16(slot, 0x6C, 1);
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x21, "chase mode");
        check(get16(slot, 0x7A) == 7, "chase index");
        check(get32(slot, 0x68) == 0x000C0000u, "chase scale");
    }
    {
        /* No match falls through to 0x20 with the flag
         * path (+0x68) and the record advance. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(slot, 0x0C, 0x00100000u);
        slot[0x1B] = 6;
        slot[0x1A] = 0x04;
        put32(slot, 0x72, 0x500);
        put32(slot, 0x6E, 0x400);
        mem[0x402] = 3;
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x20, "chase nomatch mode");
        check(get32(slot, 0x68) == 0x00070000u, "chase nomatch s5");
        check(get32(slot, 0x6E) == 0x512u, "chase nomatch rec");
    }
    {
        /* Entry 0x23 with no match keeps the mode; with the
         * flag set it still writes +0x68. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        static uint8_t slot2[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(slot2, 0, sizeof slot2);
        memset(&mv, 0, sizeof mv);
        slot[0x1A] = 0x23;
        put32(slot, 0x68, 0x00AA5500u);
        slot2[0x1A] = 0x23;
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x23, "chase keep mode");
        check(get32(slot, 0x68) == 0x00AA5500u, "chase keep word");
        sis_chase(slot2, 1, &mv);
        check(slot2[0x1A] == 0x23, "chase keep mode2");
        check(get32(slot2, 0x68) == 0x00070000u, "chase flag word");
    }
    {
        /* Two-player pick: the 2x2 slot wins over the
         * origin slot; reversed positions pick slot 0. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 4;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        mem[0x100 + 0x36] = 0;
        put32(mem, 0x1E2 + 0x0C, 0x00100000u);
        mem[0x1E2 + 0x18] = 1;
        mem[0x1E2 + 0x19] = 9;
        mem[0x1E2 + 0x1A] = 0;
        mem[0x1E2 + 0x1B] = 5;
        mem[0x1E2 + 0x36] = 0;
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        sis_chase(slot, 0, &mv);
        check(get16(slot, 0x7A) == 9, "chase pair pick1");
        check(slot[0x1A] == 0x20, "chase pair mode1");
        put32(mem, 0x100 + 0x0C, 0x00280000u);
        sis_chase(slot, 0, &mv);
        check(get16(slot, 0x7A) == 4, "chase pair pick0");
    }
    {
        /* Match on a position record drops a 0x23 mode to
         * 0x20 and advances through the flag path. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        mem[0x400] = 3;
        mem[0x401] = 3;
        mem[0x402] = 5;
        put32(slot, 0x0C, 0x00180000u);
        put32(slot, 0x10, 0x00180000u);
        slot[0x1B] = 5;
        slot[0x1A] = 0x23;
        put32(slot, 0x6E, 0x400);
        put32(slot, 0x72, 0x200);
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 1;
        mv.cslots = 1;
        sis_match(slot, &mv);
        check(slot[0x1A] == 0x20, "match mode");
        check(get32(slot, 0x68) == 0x00070000u, "match scale");
        check(get32(slot, 0x6E) == 0x21Eu, "match record");
    }
    {
        /* No match with mode 0x23 takes the nearest path
         * and leaves the mode alone. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        struct sis_mover mv;
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + (size_t)(i * 6), recs[i], 6);
        mem[0x200 + 24] = 0xFF;
        mem[0x400] = 9;
        mem[0x401] = 9;
        put32(slot, 0x6E, 0x400);
        put32(slot, 0x72, 0x200);
        slot[0x1A] = 0x23;
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 0;
        mv.cslots = 0;
        sis_match(slot, &mv);
        check(slot[0x1A] == 0x23, "match keep mode");
        check(get32(slot, 0x6E) == 0x206, "match nearest");
    }
    {
        /* Fall clamp: the 0x08 long steps down and pins at
         * -0x50000 while the quiet tail changes nothing else. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        mem[0x400] = 0xFF;
        put32(slot, 0x00, 0x00010000u);
        put32(slot, 0x08, 0xFFA40000u);
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        slot[0x36] = 2;
        put32(slot, 0x6E, 0x400);
        put32(slot, 0x68, 0x12345678u);
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        sis_mover(slot, &mv);
        check(get32(slot, 0x08) == 0xFFFB0000u, "mover clamp");
        check(slot[0x1A] == 0x20, "mover quiet mode");
        check(get32(slot, 0x68) == 0x12345678u, "mover keeps word");
        check(get32(slot, 0x00) == 0x00010000u, "mover keeps vel");
    }
    {
        /* Record-path adjust: entry 0x20 becomes 0x21 on a
         * close match, then the anchor steers the velocity. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(mem, SIS_EXTAB_T1_ADDR + 8, 0x410);
        put32(mem, 0x410 + 0x0C, 0x00030000u);
        put32(mem, 0x410 + 0x10, 0x00010000u);
        mem[0x410 + 0x18] = 1;
        mem[0x410 + 0x19] = 7;
        mem[0x410 + 0x1A] = 1;
        mem[0x410 + 0x1B] = 5;
        put32(mem, 0x100 + 0x0C, 0x00030000u);
        put32(mem, 0x100 + 0x10, 0x00010000u);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 2;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        put32(slot, 0x0C, 0x00010000u);
        put32(slot, 0x10, 0);
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        put16(slot, 0x6C, 1);
        put32(slot, 0x68, 0);
        put32(slot, 0x7A, 0);
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 1;
        mv.cslots = 1;
        sis_mover(slot, &mv);
        check(slot[0x1A] == 0x21, "mover rec mode");
        check(get32(slot, 0x68) == 0x00010000u, "mover rec scale");
        check(get16(slot, 0x7A) == 2, "mover rec index");
        check(get32(slot, 0x00) == 0x6BCu, "mover rec vx");
        check(get32(slot, 0x04) == 0x35Eu, "mover rec vy");
    }
    {
        /* Far record: 0x22 chase, waypoint-driven record
         * advance, u3 below 0x40. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        struct sis_mover mv;
        unsigned int i;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(mem, 0x100 + 0x10, 0x00280000u);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 4;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + (size_t)(i * 6), recs[i], 6);
        put32(slot, 0x7A, 0);
        put32(slot, 0x72, 0x200);
        put32(slot, 0x6E, 0x400);
        mem[0x402] = 0;
        mem[0x403] = 6;
        mem[0x404] = 12;
        mem[0x405] = 18;
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        put16(slot, 0x6C, 1);
        sis_host_image = mem;
        mv.wbase = 0x100;
        mv.nslots = 1;
        mv.cslots = 1;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x22, "chase far mode");
        check(get32(slot, 0x68) == 0x00080000u, "chase far scale");
        check(get32(slot, 0x6E) == 0x224, "chase far record");
        check(get16(slot, 0x7A) == 4, "chase far index");
    }
    {
        /* Sound trigger: enabled stages the id and reports
         * 1; disabled leaves the latch and reports 0. */
        static uint8_t mem[0x20];

        /* The disable cell is a WORD ($158B0 is tst.w), so the
         * latch cannot sit at dis+1 the way it used to here: the
         * id written there read back as "disabled" on the next
         * call. On the board they are separate cells. */
        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        check(sis_sound(0x10, 0x18, 0x45) == 1, "sound on ret");
        check(mem[0x18] == 0x45, "sound on latch");
        mem[0x18] = 0;
        mem[0x10] = 1;
        check(sis_sound(0x10, 0x18, 0x45) == 0,
              "sound off ret");
        check(mem[0x18] == 0, "sound off latch");
        /* The low half of the word suppresses too, which is the
         * half a byte test used to miss. */
        mem[0x10] = 0;
        mem[0x11] = 1;
        check(sis_sound(0x10, 0x18, 0x45) == 0,
              "sound off on the low half of the word");
        check(mem[0x18] == 0, "sound off low half latch");
        /* THE ID GOES IN THE EVEN BYTE, and the snapshot oracle's
         * declared correspondence is aimed there: it compares our
         * mailbox at $401C48 against the ROM's soundlatch, so an id
         * that landed in the ODD byte would make that check find
         * nothing and report agreement. Phosphor hit exactly that
         * while building the correspondence - a word store of an
         * 8-bit id lands at +1 - and the generated map declares
         * sis_snd_latch as one byte at an EVEN address only because
         * it abuts the word-aligned table at $401C28. So assert the
         * store's width here: widen the declaration or reach the cell
         * through wr_be16 and this fails rather than going quiet. */
        mem[0x18] = 0;
        mem[0x19] = 0;
        mem[0x10] = 0;
        mem[0x11] = 0;
        check(sis_sound(0x10, 0x18, 0x45) == 1, "sound width ret");
        check(mem[0x18] == 0x45, "the id is in the even byte");
        check(mem[0x19] == 0, "the id did not spill into the odd byte");
    }
    {
        /* Death jingle: 0x3A then 0x3B, or 0x3A alone on
         * level 2; nothing when disabled.
         *
         * ON THE REAL CELLS. sis_diesound takes no arguments now -
         * the sound pair and the level word are its own absolutes, as
         * they are in $15884 - so the fixture stages them where the
         * routine reads them. That needs the full image: the level
         * word is at $400394, which a 32-byte array cannot hold. */
        uint8_t *mem = host_image();

        sis_diesound();
        check(mem[SIS_SND_LATCH_ADDR] == 0x3B, "diesound lvl0");
        put16(mem, SIS_LEVEL_ADDR, 2);
        sis_diesound();
        check(mem[SIS_SND_LATCH_ADDR] == 0x3A, "diesound lvl2");
        mem[SIS_SND_LATCH_ADDR] = 0;
        mem[SIS_SND_DISABLE_ADDR] = 1;
        put16(mem, SIS_LEVEL_ADDR, 0);
        sis_diesound();
        check(mem[SIS_SND_LATCH_ADDR] == 0, "diesound disabled");
        host_release(mem);
    }
    {
        /* Queue delete: hit zeroes the entry and shifts
         * the tail; miss and full-queue edges included.
         *
         * THE REAL QUEUE AND ENTRY TABLE, since sis_unqueue dropped
         * `mem`, `q` and `t1` - $18F52 and $18F70 load $4003BC and
         * $1F0E2 as immediates. The old $20/$40 staging proved only
         * that the routine walks whatever queue it is handed. The entry
         * records stay in the low region: the table holds POINTERS and
         * the fixture still chooses where they point. */
        uint8_t *mem = host_image();
        unsigned int i;

        put32(mem, SIS_IDMAP_ADDR, 0x100);
        put32(mem, SIS_IDMAP_ADDR + 4, 0x110);
        put32(mem, SIS_IDMAP_ADDR + 5 * 4, 0x120);
        mem[0x100] = 2;
        mem[0x101] = 7;
        mem[0x110] = 1;
        mem[0x111] = 3;
        mem[0x120] = 2;
        mem[0x121] = 5;
        mem[SIS_DLIST_ADDR] = 0;
        mem[SIS_DLIST_ADDR + 1] = 1;
        mem[SIS_DLIST_ADDR + 2] = 0xFF;
        check(sis_unqueue(2, 7) == 1, "unqueue hit");
        check(mem[0x100] == 0, "unqueue entry zero");
        check(mem[SIS_DLIST_ADDR] == 1 && mem[SIS_DLIST_ADDR + 1] == 0xFF,
              "unqueue shift");
        check(sis_unqueue(9, 9) == 0, "unqueue miss");
        check(mem[SIS_DLIST_ADDR] == 1 && mem[SIS_DLIST_ADDR + 1] == 0xFF,
              "unqueue miss kept");
        for (i = 0; i < 31; i++)
            mem[SIS_DLIST_ADDR + i] = (uint8_t)(i % 16);
        check(sis_unqueue(2, 5) == 1, "unqueue full");
        check(mem[SIS_DLIST_ADDR + 5] == 6 &&
              mem[SIS_DLIST_ADDR + 0x1D] == 0x0E &&
              mem[SIS_DLIST_ADDR + 0x1E] == 0xFF, "unqueue full shift");
        host_release(mem);
    }
    {
        /* Award: table delta into +0xBC with the flag bit,
         * table long into `award`, status bytes set.
         *
         * THE REAL ADDRESSES NOW, because sis_award dropped `mem` and
         * its three address arguments: the two tables are immediates in
         * $285B0 and the flag is sis_accum's. So the fixture stages
         * sis_awarddelta, sis_awardlong and the score-request cell
         * where the routine actually reads them, which needs the
         * four-megabyte host image rather than a 2K scratch buffer -
         * the fake $310/$340/$300 could not have caught a wrong table
         * address, and that is the whole point of the move. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        memset(slot, 0, sizeof slot);
        put16(mem, SIS_AWARDDELTA_ADDR + 3 * 2, 0x03E8);
        put16(mem, SIS_AWARDDELTA_ADDR + 10 * 2, 0x0DAC);
        put32(mem, SIS_AWARDLONG_ADDR + 3 * 4, 0x223AAu);
        put32(mem, SIS_AWARDLONG_ADDR + 10 * 4, 0x223FEu);
        slot[0x19] = 5;
        sis_award((struct sis_player_rec *)slot, 3);
        check(get32(slot, 0xBC) == 0x3E8u, "award accum");
        check(mem[SIS_SCORE_REQUEST_ADDR] == 0x20, "award flag");
        check(get32(slot, 0xD4) == 0x223AAu, "award addr");
        check(slot[0x68] == 0 && slot[0x69] == 0xFF &&
              slot[0x70] == 0 && slot[0xD8] == 1,
              "award status");
        memset(slot, 0, sizeof slot);
        slot[0x19] = 2;
        sis_award((struct sis_player_rec *)slot, 10);
        check(get32(slot, 0xBC) == 0xDACu, "award accum10");
        check(get32(slot, 0xD4) == 0x223FEu, "award addr10");
        host_release(mem);
    }
    {
        /* Slot kill: clear zeroes the mode and unqueues
         * (2, id); grant awards index 3 to live non-mode-2
         * slots only; an empty count is a no-op.
         *
         * THE BIG IMAGE, because the grant arm reaches sis_award, which
         * reads sis_awarddelta and sis_awardlong at their real
         * addresses now. A 2K buffer cannot hold them. */
        uint8_t *mem = host_image();
        /* THE SWEPT ARRAY IS AT ITS REAL ADDRESS NOW. `k.base = 0x400`
         * and `k.cnt = 0x700` stood here, and staging the player slots
         * at a fixture offset tested nothing about WHICH array $15BD0
         * walks - it walks $400018 for $400396 records, both as
         * instruction literals. Spelled through the record's sizeof so
         * the stride cannot drift from records.h. */
        const uint32_t sl = SIS_SLOTS_ADDR;
        const uint32_t st = (uint32_t)sizeof(struct sis_player_rec);

        /* The real queue and entry table too: sis_unqueue dropped its
         * base and both addresses the same way sis_award did. */
        put32(mem, SIS_IDMAP_ADDR, 0x100);
        mem[0x100] = 2;
        mem[0x101] = 7;
        mem[SIS_DLIST_ADDR] = 0;
        mem[SIS_DLIST_ADDR + 1] = 0xFF;
        put16(mem, SIS_NSLOTS_ADDR, 3);
        mem[sl + 0x18] = 1;
        mem[sl + 0x19] = 7;
        mem[sl + st + 0x18] = 2;
        mem[sl + st + 0x19] = 2;
        mem[sl + 2 * st + 0x18] = 1;
        mem[sl + 2 * st + 0x19] = 3;
        /* The real tables and the real flag, since sis_award reaches
         * them itself now - see the award block above. `k.accflag`,
         * `k.t2` and `k.t3` carried them here and are dead. */
        put16(mem, SIS_AWARDDELTA_ADDR + 3 * 2, 0x03E8);
        put32(mem, SIS_AWARDLONG_ADDR + 3 * 4, 0x223AAu);
        /* `.q` and `.t1` are dead - sis_unqueue reaches both itself. */
        sis_killslot((struct sis_rec_head *)(mem + sl),1, 1);
        check(mem[sl + 0x18] == 0, "killslot clear");
        check(mem[0x100] == 0, "killslot unqueue");
        check(mem[SIS_DLIST_ADDR] == 0xFF, "killslot queue");
        check(mem[SIS_SCORE_REQUEST_ADDR] == 0x08, "killslot flag");
        check(get32(mem, sl + st + 0xBC) == 0,
              "killslot skip");
        check(get32(mem, sl + 2 * st + 0xBC) == 0x3E8u,
              "killslot grant");
        put16(mem, SIS_NSLOTS_ADDR, 0);
        mem[sl + 2 * st + 0x18] = 1;
        put32(mem, sl + 2 * st + 0xBC, 0);
        sis_killslot((struct sis_rec_head *)(mem + sl),0, 1);
        check(get32(mem, sl + 2 * st + 0xBC) == 0,
              "killslot empty");
        host_release(mem);
    }
    {
        /* Each support bit through anchor and ride. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];
        static const struct {
            const char *tag;
            uint8_t foff;
            uint8_t fval;
            uint16_t g9e;
            uint16_t ga0;
            int16_t d69a;
            int16_t d69c;
            uint8_t mask;
            uint32_t h14;
        } bits[8] = {
            { "sup b0", 0x02, 1, 2, 0, 0, 0, 0x01, 0x120000u },
            { "sup b1", 0x04, 1, 0, 5, 0, 0, 0x02, 0x120000u },
            { "sup b2", 0x06, 1, 5, 0, 0, 0, 0x04, 0x120000u },
            { "sup b3", 0x08, 1, 0, 2, 0, 0, 0x08, 0x120000u },
            { "sup b4", 0x00, 1, 2, 5, -1, 1, 0x10, 0x120000u },
            { "sup b5", 0x00, 2, 5, 6, 1, 1, 0x20, 0x120000u },
            { "sup b6", 0x00, 4, 5, 2, 1, -1, 0x40, 0x120000u },
            { "sup b7", 0x00, 8, 2, 3, -1, -1, 0x80, 0x110000u },
        };
        unsigned int i;

        /* sis_support reaches sis_sound, which takes no `mem` - so the
           base SIS_AT adds has to be this block's fixture. Blocks that
           zero theirs with memset set it there; this one stages with
           sup_base instead. */
        for (i = 0; i < 8; i++) {
        sup_base(mem, SF_DISP, slot, SF_T0);
            mem[SF_DISP + bits[i].foff] = bits[i].fval;
            put16(mem, SF_DISP + 0x34, bits[i].g9e);
            put16(mem, SF_DISP + 0x36, bits[i].ga0);
            put16(mem, SF_DISP + 0x30,
                  (uint16_t)(100 + bits[i].d69a));
            put16(mem, SF_DISP + 0x32,
                  (uint16_t)(200 + bits[i].d69c));
            sis_support((struct sis_player_rec *)slot, 0x100000);
            check(slot[0x37] == bits[i].mask, bits[i].tag);
            check(slot[0x36] == 1, bits[i].tag);
            check(get32(slot, 0x08) == 0xFFFFA000u, bits[i].tag);
            check(get32(slot, 0x14) == bits[i].h14, bits[i].tag);
        }
        host_release(mem);
    }
    {
        /* Bits 0 and 1 together pick the lower ride cost. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches its cells through SIS_AT now that it
         * has no `mem`, so the image pointer must be live. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        mem[SF_DISP + 0x02] = 1;
        mem[SF_DISP + 0x04] = 1;
        put16(mem, SF_DISP + 0x34, 2);
        put16(mem, SF_DISP + 0x36, 5);
        put16(mem, SF_DISP + 0x0A, 3);
        put16(mem, SF_DISP + 0x0C, 2);
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(slot[0x37] == 3, "sup b01 mask");
        check(slot[0x36] == 1, "sup b01 state");
        check(get32(slot, 0x14) == 0x120000u, "sup b01 ride");
        host_release(mem);
    }
    {
        /* Class 0x00 takes the marble branch. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches its cells through SIS_AT now that it
         * has no `mem`, so the image pointer must be live. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        mem[SF_DISP + 0x02] = 1;
        put16(mem, SF_DISP + 0x34, 2);
        put16(mem, SF_DISP + 0x36, 0);
        slot[0x58] = 0;
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(slot[0x37] == 1, "sup cls0 mask");
        check(slot[0x36] == 1, "sup cls0 state");
        host_release(mem);
    }
    {
        /* A non-marble class with support is a no-op. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches its cells through SIS_AT now that it
         * has no `mem`, so the image pointer must be live. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        mem[SF_DISP + 0x02] = 1;
        put16(mem, SF_DISP + 0x34, 2);
        put16(mem, SF_DISP + 0x36, 0);
        slot[0x58] = 0x41;
        slot[0x37] = 0xFF;
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(slot[0x37] == 0xFF, "sup nmar mask");
        check(slot[0x36] == 0, "sup nmar state");
        host_release(mem);
    }
    {
        /* Empty sky with a tall fall lifts to 2 with sound. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches sis_sound, which takes no `mem`. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        slot[0x58] = 0x41;
        put32(slot, 0x14, 0x170000u);
        put32(slot, 0x08, 0xDEAD0000u);
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(slot[0x36] == 2, "sup fall state");
        check(get32(slot, 0x08) == 0xFFFFA000u, "sup fall addr");
        check(get16(slot, 0x2E) == 100, "sup fall anchor x");
        check(get16(slot, 0x30) == 200, "sup fall anchor y");
        check(mem[BNC_LATCH] == 0x45, "sup fall sound");
        host_release(mem);
    }
    {
        /* A short fall stays grounded with no sound. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches its cells through SIS_AT now that it
         * has no `mem`, so the image pointer must be live. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        slot[0x58] = 0x41;
        put32(slot, 0x14, 0x110000u);
        put32(slot, 0x08, 0xDEAD0000u);
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(slot[0x36] == 0, "sup short state");
        check(get32(slot, 0x08) == 0, "sup short addr");
        check(mem[0x11] == 0, "sup short quiet");
        host_release(mem);
    }
    {
        /* State 2 under empty sky is untouched. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches its cells through SIS_AT now that it
         * has no `mem`, so the image pointer must be live. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        slot[0x58] = 0x41;
        slot[0x36] = 2;
        put32(slot, 0x08, 0x12340000u);
        put32(slot, 0x14, 0x170000u);
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(slot[0x36] == 2, "sup st2 state");
        check(get32(slot, 0x08) == 0x12340000u, "sup st2 addr");
        check(mem[BNC_LATCH] == 0, "sup st2 quiet");
        host_release(mem);
    }
    {
        /* Anchored near support rides without re-anchoring. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches its cells through SIS_AT now that it
         * has no `mem`, so the image pointer must be live. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        mem[SF_DISP + 0x02] = 1;
        put16(mem, SF_DISP + 0x34, 2);
        put16(mem, SF_DISP + 0x36, 0);
        slot[0x36] = 1;
        slot[0x37] = 1;
        put16(slot, 0x2E, 100);
        put16(slot, 0x30, 200);
        put32(slot, 0x08, 0x12345678u);
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(get32(slot, 0x14) == 0x120000u, "sup near ride");
        check(get32(slot, 0x08) == 0x12345678u, "sup near kept");
        host_release(mem);
    }
    {
        /* An anchor two or more off skips the ride. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];

        /* sis_support reaches its cells through SIS_AT now that it
         * has no `mem`, so the image pointer must be live. */
        sup_base(mem, SF_DISP, slot, SF_T0);
        mem[SF_DISP + 0x02] = 1;
        put16(mem, SF_DISP + 0x34, 2);
        put16(mem, SF_DISP + 0x36, 0);
        slot[0x36] = 1;
        slot[0x37] = 1;
        put16(slot, 0x2E, 100);
        put16(slot, 0x30, 195);
        put32(slot, 0x14, 0x100000u);
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(get32(slot, 0x14) == 0x100000u, "sup far kept");
        host_release(mem);
    }
    {
        /* Presupport flags and heights from the extents. */
        /* REAL ADDRESSES NOW, because sis_supflags takes no arguments
         * and reaches both cells through SIS_AT. The image is calloc'd
         * and sized from the map for the reason every other block here
         * gives: a static would have to span $401C68 of mostly
         * untouched .bss, and `sizeof` on a pointer would silently
         * turn each per-case clear into eight bytes. SF_DISP and
         * SF_EXT replace the bare 0x100 and 0x200 so the two bases are
         * named once rather than spelled into thirty-odd offsets. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            uint16_t ext[16];
            uint8_t flags[5];
            uint16_t hs[8];
        } rows[7] = {
            { "pre n1",
              { 5, 10, 10, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 30, 40, 40, 5 },
              { 0, 1, 0, 0, 0 },
              { 18, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre n2",
              { 5, 10, 10, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 20, 40, 40, 5 },
              { 0, 2, 0, 0, 0 },
              { 13, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre n3",
              { 5, 30, 30, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 40, 50, 50, 50 },
              { 0, 3, 0, 0, 0 },
              { 33, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre eq",
              { 50, 50, 50, 50, 50, 50, 50, 50,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 0, 0, 0, 0, 0 },
              { 93, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre d0",
              { 20, 10, 10, 10, 50, 50, 50, 50,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 1, 0, 0, 0, 0 },
              { 93, 93, 93, 93, 13, 93, 93, 93 } },
            { "pre d4",
              { 10, 20, 30, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 0x10, 3, 3, 0, 0 },
              { 33, 23, 93, 93, 23, 93, 93, 93 } },
            { "pre d01",
              { 20, 10, 10, 10, 10, 20, 10, 10,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 3, 0, 0, 0, 0 },
              { 93, 93, 93, 93, 13, 13, 93, 93 } },
        };
        unsigned int i;
        unsigned int k;

        for (i = 0; i < 7; i++) {
            /* Only the two staged spans, not the whole image: a
             * four-megabyte memset per row would touch every page the
             * calloc deliberately left alone. */
            memset(mem + SF_DISP, 0, 0x40u);
            memset(mem + SF_EXT, 0, 0x20u);
            for (k = 0; k < 8; k++)
                put16(mem, SF_DISP + 0x0A + k * 2, 100);
            put16(mem, SF_DISP + 0x2A, 7);
            put16(mem, SF_DISP + 0x34, 0);
            put16(mem, SF_DISP + 0x36, 4);
            for (k = 0; k < 16; k++)
                put16(mem, SF_EXT + k * 2, rows[i].ext[k]);
            sis_supflags();
            check(mem[SF_DISP + 0x00] == rows[i].flags[0], rows[i].tag);
            check(mem[SF_DISP + 0x02] == rows[i].flags[1], rows[i].tag);
            check(mem[SF_DISP + 0x04] == rows[i].flags[2], rows[i].tag);
            check(mem[SF_DISP + 0x06] == rows[i].flags[3], rows[i].tag);
            check(mem[SF_DISP + 0x08] == rows[i].flags[4], rows[i].tag);
            for (k = 0; k < 8; k++)
                check(get16(mem, SF_DISP + 0x0A + k * 2) ==
                      rows[i].hs[k], rows[i].tag);
        }
        host_release(mem);
    }
    {
        /* Velocity swap exchanges the first two longs. */
        static uint8_t slot[0x10];

        memset(slot, 0, sizeof slot);
        put32(slot, 0, 0x11111111u);
        put32(slot, 4, 0x22222222u);
        sis_swapvel((struct sis_rec_head *)slot);
        check(get32(slot, 0) == 0x22222222u, "swapvel first");
        check(get32(slot, 4) == 0x11111111u, "swapvel second");
    }
    {
        /* Velocity quarter-turn: the five cases
         * diff_1286e.rhai runs on the board. J1 and J3 are the
         * ones that fail a port which only swaps or only
         * negates. */
        static uint8_t slot[0x100];

        memset(slot, 0, sizeof slot);
        put32(slot, 0, 1);
        put32(slot, 4, 2);
        sis_turnvel((struct sis_rec_head *)slot);
        check(get32(slot, 0) == 0xFFFFFFFEu, "turnvel +0 is minus old +4");
        check(get32(slot, 4) == 0xFFFFFFFFu, "turnvel +4 is minus old +0");

        put32(slot, 0, 5);
        put32(slot, 4, 0);
        sis_turnvel((struct sis_rec_head *)slot);
        check(get32(slot, 0) == 0, "turnvel +0 takes the zero");
        check(get32(slot, 4) == 0xFFFFFFFBu, "turnvel +4 takes minus 5");

        put32(slot, 0, 0);
        put32(slot, 4, 0);
        sis_turnvel((struct sis_rec_head *)slot);
        check(get32(slot, 0) == 0, "turnvel zero stays zero");
        check(get32(slot, 4) == 0, "turnvel zero stays zero too");

        put32(slot, 0, 0xFFFFFFFDu);
        put32(slot, 4, 0xFFFFFFFCu);
        sis_turnvel((struct sis_rec_head *)slot);
        check(get32(slot, 0) == 4, "turnvel negatives come back positive");
        check(get32(slot, 4) == 3, "turnvel and in the other order");

        put32(slot, 0, 0x80000000u);
        put32(slot, 4, 1);
        sis_turnvel((struct sis_rec_head *)slot);
        check(get32(slot, 0) == 0xFFFFFFFFu, "turnvel +0 is minus 1");
        check(get32(slot, 4) == 0x80000000u,
              "turnvel $80000000 negates to itself");
    }
    {
        /* Round banner. The board differential owns the blit
         * sequence and the two gates; these own the fraction
         * strings, which it cannot reach without staging a BIOS
         * descriptor it has no business staging. */
/* THE REAL ADDRESSES, every one: sis_28232 reaches all eight itself
 * now, so a fixture alias would be read by nothing. The two tables are
 * in ROM at $23C04 and $23C18, which this image spans because it is the
 * 4MB one - a 0x400 array could not hold a $40xxxx cell at all. BN_BUF
 * stays a low scratch address because it is only ever reached through
 * the pointer the descriptor holds. */
#define BN_SETUP 0x400392u
#define BN_IDX 0x4003DEu
#define BN_FRAC 0x4003EAu
#define BN_DESC 0x400428u
#define BN_BUF 0x140u
#define BN_TAB0 0x23C04u
#define BN_TAB1 0x23C18u
        uint8_t *mem = host_image();
        struct sis_28232 bn;
        struct bios_blit st;
        static const struct { int16_t rem; const char *s; } want[] = {
            { 3, "1/4" }, { 4, "1/3" }, { 6, "1/2" },
            { 8, "2/3" }, { 9, "3/4" }, { 0, "   " },
            { 1, "   " }, { 11, "   " },
        };
        unsigned int k;

        for (k = 0; k < sizeof want / sizeof want[0]; k++) {
            /* Clears only the cells this case uses: the image is 4MB
             * and demand-paged, so zeroing the whole of it per case
             * would cost more than the test. */
            put16(mem, BN_SETUP, 0);
            put16(mem, BN_IDX, 0);
            put16(mem, BN_FRAC, 0);
            put32(mem, BN_DESC + 2u, 0);
            memset(mem + BN_BUF, 0, 0x10);
            memset(&st, 0, sizeof st);
            memset(&bn, 0, sizeof bn);
            /* The eight addresses are the routine's own now; the blit
             * witness is all that is left to wire. */
            bn.stage = &st;
            put32(mem, BN_DESC + 2u, BN_BUF);
            put16(mem, BN_IDX, 0);
            put16(mem, BN_FRAC, (uint16_t)(12 * 2 + want[k].rem));
            sis_28232(&bn);
            check(mem[BN_BUF] == 0x20, "28232 a leading space");
            check(mem[BN_BUF + 1u] == (uint8_t)want[k].s[0],
                  "28232 the fraction's first character");
            check(mem[BN_BUF + 2u] == (uint8_t)want[k].s[1],
                  "28232 its second");
            check(mem[BN_BUF + 3u] == (uint8_t)want[k].s[2],
                  "28232 its third");
            check(mem[BN_BUF + 4u] == 0, "28232 and the terminator");
        }

        /* The setup word of 2 drops the attribute by $2000 and
         * suppresses the $1800 blits, so four calls become two. */
        memset(&st, 0, sizeof st);
        put32(mem, BN_DESC + 2u, BN_BUF);
        put16(mem, BN_IDX, 0xFFFFu);
        put16(mem, BN_SETUP, 0);
        sis_28232(&bn);
        check(st.n == 2u, "28232 an index of -1 stops after two blits");

        memset(&st, 0, sizeof st);
        put16(mem, BN_SETUP, 2);
        sis_28232(&bn);
        check(st.n == 1u, "28232 and a setup word of 2 leaves one");
        host_release(mem);
    }
    {
        /* Three-array seed. The tables carry a negative entry so
         * the sign extension before the shift is exercised, not
         * just assumed. */
#define SD_REC 0x100u
#define SD_T0 0x300u
#define SD_T1 0x310u
        static uint8_t mem[0x400];
        static const uint8_t t0[8] = { 0, 1, 2, 0x10, 0x7F, 0x80, 0xFF, 3 };
        static const uint8_t t1[8] = { 7, 0xF0, 0, 1, 0x40, 0xC0, 2, 0 };
        /* THE RECORD, so the checks name fields rather than the same
         * offsets the routine reaches - a wrong one was invisible on
         * both sides before. */
        struct sis_player_rec *rec = (struct sis_player_rec *)(mem + SD_REC);
        unsigned int k;

        memset(mem, 0x5A, sizeof mem);
        memcpy(mem + SD_T0, t0, 8);
        memcpy(mem + SD_T1, t1, 8);
        /* sis_windrose, not sis_25b40: the two were the same ROM
         * routine ported twice and the duplicate is gone. This
         * block kept its assertions - the negative entry below is
         * the one that matters - and only the call changed. */
        sis_windrose(rec, (const int8_t *)(mem + SD_T0),
                     (const int8_t *)(mem + SD_T1));
        check(rec->rose_sel == 0, "windrose rose_sel clears");
        for (k = 0; k < 8u; k++) {
            uint16_t a = (uint16_t)((uint16_t)(int16_t)(int8_t)t0[k] << 11);
            uint16_t b = (uint16_t)((uint16_t)(int16_t)(int8_t)t1[k] << 11);

            check(rec->rose[SIS_ROSE_X][k] == a,
                  "windrose rose_x");
            check(rec->rose[SIS_ROSE_Y][k] == b,
                  "windrose rose_y");
            check(rec->rose[SIS_ROSE_Z][k] == 0,
                  "windrose rose_z is zeroed");
        }
        /* $FF sign-extends to -1, so its word is $F800 rather
         * than the $7F800 a wider shift would truncate from. */
        check(get16(mem, SD_REC + 0x74u + 6u * 2u) == 0xF800u,
              "windrose a negative entry keeps its sign");
    }
    {
        /* Particle ring. With the sine table all zeros both
         * scaled terms vanish, so every particle lands at a
         * known place and passes the bounds. That makes the
         * CROSSED arrays decidable: ids 0 to 3 go to +0xA4 and
         * 4 upwards to +0x38. */
/* THE TWO TABLES ARE AT THEIR REAL ADDRESSES, because sis_13ade reads
 * them out of the map now rather than off a context. They were 0x400
 * and 0x800 in a 2 KB array; the array spans the higher of them now,
 * which is 124 KB of .bss and costs nothing to clear. Grown rather
 * than moved to calloc on purpose: every `sizeof mem` in this block
 * stays correct, where a pointer would silently make each one 8.
 *
 * THE OFFSET PAIRS STILL READ AS ZERO HERE, and the fixture never
 * staged them. THE SINE TABLE NO LONGER DOES: it is sis_sine, our own
 * computed array, which no staged image can zero. That is what gave
 * the ring block below real values to check. The trail tests further
 * down share PR_OFFS and follow automatically. */
#define PR_REC 0x100u
#define PR_SINE SIS_SINETAB_ADDR
#define PR_OFFS SIS_RINGOFFS_ADDR
        /* Sized past the SINE table's own span, which is the further
         * read: 402 folded steps is $324 bytes from $1EDA2, where the
         * offsets are eight pairs from $1EF32. Sizing to the offsets
         * alone left the sine reads off the end, and ASan said so. */
        /* SPANS THE EFFORT PAIR as well as the sine table, because the
         * $180BE vectors below stage the player slots and $4006AA /
         * $4006A8 at their real addresses - sis_180be takes no context
         * and reads all four from the map. */
        static uint8_t mem[SIS_EFFORTPAIR_ADDR + 0x10u];
        unsigned int k;
        int r;

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        mem[PR_REC + 0x57u] = 0x20;
        put32(mem, PR_REC + 0x1Eu, 0x00500050u);
        r = sis_13ade(PR_REC);
        check(mem[PR_REC + 0x57u] == 0x1F, "13ade the count steps down");
        check(r == 0, "13ade and the answer is 0 while it remains");
        check(mem[PR_REC + 0x1Cu] == 1, "13ade the +0x1C flag sets");
        check(get16(mem, PR_REC + 0x2Eu) == 0x0A,
              "13ade the angle advances by ten");
        /* THE RING IS A RING NOW, and these vectors could not fail
         * before. The comment above recorded that the sine table read
         * as zero out of the staged image, which is exactly what made
         * this block vacuous: c and s came back zero, so a1 and d0
         * were zero, every particle landed on the position itself,
         * and all eight crossed. The quadrant fold, the radius
         * scaling and the bounds test were none of them exercised -
         * the block agreed with any ring_fold that returned zeros.
         *
         * sis_sine is our own array now, computed and checked against
         * $1EDA2, so the staged image cannot zero it. The eight steps
         * advance $32 of 402 each, which crosses ALL FOUR of
         * ring_fold's arms, and d6 of $10 puts the radius at $40
         * about ($50,$50). Step 7 lands at an x of -10, outside the
         * -8 bound, so it is rejected: that is why the second array
         * takes three and not four, and it is the first time the
         * bounds test has decided anything here.
         *
         * THE EXPECTED TRIPLES ARE A REGRESSION FENCE AND NOT THE
         * AUTHORITY. They are this port's arithmetic written out;
         * what pins that arithmetic against the cartridge is the
         * board differential in tests/phosphor/diff_13ade.rhai, which
         * computes its own triples from the ROM's table at $1EDA2. */
        {
            static const struct {
                uint16_t off;
                uint16_t tag;
                uint16_t x;
                uint16_t y;
            } ring[] = {
                { 0xA4u +  0u, 0x10B,  27,  76 },
                { 0xA4u +  6u, 0x10C,  94,  68 },
                { 0xA4u + 12u, 0x10D, 154,  86 },
                { 0xA4u + 18u, 0x10E, 169, 120 },
                { 0x38u +  0u, 0x10F, 134, 149 },
                { 0x38u +  6u, 0x110,  67, 158 },
                { 0x38u + 12u, 0x111,   7, 140 }
            };

            for (k = 0; k < sizeof ring / sizeof ring[0]; k++) {
                check(get16(mem, PR_REC + ring[k].off) == ring[k].tag,
                      "13ade the accepted particle carries its tag");
                check(get16(mem, PR_REC + ring[k].off + 2u) == ring[k].x,
                      "13ade x is the position plus the folded cosine");
                check(get16(mem, PR_REC + ring[k].off + 4u) == ring[k].y,
                      "13ade y is the position plus the folded sine");
            }
            /* The eighth step was rejected, so the fourth slot of the
             * second array keeps the zero the entry walk left. */
            check(get16(mem, PR_REC + 0x38u + 18u) == 0,
                  "13ade the out-of-bounds particle writes nothing");
        }

        /* The three request values reseed rather than count. */
        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        mem[PR_REC + 0x57u] = 0x64;
        (void)sis_13ade(PR_REC);
        check(mem[PR_REC + 0x57u] == 0x2F, "13ade $64 reseeds to $30");

        memset(mem, 0, sizeof mem);
        mem[PR_REC + 0x57u] = 0x65;
        (void)sis_13ade(PR_REC);
        check(mem[PR_REC + 0x57u] == 0x17, "13ade $65 reseeds to $18");

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        mem[PR_REC + 0x57u] = 0x66;
        (void)sis_13ade(PR_REC);
        check(mem[PR_REC + 0x57u] == 0x23, "13ade $66 reseeds to $24");

        /* Mode $0B runs the radius backwards: the working count
         * becomes $24 minus itself, so a +0x57 of $20 gives an angle
         * of 4 and a radius of 2 rather than 32 and 16. The ring
         * collapses towards the position instead of growing.
         *
         * BOTH COORDINATES, BECAUSE y ALONE NEARLY CANCELS. With the
         * inversion the angle contributes 4 and the scaled pair
         * subtracts 4, so y lands on $50, the position itself, and an
         * assertion on y that happened to read $50 would look like a
         * passing test of nothing. Drop the inversion and the first
         * particle moves to ($1B,$4C) against ($4A,$50) - x is the
         * witness that actually separates them. */
        memset(mem, 0, sizeof mem);
        mem[PR_REC + 0x57u] = 0x20;
        mem[PR_REC + 0x1Au] = 0x0B;
        put32(mem, PR_REC + 0x1Eu, 0x00500050u);
        (void)sis_13ade(PR_REC);
        check(get16(mem, PR_REC + 0xA4u + 2u) == 0x4A,
              "13ade mode $0B inverts the count, in x");
        check(get16(mem, PR_REC + 0xA4u + 4u) == 0x50,
              "13ade mode $0B inverts the count, in y");

        /* The answer is the count reaching zero. */
        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        mem[PR_REC + 0x57u] = 1;
        put32(mem, PR_REC + 0x1Eu, 0x00500050u);
        r = sis_13ade(PR_REC);
        check(r == 1, "13ade the answer is 1 when the count runs out");

        {
            /* Particle trail. The source and destination are
             * made equal, so every interpolated particle lands
             * on the same point and the segments drop out,
             * leaving the phase gate and the crossed arrays as
             * the things under test. */
#define TR_PTRS 0x840u
#define TR_SLOT 0x860u
            struct sis_13d38 tr;
            int n;

            memset(&tr, 0, sizeof tr);
            sis_host_image = mem;
            tr.offs = PR_OFFS;
            tr.ptrs = TR_PTRS;

            /* A count of $20 puts the phase at zero, so every
             * particle is at or before the source. */
            memset(mem, 0, sizeof mem);
        sis_host_image = mem;
            put32(mem, TR_PTRS, TR_SLOT);
            put32(mem, TR_SLOT + 0x4Eu, 0x00200030u);
            mem[PR_REC + 0x57u] = 0x20;
            mem[PR_REC + 0x58u] = 0;
            put32(mem, PR_REC + 0x1Eu, 0x00200030u);
            n = sis_13d38(PR_REC, &tr);
            check(n == 0, "13d38 the answer is 0 while the count remains");
            check(mem[PR_REC + 0x57u] == 0x1F, "13d38 the count steps down");
            check(mem[PR_REC + 0x1Cu] == 1, "13d38 the +0x1C flag sets");
            for (k = 0; k < 4u; k++) {
                check(get16(mem, PR_REC + 0xA4u + k * 6u) ==
                          (uint16_t)(0x10Bu + k),
                      "13d38 the first four go to +0xA4");
                check(get16(mem, PR_REC + 0x38u + k * 6u) ==
                          (uint16_t)(0x10Fu + k),
                      "13d38 and the last four to +0x38");
            }

            /* A count of $18 puts the phase at 8, so particle 0
             * is exactly ON the gate and is SKIPPED while the
             * rest are placed. The first slot therefore holds
             * particle 1, not particle 0. */
            memset(mem + PR_REC, 0, 0xC0);
            put32(mem, TR_PTRS, TR_SLOT);
            mem[PR_REC + 0x57u] = 0x18;
            put32(mem, PR_REC + 0x1Eu, 0x00200030u);
            (void)sis_13d38(PR_REC, &tr);
            check(get16(mem, PR_REC + 0xA4u) == 0x10Cu,
                  "13d38 a phase of exactly 8 skips that particle");

            /* A count of 8 puts the phase at $18, past the gate
             * for every particle, so nothing is placed at all. */
            memset(mem + PR_REC, 0, 0xC0);
            put32(mem, TR_PTRS, TR_SLOT);
            mem[PR_REC + 0x57u] = 8;
            put32(mem, PR_REC + 0x1Eu, 0x00200030u);
            (void)sis_13d38(PR_REC, &tr);
            check(get16(mem, PR_REC + 0xA4u) == 0,
                  "13d38 a phase past them all places nothing");

            /* The last count answers 1. */
            memset(mem + PR_REC, 0, 0xC0);
            put32(mem, TR_PTRS, TR_SLOT);
            mem[PR_REC + 0x57u] = 1;
            put32(mem, PR_REC + 0x1Eu, 0x00200030u);
            n = sis_13d38(PR_REC, &tr);
            check(n == 1, "13d38 the answer is 1 when the count runs out");
        }

        {
            /* Table interpolation. A staged table with a rising
             * pair, a falling pair and a pair that straddles
             * the 16-bit wrap, so each arithmetic question has
             * its own entry. */
#define LP_TAB 0x880u
            static const uint16_t lt[6] = {
                100, 200, 0x7FF0, 0x8010, 0, 0xFFFF,
            };

            memset(mem, 0, sizeof mem);
        sis_host_image = mem;
            for (k = 0; k < 6u; k++)
                put16(mem, LP_TAB + k * 2u, lt[k]);

            /* idx 0, frac 0: exactly the entry. */
            check(sis_1c61e(LP_TAB, (int16_t)(0xC << 10)) == 100,
                  "1c61e a zero fraction lands on the entry");
            /* idx 0, half way to 200. */
            check(sis_1c61e(LP_TAB, (int16_t)((0xC << 10) + 0x200))
                      == 150,
                  "1c61e a half fraction is halfway");
            /* idx 1 rises into the straddling pair: $7FF0 to
             * $8010 is a WORD delta of $20, not -$FFE0. */
            check(sis_1c61e(LP_TAB, (int16_t)((0xD << 10) + 0x200))
                      == 200 + (int16_t)((0x7FF0 - 200) / 2),
                  "1c61e the delta is a word subtract");
            /* idx 4 falls from 0 to $FFFF, a delta of -1, and
             * $3FF of that shifts to -1 rather than 0: ASR
             * floors, so a downhill pair rounds away from zero
             * where a divide would round toward it. */
            check(sis_1c61e(LP_TAB, (int16_t)((0x10 << 10) + 0x3FF))
                      == -1,
                  "1c61e a downhill pair floors rather than truncates");
        }

        {
            /* Effort pick: the LARGER total wins, a tie keeps
             * slot 0, and the destinations are crossed. */
            /* AT THE REAL CELLS NOW, because sis_180be takes no
             * context: all four addresses are instruction literals
             * inside $180BE and the port reads them from the map. The
             * slots were a host-local $080/$180 pair and the outputs
             * $280/$282; they are the player pair and the effort pair
             * the board actually has, and `ef_mem` spans them. */
#define EF_S0 SIS_SLOTS_ADDR
#define EF_S1 (SIS_SLOTS_ADDR + 0xE2u)
#define EF_A (SIS_EFFORTPAIR_ADDR + 2u)
#define EF_B SIS_EFFORTPAIR_ADDR
            memset(mem, 0, sizeof mem);
            sis_host_image = mem;
            mem[EF_S0 + 0xC6u] = 3;
            mem[EF_S0 + 0xC7u] = 4;
            mem[EF_S1 + 0xC6u] = 40;
            mem[EF_S1 + 0xC7u] = 41;
            sis_180be();
            check(mem[EF_A] == 40, "180be the larger total wins");
            check(mem[EF_B] == 41, "180be and its second byte");

            mem[EF_S0 + 0xC6u] = 40;
            mem[EF_S0 + 0xC7u] = 41;
            mem[EF_S1 + 0xC6u] = 7;
            mem[EF_S1 + 0xC7u] = 9;
            sis_180be();
            check(mem[EF_A] == 40, "180be slot 0 can win too");
            check(mem[EF_B] == 41, "180be and the crossing holds");

            mem[EF_S0 + 0xC6u] = 10;
            mem[EF_S0 + 0xC7u] = 20;
            mem[EF_S1 + 0xC6u] = 20;
            mem[EF_S1 + 0xC7u] = 10;
            sis_180be();
            check(mem[EF_A] == 10, "180be a tie keeps slot 0");

            /* Slot 1's bytes are negative but tiny, so slot 0
             * keeps it. Raw-byte comparison would pick wrong. */
            mem[EF_S0 + 0xC6u] = 0x50;
            mem[EF_S0 + 0xC7u] = 0x51;
            mem[EF_S1 + 0xC6u] = 0xFE;
            mem[EF_S1 + 0xC7u] = 0xFF;
            sis_180be();
            check(mem[EF_A] == 0x50,
                  "180be absolute values decide, not raw bytes");
        }

        {
            /* Banked ROM checksum. The two summed ranges, the gap
             * between them and the byte wrap are all decidable
             * here because the bytes are ours to choose, which is
             * why the board script leaves this half alone. */
#define CS_WIN 0x0000u
#define CS_STEP 0x2000u
#define CS_WDOG 0x8010u
            static uint8_t csmem[0x8020];
            struct sis_1ace0 cs;
            unsigned int j;
            int cr;

            memset(&cs, 0, sizeof cs);
            sis_host_image = csmem;
            cs.window = CS_WIN;
            cs.bankstep = CS_STEP;
            /* No `watchdog`: the sum loops kick it through
             * sis_watchdog_pet, which writes SIS_WATCHDOG_ADDR -
             * $880000, past the end of THIS block's image. The hook is
             * what sis_watchdog_pet calls in place of the write. */
            sis_watchdog_hook = cs_nowatch;

            /* Every summed byte 0 in all four banks, every
             * SKIPPED byte $FF. A port that summed the gap, or
             * the first four bytes, or the whole 8 KB, would
             * come out non-zero. */
            memset(csmem, 0, sizeof csmem);
            for (j = 0; j < 4u; j++) {
                uint32_t w = CS_WIN + j * CS_STEP;
                unsigned int b;

                for (b = 0; b < 4u; b++)
                    csmem[w + b] = 0xFF;
                for (b = 0x7Cu; b < 0xE4u; b++)
                    csmem[w + b] = 0xFF;
            }
            cr = sis_1ace0(&cs);
            check(cr == 0, "1ace0 the skipped bytes are not summed");

            /* $FB is 3 mod 4, so no four EQUAL banks can reach
             * it: that is why the banks have to differ, and it
             * is the thing a port without bankstep gets wrong.
             * Three banks of nothing and one of $FB does it. */
            memset(csmem, 0, sizeof csmem);
            csmem[CS_WIN + 2u * CS_STEP + 0xE4u] = 0xFB;
            cr = sis_1ace0(&cs);
            check(cr == 1, "1ace0 a total of $FB answers 1");

            /* And the banks really are all four summed: moving
             * that byte to the last bank must answer the same. */
            memset(csmem, 0, sizeof csmem);
            csmem[CS_WIN + 3u * CS_STEP + 4u] = 0xFB;
            cr = sis_1ace0(&cs);
            check(cr == 1, "1ace0 the fourth bank counts too");

            /* The sum wraps in a byte: $FB plus $100 worth of
             * ones is still $FB. */
            memset(csmem, 0, sizeof csmem);
            csmem[CS_WIN + 0xE4u] = 0xFB;
            for (j = 0; j < 0x100u; j++)
                csmem[CS_WIN + CS_STEP + 0xE4u + j] = 1;
            cr = sis_1ace0(&cs);
            check(cr == 1, "1ace0 the sum is a byte and wraps");
            sis_watchdog_hook = 0;
        }

        {
            /* The attract waypoint chaser. The cases are the five
             * the board script pins: an empty script, an arrival
             * with a sound, an arrival with a negative one, the
             * terminator, and a chase. */
#define WP_SLOT 0x200u
#define WP_SCRIPT 0x300u
#define WP_PTR 0x040u
#define WP_TIMER 0x050u
#define WP_SNDTAB 0x080u
            /* SPANS THE EFFORT PAIR, because sis_180be reads $4006AA
             * and $4006A8 from the map rather than from a context, and
             * $17F66 reads them back as literals too ($18018, $18022).
             * The driver's own fixtures stay at their small offsets;
             * only the array had to reach. */
            static uint8_t wmem[SIS_EFFORTPAIR_ADDR + 0x10u];
            /* AND THE BASE HAS TO POINT HERE. This block never set
             * sis_host_image, which cost nothing while every address
             * arrived through a context; the moment sis_180be started
             * reading the map, SIS_AT resolved into whichever image the
             * PREVIOUS block left behind and the effort pair came back
             * zero from an array this test never touches. */
            sis_host_image = wmem;
            struct sis_2b50_call wsnd;
            struct sis_1815a wp;
            /* THE RECORD IS A PLAYER'S, NOT A MARBLE'S, which is what
             * $1815A's two callers settle: $17F66 and $253EC both come
             * off $400018 on the $E2 stride, and $251DE is what walks
             * them. It was typed sis_marble_rec here on the strength of
             * reaching def_cur, which the player record carries too. */
            struct sis_player_rec *wrec =
                (struct sis_player_rec *)(wmem + WP_SLOT);

            memset(&wp, 0, sizeof wp);
            sis_host_image = wmem;
            wp.ptr = WP_PTR;
            wp.timer = WP_TIMER;
            wp.sndtab = WP_SNDTAB;
            wp.snd = &wsnd;

            /* A slot sits exactly on tile n at (n << 19) +
             * $40000, which is the bias a port can drop and
             * still look plausible: it would chase instead. */
            memset(wmem, 0, sizeof wmem);
            memset(&wsnd, 0, sizeof wsnd);
            put32(wmem, WP_PTR, WP_SCRIPT);
            put16(wmem, WP_TIMER, 0x5A5A);
            wmem[WP_SLOT + 0x6E] = 0x5A;
            sis_1815a(wrec, &wp);
            check(wmem[WP_SLOT + 0x6E] == 0x5A &&
                  get16(wmem, WP_TIMER) == 0x5A5A &&
                  get32(wmem, WP_PTR) == WP_SCRIPT,
                  "1815a an empty script is a no-op");

            /* Arrival fires the entry's sound from the table and
             * steps on; entry 1 is far off, so that chase ends
             * the call with the pointer on it. */
            memset(wmem, 0, sizeof wmem);
            memset(&wsnd, 0, sizeof wsnd);
            put32(wmem, WP_PTR, WP_SCRIPT);
            put32(wmem, WP_SLOT + 0x0C, 0xC0000u);
            put32(wmem, WP_SLOT + 0x10, 0xC0000u);
            put32(wmem, WP_SNDTAB + 3u * 4u, 0xCAFEF00Du);
            wmem[WP_SCRIPT] = 1;
            wmem[WP_SCRIPT + 1] = 1;
            wmem[WP_SCRIPT + 2] = 8;
            wmem[WP_SCRIPT + 3] = 3;
            wmem[WP_SCRIPT + 4] = 9;
            wmem[WP_SCRIPT + 5] = 9;
            wmem[WP_SCRIPT + 6] = 8;
            wmem[WP_SCRIPT + 7] = 0xFF;
            sis_1815a(wrec, &wp);
            check(wsnd.n == 1 && wsnd.a == 0xCAFEF00Du &&
                  wsnd.b == 0x3400u && wsnd.c == 0x5Au,
                  "1815a arrival fires the entry's sound");
            check(get32(wmem, WP_PTR) == WP_SCRIPT + 4u,
                  "1815a and the pointer advanced one entry");
            check(get32(wmem, WP_SLOT) != 0 ||
                  get32(wmem, WP_SLOT + 4) != 0,
                  "1815a and entry 1 chased");

            /* A negative sound byte means silence, not an index,
             * so the table is not read for it. */
            memset(&wsnd, 0, sizeof wsnd);
            put32(wmem, WP_PTR, WP_SCRIPT);
            put32(wmem, WP_SLOT + 0x0C, 0xC0000u);
            put32(wmem, WP_SLOT + 0x10, 0xC0000u);
            wmem[WP_SCRIPT + 3] = 0x80;
            sis_1815a(wrec, &wp);
            check(wsnd.n == 0, "1815a a negative sound is silence");
            check(get32(wmem, WP_PTR) == WP_SCRIPT + 4u,
                  "1815a and it still advances");

            /* Stepping ONTO the terminator sets the timer and
             * stamps the slot, and the pointer is stored resting
             * on it. */
            memset(wmem, 0, sizeof wmem);
            memset(&wsnd, 0, sizeof wsnd);
            put32(wmem, WP_PTR, WP_SCRIPT);
            put16(wmem, WP_TIMER, 0x5A5A);
            put32(wmem, WP_SLOT + 0x0C, 0xC0000u);
            put32(wmem, WP_SLOT + 0x10, 0xC0000u);
            wmem[WP_SLOT + 0x6E] = 0x5A;
            wmem[WP_SCRIPT] = 1;
            wmem[WP_SCRIPT + 1] = 1;
            wmem[WP_SCRIPT + 2] = 8;
            wmem[WP_SCRIPT + 3] = 0x80;
            sis_1815a(wrec, &wp);
            check(get16(wmem, WP_TIMER) == 1,
                  "1815a the terminator sets the timer");
            check(wmem[WP_SLOT + 0x6E] == 0xFF,
                  "1815a and stamps +0x6E");
            check(get32(wmem, WP_PTR) == WP_SCRIPT + 4u,
                  "1815a and the pointer rests on it");

            /* Far from the waypoint it chases: both velocity
             * longs move and the pointer is left alone. */
            memset(wmem, 0, sizeof wmem);
            memset(&wsnd, 0, sizeof wsnd);
            put32(wmem, WP_PTR, WP_SCRIPT);
            wmem[WP_SCRIPT] = 1;
            wmem[WP_SCRIPT + 1] = 1;
            wmem[WP_SCRIPT + 2] = 8;
            wmem[WP_SCRIPT + 3] = 0x80;
            sis_1815a(wrec, &wp);
            check(get32(wmem, WP_PTR) == WP_SCRIPT,
                  "1815a a chase does not advance");
            check(get32(wmem, WP_SLOT) != 0 &&
                  get32(wmem, WP_SLOT + 4) != 0,
                  "1815a and both velocity longs move");

            /* The +0x36 flag adds the downward push, clamped. */
            put32(wmem, WP_SLOT + 8, 0xFFFB0000u);
            wmem[WP_SLOT + 0x36] = 1;
            sis_1815a(wrec, &wp);
            check(get32(wmem, WP_SLOT + 8) == 0xFFFB0000u,
                  "1815a the push is clamped at -$50000");

            /* The marble driver, which picks between that chaser,
             * the steering, and the drop. The eight cases are the
             * ones the board script pins. */
            {
                /* THE ATTRACT WORD AND THE PLAYER COUNT ARE REAL CELLS
                 * NOW, as the effort pair already was: they were
                 * DR_MODE and DR_TWOP at $60 and $62 here, and the
                 * routine reaches them at SIS_MASTER_ADDR and
                 * SIS_NSLOTS_ADDR. Both fall inside wmem, so the only
                 * change is which address this block stages. */
                struct sis_player_rec *drec =
                    (struct sis_player_rec *)(wmem + WP_SLOT);
                struct sis_17f66 dr;

                memset(&dr, 0, sizeof dr);
                dr.attract = &wp;

                /* A +0x18 of 2 or 3 returns before anything, the
                 * dampener and the drop included. */
                memset(wmem, 0, sizeof wmem);
                put32(wmem, WP_PTR, WP_SCRIPT);
                wmem[WP_SLOT + 0x18] = 2;
                wmem[WP_SLOT + 0x36] = 1;
                sis_17f66(drec, &dr);
                wmem[WP_SLOT + 0x18] = 3;
                sis_17f66(drec, &dr);
                check(get32(wmem, WP_SLOT) == 0 &&
                      get32(wmem, WP_SLOT + 8) == 0,
                      "17f66 a dead slot is untouched");

                /* Attract mode hands the slot to the chaser and
                 * ends there, so the drop is skipped too. The
                 * script rests on its terminator, so the chaser
                 * itself does nothing visible. */
                memset(wmem, 0, sizeof wmem);
                put32(wmem, WP_PTR, WP_SCRIPT);
                put16(wmem, SIS_MASTER_ADDR, 1);
                wmem[WP_SLOT + 0x36] = 1;
                sis_17f66(drec, &dr);
                check(get32(wmem, WP_SLOT) == 0 &&
                      get32(wmem, WP_SLOT + 8) == 0,
                      "17f66 attract mode drives nothing else");

                /* One player, mode byte 0, no rescale: the pair
                 * copies out and goes straight in, crossed, with
                 * the second axis negated. */
                memset(wmem, 0, sizeof wmem);
                wmem[WP_SLOT + 0xC6] = 5;
                wmem[WP_SLOT + 0xC7] = 7;
                sis_17f66(drec, &dr);
                check(wmem[SIS_EFFORTPAIR_ADDR + 2u] == 5 &&
                      wmem[SIS_EFFORTPAIR_ADDR] == 7,
                      "17f66 the pair copies out crossed");
                check((int32_t)get32(wmem, WP_SLOT) == 7 * 0x160,
                      "17f66 the first long takes $4006A8");
                check((int32_t)get32(wmem, WP_SLOT + 4) == -(5 * 0x160),
                      "17f66 and the second is negated");

                /* A +0x1A of 1 rescales by $1F less +0x56, and the
                 * shift is ARITHMETIC: -$6E0 >> 8 is -7, not -6. */
                memset(wmem, 0, sizeof wmem);
                wmem[WP_SLOT + 0xC6] = 5;
                wmem[WP_SLOT + 0xC7] = 7;
                wmem[WP_SLOT + 0x1A] = 1;
                wmem[WP_SLOT + 0x56] = 0x0F;
                sis_17f66(drec, &dr);
                check((int32_t)get32(wmem, WP_SLOT) == 9 * 0x10 * 8,
                      "17f66 the rescale uses $1F less +0x56");
                check((int32_t)get32(wmem, WP_SLOT + 4) == -7 * 0x10 * 8,
                      "17f66 and the shift is arithmetic");

                /* Mode 5 alone floors that factor at 4; without it
                 * a +0x56 past $1B would steer backwards. */
                memset(wmem, 0, sizeof wmem);
                wmem[WP_SLOT + 0xC6] = 5;
                wmem[WP_SLOT + 0xC7] = 7;
                wmem[WP_SLOT + 0x1A] = 5;
                wmem[WP_SLOT + 0x56] = 0x40;
                sis_17f66(drec, &dr);
                check((int32_t)get32(wmem, WP_SLOT) == 9 * 4 * 8,
                      "17f66 mode 5 floors the factor at 4");
                check((int32_t)get32(wmem, WP_SLOT + 4) == -7 * 4 * 8,
                      "17f66 and the other axis with it");

                /* Two players take the effort pick, so the slot's
                 * own bytes are not what drives it. Slot 1 of that
                 * pick wins here, and it is a different pair. */
                memset(wmem, 0, sizeof wmem);
                put16(wmem, SIS_NSLOTS_ADDR, 1);
                /* The pick walks the REAL player pair now, so player 0
                 * is left at zero and player 1 carries (2,3) - slot 1
                 * still wins on total, and it is still a different
                 * pair from the driven slot's own (5,7). */
                wmem[WP_SLOT + 0xC6] = 5;
                wmem[WP_SLOT + 0xC7] = 7;
                wmem[SIS_SLOTS_ADDR + 0xE2u + 0xC6] = 2;
                wmem[SIS_SLOTS_ADDR + 0xE2u + 0xC7] = 3;
                sis_17f66(drec, &dr);
                check((int32_t)get32(wmem, WP_SLOT) == 3 * 0x160 &&
                      (int32_t)get32(wmem, WP_SLOT + 4) == -(2 * 0x160),
                      "17f66 two players take the effort pick");

                /* $32 is one past the top of the steer list, so the
                 * slot falls instead, and the drop is clamped. */
                memset(wmem, 0, sizeof wmem);
                wmem[WP_SLOT + 0xC6] = 5;
                wmem[WP_SLOT + 0xC7] = 7;
                wmem[WP_SLOT + 0x58] = 0x32;
                wmem[WP_SLOT + 0x36] = 1;
                put32(wmem, WP_SLOT + 8, 0xFFFB0000u);
                sis_17f66(drec, &dr);
                check(get32(wmem, WP_SLOT) == 0,
                      "17f66 an unlisted mode byte does not steer");
                check(get32(wmem, WP_SLOT + 8) == 0xFFFB0000u,
                      "17f66 and the drop is clamped");

                /* A +0x36 of 2 drops even on a listed mode byte,
                 * the one case where the drop beats the steering. */
                memset(wmem, 0, sizeof wmem);
                wmem[WP_SLOT + 0xC6] = 5;
                wmem[WP_SLOT + 0xC7] = 7;
                wmem[WP_SLOT + 0x58] = 0x2D;
                wmem[WP_SLOT + 0x36] = 2;
                sis_17f66(drec, &dr);
                check(get32(wmem, WP_SLOT) == 0,
                      "17f66 a +0x36 of 2 outranks the mode byte");
                check((int32_t)get32(wmem, WP_SLOT + 8) == -0x6000,
                      "17f66 and takes the drop");
            }

            /* The pen nudge. The table entry, its pen words and
             * the doubly indirect record are all ours here. */
#define ND_TAB 0x000u
#define ND_CELL 0x280u
#define ND_REC 0x200u
#define ND_SLOT 0x300u
            {
                static uint8_t nmem[0x400];
                struct sis_176d2 nd;

                memset(&nd, 0, sizeof nd);
                sis_host_image = nmem;
                nd.tab = ND_TAB;

                /* A record pointer that derefs to -1 centers the
                 * pen plus 4 on both axes, so a slot below it
                 * climbs one tile on each. */
                memset(nmem, 0, sizeof nmem);
                put16(nmem, ND_TAB + 0x0C, 0x0100);
                put16(nmem, ND_TAB + 0x10, 0x0200);
                put32(nmem, ND_TAB + 0x3A, ND_CELL);
                put32(nmem, ND_CELL, 0xFFFFFFFFu);
                put32(nmem, ND_SLOT + 0x0C, 0x01000000u);
                put32(nmem, ND_SLOT + 0x10, 0x02000000u);
                sis_176d2(ND_SLOT, &nd);
                check(get32(nmem, ND_SLOT + 0x0C) == 0x01010000u &&
                      get32(nmem, ND_SLOT + 0x10) == 0x02010000u,
                      "176d2 a -1 record centers at the pen plus 4");

                /* A real record: half the extent plus the offset
                 * plus the pen word. */
                put32(nmem, ND_CELL, ND_REC);
                nmem[ND_REC + 4] = 10;
                nmem[ND_REC + 5] = 20;
                nmem[ND_REC + 6] = 4;
                nmem[ND_REC + 7] = 8;
                put32(nmem, ND_SLOT + 0x0C, 0x01000000u);
                put32(nmem, ND_SLOT + 0x10, 0x02000000u);
                sis_176d2(ND_SLOT, &nd);
                check(get32(nmem, ND_SLOT + 0x0C) == 0x01010000u &&
                      get32(nmem, ND_SLOT + 0x10) == 0x02010000u,
                      "176d2 the record's center is above the slot");

                /* Above the center it steps down, which is the
                 * only case that tells the two compares apart. */
                put32(nmem, ND_SLOT + 0x0C, 0x02000000u);
                put32(nmem, ND_SLOT + 0x10, 0x03000000u);
                sis_176d2(ND_SLOT, &nd);
                check(get32(nmem, ND_SLOT + 0x0C) == 0x01FF0000u &&
                      get32(nmem, ND_SLOT + 0x10) == 0x02FF0000u,
                      "176d2 a slot above the center steps down");

                /* Centered, it holds - but the write back still
                 * clears the low half of each long. */
                put32(nmem, ND_SLOT + 0x0C, 0x010C5A5Au);
                put32(nmem, ND_SLOT + 0x10, 0x02185A5Au);
                sis_176d2(ND_SLOT, &nd);
                check(get32(nmem, ND_SLOT + 0x0C) == 0x010C0000u &&
                      get32(nmem, ND_SLOT + 0x10) == 0x02180000u,
                      "176d2 a centered slot holds, low half cleared");

                /* The stride is $42, so entry 3 sits $C6 up the
                 * table. A port striding by $40 or $E2 would read
                 * a pen that pulls the other way. */
                memset(nmem, 0, sizeof nmem);
                put16(nmem, ND_TAB + 0x0C, 0x0100);
                put16(nmem, ND_TAB + 0x10, 0x0200);
                put32(nmem, ND_TAB + 0x3A, ND_CELL);
                put16(nmem, ND_TAB + 3u * 0x42u + 0x0C, 0x0400);
                put16(nmem, ND_TAB + 3u * 0x42u + 0x10, 0x0500);
                put32(nmem, ND_TAB + 3u * 0x42u + 0x3A, ND_CELL);
                put32(nmem, ND_CELL, ND_REC);
                nmem[ND_SLOT + 0x58] = 3;
                put32(nmem, ND_SLOT + 0x0C, 0x01000000u);
                put32(nmem, ND_SLOT + 0x10, 0x02000000u);
                sis_176d2(ND_SLOT, &nd);
                check(get32(nmem, ND_SLOT + 0x0C) == 0x01010000u &&
                      get32(nmem, ND_SLOT + 0x10) == 0x02010000u,
                      "176d2 entry 3 is $42 up the table");

                /* The halving is arithmetic: -5 halves to -3, so
                 * an offset of 3 lands the center on the pen word
                 * exactly and a slot there must not move. Rounding
                 * toward zero would put it one tile up. */
                memset(nmem, 0, sizeof nmem);
                put16(nmem, ND_TAB + 0x0C, 0x0100);
                put16(nmem, ND_TAB + 0x10, 0x0100);
                put32(nmem, ND_TAB + 0x3A, ND_CELL);
                put32(nmem, ND_CELL, ND_REC);
                nmem[ND_REC + 4] = 3;
                nmem[ND_REC + 5] = 3;
                nmem[ND_REC + 6] = 0xFB;
                nmem[ND_REC + 7] = 0xFB;
                put32(nmem, ND_SLOT + 0x0C, 0x01000000u);
                put32(nmem, ND_SLOT + 0x10, 0x01000000u);
                sis_176d2(ND_SLOT, &nd);
                check(get32(nmem, ND_SLOT + 0x0C) == 0x01000000u &&
                      get32(nmem, ND_SLOT + 0x10) == 0x01000000u,
                      "176d2 a negative extent rounds down");
            }
        }
    }
    {
        /* The player supervisor. Both tallies, the respawn gate's
         * four corners, and the two paths to the game-over word.
         * The landing context is null, so the respawn itself is
         * declined and recorded: what is under test here is which
         * slots reach it, which is the whole of the gate. */
#define SV_SLOTS 0x100u
#define SV_NPLAY 0x020u
#define SV_LEVEL 0x022u
#define SV_STATE 0x024u
        static uint8_t vmem[0x400];
        struct sis_251de_calls vcalls;
        struct sis_251de sv;

        memset(&sv, 0, sizeof sv);
        sis_host_image = vmem;
        sv.slots = SV_SLOTS;
        sv.nplay = SV_NPLAY;
        sv.level = SV_LEVEL;
        sv.state = SV_STATE;
        sv.calls = &vcalls;

        /* Two idle slots and nobody finished: nothing reaches
         * $253EC, and the word is NOT written - the idle path
         * needs a non-zero finished tally too. */
        memset(vmem, 0, sizeof vmem);
        memset(&vcalls, 0, sizeof vcalls);
        put16(vmem, SV_NPLAY, 2);
        put16(vmem, SV_LEVEL, 1);
        sis_251de(&sv);
        check(vcalls.ticks == 0 && get16(vmem, SV_STATE) == 0,
              "251de idle slots alone do not end the game");

        /* A +0x18 of 2 counts on that same tally, but only after
         * $253EC has had the slot. */
        memset(&vcalls, 0, sizeof vcalls);
        vmem[SV_SLOTS + 0x18] = 2;
        vmem[SV_SLOTS + 0xE2 + 0x18] = 2;
        sis_251de(&sv);
        check(vcalls.ticks == 2 && vcalls.tick_slot == SV_SLOTS + 0xE2u,
              "251de a +0x18 of 2 still reaches $253EC");
        check(get16(vmem, SV_STATE) == 0,
              "251de and counts as idle, so nothing ends");

        /* Both finished is the first path to the word. */
        memset(&vcalls, 0, sizeof vcalls);
        vmem[SV_SLOTS + 0x18] = 3;
        vmem[SV_SLOTS + 0xE2 + 0x18] = 3;
        sis_251de(&sv);
        check(get16(vmem, SV_STATE) == 3,
              "251de two finished slots end the game");

        /* One of each is the second path, which needs both. */
        put16(vmem, SV_STATE, 0);
        memset(&vcalls, 0, sizeof vcalls);
        vmem[SV_SLOTS + 0x18] = 3;
        vmem[SV_SLOTS + 0xE2 + 0x18] = 0;
        sis_251de(&sv);
        check(get16(vmem, SV_STATE) == 3,
              "251de and so does one of each");

        /* A word already 1 is left alone. */
        put16(vmem, SV_STATE, 1);
        sis_251de(&sv);
        check(get16(vmem, SV_STATE) == 1,
              "251de a state word of 1 is left alone");

        /* The gate's four corners. Past $EC off level 4 respawns;
         * the same word at level 4 does not; below -8 respawns
         * only at level 4; and 0 respawns nowhere. */
        put16(vmem, SV_STATE, 0);
        vmem[SV_SLOTS + 0x18] = 1;
        vmem[SV_SLOTS + 0xE2 + 0x18] = 3;
        put16(vmem, SV_SLOTS + 0x20, 0x100);
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 1 && vcalls.resp_slot == SV_SLOTS,
              "251de a word past $EC respawns off level 4");
        put16(vmem, SV_LEVEL, 4);
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 0,
              "251de and level 4 skips that same word");
        put16(vmem, SV_SLOTS + 0x20, 0xFFF0);
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 1,
              "251de level 4 takes one below -8 instead");
        put16(vmem, SV_LEVEL, 1);
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 0,
              "251de which every other level skips");
        put16(vmem, SV_SLOTS + 0x20, 0);
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 0,
              "251de and a word of 0 respawns nowhere");

        /* The last two gate tests: +0x36 of 2 blocks it, and
         * +0x1A must be 0, 1 or 5. */
        put16(vmem, SV_SLOTS + 0x20, 0x100);
        vmem[SV_SLOTS + 0x36] = 2;
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 0, "251de a +0x36 of 2 blocks the respawn");
        vmem[SV_SLOTS + 0x36] = 0;
        vmem[SV_SLOTS + 0x1A] = 5;
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 1, "251de a +0x1A of 5 passes");
        vmem[SV_SLOTS + 0x1A] = 2;
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 0, "251de and a +0x1A of 2 does not");

        /* A count of 1 fails the two-player test outright. */
        vmem[SV_SLOTS + 0x1A] = 0;
        put16(vmem, SV_NPLAY, 1);
        memset(&vcalls, 0, sizeof vcalls);
        sis_251de(&sv);
        check(vcalls.declined == 0 && vcalls.ticks == 1,
              "251de a single player never respawns");
    }
    /* The shadow gate's block lived here, against sis_1281c. That was
     * a second port of $1281C which RECORDED the builder call into a
     * witness instead of making it; sis_gate in phys.c makes it, and
     * has the call sites. The four window edges and the inverted flag
     * moved to tests/test_sight.c with it. */
    {
        /* The ground probe, STAGED AT THE REAL ADDRESSES. Its eleven
         * tables were context fields and fitted in one 4 KB buffer;
         * they are map constants now, so the fixture is the host image
         * itself and each cell sits where the board puts it - the
         * playfield at $A00000 being the one that makes it big. About
         * 10.5 MB, demand-paged the way the image in
         * tests/test_machine.c is, so the untouched middle costs
         * nothing and only the pages actually written are real.
         *
         * THE THREE POINTED-TO BLOCKS ARE SCRATCH, because the cells
         * that name them hold POINTERS and not tables: $400474 points
         * at the height descriptor, whose own long points at the
         * height bytes, and $40065A points at the tile map. Both are
         * the indirection class that has cost this port a bug apiece.
         * They go at an address that is no map cell at all, so a port
         * that read either as a base instead of dereferencing it
         * lands on zeros rather than on something that happens to
         * look like a table.
         *
         * The vector names stay as they were, so a label that passed
         * before and fails now is the collapse and not a rewritten
         * check. */
#define GP_SCRATCH 0x300000u
#define GP_DESC (GP_SCRATCH + 0x000u)
#define GP_HB (GP_SCRATCH + 0x100u)
#define GP_MAP (GP_SCRATCH + 0x400u)
#define GP_COL SIS_RWINDOW_ADDR
#define GP_ROW SIS_RSHIFT_ADDR
#define GP_LANES SIS_REFS_ADDR
#define GP_BIAS SIS_PROBEBIAS_ADDR
#define GP_DESCP SIS_LVLREC_ADDR
#define GP_MAPP SIS_TSEARCH_BOUNDS_ADDR
#define GP_REDIR SIS_RLINKS_ADDR
#define GP_DROP SIS_RBIAS_ADDR
#define GP_PROBE SIS_CORNERPAIR_ADDR
#define GP_EDGE SIS_CORNERMASK_ADDR
#define GP_VRAM SIS_PLAYFIELD_ADDR
        uint8_t *gmem = calloc(GP_VRAM + 0x100u, 1u);

        if (gmem == NULL) {
            printf("FAIL no memory for the probe image\n");
            failures++;
            return failures;
        }
        /* The probe dropped `mem` with its substitution and its
         * context with its collapse, so this image is the whole of
         * what the at_ accessors read. */
        sis_host_image = gmem;

        put32(gmem, GP_DESCP, GP_DESC);
        put32(gmem, GP_MAPP, GP_MAP);
        put32(gmem, GP_DESC, GP_HB);
        put16(gmem, GP_DESC + 0x18, 0);
        put16(gmem, GP_COL, 0x0040);
        gmem[GP_ROW + 2] = 2;
        gmem[GP_ROW + 3] = 4;
        gmem[GP_ROW + 0x18] = 0x12;
        gmem[GP_ROW + 0x2C + 2] = 1;
        gmem[GP_ROW + 0x2C + 3] = 7;
        gmem[GP_ROW + 0x2C + 0x18] = 5;
        put16(gmem, GP_LANES, 0x1000);
        put16(gmem, GP_LANES + 2, 0x2000);
        put32(gmem, GP_PROBE + 4, 1);
        put32(gmem, GP_PROBE + 2u * 8u + 4u, 3);
        put16(gmem, GP_EDGE, 0x3000);
        put16(gmem, GP_EDGE + 2, 0x6000);
        put16(gmem, GP_DROP, 1);
        put16(gmem, GP_DROP + 2, 2);
        put16(gmem, GP_DROP + 0x3E, 0x1000);
        /* The even lane's spot, its tile and its two heights. */
        put32(gmem, GP_VRAM + 0x40, 0x100u << 1);
        put16(gmem, GP_MAP + 0x100, 0x0020);
        gmem[GP_HB + 0x20] = 0x90;
        gmem[GP_HB + 0x21] = 0x95;

        check(sis_177f8(0, 0, 0) == 0,
              "177f8 a lane past the count answers 0");
        put16(gmem, GP_DESC + 0x18, 8);
        check(sis_177f8(0, 0, 0) == 0x1015,
              "177f8 the larger height byte wins");
        put16(gmem, GP_MAP + 0x100, 0);
        check(sis_177f8(0, 0, 0) == 0,
              "177f8 an empty tile answers 0");
        put16(gmem, GP_MAP + 0x100, 0x0020);
        gmem[GP_HB + 0x20] = 0;
        gmem[GP_HB + 0x21] = 0;
        check(sis_177f8(0, 0, 0) == 0,
              "177f8 a zero height answers 0");
        gmem[GP_HB + 0x20] = 0x90;
        gmem[GP_HB + 0x21] = 0x95;

        /* Bit $800 redirects and starts the tree over. A port
         * that skipped it would index the heights by $920. */
        put16(gmem, GP_MAP + 0x100, 0x0920);
        put16(gmem, GP_REDIR + 0x120, 0x0020);
        check(sis_177f8(0, 0, 0) == 0x1015,
              "177f8 bit $800 redirects and retries");

        /* The edge masks overlap, so a $1000 tile hits direction
         * 0 and misses direction 1 while a $3000 one hits both. */
        put16(gmem, GP_MAP + 0x100, 0x1045);
        check(sis_177f8(0, 0, 0) == 0x1005,
              "177f8 a mask hit uses the low bits");
        put16(gmem, GP_MAP + 0x100, 0x3045);
        check(sis_177f8(0, 0, 1) == 0x1005,
              "177f8 and $3000 hits direction 1 too");

        /* A miss drops by the table, indexed by bits 7 through
         * 11 shifted right SIX, which lands on a word. */
        put16(gmem, GP_MAP + 0x100, 0x10C5);
        check(sis_177f8(0, 0, 1) == 0x1003,
              "177f8 a mask miss drops by the table");
        put16(gmem, GP_MAP + 0x100, 0x1FC5);
        check(sis_177f8(0, 0, 1) == 0,
              "177f8 a drop of $1000 answers 0");

        /* An odd lane shares the column but reads $16 further
         * down the row table, and takes its own lane word. The
         * even lane's spot is left on an empty tile, so a port
         * without the $16 answers 0. */
        put16(gmem, GP_MAP + 0x100, 0x0020);
        put32(gmem, GP_VRAM + 0x40, 0);
        put32(gmem, GP_VRAM + 0x50, 0x100u << 5);
        check(sis_177f8(1, 0, 0) == 0x2015,
              "177f8 an odd lane shifts the row by $16");

        /* The bias cell is read twice: a 2 there turns direction
         * 0 into direction 2, whose pair is +0 and +3, and row 0
         * into row 3. */
        put32(gmem, GP_VRAM + 0x50, 0);
        put32(gmem, GP_BIAS, 2);
        put32(gmem, GP_VRAM + 0x42, 0x100u << 7);
        gmem[GP_HB + 0x23] = 0xA0;
        check(sis_177f8(0, 0, 0) == 0x1020,
              "177f8 one cell biases both the row and the direction");

        /* THE UPPER HALVES ARE RUBBISH AND THE ANSWER IS THE SAME,
         * which is the new signature's own claim: the arguments are
         * longs now and the routine narrows them itself, because the
         * ROM reads each as a word at $16, $1A and $1E. A port that
         * widened instead of narrowing would miss the lane count. */
        check(sis_177f8((int32_t)0xDEAD0000, (int32_t)0xBEEF0000,
                        (int32_t)0xFACE0000) == 0x1020,
              "177f8 narrows its own arguments, upper halves ignored");

        /* Freed rather than left to the process: 10.5 MB, and nothing
         * after this block wants it. sis_host_image is cleared so a
         * later read without a staging of its own is a null deref
         * rather than a read of freed pages. */
        free(gmem);
        sis_host_image = NULL;
    }
    {
        /* Presupport output feeds the support anchor. REAL ADDRESSES,
         * for the same reason the rows block above uses them: the
         * routine takes no arguments now. sis_support still takes its
         * display block and order table as arguments, so those are
         * pointed at the same staged cells rather than at 0x100 and
         * 0x400. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x100];
        static const uint8_t order[8] = { 0, 0, 1, 2, 4, 0, 0x60, 0 };
        unsigned int k;

        memset(slot, 0, sizeof slot);
        for (k = 0; k < 8; k++)
            put16(mem, SF_DISP + 0x0A + k * 2, 100);
        put16(mem, SF_DISP + 0x2C, 100);
        put16(mem, SF_DISP + 0x2E, 200);
        put16(mem, SF_DISP + 0x30, 100);
        put16(mem, SF_DISP + 0x32, 200);
        put16(mem, SF_DISP + 0x34, 2);
        put16(mem, SF_DISP + 0x36, 4);
        put16(mem, SF_DISP + 0x2A, 24);
        put16(mem, SF_EXT + 0x00, 5);
        put16(mem, SF_EXT + 0x02, 10);
        put16(mem, SF_EXT + 0x04, 10);
        put16(mem, SF_EXT + 0x06, 20);
        put16(mem, SF_EXT + 0x08, 50);
        put16(mem, SF_EXT + 0x0A, 50);
        put16(mem, SF_EXT + 0x0C, 50);
        put16(mem, SF_EXT + 0x0E, 50);
        put16(mem, SF_EXT + 0x10, 50);
        put16(mem, SF_EXT + 0x12, 50);
        put16(mem, SF_EXT + 0x14, 50);
        put16(mem, SF_EXT + 0x16, 50);
        put16(mem, SF_EXT + 0x18, 30);
        put16(mem, SF_EXT + 0x1A, 40);
        put16(mem, SF_EXT + 0x1C, 40);
        put16(mem, SF_EXT + 0x1E, 5);
        sis_supflags();
        check(mem[SF_DISP + 0x02] == 1, "integ flag");
        check(get16(mem, SF_DISP + 0x0A) == 1, "integ height");
        /* THE ORDER BYTES GO AT $2398C, WHERE THE ROM KEEPS THEM, and
         * NOT over the extents. This block used to write them to
         * SF_EXT under the claim that "on the board they ARE the
         * extents: $16112 loads $401C28 into A1". That was wrong twice:
         * $165C6 and $165D6 load the rank table as the immediate
         * $2398C, and A1 in this routine holds `best` - `movea.w D7w,A1`
         * at $16484 - never a table. Staging over the extents made the
         * fixture agree with a port that read $401C28, which is RAM the
         * stack spills into, so the vector passed and the board read
         * scratch. */
        for (k = 0; k < 8; k++)
            mem[SF_T0 + k] = order[k];
        slot[0x58] = 0x12;
        put32(slot, 0x14, 0x100000u);
        sis_support((struct sis_player_rec *)slot, 0x100000);
        check(slot[0x37] == 1, "integ mask");
        check(slot[0x36] == 1, "integ state");
        check(get16(slot, 0x2E) == 100, "integ anchor x");
        check(get16(slot, 0x30) == 200, "integ anchor y");
        check(get32(slot, 0x14) == 0x100000u, "integ height kept");
        check(get32(slot, 0x08) == 0xFFFFA000u, "integ addr");
        check(mem[BNC_LATCH] == 0, "integ quiet");
        host_release(mem);
    }
    {
        /* Sequence stepper across all modes. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        static const struct {
            const char *tag;
            int mode;
            int32_t vx;
            uint32_t px;
            uint32_t py;
            uint32_t tgt;
            uint8_t t0;
            uint8_t t1;
            uint32_t s58;
            uint32_t s5c;
            int32_t i1;
            int32_t i2;
            uint8_t pre26;
            uint32_t ex;
            uint32_t evx;
            uint32_t evy;
            uint8_t e26;
            uint8_t e25;
            uint8_t e27;
            uint32_t e58;
        } rows[19] = {
            { "seq m0-left", 0, 0, 0x480000u, 0x480000u, 0x100,
              5, 9, 0u, 0u, 0, 0, 0,
              0x20CB4u, 0xFFF80000u, 0u, 1, 2, 0xAA, 0x20CB4u },
            { "seq m0-right", 0, 0, 0x480000u, 0x480000u, 0x100,
              15, 9, 0u, 0u, 0, 0, 0,
              0x20C48u, 0x80000u, 0u, 1, 2, 0xAA, 0x20C48u },
            { "seq m0-up", 0, 0, 0x480000u, 0x480000u, 0x100,
              9, 5, 0u, 0u, 0, 0, 0,
              0x20C90u, 0u, 0xFFF80000u, 1, 2, 0xAA, 0x20C90u },
            { "seq m0-down", 0, 0, 0x480000u, 0x480000u, 0x100,
              9, 15, 0u, 0u, 0, 0, 0,
              0x20C6Cu, 0u, 0x80000u, 1, 2, 0xAA, 0x20C6Cu },
            { "seq m0-still", 0, 0, 0x480000u, 0x480000u, 0x100,
              9, 9, 0u, 0u, 0, 0, 0,
              0x20C18u, 0u, 0u, 1, 2, 0xAA, 0x20C18u },
            { "seq m0-moving", 0, 0x10000, 0x480000u, 0x480000u,
              0x100, 9, 5, 0u, 0u, 0, 0, 0,
              0x20C90u, 0u, 0xFFF80000u, 1, 2, 0xAA, 0x20C90u },
            { "seq m3-left", 3, 0, 0x480000u, 0x480000u, 0x100,
              5, 9, 0u, 0u, 0, 0, 0,
              0x20CB4u, 0xFFF80000u, 0u, 1, 1, 0xAA, 0x20CB4u },
            { "seq m1", 1, 0x11111111, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 0, 0, 0,
              0x20CD8u, 0x11111111u, 0x22222222u, 1, 1, 0,
              0x20CD8u },
            { "seq m2-catch", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x1234u, 0x1234u, 0, 0, 0,
              0x20D64u, 0u, 0u, 1, 1, 0xAA, 0x20D64u },
            { "seq m2-near", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x1000u, 0x1008u, 0, 0, 0,
              0x1008u, 0u, 0u, 0xFF, 1, 0xAA, 0x1008u },
            { "seq m2-far", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x1020u, 0x1000u, 0, 0, 0,
              0x1000u, 0u, 0u, 1, 1, 0xAA, 0x1000u },
            { "seq m2-done", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x20D64u, 0x20D64u, 0, 0, 0,
              0x20D64u, 0u, 0u, 0, 1, 0xAA, 0x20D64u },
            { "seq m4-cw-neg", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, -5, 3, 0,
              0x20E14u, 0u, 0u, 1, 2, 0xAA, 0x20E14u },
            { "seq m4-cw-pos", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 5, 3, 0,
              0x20DD8u, 0u, 0u, 1, 2, 0xAA, 0x20DD8u },
            { "seq m4-ccw-neg", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 3, -5, 0,
              0x20E00u, 0u, 0u, 1, 2, 0xAA, 0x20E00u },
            { "seq m4-ccw-pos", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 3, 5, 0,
              0x20DECu, 0u, 0u, 1, 2, 0xAA, 0x20DECu },
            { "seq m5", 5, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0x1234u, 0, 0, 0xAA,
              0x20E28u, 0u, 0u, 0xAA, 1, 0xAA, 0x20E28u },
            { "seq m6", 6, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0x1234u, 0, 0, 0xAA,
              0x20D6Cu, 0u, 0u, 0xAA, 1, 0xAA, 0x20D6Cu },
            { "seq m7", 7, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0x1234u, 0, 0, 0xAA,
              0x1234u, 0u, 0u, 0xAA, 1, 0xAA, 0x1234u },
        };
        unsigned int i;

        for (i = 0; i < 19; i++) {
            memset(mem, 0, sizeof mem);
        sis_host_image = mem;
            memset(slot, 0, sizeof slot);
            slot[0x1A] = (uint8_t)rows[i].mode;
            put32(slot, 0, (uint32_t)rows[i].vx);
            /* vy starts at its expectation: every path but
             * mode 0/3, which set it, must keep it. */
            put32(slot, 4, rows[i].evy);
            put32(slot, 0x0C, rows[i].px);
            put32(slot, 0x10, rows[i].py);
            put32(slot, 0x4A, rows[i].tgt);
            mem[rows[i].tgt] = rows[i].t0;
            mem[rows[i].tgt + 1] = rows[i].t1;
            put32(slot, 0x58, rows[i].s58);
            put32(slot, 0x5C, rows[i].s5c);
            put32(slot, 0x1C, (uint32_t)rows[i].i1);
            put32(slot, 0x20, (uint32_t)rows[i].i2);
            slot[0x26] = rows[i].pre26;
            slot[0x27] = 0xAA;
            slot[0x24] = 0xBB;
            /* `slot` stays its own array: sis_seqstep reaches the
             * image only for the waypoint pair, and sis_host_image is
             * armed with `mem` above for exactly that. */
            sis_seqstep((struct sis_actor_rec *)slot);
            check(get32(slot, 0x5C) == rows[i].ex, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(slot[0x26] == rows[i].e26, rows[i].tag);
            check(slot[0x25] == rows[i].e25, rows[i].tag);
            check(slot[0x27] == rows[i].e27, rows[i].tag);
            check(slot[0x24] == 0, rows[i].tag);
            check(get32(slot, 0x58) == rows[i].e58, rows[i].tag);
        }
    }
    {
        /* Tilt adds slope velocity per support flag.
         *
         * CALLOC RATHER THAN A GROWN ARRAY, unlike the $13ADE block
         * above: the display block is at $40066A, so the span is four
         * megabytes and a `memset(mem, 0, sizeof mem)` per row would
         * touch every page of it fifteen times over. tlt_base stages
         * the whole of what the routine reads - block, table, the
         * negative-index sentinel and the slot - so there is nothing
         * for a per-row clear to do. No `sizeof mem` survives in this
         * block, which is the trap the $13ADE note warns about. */
        uint8_t *mem = calloc(SIS_DISPBLOCK_ADDR + 0x40u, 1u);
        static uint8_t slot[0x20];
        static const struct {
            const char *tag;
            uint8_t foff;
            uint8_t fval;
            uint8_t f9f;
            uint8_t fa1;
            uint16_t h0a;
            uint32_t ex;
            uint32_t ey;
        } rows[15] = {
            { "tlt t1", 0x02, 1, 2, 0, 5, 0x2BE8u, 0x7D0u },
            { "tlt t2", 0x04, 1, 0, 5, 5, 0x3E8u, 0xFFFFDFD0u },
            { "tlt t3", 0x06, 1, 5, 0, 5, 0xFFFFDBE8u, 0x7D0u },
            { "tlt t4", 0x08, 1, 0, 2, 5, 0x3E8u, 0x2FD0u },
            { "tlt t5", 0x00, 1, 2, 5, 5, 0x2BE8u, 0xFFFFDFD0u },
            { "tlt t6", 0x00, 2, 5, 6, 5, 0xFFFFDBE8u, 0xFFFFDBD0u },
            { "tlt t7", 0x00, 4, 6, 2, 5, 0xFFFFD7E8u, 0x2FD0u },
            { "tlt t8", 0x00, 8, 2, 3, 5, 0x2BE8u, 0x2BD0u },
            { "tlt t0", 0x00, 0, 0, 0, 5, 0x3E8u, 0x7D0u },
            { "tlt tflat", 0x02, 1, 2, 0, 0, 0x3E8u, 0x7D0u },
            /* $170EE compares the flag with cmpi.b and a bge, so
             * the test is signed: $80 and $FF are non-zero and
             * negative, hence under 3, and both act. $03 does
             * not. */
            { "tlt sflag80", 0x02, 0x80, 2, 0, 5, 0x2BE8u, 0x7D0u },
            { "tlt sflagff", 0x02, 0xFF, 2, 0, 5, 0x2BE8u, 0x7D0u },
            { "tlt flag3", 0x02, 3, 2, 0, 5, 0x3E8u, 0x7D0u },
            /* $1709A subtracts with sub.b, so the complement
             * wraps in a byte. The window where that changes the
             * answer is a sub-tile of $80 to $87: at $80 the
             * byte gives 7 - -128 = $87, or -121, which OPENS
             * the under-4 gate, where a 32-bit subtract would
             * have left +135 and shut it. Outside that window
             * the two spellings agree, which is why a sub-tile
             * of $88 does not discriminate. The magnitude comes
             * from the sentinel tlt_base plants at the negative
             * index. */
            { "tlt wrapc4", 0x06, 1, 0x80, 0, 5, 0xFFFFF1B4u, 0x7D0u },
            { "tlt wrapc3", 0x04, 1, 0, 0x80, 5, 0x3E8u, 0xFFFFF59Cu },
        };
        unsigned int i;

        if (mem == NULL) {
            printf("FAIL no memory for the tilt image\n");
            failures++;
            return failures;
        }
        sis_host_image = mem;
        for (i = 0; i < 15; i++) {
            tlt_base(mem, slot, 1000, 2000);
            mem[SIS_DISPBLOCK_ADDR + rows[i].foff] = rows[i].fval;
            mem[SIS_DISPBLOCK_ADDR + 0x35] = rows[i].f9f;
            mem[SIS_DISPBLOCK_ADDR + 0x37] = rows[i].fa1;
            put16(mem, SIS_DISPBLOCK_ADDR + 0x0A, rows[i].h0a);
            sis_tilt((struct sis_rec_head *)slot);
            check(get32(slot, 0) == rows[i].ex, rows[i].tag);
            check(get32(slot, 4) == rows[i].ey, rows[i].tag);
        }
        free(mem);
    }
    {
        /* Hole trigger captures the marble in the box.
         *
         * THE BIG IMAGE AND THE REAL CELLS. sis_holes takes the player
         * record and nothing else now, reading $400394, $400690,
         * $400692, $4003B8, $401C48 and the type-$0F array at its own
         * base - so a $700 scratch buffer with the array at $400 would
         * be staging addresses the routine never looks at. */
#define HOL_SLOT 0x400u
        uint8_t *mem = host_image();
        uint8_t *slot = mem + HOL_SLOT;
        /* Field order follows the ROM offsets each column reads, not
         * packed layout; this struct is local test data, never
         * memcpy'd or put on a hot path, so the extra padding costs
         * nothing. NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding) */
        static const struct {
            const char *tag;
            /* A WORD: $19D9E compares the whole $400394 word
             * against 4, so the high half has to be stageable. */
            uint16_t lvl;
            uint8_t r18;
            uint8_t r1a;
            uint16_t rx;
            uint16_t ry;
            int16_t p90;
            int16_t p92;
            uint8_t e1a;
            uint32_t e1c;
            uint8_t e25;
            uint8_t e24;
            uint8_t m1a;
            uint8_t m57;
            uint8_t latch;
        } rows[7] = {
            { "hol hit", 4, 1, 0, 100, 200, 102, 203,
              2, 0x22546u, 4, 0, 0x0B, 0x66, 0x3E },
            { "hol miss", 4, 1, 0, 100, 200, 200, 203,
              0, 0u, 0, 0, 0, 0, 0 },
            { "hol dead", 4, 0, 0, 100, 200, 102, 203,
              0, 0u, 0, 0, 0, 0, 0 },
            { "hol mode", 4, 1, 1, 100, 200, 102, 203,
              1, 0u, 0, 0, 0, 0, 0 },
            { "hol lvl", 3, 1, 0, 100, 200, 102, 203,
              0, 0u, 0, 0, 0, 0, 0 },
            /* $0400 is the byte 4 sitting in the HIGH half,
             * which is exactly what a byte read of the level
             * cell would have seen. The word compare rejects
             * it. */
            { "hol lvlhi", 0x0400, 1, 0, 100, 200, 102, 203,
              0, 0u, 0, 0, 0, 0, 0 },
            { "hol lvlword", 0x0004, 1, 0, 100, 200, 102, 203,
              2, 0x22546u, 4, 0, 0x0B, 0x66, 0x3E },
        };
        unsigned int i;
        unsigned int k;

        for (i = 0; i < 7; i++) {
            memset(slot, 0, sizeof(struct sis_player_rec));
            memset(mem + SIS_F0F_ADDR, 0,
                   (size_t)SIS_F0F_COUNT * SIS_F0F_STRIDE);
            put16(mem, SIS_LEVEL_ADDR, rows[i].lvl);
            put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x),
                  (uint16_t)rows[i].p90);
            put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y),
                  (uint16_t)rows[i].p92);
            /* A WORD: $158B0 tests the whole disable cell. */
            put16(mem, SIS_SND_DISABLE_ADDR, 0);
            mem[SIS_SND_LATCH_ADDR] = 0;
            mem[SIS_F0F_ADDR + 0x18] = rows[i].r18;
            mem[SIS_F0F_ADDR + 0x1A] = rows[i].r1a;
            put16(mem, SIS_F0F_ADDR + 0x0C, rows[i].rx);
            put16(mem, SIS_F0F_ADDR + 0x10, rows[i].ry);
            sis_holes((struct sis_player_rec *)slot);
            check(mem[SIS_F0F_ADDR + 0x1A] == rows[i].e1a, rows[i].tag);
            check(get32(mem, SIS_F0F_ADDR + 0x1C) == rows[i].e1c,
                  rows[i].tag);
            check(mem[SIS_F0F_ADDR + 0x25] == rows[i].e25, rows[i].tag);
            check(mem[SIS_F0F_ADDR + 0x24] == rows[i].e24, rows[i].tag);
            check(slot[0x1A] == rows[i].m1a, rows[i].tag);
            check(slot[0x57] == rows[i].m57, rows[i].tag);
            check(mem[SIS_SND_LATCH_ADDR] == rows[i].latch, rows[i].tag);
        }
        /* The trigger does NOT end the scan: $19E2C falls
         * through to the loop advance, so every record holding
         * the point fires in one call. Three overlapping boxes,
         * with the middle one already taken so the walk has to
         * step over it and still reach the third. */
        memset(slot, 0, sizeof(struct sis_player_rec));
        memset(mem + SIS_F0F_ADDR, 0,
               (size_t)SIS_F0F_COUNT * SIS_F0F_STRIDE);
        put16(mem, SIS_LEVEL_ADDR, 4);
        put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x), 100);
        put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y), 200);
        put16(mem, SIS_SND_DISABLE_ADDR, 0);
        mem[SIS_SND_LATCH_ADDR] = 0;
        for (k = 0; k < 3; k++) {
            uint32_t r = SIS_F0F_ADDR + k * SIS_F0F_STRIDE;

            mem[r + 0x18] = 1;
            put16(mem, r + 0x0C, (uint16_t)(100 + k));
            put16(mem, r + 0x10, (uint16_t)(200 - k));
        }
        mem[SIS_F0F_ADDR + SIS_F0F_STRIDE + 0x1A] = 2;
        sis_holes((struct sis_player_rec *)slot);
        check(mem[SIS_F0F_ADDR + 0x1A] == 2, "hol multi 0");
        check(get32(mem, SIS_F0F_ADDR + 0x1C) == 0x22546u, "hol multi 0");
        check(get32(mem, SIS_F0F_ADDR + SIS_F0F_STRIDE + 0x1C) == 0u,
              "hol multi 1");
        check(mem[SIS_F0F_ADDR + 2u * SIS_F0F_STRIDE + 0x1A] == 2,
              "hol multi 2");
        check(get32(mem, SIS_F0F_ADDR + 2u * SIS_F0F_STRIDE + 0x1C) ==
                  0x22546u,
              "hol multi 2");
        host_release(mem);
    }
    {
        /* Absolute helpers on both signs and zero. */
        check(sis_abs32(-5) == 5, "abs32 neg");
        check(sis_abs32(5) == 5, "abs32 pos");
        check(sis_abs32(0) == 0, "abs32 zero");
        check(sis_negabs32(5) == -5, "nabs32 pos");
        check(sis_negabs32(-5) == -5, "nabs32 neg");
        check(sis_negabs32(0) == 0, "nabs32 zero");
    }
    {
        /* Each bounce direction, the quiet floor, and the
         * sign noop that sets no flags. */
        uint8_t *mem = host_image();
        static uint8_t slot[0x20];
        static const struct {
            const char *tag;
            uint8_t foff;
            uint8_t fval;
            uint16_t g9e;
            uint16_t ga0;
            int16_t d69a;
            int16_t d69c;
            int32_t vx;
            int32_t vy;
            uint32_t ex;
            uint32_t ey;
            uint32_t ec;
            uint32_t ed;
            uint8_t f66;
            uint8_t f68;
            uint8_t latch;
        } rows[18] = {
            { "bnc b1a", 0x02, 1, 2, 7, 0, 0, -100, 50,
              100u, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b1b", 0x06, 3, 7, 7, 1, 0, -100, 50,
              100u, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b2a", 0x04, 1, 7, 5, 0, 0, 50, 100,
              50u, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b2b", 0x08, 3, 7, 7, 0, -1, 50, 100,
              50u, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b3a", 0x06, 1, 5, 7, 0, 0, 100, 50,
              0xFFFFFF9Cu, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b3b", 0x02, 3, 7, 7, -1, 0, 100, 50,
              0xFFFFFF9Cu, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b4a", 0x08, 1, 7, 2, 0, 0, 50, -100,
              50u, 100u, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b4b", 0x04, 3, 7, 7, 0, 1, 50, -100,
              50u, 100u, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b5a", 0x00, 1, 2, 5, 0, 0, -100, 100,
              100u, 0xFFFFFF9Cu, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b5b", 0x00, 0x40, 7, 7, 5, 3, -100, 100,
              100u, 0xFFFFFF9Cu, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b6a", 0x00, 2, 5, 6, 0, 0, -100, 100,
              0xFFFFFF9Cu, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu,
              0, 1, 0x34 },
            { "bnc b6b", 0x00, 0x80, 7, 7, 2, 3, -100, 100,
              0xFFFFFF9Cu, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu,
              0, 1, 0x34 },
            { "bnc b7a", 0x00, 4, 5, 2, 0, 0, 100, -100,
              0xFFFFFF9Cu, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b7b", 0x00, 0x10, 7, 7, 2, 3, 100, -100,
              0xFFFFFF9Cu, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b8a", 0x00, 8, 2, 3, 0, 0, -100, -100,
              100u, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b8b", 0x00, 0x20, 7, 7, 2, 3, -100, -100,
              100u, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc none", 0x00, 0, 7, 7, 0, 0, -100, 100,
              0xFFFFFF9Cu, 100u, 0u, 0u, 0, 0, 0 },
            { "bnc noop", 0x02, 1, 2, 7, 0, 0, 100, 50,
              100u, 50u, 0u, 0u, 0, 0, 0 },
        };
        unsigned int i;

        /* REAL ADDRESSES, because sis_bounce takes no context now and
         * reaches all five cells through SIS_AT. Same calloc-from-the-
         * map pattern the presupport blocks use, and the same bases:
         * the display block is SF_DISP, and the sound pair and the two
         * velocity-changed flags are where the board keeps them. */
        for (i = 0; i < 18; i++) {
            memset(mem + SF_DISP, 0, 0x40u);
            mem[BNC_DIS] = 0;
            mem[BNC_DIS + 1] = 0;
            mem[BNC_LATCH] = 0;
            mem[BNC_F66] = 0;
            mem[BNC_F68] = 0;
            bnc_base(mem, SF_DISP, slot, rows[i].vx, rows[i].vy);
            mem[SF_DISP + rows[i].foff] = rows[i].fval;
            put16(mem, SF_DISP + 0x34, rows[i].g9e);
            put16(mem, SF_DISP + 0x36, rows[i].ga0);
            put16(mem, SF_DISP + 0x30,
                  (uint16_t)(100 + rows[i].d69a));
            put16(mem, SF_DISP + 0x32,
                  (uint16_t)(200 + rows[i].d69c));
            sis_bounce((struct sis_rec_head *)slot);
            check(get32(slot, 0) == rows[i].ex, rows[i].tag);
            check(get32(slot, 4) == rows[i].ey, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].ec, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].ed, rows[i].tag);
            check(mem[BNC_F66] == rows[i].f66, rows[i].tag);
            check(mem[BNC_F68] == rows[i].f68, rows[i].tag);
            check(mem[BNC_LATCH] == rows[i].latch, rows[i].tag);
        }
        host_release(mem);
    }

    {
        /* Animation choice: subtype 7 is fixed, 8 and 9 read
         * the velocity signs, anything else keeps +0x1C. */
        static uint8_t slot[0x100];
        static const struct {
            const char *tag;
            int c;
            int vx;
            int vy;
            uint32_t exp;
        } rows[] = {
            { "pick s7", 7, 0, 0, 0x00021F72u },
            { "pick s8a", 8, 0, -5, 0x00021A32u },
            { "pick s8b", 8, -2, 0, 0x000219EAu },
            { "pick s8c", 8, 0, 0, 0x0002194Eu },
            { "pick s8d", 8, 5, 0, 0x0002197Au },
            { "pick s8e", 8, 0, 5, 0x000219B2u },
            { "pick s9a", 9, 0, -5, 0x00021EB6u },
            { "pick s9b", 9, -2, 0, 0x00021DC6u },
            { "pick s9c", 9, 0, 0, 0x00021F06u },
            { "pick s9d", 9, 5, 0, 0x00021D4Eu },
            { "pick s9e", 9, 0, 5, 0x00021E3Eu },
            { "pick s6", 6, 0, 0, 0x00001234u },
            { "pick s10", 10, 0, 0, 0x00001234u },
        };
        unsigned int i;

        for (i = 0; i < 13; i++) {
            memset(slot, 0, sizeof slot);
            slot[0x25] = (uint8_t)rows[i].c;
            put16(slot, 0, (uint16_t)(int16_t)rows[i].vx);
            put16(slot, 4, (uint16_t)(int16_t)rows[i].vy);
            put32(slot, 0x1C, 0x1234u);
            sis_seqpick((struct sis_t789_rec *)slot);
            check(get32(slot, 0x1C) == rows[i].exp, rows[i].tag);
        }
    }
    {
        /* Close-enemy test: live neighbors within 12 hit;
         * dead, caught, missing, and self records do not.
         *
         * THE BIG IMAGE AND THE REAL ARRAY, since sis_foe_overlap
         * dropped `mem` and `rec` - $193E8 loads $401890 itself, and
         * the fixture can no longer choose where the nine records
         * live. F_T789 is that base, cells-relative. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            uint8_t live;
            uint8_t mode;
            uint16_t x;
            uint16_t y;
            int self;
            int second;
            int exp;
        } rows[] = {
            { "over hit", 1, 0, 100, 200, 0, 0, 1 },
            { "over miss", 1, 0, 100, 200, 0, 0, 0 },
            { "over mode", 1, 2, 100, 200, 0, 0, 0 },
            { "over dead", 0, 0, 100, 200, 0, 0, 0 },
            { "over self", 1, 0, 100, 200, 1, 0, 0 },
            { "over second", 0, 0, 0, 0, 0, 1, 1 },
            /* THE ONE VALUE NEGATION CANNOT FLIP. A difference of
             * -$8000 negates to itself, and the ROM compares it to
             * $C UNSIGNED, where $8000 is the larger and the record
             * misses. This port compared signed and called it a hit;
             * the row exists so that cannot come back. The y axis
             * matches exactly, so x alone decides. */
            { "over negwrap", 1, 0, 0, 200, 0, 0, 0 },
        };
        unsigned int i;

        for (i = 0; i < 7; i++) {
            const uint8_t *slot = mem + 0x400;
            /* Assigned rather than chained: a ternary carrying
             * INT16_MIN is an int expression, and narrowing one to
             * int16_t is implementation-defined. */
            int16_t px = 105;
            int16_t py = 203;
            int got;

            if (i == 1) {
                px = 200;
                py = 200;
            }
            if (i == 6) {
                px = INT16_MIN;
                py = 200;
            }
            memset(mem, 0, 0x1000u);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            mem[F_T789 + 0x18] = rows[i].live;
            mem[F_T789 + 0x1A] = rows[i].mode;
            put16(mem, F_T789 + 0x0C, rows[i].x);
            put16(mem, F_T789 + 0x10, rows[i].y);
            if (rows[i].second) {
                mem[F_T789 + SIS_T789_STRIDE + 0x18] = 1;
                put16(mem, F_T789 + SIS_T789_STRIDE + 0x0C, 50);
                put16(mem, F_T789 + SIS_T789_STRIDE + 0x10, 60);
                px = 55;
                py = 62;
            }
            if (rows[i].self)
                slot = mem + F_T789;
            got = sis_foe_overlap((const struct sis_t789_rec *)slot, px, py);
            check(got == rows[i].exp, rows[i].tag);
        }
        host_release(mem);
    }
    {
        /* Solid-map test: open cells pass, wall bits and
         * out-of-range points read solid. The big image because
         * foe_tables stages the grid at sis_solidmap now. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            int16_t x;
            int16_t y;
            int exp;
        } rows[] = {
            { "map open", 0x2D0, 0x2D8, 0 },
            { "map solid", 0x300, 0x2D0, 1 },
            { "map oorx", 0, 0x300, 1 },
            { "map oory", 0x300, 0, 1 },
        };
        unsigned int i;

        foe_tables(mem);
        for (i = 0; i < 4; i++)
            check(sis_bitmap(rows[i].x, rows[i].y) ==
                  rows[i].exp, rows[i].tag);
        host_release(mem);
    }
    {
        /* Blocked test: a record or a wall blocks, an open
         * cell with no neighbor is clear. The big image: both of this
         * routine's callees reach their tables themselves now. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            uint8_t live;
            uint16_t rx;
            uint16_t ry;
            uint16_t px;
            uint16_t py;
            int exp;
        } rows[] = {
            { "hit rec", 1, 100, 200, 102, 203, 1 },
            { "hit wall", 0, 0, 0, 0x300, 0x2D0, 1 },
            { "hit clear", 0, 0, 0, 0x2D0, 0x2D8, 0 },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, 0x1000u);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            foe_tables(mem);
            mem[F_T789 + 0x18] = rows[i].live;
            put16(mem, F_T789 + 0x0C, rows[i].rx);
            put16(mem, F_T789 + 0x10, rows[i].ry);
            put16(slot, 0x0C, rows[i].px);
            put16(slot, 0x10, rows[i].py);
            check(sis_collide((const struct sis_t789_rec *)slot) ==
                  rows[i].exp, rows[i].tag);
        }
        host_release(mem);
    }
    {
        /* One step: the table displacement moves the position
         * and becomes the velocity, quartered for kind 7. The big
         * image: sis_stepx and sis_stepy are the routine's own. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            uint8_t idx;
            uint8_t sub;
            uint32_t evx;
            uint32_t evy;
            uint32_t epx;
            uint32_t epy;
        } rows[] = {
            { "step idx0", 0, 0, 0x00040000u, 0x00000000u,
              0x00140000u, 0x00200000u },
            { "step idx5", 5, 0, 0xFFFE7800u, 0x0003B300u,
              0x000E7800u, 0x0023B300u },
            { "step idx3m7", 3, 7, 0x00006200u, 0x0000ECC0u,
              0x00118800u, 0x0023B300u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, 0x1000u);
            foe_tables(mem);
            slot[0x26] = rows[i].idx;
            slot[0x25] = rows[i].sub;
            put32(slot, 0x0C, 0x100000u);
            put32(slot, 0x10, 0x200000u);
            sis_stepvel((struct sis_t789_rec *)slot);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].epx, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].epy, rows[i].tag);
        }
        host_release(mem);
    }

    {
        /* Placement search, twelve tries: a clear first step
         * keeps its facing, a boxed enemy stops at 0x10, and a
         * blocked start turns until a free cell is found.
         *
         * NO CONTEXT AT ALL NOW - struct sis_foe went unused here once
         * sis_stepvel and sis_collide stopped taking tables, which is
         * what $19696 says too: one argument off the stack. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            uint8_t idx;
            uint32_t px;
            uint32_t py;
            uint8_t eidx;
            uint32_t evx;
            uint32_t evy;
            uint32_t epx;
            uint32_t epy;
        } rows[] = {
            { "try12 third", 4, 0x02D40000u, 0x02D80000u,
              4, 0x00000000u, 0x00040000u,
              0x02D40000u, 0x02D80000u },
            { "try12 give", 5, 0u, 0u,
              0x10, 0u, 0u, 0u, 0u },
            { "try12 retry", 4, 0x02E00000u, 0x02D80000u,
              8, 0xFFFC0000u, 0u,
              0x02E00000u, 0x02D80000u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, 0x1000u);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            foe_tables(mem);
            slot[0x26] = rows[i].idx;
            slot[0x25] = 0;
            put32(slot, 0x0C, rows[i].px);
            put32(slot, 0x10, rows[i].py);
            sis_retry12((struct sis_t789_rec *)slot);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].epx, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].epy, rows[i].tag);
        }
        host_release(mem);
    }
    {
        /* Placement search, nine tries: same outcomes with a
         * smaller budget, plus the revisit skip when the
         * facing index cycles back to its start. No context, as
         * sis_retry12 above. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            uint8_t idx;
            uint32_t px;
            uint32_t py;
            uint8_t eidx;
            uint32_t evx;
            uint32_t evy;
            uint32_t epx;
            uint32_t epy;
        } rows[] = {
            { "try9 third", 4, 0x02D40000u, 0x02D80000u,
              4, 0x00000000u, 0x00040000u,
              0x02D40000u, 0x02D80000u },
            { "try9 skip", 12, 0x02D00000u, 0x02D80000u,
              0, 0x00040000u, 0u,
              0x02D00000u, 0x02D80000u },
            { "try9 give", 5, 0u, 0u,
              0x10, 0u, 0u, 0u, 0u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, 0x1000u);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            foe_tables(mem);
            slot[0x26] = rows[i].idx;
            slot[0x25] = 0;
            put32(slot, 0x0C, rows[i].px);
            put32(slot, 0x10, rows[i].py);
            sis_retry9((struct sis_t789_rec *)slot);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].epx, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].epy, rows[i].tag);
        }
        host_release(mem);
    }

    {
        /* Wander: kind 7 turns narrowly, other kinds pick a facing
         * pair by motion, and kind 9 can roll a full stop. The seed
         * walks are pinned too.
         *
         * NO CONTEXT: struct sis_foe is gone, every field of it having
         * been a callee's own. The RNG seed is sis_rng, the rand
         * routine's own absolute at $13AA2. */
        uint8_t *mem = host_image();
        /* NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding) */
        static const struct {
            const char *tag;
            uint8_t sub;
            uint8_t mode;
            uint32_t vx;
            uint16_t seed;
            uint8_t eidx;
            uint32_t evx;
            uint32_t evy;
            uint16_t eseed;
        } rows[] = {
            { "jit sub7", 7, 0, 0u, 0x1234u,
              0, 0x00010000u, 0u, 0x91A2u },
            { "jit else0", 0, 0, 0u, 0x1234u,
              0, 0x00040000u, 0u, 0x4689u },
            { "jit elsepos", 0, 0, 0x00010000u, 0x1234u,
              0, 0x00040000u, 0u, 0x4689u },
            { "jit zero", 9, 0, 0u, 1u,
              0x10, 0u, 0u, 0x0020u },
            /* $1960E has NO mode test - $1961C goes straight to
             * the subtype compare and nothing in the body reads
             * +0x1A. The mode gate lives in the caller, $194BA.
             * These two rows must match "jit else0" exactly,
             * seed walk included; with a mode guard they would
             * leave the seed untouched. */
            { "jit mode1", 0, 1, 0u, 0x1234u,
              0, 0x00040000u, 0u, 0x4689u },
            { "jit modeff", 0, 0xFF, 0u, 0x1234u,
              0, 0x00040000u, 0u, 0x4689u },
        };
        unsigned int i;

        for (i = 0; i < 6; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, 0x1000u);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            foe_tables(mem);
            put16(mem, SIS_RNG_ADDR, rows[i].seed);
            slot[0x1A] = rows[i].mode;
            slot[0x25] = rows[i].sub;
            put32(slot, 0, rows[i].vx);
            put32(slot, 0x0C, 0x02D00000u);
            put32(slot, 0x10, 0x02D80000u);
            sis_jitter((struct sis_t789_rec *)slot);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == 0x02D00000u,
                  rows[i].tag);
            check(get32(slot, 0x10) == 0x02D80000u,
                  rows[i].tag);
            check(get16(mem, SIS_RNG_ADDR) == rows[i].eseed,
                  rows[i].tag);
        }
        host_release(mem);
    }
    {
        /* Chase: the closest live slot sets the facing ladder,
         * then the nine-try search probes the move. The big image:
         * sis_seek reads the slot base and count absolutely. */
        uint8_t *mem = host_image();
        static const struct {
            const char *tag;
            uint8_t sub;
            uint32_t s0x;
            uint32_t s0y;
            uint8_t eidx;
            uint32_t evx;
        } rows[] = {
            { "seek pick", 0, 0x02D50000u, 0x02DA0000u,
              0, 0x00040000u },
            { "seek lad7", 7, 0x02D00000u, 0x02D80000u,
              0, 0x00010000u },
            { "seek lad7q", 7, 0x02D20000u, 0x02DC0000u,
              0x10, 0u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, 0x1000u);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            memset(mem + SIS_SLOTS_ADDR, 0,
                   (size_t)2u * SIS_PLAYER_STRIDE);
            foe_tables(mem);
            /* A WORD: $197D0 compares the walk's counter against the
             * whole $400396 cell with a bne. The count and the slot
             * base are the real cells - sis_seek reads them itself. */
            put16(mem, SIS_NSLOTS_ADDR, 3);
            mem[SIS_SLOTS_ADDR + 0x18] = 1;
            put32(mem, SIS_SLOTS_ADDR + 0x0C, rows[i].s0x);
            put32(mem, SIS_SLOTS_ADDR + 0x10, rows[i].s0y);
            mem[SIS_SLOTS_ADDR + SIS_PLAYER_STRIDE + 0x18] = 1;
            put32(mem, SIS_SLOTS_ADDR + SIS_PLAYER_STRIDE + 0x0C,
                  0x02E00000u);
            put32(mem, SIS_SLOTS_ADDR + SIS_PLAYER_STRIDE + 0x10,
                  0x02E00000u);
            slot[0x25] = rows[i].sub;
            put32(slot, 0x0C, 0x02D00000u);
            put32(slot, 0x10, 0x02D80000u);
            sis_seek((struct sis_t789_rec *)slot);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == 0u, rows[i].tag);
            check(get32(slot, 0x0C) == 0x02D00000u,
                  rows[i].tag);
            check(get32(slot, 0x10) == 0x02D80000u,
                  rows[i].tag);
        }
        host_release(mem);
    }

    {
        /* Behavior switch: negative modes rest, mode 0
         * wanders, mode 1 chases, and mode 2 writes the
         * kind's sequence directly. No context. */
        uint8_t *mem = host_image();
        /* Field order follows the prose comment above, not packed
         * layout; this struct is local test data, never memcpy'd or
         * put on a hot path, so the extra padding costs nothing.
         * NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding) */
        static const struct {
            const char *tag;
            int mode;
            uint8_t sub;
            uint32_t vx;
            uint16_t seed;
            int chase;
            uint8_t eidx;
            uint32_t eseq;
            uint32_t evx;
        } rows[] = {
            { "face neg", -1, 0, 0u, 0x1234u, 0,
              0, 0x00001234u, 0u },
            { "face jit", 0, 0, 0u, 0x1234u, 0,
              0, 0x00001234u, 0x00040000u },
            { "face seek", 1, 8, 0x00020000u, 0x1234u, 1,
              0, 0x0002197Au, 0x00040000u },
            { "face sub7", 2, 7, 0u, 0u, 0,
              0, 0x00021F8Au, 0u },
            { "face sub8", 2, 8, 0u, 0u, 0,
              0, 0x00021A62u, 0u },
            { "face subx", 2, 4, 0u, 0u, 0,
              0, 0x00021EFEu, 0u },
            { "face idle", 7, 0, 0u, 0u, 0,
              0, 0x00001234u, 0u },
        };
        unsigned int i;

        for (i = 0; i < 7; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, 0x1000u);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            memset(mem + SIS_SLOTS_ADDR, 0,
                   (size_t)2u * SIS_PLAYER_STRIDE);
            put16(mem, SIS_NSLOTS_ADDR, 0);
            foe_tables(mem);
            put16(mem, SIS_RNG_ADDR, rows[i].seed);
            slot[0x1A] = (uint8_t)rows[i].mode;
            slot[0x25] = rows[i].sub;
            put32(slot, 0, rows[i].vx);
            put32(slot, 0x0C, 0x02D00000u);
            put32(slot, 0x10, 0x02D80000u);
            put32(slot, 0x1C, 0x1234u);
            if (rows[i].chase) {
                put16(mem, SIS_NSLOTS_ADDR, 1);
                mem[SIS_SLOTS_ADDR + 0x18] = 1;
                put32(mem, SIS_SLOTS_ADDR + 0x0C, 0x02D50000u);
                put32(mem, SIS_SLOTS_ADDR + 0x10, 0x02DA0000u);
            }
            sis_facing((struct sis_t789_rec *)slot);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0x1C) == rows[i].eseq,
                  rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
        }
        host_release(mem);
    }
    {
        /* Marble capture: on level 4 a catcher takes the first
         * live record in reach, stamps it mode 2, sounds the
         * catch, and scores index 0xE plus 500.
         *
         * THE BIG IMAGE, because scoring reaches sis_award, which reads
         * sis_awarddelta and sis_awardlong where they really are - and
         * now because sis_snatch itself names $400690, $400394 and the
         * t789 base rather than taking them from a context. */
#define SN_SLOT 0x400u
        uint8_t *mem = host_image();
        /* Field order follows the ROM offsets each column reads,
         * not packed layout; this struct is local test data,
         * never memcpy'd or put on a hot path, so the extra
         * padding costs nothing. Same precedent as the hole
         * table above.
         * NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding) */
        static const struct {
            const char *tag;
            /* A WORD: $19258 compares the whole $400394 word
             * against 4. */
            uint16_t lvl;
            uint8_t live;
            uint8_t mode;
            uint8_t sub;
            uint16_t p90;
            uint16_t p92;
            int second;
            uint8_t emode;
            uint32_t eseq;
            uint32_t ebc;
            uint32_t ed4;
            uint8_t eflag;
            uint8_t elatch;
        } rows[] = {
            { "take hit", 4, 1, 0, 9, 102, 203, 0,
              2, 0x00021EFEu, 0x1F4u, 0x0002242Eu,
              0x08, 0x5C },
            { "take sub7", 4, 1, 0, 7, 102, 201, 0,
              2, 0x00021F7Au, 0x1F4u, 0x0002242Eu,
              0x08, 0x5B },
            { "take sub4", 4, 1, 0, 4, 102, 203, 0,
              2, 0x00021EFEu, 0x1F4u, 0x0002242Eu,
              0x08, 0x5A },
            { "take miss", 4, 1, 0, 9, 200, 203, 0,
              0, 0u, 0u, 0u, 0, 0 },
            { "take lvl", 3, 1, 0, 9, 102, 203, 0,
              0, 0u, 0u, 0u, 0, 0 },
            { "take second", 4, 0, 0, 9, 102, 203, 1,
              0, 0u, 0x1F4u, 0x0002242Eu, 0x08, 0x5C },
            /* $0400 is the byte 4 in the HIGH half, which is what
             * a byte read of the level cell would have seen. */
            { "take lvlhi", 0x0400, 1, 0, 9, 102, 203, 0,
              0, 0u, 0u, 0u, 0, 0 },
            { "take lvlword", 0x0004, 1, 0, 9, 102, 203, 0,
              2, 0x00021EFEu, 0x1F4u, 0x0002242Eu,
              0x08, 0x5C },
        };
        unsigned int i;

        for (i = 0; i < 8; i++) {
            uint8_t *slot = mem + SN_SLOT;

            /* THE REAL CELLS NOW, not a shim's choices: sis_snatch
             * takes the record alone and reads $400394, $400690,
             * $400692, $4003B8, $401C48, $40039C and the t789 base
             * itself. The old struct pointed the first six at low
             * scratch; staging them there would now test nothing. */
            memset(slot, 0, sizeof(struct sis_player_rec));
            foe_tables(mem);
            award_tables(mem);
            put16(mem, SIS_LEVEL_ADDR, rows[i].lvl);
            slot[0x1B] = 1;
            slot[0x19] = 3;
            put16(slot, 0x6A, 0);
            put32(slot, 0xBC, 0);
            mem[SIS_SCORE_REQUEST_ADDR] = 0;
            /* A WORD: $158B0 tests the whole cell, so both bytes
             * have to be clear for the sound to be allowed out. */
            put16(mem, SIS_SND_DISABLE_ADDR, 0);
            mem[SIS_SND_LATCH_ADDR] = 0;
            put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x),
                  rows[i].p90);
            put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y),
                  rows[i].p92);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            mem[F_T789 + 0x18] = rows[i].live;
            mem[F_T789 + 0x1A] = rows[i].mode;
            mem[F_T789 + 0x25] = rows[i].sub;
            put16(mem, F_T789 + 0x0C, 100);
            put16(mem, F_T789 + 0x10, 200);
            mem[F_T789 + 0x19] = 0x20;
            if (rows[i].second) {
                uint32_t r2 = F_T789 + SIS_T789_STRIDE;

                mem[r2 + 0x18] = 1;
                mem[r2 + 0x1A] = 0;
                mem[r2 + 0x25] = 9;
                put16(mem, r2 + 0x0C, 100);
                put16(mem, r2 + 0x10, 200);
                mem[r2 + 0x19] = 0x20;
            }
            sis_snatch((struct sis_player_rec *)slot);
            check(mem[F_T789 + 0x1A] == rows[i].emode,
                  rows[i].tag);
            check(get32(mem, F_T789 + 0x1C) == rows[i].eseq,
                  rows[i].tag);
            check(get32(slot, 0xBC) == rows[i].ebc,
                  rows[i].tag);
            check(get32(slot, 0xD4) == rows[i].ed4,
                  rows[i].tag);
            check(mem[SIS_SCORE_REQUEST_ADDR] == rows[i].eflag,
                  rows[i].tag);
            check(mem[SIS_SND_LATCH_ADDR] == rows[i].elatch,
                  rows[i].tag);
        }
        /* The snatch does NOT end the scan: $19364's stack
         * adjust falls through to the loop advance, so every
         * record in reach snatches in one call and each adds its
         * own 3 to +0x6A and 500 to +0xBC. ($14E92 does stop at
         * its first catch, so the two scans differ.) */
        {
            uint8_t *slot = mem + SN_SLOT;
            unsigned int k;

            memset(slot, 0, sizeof(struct sis_player_rec));
            foe_tables(mem);
            award_tables(mem);
            put16(mem, SIS_LEVEL_ADDR, 4);
            slot[0x1B] = 1;
            slot[0x19] = 3;
            put16(slot, 0x6A, 0);
            put32(slot, 0xBC, 0);
            mem[SIS_SCORE_REQUEST_ADDR] = 0;
            put16(mem, SIS_SND_DISABLE_ADDR, 0);
            mem[SIS_SND_LATCH_ADDR] = 0;
            put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x), 102);
            put16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y), 203);
            memset(mem + F_T789, 0, (size_t)9u * SIS_T789_STRIDE);
            for (k = 0; k < 3; k++) {
                uint32_t r = F_T789 + k * SIS_T789_STRIDE;

                mem[r + 0x18u] = 1;
                mem[r + 0x1Au] = 0;
                mem[r + 0x25u] = 9;
                put16(mem, r + 0x0Cu, 100);
                put16(mem, r + 0x10u, 200);
                mem[r + 0x19u] = 0x20;
            }
            sis_snatch((struct sis_player_rec *)slot);
            check(mem[F_T789 + 0x1A] == 2, "take all 0");
            check(mem[F_T789 + SIS_T789_STRIDE + 0x1A] == 2,
                  "take all 1");
            check(mem[F_T789 + 2u * SIS_T789_STRIDE + 0x1A] == 2,
                  "take all 2");
            check(get16(slot, 0x6A) == 9, "take all 6a");
            check(get32(slot, 0xBC) == 1500u, "take all bc");
        }
        host_release(mem);
    }

    {
        /* Caught-by-enemy scan: levels outside 1, 2, and 5
         * return 5; a dead table returns 0; a z miss returns
         * the low z byte. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + SNR_SLOT;
        struct sis_player_rec *prec = (struct sis_player_rec *)slot;

        snr_base(mem, 0);
        check(sis_caught(prec) == 5, "catch level");
        /* $0100 is the byte 1 in the HIGH half, which is what a
         * byte read of the level cell would have seen. The word
         * compare rejects it. */
        snr_base(mem, 0x100);
        check(sis_caught(prec) == 5, "catch levelhi");
        snr_base(mem, 0x0001);
        check(sis_caught(prec) == 0, "catch levelword");
        snr_base(mem, 1);
        check(sis_caught(prec) == 0, "catch dead");
        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        snr_desc(mem, 0, 0, 8, 8);
        snr_rec(mem, 0, 1, 0, 400, 400, 0x1234, 0x300, 7);
        check(sis_caught(prec) == 52, "catch miss");
        host_release(mem);
    }
    {
        /* Catch on a mode-0 record: the record takes mode 2
         * and the marble velocity, and the marble parks with
         * the sequence pointer and mode 5. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + SNR_SLOT;
        struct sis_player_rec *prec = (struct sis_player_rec *)slot;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        snr_desc(mem, 0, 0, 8, 8);
        snr_rec(mem, 0, 1, 0, 400, 400, 500, 0x300, 7);
        check(sis_caught(prec) == 1, "catch hit");
        check(mem[SNR_REC0 + 0x1A] == 2, "catch mode");
        check(get32(mem, SNR_REC0) == 0x10000u, "catch vx0");
        check(get32(mem, SNR_REC0 + 0x1C) == 0x10000u, "catch vx1c");
        check(get32(mem, SNR_REC0 + 4) == 0x20000u, "catch vy4");
        check(get32(mem, SNR_REC0 + 0x20) == 0x20000u, "catch vy20");
        check(get16(mem, SNR_REC0 + 0x56) == 3, "catch idx");
        check(get32(slot, 0) == 0u, "catch stopx");
        check(get32(slot, 4) == 0u, "catch stopy");
        check(get32(slot, 0x0C) == 0x11111111u, "catch posx");
        check(get32(slot, 0x10) == 0x22222222u, "catch posy");
        check(slot[0x1A] == 5, "catch smode");
        check(slot[0x5F] == 0, "catch s5f");
        check(slot[0x60] == 2, "catch s60");
        check(get32(slot, 0x5A) == 0x20FB6u, "catch seq");
        check(slot[0x56] == 0x32, "catch s56");
        check(mem[SIS_SND_LATCH_ADDR] == 0, "catch quiet");
        host_release(mem);
    }
    {
        /* A mode-1 record already carrying this marble only
         * copies the velocity and reports the catch. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + SNR_SLOT;
        struct sis_player_rec *prec = (struct sis_player_rec *)slot;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        snr_desc(mem, 0, 0, 8, 8);
        snr_rec(mem, 0, 1, 1, 400, 400, 500, 0x300, 3);
        check(sis_caught(prec) == 1, "catch riding");
        check(mem[SNR_REC0 + 0x1A] == 1, "catch kept");
        check(get32(slot, 0) == 0x10000u, "catch keptvx");
        check(slot[0x1A] == 1, "catch keptmode");
        check(get16(mem, SNR_REC0 + 0x56) == 3, "catch keptidx");
        /* The four velocity copies sit inside the mode-0-or-3
         * block, so a mode-1 record does NOT take them. */
        check(get32(mem, SNR_REC0) == 0u, "catch keptnovx");
        check(get32(mem, SNR_REC0 + 0x1C) == 0u, "catch keptnov1c");
        check(get32(mem, SNR_REC0 + 4) == 0u, "catch keptnovy");
        check(mem[SIS_SND_LATCH_ADDR] == 0, "catch keptquiet");
        host_release(mem);
    }
    {
        /* A mode-1 record carrying another marble captures
         * this one through the sequence-pointer branch. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + SNR_SLOT;
        struct sis_player_rec *prec = (struct sis_player_rec *)slot;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        snr_desc(mem, 0, 0, 8, 8);
        snr_rec(mem, 0, 1, 1, 400, 400, 500, 0x300, 9);
        check(sis_caught(prec) == 1, "catch steal");
        check(get32(slot, 0) == 0u, "catch stealvx");
        check(slot[0x1A] == 5, "catch stealmode");
        check(get32(slot, 0x5A) == 0x20FB6u, "catch stealseq");
        check(get16(mem, SNR_REC0 + 0x56) == 3, "catch stealidx");
        check(mem[SIS_SND_LATCH_ADDR] == 0, "catch stealquiet");
        host_release(mem);
    }
    {
        /* A non-sequence marble mode takes the sound branch:
         * the catch stages 0x39 and plants the other pointer. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + SNR_SLOT;
        struct sis_player_rec *prec = (struct sis_player_rec *)slot;

        /* sis_caught reaches sis_sound, which takes no `mem`. */
        sis_host_image = mem;
        snr_base(mem, 1);
        snr_marble(mem, 4, 3);
        snr_desc(mem, 0, 0, 8, 8);
        snr_rec(mem, 0, 1, 0, 400, 400, 500, 0x300, 7);
        check(sis_caught(prec) == 1, "catch sound");
        check(mem[SIS_SND_LATCH_ADDR] == 0x39, "catch staged");
        check(get32(slot, 0x5A) == 0x20FAAu, "catch altseq");
        check(slot[0x1A] == 5, "catch sndmode");
        host_release(mem);
    }
    {
        /* A mode-5 marble keeps its state: the record still
         * takes the velocity, but no pointer or mode moves. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + SNR_SLOT;
        struct sis_player_rec *prec = (struct sis_player_rec *)slot;

        snr_base(mem, 1);
        snr_marble(mem, 5, 3);
        snr_desc(mem, 0, 0, 8, 8);
        snr_rec(mem, 0, 1, 0, 400, 400, 500, 0x300, 9);
        check(sis_caught(prec) == 1, "catch parked");
        check(slot[0x1A] == 5, "catch staymode");
        check(get16(mem, SNR_REC0 + 0x56) == 9, "catch stayidx");
        check(mem[SIS_SND_LATCH_ADDR] == 0, "catch stayquiet");
        check(slot[0x56] == 0, "catch stay56");
        check(get32(slot, 0) == 0u, "catch stayvx");
        host_release(mem);
    }
    {
        /* A -1 box pointer means the default 8x8 box at -4. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + SNR_SLOT;
        struct sis_player_rec *prec = (struct sis_player_rec *)slot;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        snr_nodesc(mem);
        snr_rec(mem, 0, 1, 1, 400, 400, 500, 0x300, 3);
        check(sis_caught(prec) == 1, "catch defbox");
        check(mem[SNR_REC0 + 0x1A] == 1, "catch defkept");
        check(get32(slot, 0) == 0x10000u, "catch defvx");
        check(slot[0x1A] == 1, "catch defmode");
        host_release(mem);
    }

    {
        /* Record boxes: every type branch resolves its long
         * table to a record, then to an optional box. */
        /* PAST $1EFFE, because the type-1 and type-2 tables are
         * not fields any anymore and sis_extents reads them at
         * their own addresses. $1000 covered this block's own. */
        static uint8_t mem[0x402000];
        /* THE SAME TABLE SET, now as sis_ext_tables. sis_hitbox had
         * ten fields because it carried the row base twice, at +4 and
         * +6; sis_extents carries it once and reads +2 itself, which
         * is why this is nine. The HUD base moves to $280 so the row
         * records' $10 stride cannot reach it. */
        /* SEVEN, NOT NINE: $1EFF6 and $1EFFE led the list and
         * sis_extents reads both out of the map. */
        static const struct {
            const char *tag;
            uint16_t exp[6];
        } rows[] = {
            { "box t0", { 0x7FFF, 0x7FFF, 0x7FFF,
                          0x7FFF, 0x7FFF, 0x7FFF } },
            { "box t1", { 0x018D, 0x01F1, 0x003D,
                          0x0193, 0x01F7, 0x0043 } },
            { "box t4", { 0x006E, 0x00DC, 0x012C,
                          0x008C, 0x0104, 0x013C } },
            { "box t4def", { 0x0060, 0x00C4, 0x012C,
                             0x0068, 0x00CC, 0x013C } },
            { "box t0e", { 0x0033, 0x003E, 0x003E,
                           0x0036, 0x0042, 0x003E } },
            { "box t29", { 0x002A, 0x0032, 0x1234,
                           0x002E, 0x0036, 0x1248 } },
            { "box t2a", { 0x1111, 0x2222, 0x332B,
                           0x1111, 0x2222, 0x332B } },
            { "box t2c", { 0, 0, 0, 0, 0, 0 } },
            { "box t7", { 0x006B, 0x00D0, 0x012C,
                          0x0074, 0x00DA, 0x0132 } },
            { "box t7m2", { 0x006B, 0x00D0, 0x0124,
                            0x0074, 0x00DA, 0x0124 } },
            /* $0F RUNS THE BASE ADDS ON BOTH ARMS. These two used to
             * expect 0/0 and -4/-4, which is the record's +$C and +$10
             * never arriving - the port reached the end of the $0F arm
             * without them because the adds sit at the end of the
             * DEFAULT arm. The record here holds 10, 20 and 30, so the
             * z arm is 10/20/30 and the other is 10-4 and 20-4 with a
             * depth of 4. */
            { "box t0fz", { 0x000A, 0x0014, 0x001E,
                            0x000A, 0x0014, 0x001E } },
            { "box t0fn", { 0x0006, 0x0010, 0x001E,
                            0x000E, 0x0018, 0x0022 } },
            { "box t3", { 0x0066, 0x00CC, 0x011C,
                          0x006C, 0x00D4, 0x012C } },
            { "box t6", { 0x0064, 0x00CA, 0x012C,
                          0x0084, 0x00D0, 0x0154 } },
            { "box tdef", { 0x0064, 0x00C8, 0x012C,
                            0x0070, 0x00C8, 0x012C } },
            { "box t0b", { 0x0064, 0x00C8, 0x0124,
                           0x006C, 0x00D0, 0x0124 } },
            { "box t0c", { 0x0066, 0x00CC, 0x012C,
                           0x006C, 0x00D4, 0x013C } },
            /* $0D SHARES $0B'S ARM, NOT $0C'S, and nothing covered it
             * - which is how z and the depth stayed wrong here for
             * three types at once. t0b takes the -1 path and t0c is
             * the one type whose z is 0, so this row is what tells
             * the two arms apart: same box as t0c, z of -8 and a
             * depth of $18 instead of 0 and $10. */
            { "box t0d", { 0x0066, 0x00CC, 0x0124,
                           0x006C, 0x00D4, 0x013C } },
        };
        unsigned int i;
        unsigned int k;

        for (i = 0; i < 18; i++) {
            uint8_t typ = (uint8_t)(i == 2 || i == 3 ? 4 :
                          i == 4 ? 0x0E :
                          i == 5 ? 0x29 :
                          i == 6 ? 0x2A :
                          i == 7 ? 0x2C :
                          i == 8 || i == 9 ? 7 :
                          i == 10 || i == 11 ? 0x0F :
                          i == 12 ? 3 : i == 13 ? 6 :
                          i == 14 ? 0x20 :
                          i == 15 ? 0x0B :
                          i == 16 ? 0x0C :
                          i == 17 ? 0x0D : i == 1 ? 1 : 0);
            uint8_t idx = (uint8_t)(i == 14 ? 3 :
                          i == 2 || i == 3 || i == 6 ? 1 :
                          i == 5 || i == 12 || i == 13 ||
                          i == 15 || i == 16 || i == 17 ? 2 : 0);

            memset(mem, 0, sizeof mem);
        sis_host_image = mem;
            mem[0x400] = typ;
            mem[0x401] = idx;
            /* Per-vector tables, records, and boxes. */
            put32(mem, SIS_EXTAB_T1_ADDR, 0x500);
            put16(mem, 0x50C, 400);
            put16(mem, 0x510, 500);
            put16(mem, 0x514, 60);
            put32(mem, SIS_EXTAB_T4_ADDR + 4u, 0x520);
            put32(mem, 0x578, 0x5C0);
            put32(mem, 0x5C0, 0x300);
            put32(mem, SIS_EXTAB_T0E_ADDR, 0x5E0);
            put32(mem, 0x61A, 0x5C4);
            put32(mem, 0x5C4, 0x310);
            put32(mem, SIS_EXTAB_T789_ADDR, 0x560);
            put32(mem, 0x57C, 0x5C8);
            put32(mem, 0x5C8, 0x320);
            put32(mem, SIS_EXTAB_T0F_ADDR, 0x580);
            put32(mem, SIS_DRIVETAB_ADDR + (uint32_t)idx * 4u, 0x5A0);
            put32(mem, 0x5DE, 0x5CC);
            put32(mem, 0x5CC, 0x340);
            put16(mem, 0x52C, 100);
            put16(mem, 0x530, 200);
            put16(mem, 0x534, 300);
            put16(mem, 0x5EC, 50);
            put16(mem, 0x5F0, 60);
            put16(mem, 0x5F4, 70);
            put16(mem, 0x56C, 100);
            put16(mem, 0x570, 200);
            put16(mem, 0x574, 300);
            put16(mem, 0x58C, 10);
            put16(mem, 0x590, 20);
            put16(mem, 0x594, 30);
            put16(mem, 0x5AC, 100);
            put16(mem, 0x5B0, 200);
            put16(mem, 0x5B4, 300);
            if (i == 9)
                mem[0x57A] = 2;
            if (i == 10)
                mem[0x59A] = 2;
            /* The row record for index 2: $401650 + 2 * $10, read
             * at +4, +5 and +6 - which is where $1B282, $1B2A0 and
             * $1B2AA read it. The base used to be $200 with the +4
             * folded in, so these three sat at +0, +1 and +2. */
            mem[0x401650u + 0x20u + 4u] = 5;
            mem[0x401650u + 0x20u + 5u] = 6;
            put16(mem, 0x401650u + 0x20u + 6u, 0x1234);
            /* The HUD record for index 1: sis_hudrec + 1 * $0C. */
            put16(mem, SIS_HUDREC_ADDR + 0x0Cu, 0x1111);
            put16(mem, SIS_HUDREC_ADDR + 0x0Eu, 0x2222);
            put16(mem, SIS_HUDREC_ADDR + 0x10u, 0x3333);
            for (k = 0; k < 4; k++) {
                mem[0x304 + k] =
                    (uint8_t)(k == 0 ? 10 : k == 1 ? 20 :
                              k == 2 ? 30 : 40);
                mem[0x314 + k] =
                    (uint8_t)(k == 0 ? 1 : k == 1 ? 2 :
                              k == 2 ? 3 : 4);
                mem[0x324 + k] =
                    (uint8_t)(k == 0 ? 7 : k == 1 ? 8 :
                              k == 2 ? 9 : 10);
                mem[0x344 + k] =
                    (uint8_t)(k == 0 ? 2 : k == 1 ? 4 :
                              k == 2 ? 6 : 8);
            }
            if (i == 3)
                put32(mem, 0x5C0, 0xFFFFFFFFu);
            if (i == 15)
                put32(mem, 0x5CC, 0xFFFFFFFFu);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-align"
            sis_extents((struct sis_extent_head *)(mem + 0x400));
            for (k = 0; k < 6; k++)
                check(get16(mem, 0x402 + k * 2) ==
                      rows[i].exp[k], rows[i].tag);
#pragma GCC diagnostic pop
        }
    }
    {
        /* Box order: identical and contained boxes answer 1;
         * below and x-separated boxes answer 0.
         *
         * These six rows do NOT separate the record-base
         * convention from a box-base one - the poisoned bytes
         * below land on fields that happen not to change any of
         * these answers. The convention is pinned by the
         * "sp ins" rows in the spawn-record block further down,
         * which do fail if either box is read two bytes early,
         * and on the board by tests/phosphor/diff_18e6c.rhai. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint16_t a[6];
            uint16_t b[6];
            int exp;
        } rows[] = {
            { "over ident", { 0, 0, 0, 10, 10, 10 },
              { 0, 0, 0, 10, 10, 10 }, 1 },
            { "over in", { 0, 0, 0, 100, 100, 100 },
              { 10, 10, 10, 20, 20, 20 }, 1 },
            { "over above", { 0, 0, 100, 10, 10, 110 },
              { 0, 0, 0, 10, 10, 10 }, 1 },
            { "over below", { 0, 0, 0, 10, 10, 10 },
              { 0, 0, 100, 10, 10, 110 }, 0 },
            { "over xsep", { 0, 0, 0, 10, 10, 10 },
              { 50, 0, 0, 60, 10, 10 }, 0 },
            { "over hit", { 0, 0, 0, 10, 10, 10 },
              { 5, 5, 5, 15, 15, 15 }, 1 },
        };
        unsigned int i;
        unsigned int k;

        for (i = 0; i < 6; i++) {
            memset(mem, 0, sizeof mem);
        sis_host_image = mem;
            /* Both arguments are RECORD bases, so the boxes go
             * at +2 - the same staging diff_1a80a.rhai uses.
             * The flavour and index bytes at +0 and +1 are set
             * to a value that would wreck the answer if they
             * were read as the box's x, so a read at +0 cannot
             * agree with a read at +2 by accident. */
            mem[0x500] = 0x7F;
            mem[0x501] = 0xFF;
            mem[0x520] = 0x7F;
            mem[0x521] = 0xFF;
            for (k = 0; k < 6; k++) {
                put16(mem, 0x502 + k * 2, rows[i].a[k]);
                put16(mem, 0x522 + k * 2, rows[i].b[k]);
            }
            check(sis_boxover(SIS_AT(0x500), SIS_AT(0x520)) ==
                  rows[i].exp, rows[i].tag);
        }
    }
    {
        /* Record control: plant wakes, the named request
         * clears and unqueues, exemptions skip the queue.
         *
         * THE FOUR CELLS ARE AT THEIR REAL ADDRESSES, because
         * sis_recctl reads them out of the map rather than off a
         * context. They were 0x100/0x110/0x200/0x300 in a 4 KB array;
         * the image spans the highest of them now, demand-paged, and
         * rc_reset clears the low region plus those cells by name
         * rather than memsetting four megabytes per case. The record
         * stays at 0x400 - it is the argument, not a cell. */
#define RC_REQ (SIS_PUBREQ_CELLS_ADDR + 4u)
#define RC_CNT SIS_RECCOUNT_ADDR
#define RC_Q SIS_DLIST_ADDR
#define RC_T1 SIS_IDMAP_ADDR
#define RC_LOW 0x1000u
        uint8_t *mem = calloc(RC_REQ + 0x20u, 1u);

        if (mem == NULL) {
            printf("FAIL no memory for the recctl image\n");
            failures++;
            return failures;
        }
        sis_host_image = mem;
        rc_reset(mem);
        sis_recctl(0x400, -1, 0);
        check(mem[0x418] == 0 && mem[0x41A] == 0, "ctl neg");
        rc_reset(mem);
        sis_recctl(0x400, 0, 0x1234u);
        check(get32(mem, 0x43A) == 0x1234u, "ctl plant");
        check(mem[0x41A] == 3 && mem[0x418] == 1, "ctl wake");
        rc_reset(mem);
        put32(mem, RC_REQ, 0x400u);
        mem[0x418] = 1;
        mem[0x41A] = 1;
        mem[0x41F] = 6;
        mem[0x41E] = 0;
        mem[0x419] = 7;
        mem[RC_CNT] = 5;
        mem[RC_Q] = 3;
        mem[RC_Q + 1] = 0xFF;
        put32(mem, RC_T1 + 0x0Cu, 0x500u);
        mem[0x500] = 6;
        mem[0x501] = 7;
        sis_recctl(0x400, 1, 0);
        check(get32(mem, RC_REQ) == 0u, "ctl req");
        check(mem[0x418] == 0 && mem[0x41A] == 0, "ctl idle");
        check(mem[RC_CNT] == 4, "ctl count");
        check(mem[RC_Q] == 0xFF && mem[0x500] == 0,
              "ctl unqueue");
        rc_reset(mem);
        put32(mem, RC_REQ, 0x999u);
        mem[0x418] = 1;
        mem[0x41A] = 1;
        mem[0x41F] = 6;
        mem[0x41E] = 1;
        mem[RC_CNT] = 5;
        sis_recctl(0x400, 1, 0);
        check(mem[RC_CNT] == 4, "ctl exempt");
        rc_reset(mem);
        put32(mem, RC_REQ, 0x999u);
        mem[0x418] = 1;
        mem[0x41A] = 1;
        mem[0x41F] = 6;
        mem[0x41E] = 0;
        mem[0x419] = 7;
        mem[RC_CNT] = 5;
        mem[RC_Q] = 9;
        mem[RC_Q + 1] = 0xFF;
        put32(mem, RC_T1 + 0x24u, 0x500u);
        mem[0x500] = 3;
        mem[0x501] = 7;
        sis_recctl(0x400, 1, 0);
        check(get32(mem, RC_REQ) == 0x999u, "ctl kept");
        check(mem[RC_CNT] == 4, "ctl keptcount");
        check(mem[RC_Q] == 9 && mem[0x500] == 3,
              "ctl keptqueue");
        rc_reset(mem);
        sis_recctl(0x400, 5, 0);
        check(mem[0x418] == 0 && mem[0x41A] == 0, "ctl sub5");
        free(mem);
        sis_host_image = NULL;
    }
    {
        /* Queue push: stage at the cursor and advance, with
         * the cap clamp. */
        static uint8_t mem[0x1000];

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        /* sis_qpush takes no `mem`, so the base SIS_AT adds has to be
           this fixture rather than a parameter. A block-local image is
           the pattern most of this file uses, and it still works - it
           just has to say which image it is. Set by the memset above. */
        put32(mem, 0x100, 0x200u);
        sis_qpush(0x100, 0x205, 0xAB);
        check(get32(mem, 0x100) == 0x201u, "q at");
        check(mem[0x200] == 0xAB, "q staged");
        sis_qpush(0x100, 0x205, 0xCD);
        check(get32(mem, 0x100) == 0x202u, "q at2");
        check(mem[0x201] == 0xCD, "q staged2");
        put32(mem, 0x100, 0x205u);
        sis_qpush(0x100, 0x205, 0xEF);
        check(get32(mem, 0x100) == 0x205u, "q cap");
        check(mem[0x205] == 0xEF, "q capstaged");
    }
    {
        /* Publish and quantize: split the point into tile
         * indices, sub-tiles, and the compare bit.
         *
         * THE REAL CELLS, and the image has to reach them. $1BB50
         * takes no argument at all - its seven addresses are
         * instruction literals - so the old `sis_pubsplit(0x100)`
         * against a 4KB array could not survive the conversion. Same
         * arithmetic, same expected values, read where the ROM
         * writes them. */
        static uint8_t mem[SIS_DISPBLOCK_ADDR + 0x40u];
        const uint32_t px = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x);
        const uint32_t py = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y);
        const uint32_t tx = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x);
        const uint32_t ty = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y);
        const uint32_t sx = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.sub_x);
        const uint32_t sy = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.sub_y);
        const uint32_t sl = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.slope);

        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        put16(mem, px, 0x123);
        put16(mem, py, 0x456);
        sis_pubsplit();
        check(get16(mem, sx) == 3, "pub quo");
        check(get16(mem, sy) == 6, "pub quo2");
        check(get16(mem, tx) == 0x24, "pub tile");
        check(get16(mem, ty) == 0x8A, "pub tile2");
        check(get16(mem, sl) == 1, "pub cmp");
        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        put16(mem, px, 0xFFF8);
        put16(mem, py, 0xFFF1);
        sis_pubsplit();
        check(get16(mem, sx) == 0, "pub negquo");
        check(get16(mem, sy) == 1, "pub negquo2");
        check(get16(mem, tx) == 0xFFFF, "pub negtile");
        check(get16(mem, ty) == 0xFFFE, "pub negtile2");
        check(get16(mem, sl) == 1, "pub negcmp");
        memset(mem, 0, sizeof mem);
        sis_host_image = mem;
        mem[0x404] = 10;
        mem[0x405] = 20;
        sis_pubrec((const struct sis_row_rec *)(mem + 0x400));
        check(get16(mem, px) == 0x50, "pub recx");
        check(get16(mem, py) == 0xA0, "pub recy");
        check(get16(mem, tx) == 0x0A, "pub rectile");
    }
    {
        /* Triplet emitter: the pen maps through live ROM
         * bytes to column, row, and word tables. */
        /* THIS BLOCK'S OWN IMAGE: sis_emitpen reaches its thirteen
         * tables through SIS_AT now, so the base has to name the
         * buffer this fixture stages them in.
         *
         * THE WORD TABLES ARE ATARI'S OWN, nineteen entries each, read
         * out of the cartridge at $24CC4 and its $26 neighbours, and
         * staging them in FULL is the point of this fixture rather
         * than a detail of it. The column selector hands the four rows
         * four UNRELATED indices - arm 0 takes 6, 15, 17, 10 and its
         * mirror takes 12, 18, 13, 2 - so a fixture that stages only a
         * consecutive run cannot tell a table walk from a value step.
         * The old one staged exactly that, and agreed with a port that
         * emitted c, c+1, c+2, c+3.
         *
         * SPACED $40 APART because nineteen words need 38 bytes. The
         * old $20 spacing ran w3a into w3b, which is the other reason
         * these could not be staged whole. */
        static uint8_t mem[0x1000];
        static const struct sis_emitpen et = {
            0x100, 0x120, 0x200, 0x300, 0x340, 0x380,
            0x3C0, 0x400, 0x440, 0x480, 0x4C0, 0x500,
            0x540,
        };
        static const uint8_t map[16] = {
            0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 6, 0, 220, 144,
        };
        static const uint8_t col[21] = {
            2, 13, 18, 12, 12, 18, 13, 2, 10, 17, 15, 6, 6,
            15, 17, 10, 240, 4, 240, 5, 240,
        };
        static const uint8_t row[9] = { 0, 0, 0, 0, 1, 2, 3, 0, 0 };
        static const uint8_t rowx[33] = {
            0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 0, 0, 4, 255, 255,
            255, 255, 255, 255, 255, 255, 1, 2, 1, 0, 2, 5, 3,
            0, 2, 6, 8, 4,
        };
        /* $24D10, $24CC4 and $24D5C: the three words a row-0 triplet
         * takes, in the order $1D0DE makes them. */
        static const uint16_t w0[19] = {
            0x9AB4, 0x9AB5, 0x9AB6, 0x9AB7, 0x9AB8, 0x9AB9, 0x9ABA,
            0x9ABB, 0x9ABC, 0x9ABD, 0x9ABE, 0x9ABF, 0x9AC2, 0x9AC6,
            0x9AC7, 0x9ACA, 0x9ACB, 0x9ACE, 0x9AD2,
        };
        static const uint16_t w1[19] = {
            0xF004, 0xF005, 0xF006, 0xF007, 0xF008, 0xF009, 0xF00A,
            0xF00B, 0xF00C, 0xF00D, 0xF00E, 0xF00F, 0xF012, 0xF016,
            0xF017, 0xF01A, 0xF01B, 0xF01E, 0xF022,
        };
        static const uint16_t w2[19] = {
            0x9F84, 0x9F85, 0x9F86, 0x9F87, 0x9F88, 0x9F89, 0x9F8A,
            0x9F8B, 0x9F8C, 0x9F8D, 0x9F8E, 0x9F8F, 0x9F92, 0x9F96,
            0x9F97, 0x9F9A, 0x9F9B, 0x9F9E, 0x9FA2,
        };
        /* $24DA8, $24DCE and $24DF4: the third word rows 1, 2 and 3
         * take in place of w2. Unlike the three above these are NOT a
         * run, which is what makes a wrong index visible here. */
        static const uint16_t w3a[19] = {
            0xBF84, 0x0120, 0x0124, 0xBF84, 0x0128, 0xBF84, 0x012C,
            0xBF84, 0xBF84, 0x0130, 0x0134, 0xBF84, 0x0138, 0x013C,
            0xBF84, 0x0140, 0xBF84, 0x0144, 0x0148,
        };
        static const uint16_t w3b[19] = {
            0xF004, 0xF004, 0x9086, 0xF004, 0xF004, 0xF004, 0x928A,
            0xF004, 0xF004, 0xF004, 0x940E, 0xF004, 0x9512, 0x9616,
            0xF004, 0x971A, 0xF004, 0x014C, 0x0150,
        };
        static const uint16_t w3c[19] = {
            0xDF84, 0xDF84, 0x0154, 0xDF84, 0xDF84, 0xDF84, 0x0158,
            0xDF84, 0xDF84, 0xDF84, 0x015C, 0xDF84, 0x0160, 0x0164,
            0xDF84, 0x0168, 0xDF84, 0x016C, 0x0170,
        };
        /* Pen 5 maps to 2, so the row selector is all zeroes and the
         * column arm is 6, 15, 17, 10. Every third word is w2's. */
        static const uint16_t e3[12] = {
            0x9ABA, 0xF00A, 0x9F8A, 0x9ACA, 0xF01A, 0x9F9A,
            0x9ACE, 0xF01E, 0x9F9E, 0x9ABE, 0xF00E, 0x9F8E,
        };
        /* Pen 34 is $1C, the mirrored arm 12, 18, 13, 2, and its
         * group offset is 7 - so these land at buf+42. */
        static const uint16_t edir[12] = {
            0x9AC2, 0xF012, 0x9F92, 0x9AD2, 0xF022, 0x9FA2,
            0x9AC6, 0xF016, 0x9F96, 0x9AB6, 0xF006, 0x9F86,
        };
        /* Pen 22 is $10, the same arm, but its rows are 1, 2, 3, 0 -
         * so the third word walks w3a, w3b, w3c and then w2, each at
         * its own column. */
        static const uint16_t ec[12] = {
            0x9AC2, 0xF012, 0x0138, 0x9AD2, 0xF022, 0x0150,
            0x9AC6, 0xF016, 0x0164, 0x9AB6, 0xF006, 0x9F86,
        };
        unsigned int i;
        unsigned int k;

        sis_host_image = mem;
        for (i = 0; i < 16; i++)
            mem[et.map + i] = map[i];
        for (i = 0; i < 21; i++)
            mem[et.col + 28 + i] = col[i];
        for (i = 0; i < 9; i++)
            mem[et.row + i] = row[i];
        for (i = 0; i < 33; i++)
            mem[et.row + 9 + i] = rowx[i];
        for (i = 0; i < 19; i++) {
            put16(mem, et.w0 + i * 2, w0[i]);
            put16(mem, et.w1 + i * 2, w1[i]);
            put16(mem, et.w2 + i * 2, w2[i]);
            put16(mem, et.w3a + i * 2, w3a[i]);
            put16(mem, et.w3b + i * 2, w3b[i]);
            put16(mem, et.w3c + i * 2, w3c[i]);
        }
        /* Only column 12 of the else arm is reached, and staging it
         * alone keeps w3f clear of the buffer below. */
        put16(mem, et.welse + 12 * 2, 0x010C);
        put16(mem, et.w3e + 12 * 2, 0xCF92);
        put16(mem, et.w3f + 12 * 2, 0x8F92);
        /* $1D0B6 gives each pen group its OWN slice of the buffer,
         * buf + (pen >> 2) * 6, so the fill has to run past every base
         * this block reaches and each check names its offset. */
        memset(mem + et.buf, 0x5A, 0xC0);
        sis_emitpen(5, &et);
        for (k = 0; k < 12; k++)
            check(get16(mem, et.buf + k * 2) == e3[k],
                  "emit map");
        memset(mem + et.buf, 0x5A, 0xC0);
        sis_emitpen(34, &et);
        for (k = 0; k < 12; k++)
            check(get16(mem, et.buf + 42 + k * 2) == edir[k],
                  "emit dir");
        /* The group offset itself: pen $1C shifts to 7, so the seven
         * triplets below its base stay as the fill left them. */
        for (k = 0; k < 21; k++)
            check(get16(mem, et.buf + k * 2) == 0x5A5A,
                  "emit dir base");
        memset(mem + et.buf, 0x5A, 0xC0);
        sis_emitpen(22, &et);
        for (k = 0; k < 12; k++)
            check(get16(mem, et.buf + 24 + k * 2) == ec[k],
                  "emit codes");
        memset(mem + et.buf, 0x5A, 0xC0);
        sis_emitpen(90, &et);
        check(get16(mem, et.buf + 126) == 0x010C, "emit else0");
        check(get16(mem, et.buf + 128) == 0xCF92, "emit else1");
        check(get16(mem, et.buf + 130) == 0x8F92, "emit else2");
        check(get16(mem, et.buf + 132) == 0x5A5A, "emit elsend");
        memset(mem + et.buf, 0xAA, 0xC0);
        sis_emitpen(94, &et);
        for (k = 0; k < 0xC0; k++)
            check(mem[et.buf + k] == 0xAA, "emit neg");
    }
    {
        /* Publish request: the request gate, the publish
         * math, the pen flavor, and the award flavor. */
        uint8_t *mem = host_image();
        uint8_t *slot = mem + 0x400;
        /* THE RECORD, and `slot` stays beside it because the staging
         * below is still offset-shaped. "req self" is what proves the
         * typed pointer still publishes the right long: sis_pubreq
         * puts SIS_OFF(slot) in the second request cell, which on a
         * host is this block's own $400. */
        struct sis_drive_rec *drec = (struct sis_drive_rec *)slot;
        unsigned int k;

        /* This block reaches sis_qpush, which takes no `mem` - so the
           base SIS_AT adds has to be THIS block's image, not whichever
           one an earlier block left behind. */
        for (k = 0; k < 16; k++)
            mem[PT_AW + k] =
                (uint8_t)(k == 0 || k == 13 || k == 14 ? 0 :
                          k == 1 || k == 2 || k == 10 ||
                          k == 11 ? 1 :
                          k == 3 || k == 4 || k == 8 ||
                          k == 9 ? 2 :
                          k == 5 || k == 6 || k == 7 ? 3 : 13);
        put32(mem, PT_Q, 0x300u);
        {
            static const uint8_t map[16] = {
                0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 6, 0, 220, 144,
            };
            static const uint8_t col[21] = {
                2, 13, 18, 12, 12, 18, 13, 2, 10, 17, 15, 6, 6,
                15, 17, 10, 240, 4, 240, 5, 240,
            };
            static const uint8_t row[9] = {
                0, 0, 0, 0, 1, 2, 3, 0, 0,
            };
            static const uint8_t rowx[33] = {
                0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 0, 0, 4, 255, 255,
                255, 255, 255, 255, 255, 255, 1, 2, 1, 0, 2, 5, 3,
                0, 2, 6, 8, 4,
            };
            static const uint16_t w0[12] = {
                0x9ABA, 0x9ABB, 0x9ABC, 0x9ABD, 0x9ABE, 0x9ABF,
                0x9AC2, 0x9AC6, 0x9AC7, 0x9ACA, 0x9ACB, 0x9ACE,
            };
            static const uint16_t w1[12] = {
                0xF00A, 0xF00B, 0xF00C, 0xF00D, 0xF00E, 0xF00F,
                0xF012, 0xF016, 0xF017, 0xF01A, 0xF01B, 0xF01E,
            };
            static const uint16_t w2[12] = {
                0x9F8A, 0x9F8B, 0x9F8C, 0x9F8D, 0x9F8E, 0x9F8F,
                0x9F92, 0x9F96, 0x9F97, 0x9F9A, 0x9F9B, 0x9F9E,
            };
            unsigned int j;

            for (j = 0; j < 16; j++)
                mem[PT_MAP + j] = map[j];
            for (j = 0; j < 21; j++)
                mem[PT_COL + 28 + j] = col[j];
            for (j = 0; j < 9; j++)
                mem[PT_ROW + j] = row[j];
            for (j = 0; j < 33; j++)
                mem[PT_ROW + 9 + j] = rowx[j];
            for (j = 0; j < 12; j++) {
                put16(mem, PT_W0 + (6 + j) * 2, w0[j]);
                put16(mem, PT_W1 + (6 + j) * 2, w1[j]);
                put16(mem, PT_W2 + (6 + j) * 2, w2[j]);
            }
            put16(mem, PT_W3A + 12 * 2, 0x0138);
            put16(mem, PT_W3B + 13 * 2, 0x9616);
            put16(mem, PT_W3C + 14 * 2, 0xDF84);
            put16(mem, PT_WELSE + 12 * 2, 0x010C);
            put16(mem, PT_W3E + 12 * 2, 0xCF92);
            put16(mem, PT_W3F + 12 * 2, 0x8F92);
        }
        /* THE SLOT'S +$3E IS A POINTER and the terminator test is on
         * the long it points AT - $13344 does `movea.l` then `cmpi.l
         * (a0)`. This fixture used to put a bare value there and the
         * port compared the bare value, so both were wrong together
         * and the early exit never ran. Two cells now: one live
         * sequence, one terminated. */
        put32(mem, 0x900, 0x11111111u);
        put32(mem, 0x908, 0xFFFFFFFFu);
        /* Request recorded, publish skipped. */
        memset(slot, 0, 0x100);
        mem[0x400 + 0x1E] = 1;
        put32(slot, 0x3E, 0x900u);
        put16(slot, 0x0C, 100);
        put16(slot, 0x10, 200);
        sis_pubreq(drec);
        check(get32(mem, PT_REQ970) == 0x900u, "req plant");
        check(get32(mem, PT_REQ974) == 0x400u, "req self");
        check(get16(mem, (PT_DISP + 0x10u)) == 0, "req nopub");
        check(get32(slot, 0x4E) == 0u, "req noorder");
        /* A -1 sequence bails before anything. */
        memset(slot, 0, 0x100);
        mem[0x400 + 0x1E] = 1;
        put32(slot, 0x3E, 0x908u);
        put16(slot, 0x0C, 100);
        sis_pubreq(drec);
        check(get32(mem, PT_REQ970) == 0x900u, "req kept");
        check(get16(mem, (PT_DISP + 0x10u)) == 0, "req keptpub");
        /* Sequence mode falls through to publish. */
        memset(slot, 0, 0x100);
        mem[0x400 + 0x1E] = 2;
        mem[0x400 + 0x1A] = 1;
        put32(slot, 0x3E, 0x900u);
        put16(slot, 0x0C, 100);
        put16(slot, 0x10, 200);
        put16(slot, 0x14, 300);
        put16(mem, PT_H97E, 400);
        mem[0x400 + 0x1F] = 0;
        sis_pubreq(drec);
        check(get32(mem, PT_REQ970) == 0x900u, "req replant");
        check(get32(slot, 0x4E) == 0x000EC027Au, "req order");
        check(get32(slot, 0x42) == 0x900u, "req addr");
        /* Other modes skip the request. */
        memset(slot, 0, 0x100);
        mem[0x400 + 0x1E] = 2;
        mem[0x400 + 0x1A] = 0;
        put32(slot, 0x3E, 0x900u);
        put16(slot, 0x0C, 100);
        put16(slot, 0x10, 200);
        put16(slot, 0x14, 300);
        put16(mem, PT_H97E, 400);
        mem[0x400 + 0x1F] = 0;
        sis_pubreq(drec);
        check(get32(mem, PT_REQ970) == 0x900u, "req skip");
        check(get32(slot, 0x4E) == 0x000EC027Au, "req skiporder");
        /* Pen flavor with an empty row: the buffer stays. */
        memset(slot, 0, 0x100);
        for (k = 0; k < 6; k++)
            put16(mem, PT_BUF + k * 2, 0xBBBB);
        mem[0x400 + 0x1E] = 0;
        mem[0x400 + 0x1F] = 6;
        mem[0x400 + 0x25] = 94;
        put16(slot, 0x0C, 100);
        put16(slot, 0x10, 200);
        put16(slot, 0x14, 300);
        put16(mem, PT_H97E, 400);
        sis_pubreq(drec);
        for (k = 0; k < 6; k++)
            check(get16(mem, PT_BUF + k * 2) == 0xBBBB, "req pen");
        /* Award flavor: plain, p92, and below-table reads. */
        memset(slot, 0, 0x100);
        mem[0x400 + 0x1E] = 0;
        mem[0x400 + 0x1F] = 3;
        put32(slot, 0x3E, 0x1008u);
        put32(slot, 0x46, 0x1000u);
        put32(mem, PT_Q, 0x300u);
        put16(slot, 0x0C, 100);
        put16(slot, 0x10, 200);
        put16(slot, 0x14, 300);
        put16(mem, PT_H97E, 400);
        sis_pubreq(drec);
        check(get32(mem, PT_Q) == 0x301u, "req award");
        check(mem[0x300] == 1, "req awardbyte");
        check(get32(slot, 0x42) == 0x1008u, "req awardaddr");
        memset(slot, 0, 0x100);
        mem[0x400 + 0x1E] = 0;
        mem[0x400 + 0x1F] = 3;
        put32(slot, 0x3E, 0x2119Au);
        put32(slot, 0x46, 0x21192u);
        put32(mem, PT_Q, 0x300u);
        put16(slot, 0x0C, 100);
        put16(slot, 0x10, 200);
        put16(slot, 0x14, 300);
        put16(mem, PT_H97E, 400);
        sis_pubreq(drec);
        check(get32(mem, PT_Q) == 0x301u, "req award92");
        check(mem[0x300] == 2, "req award92byte");
        memset(slot, 0, 0x100);
        mem[0x400 + 0x1E] = 0;
        mem[0x400 + 0x1F] = 3;
        put32(slot, 0x3E, 0x1000u);
        put32(slot, 0x46, 0x1010u);
        put32(mem, PT_Q, 0x300u);
        /* BELOW the award map on purpose: the index is signed and
         * this case drives it negative, so these eight bytes are
         * aw-8 through aw-1. They were written as 0x138..0x13F when
         * the base was 0x140, which read as eight unrelated cells
         * rather than as the run beneath the table. */
        mem[PT_AW - 8] = 0;
        mem[PT_AW - 7] = 1;
        mem[PT_AW - 6] = 214;
        mem[PT_AW - 5] = 216;
        mem[PT_AW - 4] = 0;
        mem[PT_AW - 3] = 1;
        mem[PT_AW - 2] = 215;
        mem[PT_AW - 1] = 14;
        put16(slot, 0x0C, 100);
        put16(slot, 0x10, 200);
        put16(slot, 0x14, 300);
        put16(mem, PT_H97E, 400);
        sis_pubreq(drec);
        check(get32(mem, PT_Q) == 0x301u, "req awardneg");
        check(mem[0x300] == 0xD7, "req awardnegbyte");
        check(get32(slot, 0x42) == 0x1000u, "req awardnegaddr");
        host_release(mem);
    }
    {
        /* Level-3 spawner: builds records on a live marble,
         * tears them down when none, idles otherwise.
         *
         * THE BIG IMAGE, because the teardown reaches sis_unqueue,
         * which reads sis_dlist and sis_idmap at their real addresses
         * now - `.q` and `.t1` in the context below are dead. */
        uint8_t *mem = host_image();
        static const struct sis_spawn3 st = {
            0x348, 0x800, 0x80, 0x120, 0x140, 0x180, 0x1C0,
            0x200, 0x130, 0x500, 0x2C0, 0x2D0,
            0x340, 0x344, 0x100,
        };
        static const uint16_t t7[24] = {
            0, 40, 80, 120, 160, 200, 40, 80, 0, 160, 120, 200,
            20, 60, 100, 140, 180, 220, 60, 100, 20, 180, 140, 220,
        };
        static const uint8_t t8[36] = {
            69, 70, 71, 69, 70, 71, 69, 70, 71, 69, 70, 71,
            69, 70, 71, 69, 70, 71, 69, 70, 71, 69, 70, 71,
            76, 77, 78, 76, 77, 78, 76, 77, 78, 76, 77, 78,
        };
        static const uint8_t t9[36] = {
            55, 55, 55, 56, 56, 56, 57, 57, 57, 58, 58, 58,
            63, 63, 63, 64, 64, 64, 65, 65, 65, 66, 66, 66,
            74, 74, 74, 75, 75, 75, 76, 76, 76, 77, 77, 77,
        };
        static const uint16_t t11[36] = {
            0x3FAC, 0x3FAC, 0x3FAC, 0x3FAC, 0x3FAC, 0x3FAC,
            0x3FAC, 0x3FAC, 0x3FAC, 0x3FAC, 0x3FAC, 0x3FAC,
            0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98,
            0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98,
            0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98,
            0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98, 0x3F98,
        };
        unsigned int i;

        /* ARMS THE IMAGE ITSELF, which it always should have:
         * sis_spawn3 reaches sis_pubsplit, which takes no `mem` and
         * resolves through SIS_AT. This block used to work only
         * because an earlier one left a pointer behind, and the
         * pubreq block above now releases its image rather than
         * leaking it, so the borrowed base became a null deref. */
        sis_host_image = mem;
        memset(mem + 0x500, 0, 0x240);
        memset(mem + 0x800, 0, 0x1E2);
        for (i = 0; i < 4; i++) {
            put32(mem, 0x120 + i * 4, 0x900u + i * 0x20u);
            put32(mem, 0x130 + i * 4, 0x980u + i * 0x20u);
        }
        for (i = 0; i < 12; i++)
            put16(mem, 0x940 + i * 2, 0xFFFFu);
        for (i = 0; i < 24; i++)
            put16(mem, 0x140 + i * 2, t7[i]);
        for (i = 0; i < 36; i++) {
            mem[0x180 + i] = t8[i];
            mem[0x1C0 + i] = t9[i];
        }
        for (i = 0; i < 36; i++)
            put16(mem, 0x200 + i * 2, t11[i]);
        /* Other levels do nothing. The level cell is a WORD:
         * $186BE compares the whole $400394 word against 3. */
        put16(mem, 0x348, 2);
        mem[0x500] = 5;
        sis_spawn3(&st);
        check(mem[0x340] == 0, "sw off");
        /* sis_spawn3 reaches memory through sis_host_image now, not
         * through a base this function hands it, so cppcheck's value
         * flow cannot see that the call could have written here and
         * calls the staged 5 the only possible value. The check is the
         * point: the gate must leave the byte alone. Same below. */
        // cppcheck-suppress knownConditionTrueFalse
        check(mem[0x500] == 5, "sw untouched");
        /* $0300 is the byte 3 in the HIGH half, which is what a
         * byte read of the level cell would have seen. */
        put16(mem, 0x348, 0x0300);
        sis_spawn3(&st);
        check(mem[0x340] == 0, "sw offhi");
        // cppcheck-suppress knownConditionTrueFalse
        check(mem[0x500] == 5, "sw untouchedhi");
        /* A live marble-4 slot builds all records. */
        put16(mem, 0x348, 3);
        put16(mem, 0x80, 2);
        mem[0x800 + 0x18] = 1;
        mem[0x800 + 0x1B] = 4;
        mem[0x800 + 0xE2 + 0x18] = 1;
        mem[0x800 + 0xE2 + 0x1B] = 2;
        /* The real seed: this routine draws through the same wrapper
         * sis_jitter does, and the rand routine owns $4003A6. `.rng`
         * in the context below is dead. */
        put16(mem, SIS_RNG_ADDR, 0x1234);
        sis_spawn3(&st);
        check(mem[0x340] == 1, "sw go");
        check(get32(mem, 0x344) == 0x9C0u, "sw go64");
        check(mem[0x500] == 0, "sw idx");
        check(get16(mem, 0x502) == 0, "sw w0");
        check(mem[0x504] == 69, "sw b0");
        check(mem[0x505] == 55, "sw b1");
        /* THE REAL PUBLISH WORDS, which were $290 and $292 - the old
         * `.disp` of $280 plus $10 and $12. sis_pubrec writes
         * $400690 and $400692 absolutely now. The values are
         * unchanged: the last record built carries t8[35] = 78 and
         * t9[35] = 77, and the routine publishes each byte << 3. */
        check(get16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x)) ==
              0x270, "sw pubx");
        check(get16(mem, SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y)) ==
              0x268, "sw puby");
        check(get16(mem, 0x500 + 7 * 0x10 + 2) == 0x50,
              "sw w7");
        check(get16(mem, SIS_RNG_ADDR) == 0x91A2, "sw seed");
        check(get16(mem, 0x500 + 24 * 0x10 + 2) == 0xFFFFu,
              "sw ovf");
        /* With no live marble the table tears down. */
        memset(mem + 0x500, 0, 0x240);
        put16(mem, 0x348, 3);
        put16(mem, 0x80, 0);
        put16(mem, 0x500 + 2, 0xFFFFu);
        put16(mem, 0x500 + 5 * 0x10 + 2, 0x1234u);
        put16(mem, 0x500 + 2 * 0x10 + 2, 7);
        mem[0x500] = 0x29;
        /* The real queue and entry table; the entry record stays low. */
        mem[SIS_DLIST_ADDR] = 7;
        mem[SIS_DLIST_ADDR + 1] = 0xFF;
        put32(mem, SIS_IDMAP_ADDR + 7 * 4, 0x600u);
        mem[0x600] = 0x29;
        mem[0x601] = 0x29;
        sis_spawn3(&st);
        check(mem[0x340] == 0, "sw stop");
        check(mem[SIS_DLIST_ADDR] == 0xFF, "sw unqueued");
        check(mem[0x600] == 0, "sw entryhead");
        check(get16(mem, 0x502) == 0, "sw zeroed");
        check(get16(mem, 0x552) == 0, "sw zeroed2");
        host_release(mem);
    }
    {
        /* Spawn insert: the box scan picks the queue slot
         * and the splice makes room. */
        /* PAST $401650, because $1B12A's nine tables are all its own
         * operands now - two of them work-RAM records. */
        static uint8_t mem[0x402000];
        /* NO CONTEXT AT ALL. The five that were left after the
         * tables went are three of $18E6C's own operands and two
         * bounds it computes - see slots.h. The queue, the olist
         * and the id map are staged at their own addresses
         * below; $510, $52F, $600, $62A and $500 were this
         * block's own. */
        unsigned int k;

        /* THIS BLOCK'S OWN IMAGE. sis_extents reaches its tables
         * through SIS_AT, so the base has to name the buffer the
         * fixture staged them in - every block here has its own. */
        sis_host_image = mem;
        /* The btab entries are RECORD bases, so each box is
         * staged at its +2. */
        for (k = 0; k < 6; k++) {
            put16(mem, 0x402 + k * 2,
                  (uint16_t)(k == 0 ? 397 : k == 1 ? 497 :
                             k == 2 ? 61 : k == 3 ? 403 :
                             k == 4 ? 503 : 67));
            put16(mem, 0x412 + k * 2,
                  (uint16_t)(k < 3 ? 0 : 10));
        }
        put32(mem, SIS_EXTAB_T1_ADDR, 0x300u);
        put16(mem, 0x30C, 400);
        put16(mem, 0x310, 500);
        put16(mem, 0x314, 60);
        put32(mem, SIS_IDMAP_ADDR, 0x400u);
        put32(mem, SIS_IDMAP_ADDR + 4u, 0x410u);
        put32(mem, SIS_IDMAP_ADDR + 8u, 0x420u);
        put16(mem, 0x422, 900);
        put16(mem, 0x424, 900);
        put16(mem, 0x426, 900);
        put16(mem, 0x428, 910);
        put16(mem, 0x42A, 910);
        put16(mem, 0x42C, 910);
        memset(mem + SIS_DLIST_ADDR, 0, SIS_DLIST_LEN);
        memset(mem + SIS_OLIST_ADDR, 0, 0x30);
        mem[SIS_DLIST_ADDR] = 0xFF;
        sis_spawnrec(1, 0);
        check(mem[SIS_DLIST_ADDR] == 0, "sp empty");
        check(mem[SIS_OLIST_ADDR] == 1 && mem[SIS_OLIST_ADDR + 1u] == 0, "sp wrote");
        memset(mem + SIS_DLIST_ADDR, 0, SIS_DLIST_LEN);
        memset(mem + SIS_OLIST_ADDR, 0, 0x30);
        mem[SIS_DLIST_ADDR] = 1;
        mem[SIS_DLIST_ADDR + 1u] = 0xFF;
        sis_spawnrec(1, 0);
        check(mem[SIS_DLIST_ADDR] == 1 && mem[SIS_DLIST_ADDR + 1u] == 0, "sp adv");
        check(mem[SIS_OLIST_ADDR] == 1 && mem[SIS_OLIST_ADDR + 1u] == 0, "sp advw");
        memset(mem + SIS_DLIST_ADDR, 0, SIS_DLIST_LEN);
        memset(mem + SIS_OLIST_ADDR, 0, 0x30);
        mem[SIS_DLIST_ADDR] = 0;
        mem[SIS_DLIST_ADDR + 1u] = 2;
        mem[SIS_DLIST_ADDR + 2u] = 0xFF;
        mem[SIS_OLIST_ADDR] = 9;
        mem[SIS_OLIST_ADDR + 1u] = 8;
        sis_spawnrec(1, 0);
        check(mem[SIS_DLIST_ADDR] == 1, "sp ins0");
        check(mem[SIS_DLIST_ADDR + 1u] == 0, "sp ins1");
        check(mem[SIS_DLIST_ADDR + 2u] == 2, "sp ins2");
        check(mem[SIS_OLIST_ADDR + 0x0Eu] == 1 && mem[SIS_OLIST_ADDR + 0x0Fu] == 0, "sp insrec");
        memset(mem + SIS_DLIST_ADDR, 0, SIS_DLIST_LEN);
        memset(mem + SIS_OLIST_ADDR, 0, 0x30);
        mem[SIS_DLIST_ADDR] = 0;
        mem[SIS_DLIST_ADDR + 1u] = 0xFF;
        /* THE WHOLE OLIST, 31 records on a $0E stride. $2A filled
         * three of them, which was enough while this fixture also
         * set the end bound at base + $2A - and $18EE6 computes
         * that bound with `lea (0x1b2,A4)`. */
        for (k = 0; k < SIS_OLIST_LEN; k++)
            mem[SIS_OLIST_ADDR + k] = 7;
        sis_spawnrec(1, 0);
        check(mem[SIS_DLIST_ADDR] == 0, "sp fullq");
        check(mem[SIS_DLIST_ADDR + 1u] == 0xFF, "sp fullq2");
        check(mem[SIS_OLIST_ADDR] == 7, "sp fullrec");
    }
    {
        /* D0: walk skips dead slots under both flag
         * values; the flag only reaches the scroll. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        struct sis_158cc at;
        int pass;

        for (pass = 0; pass < 2; pass++) {
            memset(atl_mem, 0, sizeof atl_mem);
            memset(&at, 0, sizeof at);
            sis_host_image = atl_mem;
            atl_mem[A_MARB0 + 0x1A] = 0x21;
            atl_mem[A_MARB1 + 0x18] = 0;
            sis_158cc(pass, &at);
            check(atl_mem[A_MARB0] == 0, "d0 skip");
            check(atl_mem[A_MARB0 + 0x1A] == 0x21, "d0 mode");
        }
    }
    {
        /* D0b: a null shell DECLINES the $121B8 call and records
         * the slot, rather than dereferencing it. A dead record
         * never gets that far, which is why the board can wire
         * this walk with the shell left out: the decline count
         * stays zero until a marble goes live. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        struct sis_158cc at;
        struct sis_121b8_decline dec;
        struct sis_mover mv;

        memset(atl_mem, 0, sizeof atl_mem);
        memset(&dec, 0, sizeof dec);
        atl_mv_init(&mv, atl_mem);
        memset(&at, 0, sizeof at);
        sis_host_image = atl_mem;
        at.mv = mv;
        at.shell = NULL;
        at.declined = &dec;

        /* Both records dead: the dispatcher returns on +0x18
         * before it reads the shell, so nothing is declined. */
        sis_158cc(1, &at);
        check(dec.n == 0, "d0b a dead table declines nothing");

        /* One live record on the plain path reaches the call and
         * declines it, naming the slot it was for. */
        atl_trio_stage(atl_mem);
        sis_host_image = atl_mem;
        sis_158cc(1, &at);
        check(dec.n == 1 && dec.slot == A_MARB0,
              "d0b a live record declines the shell by slot");
    }
    {
        /* D1: countdown '!' arm retargets then runs the
         * trio. Marble slots stay off the player bases,
         * so every primary gate stays shut. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        struct sis_158cc at;
        struct sis_121b8 shell;
        struct sis_mover mv;

        memset(atl_mem, 0, sizeof atl_mem);
        atl_mem[R_DIS] = 1;
        atl_shell_init(&shell);
        atl_mv_init(&mv, atl_mem);
        memset(&at, 0, sizeof at);
        sis_host_image = atl_mem;
        at.mv = mv;
        at.shell = &shell;
        atl_trio_stage(atl_mem);
        sis_host_image = atl_mem;
        sis_158cc(1, &at);
        check(atl_mem[A_MARB0 + 0x1A] == 0x23, "d1 mode");
        check(get32(atl_mem, A_MARB0 + 0x00) == 0x00001F35u, "d1 vel");
        check(get32(atl_mem, A_MARB0 + 0x04) == 0x00002C4Bu, "d1 vely");
        check(get32(atl_mem, A_MARB0 + 0x6E) == 0x00002400u, "d1 rec");
        check(get16(atl_mem, A_MARB0 + 0x20) == 0xFF00u, "d1 y");
        check(get32(atl_mem, A_MARB0 + 0x1E) == 0x0088FF00u, "d1 hist");
        check(get32(atl_mem, A_MARB0 + 0x22) == 0x00000200u, "d1 hist2");
        check(atl_mem[A_MARB0 + 0x1C] == 0, "d1 gate");
        check(get32(atl_mem, A_MARB0 + 0x68) == 0x00070000u, "d1 push");
        check(atl_mem[A_MARB0 + 0x1D] == 7, "d1 dir");
    }
    {
        /* D3: '$' countdown ticks without firing, then
         * the trio folds the mode to 0x20. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        struct sis_158cc at;
        struct sis_121b8 shell;
        struct sis_mover mv;

        memset(atl_mem, 0, sizeof atl_mem);
        atl_mem[R_DIS] = 1;
        atl_shell_init(&shell);
        atl_mv_init(&mv, atl_mem);
        memset(&at, 0, sizeof at);
        sis_host_image = atl_mem;
        at.mv = mv;
        at.shell = &shell;
        atl_trio_stage(atl_mem);
        atl_mem[A_MARB0 + 0x1A] = 0x24;
        atl_mem[A_MARB0 + 0x56] = 2;
        sis_host_image = atl_mem;
        sis_158cc(1, &at);
        check(atl_mem[A_MARB0 + 0x1A] == 0x20, "d3 mode");
        check(atl_mem[A_MARB0 + 0x56] == 1, "d3 count");
        check(get32(atl_mem, A_MARB0 + 0x68) == 0x00070000u, "d3 push");
    }
    {
        /* D2: status-2 stepper ticks, the scroll
         * publishes and shifts the history over y, and
         * the gate keeps the in-range slot. The flag
         * invalidates the tile words first. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        struct sis_158cc at;
        struct sis_respawn rsp;
        struct sis_sight sight;
        unsigned int a;
        uint32_t slot = A_MARB0;

        memset(atl_mem, 0, sizeof atl_mem);
        atl_mem[R_DIS] = 1;
        atl_rsp_init(&rsp);
        memset(&sight, 0, sizeof sight);
        sight.cornermask = A_SIGHTB;
        memset(&at, 0, sizeof at);
        sis_host_image = atl_mem;
        at.rsp = &rsp;
        at.sight = &sight;
        atl_scroll_stage(atl_mem);
        atl_mem[slot + 0x18] = 2;
        atl_mem[slot + 0x1A] = 0x20;
        atl_mem[slot + 0x1B] = 7;
        put32(atl_mem, slot + 0x00, 0);
        put32(atl_mem, slot + 0x04, 0);
        put32(atl_mem, slot + 0x08, 0);
        put32(atl_mem, slot + 0x0C, 0x00800000u);
        put32(atl_mem, slot + 0x10, 0x00800000u);
        put32(atl_mem, slot + 0x14, 0x00400000u);
        put16(atl_mem, slot + 0x20, 0x0200);
        atl_mem[slot + 0x24] = 0;
        atl_mem[slot + 0x25] = 0;
        atl_mem[slot + 0x58] = 0x12;
        atl_mem[slot + 0x59] = 0;
        put32(atl_mem, slot + 0x1E, 0);
        put32(atl_mem, slot + 0x22, 0);
        atl_mem[slot + 0x5F] = 0;
        atl_mem[slot + 0x60] = 5;
        atl_mem[A_MARB1 + 0x18] = 0;
        for (a = 0; a < 32; a++)
            atl_mem[R_E1C28 + a] = 0xFF;
        /* Gate-scan staging: the mask byte and the two
         * terminators keep the bitmap walk in bounds and
         * the heights small, so the scan keeps the slot.
         * Nothing else on this path reads these cells. */
        atl_mem[A_SIGHTB + 3] = 0xFF;
        atl_mem[0x0101] = 1;
        atl_mem[0x0002] = 1;
        sis_host_image = atl_mem;
        sis_158cc(1, &at);
        check(atl_mem[A_MARB0 + 0x5F] == 0x01, "d2 tick");
        /* THE REAL CELLS, which were $1350/$1352 for the publish pair
         * and $13B6/$13B8 for the quantized tiles - the old R_DISP of
         * $13A0 plus $16 and $18. The numbers are unchanged; only the
         * addresses the routines write have stopped being the
         * fixture's. */
        check(get16(atl_mem, R_G690) == 0x0080u, "d2 pub");
        check(get16(atl_mem, R_G692) == 0x0080u, "d2 puby");
        check(get16(atl_mem, R_G696) == 16, "d2 quant");
        check(get16(atl_mem, R_G698) == 16, "d2 quanty");
        /* The fill survives: the published tiles match
         * the staged cells, so no extent rebuild fires.
         * Running the model leaves 0xFFFFFFFF here; the
         * model output prints == 0 for this line. */
        check(get32(atl_mem, 0x1500) == 0xFFFFFFFFu, "d2 out");
        check(get32(atl_mem, 0x1520) == 0, "d2 out tail");
        check(get32(atl_mem, A_MARB0 + 0x1E) == 0x00880054u, "d2 hist");
        check(get16(atl_mem, A_MARB0 + 0x20) == 0x0054u, "d2 y");
        check(atl_mem[A_MARB0 + 0x1C] == 1, "d2 gate");
        check(get32(atl_mem, A_MARB0 + 0x08) == 0, "d2 vel");
        check(get32(atl_mem, A_MARB0 + 0x14) == 0x00400000u, "d2 z");
        check(atl_mem[A_MARB0 + 0x1A] == 0x20, "d2 mode");
    }
    {
        /* D2 flag-clear arm: without the invalidate the
         * tile words keep the staged zeroes. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        struct sis_158cc at;
        struct sis_respawn rsp;
        struct sis_sight sight;
        unsigned int a;
        uint32_t slot = A_MARB0;

        memset(atl_mem, 0, sizeof atl_mem);
        atl_mem[R_DIS] = 1;
        atl_rsp_init(&rsp);
        memset(&sight, 0, sizeof sight);
        sight.cornermask = A_SIGHTB;
        memset(&at, 0, sizeof at);
        sis_host_image = atl_mem;
        at.rsp = &rsp;
        at.sight = &sight;
        atl_scroll_stage(atl_mem);
        atl_mem[slot + 0x18] = 2;
        atl_mem[slot + 0x1A] = 0x20;
        atl_mem[slot + 0x1B] = 7;
        put32(atl_mem, slot + 0x00, 0);
        put32(atl_mem, slot + 0x04, 0);
        put32(atl_mem, slot + 0x08, 0);
        put32(atl_mem, slot + 0x0C, 0x00800000u);
        put32(atl_mem, slot + 0x10, 0x00800000u);
        put32(atl_mem, slot + 0x14, 0x00400000u);
        put16(atl_mem, slot + 0x20, 0x0200);
        atl_mem[slot + 0x24] = 0;
        atl_mem[slot + 0x25] = 0;
        atl_mem[slot + 0x58] = 0x12;
        atl_mem[slot + 0x59] = 0;
        put32(atl_mem, slot + 0x1E, 0);
        put32(atl_mem, slot + 0x22, 0);
        atl_mem[slot + 0x5F] = 0;
        atl_mem[slot + 0x60] = 5;
        atl_mem[A_MARB1 + 0x18] = 0;
        for (a = 0; a < 32; a++)
            atl_mem[R_E1C28 + a] = 0xFF;
        atl_mem[A_SIGHTB + 3] = 0xFF;
        atl_mem[0x0101] = 1;
        atl_mem[0x0002] = 1;
        sis_host_image = atl_mem;
        sis_158cc(0, &at);
        check(atl_mem[A_MARB0 + 0x5F] == 0x01, "d2f tick");
        check(get16(atl_mem, 0x1356) == 0, "d2f tile");
        check(get16(atl_mem, 0x1358) == 0, "d2f tile2");
        check(get32(atl_mem, A_MARB0 + 0x1E) == 0x00880054u, "d2f hist");
        check(get16(atl_mem, A_MARB0 + 0x20) == 0x0054u, "d2f y");
        check(atl_mem[A_MARB0 + 0x1C] == 1, "d2f gate");
    }
    {
        /* M0: unmatched chase keeps the mode, the mover
         * steers zero velocity, dampen leaves it alone. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        struct sis_mover mv;
        uint32_t slot = A_MARB0;

        memset(atl_mem, 0, sizeof atl_mem);
        atl_mem[R_DIS] = 1;
        atl_mv_init(&mv, atl_mem);
        atl_mover_stage(atl_mem);
        atl_mem[slot + 0x18] = 1;
        atl_mem[slot + 0x1B] = 9;
        atl_mem[slot + 0x1A] = 0x20;
        put16(atl_mem, slot + 0x0C, 0x0080);
        put16(atl_mem, slot + 0x10, 0x0080);
        put32(atl_mem, slot + 0x68, 0);
        put32(atl_mem, slot + 0x00, 0);
        put32(atl_mem, slot + 0x04, 0);
        put32(atl_mem, slot + 0x72, A_MOVETAB);
        atl_mem[A_MOVETAB] = 0;
        atl_mem[A_MOVETAB + 1] = 0;
        atl_mem[A_MOVETAB + 2] = 0xFF;
        sis_mover(atl_mem + slot, &mv);
        check(atl_mem[A_MARB0 + 0x1A] == 0x20, "m0 mode");
        check(get32(atl_mem, A_MARB0 + 0x00) == 0, "m0 vx");
        check(get32(atl_mem, A_MARB0 + 0x04) == 0, "m0 vy");
        check(get32(atl_mem, A_MARB0 + 0x6E) == 0, "m0 rec");
    }
    {
        /* M1: dampen clamps a hot velocity toward the
         * threshold. */
        /* THIS BLOCK'S OWN IMAGE, for the reason the spawn blocks
         * above give: sis_supflags reaches the display block through
         * SIS_AT now, and sis_158cc gets there by way of sis_121b8. A
         * stale base left by another block is what ASan caught - the
         * fixture's old H_DISP was $1000, one past the end of a 4KB
         * image. */
        static uint8_t atl_mem[ATL_MEMSZ];
        uint32_t slot = A_MARB0;

        memset(atl_mem, 0, sizeof atl_mem);
        atl_mem[R_DIS] = 1;
        atl_mover_stage(atl_mem);
        atl_mem[slot + 0x18] = 1;
        atl_mem[slot + 0x1A] = 0x20;
        atl_mem[slot + 0x1B] = 9;
        put32(atl_mem, slot + 0x00, 0x00400000u);
        put32(atl_mem, slot + 0x04, 0xFFC00000u);
        put32(atl_mem, slot + 0x68, 0);
        put32(atl_mem, slot + 0x72, A_MOVETAB);
        atl_mem[A_MOVETAB] = 0;
        atl_mem[A_MOVETAB + 1] = 0;
        atl_mem[A_MOVETAB + 2] = 0xFF;
        /* sis_dampen forms SIS_AT on every call now, for the identity
         * test, so the image base has to be bound even on a path that
         * dereferences nothing through it. */
        sis_host_image = atl_mem;
        sis_dampen((struct sis_rec_head *)(atl_mem + slot));
        check(get32(atl_mem, A_MARB0 + 0x00) == 0x00050000u, "m1 vx");
        check(get32(atl_mem, A_MARB0 + 0x04) == 0xFFFB0000u, "m1 vy");
    }

    /* $253EC's structural half, the same ground diff_253ec pins on
     * the board: the gate, the five skipping modes, both inclusive
     * clamps with their direction flips, the odd-only tick, and the
     * mode bound. */
    {
        /* Its own image. The block above has an `atl_mem` too and
         * this is NOT that one - both are block-scoped statics in
         * sibling blocks, so they are independent arrays that happen
         * to share a name. */
        static uint8_t atl_mem[0x1000];
        const uint32_t s = 0x800u;
        struct sis_253ec_calls dcalls;
        struct sis_253ec dctx;
        unsigned int k;
        static const int skipmodes[5] = {2, 4, 10, 11, 7};

        memset(atl_mem, 0, sizeof atl_mem);
        memset(&dcalls, 0, sizeof dcalls);
        /* ARMED HERE AND NOT INHERITED: the block above has an
         * `atl_mem` of its own and left the base pointing at that one,
         * which is a different array with the same name. */
        sis_host_image = atl_mem;
        dctx.calls = &dcalls;

        /* A clear gate skips the oscillator whole. */
        memset(atl_mem + s, 0, 0x100);
        atl_mem[s + 0xD8u] = 0;
        atl_mem[s + 0x68u] = 0xF6u;
        atl_mem[s + 0x69u] = 1;
        sis_253ec(s, &dctx);
        check(atl_mem[s + 0x68u] == 0xF6u, "d0 a clear gate holds the acc");

        /* And so does each of the five modes, individually. */
        for (k = 0; k < 5u; k++) {
            memset(atl_mem + s, 0, 0x100);
            atl_mem[s + 0xD8u] = 1;
            atl_mem[s + 0x1Au] = (uint8_t)skipmodes[k];
            atl_mem[s + 0x68u] = 0xF6u;
            atl_mem[s + 0x69u] = 1;
            sis_253ec(s, &dctx);
            check(atl_mem[s + 0x68u] == 0xF6u, "d1 a skipping mode holds it");
        }

        /* Mid-band it steps; 2 is under the clamp and 3 trips it. */
        memset(atl_mem + s, 0, 0x100);
        atl_mem[s + 0xD8u] = 1;
        atl_mem[s + 0x68u] = 0xF6u;
        atl_mem[s + 0x69u] = 1;
        sis_253ec(s, &dctx);
        check(atl_mem[s + 0x68u] == 0xF7u, "d2 the acc steps by the dir");
        check(atl_mem[s + 0x69u] == 1u, "d2 and the dir holds mid-band");

        memset(atl_mem + s, 0, 0x100);
        atl_mem[s + 0xD8u] = 1;
        atl_mem[s + 0x68u] = 2;
        atl_mem[s + 0x69u] = 1;
        sis_253ec(s, &dctx);
        check(atl_mem[s + 0x68u] == 2u, "d3 past 2 is forced back to 2");
        check(atl_mem[s + 0x69u] == 0xFFu, "d3 and flips the dir");

        memset(atl_mem + s, 0, 0x100);
        atl_mem[s + 0xD8u] = 1;
        atl_mem[s + 0x68u] = 0xEAu;
        atl_mem[s + 0x69u] = 0xFFu;
        sis_253ec(s, &dctx);
        check(atl_mem[s + 0x68u] == 0xEAu, "d4 past -22 is forced back");
        check(atl_mem[s + 0x69u] == 1u, "d4 and flips the dir");

        /* The tick, and the one path that clears the gate. */
        memset(atl_mem + s, 0, 0x100);
        atl_mem[s + 0xD8u] = 1;
        atl_mem[s + 0x68u] = 0xF6u;
        atl_mem[s + 0x69u] = 1;
        atl_mem[s + 0x70u] = 0x28u;
        sis_253ec(s, &dctx);
        check(atl_mem[s + 0x70u] == 0xFFu, "d5 a tick past 40 becomes -1");
        check(atl_mem[s + 0xD8u] == 0u, "d5 and clears the gate");

        /* The bound: 11 witnesses an arm, 12 does not. */
        memset(atl_mem + s, 0, 0x100);
        atl_mem[s + 0x1Au] = 11;
        dcalls.n = 0;
        sis_253ec(s, &dctx);
        /* cppcheck cannot see sis_253ec across the translation unit,
         * so it propagates the zero above and calls both of these
         * conditions known. The witness is exactly what is being
         * tested. */
        /* cppcheck-suppress knownConditionTrueFalse */
        check(dcalls.n == 1u && dcalls.arm == 11u, "d6 mode 11 dispatches");
        memset(atl_mem + s, 0, 0x100);
        atl_mem[s + 0x1Au] = 12;
        dcalls.n = 0;
        sis_253ec(s, &dctx);
        /* cppcheck-suppress knownConditionTrueFalse */
        check(dcalls.n == 0u, "d6 and 12 returns without one");

        /* Arm 0's fork, the same ground diff_253ec's a0 through a3
         * pin. `chase` and `shell` stay null so the common path is
         * visible as two declines rather than running two whole
         * sub-trees; the transition takes neither. */
        {
            unsigned int v;
            static const int ok58[3] = {0, 53, 52};
            static const int no58[3] = {51, 54, 1};

            for (v = 0; v < 3u; v++) {
                memset(atl_mem + s, 0, 0x100);
                atl_mem[s + 0xCBu] = 1;
                atl_mem[s + 0x58u] = (uint8_t)ok58[v];
                dctx.snd_dis = 0x900u;
                dctx.snd_latch = 0x910u;
                dctx.chase = NULL;
                dctx.shell = NULL;
                sis_253ec(s, &dctx);
                check(atl_mem[s + 0x1Au] == 8u, "a0 transition to mode 8");
                check(atl_mem[s + 0x56u] == 9u, "a0 stamps +$56");
                check(atl_mem[s + 0x57u] == 10u, "a0 stamps +$57");
                check(atl_mem[s + 0xCBu] == 0u, "a0 is one-shot");
                check(get32(atl_mem, s + 0xCCu) == 0x216AAu, "a0 parks CC");
                check(atl_mem[s + 0xD1u] == 1u, "a0 raises +$D1");
            }

            /* Every other +$58 falls to the common path, which leaves
             * the mode alone and declines both calls. */
            for (v = 0; v < 3u; v++) {
                memset(atl_mem + s, 0, 0x100);
                atl_mem[s + 0xCBu] = 1;
                atl_mem[s + 0x58u] = (uint8_t)no58[v];
                dcalls.chase_declined = 0;
                dcalls.shell_declined = 0;
                sis_253ec(s, &dctx);
                check(atl_mem[s + 0x1Au] == 0u, "a2 common path holds mode");
                check(atl_mem[s + 0xCBu] == 1u, "a2 and leaves the flag");
                /* cppcheck-suppress knownConditionTrueFalse */
                check(dcalls.chase_declined == 1u, "a2 declines the chase");
                /* cppcheck-suppress knownConditionTrueFalse */
                check(dcalls.shell_declined == 1u, "a2 declines the shell");
            }

            /* And the other two guards, each alone. */
            memset(atl_mem + s, 0, 0x100);
            atl_mem[s + 0xCBu] = 0;
            sis_253ec(s, &dctx);
            check(atl_mem[s + 0x1Au] == 0u, "a3 a clear +$CB forks common");
            memset(atl_mem + s, 0, 0x100);
            atl_mem[s + 0xCBu] = 1;
            atl_mem[s + 0x36u] = 1;
            sis_253ec(s, &dctx);
            check(atl_mem[s + 0x1Au] == 0u, "a3 and a non-zero +$36 too");
        }
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all slots tests pass\n");
    return 0;
}
