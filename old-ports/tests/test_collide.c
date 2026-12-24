/* Host tests for src/collide.c: the $29CCE worker leaves,
 * the $1BC88 slot swap, and the $1CD00 plane projection.
 * Fixture layout matches tests/models/collide_model.py; every
 * expected value below is a model vector from that file,
 * except the spawn-4 arm, which the dispatcher slice
 * covers.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "memmap.h"
#include "rand.h"   /* sis_rand, since this file's sis_randb is gone */
#include "records.h"   /* the record layouts the fixtures stage */
#include "collide.h"

#define SLOT 0x0100u
/* $29CCE takes the marble record now, not its address, so the fixture
 * hands it the record that sits at SLOT. */
#define MARBLE ((struct sis_marble_rec *)SIS_AT(SLOT))
/* THE PLAYER SLOT BASE AT ITS REAL ADDRESS. This was $0800, and
 * sis_killslot's grant arm walks $400018 for $400396 records as
 * instruction literals now, so a fixture base tested nothing about
 * which array $15BD0 sweeps - seven assertions failed the moment the
 * context went, which is the fixture admitting it had been staging
 * beside the routine rather than under it.
 *
 * TWO SLOTS IS THE WHOLE SPAN: only BASE0 and BASE0 + 0xE2 are
 * staged, so this reaches $4001FC and stays clear of $400394, which
 * is the first real cell above it. A third slot would alias the level
 * word. boardrespawn.c wires `.base0 = 0x400018` and has all along. */
#define BASE0 SIS_SLOTS_ADDR
/* The record at the real slot base, for the one case that drives
 * $29CCE there rather than at SLOT. */
#define MARBLE0 ((struct sis_marble_rec *)SIS_AT(BASE0))
/* sis_rprox sweeps the marble records too, at their real base; this
 * was $1800. */
#define R2B SIS_MARBREC_ADDR
/* THE REAL ADDRESSES, because the routines now reach them absolutely.
 * These seven were fixture offsets - $1300 through $1514 - handed to
 * struct sis_rsp_fwd, which is collapsed. The staging code below is
 * unchanged and still writes through these names; only where they
 * point has moved, onto the cells src/collide.c reads. The image here is
 * four megabytes, so it spans all of them. */
#define AC6T SIS_PROXRECS_ADDR
#define AD6T SIS_PROXVEL_ADDR
#define C5ET SIS_PLANETAB_ADDR
#define G684 (SIS_SAVE_X_ADDR)
#define G688 (SIS_SAVE_Y_ADDR)
#define G68C (SIS_SAVE_GND_ADDR)
/* AND THE PUBLISHED TRIPLE, three fields along the same block. These
 * were $150C, $150E and $1510 and came in through struct sis_respawn's
 * g690/g692/g694; $1BC8A..$1BC96 read $400690, $400692 and $400694 as
 * absolutes, which are outer +$26, +$28 and +$2A. */
#define G690 (SIS_PUB_X_ADDR)
#define G692 (SIS_PUB_Y_ADDR)
#define G694 (SIS_NORM_ADDR)
/* AND THE TILE PAIR, for the same reason. These were one cell at
 * $1512 aliased by both g696 and g698 - a tell that the fixture never
 * meant them as distinct. sis_rbab2 and the quantize behind it write
 * $400696 and $400698 absolutely, so the readers have to be there. */
#define G696 (SIS_TILE_X_ADDR)
#define G698 (SIS_TILE_Y_ADDR)
#define CNT394 SIS_LEVEL_ADDR
/* THE REAL SOUND PAIR. sis_diesound takes no arguments now and reaches
 * these absolutely, so a fixture latch at $151A would be written by
 * the sis_sound calls that still take an address and NOT by the death
 * jingle - two latches in one test, which is how "d4 latch" first
 * failed. Both point at the cells the routines use. */
#define LATCH SIS_SND_LATCH_ADDR
#define DISQ SIS_SND_DISABLE_ADDR
/* The slot count at its real address, for the same reason as BASE0:
 * $15BD0 reads $400396 as an absolute. It sits two bytes above
 * SIS_LEVEL_ADDR and nothing else here stages it. */
#define CNT396 SIS_NSLOTS_ADDR
/* THE REAL QUEUE AND ENTRY TABLE: sis_unqueue dropped `mem`, `q` and
 * `t1`, which $18F52 and $18F70 load as immediates. ENT stays low - the
 * table holds pointers. */
#define QTAB SIS_DLIST_ADDR
#define T1TAB SIS_IDMAP_ADDR
/* THE REAL CELLS. sis_award dropped `mem` and its three address
 * arguments - the two tables are $285B0's own immediates and the flag
 * is sis_accum's - so staging at $1560/$1580/$15A0 would test nothing
 * about which addresses the routine reaches. All three sit below
 * sis_h97e, so MEMSZ already spans them. The `.t2`, `.t3` and
 * `.accflag` fields that carried them here are dead. */
#define T2TAB SIS_AWARDDELTA_ADDR
#define T3TAB SIS_AWARDLONG_ADDR
#define CNT39C SIS_SCORE_REQUEST_ADDR
#define FDE 0x15C0u
#define TAB 0x0600u
#define ENT 0x0700u
/* THE 25 DRIVE RECORDS AT THEIR REAL BASE. This was $0A00; $29CCE
 * holds `&DAT_00400a9c` and strides by $56, which is the base of
 * sis_cells and sizeof(struct sis_drive_rec). The fixture stages
 * record 0 only; the other 24 are zero in a fresh() image. */
#define RCT SIS_DRIVEREC_ADDR
/* THE TWO SCRIPT POINTERS ARE THE ROM'S OWN IMMEDIATES, not fixture
 * addresses: $29CCE plants `#$0001DB80` into the drive record's +$36
 * and `#$00020FAA` into the slot's +$5A. These were $0C00 and $0C40,
 * and the d4/d9 assertions below move with them. */
#define SCRX 0x0001DB80u
#define SCR0C 0x00020FAAu
#define ENT2 0x0C80u
/* sis_extab_t1, the four type-1 target pointers $29CCE reaches as
 * `&DAT_0001eff6`. This was $0D00. */
#define EFF SIS_EXTAB_T1_ADDR
#define TABY 0x0E00u
/* sis_rprox's own count and witness cell; these were $0E20/$0E24. */
#define NSL SIS_NSLOTS_ADDR
#define IDX SIS_PROX_IDX_ADDR
/* THE REAL RNG STATE. This was $0E28; $13A98 reads and writes $4003A6
 * absolutely, so both $1881C and $29CCE reach it there. */
#define RST SIS_RNG_ADDR
/* The two reflect flags at their real addresses, named this commit. */
#define F666 SIS_BOUNCE_X_ADDR
#define F668 SIS_BOUNCE_Y_ADDR
#define A5P 0x0E60u
#define A1P 0x0E70u
#define TABM 0x0E80u
/* And the four type-4 records inside sis_cells at +$866; this was
 * $0E40. */
#define R3B (SIS_ACTORREC_ADDR)
/* THE REAL BLOCK, because sis_tilt reads the support words absolutely
 * now instead of taking a base. Leaving this at 0x1000 would give the
 * fixture TWO display blocks - the contexts' and the tilt's - and a
 * later row staging a support flag here would silently not reach the
 * tilt at all. Nothing staged at DISP moves: the only cells this file
 * writes through it are +$2C and +$2E, which sis_tilt never reads, so
 * no vector changes. It does NOT settle the publish family's base,
 * which memmap.py records as this plus $16 and leaves alone: as
 * before, every family here counts from one base. */
#define DISP SIS_SUPMASK_ADDR
/* RSTATE AND CNT394 ARE ONE CELL, and this fixture had them as two.
 * boardrespawn.c wires `.state = 0x400394` with the citation $262E4,
 * which is the same level word CNT394 already names - so staging
 * CNT394 and reading RSTATE reached different addresses, and a case
 * that set the level did not move the respawn table index at all.
 * f6 caught it the moment sis_rfind started reading the real cell. */
#define RSTATE SIS_LEVEL_ADDR
/* THE REAL HEIGHT WORD, which it always was on the board: board.c
 * wires B_H97E to $40097E for the respawn context too. It was a
 * host-local $10C4, and that cost nothing while every reader took it
 * as a field - but sis_textpos reads it from the map now, so the pack
 * in "s6p pack" read zero from $40097E while the vector staged $0300
 * at $10C4. One address serves both readers again. */
#define H97E SIS_H97E_ADDR
/* THE RESPAWN SEARCH'S OWN CELLS, named this commit. $262B2 and
 * $2637A reach the table and all three result cells as absolutes.
 * These were $10C8 through $10D4. */
#define TABE SIS_RESPAWNTAB_ADDR
#define G462 SIS_RESPAWN_X_ADDR
#define G466 SIS_RESPAWN_Y_ADDR
#define G472 SIS_RESPAWN_ATTR_ADDR
/* THE $1CC62 CLOSURE'S CELLS, REAL NOW. sis_rground stopped taking a
 * context, so these five staged at $10D6..$10E4 were read by nothing:
 * the routine reads pub.slope, the four height words inside sis_cells
 * and pub.sub_x as absolutes. Twelve assertions in this file went red
 * the moment the context went, which is the fixture saying it had
 * been staging beside the routine. */
#define G6A2 (SIS_SLOPE_ADDR)
#define G6A4 0x10D8u
#define G6A6 0x10DAu
#define C38 (SIS_HEIGHTGRID_ADDR + 0x10u) /* $401C38 */
#define C42 (SIS_HEIGHTGRID_ADDR + 0x18u + 2u) /* $401C42 */
#define C36 (SIS_HEIGHTGRID_ADDR + 0x8u + 6u) /* $401C36 */
#define C2C (SIS_HEIGHTGRID_ADDR + 4u) /* $401C2C */
#define M69E (SIS_SUB_X_ADDR)
#define D3F4 0x10E8u
#define D3FC 0x10F0u
/* THE REAL ROW RECORDS AND THE REAL GATE BYTES. These were $1900,
 * $1D40, $1D42 and $1D43. $1881C holds $401650 as a flat literal and
 * strides by $10 - SIS_DRIVEREC_ADDR + $BB4, where memmap.py puts the
 * row records - and reads the gate from sis_ram_760 and the two tile
 * bytes from the LOW halves of the display block's tile_x and tile_y
 * words. The fixture stages ONE record (`n1881` was 1); the port
 * walks $24, and the other $23 are zero in a fresh() image, so their
 * +$2 timer fails the -1 test and they are skipped. */
#define TAB1881 (SIS_ROWREC_ADDR)
#define EN760 SIS_RAM_760_ADDR
#define G697 (SIS_TILE_X_ADDR + 1u)
#define G699 (SIS_TILE_Y_ADDR + 1u)
/* THE REAL TYPE-$0E RECORDS. This was $1B40, a fixture address, and
 * $175C8 holds $401482 as a flat literal - which is SIS_DRIVEREC_ADDR +
 * $9E6, the seven $42-stride records that sit after the four Marble
 * Munchers inside the cell block. Only ONE record is staged here
 * (`n175c` was 1), so the span is $42 and nothing beyond it moves. */
#define TAB175C (SIS_ACIDREC_ADDR)
/* THE REAL CURVE: sis_velfold reads $1EEF8 as its own immediate at
 * $25EE4 and $25EF6, so a fixture table at $1D10 would be read by
 * nothing. The image spans it - it is ROM, below the staged RAM. */
#define EEF8 SIS_RESCALE_CURVE_ADDR
/* THE REAL GROUND-DELTA PAIR, which $25DF6 reads and writes back as
 * absolutes. These were $1D36 and $1D38; $4006A4 and $4006A6 are the
 * display block's gdelta_0 and gdelta_1. sis_rground writes the same
 * two cells through struct sis_respawn's g6a4/g6a6, so the fixture is
 * now staging where BOTH readers look. */
