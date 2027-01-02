/* Sisyphus cartridge/BIOS seam.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The motherboard BIOS owns $000000-$007FFF and the cartridge
 * reaches it through the low jump table ($112 is the formatter
 * entry). The setup path calls four such services, and they do
 * not all deserve the same treatment:
 *
 * - Services whose whole effect lands in cartridge work RAM are
 *   modeled here, because cartridge code reads the result back.
 *   $3874 formats into the caller's buffer and $28F28 then scans
 *   that buffer; $255A fills a descriptor the cartridge owns.
 *   Modeling them is what lets a host vector and a ROM
 *   differential compare the same bytes on both sides.
 * - Services that drive the hardware are staged, not modeled.
 *   $2572 and $3520 blit into video RAM at $A03000 out of BIOS
 *   ROM tables ($7294/$72A0/$72A5/$72AC) and BIOS RAM at
 *   $401F3A/$401F42. That is not above the cartridge's 8 KB - it
 *   is the top slice of it, which the BIOS owns. None
 *   of that is cartridge state, so the port records the request
 *   and the board's own BIOS performs it. A differential asserts
 *   the descriptor the request points at, never the video words.
 *
 * This is the sis_sound pattern applied to a second kind of
 * handoff: the address of every staging point is the caller's to
 * choose, so nothing here hardcodes a RAM layout.
 */
#ifndef SISYPHUS_BIOS_H
#define SISYPHUS_BIOS_H

#include <stddef.h>
#include <stdint.h>

#include "membus.h"  /* sis_ptr, for the descriptor's string pointer */
#include "romabi.h"  /* SIS_BE_STRUCT and SIS_CT_ASSERT */

/* THE SEVEN-BYTE BLIT DESCRIPTOR, as $255A fills it and $2572 reads
 * it. Two map cells are one of these: sis_textdesc at $40041C, which
 * the text family uses, and sis_blitdesc at $400434, which $286EE
 * does. The BIOS owns the layout, so the type lives here beside the
 * model of the routine that writes it rather than with the cartridge's
 * own records.
 *
 * +$2 IS A POINTER TO STORAGE ELSEWHERE, not an inline string: $28E3C
 * reads it with a `move.l` and hands it to the formatter as the buffer
 * to write into. The link byte at +$6 is the BIOS's own and $255A
 * clears it; +$3..+$5 are the rest of the pointer.
 *
 * PACKED, AND THE POINTER CARRIES NO SIS_BE OF ITS OWN, which is the
 * one place this record differs from every record in mobrec.h. Seven
 * bytes is an odd number, and SIS_BE is `aligned(2)`, which raises the
 * whole struct's alignment and rounds its size up to eight however
 * tightly the fields themselves are laid out. Packing the struct gives
 * every field alignment 1 instead, which is what the pointer at an odd
 * offset needed SIS_BE for. recmap.h's length assert is what catches
 * getting this wrong: the map says seven bytes and sis_blitdesc is
 * eleven on from here. */
struct bios_desc_rec {
    uint8_t col;      /* +$0 */
    uint8_t row;      /* +$1 */
    sis_ptr text;     /* +$2  char *, into cartridge RAM */
    uint8_t link;     /* +$6  cleared by $2566 */
} __attribute__((packed)) SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct bios_desc_rec) == 7);
SIS_LAYOUT_ASSERT(offsetof(struct bios_desc_rec, text) == 2);
SIS_LAYOUT_ASSERT(offsetof(struct bios_desc_rec, link) == 6);

/* The format selector the cartridge passes to $3874. All three
 * call sites ($286EE, $28E3C, $28EB2) pass 'd'; the b/o/x/X/s
 * paths of the BIOS routine are never asked for, so only the
 * decimal one is modeled. */
#define BIOS_FMT_D 0x64u

/* Flag byte values $3874 distinguishes on the decimal path.
 * ZEROS pads the field with '0' and suppresses the thousands
 * separators; BLANK pads with ' ', drops leading zeros but holds
 * their column, and inserts separators; LEFT pads with ' ' and
 * closes up the leading-zero columns instead of holding them. */
#define BIOS_FMT_BLANK 0u
#define BIOS_FMT_ZEROS 1u
#define BIOS_FMT_LEFT 2u

