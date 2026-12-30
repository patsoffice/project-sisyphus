/* The text descriptors, as declarations rather than Atari's bytes.
 *
 * Each one's address in Atari's ROM is in the comment above it, which
 * is what the map's cell still records and what a host fixture stages.
 * Ours land wherever the linker puts them; what makes them the same
 * descriptor is the fields, not the address, and
 * `python3 tools/romcells.py --desc` is what checks that every field
 * still says what Atari's says.
 *
 * THIRTEEN OF THE SEVENTEEN mapped cells are here. The other four are
 * sis_pressstart_desc and the two staff-credit chains, whose links run
 * past their own cell: $22D26 and $22D32 interleave two chains through
 * one 204-byte table at a stride of 24, so each is a cell of twelve
 * bytes describing a nine-record chain. Those need the map fixed
 * before they can be declared, and a wrong cell is worse than none.
 */

#include "textdesc.h"
#include "romdata.h"

/* $228CA */
const struct sis_text_desc sis_creditsrule[1] = {
    /* $228CA  '_______________' */
    { 24, 27, sis_str_rule15, 0, 0, 0 },
};

/* $228D6 */
const struct sis_text_desc sis_creditsline[1] = {
    /* $228D6  'CREDITS:  ' */
    { 24, 28, sis_str_credits, 0, 0, 0 },
};

/* $228E2 */
const struct sis_text_desc sis_sndfaildesc[1] = {
    /* $228E2  '6502 NOT RESPONDING!' */
    { 10, 12, sis_str_6502_not_responding, 0, 0, 0 },
};

/* $2291E */
const struct sis_text_desc sis_roundbanner[6] = {
    /* $2291E  '                          ' */
    { 8, 8, sis_str_blank26, 2, 0, &sis_roundbanner[1] },
    /* $2292A  '    TIME TO FINISH        ' */
    { 8, 9, sis_str_time_to_finish, 2, 0, &sis_roundbanner[2] },
    /* $22936  '                          ' */
    { 8, 11, sis_str_blank26, 0, 0, 0 },
    /* $22942  '                          ' */
    { 8, 8, sis_str_blank26, 2, 0, &sis_roundbanner[4] },
    /* $2294E  '    EXTRA TIME FOR        ' */
    { 8, 9, sis_str_extra_time_for, 2, 0, &sis_roundbanner[5] },
    /* $2295A  '                          ' */
    { 8, 11, sis_str_blank26, 0, 0, 0 },
};

/* $22A1A */
const struct sis_text_desc sis_faultdesc[1] = {
    /* $22A1A  'SOFTWARE EXCEPTION ERROR' */
    { 7, 12, sis_str_software_exception_error, 0, 0, 0 },
};

/* $22A26 */
const struct sis_text_desc sis_copyline[2] = {
    /* $22A26  '__________________' */
    { 12, 28, sis_str_rule18, 0, 0, 0 },
    /* $22A32  '@ 1984 ATARI GAMES' */
    { 12, 29, sis_str_copyright_1984_atari_games, 0, 0, 0 },
};

/* $22A3E */
const struct sis_text_desc sis_mobtest[2] = {
    /* $22A3E  'MOTION  OBJECT' */
    { 12, 1, sis_str_motion_object, 2, 0, &sis_mobtest[1] },
    /* $22A4A  'OBSCURING TEST' */
    { 12, 2, sis_str_obscuring_test, 0, 0, 0 },
};

/* $22A56 */
const struct sis_text_desc sis_push1start[3] = {
    /* $22A56  'PUSH 1 PLAYER START' */
    { 11, 24, sis_str_push_1_player_start, 0, 0, 0 },
    /* $22A62  'PUSH 1 PLAYER START' */
    { 11, 25, sis_str_push_1_player_start, 0, 0, 0 },
    /* $22A6E  'PUSH 1 PLAYER START' */
    { 11, 26, sis_str_push_1_player_start, 0, 0, 0 },
};

/* $22A7A */
const struct sis_text_desc sis_push12start[3] = {
    /* $22A7A  'PUSH 1 OR 2 PLAYER START' */
    { 9, 24, sis_str_push_1_or_2_player_start, 0, 0, 0 },
    /* $22A86  'PUSH 1 OR 2 PLAYER START' */
    { 9, 25, sis_str_push_1_or_2_player_start, 0, 0, 0 },
    /* $22A92  'PUSH 1 OR 2 PLAYER START' */
    { 9, 26, sis_str_push_1_or_2_player_start, 0, 0, 0 },
};

/* $22A9E */
const struct sis_text_desc sis_paltest_desc[1] = {
    /* $22A9E  'COLOR PALETTE TEST' */
    { 10, 1, sis_str_color_palette_test, 0, 0, 0 },
};