#define GA4 (SIS_GDELTA_0_ADDR)
#define GA6 (SIS_GDELTA_1_ADDR)
#define SCR062 0x1D34u
#define W69A 0x1D44u
#define W69C 0x1D46u
#define STATE390 0x1D48u
#define BA3BA 0x1D4Au
/* sis_hudrec, which $1B2C8 and the HUD pack both reach
 * absolutely. This was $1D50, `spn.ext.w098c` - and d->hud98c
 * named the same cell a second time. */
#define HUD SIS_HUDREC_ADDR
#define TEXTAB 0x1D60u
#define EXTC 0x1D70u
/* CATREC stood here, struct sis_caught's `.rec`, the third and last of
 * these: the ROM's $14EE8 is `movea.l #0x401302,A3`. */
/* SNTREC stood here: struct sis_snatch's `.rec`, and the one thing it
 * ever proved was that the shell could point the snatch scan somewhere
 * the ROM's own `movea.l #0x401890,A3` never would. */
/* HOLREC stood here: struct sis_holes's `.rec`, and the same story as
 * SNTREC above - the ROM's own `movea.l #0x4019f8,A3` never asks. */
#define ATTRC 0x1DACu
#define SUPT0 0x1DB0u
/* The shell's view of the same two cells: one pair, not two. The
 * fixture had $0E30/$0E32 for the leaf and $1E90/$1E92 for the shell,
 * which is exactly the sort of split a context makes possible and a
 * named cell does not. */
#define W666 SIS_BOUNCE_X_ADDR
#define W668 SIS_BOUNCE_Y_ADDR
/* sis_dlist, its computed bound and sis_idmap, where $18E7C,
 * $18EA4 and $18EB8 reach them. These were $1E10, $1E10+10 and $1E50. */
#define SCRQ SIS_DLIST_ADDR
#define SSCR 0x1E20u
/* sis_olist, where $18E82 reads it. This was $1E30, `spn.spawn`. */
#define SSPN SIS_OLIST_ADDR
#define SSEND 0x1E40u
#define SBTB SIS_IDMAP_ADDR
#define SFLAG 0x1E60u
#define STIMER 0x1E62u
#define SLVL 0x1E64u
#define SRSTAB 0x1E70u

/* Spans the display block at $40066A AND the height word at $40097E:
 * four megabytes of calloc, demand-paged, with the low region this
 * file actually stages still in the first few KB. The redzones the
 * note below wants are still there, at the ends.
 *
 * IT USED TO STOP AT $40076A, which covered the two position words
 * $18A1E writes and not the height word it reads. sis_textpos takes
 * no context now and reads all three from the map, so the shorter
 * span met an ASan redzone inside sis_121b8's text branch rather than
 * returning a wrong answer - which is exactly what the heap image is
 * here for.
 *
 * AND IT STOPPED AT $40099E FOR THE SAME REASON ONE ROUTINE LATER.
 * LATCH became the real SIS_SND_LATCH_ADDR when sis_diesound dropped
 * its four arguments, and $401C48 sits $12AA past sis_h97e, so every
 * `mem[LATCH]` in this file wrote off the end. The suite still
 * passed - the writes landed in calloc slack - and it was
 * clang-analyzer's ArrayBound, not a test, that said so. The bound
 * is now the highest cell the file stages, not the highest cell it
 * staged when the bound was last touched. */
#define MEMSZ (SIS_SND_LATCH_ADDR + 0x20u)

/* Heap image: an out-of-range offset meets an ASan redzone and
 * aborts instead of landing in .bss padding. calloc keeps the
 * old zeroed-array start state. */
static uint8_t *mem;
static int failures = 0;

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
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

/* The record at a slot, typed. sis_shell_step takes the shared head
 * rather than an offset, so every vector below hands it one of these
 * instead of spelling the cast eleven times. */
