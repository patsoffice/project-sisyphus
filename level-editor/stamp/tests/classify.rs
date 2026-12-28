//! The classifier's five roads, on tables built here.
//!
//! NO ROM IMAGES. Every expected code below is worked out by hand from
//! the arithmetic `src/tsearch.c` records, and the two marked cases are
//! then checked against real entries of race 1's `+$26` table, so the
//! expectations do not come from the code under test. The comparison
//! against the whole cartridge table is `race1.rs`, which needs the
//! images and is `#[ignore]`.

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_stamp::classify::{self, Class, Road, TableError, Tables};

/// The reference race 1's painted rows all share, out of the `+$0C`
/// stream. Every case here is against it.
const REF: i16 = 0x4000;

/// Atari's own difference table as far as these cases reach it, read
/// live from `$1EC28`: a band per difference, and `-1` for a difference
/// that has none. Index 9 being a refusal is the ROM's, not a choice.
fn diffs() -> Vec<i16> {
    let mut out = vec![-1i16; 0x100];
    for (diff, band) in [
        (1, 0),
        (2, 1),
        (3, 2),
        (4, 3),
        (5, 4),
        (6, 5),
        (7, 6),
        (8, 7),
    ] {
        out[diff] = band;
    }
    out[10] = 8;
    out
}

/// A key table holding one key, with the terminator the walk needs.
///
/// Entry 0 is never compared against a key, so the key goes at index 1
/// and the answer is its byte offset, 4.
fn keys_with(key: u32) -> Vec<u32> {
    vec![0x0000_0000, key, 0xFFFF_FFFF]
}

fn classify_with(diffs: &[i16], keys: &[u32], corners: [i16; 4]) -> Class {
    let tables = Tables::new(diffs, keys).expect("well formed tables");
    classify::classify(&tables, REF, corners)
}

#[test]
fn a_small_non_zero_corner_zero_is_the_code_itself() {
    // $1AA80's quick exit. $0800 through $0810 are nine real entries of
    // race 1's table and they arrive this way: they are the patch
    // list's literal tile codes, not heights.
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0x0800, 0, 0, 0]);
    assert_eq!(
        got,
        Class {
            code: 0x0800,
            road: Road::Literal
        }
    );
}

#[test]
fn a_negative_corner_zero_takes_the_quick_exit_too() {
    // THE TEST IS SIGNED. $1AA38 guards everything below it with
    // `c0 == 0 || c0 >= $1000`, and -5 satisfies neither, so it leaves
    // with itself as the code. Making the comparison unsigned sends
    // this down the general path instead.
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [-5, 0, 0, 0]);
    assert_eq!(
        got,
        Class {
            code: 0xFFFB,
            road: Road::Literal
        }
    );
}

#[test]
fn four_zero_corners_are_the_void_code() {
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0, 0, 0, 0]);
    assert_eq!(
        got,
        Class {
            code: 0,
            road: Road::Void
        }
    );
    // And $0000 is in race 1's table, which is how the flagless group
    // gets a nineteenth entry when only eighteen byte offsets are
    // reachable.
}

#[test]
fn four_equal_corners_are_the_flat_code() {
    // code = c0 - ref - $FC0, by hand: $4002 - $4000 = 2, and
    // 2 - $FC0 = -4030, which is $F042 as a word. CHECKED AGAINST THE
    // CARTRIDGE: $F042 is a real entry of race 1's table, in the $F0xx
    // group that holds the cells with all four corners present.
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0x4002; 4]);
    assert_eq!(
        got,
        Class {
            code: 0xF042,
            road: Road::Flat
        }
    );
}

#[test]
fn a_rim_cell_takes_band_thirty_one_without_the_difference_table() {
    // THE RIM CASE, and 482 of race 1's 494 rim cells come this way.
    // The smaller of the pair is zero, so $1AB14 uses the $1000
    // sentinel and $1AB30 turns it into band 31 without a table read.
    //
    // By hand: larger $4002, so $4002 - $4000 + $40 + (31 << 7)
    // = 2 + 64 + 3968 = $FC2. The larger sits in words +$2 and +$4,
    // which adds $1000 and $2000, giving $3FC2. CHECKED AGAINST THE
    // CARTRIDGE: $3FC2 is a real entry of race 1's table.
    //
    // Zeroing the difference table does not change this answer, which
    // is the point; changing VOID_BAND does.
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0, 0x4002, 0x4002, 0]);
    assert_eq!(
        got,
        Class {
            code: 0x3FC2,
            road: Road::Band
        }
    );

    let flat = vec![0i16; 0x100];
    let again = classify_with(&flat, &k, [0, 0x4002, 0x4002, 0]);
    assert_eq!(
        again, got,
        "the rim case must not read the difference table"
    );
}

