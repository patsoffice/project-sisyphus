/* The text descriptors, as declarations rather than Atari's bytes.
 *
 * Each one's address in Atari's ROM is in the comment above it, which
 * is what the map's cell still records and what a host fixture stages.
 * Ours land wherever the linker puts them; what makes them the same
 * descriptor is the fields, not the address, and
 * `python3 tools/romcells.py --desc` is what checks that every field
 * still says what Atari's says.
 *
 * THE TEXT IS A LITERAL AND NOT A NAMED CONSTANT, because that is what
 * Atari wrote and the ROM still shows it. Across the mapped region 89
 * descriptors point at 89 DISTINCT addresses: not one string is shared.
 * Where the same text is wanted twice the bytes appear twice, 14 times
 * over for the thirteen-space blank, and the copies run in descriptor
 * order. That is a compiler emitting one private copy per occurrence
 * with no pooling, which is what an initializer full of literals gets
 * you and what a shared `const char[]` could never produce.
 *
 * THESE WERE NAMED ONCE, as 109 sis_str_* arrays in a generated header,
 * and every one of them was used here and nowhere else: no code in src/
 * ever passed a string, because the BIOS calls take a DESCRIPTOR. The
 * header was a layer Atari's source did not have, so it is gone, and
 * the 713 bytes of duplicates it saved are 713 bytes Atari spent.
 *
 * THIRTEEN OF THE SEVENTEEN mapped cells are here. The other four are
 * sis_pressstart_desc and the two staff-credit chains, whose links run
 * past their own cell: $22D26 and $22D32 interleave two chains through
 * one 204-byte table at a stride of 24, so each is a cell of twelve
 * bytes describing a nine-record chain. Those need the map fixed
 * before they can be declared, and a wrong cell is worse than none.
 */

#include "textdesc.h"

/* $22852. THE FIVE COINAGE LINES, a rule and its text for each
 * setting, which $28232 draws across the bottom of attract.
 *
 * INTERLEAVED, AND THAT IS WHY ONE ARRAY HOLDS BOTH. Atari's records
 * alternate rule, text, rule, text at a twelve-byte stride, so the two
 * directories below index this one run at even and odd positions. Each
 * chain is a single record: nothing here links on.
 *
 * FIVE AND EXACTLY FIVE. sis_coinmode is 0 through 3, or -1 for free
 * play, so `coinmode + 1` covers 0 through 4 and cannot run past the
 * end. The ROM scales it by four for a long index; an array subscript
 * is the same arithmetic, so the multiply is gone. */
/* $22852  cell sis_coinline 120 bytes */
const struct sis_text_desc sis_coinline[10] = {
    /* $22852 */
    { 3, 27, "_________", 0, 0, 0 },
    /* $2285E */
    { 3, 28, "FREE PLAY", 0, 0, 0 },
    /* $2286A */
    { 3, 27, "_______________", 0, 0, 0 },
    /* $22876 */
    { 3, 28, "1 COIN PER PLAY", 0, 0, 0 },
    /* $22882 */
    { 3, 27, "________________", 0, 0, 0 },
    /* $2288E */
    { 3, 28, "2 COINS PER PLAY", 0, 0, 0 },
    /* $2289A */
    { 3, 27, "________________", 0, 0, 0 },
    /* $228A6 */
    { 3, 28, "3 COINS PER PLAY", 0, 0, 0 },
    /* $228B2 */
    { 3, 27, "________________", 0, 0, 0 },
    /* $228BE */
    { 3, 28, "4 COINS PER PLAY", 0, 0, 0 },
};

/* $23C04 */
const struct sis_text_desc *const sis_coinrule[5] = {
    &sis_coinline[0],
    &sis_coinline[2],
    &sis_coinline[4],
    &sis_coinline[6],
    &sis_coinline[8],
};

/* $23C18 */
const struct sis_text_desc *const sis_cointext[5] = {
    &sis_coinline[1],
    &sis_coinline[3],
    &sis_coinline[5],
    &sis_coinline[7],
    &sis_coinline[9],
};

/* $228CA */
const struct sis_text_desc sis_creditsrule[1] = {
    /* $228CA  '_______________' */
    { 24, 27, "_______________", 0, 0, 0 },
};