static struct sis_rec_head *head_at(uint32_t slot)
{
    return (struct sis_rec_head *)(void *)SIS_AT(slot);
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

static void fresh(void)
{
    memset(mem, 0, MEMSZ);
    mem[LATCH] = 0xFF;
}

/* sis_pairswap TAKES A RECORD NOW, and these six cases stage theirs by
 * offset, so this is where the offset becomes the pointer. Keeping
 * the conversion in one place rather than six casts is deliberate:
 * the record kind is the table's business, not each case's.
 *
 * `rsp` RATHER THAN THE WHOLE SHELL, because the two arguments past
 * the record are sis_rspawn's. See collide.h. */
static int bc88_at(uint8_t *img, uint32_t off, const struct sis_rsp_fwd *t)
{
    return sis_pairswap((struct sis_marble_rec *)(img + off), t->rsp);
}

/* $1CD00 by offsets, the same way: the record, the drive record the
 * caller's walk is on, and the plane-group index. */
static int cd00_at(uint8_t *img, uint32_t off, uint32_t drv_off,
                   uint32_t idx, const struct sis_rsp_fwd *t)
{
    return sis_planehit((struct sis_marble_rec *)(img + off),
                    (const struct sis_rec_head *)(img + drv_off), idx,
                    t->rsp);
}

/* Same shape for $175C8: the record by offset, and the two
 * pass-through arguments sis_rspawn still wants. */
static int w175c8_at(uint8_t *img, uint32_t off,
                     const struct sis_shell *d)
{
    return sis_acidhit((struct sis_marble_rec *)(img + off),
                     d->t.rsp);
}

/* THE RESPAWN THE FORWARD POINTS AT. struct sis_rsp_fwd carries a
 * pointer now rather than a copy - see collide.h for why ROM3 needed
 * that - so the fixture needs somewhere for it to point. One object
 * serves every staging path here: base_29cce chains through
 * base_collide on the same `d->t`, and poke_29core stages the shell's
 * w29 copy from the same defines, which is what `d->w29.t = d->t` in
 * test_slots.c says outright. A `memset(d, 0, sizeof *d)` no longer
 * clears these fields, so base_collide clears them itself. */
static struct sis_respawn fx_rsp;
/* The shell's sight closure, which is a POINTER now. */
static struct sis_sight fx_sgt;

static void base_collide(struct sis_rsp_fwd *t)
{
    /* THE ORDER MATTERS NOW. `memset(t, ...)` clears the forward, so
     * the pointer has to be planted AFTER it - setting it first and
     * then zeroing the struct is what made every one of these cases
     * hand sis_rspawn a NULL. */
    memset(t, 0, sizeof *t);
    memset(&fx_rsp, 0, sizeof fx_rsp);
    t->rsp = &fx_rsp;
    fx_rsp.base0 = BASE0;
    fx_rsp.g690 = G690;
    fx_rsp.g692 = G692;
    fx_rsp.g694 = G694;
    fx_rsp.g696 = G696;
    fx_rsp.g698 = G698;
    fx_rsp.dis = DISQ;
    fx_rsp.latch = LATCH;
    /* No kill staging: struct sis_kill is gone. See slots.h. */
    fx_rsp.anim0 = FDE;
    /* THE SEVEN CELLS ARE GONE FROM struct sis_rsp_fwd and the routines
     * reach them absolutely. They were staged at $1300 through $1514
     * here and nothing wrote data at any of them, so this handed over
     * seven pointers into untouched memory. */
}

/* $29CCE fixture: the collide tables plus the dispatcher
 * cells. The rsetup chain reads zeroed tables, so the
 * spawn arms land on the early return with g462/466
 * clear. */
static void base_29cce(struct sis_proxwalk *d)
{
    memset(d, 0, sizeof *d);
    base_collide(&d->t);
    fx_rsp.nslots = NSL;
    fx_rsp.state = RSTATE;
    fx_rsp.h97e = H97E;
    fx_rsp.g462 = G462;
    fx_rsp.g466 = G466;
    fx_rsp.g472 = G472;
    fx_rsp.req.state = RSTATE;
    /* EIGHT FIELDS LEFT struct sis_proxwalk AT ONCE and the names below
     * now resolve to the addresses the routine actually reaches, so
     * the staging code is unchanged. `nrec` was 1 and the port walks
     * 25; the other 24 are dead in a fresh() image. */
}

static void poke_29base(void)
{
    unsigned int lv;

    /* ALL SIX LEVEL SLOTS, not just index 0. The table is indexed by
     * the level word times four, and this used to stage only the
     * first pointer - which was invisible while RSTATE and CNT394
     * were separate cells, because the index was always zero. The
     * board has six real lists; this fixture has one and points every
     * level at it, so a case is free to set whatever level it needs. */
    for (lv = 0; lv < 6u; lv++)
        put32(mem, TABE + lv * 4u, TABY);
    mem[TABY] = 0xFF;
    mem[SCRX] = 0x00;
    mem[SCRX + 1] = 0xFF;
}

/* $121B8 fixture: the collide tables plus the leaf cells.
 * Counts stay short while the live game passes the ROM
 * counts. */
static void base_shell(struct sis_shell *d)
{
    memset(d, 0, sizeof *d);
    base_collide(&d->t);
    /* THE SHELL'S OWN FORWARD, and it has to be set here rather than
     * only in poke_29core. sis_121b8 passes &d->w29 to sis_proxwalk on
     * every path; while the forward held a struct BY VALUE the memset
     * above left it a block of zeros, which read as address 0 and
     * went unnoticed. As a pointer the same zero is a NULL deref, and
     * UBSan said so from sis_rspawn. Pointing it at the staged object
     * is also closer to the board than zeros ever were. */
    d->w29.t.rsp = &fx_rsp;
    fx_rsp.nslots = NSL;
    fx_rsp.state = RSTATE;
    fx_rsp.h97e = H97E;
    fx_rsp.g462 = G462;
    fx_rsp.g466 = G466;
    fx_rsp.g472 = G472;
    /* `en760`, `g697`, `g699`, `tab1881` and `n1881` went with
     * sis_gatehit's context - all five are the routine's own
     * absolutes. The names above now resolve to those addresses, so
     * the staging below is unchanged. */
    /* `tab175c` and `n175c` went with sis_acidhit's context: the base is
     * the routine's own literal and the count is its trip count. The
     * fixture staged n175c = 1 and stages only record 0; the other six
     * are zero in a fresh() image, so the +$18 test skips them. */
    /* No eef8 staging: the field is gone with sis_velfold's context. */
    /* `randst`, `g6a4` and `g6a6` WERE STAGED HERE AND READ BY NOBODY.
     * All three are gone from struct sis_shell, along with seven more
     * that had no reader anywhere: these lines wrote fixture addresses
     * into members no code in src or tests ever consulted. */
}

/* Mirror the leaf core into the shell record walk:
 * the dispatcher reads the same cells through w29. */
static void poke_29core(struct sis_shell *d)
{
    d->w29.t.rsp = &fx_rsp;
    fx_rsp.base0 = BASE0;
    fx_rsp.dis = DISQ;
    fx_rsp.latch = LATCH;
    fx_rsp.g462 = G462;
    fx_rsp.g466 = G466;
    fx_rsp.g472 = G472;
    fx_rsp.g690 = G690;
    fx_rsp.g692 = G692;
    fx_rsp.g694 = G694;
    fx_rsp.g696 = G696;
    fx_rsp.g698 = G698;
    fx_rsp.h97e = H97E;
    fx_rsp.state = RSTATE;
    fx_rsp.nslots = NSL;
    /* No kill staging: struct sis_kill is gone. See slots.h. */
    fx_rsp.req.state = RSTATE;
    fx_rsp.req.flags = SFLAG;
    fx_rsp.req.timer = STIMER;
    fx_rsp.req.rec = RCT;
    fx_rsp.req.rstab = SRSTAB;
    /* No collide cells: see collide_init above. */
    memset(&d->w29.script, 0, sizeof d->w29.script);
    /* Same eight fields gone here. `nrec = 0` switched the walk off
     * for the shell cases; it is a trip count now and the 25 records
     * at the base of sis_cells are dead in this image, so the +$18
     * test skips every one. */
}

/* $121B8 shell fixture: the leaf tables above plus the
 * 29CCE walk, the shell cells, and the sibling tables.
 * Counts stay short while the live game passes the ROM
 * counts. The scan tables stay unread: every vector
 * holds the 394 gate shut. */
static void base_shell_walk(struct sis_shell *d)
{
    base_shell(d);
    poke_29core(d);
    /* `n1881 = 0` and `n175c = 0` stood here, which switched both
     * sweeps OFF for the shell cases. The counts are the routines'
     * own trip counts now and cannot be zeroed from outside; both
     * sweeps still do nothing here, but for the reason the BOARD has
     * - sis_gatehit wants level 3 and a non-zero sis_ram_760, sis_acidhit
     * wants level 2 or 5, and the shell cases set neither. */
    /* `g69a`, `g69c`, `state390`, `ba3ba` and `hud98c` STOOD HERE and
     * went with the members. FOUR OF THE FIVE MOVED THE WRITES: W69A,
     * W69C, STATE390 and BA3BA are fixture scratch at $1D44..$1D4A,
     * and the shell now reaches $40069A, $40069C, $400390 and $4003BA.
     * HUD was already SIS_HUDREC_ADDR, so that one is where it was.
     * The vectors that assert on the four were repointed with this
     * change; a vector left watching $1D44 would pass on a cell the
     * port no longer writes. */
    /* No `cat`: struct sis_caught is gone, six fields, every one of
     * them a cell $14E92 reaches absolutely. Its `.disp` was the worst
     * of the three - the fixture pointed it at a block base, where the
     * ROM's own reads count from save_x. */
    /* No `snt`: sis_snatch takes the player record and reaches its own
     * cells, so `struct sis_snatch` is gone. Nothing but this staging
     * ever filled it - no board_* path wrote a member - so the nine
     * values here were the only ones the port had seen, which is why
     * the addresses in slots.c come from the disassembly instead. */
    /* No `foe`: sis_121b8's copy of struct sis_foe had no reader in
     * w121b8.c at all, so zeroing it and setting `mem` moved nothing. */
    /* No `hol`: struct sis_holes is gone for the same reason - six
     * fields, every one of them a constant $19D94 loads itself. */
    memset(&d->txt, 0, sizeof d->txt);
    d->txt.state = RSTATE;
    d->txt.s696 = G696;
    d->txt.s698 = G698;
    /* THE SAME CELLS THE SHELL WRITES, which is the point: the shell
     * stamps sis_prev_tile_x and sis_prev_tile_y and sis_text reads
     * them back. While these two were fixture scratch they agreed with
     * the shell's own staging; now that the shell reaches the map, a
     * scratch address here would have sis_text reading a cell nothing
     * had written. */
    d->txt.s69a = SIS_PREV_TILE_X_ADDR;
    d->txt.s69c = SIS_PREV_TILE_Y_ADDR;
    d->txt.attr = ATTRC;
    d->txt.tab = TEXTAB;
    d->txt.req.state = RSTATE;
    /* No tpos staging: sis_textpos reads its three cells from the map
     * now, so there is no context member left to fill. */
    /* NO KILL STAGING AT ALL: struct sis_kill is gone. `.clear` and
     * `.grant` left it first - they are arguments, which is what
     * $12294 and $126DE always pushed, and this fixture set both to 1
     * and was RIGHT: the board wired neither, so on the board the
     * shell's kill did neither. `.q`, `.t1`, `.accflag`, `.t2` and
     * `.t3` left with sis_unqueue and sis_award, and `.cnt` and
     * `.base` last, when sis_killslot reached $400396 and $400018 -
     * which is where $15BD0 reads them, as literals. The CNT396 and
     * BASE0 the fixture put in those two fields were the right cells
     * all along, which is why nothing moves here. */
    /* d->ori went with sis_orient's context: the routine reads its
     * tables and the level word out of the map now. */
    /* A POINTER NOW, so the fixture points it at its own zeroed sight
     * rather than memsetting an embedded copy. See collide.h. */
    memset(&fx_sgt, 0, sizeof fx_sgt);
    d->sgt = &fx_sgt;
    memset(&fx_rsp.req, 0, sizeof fx_rsp.req);
    fx_rsp.req.state = RSTATE;
    fx_rsp.req.flags = SFLAG;
    fx_rsp.req.timer = STIMER;
    fx_rsp.req.rec = RCT;
    fx_rsp.req.rstab = SRSTAB;
}

/* Miss-table poke for the gated $1CD00 calls: one live
 * box with out-of-window bounds and one extent-set
 * terminator, so the call walks off with no writes. */
static void poke_29miss(uint32_t flag)
{
    unsigned int i;
    static const uint8_t lo[] = {16, 24, 16, 24, 16, 24, 0, 0, 0};
    static const uint8_t hi[] = {16, 24, 16, 24, 16, 24};

    put32(mem, C5ET + (flag & 0xFFu) * 4u, TABM);
    put16(mem, TABM, 0x100);
    put16(mem, TABM + 2, 0x100);
    put16(mem, TABM + 4, 0x100);
    for (i = 0; i < 9; i++)
        mem[TABM + 6u + i] = lo[i];
    put16(mem, TABM + 0x10, 0x900);
    put16(mem, TABM + 0x12, 0x100);
    put16(mem, TABM + 0x14, 0x100);
    for (i = 0; i < 6; i++)
        mem[TABM + 0x16u + i] = hi[i];
}

/* C0: $2648C publish. */
static void v_c0(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    put32(mem, G684, 0x11111111u);
    put32(mem, G688, 0x22222222u);
    put32(mem, G68C, 0x33333333u);
    /* The three longs are the routine's own reads now, not the
     * caller's arguments, so staging them above is the whole of the
     * input and the call takes the record. */
    sis_republish((struct sis_rec_head *)(mem + SLOT));
    check(get32(mem, SLOT + 0x0C) == 0x11111111u, "c0 x");
    check(get32(mem, SLOT + 0x10) == 0x22222222u, "c0 y");
    check(get32(mem, SLOT + 0x14) == 0x33333333u, "c0 z");
}

/* A0: INT32_MIN wraps; the rest is covered in test_slots. */
static void v_a0(void)
{
    check(sis_abs32((int32_t)0x80000000) == (int32_t)0x80000000,
          "a0 min");
}

/* R0: $13A98 bounded RNG. These vectors were written against
 * sis_randb, this file's own port of $13A98, and they now run against
 * sis_rand - the single surviving port, which took sis_randb's two
 * faithful corners with it. The expectations are unchanged, which is
 * the point: if the merge had altered either corner, these would say
 * so. */
static void rcheck(uint16_t n, uint16_t seed, uint16_t want_r,
                   uint16_t want_s, const char *label)
{
    uint16_t state = seed;
    uint16_t got = sis_rand(&state, n);

    if (got != want_r || state != want_s) {
        printf("FAIL %s: n=%u seed=%u: got r=%u s=%u, want r=%u s=%u\n",
               label, n, seed, got, state, want_r, want_s);
        failures++;
    } else {
        printf("ok %s: n=%u seed=%u -> r=%u s=%u\n", label, n, seed,
               got, state);
    }
}

static void v_r0(void)
{
    rcheck(8192, 0x1234, 0x133C, 0x133C, "r0 a");
    rcheck(2, 0x0000, 0x0000, 0x0002, "r0 b");
    rcheck(0, 0xFFFF, 0xFFFF, 0xFFFF, "r0 c");
    rcheck(40960, 0x8000, 0x8081, 0x4081, "r0 d");
    rcheck(1, 0x4000, 0x0000, 0x8001, "r0 e");
    rcheck(40960, 0x1234, 0x8CF1, 0x4CF1, "r0 f");
}

/* $24AD6 velocity bytes 0..49 (live ROM read). */
static const uint8_t ad6tab[50] = {
    8, 8, 9, 9, 10, 11, 12, 13,
    0, 13, 0, 14, 0, 15, 0, 16,
    0, 17, 0, 18, 0, 19, 0, 20,
    0, 21, 0, 22, 0, 23, 0, 24,
    0, 25, 0, 26, 0, 27, 0, 28,
    0, 29, 0, 30, 0, 31, 0, 32,
    0, 33
};

static void poke_ad6(void)
{
    unsigned int i;

    for (i = 0; i < sizeof ad6tab; i++)
        mem[AD6T + i] = ad6tab[i];
}

/* B0: miss, nothing written, returns 0. */
static void v_b0(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_ad6();
    put32(mem, AC6T, R2B);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    mem[R2B + 0x18] = 1;
    put32(mem, R2B + 0x0C, 0x01000000u);
    put32(mem, R2B + 0x10, 0x01000000u);
    put32(mem, R2B + 0x14, 0x01000000u);
    put16(mem, G690, 0);
    put16(mem, G692, 0);
    put16(mem, G694, 0);
    check(bc88_at(mem, SLOT, &t) == 0, "b0 ret");
    check(mem[LATCH] == 0xFF, "b0 latch");
    check(get32(mem, SLOT) == 0, "b0 slot");
}

/* B1: player hit. Publish, swap, velocity, sfx 0x37. */
static void v_b1(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_ad6();
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, BASE0 + 0xE2u);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, BASE0, 5);
    put32(mem, BASE0 + 4, 6);
    mem[BASE0 + 0x58] = 0;
    mem[BASE0 + 0x36] = 0;
    mem[BASE0 + 0xE2u + 0x18] = 1;
    put32(mem, BASE0 + 0xE2u + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0xE2u + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0xE2u + 0x14, 0x00300000u);
    mem[BASE0 + 0xE2u + 0x1A] = 0;
    put32(mem, BASE0 + 0xE2u, 7);
    put32(mem, BASE0 + 0xE2u + 4, 8);
    check(bc88_at(mem, BASE0, &t) == 1, "b1 ret");
    check(mem[LATCH] == 0x37, "b1 latch");
    check(get32(mem, BASE0 + 0x68) == 0 &&
          mem[BASE0 + 0x1A] == 0, "b1 calm");
    check(get32(mem, BASE0 + 0x0C) == 0x00300000u &&
          get32(mem, BASE0 + 0x10) == 0x00400000u &&
          get32(mem, BASE0 + 0x14) == 0x00500000u, "b1 pub");
    check(get32(mem, BASE0) == 0x00008007u &&
          get32(mem, BASE0 + 4) == 0x00008008u, "b1 swap");
    check(get32(mem, BASE0 + 0xE2u) == 0xFFFF8005u &&
          get32(mem, BASE0 + 0xE2u + 4) == 0xFFFF8006u,
          "b1 vel");
}

/* B2: retarget hit. Publish, swap, velocity, nearest
 * plant, sfx 0x32. */
