/* The height field: the terrain under a record. See heightfield.c. */
#ifndef SIS_HEIGHTFIELD_H
#define SIS_HEIGHTFIELD_H

#include "memmap.h"  /* SIS_PLANES_LEN, asserted against struct sis_plane */
#include "mobrec.h"  /* struct sis_mob_head, $1CD00's second record */
#include "players.h"

/* $1BAB2. Ghidra reads it as `undefined FUN_0001bab2(void)`, which is
 * its usual answer for a routine whose one argument arrives on the
 * stack: $1BAB6 reads it from $C(SP).
 *
 * THE PLAYER RECORD, and the type is narrower than the callers are:
 * five record kinds reach this routine in the ROM, and all of them
 * carry pos_x, pos_y and ground at the same three offsets, which is
 * why it works on any of them. It names the only kind that has a
 * struct here rather than a prefix type standing in for all five. A
 * second kind entering ROM3 declares those offsets for itself. */
void sis_query_point(const struct sis_player_rec *rec);

/* $1BB08. The same pointer as $1BAB2, and it reads two of the same
 * three fields: pos_x and pos_y, never ground. */
void sis_publish_point(const struct sis_player_rec *rec);

/* $2648C. THE OTHER DIRECTION: the three saved longs back INTO a
 * record, where the two above read a record and publish from it. It
 * takes the same pointer and is not const, which is the whole of the
 * difference in the signature. */
void sis_restore_point(struct sis_player_rec *rec);

/* $1BB28. The same two cells from a DIFFERENT record kind, which is why
 * this is a second entry and not a flag on the one above: a type $29 row
 * carries a tile pair in two signed bytes where a slot carries a
 * fixed-point position, so there is no argument either could take that
 * would serve both. mobrec.h declares the struct. */
struct sis_enemy_rec;
void sis_publish_enemy(const struct sis_enemy_rec *enemy);

/* $1BB50. No arguments: it reads the published point out of the cells
 * and writes the tile, sub-tile and slope back into cells, which is why
 * every caller is a bare call. */
void sis_quantize(void);

/* $1CABA. No arguments either: it reads the tile pair and the level
 * record out of cells and writes sis_heightgrid. */
void sis_refill_grid(void);

/* $1C676. The support scan: rank the eight candidate heights around the
 * tile a record stands on, from the sixteen grid words. No arguments
 * and no answer; it writes the four direction codes, the support mask
 * and all eight heights, and $160F6 then picks the support from them. */
/* $1B5C2. The wall bounce: eight arms force the sign of each velocity
 * component away from the wall sis_support_scan ranked, and a component
 * that moved sends its position back to sis_save_x or sis_save_y. ONE
 * LONG, the record, at (0x24,SP); four fields are touched, the two
 * velocity longs and the two position longs. */
void sis_bounce(struct sis_marble_rec *rec);

/* ONE PLANE OF A LEVEL'S COLLISION GEOMETRY, sixteen bytes, and
 * sis_planes holds the sixteen of them the seven lists in sis_planetab
 * point into. A normal, a box the test point has to be inside, and an
 * origin the distance is measured from.
 *
 * THE NORMAL'S X CARRIES THE LIST'S END. $1CDD4 takes $1000 off a first
 * word above $800 and stops after that plane, so a reader has to undo
 * the marker before using the value and there is no terminator record
 * to skip. The field keeps its own name rather than being split: it is
 * one word in the ROM and one word here.
 *
 * THE BOX AND THE ORIGIN ARE SIGNED BYTES, each sign-extended to a word
 * before it is compared or subtracted, and the points they are compared
 * against are tile-scale words. */
struct sis_plane {
    int16_t nx SIS_BE;       /* +$00, plus $1000 on a list's last */
    int16_t ny SIS_BE;       /* +$02 */
    int16_t nz SIS_BE;       /* +$04 */
    int8_t lo_x;             /* +$06 */
    int8_t hi_x;             /* +$07 */
    int8_t lo_y;             /* +$08 */
    int8_t hi_y;             /* +$09 */
    int8_t lo_z;             /* +$0A */
    int8_t hi_z;             /* +$0B */
    int8_t ox;               /* +$0C */
    int8_t oy;               /* +$0D */
    int8_t oz;               /* +$0E */
    uint8_t res_0F;          /* +$0F */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_plane) == 0x10);
