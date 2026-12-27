//! Checks for the interchange format: the round trip, and the
//! refusals that keep a half-understood file from loading quietly.

use level_editor_core::format::{self, FORMAT_VERSION, ParseError};
use level_editor_core::lattice::{Cell, Corner, WORD_EAST, WORD_WEST};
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
    assert_eq!(after.words(), before.words());
    assert_eq!(after.counts(), before.counts());
    // And writing it again gives the same bytes, so the format has no
    // state that only survives one trip.
    assert_eq!(format::write(&after), text);
}

#[test]
fn two_cells_keep_their_own_height_for_a_corner_they_share() {
    // THE WHOLE REASON FOR VERSION 2. The ROM stores four words a cell
    // and lets neighbors disagree about the edge between them, which is
    // how a wall is written rather than a slope; race 1 does it 1494
    // times. A format that kept one height per shared corner would
    // carry one of these two cells across and quietly drop the other.
    let mut level = Level::new(8);
    let west = Cell { row: 3, col: 5 };
    let east = Cell { row: 3, col: 6 };
    level.set_cell_heights(west, [H, H, H, H]).unwrap();
    level
        .set_cell_heights(east, [H - 40, H - 40, H - 40, H - 40])
        .unwrap();

    let text = format::write(&level);
    let back = format::parse(&text).expect("parses");

    assert_eq!(back.cell_heights(west).unwrap()[WORD_EAST], H);
    assert_eq!(back.cell_heights(east).unwrap()[WORD_WEST], H - 40);
}

#[test]
fn void_is_written_compactly_and_read_back_as_a_height() {
    let text = format::write(&Level::new(4));
    assert!(text.contains(" ."), "void is a dot:\n{text}");
    assert!(!text.contains(" 0,0"), "not spelled out as zeros:\n{text}");
    let back = format::parse(&text).unwrap();
    assert!(back.words().iter().flatten().all(|h| *h == 0));
}

#[test]
fn a_row_of_the_wrong_width_is_refused() {
    // The row's LENGTH is what says the lattice was understood: odd
    // rows are narrowed to 21 and even ones hold 22. An earlier format
    // wrote each row's first index instead, which for cells would be 0
    // on every line and so could never disagree with anything.
    let level = Level::new(14);
    let text = format::write(&level);

    let long: String = text
        .lines()
        .map(|l| {
            if l.starts_with("3 ") {
                format!("{l} .")
            } else {
                l.to_string()
            }
        })
        .collect::<Vec<_>>()
        .join("\n");
    let e = format::parse(&long).unwrap_err();
    assert!(
        e.message.contains("not on a"),
        "a 22nd cell on an odd row: {e}"
    );

    let short: String = text
        .lines()
        .map(|l| {
            if l.starts_with("2 ") {
                let mut parts: Vec<&str> = l.split(' ').collect();
                parts.pop();
                parts.join(" ")
            } else {
                l.to_string()
            }
        })
        .collect::<Vec<_>>()
        .join("\n");
    let e = format::parse(&short).unwrap_err();
    assert!(
        e.message.contains("is missing"),
        "an even row one short: {e}"
    );
}

#[test]
fn a_cell_needs_all_four_of_its_words() {
    let text = format::write(&Level::new(4)).replacen(" .", " 16384,16384", 1);
    let e = format::parse(&text).unwrap_err();
    assert!(e.message.contains("has 2 words"), "{e}");

    let text = format::write(&Level::new(4)).replacen(" .", " 1,2,3,4,5", 1);
    let e = format::parse(&text).unwrap_err();
    assert!(e.message.contains("more than four"), "{e}");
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
fn a_cell_the_lattice_does_not_have_is_refused() {
    let text = format::write(&Level::new(4));
    let bad = format!("{text}99 .\n");
    let e = format::parse(&bad).unwrap_err();
    assert!(e.message.contains("not on a"), "{e}");
}

#[test]
fn a_missing_cell_is_refused_because_void_is_a_value() {
    // Void is a height, not an absence, so an omitted cell cannot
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
fn a_cell_written_twice_is_refused() {
    let text = format::write(&Level::new(4));
    let twice = format!("{text}0 .\n");
    let e: ParseError = format::parse(&twice).unwrap_err();
    assert!(e.message.contains("written twice"), "{e}");
}

#[test]
fn comments_and_blank_lines_are_ignored() {
    let level = built();
    let text = format::write(&level);
    let noisy = text.replace("cells\n", "\n# a note\ncells   # another\n");
    let back = format::parse(&noisy).expect("parses with comments");
    assert_eq!(back.words(), level.words());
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
