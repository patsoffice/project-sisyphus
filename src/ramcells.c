/* The host side of the work-RAM record: real objects standing in for
 * the board's fixed cells.
 *
 * Empty on the cartridge. There sys1.ld assigns each run its absolute
 * address and allocates nothing, so a definition here would be a
 * second one at a different place - the link would take whichever it
 * saw first and the port would write to a cell no board has.
 */
#include "ramcells.h"

#ifndef __m68k__

uint8_t sis_ram_006[6];

#endif