static void v_b2(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_ad6();
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    mem[SLOT + 0x58] = 0;
    mem[SLOT + 0x36] = 0;
    mem[SLOT + 0x6C] = 0xFF;
    mem[SLOT + 0x6C + 1] = 0xFF;
    put32(mem, SLOT + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    mem[BASE0 + 0x18] = 1;
    put32(mem, BASE0 + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0x14, 0x00300000u);
    mem[BASE0 + 0x1A] = 0;
    put32(mem, BASE0, 7);
    put32(mem, BASE0 + 4, 8);
    check(bc88_at(mem, SLOT, &t) == 1, "b2 ret");
    check(mem[LATCH] == 0x32, "b2 latch");
    check(get32(mem, SLOT + 0x68) == 0x70000u &&
          get32(mem, SLOT + 0x6E) == 0x0600u &&
          mem[SLOT + 0x1A] == 0x23 &&
          get16(mem, SLOT + 0x6C) == 0x96 &&
          mem[SLOT + 0x56] == 0x14, "b2 retarget");
    check(get32(mem, SLOT + 0x0C) == 0x00300000u &&
          get32(mem, SLOT + 0x10) == 0x00400000u &&
          get32(mem, SLOT + 0x14) == 0x00500000u, "b2 pub");
    check(get32(mem, SLOT) == 0x00020007u &&
          get32(mem, SLOT + 4) == 0x00020008u, "b2 swap");
    check(get32(mem, BASE0) == 0xFFFE0005u &&
          get32(mem, BASE0 + 4) == 0xFFFE0006u, "b2 vel");
}

/* B3: hit, candidate player, tail runs the death
 * jingle and the sub-2 plant. Latch ends at 0x38. */
static void v_b3(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_ad6();
    put16(mem, CNT394, 1);
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    mem[SLOT + 0x58] = 0;
    mem[SLOT + 0x36] = 1;
    mem[SLOT + 0x6C] = 0xFF;
    mem[SLOT + 0x6C + 1] = 0xFF;
    put32(mem, SLOT + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    mem[BASE0 + 0x18] = 1;
    put32(mem, BASE0 + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0x14, 0x00300000u);
    mem[BASE0 + 0x1A] = 0;
    put32(mem, BASE0, 7);
    put32(mem, BASE0 + 4, 8);
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    check(bc88_at(mem, SLOT, &t) == 1, "b3 ret");
    check(mem[LATCH] == 0x38, "b3 latch");
    check(get32(mem, SLOT) == 0x00020007u &&
          get32(mem, SLOT + 4) == 0x00020008u, "b3 vel");
    check(get32(mem, BASE0) == 0 &&
          get32(mem, BASE0 + 4) == 0 &&
          mem[BASE0 + 0x18] == 1 &&
          mem[BASE0 + 0x1A] == 2 &&
          mem[BASE0 + 0x56] == 2 &&
          get32(mem, BASE0 + 0x5A) == 0x20FDEu &&
          mem[BASE0 + 0x5F] == 0 && mem[BASE0 + 0x60] == 2,
          "b3 cand");
}

/* B4: hit, candidate stranger, tail grants, latches
 * mode 2, and plants sub-2. Latch ends at 0x38. */
static void v_b4(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_ad6();
    put16(mem, CNT394, 1);
    put32(mem, AC6T, R2B);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, BASE0, 5);
    put32(mem, BASE0 + 4, 6);
    mem[BASE0 + 0x58] = 0;
    mem[BASE0 + 0x36] = 1;
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x19] = 5;
    put32(mem, BASE0 + 0xBC, 0);
    mem[R2B + 0x18] = 1;
    put32(mem, R2B + 0x0C, 0x00100000u);
    put32(mem, R2B + 0x10, 0x00200000u);
    put32(mem, R2B + 0x14, 0x00300000u);
    mem[R2B + 0x1A] = 0;
    mem[R2B + 0x6C] = 0xFF;
    mem[R2B + 0x6C + 1] = 0xFF;
    put32(mem, R2B + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    put32(mem, R2B, 7);
    put32(mem, R2B + 4, 8);
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put16(mem, CNT396, 1);
    mem[CNT39C] = 0;
    put16(mem, T2TAB + 6, 1000);
    put32(mem, T3TAB + 12, 0x0002233Au);
    check(bc88_at(mem, BASE0, &t) == 1, "b4 ret");
    check(mem[LATCH] == 0x38, "b4 latch");
    check(get32(mem, BASE0) == 0x00020007u &&
          get32(mem, BASE0 + 4) == 0x00020008u, "b4 vel");
    check(get32(mem, BASE0 + 0xBC) == 1000u &&
          mem[CNT39C] == 0x20 &&
          get32(mem, BASE0 + 0xD4) == 0x0002233Au &&
          mem[BASE0 + 0xD8] == 1, "b4 grant");
    check(get32(mem, R2B) == 0 &&
          get32(mem, R2B + 4) == 0 &&
          mem[R2B + 0x18] == 2 &&
          mem[R2B + 0x1A] == 2 &&
          mem[R2B + 0x56] == 2 &&
          get32(mem, R2B + 0x5A) == 0x20FDEu &&
          get32(mem, R2B + 0x68) == 0x70000u &&
          get32(mem, R2B + 0x6E) == 0x0600u &&
          get16(mem, R2B + 0x6C) == 0x96, "b4 cand");
}

/* B5: hit where the slot velocity sits below the
 * candidate, so both halves take the plain impulse. */
static void v_b5(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_ad6();
    put16(mem, CNT394, 0);
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, BASE0 + 0xE2u);
    put32(mem, G684, 0x00000005u);
    put32(mem, G688, 0x00000006u);
    put32(mem, G68C, 0x00000007u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, BASE0, 5);
    put32(mem, BASE0 + 4, 6);
    mem[BASE0 + 0x58] = 0;
    mem[BASE0 + 0x36] = 0;
    mem[BASE0 + 0xE2u + 0x18] = 1;
    put32(mem, BASE0 + 0xE2u + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0xE2u + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0xE2u + 0x14, 0x00300000u);
    mem[BASE0 + 0xE2u + 0x1A] = 0;
    put32(mem, BASE0 + 0xE2u, 7);
    put32(mem, BASE0 + 0xE2u + 4, 8);
    mem[LATCH] = 0xFF;
    check(bc88_at(mem, BASE0, &t) == 1, "b5 ret");
    check(mem[LATCH] == 0x37, "b5 latch");
    check(get32(mem, BASE0) == 0xFFFF8007u &&
          get32(mem, BASE0 + 4) == 0xFFFF8008u &&
          get32(mem, BASE0 + 0xE2u) == 0x8005u &&
          get32(mem, BASE0 + 0xE2u + 4) == 0x8006u, "b5 keep");
}

/* N0: nearest pick. */
static void v_n0(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    put32(mem, SLOT + 0x0C, 0x00100000u);
    put32(mem, SLOT + 0x10, 0x00200000u);
    put32(mem, SLOT + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    sis_nearest((struct sis_marble_rec *)(mem + SLOT));
    check(get32(mem, SLOT + 0x6E) == 0x0600u, "n0 at");
}

/* Shared $1CD00 flag-0 table. */
static void poke_c5et0(void)
{
    put32(mem, C5ET, TAB);
    put16(mem, TAB, 0x100);
    put16(mem, TAB + 2, 0x100);
    put16(mem, TAB + 4, 0x100);
    mem[TAB + 6] = 0xF8;
    mem[TAB + 7] = 8;
    mem[TAB + 8] = 0xF8;
    mem[TAB + 9] = 8;
    mem[TAB + 0xA] = 0xF8;
    mem[TAB + 0xB] = 8;
    mem[TAB + 0xC] = 0;
    mem[TAB + 0xD] = 0;
    mem[TAB + 0xE] = 0;
    put16(mem, G690, 8);
    put16(mem, G692, 8);
    put16(mem, G694, 0);
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
}

/* F0: flag -1 exits at once. */
static void v_f0(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    check(cd00_at(mem, SLOT, R2B, 0xFF, &t) == 0, "f0 ret");
    check(get32(mem, SLOT) == 0, "f0 slot");
}

/* F1: bounds miss on both entries, returns 0. */
static void v_f1(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    put32(mem, C5ET, TAB);
    put16(mem, TAB, 0x100);
    put16(mem, TAB + 2, 0x100);
    put16(mem, TAB + 4, 0x100);
    mem[TAB + 6] = 16;
    mem[TAB + 7] = 24;
    mem[TAB + 8] = 16;
    mem[TAB + 9] = 24;
    mem[TAB + 0xA] = 16;
    mem[TAB + 0xB] = 24;
    put16(mem, TAB + 0x10, 0x900);
    put16(mem, TAB + 0x12, 0x100);
    put16(mem, TAB + 0x14, 0x100);
    mem[TAB + 0x16] = 16;
    mem[TAB + 0x17] = 24;
    mem[TAB + 0x18] = 16;
    mem[TAB + 0x19] = 24;
    mem[TAB + 0x1A] = 16;
    mem[TAB + 0x1B] = 24;
    put16(mem, G690, 8);
    put16(mem, G692, 8);
    put16(mem, G694, 0);
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 0, "f1 ret");
    check(get32(mem, SLOT) == 0, "f1 slot");
}

/* F2: match, negate and publish, returns 0. */
static void v_f2(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    mem[SLOT + 0x36] = 0;
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 0, "f2 ret");
    check(get32(mem, SLOT) == 0xFFFFFFFBu &&
          get32(mem, SLOT + 4) == 0xFFFFFFFAu &&
          get32(mem, SLOT + 8) == 0xFFFFFFF9u, "f2 neg");
    check(get32(mem, SLOT + 0x0C) == 0x00300000u &&
          get32(mem, SLOT + 0x10) == 0x00400000u &&
          get32(mem, SLOT + 0x14) == 0x00500000u, "f2 pub");
}

/* F3: match, project, loop ends on the next entry. */
static void v_f3(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_c5et0();
    put16(mem, TAB + 0x10, 0x900);
    mem[TAB + 0x16] = 16;
    mem[TAB + 0x17] = 24;
    put32(mem, G684, 0x01000000u);
    put32(mem, SLOT, 0x00100000u);
    put32(mem, SLOT + 4, 0x00200000u);
    put32(mem, SLOT + 8, 0x00300000u);
    mem[SLOT + 0x36] = 0;
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 0, "f3 ret");
    check(get32(mem, SLOT + 0x0C) == 0x01000000u &&
          get32(mem, SLOT + 0x10) == 0 &&
          get32(mem, SLOT + 0x14) == 0, "f3 pub");
    check(get32(mem, SLOT) == 0x00500000u &&
          get32(mem, SLOT + 4) == 0x00600000u &&
          get32(mem, SLOT + 8) == 0x00700000u, "f3 proj");
}

/* F4: match, small delta folds to negate. */
static void v_f4(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_c5et0();
    put32(mem, G684, 0x00080000u);
    put32(mem, G688, 0x00080000u);
    put32(mem, G68C, 0x00000000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x100);
    put32(mem, SLOT + 0x2A, 0x100);
    mem[SLOT + 0x36] = 2;
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 0, "f4 ret");
    check(get32(mem, SLOT) == 0xFFFFFFFBu, "f4 neg");
    check(get32(mem, SLOT + 0x0C) == 0x00080000u, "f4 pub");
}

/* F4b: project then killspawn on the next entry. */
static void v_f4b(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 0);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 0;
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 1, "f4b ret");
    check(mem[LATCH] == 0x46, "f4b latch");
    check(mem[SLOT + 0x18] == 0, "f4b clear");
}

/* F5: killspawn with an empty queue and no grant. */
static void v_f5(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 0);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 0;
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 1, "f5 ret");
    check(mem[LATCH] == 0x46, "f5 latch");
    check(mem[SLOT + 0x18] == 0, "f5 clear");
    check(mem[QTAB] == 0xFF, "f5 queue");
}

/* F5b: killspawn with a queue splice. */
static void v_f5b(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    mem[QTAB] = 5;
    mem[QTAB + 1] = 0xFF;
    put32(mem, T1TAB + 20, ENT);
    mem[ENT] = 2;
    mem[ENT + 1] = 20;
    put16(mem, CNT396, 0);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 20;
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 1, "f5b ret");
    check(mem[QTAB] == 0xFF && mem[ENT] == 0, "f5b splice");
    check(mem[LATCH] == 0x46, "f5b latch");
}