/* $228D6 */
const struct sis_text_desc sis_creditsline[1] = {
    /* $228D6  'CREDITS:  ' */
    { 24, 28, "CREDITS:  ", 0, 0, 0 },
};

/* $228E2 */
const struct sis_text_desc sis_sndfaildesc[1] = {
    /* $228E2  '6502 NOT RESPONDING!' */
    { 10, 12, "6502 NOT RESPONDING!", 0, 0, 0 },
};

/* $228EE. THREE SINGLE DESCRIPTORS THAT ONLY SHARE AN ADDRESS, laid out
 * back to back because that is the order they were declared in, not
 * because anything reads them together: the high score banner's two
 * halves and the self-test's prompt go to three different callers.
 *
 * OUR COPIES DO NOT NEED TO ABUT. The cells record where Atari put
 * them so romcells.py --desc can compare the bytes; where the linker
 * lands ours is its own business, which is why these are three objects
 * and not one array cut into three. */
const struct sis_text_desc sis_ranksdesc[1] = {
    /* $228EE */
    { 10, 2, "ENTER THE RANKS OF THE", 0, 0, 0 },
};

const struct sis_text_desc sis_troublemakers[1] = {
    /* $228FA */
    { 15, 9, "TROUBLEMAKERS", 0, 0, 0 },
};

const struct sis_text_desc sis_pressstart_desc[2] = {
    /* $22906 */
    { 3, 28, "Press PLAYER 1 START", 2, 0, &sis_pressstart_desc[1] },
    /* $22912 */
    { 2, 29, "for Next Test", 0, 0, 0 },
};

/* $2291E */
const struct sis_text_desc sis_roundbanner[6] = {
    /* $2291E  '                          ' */
    { 8, 8, "                          ", 2, 0, &sis_roundbanner[1] },
    /* $2292A  '    TIME TO FINISH        ' */
    { 8, 9, "    TIME TO FINISH        ", 2, 0, &sis_roundbanner[2] },
    /* $22936  '                          ' */
    { 8, 11, "                          ", 0, 0, 0 },
    /* $22942  '                          ' */
    { 8, 8, "                          ", 2, 0, &sis_roundbanner[4] },
    /* $2294E  '    EXTRA TIME FOR        ' */
    { 8, 9, "    EXTRA TIME FOR        ", 2, 0, &sis_roundbanner[5] },
    /* $2295A  '                          ' */
    { 8, 11, "                          ", 0, 0, 0 },
};

/* $22966. THE PER-LEVEL ROUND BANNERS, one chain per level for the
 * race name and one for the bare difficulty, which $10928 puts up
 * together with the level banner.
 *
 * ONE ARRAY FOR BOTH DIRECTORIES, as with the coinage lines, because
 * Atari's twelve records are contiguous: six for sis_roundhud then six
 * for sis_roundbonus. Most chains are a single record. The exception is
 * the silly race, whose bonus chain runs three records on to spell out
 * EVERYTHING YOU KNOW IS WRONG between two blank lines, and following
 * the links is the only way to find those three. */
/* $22966  cell sis_rounddesc 180 bytes */
const struct sis_text_desc sis_rounddesc[15] = {
    /* $22966 */
    { 8, 10, "     PRACTICE RACE:       ", 0, 0, 0 },
    /* $22972 */
    { 8, 10, "     BEGINNER RACE:       ", 0, 0, 0 },
    /* $2297E */
    { 8, 10, " INTERMEDIATE RACE: +     ", 0, 0, 0 },
    /* $2298A */
    { 8, 10, "       AERIAL RACE: +     ", 0, 0, 0 },
    /* $22996 */
    { 8, 10, "        SILLY RACE: +     ", 0, 0, 0 },
    /* $229A2 */
    { 8, 10, "     ULTIMATE RACE: +     ", 0, 0, 0 },
    /* $229AE */
    { 13, 10, "PRACTICE", 0, 0, 0 },
    /* $229BA */
    { 13, 10, "BEGINNER", 0, 0, 0 },
    /* $229C6 */
    { 9, 10, "INTERMEDIATE", 0, 0, 0 },
    /* $229D2 */
    { 15, 10, "AERIAL", 0, 0, 0 },
    /* $229DE */
    { 16, 10, "SILLY", 2, 0, &sis_rounddesc[12] },
    /* $229EA */
    { 13, 10, "ULTIMATE", 0, 0, 0 },
    /* $229F6 */
    { 6, 14, "                               ", 2, 0, &sis_rounddesc[13] },
    /* $22A02 */
    { 6, 15, " EVERYTHING YOU KNOW IS WRONG  ", 2, 0, &sis_rounddesc[14] },
    /* $22A0E */
    { 6, 16, "                               ", 0, 0, 0 },
};