/* BIOS $3874, decimal path: write `value` into the NUL-ended
 * field at `buf` right-aligned in `width` digits, per `flags`.
 *
 * The field is wider than `width` whenever separators can appear:
 * the routine adds (width - 1) / 3 columns for them unless flags
 * is ZEROS. Ten digits is the ceiling, since the divisor table
 * runs 1e9 down to 10 and the units digit follows the loop, and
 * `width` picks the first divisor rather than bounding the field.
 *
 * Negative values are out of domain. The decimal path has no sign
 * handling (that belongs to the 's' format), so it would emit the
 * low byte of the value plus '0'. Every cartridge call site feeds
 * it a clamped non-negative count. */
void bios_fmt_dec(uint32_t buf, int32_t value,
                  uint8_t flags, uint8_t width);

/* BIOS $255A: stage the two position bytes of the descriptor at
 * `desc` and clear its +6 link byte. */
void bios_desc(uint32_t desc, uint8_t x, uint8_t y);

/* Which blitter a staged request names. The values are the BIOS
 * entry addresses, so a staged record says plainly which service
 * the cartridge asked for. */
#define BIOS_BLIT_WORDS 0x2572u
#define BIOS_BLIT_GLYPH 0x3520u

/* One staged blit request: the BIOS entry, the descriptor it
 * reads, and the word argument. `n` counts the requests a call
 * made, so a host vector can assert that a routine asked once
 * and with what. */
struct bios_blit {
    uint32_t entry;
    uint32_t desc;
    uint16_t arg;
    unsigned int n;
};

/* Ask for a blit. THE RECORD IS A HOST WITNESS AND NOTHING ELSE, so
 * the cartridge does not carry it.
 *
 * ATARI STAGES NOTHING. $11654 is `PEA length; PEA descriptor; JSR
 * $142; ADDQ.L #8`: the arguments go on the stack and no RAM is
 * touched. bios_perform builds its own args[] as a local, so a thunk
 * never reads a stage either. Nothing in src/ reads one, and - despite
 * what the note here used to claim - NO BOARD DIFFERENTIAL NAMES ONE
 * either: every assertion on these lives in tests/test_boot.c,
 * test_round.c and test_score.c, which are host builds.
 *
 * WHY IT MATTERS WHERE THEY LIVE. Eleven of these records, 154 of the
 * 254 bytes .bss had in sis_work_free, were written on the board and
 * read by nobody, and they pushed .bss past $401D42, where ATARI'S OWN
 * STACK is. That bought an address error at frame 319 inside
 * sis_tsearch, reading an odd address in the Slapstic window, which
 * looks like a banking fault and is not one. See the STACK_FLOOR note
 * in tools/memmap.py.
 *
 * So on the cartridge the stage argument is dropped before it is ever
 * evaluated, which is what lets the object not exist there at all. */
#ifdef __m68k__
void bios_blit_now(uint32_t entry, uint32_t desc, uint16_t arg);
#define bios_stage_blit(stage, entry, desc, arg) \
    bios_blit_now((entry), (desc), (arg))
#else
void bios_stage_blit(struct bios_blit *stage, uint32_t entry,
                     uint32_t desc, uint16_t arg);
#endif

/* One staged sound request, the $2B50 service's three longs. Same
 * shape as bios_blit above and for the same reason: `n` counts the
 * requests a call made, so a host vector can assert that a routine
 * asked once and with what. */
struct sis_2b50_call {
    uint32_t a;
    uint32_t b;
    uint32_t c;
    unsigned int n;
};

/* Record a sound request, and on a board make it. $1815A's were
 * WITNESSED ONLY until this existed, which is what kept that
 * routine and $17F66 above it out of ROM3: substituting either
 * would have silenced attract. */
void bios_stage_sound(struct sis_2b50_call *stage, uint32_t a,
                      uint32_t b, uint32_t c);

