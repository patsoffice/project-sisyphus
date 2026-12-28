//! Checks for the interchange format: the round trip, and the
//! refusals that keep a half-understood file from loading quietly.

use level_editor_core::decal::{Art, Decal};
use level_editor_core::format::{self, FORMAT_VERSION, ParseError};
use level_editor_core::lattice::{self, Cell, Corner, WORD_EAST, WORD_WEST};
use level_editor_core::level::{Level, Respawn};
use level_editor_core::pipe::{Anchor, Pipe};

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

#[test]
fn respawn_points_survive_the_round_trip_in_the_roms_order() {
    // ORDER IS DATA. The game walks the list from the top and two
    // entries may name one cell with different groups, so a reader
    // that sorted or deduplicated would answer a different list than
    // the cartridge holds. These are out of order and name one cell
    // twice, so either would show up here.
    let mut level = built();
    let points = [
        Respawn {
            cell: Cell { row: 9, col: 3 },
            group: 7,
        },
        Respawn {
            cell: Cell { row: 2, col: 4 },
            group: 0,
        },
        Respawn {
            cell: Cell { row: 9, col: 3 },
            group: 1,
        },
    ];
    for point in points {
        level.add_respawn(point).unwrap();
    }

    let text = format::write(&level);
    let back = format::parse(&text).expect("parses");
    assert_eq!(back.respawns(), points, "the list, in the order written");
    // And the second trip is the same bytes, so nothing about the
    // section survives only one of them.
    assert_eq!(format::write(&back), text);
}

#[test]
fn a_level_with_no_points_writes_no_respawn_section() {
    // A level with no points reads exactly as it did before the
    // section existed, so nothing was added to every file to carry a
    // list most of them have not got. Writing a bare head makes this
    // fail.
    let text = format::write(&built());
    assert!(!text.contains("respawn"), "nothing about respawn:\n{text}");
    assert!(format::parse(&text).is_ok(), "and it still reads back");
}

#[test]
fn the_respawn_section_may_follow_the_cells() {
    // THE REASON THE READER TRACKS A SECTION rather than setting a
    // flag at `cells` and treating every later line as a cell row.
    // Under that reader this file's `respawn` head parsed as a cell
    // row, so a section could only ever be added ahead of the cells.
    let mut text = format::write(&built());
    text.push_str("respawn\n2 4 3\n");
    let back = format::parse(&text).expect("parses with the section last");
    assert_eq!(back.respawns().len(), 1);
    assert_eq!(back.respawns()[0].group, 3);
}

#[test]
fn a_respawn_point_off_the_lattice_is_refused() {
    // For the reason a cell off the lattice is: the file is describing
    // a shape this one is not. Column 40 is past even an even row's 22.
    let mut text = format::write(&built());
    text.push_str("respawn\n2 40 0\n");
    let e = format::parse(&text).expect_err("column 40 is not on the lattice");
    assert!(e.message.contains("respawn point"), "{e}");
}

#[test]
fn a_repeated_section_is_refused() {
    // As a repeated key is. Two blocks would merge, and the reader
    // would report the collision at a line that looks fine.
    let mut text = format::write(&built());
    text.push_str("respawn\n2 4 0\nrespawn\n2 5 0\n");
    let e = format::parse(&text).expect_err("two respawn sections");
    assert!(e.message.contains("given twice"), "{e}");
}

#[test]
fn a_respawn_group_past_a_byte_is_refused() {
    // The cartridge holds one byte, so 256 is describing something the
    // record cannot carry. Refused rather than truncated, which would
    // load group 0 and say nothing.
    let mut text = format::write(&built());
    text.push_str("respawn\n2 4 256\n");
    let e = format::parse(&text).expect_err("256 does not fit in a byte");
    assert!(e.message.contains("byte"), "{e}");
}