/* F6: kill gate takes the player spawn-4 plant. */
static void v_f6(void)
{
    struct sis_proxwalk d;
    const struct sis_rsp_fwd *t;

    fresh();
    base_29cce(&d);
    poke_29base();
    t = &d.t;
    poke_c5et0();
    put32(mem, G684, 0x00080000u);
    put32(mem, G688, 0x00080000u);
    put32(mem, G68C, 0x00000000u);
    put32(mem, BASE0, 5);
    put32(mem, BASE0 + 4, 6);
    put32(mem, BASE0 + 8, 7);
    put32(mem, BASE0 + 0x14, 0x00300000u);
    put32(mem, BASE0 + 0x2A, 0);
    mem[BASE0 + 0x36] = 2;
    mem[BASE0 + 0x18] = 1;
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    put16(mem, CNT394, 5);
    check(cd00_at(mem, BASE0, R2B, 0, t) == 1, "f6 ret");
    check(mem[BASE0 + 0x57] == 0x64 && mem[BASE0 + 0x1A] == 4 && get16(mem, BASE0 + 0xD2) == 1u, "f6 spawn");
    check(mem[LATCH] == 0x3D, "f6 latch");
    check(get32(mem, BASE0 + 0x0C) == 0x07FC0000u && get32(mem, BASE0 + 0x10) == 0x00040000u && get32(mem, BASE0 + 0x14) == 0 && mem[BASE0 + 0x18] == 1 && mem[BASE0 + 0x36] == 0, "f6 setup");
    check(get32(mem, BASE0) == 0 && get32(mem, BASE0 + 4) == 0 && get32(mem, BASE0 + 8) == 0, "f6 vel");
    check(get32(mem, BASE0 + 0x1E) == 0xF890FC54u, "f6 scroll");
}

/* F5c: killspawn with one grant award. */
static void v_f5c(void)
{
    struct sis_rsp_fwd t;

    fresh();
    base_collide(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 1);
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x19] = 5;
    put32(mem, BASE0 + 0xBC, 0);
    mem[CNT39C] = 0;
    put16(mem, T2TAB + 6, 1000);
    put32(mem, T3TAB + 12, 0x0002233Au);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 0;
    check(cd00_at(mem, SLOT, R2B, 0, &t) == 1, "f5c ret");
    check(get32(mem, BASE0 + 0xBC) == 1000u &&
          mem[CNT39C] == 0x20 &&
          get32(mem, BASE0 + 0xD4) == 0x0002233Au &&
          mem[BASE0 + 0x70] == 0 && mem[BASE0 + 0x68] == 0 &&
          mem[BASE0 + 0x69] == 0xFF && mem[BASE0 + 0xD8] == 1,
          "f5c award");
}

/* D0: cleared record is skipped, slot byte stays 0. */
static void v_d0(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x58] == 0, "d0 skip");
}

/* D1: $10 mark with the $43 tail sound. */
static void v_d1(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x10;
    put16(mem, RCT + 0x0C, 8);
    put16(mem, RCT + 0x10, 8);
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x58] == 0x10 && mem[SLOT + 0x59] == 0xFF, "d1 mark");
    check(mem[LATCH] == 0x43, "d1 tail");
}

/* D2: $05 metric hit sets both flags and $42. */
static void v_d2(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 5;
    sis_proxwalk(MARBLE, &d);
    check(mem[F666] == 1 && mem[F668] == 1, "d2 flags");
    check(mem[LATCH] == 0x42, "d2 latch");
}

/* D3: $0A restores the position while the suck is still running.
 *
 * THIS VECTOR USED TO ASSERT THE BUG. It was written as "$0A with
 * +0x1A clear only publishes" and staged nothing but a live record
 * with that flavour - which passed because the port carried an
 * invented `if (rec+$1A == 0) restore` ahead of every other test. No
 * such guard exists in the ROM: get_xrefs_to $29F2C answers $29E52
 * and $29E5A, the cursor-against-head and countdown tests, and
 * nothing else. The fixture agreed with the port's bug because it was
 * written from the port, which is the failure docs/record-format.md
 * warns about in as many words.
 *
 * WHAT IT COST: the vacuum's own script ends on `opcode 3, operand 0`,
 * setting countdown 0 and mode 0 on purpose, so a finished vacuum
 * restored the player's position on every frame from anywhere on the
 * level. The marble stopped integrating while its velocity kept being
 * recomputed - motion frozen, input and music alive - from frame 5951
 * of a level-4 recording.
 *
 * SO THE CONDITION IS STAGED NOW: cursor away from head is one of the
 * two ways of saying the suck is in progress, and the record sits at
 * the origin so the four range tests pass. */
static void v_d3(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0A;
    /* $29E4A: cursor != head, so the arm restores rather than
     * swallowing. The countdown at +$1C stays 0, which proves the
     * two tests are an OR and not an AND. */
    put32(mem, RCT + 0x3E, 1);
    put32(mem, RCT + 0x46, 0);
    put32(mem, G684, 0x11111111u);
    put32(mem, G688, 0x22222222u);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 0x0C) == 0x11111111u && get32(mem, SLOT + 0x10) == 0x22222222u, "d3 pub");

    /* AND THE COUNTDOWN HALF, which no vector covered: cursor at head
     * but a countdown still running restores too, through $29E5A. */
    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0A;
    put32(mem, RCT + 0x3E, 0);
    put32(mem, RCT + 0x46, 0);
    put16(mem, RCT + 0x1C, 5);
    put32(mem, G684, 0x33333333u);
    put32(mem, G688, 0x44444444u);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 0x0C) == 0x33333333u && get32(mem, SLOT + 0x10) == 0x44444444u, "d3 countdown");

    /* AND THE MODE BYTE IS NOT A GUARD. With the suck finished -
     * cursor at head, countdown run out - a mode of 0 must NOT
     * restore. This is the case that froze the game. */
    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0A;
    mem[RCT + 0x1A] = 0;
    put32(mem, RCT + 0x3E, 0);
    put32(mem, RCT + 0x46, 0);
    put16(mem, RCT + 0x1C, 0);
    put32(mem, SLOT + 0x0C, 0x55555555u);
    put32(mem, SLOT + 0x10, 0x66666666u);
    put32(mem, G684, 0x77777777u);
    put32(mem, G688, 0x88888888u);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 0x0C) != 0x77777777u ||
          get32(mem, SLOT + 0x10) != 0x88888888u, "d3 mode is not a guard");
}

/* D4: $0A full plant with the twin RNG draws. */
static void v_d4(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0A;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x3E, 0x0E90u);
    put32(mem, RCT + 0x46, 0x0E90u);
    put32(mem, RCT + 0x0C, 0x00050000u);
    put32(mem, RCT + 0x10, 0x00060000u);
    put32(mem, SLOT + 0x14, 0x00900000u);
    put32(mem, SLOT + 8, 0);
    put16(mem, CNT394, 1);
    put16(mem, RST, 0x1234);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 0x0C) == 0x00050000u && get32(mem, SLOT + 0x10) == 0x00060000u, "d4 pub");
    check(get32(mem, SLOT) == 0x0000033Cu && get32(mem, SLOT + 4) == 0xFFFD113Bu, "d4 vel");
    check(mem[SLOT + 0x36] == 2 && mem[SLOT + 0x1A] == 3 && mem[SLOT + 0x58] == 0x0A && mem[SLOT + 0x59] == 0x0F, "d4 misc");
    /* SCRX + 2: $29CCE plants the pointer and sis_script advances it
     * by a word before this is read. */
    check(get32(mem, RCT + 0x36) == SCRX + 2u, "d4 script");
    check(mem[LATCH] == 0x3B, "d4 latch");
}

/* D5: $0A level-2 id hit zeroes the velocities. */
static void v_d5(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0A;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x3E, 0x0E90u);
    put32(mem, RCT + 0x46, 0x0E90u);
    put16(mem, CNT396, 2);
    put32(mem, EFF + 4, ENT2);
    mem[ENT2 + 0x18] = 1;
    mem[ENT2 + 0x58] = 0x0A;
    put32(mem, G684, 0x11111111u);
    put32(mem, G688, 0x22222222u);
    put32(mem, G68C, 0x33333333u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put16(mem, RST, 0x1234);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0, "d5 vel");
    check(get32(mem, SLOT + 0x0C) == 0x11111111u && get32(mem, SLOT + 0x10) == 0x22222222u && get32(mem, SLOT + 0x14) == 0x33333333u, "d5 pub");
    check(get16(mem, RST) == 0x1234u, "d5 rand");
}

/* D6: $0B inner spawn-4 through the setup chain. */
static void v_d6(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0B;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x46, 0x22016u);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x57] == 0x65 && mem[SLOT + 0x1A] == 4 && get16(mem, SLOT + 0xD2) == 1u, "d6 spawn");
    check(mem[LATCH] == 0x3C, "d6 latch");
    check(get32(mem, SLOT + 0x0C) == 0x07FC0000u && get32(mem, SLOT + 0x10) == 0x00040000u && get32(mem, SLOT + 0x14) == 0 && mem[SLOT + 0x1B] == 0, "d6 setup");
    check(get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0 && get32(mem, SLOT + 8) == 0, "d6 vel");
    check(get32(mem, SLOT + 0x1E) == 0xF890FC54u, "d6 scroll");
}

/* D7: $0B steering fold into the velocities. */
static void v_d7(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0B;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x46, 0x22016u);
    put16(mem, RCT + 0x0C, 20);
    put16(mem, RCT + 0x10, 0xFFF4);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 0x00004000u && get32(mem, SLOT + 4) == 0, "d7 steer");
}

/* D8: $0B center plants mode 10 and the id byte. */
static void v_d8(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0B;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x46, 0x22016u);
    put16(mem, RCT + 0x10, 0xFFF4);
    mem[RCT + 0x19] = 0x09;
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x1A] == 10 && mem[SLOT + 0x57] == 0x20 && mem[SLOT + 0x58] == 0x09, "d8 center");
}

/* D9: $0C negated projection with the script plant. */
static void v_d9(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0C;
    mem[RCT + 0x1A] = 2;
    put16(mem, RCT + 0x0C, 1);
    put16(mem, RCT + 0x10, 1);
    put32(mem, RCT + 0x3E, A5P);
    put32(mem, A5P, A1P);
    mem[A1P + 4] = 0;
    mem[A1P + 5] = 0;
    mem[A1P + 6] = 0xFD;
    mem[A1P + 7] = 0xFD;
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 0xFFFD1780u && get32(mem, SLOT + 4) == 0xFFFD1780u, "d9 proj");
    check(get32(mem, SLOT + 0x5A) == SCR0C && mem[SLOT + 0x57] == 0x3C && mem[SLOT + 0x56] == 0 && mem[SLOT + 0x1A] == 0x24, "d9 plant");
    check(mem[LATCH] == 0x39 && mem[SLOT + 0x5F] == 0 && mem[SLOT + 0x60] == 2, "d9 latch");
}

/* D10: $0D inner spawn-4 through the setup chain. */
static void v_d10(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0D;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x46, 0x220A6u);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x57] == 0x65 && mem[SLOT + 0x1A] == 4 && get16(mem, SLOT + 0xD2) == 1u, "d10 spawn");
    check(mem[LATCH] == 0x3C, "d10 latch");
}

/* D11: $0D steering fold into the velocities. */
static void v_d11(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0D;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x46, 0x220A6u);
    put16(mem, RCT + 0x0C, 0xFFF4);
    put16(mem, RCT + 0x10, 20);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0x00004000u, "d11 steer");
}

/* D12: $12 player arm with the proximity plant. */
static void v_d12(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x12;
    put16(mem, G694, 0x3F50);
    put16(mem, CNT394, 1);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE0, &d);
    check(get32(mem, BASE0 + 0x0C) == 0x20C0000u && get32(mem, BASE0 + 0x10) == 0x2640000u && get32(mem, BASE0 + 0x14) == 0, "d12 pub");
    check(get32(mem, BASE0) == 0x40000u && get32(mem, BASE0 + 4) == 0, "d12 vel");
    check(mem[BASE0 + 0x36] == 0 && mem[BASE0 + 0x59] == 0x12 && mem[BASE0 + 0x58] == 0x12 && mem[BASE0 + 0x1A] == 3, "d12 mode");
    check(mem[LATCH] == 0x35, "d12 latch");
}