/* $1F15E */
const struct sis_text_desc *const sis_roundhud[6] = {
    &sis_rounddesc[0],
    &sis_rounddesc[1],
    &sis_rounddesc[2],
    &sis_rounddesc[3],
    &sis_rounddesc[4],
    &sis_rounddesc[5],
};

/* $1F176 */
const struct sis_text_desc *const sis_roundbonus[6] = {
    &sis_rounddesc[6],
    &sis_rounddesc[7],
    &sis_rounddesc[8],
    &sis_rounddesc[9],
    &sis_rounddesc[10],
    &sis_rounddesc[11],
};

/* $22A1A */
const struct sis_text_desc sis_faultdesc[1] = {
    /* $22A1A  'SOFTWARE EXCEPTION ERROR' */
    { 7, 12, "SOFTWARE EXCEPTION ERROR", 0, 0, 0 },
};

/* $22A26 */
const struct sis_text_desc sis_copyline[2] = {
    /* $22A26  '__________________' */
    { 12, 28, "__________________", 0, 0, 0 },
    /* $22A32  '@ 1984 ATARI GAMES' */
    { 12, 29, "@ 1984 ATARI GAMES", 0, 0, 0 },
};

/* $22A3E */
const struct sis_text_desc sis_mobtest[2] = {
    /* $22A3E  'MOTION  OBJECT' */
    { 12, 1, "MOTION  OBJECT", 2, 0, &sis_mobtest[1] },
    /* $22A4A  'OBSCURING TEST' */
    { 12, 2, "OBSCURING TEST", 0, 0, 0 },
};

/* $22A56 */
const struct sis_text_desc sis_push1start[3] = {
    /* $22A56  'PUSH 1 PLAYER START' */
    { 11, 24, "PUSH 1 PLAYER START", 0, 0, 0 },
    /* $22A62  'PUSH 1 PLAYER START' */
    { 11, 25, "PUSH 1 PLAYER START", 0, 0, 0 },
    /* $22A6E  'PUSH 1 PLAYER START' */
    { 11, 26, "PUSH 1 PLAYER START", 0, 0, 0 },
};

/* $22A7A */
const struct sis_text_desc sis_push12start[3] = {
    /* $22A7A  'PUSH 1 OR 2 PLAYER START' */
    { 9, 24, "PUSH 1 OR 2 PLAYER START", 0, 0, 0 },
    /* $22A86  'PUSH 1 OR 2 PLAYER START' */
    { 9, 25, "PUSH 1 OR 2 PLAYER START", 0, 0, 0 },
    /* $22A92  'PUSH 1 OR 2 PLAYER START' */
    { 9, 26, "PUSH 1 OR 2 PLAYER START", 0, 0, 0 },
};

/* $22A9E */
const struct sis_text_desc sis_paltest_desc[1] = {
    /* $22A9E  'COLOR PALETTE TEST' */
    { 10, 1, "COLOR PALETTE TEST", 0, 0, 0 },
};

