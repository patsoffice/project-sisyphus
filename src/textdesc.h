/* THE CARTRIDGE'S TEXT DESCRIPTORS.
 *
 * A descriptor is the twelve-byte record the cartridge hands the BIOS
 * to put a string on the screen. bios.h's struct bios_desc_rec is the
 * BIOS's own seven-byte view of the same bytes; this is the cartridge
 * side, which carries five more.
 *
 * Atari's run at $22852-$22E8D holds 133 of them and the map names the
 * ones our code reaches. They are data the original source declared,
 * so they are declared here too rather than read out of Atari's bytes.
 *
 * THE FIELDS ARE C POINTERS, not addresses. A descriptor points at a
 * string and at the next descriptor, and on the cartridge a pointer is
 * the four bytes the BIOS reads, laid down by the linker. That is what
 * moves a string out of Atari's bytes and into our image: the pointer
 * names our object, so our object is what has to be there.
 *
 * THE LOOSE STRING TABLES AT THE BOTTOM ARE THE SAME DATA WITHOUT THE
 * RECORD. $22E8E onward is not descriptors but bare `char *`, because
 * sis_print_string takes the ADDRESS OF A POINTER and reads the string
 * through it: the position goes in its arguments rather than in a
 * record. Same family, same strings in our image, one less field.
 */
#ifndef SIS_TEXTDESC_H
#define SIS_TEXTDESC_H

#include <stddef.h>
#include <stdint.h>

#include "romabi.h"  /* SIS_CT_ASSERT */

struct sis_text_desc {
    uint8_t col;                        /* +$0  column, in 8-pixel cells */
    uint8_t row;                        /* +$1  row */
    const char *text;                   /* +$2  the string */
    uint8_t depth;                      /* +$6  0 or 2; $2A3C reads it */
    uint8_t pad;                        /* +$7  always zero in all 133 */
    const struct sis_text_desc *link;   /* +$8  the next one, or none */
};

/* THE LAYOUT IS A CARTRIDGE FACT. A 68010 pointer is four bytes and
 * wants two-byte alignment, so these twelve fall out with no padding
 * and no packed attribute. A host pointer is eight and the struct is
 * bigger there, which costs nothing: a host reads Atari's staged bytes
 * through struct bios_desc_rec, never this. */
#ifdef __m68k__
SIS_LAYOUT_ASSERT(sizeof(struct sis_text_desc) == 12);
SIS_LAYOUT_ASSERT(offsetof(struct sis_text_desc, text) == 2);
SIS_LAYOUT_ASSERT(offsetof(struct sis_text_desc, depth) == 6);
SIS_LAYOUT_ASSERT(offsetof(struct sis_text_desc, link) == 8);
#endif

extern const struct sis_text_desc sis_ranksdesc[1];
extern const struct sis_text_desc sis_troublemakers[1];
extern const struct sis_text_desc sis_pressstart_desc[2];
extern const struct sis_text_desc sis_advancedesc[1];
extern const struct sis_text_desc sis_creditdesc[17];
extern const struct sis_text_desc sis_coinline[10];
extern const struct sis_text_desc *const sis_coinrule[5];
extern const struct sis_text_desc *const sis_cointext[5];
extern const struct sis_text_desc sis_rounddesc[15];
extern const struct sis_text_desc *const sis_roundhud[6];
extern const struct sis_text_desc *const sis_roundbonus[6];
extern const struct sis_text_desc sis_creditsrule[1];
extern const struct sis_text_desc sis_creditsline[1];
extern const struct sis_text_desc sis_sndfaildesc[1];
extern const struct sis_text_desc sis_roundbanner[6];
extern const struct sis_text_desc sis_faultdesc[1];
extern const struct sis_text_desc sis_copyline[2];
extern const struct sis_text_desc sis_mobtest[2];
extern const struct sis_text_desc sis_push1start[3];
extern const struct sis_text_desc sis_push12start[3];
extern const struct sis_text_desc sis_paltest_desc[1];
extern const struct sis_text_desc sis_gameover_desc[9];
extern const struct sis_text_desc sis_scorelabel[4];
extern const struct sis_text_desc sis_contbonus[4];
extern const struct sis_text_desc sis_bonuspanel[4];
extern const struct sis_text_desc sis_chasetext[31];
extern const struct sis_text_desc *const sis_chasetextdir[7];
extern const struct sis_text_desc sis_contframe[3];
extern const struct sis_text_desc sis_contmsg[10];

/* The tables sis_print_string is handed, which hold strings and not
 * descriptors. A caller passes &sis_overstr[n], never sis_overstr[n]:
 * the routine dereferences what it is given. sis_hiroller is one
 * pointer and not a table of one, and sis_sidelabel's entries are
 * pointers to sis_overstr's entries rather than to text. */
extern const char *const sis_overstr[5];
extern const char *const sis_hiroller;
extern const char *const sis_readystr[3];
extern const char *const sis_contstr[5];
extern const char *const *const sis_sidelabel[2];

#endif