/* D13: $12 stranger arm runs the killslot clear. */
static void v_d13(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x12;
    put16(mem, G694, 0x3F50);
    mem[SLOT + 0x18] = 1;
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 0);
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x18] == 0, "d13 clear");
    check(mem[SLOT + 0x58] == 0x12 && mem[SLOT + 0x59] == 0xFF && mem[LATCH] == 0xFF, "d13 tail");
}

/* D14: $13 proximity arm with a miss on the scan. */
static void v_d14(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x13;
    put16(mem, CNT394, 1);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 0x0C) == 0x29C0000u && get32(mem, SLOT + 0x10) == 0x2E40000u && get32(mem, SLOT + 0x14) == 0, "d14 pub");
    check(get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0x40000u, "d14 vel");
    check(mem[SLOT + 0x59] == 0x12 && mem[SLOT + 0x58] == 0x13 && mem[SLOT + 0x1A] == 3, "d14 mode");
    check(mem[LATCH] == 0x35, "d14 latch");
}

/* D15: $13 gate diverts to a missing $1CD00 box. */
static void v_d15(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x13;
    put16(mem, RCT + 0x10, 8);
    poke_29miss(2);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 5u && get32(mem, SLOT + 4) == 6u && mem[SLOT + 0x58] == 0, "d15 pass");
}

/* D16: $15 gate diverts to a missing $1CD00 box. */
static void v_d16(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x15;
    poke_29miss(1);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 5u && get32(mem, SLOT + 4) == 6u && mem[SLOT + 0x58] == 0, "d16 pass");
}

/* D17: $1A inner sound sets both flags. */
static void v_d17(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x1A;
    put16(mem, RCT + 0x0C, 0xFFFB);
    put16(mem, RCT + 0x10, 0xFFF9);
    put32(mem, SLOT + 4, 0xFFFFFFFFu);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(mem[F666] == 1 && mem[F668] == 1, "d17 flags");
    check(mem[LATCH] == 0x42, "d17 latch");
}

/* D18: $1B outer-only sound skips the x flag. */
static void v_d18(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x1B;
    put16(mem, RCT + 0x10, 0xFFFB);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(mem[F668] == 1 && mem[F666] == 0, "d18 flags");
    check(mem[LATCH] == 0x42, "d18 latch");
}

/* D19: $20 zero-velocity arm with the mark bytes. */
static void v_d19(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x20;
    put16(mem, RCT + 0x0C, 8);
    put16(mem, RCT + 0x10, 8);
    put16(mem, G694, 0x3FA0);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0, "d19 zero");
    check(mem[SLOT + 0x58] == 0x20 && mem[SLOT + 0x59] == 0xFF, "d19 mark");
}

/* D20: $22 first arm bumps and zeroes. */
static void v_d20(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x22;
    put16(mem, RCT + 0x0C, 8);
    put16(mem, RCT + 0x10, 8);
    put16(mem, G694, 0x3F95);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 0x1000);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 8) == 0xA000u, "d20 bump");
    check(get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0 && mem[SLOT + 0x36] == 2, "d20 zero");
    check(mem[LATCH] == 0xFF, "d20 quiet");
}

/* D21: $22 RNG arm with a miss on the scan. */
static void v_d21(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x22;
    put16(mem, RCT + 0x0C, 8);
    put16(mem, RCT + 0x10, 8);
    put16(mem, RST, 0);
    put32(mem, G68C, 0x00500000u);
    put16(mem, CNT394, 1);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 0x0C) == 0x2AC0000u && get32(mem, SLOT + 0x10) == 0x2B00000u && get32(mem, SLOT + 0x14) == 0, "d21 pub");
    check(get32(mem, G68C) == 0, "d21 gnd");
    check(mem[SLOT + 0x36] == 0 && mem[SLOT + 0x59] == 0x12 && mem[SLOT + 0x58] == 0x22 && mem[SLOT + 0x1A] == 3, "d21 mode");
    check(mem[LATCH] == 0x36, "d21 latch");
}

/* D22: $2D mark with a matching height long. */
static void v_d22(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x2D;
    put16(mem, RCT + 0x0C, 8);
    put16(mem, RCT + 0x10, 8);
    put32(mem, RCT + 0x14, 0x5A5A5A5Au);
    put32(mem, SLOT + 0x14, 0x5A5A5A5Au);
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x58] == 0x2D && mem[SLOT + 0x59] == 0xFF, "d22 mark");
}

/* D23: the break exits to the $44 tail and fold. */
static void v_d23(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    /* `d.nrec = 2` stood here. The trip count is the routine's own
     * $19 now; records 2 through 24 are dead in a fresh() image, so
     * the walk still sees exactly the two this case stages. */
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x0D;
    mem[RCT + 0x1A] = 1;
    put32(mem, RCT + 0x46, 0x220A6u);
    put16(mem, RCT + 0x0C, 0xFFF4);
    put16(mem, RCT + 0x10, 5);
    mem[RCT + 0x19] = 0x07;
    mem[RCT + 0x56 + 0x18] = 1;
    mem[RCT + 0x56 + 0x1F] = 0x10;
    put16(mem, RCT + 0x56 + 0x0C, 8);
    put16(mem, RCT + 0x56 + 0x10, 8);
    mem[SLOT + 0x58] = 0x10;
    mem[F666] = 1;
    put32(mem, G684, 0x11111111u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 0x10, 0x22222222u);
    put32(mem, SLOT + 4, 6);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x58] == 0x07 && mem[SLOT + 0x1A] == 10 && mem[SLOT + 0x57] == 0x20, "d23 break");
    check(mem[LATCH] == 0x44, "d23 tail");
    check(get32(mem, SLOT + 0x0C) == 0x11111111u && get32(mem, SLOT) == 0xFFFFFFFBu, "d23 fold");
    check(get32(mem, SLOT + 0x10) == 0x22222222u && get32(mem, SLOT + 4) == 6u, "d23 keep");
}

/* D24: $25 RNG arm with a miss on the scan. */
static void v_d24(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x25;
    put16(mem, RST, 0);
    put16(mem, CNT394, 1);
    mem[DISQ] = 0;
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT + 0x0C) == 0xF00000u && get32(mem, SLOT + 0x10) == 0x1400000u && get32(mem, SLOT + 0x14) == 0, "d24 pub");
    check(get32(mem, SLOT) == 0x40000u && get32(mem, SLOT + 4) == 0, "d24 vel");
    check(mem[SLOT + 0x36] == 0 && mem[SLOT + 0x59] == 0x12 && mem[SLOT + 0x58] == 0x25 && mem[SLOT + 0x1A] == 3, "d24 mode");
    check(mem[LATCH] == 0x35, "d24 latch");
}

/* D25: $21 gate diverts to a missing $1CD00 box. */
static void v_d25(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x21;
    put16(mem, RCT + 0x0C, 8);
    put16(mem, RCT + 0x10, 8);
    poke_29miss(4);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    sis_proxwalk(MARBLE, &d);
    check(get32(mem, SLOT) == 5u && get32(mem, SLOT + 4) == 6u && mem[SLOT + 0x58] == 0, "d25 pass");
}

/* D26: $17 mark on an exact tile column. */
static void v_d26(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x17;
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x58] == 0x17 && mem[SLOT + 0x59] == 0xFF, "d26 mark");
}

/* E0: level gate shut returns 0. */
static void v_e0(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    check(sis_gatehit((struct sis_marble_rec *)(mem + SLOT)) == 0,
          "e0 shut");
}

/* E1: no column match returns 0. */
static void v_e1(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 3);
    mem[EN760] = 1;
    check(sis_gatehit((struct sis_marble_rec *)(mem + SLOT)) == 0,
          "e1 miss");
}

/* E2: column match with a far height folds. */
static void v_e2(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 3);
    mem[EN760] = 1;
    mem[G697] = 5;
    mem[G699] = 7;
    put16(mem, TAB1881 + 2, 0xFFFF);
    mem[TAB1881 + 4] = 5;
    mem[TAB1881 + 5] = 7;
    put16(mem, TAB1881 + 6, 9);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 0x14, 0x00090000u);
    check(sis_gatehit((struct sis_marble_rec *)(mem + SLOT)) == 1,
          "e2 hit");
    check(get32(mem, SLOT) == 0xFFFFFFFBu && get32(mem, SLOT + 4) == 0xFFFFFFFAu, "e2 fold");
}

/* E3: full match plants the response. */
static void v_e3(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 3);
    mem[EN760] = 1;
    mem[G697] = 5;
    mem[G699] = 7;
    put32(mem, G684, 0x280000u);
    put32(mem, G688, 0x380000u);
    put16(mem, TAB1881 + 2, 0xFFFF);
    mem[TAB1881 + 4] = 5;
    mem[TAB1881 + 5] = 7;
    put16(mem, TAB1881 + 6, 9);
    put32(mem, SLOT, 0x00010000u);
    put32(mem, SLOT + 4, 0x00020000u);
    put32(mem, SLOT + 0x14, 0x00090000u);
    put16(mem, RST, 0);
    mem[DISQ] = 0;
    check(sis_gatehit((struct sis_marble_rec *)(mem + SLOT)) == 1,
          "e3 hit");
    check(get32(mem, SLOT + 0x0C) == 0x00280000u && get32(mem, SLOT + 0x10) == 0x00380000u, "e3 pub");
    check(get32(mem, SLOT) == 0x00002000u && get32(mem, SLOT + 4) == 0x0000A000u, "e3 vel");
    check(mem[SLOT + 0x36] == 2 && mem[LATCH] == 0x45, "e3 mode");
}

/* H0: level gate shut returns 0. */
static void v_h0(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    check(w175c8_at(mem, SLOT, &d) == 0, "h0 shut");
}

/* H1: no live record returns 0. */
static void v_h1(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 2);
    check(w175c8_at(mem, SLOT, &d) == 0, "h1 dead");
}

/* H2: live -1 record overlaps the marble window. */
static void v_h2(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 2);
    mem[TAB175C + 0x18] = 1;
    put32(mem, TAB175C + 0x3A, A1P);
    put32(mem, A1P, 0xFFFFFFFFu);
    mem[TAB175C + 0x19] = 0x0B;
    mem[DISQ] = 0;
    check(w175c8_at(mem, SLOT, &d) == 1, "h2 hit");
    check(mem[SLOT + 0x58] == 0x0B && mem[SLOT + 0x1A] == 9 && mem[LATCH] == 0x5E, "h2 plant");
    check(mem[TAB175C + 0x25] == 0x1C, "h2 rec");
}

/* H3: live record outside the window misses. */
static void v_h3(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 2);
    mem[TAB175C + 0x18] = 1;
    put32(mem, TAB175C + 0x3A, A1P);
    put32(mem, A1P, 0xFFFFFFFFu);
    put16(mem, TAB175C + 0x0C, 100);
    check(w175c8_at(mem, SLOT, &d) == 0x6E, "h3 miss");
}

/* $1EEF8 curve poke: the live table words. */
static void poke_eef8(void)
{
    static const uint16_t w[] = {512, 1024, 1792, 3072, 4096, 8192, 12288, 16384, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 1};
    unsigned int i;

    for (i = 0; i < 18; i++)
        put16(mem, EEF8 + i * 2u, w[i]);
}

/* G0: mode 0 folds the pair through the curve. */
static void v_g0(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    poke_eef8();
    put32(mem, SLOT, 0x00010000u);
    put32(mem, SLOT + 4, 0x00004000u);
    sis_velfold((struct sis_rec_head *)(mem + SLOT), 0);
    check(get32(mem, SLOT) == 0x0000F904u && get32(mem, SLOT + 4) == 0x00003E41u, "g0 fold");
}

/* G1: mode 2 with a small curve value. */
static void v_g1(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    poke_eef8();
    put32(mem, SLOT, 0x00010000u);
    put32(mem, SLOT + 4, 0);
    sis_velfold((struct sis_rec_head *)(mem + SLOT), 2);
    check(get32(mem, SLOT) == 0x0000E400u && get32(mem, SLOT + 4) == 0, "g1 fold");
}