/* $22AAA */
const struct sis_text_desc sis_gameover_desc[9] = {
    /* $22AAA  'YOU HAVE COMPLETED' */
    { 12, 7, "YOU HAVE COMPLETED", 2, 0, &sis_gameover_desc[1] },
    /* $22AB6  'THE ULTIMATE RACE!' */
    { 12, 8, "THE ULTIMATE RACE!", 2, 0, &sis_gameover_desc[2] },
    /* $22AC2  'BONUS FOR FINISHING     20,000' */
    { 9, 13, "BONUS FOR FINISHING     20,000", 2, 0, &sis_gameover_desc[3] },
    /* $22ACE  'sec LEFT x 1000' */
    { 13, 15, "sec LEFT x 1000", 2, 0, &sis_gameover_desc[4] },
    /* $22ADA  'DIED    TIMES x -1000    -' */
    { 7, 17, "DIED    TIMES x -1000    -", 2, 0, &sis_gameover_desc[5] },
    /* $22AE6  'TOTAL' */
    { 23, 19, "TOTAL", 0, 0, 0 },
    /* $22AF2  'FINAL' */
    { 4, 22, "FINAL", 0, 0, 0 },
    /* $22AFE  'SCORE:' */
    { 12, 24, "SCORE:", 0, 0, 0 },
    /* $22B0A  'CONGRATULATIONS!' */
    { 6, 2, "CONGRATULATIONS!", 0, 0, 0 },
};

/* $22B16 */
const struct sis_text_desc sis_scorelabel[4] = {
    /* $22B16  '_____' */
    { 3, 0, "_____", 0, 0, 0 },
    /* $22B22  'SCORE' */
    { 3, 1, "SCORE", 0, 0, 0 },
    /* $22B2E  '_____' */
    { 32, 0, "_____", 0, 0, 0 },
    /* $22B3A  'SCORE' */
    { 32, 1, "SCORE", 0, 0, 0 },
};

/* $22B46 */
const struct sis_text_desc sis_contbonus[4] = {
    /* $22B46  'WON LAST        ' */
    { 3, 3, "WON LAST        ", 2, 0, &sis_contbonus[1] },
    /* $22B52  '   RACE: +   sec' */
    { 3, 4, "   RACE: +   sec", 0, 0, 0 },
    /* $22B5E  'WON LAST        ' */
    { 23, 3, "WON LAST        ", 2, 0, &sis_contbonus[3] },
    /* $22B6A  '   RACE: +   sec' */
    { 23, 4, "   RACE: +   sec", 0, 0, 0 },
};

/* $22B76. The prompt $11B18 puts up under the high score table, and
 * the only descriptor between sis_contbonus and sis_bonuspanel. */
const struct sis_text_desc sis_advancedesc[1] = {
    /* $22B76 */
    { 4, 10, "PRESS START 1 OR START 2 TO ADVANCE", 0, 0, 0 },
};

/* $22B82 */
const struct sis_text_desc sis_bonuspanel[4] = {
    /* $22B82  'BONUS FOR        ' */
    { 3, 3, "BONUS FOR        ", 2, 0, &sis_bonuspanel[1] },
    /* $22B8E  'TIME LEFT:       ' */
    { 3, 4, "TIME LEFT:       ", 0, 0, 0 },
    /* $22B9A  'BONUS FOR        ' */
    { 22, 3, "BONUS FOR        ", 2, 0, &sis_bonuspanel[3] },
    /* $22BA6  'TIME LEFT:       ' */
    { 22, 4, "TIME LEFT:       ", 0, 0, 0 },
};

/* $22BB2. THE CHASE'S SEVEN WARNINGS, one chain per waypoint the
 * attract chaser reaches. $181F0 takes the directory below with the
 * waypoint's sound byte and hands the BIOS the chain's head.
 *
 * ONE ARRAY AND NOT SEVEN, because Atari's thirty-one records are
 * contiguous and each chain's last link is null: the run begins where
 * sis_bonuspanel ends and ends where sis_creditsdesc_a begins, so the
 * extent is measured at both ends rather than counted.
 *
 * THE BLANK IS ONE STRING HERE AND FOURTEEN THERE. Atari repeats the
 * thirteen spaces at a fresh address for every record that needs it;
 * all fourteen resolve to "             ". A chain opens and closes
 * with one, which is what clears the lines the text lands on. */
