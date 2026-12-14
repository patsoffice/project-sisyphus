/* Host tests for src/boot.c, the cartridge entry helpers, and the
 * two BIOS services behind them (FUN_00004d68 as bios_popev and
 * FUN_00004d98 as bios_vmode).
 *
 * Every expectation here was first pinned on the board by
 * tests/phosphor/diff_boot_entry.rhai, so these assert the C
 * against what the ROM answered rather than against a second
 * reading of the disassembly.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boot.h"

/* Declared rather than included: this file defines its own rd_w/wr_w
   helpers, which is why it has never included membus.h, and the two
   sets of names collide. All it needs is the base SIS_AT adds. */
extern uint8_t *sis_host_image;

/* Heap image: an out-of-range offset meets an ASan redzone and
 * aborts instead of landing in .bss padding. calloc keeps the
 * old zeroed-array start state. */
static uint8_t *mem;
static int failures;

/* The BIOS slice and the five cartridge cells, placed where a 4 KB
 * image can hold them. The slice keeps its board-relative shape:
 * ring at +2, head at +$12, tail at +$13. */
#define B_SLICE 0x0100u
#define B_OPT 0x0200u
#define B_FLAG 0x0202u
#define B_COUNT 0x0203u
#define B_TICK 0x0204u
#define B_TIMER 0x0206u

static const struct sis_boot bctx = {
    B_OPT, B_FLAG, B_COUNT, B_TICK, B_TIMER, {B_SLICE}
};

static void check(int ok, const char *label)
{
    if (ok) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
    (void)fflush(stdout);
}