/* G2: mode 4 adds the quarter curve. */
static void v_g2(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    poke_eef8();
    put32(mem, SLOT, 0x00000100u);
    put32(mem, SLOT + 4, 0x00000100u);
    sis_velfold((struct sis_rec_head *)(mem + SLOT), 4);
    check(get32(mem, SLOT) == 0x000001E0u && get32(mem, SLOT + 4) == 0x000001E0u, "g2 add");
}

/* G3: mode 0 overflows the quotient, keeping the
 * dividend low word like the divu hardware. */
static void v_g3(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    poke_eef8();
    put32(mem, SLOT, 0x01010000u);
    put32(mem, SLOT + 4, 0);
    sis_velfold((struct sis_rec_head *)(mem + SLOT), 0);
    check(get32(mem, SLOT) == 0x00010000u && get32(mem, SLOT + 4) == 0, "g3 over");
}

/* J0: non-4 level subtracts the unshifted words. */
static void v_j0(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 0);
    put16(mem, GA4, 3);
    put16(mem, GA6, 0xFFFB);
    put32(mem, SLOT, 0x00010000u);
    put32(mem, SLOT + 4, 0x00020000u);
    sis_slopepush((struct sis_rec_head *)(mem + SLOT));
    check(get32(mem, SLOT) == 0x0000E800u && get32(mem, SLOT + 4) == 0x00022800u, "j0 sub");
    check(get16(mem, GA4) == 0x0003 && get16(mem, GA6) == 0xFFFB, "j0 cells");
}

/* J1: level 4 adds the quadrupled words. */
static void v_j1(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 4);
    put16(mem, GA4, 12);
    put16(mem, GA6, 0xFFF3);
    put32(mem, SLOT, 0);
    put32(mem, SLOT + 4, 0);
    sis_slopepush((struct sis_rec_head *)(mem + SLOT));
    check(get32(mem, SLOT) == 0x00018000u && get32(mem, SLOT + 4) == 0xFFFE6000u, "j1 add");
    check(get16(mem, GA4) == 0x0030 && get16(mem, GA6) == 0xFFCC, "j1 cells");
}

/* J2: 11 is the shift boundary, level 4 adds. */
static void v_j2(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 4);
    put16(mem, GA4, 11);
    put16(mem, GA6, 0xFFF5);
    put32(mem, SLOT, 0x00010000u);
    put32(mem, SLOT + 4, 0x00010000u);
    sis_slopepush((struct sis_rec_head *)(mem + SLOT));
    check(get32(mem, SLOT) == 0x00015800u && get32(mem, SLOT + 4) == 0x0000A800u, "j2 add");
    check(get16(mem, GA4) == 0x000B && get16(mem, GA6) == 0xFFF5, "j2 cells");
}

/* J3: a shifted negative word subtracts back up. */
static void v_j3(void)
{
    struct sis_shell d;

    fresh();
    base_shell(&d);
    put16(mem, CNT394, 0);
    put16(mem, GA4, 0xFFF4);
    put16(mem, GA6, 5);
    put32(mem, SLOT, 0);
    put32(mem, SLOT + 4, 0);
    sis_slopepush((struct sis_rec_head *)(mem + SLOT));
    check(get32(mem, SLOT) == 0x00018000u && get32(mem, SLOT + 4) == 0xFFFFD800u, "j3 sub");
    check(get16(mem, GA4) == 0xFFD0 && get16(mem, GA6) == 0x0005, "j3 cells");
}

/* D27: $32 mark without a height check. */
static void v_d27(void)
{
    struct sis_proxwalk d;

    fresh();
    base_29cce(&d);
    poke_29base();
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = 0x32;
    put16(mem, RCT + 0x0C, 8);
    put16(mem, RCT + 0x10, 8);
    sis_proxwalk(MARBLE, &d);
    check(mem[SLOT + 0x58] == 0x32 && mem[SLOT + 0x59] == 0xFF, "d27 mark");
}

/* S0: far primary destroy into setup. */
static void v_s0(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x19] = 3;
    put32(mem, BASE0 + 0x14, 0xFFE00000u);
    put16(mem, RSTATE, 0);
    put32(mem, TABE, 0x1700u);
    mem[BASE0 + 0x1D] = 7;
    put16(mem, BASE0 + 0x32, 2);
    put16(mem, BASE0 + 0x34, 3);
    mem[0x1700] = 2;
    mem[0x1701] = 3;
    mem[0x1702] = 7;
    mem[0x1703] = 0;
    mem[0x1704] = 0xFF;
    put16(mem, C38, 0x0010u);
    put16(mem, C42, 0x0004u);
    put16(mem, C36, 0x0020u);
    put16(mem, M69E, 0x0002u);
    put16(mem, M69E + 2, 0x0003u);
    put32(mem, 0x1C00, 0);
    put16(mem, 0x1C00 + 0x18, 5);
    /* THE REAL TABLE: sis_rsetup reaches $1D3F4 itself now, $25B52
     * being an immediate inside $25B40. */
    mem[0x1D3F4u] = 0x02;
    sis_shell_step(head_at(BASE0), &d);
    check(mem[LATCH] == 0x3C, "s0 latch");
    check(mem[BASE0 + 0x57] == 0x65, "s0 plant");
    check(mem[BASE0 + 0x1A] == 0x04, "s0 mode");
    check(get32(mem, BASE0 + 0x0C) == 0x00140000u, "s0 x");
    check(get32(mem, BASE0 + 0x10) == 0x001C0000u, "s0 y");
    /* ZERO, AND THE STAGED HEIGHTS NEVER REACH sis_rground. Derived,
     * not pasted: publish sets tile_x and tile_y from the slot's
     * $0014/$001C to 2 and 3, sis_121b8 wrote $FFFF to that pair at
     * entry, so sis_rbab2 sees the move and calls sis_rcaba - which
     * rewrites all sixteen words from $401C28 and, with this
     * fixture's walk tables unstaged, zero fills (s = 3 + 1 + 2 -
     * $15 is negative). sis_rground then multiplies zeros.
     *
     * The old $000D0000 was the first arm against the staged
     * $10/$04/$20, which the rebuild had no way to reach while the
     * fixture aimed the quantize at the wrong base. The height
     * arithmetic itself is pinned by test_respawn's h0 cases. */
    check(get32(mem, BASE0 + 0x14) == 0u, "s0 z");
    check(get16(mem, BASE0 + 0x74) == 0x1000u, "s0 w74");
    /* $003C FOLLOWS FROM z = 0. sis_rscroll packs
     * d4 = g692 - g690 + $88 = $1C - $14 + $88 = $90 in the high word
     * and d2 = h97e + s2 + $54 - avg in the low, with h97e 0,
     * avg = ($14 + $1C) >> 1 = $18 and s2 the ground's high word. The
     * old $0049 is this same number with s2 = $D, the ground the
     * staged heights used to produce. */
    check(get32(mem, BASE0 + 0x1E) == 0x0090003Cu, "s0 hist");
    check(get32(mem, BASE0 + 0x5A) == 0x00000000u, "s0 script");
}

/* S1: far stranger kill. */
static void v_s1(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x19] = 3;
    put32(mem, SLOT + 0x14, 0xFFE00000u);
    mem[QTAB] = 0xFF;
    sis_shell_step(head_at(SLOT), &d);
    check(mem[SLOT + 0x18] == 0, "s1 clear");
    check(mem[LATCH] == 0xFF, "s1 quiet");
    check(mem[QTAB] == 0xFF, "s1 queue");
}

/* S1b: the kill grant awards index 3. */
static void v_s1b(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x19] = 3;
    put32(mem, SLOT + 0x14, 0xFFE00000u);
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 1);
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x19] = 5;
    mem[BASE0 + 0x1A] = 0;
    sis_shell_step(head_at(SLOT), &d);
    check(mem[BASE0 + 0xD8] == 1, "s1b award");
    check(mem[BASE0 + 0x69] == 0xFF, "s1b flag");
    check(get32(mem, BASE0 + 0xD4) == 0x00000000u, "s1b score");
    check(mem[SLOT + 0x18] == 0, "s1b clear");
}

/* Near-path fixtures: parked negative positions with a
 * matching ground, the scroll reference pushed out of
 * the gate window, and the display mirror of the
 * shell-written tile indices. */
static void poke_near(uint32_t slot)
{
    put32(mem, slot + 0x0C, 0xFFF80000u);
    put32(mem, slot + 0x10, 0xFFF80000u);
    put32(mem, slot + 0x14, 0xFFF80000u);
    put16(mem, C42, 0xFFF8u);
    put16(mem, H97E, 0x0300u);
    put16(mem, RSTATE, 0);
    at_put16(SIS_MASTER_ADDR, 0);
    put16(mem, DISP + 0x2C, 0xFFFFu);
    put16(mem, DISP + 0x2E, 0xFFFFu);
}

/* S2: near stranger skip. */
static void v_s2(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x1A] = 4;
    poke_near(SLOT);
    put32(mem, SLOT, 0x00010000u);
    sis_shell_step(head_at(SLOT), &d);
    check(get32(mem, SLOT + 0x0C) == 0xFFF90000u, "s2 x");
    check(get32(mem, G684) == 0xFFF80000u, "s2 snap");
    check(at_u16(SIS_PREV_TILE_X_ADDR) == 0xFFFFu, "s2 g69a");
    check(get16(mem, G698) == 0xFFFFu, "s2 g696");
    check(mem[SLOT + 0x58] == 0 && mem[SLOT + 0x59] == 0, "s2 mark");
    check(mem[LATCH] == 0xFF, "s2 quiet");
    check(get32(mem, SLOT + 0x1E) == 0x00000000u, "s2 hist");
}

/* S2b: the anti-tunnel trip swaps the velocities. */
static void v_s2b(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x1A] = 1;
    put32(mem, SLOT + 0x0C, 0x02000000u);
    put32(mem, SLOT + 0x10, 0xFFF80000u);
    put32(mem, SLOT + 0x14, 0xFFF80000u);
    put32(mem, SLOT, 0x00010000u);
    put16(mem, C42, 0xFFF8u);
    put16(mem, H97E, 0x0300u);
    put16(mem, RSTATE, 0);
    at_put16(SIS_MASTER_ADDR, 0);
    put16(mem, DISP + 0x2C, 0xFFFFu);
    put16(mem, DISP + 0x2E, 0xFFFFu);
    sis_shell_step(head_at(SLOT), &d);
    check(get32(mem, SLOT) == 0 && get32(mem, SLOT + 4) == 0x10000u,
          "s2b swap");
    check(get32(mem, SLOT + 0x0C) == 0x02008000u, "s2b x");
    /* BACK TO $FFF88000, AND IT IS DERIVED THIS TIME. The comment
     * that stood here said $00018000 was the one number in the
     * collide collapse observed from the port rather than derived,
     * and told whoever came next to re-derive it from the machine.
     * Here is the derivation, and the old value was a fixture bug.
     *
     * THE FIXTURE AIMED THE QUANTIZE AT THE WRONG BASE.
     * `fx_rsp.disp` carried SIS_DISPBLOCK_ADDR, the OUTER base, while
     * the publish family counts from +$16 - the exact mistake
     * records.h warns about under sis_disp_pub. So sis_pubsplit wrote
     * its seven outputs $16 bytes low: sub_x landed on save_y's high
     * word at $400688, sub_y on the word after, the tile pair on two
     * support heights, and the slope flag on unk_0C. pub_x was $0201
     * here, so sub_x was 1 and save_y came back as $00010000 - and
     * $00010000 + the $8000 average is the $00018000 that was
     * recorded.
     *
     * WITH THE BASE GONE the publish has no base to get wrong.
     * save_y holds what sis_121b8 put there, $FFF80000, the swap arm
     * restores it and adds avg = (vel_x + vel_y) >> 1 = $8000, giving
     * $FFF88000. */
    check(get32(mem, SLOT + 0x10) == 0xFFF88000u, "s2b y");
    check(mem[SLOT + 0x1C] == 0, "s2b gate");
    check(get32(mem, SLOT) == 0x00000000u &&
          get32(mem, SLOT + 4) == 0x00010000u, "s2b fold");
}