/* Video addressing, BIOS $37E4 and $3784. Both turn a column and
 * row into a video word address, and $3784 then stores one word.
 * These are modeled rather than staged, unlike the blitters
 * above: the whole of each one is an address computation and a
 * store, with no BIOS logic behind it, so a port can reproduce
 * the address and a differential can compare the words written.
 *
 * The layout depends on the BIOS mode word. Clear, the screen is
 * row major with 64 words to the row; set, it is the rotated
 * layout an upright monitor wants, counting rows down from $29.
 * The column shift is a byte from a BIOS table, indexed by the
 * mode word doubled: 0 in the row-major layout and 6 in the
 * rotated one.
 *
 * THE THREE ADDRESSES ARE CONSTANTS, not fields. They were fields
 * "so a host fixture can place them in its own image", which is the
 * same reason sis_bounce kept a `disp` and sis_supflags kept its two
 * bases - and the same reason dissolved the same way: the fixtures
 * stage the real addresses now, as every absolute-reading block in
 * the suite already did. Only one struct bios_video was ever built
 * in shipped code, rom3.c's, so there was one value and it was a
 * fact about the board.
 *
 * Column and row are the low bytes of their arguments,
 * sign-extended, and the value and attribute are words. */
#define BIOS_VBASE 0xA03000u    /* $37F0, the video window */
/* Named VMODE_CELL because BIOS_VMODE below is already the mode
 * -setting ENTRY at $4D98 that $100E0 stages; this is the word
 * that service leaves behind, which $37F6 reads. */
#define BIOS_VMODE_CELL 0x401F42u
#define BIOS_VSHTAB 0x72A5u     /* $3820 reads (0x1,A0,D1) from $72A4 */

/* The BIOS-owned slice at the top of the shared 8 KB work RAM.
 * These three services are MODELLED rather than staged, by the
 * rule above: their whole effect lands in RAM the cartridge
 * reads back, and none of them touches video or sound hardware.
 * Each address is a field so a host fixture can place the slice
 * in its own image; on the board they are the $401Fxx cells
 * named against each one. */
struct bios_state {
    uint8_t **ctl;   /* &$401FFC: the CELL, whose long is the block */
    uint32_t cred;   /* $401FF7, the byte spent first */
    uint32_t spare;  /* $401FF5, the byte spent after it */
    uint32_t ticks;  /* $401FF8, the running tick count */
    uint32_t stamp;  /* $401F82, the previous timestamp */
    uint32_t flags;  /* $401F81, the accounting flag byte */
};

/* BIOS $3F3E: read the control descriptor and classify it.
 *
 * Chases the long at `ctl`, then compares the byte at +$0A with
 * the ONE'S COMPLEMENT of the byte at +$0B; a mismatch makes the
 * working value 0 rather than failing. Answers 0 when that value
 * is $E0 or over UNSIGNED, and otherwise (value & 3) + 1 - so the
 * result is 0 or 1 to 4. A mismatched pair answers 1, since it is
 * forced to 0 and 0 is under the bound. */
int32_t bios_classify(const struct bios_state *s);

/* BIOS $4008: spend `n` from the two credit bytes.
 *
 * Answers 1 immediately when bios_classify reads 0, leaving the
 * bytes alone. Otherwise answers 0 without spending anything if
 * the two bytes together hold less than `n`. Spending takes from
 * `cred` first, one at a time, while `n` is still positive signed
 * AND that byte is still NON-ZERO - $403E is tst.b then bls, and
 * tst.b clears the carry, so that test reduces to beq and $80 is
 * spent like any other value. Whatever is left comes off `spare`
 * in one subtraction. Answers 1. */
int32_t bios_spend(const struct bios_state *s, int32_t n);

/* BIOS $43D6: accumulate elapsed ticks, then latch new flags.
 *
 * Replaces `stamp` with the current `ticks` and takes the
 * difference. Adds it to the long at `stamp`+4 when bit 0 of the
 * OLD flag byte is set, to `stamp`+8 when bit 1 is set, and to
 * `stamp`+12 always. Then stores `flags` and answers the address
 * of the first of those three longs - $401F86 on the board. */
uint32_t bios_account(const struct bios_state *s,
                      uint8_t newflags);

uint32_t bios_vaddr(int8_t col, int8_t row);
void bios_vpoke(int8_t col, int8_t row, uint16_t value,
                uint16_t attr);

/* BIOS $2ABC: erase every glyph string in a descriptor chain.
 *
 * For each link, clears one video word per non-NUL byte of the
 * string the +2 long points at, starting at the address
 * bios_vaddr gives for the +0 column and +1 row and stepping by
 * the per-mode advance from `adv`. Follows the +8 link while the
 * SIGNED byte at +6 plus the word at `limit` exceeds 1.
 *
 * Modelled rather than staged, like $37E4 and $3784 and for the
 * same reason: its whole body is that address computation and a
 * clr.w, with no BIOS logic behind it - it reproduces the address
 * $37E4 already models and writes zeros, so a differential can
 * compare the words. The glyph blitters $2572 and $3520 stay
 * staged, because they render out of BIOS font tables.
 *
 * On the board `adv` is $72A0 and `limit` is $401F00. */