const struct sis_text_desc sis_chasetext[31] = {
    /* $22BB2  '             ' */
    { 24, 2, "             ", 2, 0, &sis_chasetext[1] },
    /* $22BBE  ' FINISH RACE ' */
    { 24, 3, " FINISH RACE ", 2, 0, &sis_chasetext[2] },
    /* $22BCA  '   IN THIS   ' */
    { 24, 4, "   IN THIS   ", 2, 0, &sis_chasetext[3] },
    /* $22BD6  '    TIME     ' */
    { 24, 5, "    TIME     ", 2, 0, &sis_chasetext[4] },
    /* $22BE2  '             ' */
    { 24, 6, "             ", 0, 0, 0 },
    /* $22BEE  '             ' */
    { 4, 13, "             ", 2, 0, &sis_chasetext[6] },
    /* $22BFA  ' LOOKOUT:    ' */
    { 4, 14, " WARNING:    ", 2, 0, &sis_chasetext[7] },
    /* $22C06  '    CLIFFS!  ' */
    { 4, 15, "    CLIFFS!  ", 2, 0, &sis_chasetext[8] },
    /* $22C12  '             ' */
    { 4, 16, "             ", 0, 0, 0 },
    /* $22C1E  '             ' */
    { 7, 13, "             ", 2, 0, &sis_chasetext[10] },
    /* $22C2A  '  AVOID      ' */
    { 7, 14, "  AVOID      ", 2, 0, &sis_chasetext[11] },
    /* $22C36  '    DELAYS   ' */
    { 7, 15, "    DELAYS   ", 2, 0, &sis_chasetext[12] },
    /* $22C42  '             ' */
    { 7, 16, "             ", 0, 0, 0 },
    /* $22C4E  '             ' */
    { 20, 16, "             ", 2, 0, &sis_chasetext[14] },
    /* $22C5A  '  BONUS FOR  ' */
    { 20, 17, "  BONUS FOR  ", 2, 0, &sis_chasetext[15] },
    /* $22C66  '  REMAINING  ' */
    { 20, 18, "  REMAINING  ", 2, 0, &sis_chasetext[16] },
    /* $22C72  '    TIME     ' */
    { 20, 19, "    TIME     ", 2, 0, &sis_chasetext[17] },
    /* $22C7E  '             ' */
    { 20, 20, "             ", 0, 0, 0 },
    /* $22C8A  '             ' */
    { 15, 8, "             ", 2, 0, &sis_chasetext[19] },
    /* $22C96  '  AVOID      ' */
    { 15, 9, "  AVOID      ", 2, 0, &sis_chasetext[20] },
    /* $22CA2  '    DELAYS   ' */
    { 15, 10, "    DELAYS   ", 2, 0, &sis_chasetext[21] },
    /* $22CAE  '             ' */
    { 15, 11, "             ", 0, 0, 0 },
    /* $22CBA  '             ' */
    { 26, 15, "             ", 2, 0, &sis_chasetext[23] },
    /* $22CC6  ' LOOKOUT:    ' */
    { 26, 16, " WARNING:    ", 2, 0, &sis_chasetext[24] },
    /* $22CD2  '    CLIFFS!  ' */
    { 26, 17, "    CLIFFS!  ", 2, 0, &sis_chasetext[25] },
    /* $22CDE  '             ' */
    { 26, 18, "             ", 0, 0, 0 },
    /* $22CEA  '             ' */
    { 5, 10, "             ", 2, 0, &sis_chasetext[27] },
    /* $22CF6  ' DANGER:     ' */
    { 5, 11, " DANGER:     ", 2, 0, &sis_chasetext[28] },
    /* $22D02  '    MARBLE   ' */
    { 5, 12, "    MARBLE   ", 2, 0, &sis_chasetext[29] },
    /* $22D0E  '    MUNCHER  ' */
    { 5, 13, "    MUNCHER  ", 2, 0, &sis_chasetext[30] },
    /* $22D1A  '             ' */
    { 5, 14, "             ", 0, 0, 0 },
};

/* $242AA. THE DIRECTORY $181F0 INDEXES, by the waypoint's fourth
 * byte. SEVEN AND EXACTLY SEVEN: the two chase scripts at $2419E
 * and $241F2 carry sound bytes 0 through 6 between them, every one
 * used once but for 0, and a negative byte asks for nothing at all,
 * so no index here can run past the end. */
const struct sis_text_desc *const sis_chasetextdir[7] = {
    &sis_chasetext[0],
    &sis_chasetext[5],
    &sis_chasetext[9],
    &sis_chasetext[13],
    &sis_chasetext[18],
    &sis_chasetext[22],
    &sis_chasetext[26],
};