/* S3: near primary dispatch and tail. */
static void v_s3(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x1A] = 1;
    poke_near(BASE0);
    put32(mem, BASE0, 0x00010000u);
    sis_shell_step(head_at(BASE0), &d);
    check(get32(mem, BASE0 + 0x0C) == 0xFFF90000u, "s3 repub");
    /* THE STAGED HEIGHT SURVIVES HERE, unlike s0: the slot sits at
     * $FFF80000, so the quantize answers $FFFF for both tile words -
     * which is what sis_121b8 wrote to invalidate them - the compare
     * finds no move and sis_rcaba never runs. C42 stays $FFF8.
     *
     * SO BOTH NUMBERS COME FROM THE SUB-TILE. The step takes pos_x to
     * $FFF90000, so pub_x is $FFF9 and sub_x is 1 while sub_y stays
     * 0, which makes slope 0 and takes sis_rground's FIRST arm:
     * g4 = C38 - C42 = 8, g6 = C36 - C38 = 0, and
     * (8 * 1 + 0 * 0) * $2000 + ($FFF8 << 16) is $FFF90000. The tail
     * writes that to +$14 because dz is zero and +$36 stays clear.
     *
     * The old $FFF80000 is the same expression with sub_x = 0, which
     * is what the fixture's wrong quantize base produced: sub_x was
     * being written to save_y and M69E stayed at its staged zero. See
     * s2b for the base itself.
     *
     * $0355 then follows: d4 = $FFF8 - $FFF9 + $88 = $87, avg is -8,
     * and d2 = $0300 + $FFF9 + $54 - $FFF8 = $0355. The old $0354 is
     * the same sum with the old s2. */
    check(get32(mem, BASE0 + 0x14) == 0xFFF90000u, "s3 snapz");
    check(get32(mem, BASE0 + 0x1E) == 0x00870355u, "s3 scrl");
    check(mem[BASE0 + 0x1C] == 0, "s3 gate");
    check(mem[BASE0 + 0x58] == 0 && mem[BASE0 + 0x59] == 0, "s3 mark");
    check(mem[LATCH] == 0xFF, "s3 quiet");
    check(get32(mem, BASE0) == 0x0000C000u &&
          get32(mem, BASE0 + 4) == 0x00000000u, "s3 fold");
}

/* Mark-table poke for the 29CCE dispatch: one live
 * record with centered windows and a matching height. */
static void poke_mark(uint32_t slot, uint8_t ty)
{
    mem[RCT + 0x18] = 1;
    mem[RCT + 0x1F] = ty;
    put16(mem, RCT + 0x0C, 0);
    put16(mem, RCT + 0x10, 0);
    put32(mem, RCT + 0x14, get32(mem, slot + 0x14));
}

/* S4: 3B mark with mode-2 fold. */
static void v_s4(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    /* `d.w29.nrec = 1` stood here; the count is the routine's. */
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x1A] = 1;
    poke_near(BASE0);
    put32(mem, BASE0, 0x00010000u);
    poke_mark(BASE0, 0x3B);
    sis_shell_step(head_at(BASE0), &d);
    check(mem[BASE0 + 0x58] == 0x3B && mem[BASE0 + 0x59] == 0xFF,
          "s4 mark");
    check(mem[LATCH] == 0xFF, "s4 quiet");
    check(get32(mem, BASE0) == 0x0000C000u &&
          get32(mem, BASE0 + 4) == 0x00000000u, "s4 fold");
}

/* S4b: 10 mark with fold skip. */
static void v_s4b(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    /* `d.w29.nrec = 1` stood here; the count is the routine's. */
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x1A] = 1;
    poke_near(BASE0);
    put32(mem, BASE0, 0x00010000u);
    poke_mark(BASE0, 0x10);
    sis_shell_step(head_at(BASE0), &d);
    check(mem[BASE0 + 0x58] == 0x10 && mem[BASE0 + 0x59] == 0xFF,
          "s4b mark");
    check(mem[LATCH] == 0x43, "s4b sound");
    check(get32(mem, BASE0) == 0x0000C000u &&
          get32(mem, BASE0 + 4) == 0x00000000u, "s4b calm");
}

/* Drop fixtures: parked level positions with a falling
 * z velocity and a zeroed ground. */
static void poke_drop(uint32_t slot, uint32_t zpos, uint32_t zvel)
{
    put32(mem, slot + 0x0C, 0);
    put32(mem, slot + 0x10, 0);
    put32(mem, slot + 0x14, zpos);
    put32(mem, slot + 8, zvel);
    put16(mem, C42, 0);
    put16(mem, H97E, 0x0300u);
    put16(mem, RSTATE, 0);
    at_put16(SIS_MASTER_ADDR, 0);
    put32(mem, slot + 0x2A, 0);
    put16(mem, DISP + 0x2C, 0xFFFFu);
    put16(mem, DISP + 0x2E, 0xFFFFu);
}

/* S5: latch into destroy. */
static void v_s5(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x19] = 3;
    mem[SLOT + 0x1A] = 1;
    poke_drop(SLOT, 0x00200000u, 0xFFF70000u);
    mem[QTAB] = 0xFF;
    put32(mem, SLOT + 0x2A, 0x7FFFFFFFu);
    sis_shell_step(head_at(SLOT), &d);
    check(mem[SLOT + 0x36] == 2, "s5 latch");
    check(mem[LATCH] == 0x45, "s5 sound");
    check(get32(mem, SLOT + 8) == 0xFFFFA000u, "s5 vel");
    /* ZERO, BECAUSE THE PUBLISH NOW REACHES THE CELL IT COPIES.
     * poke_drop puts the slot at the origin, so the quantize answers
     * 0 for tile_x and the falling arm copies that to +$2E. The old
     * $FFFF was the invalidate sentinel sis_121b8 writes at entry,
     * read straight back: with the fixture's quantize base $16 low,
     * nothing ever overwrote it. */
    check(get16(mem, SLOT + 0x2E) == 0u, "s5 tile");
    check(mem[SLOT + 0x18] == 0, "s5 clear");
}

/* S5b: latch into landing. */
static void v_s5b(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x1A] = 1;
    poke_drop(SLOT, 0, 0xFFF70000u);
    sis_shell_step(head_at(SLOT), &d);
    check(get32(mem, SLOT + 0x14) == 0, "s5b snap");
    check(mem[SLOT + 0x36] == 0 && mem[SLOT + 0x56] == 0, "s5b calm");
    check(mem[LATCH] == 0x5D, "s5b sound");
    check(mem[SLOT + 0x1C] == 0, "s5b gate");
}

/* S6p: landing HUD and award. */
static void v_s6p(void)
{
    struct sis_shell d;

    fresh();
    base_shell_walk(&d);
    mem[SLOT + 0x18] = 1;
    mem[SLOT + 0x1A] = 1;
    mem[SLOT + 0x1B] = 1;
    put32(mem, SLOT + 0x0C, 0x02000000u);
    put32(mem, SLOT + 0x10, 0x02000000u);
    /* ZERO, WHERE THIS STAGED $02000000, AND THE GROUND IS WHY. The
     * landing arm needs `g2 - z >= 0`, and g2 is now whatever the
     * height block holds after sis_121b8's OWN publish rebuilt it:
     * the routine writes $FFFF to the tile pair at entry, the publish
     * moves it, sis_rbab2 sees the move and calls sis_rcaba, and
     * against this fixture's unstaged walk tables the rebuild zero
     * fills. So g2 is 0 on this path - not the $0200 that `C42` used
     * to supply - and a z of $02000000 sends the arm down the falling
     * branch instead. With z at 0 the step takes it to $FFF70000, dz
     * is $90000 and clears the $80000 gate, and `g2 - z` is positive,
     * which is the arm this case is here to cover. */
    put32(mem, SLOT + 0x14, 0);
    put32(mem, SLOT + 8, 0xFFF70000u);
    /* `C42 = $0200` STOOD HERE and is dead for the reason above: the
     * rebuild overwrites all four height words before sis_rground
     * reads them. The height arithmetic is checked directly by
     * test_respawn's h0 cases. */
    put16(mem, H97E, 0x0300u);
    put16(mem, RSTATE, 0);
    at_put16(SIS_MASTER_ADDR, 0);
    /* The $FFFF tile pair stood here too. sis_121b8 writes exactly
     * that itself at $12210, so staging it said nothing. */
    put32(mem, SLOT + 0x2A, 0x02000000u);
    put32(mem, TEXTAB, TEXTAB + 8u);
    mem[TEXTAB + 8] = 0xFF;
    mem[TEXTAB + 9] = 0xFF;
    mem[TEXTAB + 10] = 0;
    mem[TEXTAB + 11] = 0xFF;
    mem[TEXTAB + 12] = 0xFF;
    mem[SCRQ] = 0xFF;
    sis_shell_step(head_at(SLOT), &d);
    check(at_b(SIS_RAM_3BA_ADDR) == 1, "s6p mask");
    check(mem[SLOT + 0xD8] == 1, "s6p award");
    /* $014B, AND sis_textpos IS THE DERIVATION: it packs
     * (pub_y - pub_x + $88) over (height + h97e + $54 - avg), with
     * the HUD record's height word taken from g694, which sis_rbab2
     * copies from the slot's +$14 word. Both publish words are $0200
     * here, so the high word is $0088 and avg is $0200, leaving
     * g694 + $0300 + $54 - $0200 = g694 + $154. The slot's ground
     * reads $FFF7 after the step, so the low word is $014B.
     *
     * The old $034B is the same sum with g694 = $01F7, which is where
     * the ground sat when this case staged z at $02000000. */
    check(get32(mem, HUD + 6) == 0x0088014Bu, "s6p pack");
    check(mem[SSPN] == 0x2A, "s6p spawn");
    check(mem[LATCH] == 0x5D, "s6p sound");
    /* The landing arm writes the ground to +$14, and the ground is
     * zero on this path - see the staging note above. */
    check(get32(mem, SLOT + 0x14) == 0u, "s6p snap");
}

int main(void)
{
    mem = calloc(MEMSZ, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem;
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    v_c0();
    v_a0();
    v_r0();
    v_n0();
    v_b0();
    v_b1();
    v_b2();
    v_b3();
    v_b4();
    v_b5();
    v_f0();
    v_f1();
    v_f2();
    v_f3();
    v_f4();
    v_f4b();
    v_f5();
    v_f5b();
    v_f5c();
    v_f6();
    v_d0();
    v_d1();
    v_d2();
    v_d3();
    v_d4();
    v_d5();
    v_d6();
    v_d7();
    v_d8();
    v_d9();
    v_d10();
    v_d11();
    v_d12();
    v_d13();
    v_d14();
    v_d15();
    v_d16();
    v_d17();
    v_d18();
    v_d19();
    v_d20();
    v_d21();
    v_d22();
    v_d23();
    v_d24();
    v_d25();
    v_d26();
    v_d27();
    v_e0();
    v_e1();
    v_e2();
    v_e3();
    v_h0();
    v_h1();
    v_h2();
    v_h3();
    v_g0();
    v_g1();
    v_g2();
    v_g3();
    v_j0();
    v_j1();
    v_j2();
    v_j3();
    v_s0();
    v_s1();
    v_s1b();
    v_s2();
    v_s2b();
    v_s3();
    v_s4();
    v_s4b();
    v_s5();
    v_s5b();
    v_s6p();
    if (failures != 0) {
        printf("%d collide checks failed\n", failures);
        free(mem);
        return 1;
    }
    printf("all collide checks passed\n");
    free(mem);
    return 0;
}
