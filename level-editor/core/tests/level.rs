//! Checks for the level model: void, four words a cell, cell lookup.

use level_editor_core::lattice::{Cell, Corner, WORD_EAST, WORD_NORTH, WORD_WEST, cell_corners};
use level_editor_core::level::{CellKind, Level, LevelError, VOID};

const ROWS: i32 = 16;

#[test]
fn a_new_level_is_entirely_void() {
    let level = Level::new(ROWS);
    assert!(level.words().iter().flatten().all(|h| *h == VOID));
    assert_eq!(level.occupied_cells(), 0);
    assert_eq!(level.words().len(), level.cell_count());
}

#[test]
fn two_cells_can_hold_different_heights_for_a_corner_they_share() {
    // WHAT THE CORNER-SHAPED STORAGE COULD NOT DO. The ROM gives every
    // cell its own four words, so where the course steps down the two
    // cells along the edge disagree about it on purpose: that is a
    // wall. Race 1 disagrees 1494 times. Storing one height per shared
    // corner had to pick one of the two and turned the wall into a
    // slope.
    let mut level = Level::new(ROWS);
    let west = Cell { row: 4, col: 5 };
    let east = Cell { row: 4, col: 6 };
    assert_eq!(cell_corners(west)[WORD_EAST], cell_corners(east)[WORD_WEST]);

    level.set_cell_heights(west, [700, 700, 700, 700]).unwrap();
    level.set_cell_heights(east, [400, 400, 400, 400]).unwrap();

    assert_eq!(level.cell_heights(west).unwrap()[WORD_EAST], 700);
    assert_eq!(level.cell_heights(east).unwrap()[WORD_WEST], 400);
}

#[test]
fn setting_a_corner_moves_every_cell_that_shares_it() {
    // The authoring shortcut: a point of the surface moves for every
    // cell touching it, which is what a ramp builder wants. It is a
    // convenience over the storage now rather than a property of it,
    // so it needs asserting.
    let mut level = Level::new(ROWS);
    let cell = Cell { row: 4, col: 5 };
    let east = Cell { row: 4, col: 6 };

    let shared = cell_corners(cell)[WORD_EAST];
    assert_eq!(shared, cell_corners(east)[WORD_WEST]);

    level.set_height(shared, 300).unwrap();
    assert_eq!(level.cell_heights(cell).unwrap()[WORD_EAST], 300);
    assert_eq!(level.cell_heights(east).unwrap()[WORD_WEST], 300);
}

#[test]
fn set_cell_leaves_the_neighbors_alone() {
    // It used to move them, because the corners were shared storage.
    // A cell owns its words now, so filling one leaves a hard edge
    // rather than a rim, and the neighbor stays void.
    let mut level = Level::new(ROWS);
    let cell = Cell { row: 6, col: 3 };
    level.set_cell(cell, 500).unwrap();

    assert_eq!(level.cell_kind(cell), Ok(CellKind::Solid));
    let east = Cell { row: 6, col: 4 };
    assert_eq!(level.cell_kind(east), Ok(CellKind::Void));
    assert_eq!(level.cell_heights(east).unwrap()[WORD_WEST], VOID);
    assert_eq!(level.occupied_cells(), 1);
}

#[test]
fn corner_copies_finds_every_cell_that_names_a_corner() {
    // The inverse of cell_corners, and the thing set_height walks. A
    // copy it missed would leave one cell behind on an edit, which
    // reads as a crack in the surface.
    let level = Level::new(ROWS);
    let corner = cell_corners(Cell { row: 7, col: 4 })[WORD_NORTH];
    let copies = level.corner_copies(corner);
    assert_eq!(copies.len(), 4, "an interior corner has four: {copies:?}");
    for (cell, word) in copies {
        assert_eq!(cell_corners(cell)[word], corner);
    }
}

#[test]
fn a_cell_reads_its_four_corners_in_word_order() {
    // POSITIONAL PASS-THROUGH, and only that: slot i of cell_heights
    // holds the height of slot i of cell_corners, which is what lets a
    // caller index either with the same word constant. Which corner a
    // word IS belongs to the lattice tests, and spelling the four
    // names out here only froze their values: this test had the old
    // rotation baked in as 1, 2, 3, 4 against south, west, north,
    // east, so it failed on a fix it had nothing to say about.
    let mut level = Level::new(ROWS);
    let cell = Cell { row: 2, col: 1 };
    let c = cell_corners(cell);
    for (i, corner) in c.iter().enumerate() {
        level.set_height(*corner, (i as i16) + 1).unwrap();
    }
    assert_eq!(level.cell_heights(cell).unwrap(), [1, 2, 3, 4]);
}

#[test]
fn occupied_counts_cells_with_any_non_void_corner() {
    let mut level = Level::new(ROWS);
    let cell = Cell { row: 8, col: 2 };
    // One corner is enough: the cell exists, partly over void, which
    // is the platform-edge case the classifier gives its own path.
    level
        .set_height(cell_corners(cell)[WORD_NORTH], 1000)
        .unwrap();
    // That corner is shared, so the cells around it count too.
    assert!(level.occupied_cells() >= 1);
    assert!(level.occupied_cells() <= 4);
}

#[test]
fn naming_something_outside_the_lattice_is_an_error() {
    let mut level = Level::new(ROWS);

    // Past the narrowed width of an odd row.
    let bad = Cell { row: 1, col: 21 };
    assert_eq!(level.cell_heights(bad), Err(LevelError::NoSuchCell(bad)));
    assert!(!level.has_cell(bad));
    // The even row above it does hold that column.
    assert!(level.has_cell(Cell { row: 0, col: 21 }));

    let nowhere = Corner { row: 9999, k: 9999 };
    assert_eq!(
        level.set_height(nowhere, 1),
        Err(LevelError::NoSuchCorner(nowhere))
    );
}