struct bios_erase {
    /* NO nested video: bios_vaddr names the three cells itself. */
    uint32_t adv;
    uint32_t limit;
};

void bios_erase(const struct bios_erase *e, uint32_t desc);

/* BIOS $2678: deregister a descriptor, then erase it.
 *
 * Scans all four longs at `tab` for one equal to `desc`, clearing
 * both that slot and the parallel byte at `flags` on every hit -
 * $26AA runs the loop to the end, so there is no early exit and a
 * descriptor sitting in two slots is cleared from both. Then runs
 * bios_erase on it and answers 1, always.
 *
 * On the board `tab` is $401F04 and `flags` is $401F1C. */
struct bios_dereg {
    uint32_t tab;
    uint32_t flags;
    struct bios_erase er;
};

int32_t bios_dereg(const struct bios_dereg *d, uint32_t desc);

/* BIOS $383A: store one word into the text layer by flat index.
 *
 * $3842 adds index*2 to the base and stores, with no mode word
 * and no shift table - this is the raw cell writer, where
 * bios_vpoke above is the one that turns a column and row into an
 * address. The value arrives as a long and only its low word is
 * taken, which is what $383E reads at sp+10. */
void bios_tpoke(uint32_t base, int32_t index, uint16_t value);

/* BIOS $31D0: bring up the text layer and the BIOS's own cells.
 *
 * Sets the mode word from the config byte - non-zero means the
 * rotated layout - but only if the cartridge signature is in
 * place: $31E6 compares the word at $10000 against $4EF9, the
 * "jmp" opcode every cartridge starts with, and clears the mode
 * when it does not match. Then it blanks five BIOS words, the
 * four registration slots and their flag bytes (the same table
 * bios_dereg scans), and the whole text layer.
 *
 * Modelled, not staged: every write lands in RAM the cartridge
 * reads back, or in the text layer a differential can compare.
 *
 * On the board the config byte is $10072, the signature $10000,
 * the mode word $401F42, the five cells $401F00, $401F3A,
 * $401F02, $401F3C and $401F3E, the slots $401F04 and $401F1C,
 * and the text layer $A03000 up to but not including $A03F00. */
struct bios_vinit {
    uint32_t cfg;
    uint32_t sig;
    uint32_t mode;
    uint32_t cells[5];
    uint32_t tab;
    uint32_t flags;
    uint32_t vid;
    uint32_t vidend;
};

void bios_vinit(const struct bios_vinit *t);

/* BIOS $41C8: unpack one high-score entry into a scratch record.
 *
 * The table is five bytes an entry, thirty bytes into the block
 * the long at `ctl` points at, and the answer is written into the
 * record at `rec`: a 24-bit score big-endian across the first
 * three bytes, then three initials unpacked from the base-40
 * value the last two hold.
 *
 * Each base-40 digit becomes a character: 0 is a space, 1 to 26
 * add 64 for 'A' to 'Z', and 27 and up add 21, which puts 27 to
 * 36 on '0' to '9' and the three above that on ':', ';' and '<'.
 * They are written back to front, so the most significant digit
 * lands first.
 *
 * $41C8 does NOT write a terminator after the three characters.
 * Callers that copy the initials out stop on a NUL, so the byte
 * at `rec`+7 has to be zero already - on the board the BIOS owns
 * that buffer and leaves it so.
 *
 * Answers `rec`, or 0 when the index is past 9 - $41E4 compares
 * UNSIGNED, so a negative index is far past it rather than short.
 *
 * On the board `ctl` is $401FFC and `rec` is $401F7A. */
struct sis_hiscore_rec;
struct sis_hiscore_rec *bios_hiscore(uint8_t *const *block,
                                     struct sis_hiscore_rec *rec,
                      int32_t index);

/* The BIOS slice the entry helpers share, $401F44 on the board.
 * Laid out as the two services below read it:
 *
 *   +$00  the mode byte $4D98 leaves, always with bit 7 set
 *   +$01  cleared by $4D98
 *   +$02  sixteen bytes of event ring
 *   +$12  ring head
 *   +$13  ring tail
 *   +$16  a long $4D98 clears
 *
 * One address, as a field, because a host fixture places the slice
 * wherever its image has room. */
