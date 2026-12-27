//! Checks for the interchange format: the round trip, and the
//! refusals that keep a half-understood file from loading quietly.

use level_editor_core::format::{self, FORMAT_VERSION, ParseError};
use level_editor_core::lattice::{Cell, Corner};
use level_editor_core::level::Level;

const H: i16 = 16384;

fn built() -> Level {
    let mut level = Level::new(14);
    level.fill_cells(Cell { row: 2, col: 4 }, 4, 5, H).unwrap();
    level
        .fill_cells(Cell { row: 8, col: 12 }, 4, 5, 16256)
        .unwrap();
    level.set_height(Corner { row: 4, k: 6 }, 16320).unwrap();
    level
}

#[test]
fn a_level_survives_the_round_trip_exactly() {
    let before = built();
    let text = format::write(&before);
    let after = format::parse(&text).expect("parses");

    assert_eq!(after.lattice(), before.lattice());
    assert_eq!(after.heights(), before.heights());
    assert_eq!(after.counts(), before.counts());
    // And writing it again gives the same bytes, so the format has no
    // state that only survives one trip.
    assert_eq!(format::write(&after), text);
}

#[test]
fn void_is_written_compactly_and_read_back_as_a_height() {
    let text = format::write(&Level::new(4));
    assert!(text.contains(" ."), "void is a dot:\n{text}");
    assert!(!text.contains(" 0 0"), "not spelled out as zeros:\n{text}");
    let back = format::parse(&text).unwrap();
    assert!(back.heights().iter().all(|h| *h == 0));
}

#[test]
fn the_first_k_is_written_because_rows_do_not_all_start_at_zero() {
    // The last corner row begins at k 1: the final cell row is
    // narrowed and its south corners carry the stagger. A reader
    // assuming zero would shift that row by one and corrupt it
    // silently.
    let level = Level::new(14);
    let text = format::write(&level);
    let last = text.lines().last().unwrap();
    assert!(
        last.starts_with("14 1 "),
        "last row starts at k 1: `{last}`"
    );

    let back = format::parse(&text).unwrap();
    assert_eq!(back.corners(), level.corners());
}

#[test]
fn a_file_with_the_wrong_version_is_refused() {
    let text = format::write(&Level::new(4));
    let bumped = text.replace(
        &format!("sisyphus-level {FORMAT_VERSION}"),
        &format!("sisyphus-level {}", FORMAT_VERSION + 1),
    );
    let e = format::parse(&bumped).unwrap_err();
    assert!(e.message.contains("format version"), "{e}");
}

#[test]
fn something_that_is_not_a_level_file_is_refused() {
    let e = format::parse("hello\nworld\n").unwrap_err();
    assert_eq!(e.line, 1);
    assert!(e.message.contains("sisyphus-level"), "{e}");
}

#[test]
fn an_unknown_key_is_an_error_rather_than_skipped() {
    // A reader that skipped what it did not understand would load
    // half a level and say nothing. Each new header field costs a
    // version bump instead.
    let text = format::write(&Level::new(4)).replace("rows 4", "origin -16144\nrows 4");
    let e = format::parse(&text).unwrap_err();
    assert!(e.message.contains("unknown key `origin`"), "{e}");
}

#[test]
fn a_corner_the_lattice_does_not_have_is_refused() {
    let text = format::write(&Level::new(4));
    let bad = format!("{text}2 99 7\n");
    let e = format::parse(&bad).unwrap_err();
    assert!(e.message.contains("not on a"), "{e}");
}

#[test]
fn a_missing_corner_is_refused_because_void_is_a_value() {
    // Void is a height, not an absence, so an omitted corner cannot
    // default to it: the file would load as a different level.
    let text = format::write(&Level::new(6));
    let dropped: String = text
        .lines()
        .filter(|l| !l.starts_with("3 "))
        .collect::<Vec<_>>()
        .join("\n");
    let e = format::parse(&dropped).unwrap_err();
    assert!(e.message.contains("is missing"), "{e}");
}

#[test]
fn a_corner_written_twice_is_refused() {
    let text = format::write(&Level::new(4));
    let twice = format!("{text}0 0 . .\n");
    let e: ParseError = format::parse(&twice).unwrap_err();
    assert!(e.message.contains("written twice"), "{e}");
}

#[test]
fn comments_and_blank_lines_are_ignored() {
    let level = built();
    let text = format::write(&level);
    let noisy = text.replace("heights\n", "\n# a note\nheights   # another\n");
    let back = format::parse(&noisy).expect("parses with comments");
    assert_eq!(back.heights(), level.heights());
}

#[test]
fn a_bad_height_names_its_line() {
    let text = format::write(&Level::new(4)).replacen(" .", " oops", 1);
    let e = format::parse(&text).unwrap_err();
    assert!(e.line > 0, "the error carries a line number: {e}");
    assert!(e.message.contains("oops"), "{e}");
}

#[test]
fn a_column_count_below_one_is_refused() {
    // `rows` had this guard and `columns` did not, and the hole was
    // quiet rather than loud: no cells means no corners, so the
    // both-directions check in the builder has nothing to compare and
    // the file loads as a level with no terrain in it.
    let text = format::write(&Level::new(4)).replace("columns 22", "columns 0");
    let e = format::parse(&text).unwrap_err();
    assert!(e.message.contains("columns must be at least 1"), "{e}");

    let text = format::write(&Level::new(4)).replace("columns 22", "columns -3");
    let e = format::parse(&text).unwrap_err();
    assert!(e.message.contains("columns must be at least 1"), "{e}");
}

#[test]
fn a_header_key_given_twice_is_refused() {
    // The same rule as an unknown key: a reader that silently took
    // the last would load two different files as the same level.
    let text = format::write(&Level::new(4)).replace("rows 4", "rows 9\nrows 4");
    let e = format::parse(&text).unwrap_err();
    assert!(e.message.contains("`rows` is given twice"), "{e}");

    let text = format::write(&Level::new(4)).replace("columns 22", "columns 22\ncolumns 21");
    let e = format::parse(&text).unwrap_err();
    assert!(e.message.contains("`columns` is given twice"), "{e}");
}