#[test]
fn a_step_between_two_real_heights_reads_the_difference_table() {
    // A difference of 4, which Atari's table bands at 3. By hand:
    // larger $4004, so $4004 - $4000 + $40 + (3 << 7)
    // = 4 + 64 + 384 = $1C4, and the larger is in words +$2 and +$4,
    // so $1000 and $2000 give $31C4.
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0x4000, 0x4004, 0x4004, 0x4000]);
    assert_eq!(
        got,
        Class {
            code: 0x31C4,
            road: Road::Band
        }
    );
}

#[test]
fn a_difference_the_table_refuses_falls_to_the_general_path() {
    // $1AB4C: a negative entry is a refusal and not an index. Atari's
    // table has no band for a difference of 9.
    let d = diffs();
    assert_eq!(d[9], -1, "the fixture must carry the ROM's own refusal");
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0x4000, 0x4009, 0x4009, 0x4000]);
    assert_eq!(got.road, Road::General);
}

#[test]
fn a_difference_past_the_tables_reach_falls_to_the_general_path() {
    // The band is 128 wide and the difference table only answers up to
    // $60, so a pair can sit inside the band and still have no band of
    // its own: $4030 - $3FC0 is $70.
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0x3FC0, 0x4030, 0x4030, 0x3FC0]);
    assert_eq!(got.road, Road::General);
}

#[test]
fn three_distinct_values_fall_to_the_general_path() {
    // $1AAF8 wants every remaining corner to be one of the pair, and
    // $4004 is neither $4000 nor $4002.
    let d = diffs();
    let k = keys_with(0);
    let got = classify_with(&d, &k, [0x4000, 0x4002, 0x4004, 0x4000]);
    assert_eq!(got.road, Road::General);
}

#[test]
fn a_corner_outside_the_band_answers_its_key_tables_byte_offset() {
    // $5000 is past ref + 64, so no height code can describe the cell
    // and $1AB7C packs the biased corners into a key instead.
    //
    // By hand: bias is $80 - $4000, so the three $4000 corners come to
    // $80 and the $5000 corner to $1080. $1AB9A packs high as
    // ($80 << 8) + $80 = $8080 and low as ($80 << 8) + $1080 = $9080,
    // giving the key $80809080. Put that at entry 1 and the walk stops
    // with an offset of 4.
    let d = diffs();
    let k = keys_with(0x8080_9080);
    let got = classify_with(&d, &k, [0x5000, 0x4000, 0x4000, 0x4000]);
    assert_eq!(
        got,
        Class {
            code: 4,
            road: Road::General
        }
    );
}

#[test]
fn a_key_the_table_has_not_got_walks_onto_the_terminator() {
    // Entry 0 is never compared, so a three-entry table whose middle
    // entry misses answers 12: four past the terminator that stopped
    // the walk. Spelling the walk as a plain scan from entry 0 gives 8.
    let d = diffs();
    let k = vec![0x0000_0000, 0x1111_1111, 0xFFFF_FFFF];
    let got = classify_with(&d, &k, [0x5000, 0x4000, 0x4000, 0x4000]);
    assert_eq!(
        got,
        Class {
            code: 12,
            road: Road::General
        }
    );
}

#[test]
fn an_unterminated_key_table_is_refused_before_anything_reads_it() {
    // The walk reads one entry ahead of its stop test, exactly as the
    // ROM does, so a table without $FFFFFFFF would read past the end
    // for any key it has not got. Dropping this guard turns that into
    // a panic inside the walk.
    let d = diffs();
    let e = Tables::new(&d, &[0x0000_0000, 0x1111_1111]).expect_err("no terminator");
    assert_eq!(e, TableError::KeysUnterminated);
    assert!(e.to_string().contains("terminator"), "{e}");
}

#[test]
fn a_short_difference_table_is_refused() {
    let k = keys_with(0);
    let e = Tables::new(&[0i16; 16], &k).expect_err("too short to answer $60");
    assert_eq!(e, TableError::DiffsTooShort(16));
}

