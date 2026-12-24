/* Round setup: the pair that arms the player slots for a round.
 * See src/setup.h for what this module is and why it exists. */
#include "setup.h"

#include "membus.h"
#include "memmap.h"
#include "records.h"
#include "sysctl.h"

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
 * abut their neighbors exactly. See tools/memmap.py.
 *
 * THE COUNT COMPARES SIGNED, matching $10472's CMP.W, and the dead
 * arm leaves +$1A alone. Lands in .text.atl: chunk B holds the rest
 * of slots.o and is nearly full, so sys1.ld deals this routine a
 * slice of the chunk G slack. */
SIS_PLACE(".text.atl")
void sis_slotreset(void)
{
    int16_t n = (int16_t)rd_be16(SIS_AT(SIS_NSLOTS_ADDR));
    unsigned int c;

    for (c = 0; c < 2; c++) {
        uint8_t *s = SIS_AT(SIS_SLOTS_ADDR + c * 0xE2u);

        wr_be32(s + 0xBC, 0);
        wr_be16(s + 0xD2, 0);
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
    wr_be32(SIS_AT(SIS_RAM_010_ADDR), 0);
    *SIS_AT(SIS_RAM_3E8_ADDR) = 1;
    *SIS_AT(SIS_RAM_398_ADDR) =
        (uint8_t)(*SIS_AT(SIS_RAM_3DC_ADDR) & 0x30u);
    *SIS_AT(SIS_RAM_654_ADDR) = 0;
    *SIS_AT(SIS_RAM_654_ADDR + 2u) = 0;
    *SIS_AT(SIS_RAM_654_ADDR + 4u) = 0;
}
