/* Host parity tests for sis_orient (FUN_0001c014).
 * Fixtures F1 through F6 come from the independent Python model
 * in /tmp/orient_model.py: single-axis velocity, dual-axis
 * velocity, the CA-selected normalize pass, the zero-velocity
 * skip, the state-4 fill, and the two z-scale flavors. Table
 * bytes are the live ROM contents at $1EDA2, $1EE6E, $24ADE,
 * and $24B2C. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "phys.h"

#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "memmap.h"

/* STAGED AT THE REAL ADDRESSES, because sis_orient reads its four
 * tables and the level word out of the map rather than off a context.
 * They used to sit at 0x200/0x500/0x700/0x800 in a 4 KB buffer; the
 * image now spans up to the level word at $400394, about 4.2 MB,
 * demand-paged like the ones in tests/test_machine.c and
 * tests/test_slots.c, so the untouched middle costs nothing. */
#define EDA2_OFF SIS_SINETAB_ADDR
#define ETABLE_OFF SIS_INTERPTAB_ADDR
#define ADE_OFF SIS_ORITAB_ADDR
#define B2C_OFF SIS_ORIBIAS_ADDR
#define IMG_BYTES (SIS_LEVEL_ADDR + 4u)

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

static unsigned hexval(char c)
{
    if (c >= '0' && c <= '9')
        return (unsigned)(c - '0');
    return (unsigned)(c - 'a' + 10);
}

static void unpack(uint8_t *dst, const char *hex, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        dst[i] = (uint8_t)((hexval(hex[i * 2]) << 4) | hexval(hex[i * 2 + 1]));
}

static const char eda2_hex[] =
    "40003ffe3ff83fee3fe03fce3fb83f9e3f803f5e3f383f0f3ee13eaf3e7a3e40"
    "3e033dc13d7c3d333ce63c963c413be93b8d3b2e3aca3a6339f9398b391938a3"
    "382a37ae372e36aa36243599350c347b33e7334f32b53217317630d2302b2f81"
    "2ed42e242d712cbc2c032b482a8a29c929062840277826ad25e02511243f236b"
    "229421bc20e120051f261e451d631c7f1b981ab119c718dc17ef170116121521"
    "142e133b1246115010590f610e680d6e0c730b780a7c097f0881078306850586"
    "04870387028801880088ff88376d39b03bde3df8400041f843e245be478e4952"
    "4b0c4cbc4e6250005196532354aa562a57a359165a825bea5d4c5ea860000000"
    "38a443205200000036b055464f00000034bc474a4c00000032c8534b50000000"
    "30d45043540000002ee0";

static const char etable_hex[] =
    "376d39b03bde3df8400041f843e245be478e49524b0c4cbc4e62500051965323"
    "54aa562a57a359165a825bea5d4c5ea86000000038a443205200000036b05546"
    "4f00000034bc474a4c00000032c8534b5000";

static const char ade_hex[] =
    "000d000e000f0010001100120013001400150016001700180019001a001b001c"
    "001d001e001f002000210822082408260828082a082c082e0830083208340836"
    "0838083a083c083e084008420844";

static const char b2c_hex[] = "fafbfcfdfeff00000000000000";

static void put16(uint8_t *p, uint32_t off, uint16_t v)
{
    p[off] = (uint8_t)(v >> 8);
    p[off + 1] = (uint8_t)v;
}

static void put32(uint8_t *p, uint32_t off, uint32_t v)
{
    p[off] = (uint8_t)(v >> 24);
    p[off + 1] = (uint8_t)(v >> 16);
    p[off + 2] = (uint8_t)(v >> 8);
    p[off + 3] = (uint8_t)v;
}

/* Heap image: an out-of-range offset meets an ASan redzone
 * and aborts instead of landing in .bss padding. calloc keeps
 * the old zeroed-array start state. */
static uint8_t *mem_image;

static void base_tables(void)
{
    /* Only the staged spans are cleared: a 4.2 MB memset would touch
     * every page the calloc left untouched on purpose. */
    memset(mem_image + EDA2_OFF, 0, 0x400u);
    memset(mem_image + ADE_OFF, 0, 0x100u);
    memset(mem_image + SIS_LEVEL_ADDR, 0, 4u);
    unpack(mem_image + EDA2_OFF, eda2_hex, 298);
    unpack(mem_image + ETABLE_OFF, etable_hex, 82);
    unpack(mem_image + ADE_OFF, ade_hex, 78);
    unpack(mem_image + B2C_OFF, b2c_hex, 13);
}

static void base_slot(uint8_t *slot, uint32_t w0, uint32_t w1,
                      uint8_t ca, uint8_t mode)
{
    memset(slot, 0, 0x100);
    put32(slot, 0x00, w0);
    put32(slot, 0x04, w1);
    slot[0xCA] = ca;
    slot[0x1A] = mode;
    put16(slot, 0x1E, 4);
    put16(slot, 0x20, 0x20);
    put16(slot, 0x74, 0x1000);
    put16(slot, 0x76, 0x0800);
    put16(slot, 0x84, 0x0400);
    put16(slot, 0x86, 0x0200);
    put16(slot, 0x94, 0x0100);
    put16(slot, 0x96, 0x0080);
}