/* $22D26. THE STAFF CREDITS, seventeen records holding TWO chains that
 * run through one another: eight roles starting at [0] and nine names
 * starting at [1], each record linking to the one TWO along.
 *
 * THAT IS WHY THIS IS ONE ARRAY AND NOT TWO. Atari declared them in
 * pairs, so the roles sit at even positions and the names at odd, and a
 * cell over either chain alone would cover the other's records too and
 * compare our role against Atari's name. The interleaving is the thing
 * being reproduced.
 *
 * NINE NAMES AND EIGHT ROLES, because the last role lists four people
 * across two records: $22DDA and $22DE6 both hang off HARDWARE
 * SUPPORT. Counting the chains as equal loses one. */
const struct sis_text_desc sis_creditdesc[17] = {
    /* $22D26 */
    { 0, 1, "DESIGNER/GRAPHICS PROGRAMMER:", 2, 0, &sis_creditdesc[2] },
    /* $22D32 */
    { 2, 2, "MARK CERNY", 2, 0, &sis_creditdesc[3] },
    /* $22D3E */
    { 0, 5, "GAME PROGRAMMER:", 2, 0, &sis_creditdesc[4] },
    /* $22D4A */
    { 2, 6, "BOB FLANAGAN", 2, 0, &sis_creditdesc[5] },
    /* $22D56 */
    { 2, 9, "ANIMATOR:", 2, 0, &sis_creditdesc[6] },
    /* $22D62 */
    { 4, 10, "SAM COMSTOCK", 2, 0, &sis_creditdesc[7] },
    /* $22D6E */
    { 2, 12, "SOUND DESIGN:", 2, 0, &sis_creditdesc[8] },
    /* $22D7A */
    { 4, 13, "HAL CANON, BRAD FULLER", 2, 0, &sis_creditdesc[9] },
    /* $22D86 */
    { 2, 15, "HARDWARE DESIGN:", 2, 0, &sis_creditdesc[10] },
    /* $22D92 */
    { 4, 16, "S LY, J MARGOLIN, D PAAUW, D SNYDER", 2, 0, &sis_creditdesc[11] },
    /* $22D9E */
    { 2, 18, "SYSTEM SUPPORT:", 2, 0, &sis_creditdesc[12] },
    /* $22DAA */
    { 4, 19, "C DOWNEND, M HOFF, J RITTER", 2, 0, &sis_creditdesc[13] },
    /* $22DB6 */
    { 2, 21, "SOFTWARE SUPPORT:", 2, 0, &sis_creditdesc[14] },
    /* $22DC2 */
    { 4, 22, "M ALBAUGH, M MAHAR, R MOORE", 2, 0, &sis_creditdesc[15] },
    /* $22DCE */
    { 2, 24, "HARDWARE SUPPORT:", 0, 0, 0 },
    /* $22DDA */
    { 4, 25, "J CASTILLO, E DURFEY", 2, 0, &sis_creditdesc[16] },
    /* $22DE6 */
    { 16, 26, "P McCARTHY, N MINH", 0, 0, 0 },
};

/* $22DF2 */
const struct sis_text_desc sis_contframe[3] = {
    /* $22DF2  '                              ' */
    { 6, 24, "                              ", 2, 0, &sis_contframe[1] },
    /* $22DFE  ' PRESS START 1 TO GO ON ALONE ' */
    { 6, 25, " PRESS START 1 TO GO ON ALONE ", 2, 0, &sis_contframe[2] },
    /* $22E0A  '                              ' */
    { 6, 26, "                              ", 0, 0, 0 },
};

/* $22E16 */
const struct sis_text_desc sis_contmsg[10] = {
    /* $22E16  '  PRESS START 2   ' */
    { 6, 14, "  PRESS START 2   ", 0, 0, 0 },
    /* $22E22  '  PRESS START 2   ' */
    { 18, 14, "  PRESS START 2   ", 0, 0, 0 },
    /* $22E2E  '   INSERT COIN    ' */
    { 6, 14, "   INSERT COIN    ", 0, 0, 0 },
    /* $22E3A  '   INSERT COIN    ' */
    { 18, 14, "   INSERT COIN    ", 0, 0, 0 },
    /* $22E46  '   RIGHT PLAYER   ' */
    { 18, 12, "   RIGHT PLAYER   ", 0, 0, 0 },
    /* $22E52  '   LEFT PLAYER    ' */
    { 6, 12, "   LEFT PLAYER    ", 0, 0, 0 },
    /* $22E5E  '                  ' */
    { 6, 14, "                  ", 0, 0, 0 },
    /* $22E6A  '                  ' */
    { 18, 14, "                  ", 0, 0, 0 },
    /* $22E76  '   INSERT COINS   ' */
    { 6, 14, "   INSERT COINS   ", 0, 0, 0 },
    /* $22E82  '   INSERT COINS   ' */
    { 18, 14, "   INSERT COINS   ", 0, 0, 0 },
};