struct bios_slice {
    uint32_t base;
};

/* BIOS $4D68, reached from the cartridge as $178. Pops one byte
 * from the event ring and answers it, or -1 when the ring is
 * empty.
 *
 * Empty is head == tail, so a ring holding sixteen entries is
 * indistinguishable from one holding none; the BIOS never fills it
 * that far and neither should a fixture.
 *
 * Two orderings matter and are pinned by diff_boot_entry.rhai. The
 * head is advanced BEFORE the wrap is decided, and the wrap test
 * reads the ORIGINAL head: $4D7E compares the pre-increment value
 * against 15 and clears the cell when it is not below, so slot 15
 * is read and the head lands on 0. The byte itself is read at the
 * original head as well.
 *
 * $4D8A sign-extends the head byte before indexing, as every other
 * index in this ROM does. A head above 127 therefore reads BELOW
 * the ring. The BIOS keeps the head under 16, so this is reachable
 * only from a corrupt slice, but the port reads it the same way. */
int32_t bios_popev(const struct bios_slice *s);

/* BIOS $4D98, reached from the cartridge as $254. Sets the video
 * mode word and seeds the slice.
 *
 * Staged rather than modelled for its hardware half, like the
 * blitters above: $4DA6 and $4DC4 write $860000 and $4DAC writes
 * $FE0000, none of which a port can reproduce or read back. The
 * RAM half IS modelled, because the cartridge reads those three
 * cells afterwards.
 *
 * Bit 7 is the subtlety. It is CLEARED for the first write to
 * $860000 and SET for both the byte left at +$00 and the second
 * write, so the cell never holds the word that was passed in. Only
 * the low words of the two longs the caller pushes are used. */
#define BIOS_VMODE 0x4D98u

/* The two services $28788 calls for effect only every frame, at
 * $2E18 and $4CA0 through the low table's $148 and $15A. Neither
 * answer is read. They live here rather than in vblank.h because
 * bios_stage_blit has to name them to perform them, and bios.c
 * cannot reach up into vblank.h. */
#define BIOS_VBL_A 0x2E18u
#define BIOS_VBL_B 0x4CA0u

struct bios_vmode {
    uint32_t entry;
    uint16_t mode;
    uint16_t aux;
    unsigned int n;
};

void bios_vmode(const struct bios_slice *s,
                struct bios_vmode *stage, uint16_t mode, uint16_t aux);

/* BIOS $3F78: turn credits into units and report a budget.
 *
 * A cost of 0 from bios_classify short-circuits to 24 with nothing
 * touched. Otherwise, while `cred` is at least the cost, one
 * cost's worth moves from `cred` to `spare`; then `spare` clamps
 * at 25 and the answer is (spare * 12) / cost.
 *
 * $3F96 is a cmp.w with BCS, so the loop test is UNSIGNED, and
 * $3FAC is a cmpi.b with BLS, so a spare of exactly 25 is left
 * alone rather than rewritten. */
int32_t bios_budget(const struct bios_state *s);

/* BIOS $3FC6: can `n` players start, and if so, pay.
 *
 * n times the cost being zero answers 1 with nothing spent.
 * Otherwise bios_budget runs - which itself moves credits - and
 * its answer is compared against n * 12 with a SIGNED blt. A short
 * budget answers 0 and spends nothing further, though the credits
 * bios_budget already moved stay moved. Enough answers 1 after
 * taking n * cost back off `spare`.
 *
 * $3FD6 is a mulu.w and the product is truncated to a WORD before
 * the zero test, so a cost and count that multiply to a multiple
 * of 65536 take the free path. */
int32_t bios_afford(const struct bios_state *s, int32_t n);

/* BIOS $472A, reached from the cartridge as $1CC: start a game.
 *
 * An argument of 0 is handed to bios_budget and its answer
 * returned. Above 2 it refuses with 0 - $4740 is a cmp.l with BCC,
 * so the bound is UNSIGNED and a negative argument is enormous
 * rather than small. Otherwise it pays through bios_afford, picks
 * flags of 3 for two players and 1 for one, calls bios_account,
 * and writes through the address that answered MINUS FOUR: the
 * tick long into that cell, and zero into the two longs above it.
 * Answers 1.
 *
 * bios_account answers `stamp`+4, so the three cells written are
 * `stamp`, `stamp`+4 and `stamp`+8 - the timestamp and the two
 * accumulators it had just added to, reset for a new game. */