#[test]
fn a_decal_survives_the_round_trip_with_its_placement() {
    let mut before = built();
    let art = |n: u8| Art::new(2, 2, vec![n; 2 * 2 * 4]).unwrap();
    before.add_decal(Decal::new("banner.png", art(9), Cell { row: 4, col: 6 }, (3, 1)).unwrap());
    before.add_decal(
        Decal::new(
            "a name with spaces.png",
            art(7),
            Cell { row: 9, col: 2 },
            (2, 4),
        )
        .unwrap()
        .turned(3)
        .unlit(),
    );

    let text = format::write(&before);
    // The loader is handed the name the file wrote, and nothing else:
    // a mismatch here would mean the writer and the reader disagree
    // about which field the source is.
    let after = format::parse_with_art(&text, |source| match source {
        "banner.png" => Ok(art(9)),
        "a name with spaces.png" => Ok(art(7)),
        other => Err(format!("asked for `{other}`, which was never written")),
    })
    .expect("parses");

    assert_eq!(after.decals().len(), 2);
    let second = &after.decals()[1];
    assert_eq!(second.source(), "a name with spaces.png");
    assert_eq!(second.origin(), Cell { row: 9, col: 2 });
    assert_eq!(second.span(), (2, 4));
    assert_eq!(second.turns(), 3);
    assert!(!second.is_lit());
    assert!(after.decals()[0].is_lit());
    assert_eq!(format::write(&after), text);
}

#[test]
fn a_reader_with_no_art_refuses_a_level_that_paints() {
    // DROPPING THE DECAL WOULD LOAD AND RENDER. A level missing its
    // paint looks like a level that never had any, and the only sign
    // is a stamp count that moved, so the plain reader says no.
    let mut level = built();
    level.add_decal(
        Decal::new(
            "banner.png",
            Art::new(1, 1, vec![0, 0, 0, 255]).unwrap(),
            Cell { row: 4, col: 6 },
            (1, 1),
        )
        .unwrap(),
    );
    let text = format::write(&level);
    let e = format::parse(&text).unwrap_err();
    assert!(
        e.message.contains("banner.png"),
        "the refusal does not name the art: {e}"
    );
    // And the same text loads once a loader is supplied, so what was
    // refused is the missing loader and not the file.
    assert!(
        format::parse_with_art(&text, |_| Ok(Art::new(1, 1, vec![0, 0, 0, 255]).unwrap())).is_ok()
    );
}

/// A level with ground under the cells a rail is anchored to.
fn railed() -> Level {
    let mut level = built();
    // `built` raises two blocks; a rail needs terrain under every
    // anchor, so this gives it a strip of its own.
    level
        .fill_cells(Cell { row: 3, col: 1 }, 10, 10, H)
        .unwrap();
    level
}

#[test]
fn a_pipe_survives_the_round_trip_with_its_anchors() {
    let mut before = railed();
    before
        .add_pipe(Pipe::new(vec![Anchor::at(4, 2), Anchor::at(4, 5), Anchor::at(8, 5)]).unwrap())
        .expect("over the terrain this level has");
    before
        .add_pipe(Pipe::new(vec![Anchor::at(9, 2), Anchor::at(11, 2)]).unwrap())
        .expect("over the terrain this level has");

    let text = format::write(&before);
    let after = format::parse(&text).expect("parses");
    assert_eq!(after.pipes().len(), 2);
    assert_eq!(after.pipes()[0].anchors(), before.pipes()[0].anchors());
    assert_eq!(after.pipes()[1].anchors(), before.pipes()[1].anchors());
    assert_eq!(format::write(&after), text);

    // NO HEIGHT IN THE TEXT. A rail reads its height off the terrain,
    // so writing one would be a number the next terrain edit makes
    // wrong, and this is what stops one creeping back in.
    let run = text
        .lines()
        .find(|l| l.starts_with("4,2"))
        .expect("the first run's line");
    assert_eq!(run, "4,2 4,5 8,5");
}