/* $22E8E. THE BETWEEN-ROUNDS LINES, five pointers at eighteen-byte
 * strings from $2370A. $16A20 hands the ADDRESS of an entry to
 * sis_print_string, which dereferences it, so these are pointers and a
 * caller passes &sis_overstr[n].
 *
 * THE FIRST THREE AND THE LAST TWO HAVE DIFFERENT READERS, which is
 * why one table covers both: $16A20 takes [0], [1] and [2] for the
 * game-over panel, and $18A88 reaches [3] and [4] only through
 * sis_sidelabel, which holds pointers to THEM. [2] is the spacing line
 * between the rows and is printed three times a panel.
 *
 * Atari padded each to sixteen characters with two NULs, which put the
 * run on an eighteen-byte stride. The second NUL is padding and no
 * reader reaches it: sis_print_string stops at the first. */
const char *const sis_overstr[5] = {
    /* $2370A */ "   OUT OF TIME  ",
    /* $2371C */ "    GAME OVER   ",
    /* $2372E */ "                ",
    /* $23740 */ "   LEFT PLAYER  ",
    /* $23752 */ "  RIGHT PLAYER  ",
};

/* $22EA2. THE HIGH SCORE TABLE'S HEADING, and A SINGLE POINTER rather
 * than a table of one: $1209A passes this object's address to
 * sis_print_string, which is what every reader of the family does, so
 * the declaration Atari dereferenced is one `char *`.
 *
 * ITS TARGET IS THE ODD ONE OUT. $2379A is twelve characters and two
 * NULs where the eight around it are sixteen and two, so it sits past
 * the end of that stride rather than inside it, and the pointer order
 * of the family is not the order of the strings. */
const char *const sis_hiroller = "HIGH ROLLERS";

/* $22EA6. THE COUNTDOWN THAT STARTS A ROUND, three pointers continuing
 * sis_overstr's eighteen-byte run at $23764. $16A20 prints each at row
 * $1B with sixty frames of hold between them, and nothing else reads
 * them. ONLY ON THE ARM WHERE ONE PLAYER SURVIVES, so a two-player
 * game that loses both never shows it. */
const char *const sis_readystr[3] = {
    /* $23764 */ "     READY      ",
    /* $23776 */ "      SET       ",
    /* $23788 */ "      GO!       ",
};

/* $22EB2. THE CONTINUE SCREEN'S LINES, five pointers at twenty-byte
 * strings from $23928: eighteen characters and two NULs, a wider pad
 * than sis_overstr's. $10BB8 passes &sis_contstr[n] for the same
 * reason the rest of the family does. [0] is the blank it prints
 * between the others, five times out of nine calls. */
const char *const sis_contstr[5] = {
    /* $23928 */ "                  ",
    /* $2393C */ "        TO        ",
    /* $23950 */ "  CONTINUE RACE   ",
    /* $23964 */ "       WITH       ",
    /* $23978 */ "            sec   ",
};

/* $1EEF0. WHICH END OF THE CABINET A FINISHED PLAYER WAS ON, and ONE
 * MORE INDIRECTION than the rest of the family: the entries are
 * pointers to sis_overstr's entries, not to the strings. $18A88 and
 * $11B18 index this by the slot's own loop counter and pass the entry
 * straight on, because what sis_print_string wants is already a
 * `char **`.
 *
 * READ ONLY WHEN sis_nslots IS 2, since a lone player has no other end
 * to be told apart from. */
const char *const *const sis_sidelabel[2] = {
    /* $22E9A */ &sis_overstr[3],
    /* $22E9E */ &sis_overstr[4],
};