static void wr_w(uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

static uint16_t rd_w(uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void base(void)
{
    memset(mem, 0, 0x1000u);
}

/* ---------------- bios_popev, BIOS $4D68 ---------------- */

static void t_popev(void)
{
    struct bios_slice s = {B_SLICE};

    /* head == tail is empty whatever the ring holds. */
    base();
    mem[B_SLICE + 0x02u] = 0x42;
    mem[B_SLICE + 0x12u] = 3;
    mem[B_SLICE + 0x13u] = 3;
    check(bios_popev(mem, &s) == -1, "4d68 empty answers -1");
    check(mem[B_SLICE + 0x12u] == 3, "4d68 empty leaves the head");

    /* One queued byte. */
    base();
    mem[B_SLICE + 0x02u] = 0x42;
    mem[B_SLICE + 0x12u] = 0;
    mem[B_SLICE + 0x13u] = 1;
    check(bios_popev(mem, &s) == 0x42, "4d68 answers the queued byte");
    check(mem[B_SLICE + 0x12u] == 1, "4d68 advances the head");

    /* The byte comes from the pre-advance head. */
    base();
    mem[B_SLICE + 0x02u + 4u] = 0x7E;
    mem[B_SLICE + 0x02u + 5u] = 0x11;
    mem[B_SLICE + 0x12u] = 4;
    mem[B_SLICE + 0x13u] = 6;
    check(bios_popev(mem, &s) == 0x7E, "4d68 reads at the pre-advance head");
    check(mem[B_SLICE + 0x12u] == 5, "4d68 head is 5 after");

    /* Slot 15 is read, then the head wraps to 0. */
    base();
    mem[B_SLICE + 0x02u + 15u] = 0x99;
    mem[B_SLICE + 0x12u] = 15;
    mem[B_SLICE + 0x13u] = 2;
    check(bios_popev(mem, &s) == 0x99, "4d68 reads slot 15");
    check(mem[B_SLICE + 0x12u] == 0, "4d68 wraps the head to 0");
}

/* ---------------- sis_100e0, cartridge $100E0 ---------------- */

static void t_100e0(void)
{
    struct bios_vmode stage;

    base();
    memset(&stage, 0, sizeof stage);
    wr_w(B_OPT, 0x1234);
    wr_w(B_TICK, 5);
    mem[B_FLAG] = 7;
    wr_w(B_TIMER, 1);
    sis_100e0(mem, &bctx, &stage);
    /* bit 7 cleared for the register write, SET for the stored byte */
    check(mem[B_SLICE] == 0xB4, "100e0 mode byte has bit 7 set");
    check(mem[B_SLICE + 1u] == 0, "100e0 clears slice+1");
    check(mem[B_SLICE + 0x16u] == 0 && mem[B_SLICE + 0x17u] == 0 &&
              mem[B_SLICE + 0x18u] == 0 && mem[B_SLICE + 0x19u] == 0,
          "100e0 clears the long at slice+$16");
    check(rd_w(B_TICK) == 6, "100e0 bumps the tick word");
    check(mem[B_FLAG] == 0, "100e0 clears the flag");
    check(rd_w(B_TIMER) == 300, "100e0 arms the timer at 300");

    /* The staged request keeps the word as passed, before the edit. */
    check(stage.n == 1, "100e0 stages one video request");
    check(stage.entry == BIOS_VMODE, "100e0 stages the 4D98 entry");
    check(stage.mode == 0x1234, "100e0 stages the unedited mode word");
    check(stage.aux == 0, "100e0 stages the zero second argument");

    /* A low byte that already has bit 7 set is unchanged. */
    base();
    memset(&stage, 0, sizeof stage);
    wr_w(B_OPT, 0x00FF);
    wr_w(B_TICK, 0);
    sis_100e0(mem, &bctx, &stage);
    check(mem[B_SLICE] == 0xFF, "100e0 mode byte for an option of FF");
    check(rd_w(B_TICK) == 1, "100e0 tick from 0 to 1");
}

/* ---------------- sis_10146, cartridge $10146 ---------------- */

/* Stage one queued byte and the three cells, then poll. */
static void poll_with(uint8_t ev, uint16_t timer, uint8_t flag,
                      uint8_t count)
{
    base();
    mem[B_SLICE + 0x02u] = ev;
    mem[B_SLICE + 0x12u] = 0;
    mem[B_SLICE + 0x13u] = 1;
    wr_w(B_TIMER, timer);
    mem[B_FLAG] = flag;
    mem[B_COUNT] = count;
    sis_10146(mem, &bctx);
}

static void t_10146(void)
{
    /* Empty ring: nothing moves. */
    base();
    mem[B_SLICE + 0x12u] = 0;
    mem[B_SLICE + 0x13u] = 0;
    wr_w(B_TIMER, 9);
    mem[B_FLAG] = 4;
    mem[B_COUNT] = 7;
    sis_10146(mem, &bctx);
    check(rd_w(B_TIMER) == 9, "10146 empty leaves the timer");
    check(mem[B_FLAG] == 4, "10146 empty leaves the flag");
    check(mem[B_COUNT] == 7, "10146 empty leaves the count");

    /* Timer armed and the byte is 255. */
    poll_with(0xFF, 9, 4, 7);
    check(rd_w(B_TIMER) == 0, "10146 clears the timer on FF");
    check(mem[B_FLAG] == 4, "10146 FF leaves the flag");
    check(mem[B_COUNT] == 7, "10146 FF leaves the count");

    /* Timer armed, byte not 255: falls through to the flag arm. */
    poll_with(0x10, 9, 0, 7);
    check(rd_w(B_TIMER) == 9, "10146 keeps the timer for a non-FF byte");
    check(mem[B_COUNT] == 8, "10146 bumps the count");

    /* Timer clear, flag set, byte a multiple of 8. */
    poll_with(0x08, 0, 4, 7);
    check(mem[B_FLAG] == 0, "10146 clears the flag on a multiple of 8");
    check(mem[B_COUNT] == 0, "10146 clears the count too");

    /* Same but not a multiple of 8: this pair pins the "& 7". */
    poll_with(0x09, 0, 4, 7);
    check(mem[B_FLAG] == 4, "10146 keeps the flag for 9");
    check(mem[B_COUNT] == 8, "10146 bumps the count for 9");

    /* The count is a byte: 255 wraps. */
    poll_with(0x09, 0, 0, 0xFF);
    check(mem[B_COUNT] == 0, "10146 count wraps at 255");

    /* An armed timer does NOT swallow a multiple-of-8 event: the
     * two tests are separate falls-through, so the flag arm still
     * runs. The board vector for this is "10146 timer other". */
    poll_with(0x08, 9, 4, 7);
    check(rd_w(B_TIMER) == 9, "10146 armed timer survives a non-FF byte");
    check(mem[B_FLAG] == 0, "10146 flag still clears under an armed timer");
}

int main(void)
{
    mem = calloc(0x1000u, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem;
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    t_popev();
    t_100e0();
    t_10146();
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        return 1;
    }
    printf("all boot tests pass\n");
    free(mem);
    return 0;
}