#[test]
fn a_rail_rides_over_the_terrain_it_is_anchored_to() {
    // THE WHOLE POINT OF DROPPING THE HEIGHT. An anchor names a facet
    // and the height comes from the field, so raising the ground
    // raises the rail with it and nothing in the file changes.
    //
    // ALL FOUR CELLS OF THE FACET, because its middle is their mean:
    // raising one of them would lift the rail by a quarter of the
    // step, which is right and tells a reader nothing.
    let facet = Corner { row: 4, k: 2 };
    let mut level = railed();
    let low = level
        .anchor_height(Anchor::at(facet.row, facet.k))
        .expect("ground");
    for (cell, _) in lattice::corner_cells(facet) {
        level.fill_cells(cell, 1, 1, H + 300).unwrap();
    }
    let high = level
        .anchor_height(Anchor::at(facet.row, facet.k))
        .expect("ground");
    assert_eq!(high - low, 300, "the rail did not follow the ground up");

    // And it rides OVER the ground rather than in it.
    assert!(
        high > H + 300,
        "the rail sits at {high} on ground of {}",
        H + 300
    );
}

#[test]
fn an_anchor_with_no_ground_under_it_is_refused() {
    // A RAIL TAKES ITS HEIGHT FROM THE TERRAIN, so over void there is
    // nothing to take: the leg would be drawn to the bottom of the
    // world. Letting it through draws a rail plunging off the screen,
    // which is a render away from being noticed and a file nobody can
    // read back.
    let mut level = railed();
    let e = level
        // ON THE LATTICE AND STILL VOID, which is the case the lattice
        // check cannot reach: row 0 is a real cell with no terrain in
        // it. An anchor off the lattice fails the other check and
        // would hide this one.
        .add_pipe(Pipe::new(vec![Anchor::at(4, 2), Anchor::at(0, 0)]).unwrap())
        .unwrap_err();
    assert!(e.contains("void"), "unhelpful refusal: {e}");

    let e = level
        .add_pipe(Pipe::new(vec![Anchor::at(4, 2), Anchor::at(900, 900)]).unwrap())
        .unwrap_err();
    assert!(e.contains("lattice"), "unhelpful refusal: {e}");
}

#[test]
fn a_malformed_anchor_is_refused_rather_than_half_read() {
    let head = format!("sisyphus-level {FORMAT_VERSION}\nrows 4\ncolumns 4\npipe\n");
    let cells = "cells\n0 .\n1 .\n2 .\n3 .\n";
    let bad = |run: &str| {
        format::parse(&format!("{head}{run}\n{cells}"))
            .unwrap_err()
            .message
    };
    // ONE NUMBER IS NOT AN ANCHOR. Read as far as it goes and the
    // column would default, putting a rail on a facet nobody named.
    assert!(
        bad("0 1,1").contains("missing a facet column"),
        "{}",
        bad("0 1,1")
    );
    assert!(
        bad("0,0,0 1,1").contains("more than a row"),
        "{}",
        bad("0,0,0 1,1")
    );
    assert!(bad("0,x 1,1").contains("found `x`"), "{}", bad("0,x 1,1"));
    assert!(bad("0,0").contains("anchors"), "{}", bad("0,0"));
    // Two anchors on one facet have no leg between them.
    assert!(
        bad("1,1 1,1 2,2").contains("no direction"),
        "{}",
        bad("1,1 1,1 2,2")
    );
}

#[test]
fn a_foot_anchor_survives_the_round_trip_and_reads_as_a_post() {
    // THE ONE BIT AN ANCHOR CARRIES BESIDES ITS CELL. Dropped on the
    // way out, the file describes a fence floating over the floor;
    // dropped on the way in, the post is a leg of no length and the
    // parser refuses the file it just wrote.
    let mut before = railed();
    before
        .add_pipe(
            Pipe::new(vec![
                Anchor::foot(4, 2),
                Anchor::at(4, 2),
                Anchor::at(4, 5),
                Anchor::at(8, 5),
                Anchor::foot(8, 5),
            ])
            .unwrap(),
        )
        .expect("over the terrain this level has");

    let text = format::write(&before);
    let after = format::parse(&text).expect("parses");
    assert_eq!(after.pipes().len(), 1);
    assert_eq!(after.pipes()[0].anchors(), before.pipes()[0].anchors());
    assert_eq!(format::write(&after), text);

    let run = text
        .lines()
        .find(|l| l.starts_with("4,2f"))
        .expect("the run's line");
    assert_eq!(run, "4,2f 4,2 4,5 8,5 8,5f");

    // AND THE FOOT IS LOWER THAN WHAT STANDS ON IT, which is the half
    // of this the text cannot show: a round trip that read the letter
    // and then ignored it would match every assert above.
    let anchors = after.pipes()[0].anchors();
    let height = |a: Anchor| after.anchor_height(a).expect("ground under the anchor");
    assert!(
        height(anchors[0]) < height(anchors[1]),
        "the foot came back at {} against {} for the rail over it",
        height(anchors[0]),
        height(anchors[1])
    );
}