SIS_CT_ASSERT(SIS_PLANES_LEN == 16 * sizeof(struct sis_plane));

/* THE SIXTEEN RECORDS AND THE SEVEN LISTS, written by tools/romdata.py.
 *
 * SIS_PLANES_COUNT IS NOT THE ARRAY'S LENGTH. The map's row claims a
 * byte extent, because no scalar type is sixteen bytes wide, so that
 * macro is 256 and the shape has to be spelled here instead. The assert
 * below is what keeps the two in step - give the array 15 entries and it
 * stops compiling.
 *
 * sis_planetab HOLDS POINTERS INTO sis_planes, not the cartridge
 * addresses the ROM's own table holds. $1CD00 only ever dereferences
 * them, so what they point at is all that has to match, and the
 * generator checks each one lands on a record boundary. */
#define SIS_PLANE_COUNT 16
extern const struct sis_plane sis_planes[SIS_PLANE_COUNT];
extern const struct sis_plane *const sis_planetab[SIS_PLANETAB_COUNT];

SIS_CT_ASSERT(sizeof(sis_planes) == SIS_PLANES_LEN);

/* NO SIZE ASSERT FOR sis_planetab, the way sis_markregtab has none: a
 * pointer is four bytes on the board and eight on the host, so
 * sizeof would be 28 there and 56 here and the host build would stop.
 * SIS_PLANETAB_COUNT in the declaration is what pins the entry count. */

/* $1CD00. Walk one of sis_planetab's lists and resolve the record
 * against the first plane it is close to: reflect the velocity off the
 * plane, or reverse it outright, or kill the marble if it arrived from
 * far enough above. ONE BYTE OF A LONG at $(0x13,A6), the list index,
 * past two record longs. The answer is 1 only when the marble died. */
int32_t sis_plane_hit(struct sis_player_rec *rec,
                      const struct sis_mob_head *at, int32_t which);

void sis_support_scan(void);

/* $160F6. What the marble is resting on: scan the four directions and
 * four diagonals into an 8-bit support mask, settle the slot on it or
 * declare a fall, and ride the winning height into the slot's ground.
 * The diagonals gate on sis_supmask, so a diagonal counts only where
 * the two sides beside it already did. */
void sis_support(struct sis_player_rec *slot, int32_t ground);

/* $25DF6. The slope push: the two gradients applied to a record's
 * velocity pair, quadrupling a steep one in place first. $121B8 calls
 * it last, for a player slot and while the master word is not 1. */
void sis_slope_push(struct sis_player_rec *rec);

/* 12 AND NOT 11: $25E1A's `bhi` skips when 12 is higher than the
 * magnitude, so a gradient of 12 is amplified and one of 11 is not. */
#define SIS_SLOPE_STEEP 12u

/* The application's shift, `asl.l #11` at $25E50, and the one level
 * word that adds instead of subtracting. */
#define SIS_SLOPE_SHIFT 11
#define SIS_SLOPE_ADD_LEVEL 4u

/* $177F8. Three long arguments of which it reads the low word of each:
 * the row, the column and the probe direction. The answer is a word,
 * which is why $26938 stores it with `move.w`.
 *
 * ITS ONLY CALLER IS sis_sight, both of whose call sites are in $264AA.
 * The direction it passes is 0 or 2 and sis_probebias turns each into
 * two, so all four entries of sis_cornermask are reachable. */
int16_t sis_height(int32_t row, int32_t col, int32_t dir);

/* $1CC62. One argument, and only its LOW BYTE decides: $1CC66 reads
 * `(0x23,SP)` and $1CC8E tests it with `tst.b`. The answer is a
 * union sis_fixed's worth of height, which is why callers store it
 * into `ground.all`. */
uint32_t sis_ground(int32_t rebuild);

/* $18FD0. No arguments and no answer: expand the level header's +$0C
 * run-length stream of word pairs into sis_refs, one reference word per
 * terrain row, stopping on a count of zero. heightfield.c has the
 * detail, including what a negative count does. */
void sis_refs_expand(void);

#endif /* SIS_HEIGHTFIELD_H */