#[test]
fn the_search_finds_every_entry_at_its_own_index() {
    // $1ABD4's power-of-two walk, on a table shaped like a real one:
    // ascending, not a power of two in length, and crossing $8000 so
    // the unsigned comparison matters. A signed compare puts $8004
    // beneath $7FFC and the walk then misses both.
    let table: Vec<u16> = (0..173u16).map(|i| i.wrapping_mul(379)).collect();
    let mut sorted = table.clone();
    sorted.sort_unstable();
    sorted.dedup();
    assert!(sorted.len() > 160, "a table worth searching");

    for (want, key) in sorted.iter().copied().enumerate() {
        let (index, found) = classify::search(&sorted, key);
        assert!(found, "${key:04X} is in the table and was not found");
        assert_eq!(index, want, "${key:04X} answered the wrong index");
    }
}

#[test]
fn the_search_reports_a_key_the_table_has_not_got() {
    // THE FAILURE AN EDITOR EXISTS TO CATCH. The ROM assumes the code
    // it is handed is present and would spin here; what matters is that
    // an absent key is never reported as found, because the index it
    // lands on is a tile the hardware would draw without complaint.
    let sorted: Vec<u16> = (0..160u16).map(|i| i * 4).collect();
    let (_, found) = classify::search(&sorted, 3);
    assert!(!found, "3 is not a multiple of 4 and is not in the table");
    let (_, found) = classify::search(&sorted, 0xFFFF);
    assert!(!found, "$FFFF is past the end of the table");
}

#[test]
fn a_levels_library_counts_the_roads_its_cells_took() {
    // A block of flat cells with a rim around nothing: filling writes
    // exactly the cells named, so the four corners of each are equal
    // and every one of them is flat, while the rest of the lattice is
    // void. Changing fill_cells to write shared corners again would
    // put edge cells in here and move the count.
    let mut level = Level::new(8);
    let filled = level
        .fill_cells(Cell { row: 2, col: 2 }, 3, 3, 0x4002)
        .unwrap();
    assert_eq!(filled, 9);

    let d = diffs();
    let k = keys_with(0);
    let tables = Tables::new(&d, &k).unwrap();
    let references = vec![REF; level.lattice().rows as usize];
    let lib = classify::library(&level, &references, &tables).expect("classifies");

    assert_eq!(lib.roads.flat, 9, "the block");
    assert_eq!(lib.roads.void, level.cell_count() - 9, "everything else");
    assert_eq!(lib.roads.total(), level.cell_count());
    // Two stamps: the flat one and the void one.
    assert_eq!(lib.codes(), vec![0x0000, 0xF042]);
    assert_eq!(lib.demand[&0xF042], 9);
}

#[test]
fn a_library_needs_one_reference_per_row() {
    // A MISSING REFERENCE RECLASSIFIES A WHOLE ROW, and silently: with
    // one value shared by race 1's entire painted body, a default that
    // was right for most rows would hide being wrong in the rest.
    let level = Level::new(8);
    let d = diffs();
    let k = keys_with(0);
    let tables = Tables::new(&d, &k).unwrap();
    let e = classify::library(&level, &[REF; 4], &tables).expect_err("four for eight rows");
    assert!(e.contains("4 height references"), "{e}");
}

#[test]
fn a_column_step_is_one_cell_across_and_a_row_step_is_half_of_one() {
    // THE HARDWARE'S LAYOUT, and the two steps are what make it a
    // staggered 2:1 grid rather than a square one. Folding the row
    // parity out, or using 8 and 4 for a column, collapses the stagger
    // and the diamonds stop tiling.
    let at = classify::cell_pixel;
    let origin = at(Cell { row: 0, col: 0 });

    let across = at(Cell { row: 0, col: 1 });
    assert_eq!(across.0 - origin.0, 16, "a column step is a whole cell");
    assert_eq!(across.1 - origin.1, 0, "and stays on the same screen row");

    let down = at(Cell { row: 1, col: 0 });
    assert_eq!(down.0 - origin.0, 8, "a row step is half a cell across");
    assert_eq!(down.1 - origin.1, 4, "and half a cell down");

    // Two row steps return to the column's own x, which is the stagger
    // closing: rows 0 and 2 line up and row 1 sits between them.
    let two = at(Cell { row: 2, col: 0 });
    assert_eq!(two.0, origin.0);
    assert_eq!(two.1 - origin.1, 8);
}

#[test]
fn twenty_two_columns_span_the_arcades_own_width() {
    // 22 cells of 16 pixels is 352, which docs/level-format.md measures
    // against a 336 pixel display: the field is wider than the screen
    // and the ends are off it.
    let left = classify::cell_pixel(Cell { row: 0, col: 0 }).0;
    let right = classify::cell_pixel(Cell { row: 0, col: 21 }).0;
    assert_eq!(right - left + 16, 352);
}