int32_t bios_startgame(const struct bios_state *s, int32_t n);

/* BIOS $4790, reached from the cartridge as $19C: fold a finished
 * game into the operator audit block.
 *
 * STAGED rather than modelled, by the rule at the top of this
 * header - and the one service where that rule was settled on the
 * board instead of argued. Everything $4790 writes is BIOS-owned:
 * the play-time histogram at ($401FFC)+$50, the audit counters
 * under ($401FFC), the dirty-page mask at $401F5E, the two
 * accumulators at $401F86 and $401F8A, and the carry cells at
 * $401F8E and $401F92. The only counters the cartridge reads back
 * are $B and $C, the credit state, which the $795A descriptor table
 * places at ctl+$0A through ctl+$0D - disjoint from the offsets 3,
 * 4, 6, 7, $0E, $0F and $10 that $4790 writes, though $4442's
 * counter-6 path comes within one byte of them at ctl+9.
 * diff_4790.rhai holds a write-watch on all four credit bytes
 * across a two-player fold and asserts no hit, so the port may
 * witness this call rather than perform it - the same handoff the
 * $2572 and $3520 blitters get.
 *
 * SEVEN long arguments, at fp+$08 through fp+$20. The record keeps
 * them in that order, which is also the order a caller pushes them
 * in reverse:
 *
 *   [0] fp+$08  player one's value; the board raises the row's
 *               big-endian high-water mark to (v + $80) >> 8
 *   [1] fp+$0C  player one's row, clamped to ($1006F & 7) - 1
 *   [2] fp+$10  player two's value, the same way
 *   [3] fp+$14  player two's row, clamped the same way
 *   [4] fp+$18  a tally added into audit counter 7
 *   [5] fp+$1C  a tally added into audit counter 8
 *   [6] fp+$20  a tally added into audit counter 9
 *
 * Both call sites are live and they differ. $11476, in the setup
 * machine, pushes seven zero longs and pops $1C; that request is
 * inert on the board, which is diff_4790.rhai's first vector.
 * $11272, in the master machine, pushes ($4000D4) and its player
 * index, then ($4001B6) and its index, then the sign-extended bytes
 * at $400654, $400656 and $400658.
 *
 * Which row a value lands in, and which bucket within it, the board
 * decides from the config byte at $1006F and the minute table at
 * $7974. None of that is reproduced here: the staged record is the
 * whole of the port's contract. The arithmetic is written down in
 * diff_4790.rhai alone, so that whoever wires these two call sites
 * can see what the board does with what they pass. */
#define BIOS_AUDIT 0x4790u

#define BIOS_AUDIT_ARGS 7u

struct bios_audit {
    uint32_t entry;
    uint32_t arg[BIOS_AUDIT_ARGS];
    unsigned int n;
};

/* Record an audit fold. `args` holds the seven longs in fp order.
 * The board's BIOS does the work; here the call is only witnessed. */
void bios_stage_audit(struct bios_audit *stage,
                      const uint32_t args[BIOS_AUDIT_ARGS]);

/* BIOS $2A24, reached from the cartridge as $100: blit a descriptor
 * and register it in the four BIOS slots. $11654 calls it six
 * times, three per flavour.
 *
 * HALF STAGED AND HALF MODELLED, like $4D98 above and for the same
 * kind of reason. $2A3C calls $2572, which renders out of BIOS font
 * tables into video RAM, so that half is recorded through the same
 * struct bios_blit the blitters use. The registration IS modelled,
 * because those four slots are the table $2678 scans and $31D0
 * blanks - both already here, both reachable from the cartridge -
 * so the cartridge reads this back.
 *
 * THE BLIT IS UNCONDITIONAL AND COMES FIRST. $2A3C runs before the
 * search at $2A46, so a full table still stages a request and only
 * then answers 0. Looking for a free slot before staging would be
 * wrong, and diff_2a24.rhai's fourth vector pins it.
 *
 * `dst` and `attr` are WORDS even though every ROM caller pushes
 * longs: $2A2C reads $16(A7) and $2A30 reads $1A(A7), the low words
 * of the second and third. The high halves are discarded, so
 * $11654's `$3000 - shift` arrives as a word.
 *
 * $2A34 sign-extends `dst` before pushing it for $2572 while $2A88
 * stores the bare word, so on the board a `dst` with bit 15 set
 * reaches the blitter as a negative long and the slot as $FFFF.
 * The staged record keeps the word, which loses nothing: the long
 * is exactly its sign extension.
 *
 * Answers 1 for the first free slot, or 0 with nothing registered
 * when all four are taken. $2A4E tests the flag byte for NON-ZERO,
 * so any value busies a slot and not only the 2 this writes.
 *
 * EACH FIELD IS THE TABLE, not its address. The six are typed cells
 * ($401F04, $401F1C, $401F14, $401F20, $401F28, $401F30), so on the
 * board these are absolute symbols at those addresses and on a host
 * they are the same storage the port and its vectors both name. The
 * indirection stays so a fixture can still hand over four slots of
 * its own. */