static void run_case(const char *label, uint8_t *slot, int state,
                     const char *want_hex, uint8_t want_ca)
{
    static uint8_t want[0x48];

    /* The level word where the ROM keeps it, which is where the port
     * reads it now that there is no `state` field to hand it. */
    mem_image[SIS_LEVEL_ADDR] = (uint8_t)((unsigned)state >> 8);
    mem_image[SIS_LEVEL_ADDR + 1] = (uint8_t)state;
    sis_orient((struct sis_player_rec *)slot);
    unpack(want, want_hex, sizeof want);
    check(memcmp(slot + 0x74, want, sizeof want) == 0, label);
    check(slot[0xCA] == want_ca, label);
}

int main(void)
{
    static uint8_t slot[0x100];

    mem_image = calloc(IMG_BYTES, 1u);
    if (mem_image == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    /* The base SIS_AT adds: on a board an address is a pointer and
     * this does not exist, and here it is the image above. */
    sis_host_image = mem_image;
    base_tables();
    check(mem_image[EDA2_OFF] == 0x40 && mem_image[EDA2_OFF + 1] == 0x00,
          "eda2-live");
    check(mem_image[ETABLE_OFF + 8] == 0x40 && mem_image[ETABLE_OFF + 9] == 0x00,
          "etable-live");
    check(mem_image[ADE_OFF + 1] == 0x0D, "ade-live");
    check(mem_image[B2C_OFF] == 0xFA, "b2c-live");

    base_slot(slot, 0x00010000u, 0x00000000u, 5, 0);
    run_case("F1-single-axis", slot, 3,
             "0ffa07fdf006f80317f7e80907fdf803"
             "04000200fc00fe000600fa000200fe00"
             "feb6ff5b014a00a5fe1101efff5b00a5"
             "00110001001f000d00030020000d0004"
             "0021001100050023", 6);

    base_slot(slot, 0x00020000u, 0x00010000u, 5, 0);
    run_case("F2-dual-axis", slot, 3,
             "0f8c07c6f074f83a1752e8ae07c6f83a"
             "03c601e3fc3afe1d05a9fa5701e3fe1d"
             "fbe5fdf2041b020ef9d70629fdf3020d"
             "00110001001f000d00030020000d0004"
             "0021001100050023", 6);

    base_slot(slot, 0x00020000u, 0x00010000u, 0, 0);
    run_case("F2b-normalize", slot, 3,
             "154c07c6eab4f83a1d12e2ee0d86f27a"
             "052b01e3fad5fe1d070ef8f20348fcb8"
             "fa60fdf205a0020ef85207aefc6e0392"
             "8010fffb001e00110002002000110004"
             "0022001000060024", 1);

    base_slot(slot, 0x00000000u, 0x00000000u, 2, 0);
    run_case("F3-zero-skip", slot, 3,
             "10000800000000000000000000000000"
             "04000200000000000000000000000000"
             "01000080000000000000000000000000"
             "001100020020000d00040021000d0004"
             "0021000d00040021", 2);

    base_slot(slot, 0x00000000u, 0x00000000u, 2, 0);
    run_case("F4-state4-fill", slot, 4,
             "0f9007c8f070f8381758e8a807c8f838"
             "039001c8fc70fe380558faa801c8fe38"
             "fbc3fde1043d021ff9a4065cfde2021e"
             "00110001001f000d00030020000d0004"
             "0021001100050023", 3);

    base_slot(slot, 0x00010000u, 0x00000000u, 5, 8);
    put16(slot, 0x94, 0x2000);
    put16(slot, 0x96, 0x1000);
    put32(slot, 0xCC, 0x0100);
    mem_image[0x100] = 0x00;
    mem_image[0x101] = 0x02;
    mem_image[0x102] = 0x15;
    mem_image[0x103] = 0xC6;
    run_case("F5-zscale-075", slot, 3,
             "14630a31eb9df5cf1e94e16c0a32f5ce"
             "04000200fc00fe000600fa000200fe00"
             "1d650eb2e29bf14e2c17d3e90eb3f14d"
             "000e00000022000d00020021000d0005"
             "0020000e0006001f", 6);

    base_slot(slot, 0x00010000u, 0x00000000u, 5, 8);
    put16(slot, 0x94, 0x2000);
    put16(slot, 0x96, 0x1000);
    put32(slot, 0xCC, 0x0100);
    mem_image[0x103] = 0xEA;
    run_case("F6-zscale-150", slot, 3,
             "14630a31eb9df5cf1e94e16c0a32f5ce"
             "04000200fc00fe000600fa000200fe00"
             "1d650eb2e29bf14e2c17d3e90eb3f14d"
             "8014fffb0026000d00020022000d0005"
             "001f80140001001d", 6);

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem_image);
        return 1;
    }
    printf("all orient tests pass\n");
    free(mem_image);
    return 0;
}