/// THE PROSE SURVIVES A SAVE, which is the whole reason notes exist.
///
/// The practice race carries 62 lines saying where its cells came from,
/// how the respawn tiles were converted, why the GOAL sign is laid
/// unlit, and which red shapes on the arcade's map are NOT rails. A
/// save rebuilt the file from the model and the model had never been
/// told any of it, so all 62 went and the writer's stock headings came
/// back in their place.
///
/// SAVING A LEVEL NOBODY EDITED CHANGES NOTHING, which is the property
/// a save button needs and is stronger than counting what came back:
/// byte identity cannot be satisfied by a writer that keeps the prose
/// and moves it.
#[test]
fn a_level_keeps_its_prose_across_a_round_trip() {
    let path = concat!(env!("CARGO_MANIFEST_DIR"), "/../levels/practice-race.level");
    let text = std::fs::read_to_string(path).expect("the practice race");
    let before = text
        .lines()
        .filter(|l| l.trim_start().starts_with('#'))
        .count();
    assert!(
        before > 50,
        "the file this is written from has only {before} comment lines"
    );

    let level = level_editor_core::format::parse_with_art(&text, |_| {
        Ok(Art::new(1, 1, vec![0, 0, 0, 255]).unwrap())
    })
    .expect("the practice race parses");
    let again = level_editor_core::format::write(&level);

    assert_eq!(
        again, text,
        "the practice race does not survive a save unchanged"
    );

    // AND THE SAME CLAIM NARROWED TO THE LINES THAT WENT, so a failure
    // says whether the prose was lost or something else moved.
    let kept: Vec<&str> = again
        .lines()
        .filter(|l| l.trim_start().starts_with('#'))
        .collect();
    assert_eq!(
        kept.len(),
        before,
        "the round trip came back with {} comment lines, not {before}",
        kept.len()
    );
    for line in text
        .lines()
        .filter(|l| l.trim_start().starts_with('#'))
        .collect::<Vec<_>>()
    {
        assert!(
            kept.contains(&line),
            "the round trip lost this line: {line}"
        );
    }
}

/// WHERE A COMMENT IS NOT KEPT, pinned so the limit is a decision and
/// not an accident.
///
/// A block above a section's head is that section's heading and comes
/// back. A comment sitting among the data lines has nothing to be
/// anchored to, because the writer rebuilds those lines from the model,
/// and letting it drift down to the next head would put a note about
/// one rail above `cells`. It is dropped, and dropping it has to stay
/// deliberate: making it lossless later means changing this test.
#[test]
fn a_comment_among_the_data_lines_is_not_kept() {
    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 18, 16, H)
        .expect("a plate to stand rails on");
    for row in [8, 16] {
        level
            .add_pipe(Pipe::new(vec![Anchor::foot(row, 3), Anchor::at(row, 3)]).expect("a rail"))
            .expect("a rail on the plate");
    }

    // WRITTEN BY THE WRITER, so the fixture is a file this reader
    // accepts and the test is about the comments and nothing else.
    let text = format::write(&level).replace("8,3f 8,3\n", "8,3f 8,3\n# between two rails\n");
    assert!(
        text.contains("# between two rails"),
        "the fixture did not get its interior comment"
    );

    let read = format::parse(&text).expect("it parses");
    let again = format::write(&read);

    assert!(
        again.contains("# A Sisyphus level height field"),
        "the heading went"
    );
    assert!(again.contains("# pipe: <row>,<k>"), "the pipe heading went");
    assert!(
        !again.contains("# between two rails"),
        "a comment among the data lines came back, so this test is now \
         the stale half of a better reader"
    );
    assert_eq!(read.pipes().len(), 2, "both rails should still be read");
}