struct bios_reg {
    uint32_t *tab;   /* four longs: the descriptor */
    uint8_t *flags;  /* four bytes: 2 when taken */
    uint16_t *dest;  /* four words: the destination */
    uint16_t *attr;  /* four words: the attribute */
    uint16_t *zero;  /* four words, cleared */
    uint8_t *live;   /* four bytes, set to 1 */
};

/* Same split as bios_stage_blit above, and for the same reason. */
#ifdef __m68k__
int32_t bios_register_now(const struct bios_reg *r, uint32_t desc,
                          uint16_t dst, uint16_t attr);
#define bios_register(r, stage, desc, dst, attr) \
    bios_register_now((r), (desc), (dst), (attr))
#else
int32_t bios_register(const struct bios_reg *r,
                      struct bios_blit *stage, uint32_t desc,
                      uint16_t dst, uint16_t attr);
#endif

/* BIOS $40D8, reached from the cartridge as $1A8: read one
 * operator audit counter.
 *
 * MODELLED, not staged, and this is the counterpart to $4790's
 * decision. $4790 only WRITES counters the cartridge never looks
 * at, so it is witnessed; this one is how the cartridge reads coin
 * and credit state back - the cold-boot init $1464A puts counters
 * $B and $C into $4003DE and $4003DC - so the answer has to be
 * reproduced.
 *
 * A descriptor table, $795A on the board, drives all of it with
 * two bytes per counter:
 *
 *   byte 0  low five bits are the OFFSET into the control block,
 *           top three bits pick the packing
 *   byte 1  a secondary index; below $40 it names one more byte at
 *           ctl+$14+index which is appended to the value
 *
 * The packing bits are tested AFTER the byte is masked with $E0,
 * so they are bits 7, 6 and 5 of that mask:
 *
 *   bit 7   v = (ctl[off] << 8) | ctl[off+1]          16 bits
 *   bit 6   v = (ctl[off] << 4) | (ctl[off+1] >> 4)   12 bits high
 *   bit 5   v = ((ctl[off] & $F) << 8) + ctl[off+1]   12 bits low
 *   none    v = ctl[off]                             one byte
 *
 * THREE SPECIAL CASES:
 *
 *   Counter $D is not a counter at all. $0040F2 answers the
 *   SIGN-EXTENDED config byte and never touches the block; on
 *   Marble that byte is $E3, so the answer is NEGATIVE.
 *   Above $D answers -1, and $004106's cmp.l with bcc makes the
 *   bound UNSIGNED, so a negative request is enormous rather than
 *   small and answers -1 as well.
 *   Counter $B alone is shifted back down eight at $0041B4, which
 *   undoes its 16-bit packing and leaves just ctl[$0A]. That is
 *   the credit counter, and $4442 stores it as a value plus its
 *   one's complement, so the half this discards is a check byte
 *   rather than data.
 *
 * On the board the control long is $401FFC, the table $795A and
 * the config byte $1006F. Each is a field so a host fixture can
 * place them in its own image. */
struct bios_counter {
    uint8_t **ctl; /* &$401FFC: the CELL, whose long is the block */
    uint32_t tab;  /* $795A, two descriptor bytes per counter */
    uint32_t cfg;  /* $1006F, what counter $D answers */
};

int32_t bios_counter(const struct bios_counter *c,
                     int32_t n);

#endif /* SISYPHUS_BIOS_H */