/* $22AAA */
const struct sis_text_desc sis_gameover_desc[9] = {
    /* $22AAA  'YOU HAVE COMPLETED' */
    { 12, 7, sis_str_you_have_completed, 2, 0, &sis_gameover_desc[1] },
    /* $22AB6  'THE ULTIMATE RACE!' */
    { 12, 8, sis_str_the_ultimate_race, 2, 0, &sis_gameover_desc[2] },
    /* $22AC2  'BONUS FOR FINISHING     20,000' */
    { 9, 13, sis_str_bonus_for_finishing_20_000, 2, 0, &sis_gameover_desc[3] },
    /* $22ACE  'sec LEFT x 1000' */
    { 13, 15, sis_str_sec_left_x_1000, 2, 0, &sis_gameover_desc[4] },
    /* $22ADA  'DIED    TIMES x -1000    -' */
    { 7, 17, sis_str_died_times_x_1000, 2, 0, &sis_gameover_desc[5] },
    /* $22AE6  'TOTAL' */
    { 23, 19, sis_str_total, 0, 0, 0 },
    /* $22AF2  'FINAL' */
    { 4, 22, sis_str_final, 0, 0, 0 },
    /* $22AFE  'SCORE:' */
    { 12, 24, sis_str_score_6, 0, 0, 0 },
    /* $22B0A  'CONGRATULATIONS!' */
    { 6, 2, sis_str_congratulations, 0, 0, 0 },
};

/* $22B16 */
const struct sis_text_desc sis_scorelabel[4] = {
    /* $22B16  '_____' */
    { 3, 0, sis_str_rule5, 0, 0, 0 },
    /* $22B22  'SCORE' */
    { 3, 1, sis_str_score_5, 0, 0, 0 },
    /* $22B2E  '_____' */
    { 32, 0, sis_str_rule5, 0, 0, 0 },
    /* $22B3A  'SCORE' */
    { 32, 1, sis_str_score_5, 0, 0, 0 },
};

/* $22B46 */
const struct sis_text_desc sis_contbonus[4] = {
    /* $22B46  'WON LAST        ' */
    { 3, 3, sis_str_won_last, 2, 0, &sis_contbonus[1] },
    /* $22B52  '   RACE: +   sec' */
    { 3, 4, sis_str_race_sec, 0, 0, 0 },
    /* $22B5E  'WON LAST        ' */
    { 23, 3, sis_str_won_last, 2, 0, &sis_contbonus[3] },
    /* $22B6A  '   RACE: +   sec' */
    { 23, 4, sis_str_race_sec, 0, 0, 0 },
};

/* $22B82 */
const struct sis_text_desc sis_bonuspanel[4] = {
    /* $22B82  'BONUS FOR        ' */
    { 3, 3, sis_str_bonus_for_17, 2, 0, &sis_bonuspanel[1] },
    /* $22B8E  'TIME LEFT:       ' */
    { 3, 4, sis_str_time_left, 0, 0, 0 },
    /* $22B9A  'BONUS FOR        ' */
    { 22, 3, sis_str_bonus_for_17, 2, 0, &sis_bonuspanel[3] },
    /* $22BA6  'TIME LEFT:       ' */
    { 22, 4, sis_str_time_left, 0, 0, 0 },
};

/* $22DF2 */
const struct sis_text_desc sis_contframe[3] = {
    /* $22DF2  '                              ' */
    { 6, 24, sis_str_blank30, 2, 0, &sis_contframe[1] },
    /* $22DFE  ' PRESS START 1 TO GO ON ALONE ' */
    { 6, 25, sis_str_press_start_1_to_go_on_alone, 2, 0, &sis_contframe[2] },
    /* $22E0A  '                              ' */
    { 6, 26, sis_str_blank30, 0, 0, 0 },
};

/* $22E16 */
const struct sis_text_desc sis_contmsg[10] = {
    /* $22E16  '  PRESS START 2   ' */
    { 6, 14, sis_str_press_start_2, 0, 0, 0 },
    /* $22E22  '  PRESS START 2   ' */
    { 18, 14, sis_str_press_start_2, 0, 0, 0 },
    /* $22E2E  '   INSERT COIN    ' */
    { 6, 14, sis_str_insert_coin, 0, 0, 0 },
    /* $22E3A  '   INSERT COIN    ' */
    { 18, 14, sis_str_insert_coin, 0, 0, 0 },
    /* $22E46  '   RIGHT PLAYER   ' */
    { 18, 12, sis_str_right_player_18, 0, 0, 0 },
    /* $22E52  '   LEFT PLAYER    ' */
    { 6, 12, sis_str_left_player_18, 0, 0, 0 },
    /* $22E5E  '                  ' */
    { 6, 14, sis_str_blank18, 0, 0, 0 },
    /* $22E6A  '                  ' */
    { 18, 14, sis_str_blank18, 0, 0, 0 },
    /* $22E76  '   INSERT COINS   ' */
    { 6, 14, sis_str_insert_coins, 0, 0, 0 },
    /* $22E82  '   INSERT COINS   ' */
    { 18, 14, sis_str_insert_coins, 0, 0, 0 },
};
