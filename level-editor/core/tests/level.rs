//! Checks for the level model: void, corner sharing, cell lookup.

use level_editor_core::lattice::{Cell, Corner, WORD_EAST, WORD_NORTH, WORD_WEST, cell_corners};
use level_editor_core::level::{Level, LevelError, VOID};

const ROWS: i32 = 16;

#[test]
fn a_new_level_is_entirely_void() {
    let level = Level::new(ROWS);
    assert!(level.heights().iter().all(|h| *h == VOID));
    assert_eq!(level.occupied_cells(), 0);
    assert_eq!(level.heights().len(), level.corner_count());
}

#[test]
fn setting_a_corner_moves_every_cell_that_shares_it() {
    // THE POINT OF STORING HEIGHTS ON CORNERS. A caller cannot set two
    // disagreeing values for one point, because there is only one, so
    // the sharing the ROM's overlapping strips rely on is structural
    // here rather than maintained.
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
fn set_cell_also_moves_the_neighbors_sharing_those_corners() {
    // Named in set_cell's own docs as a sharp edge. Asserting it keeps
    // it a documented behavior rather than a surprise.
    let mut level = Level::new(ROWS);
    let cell = Cell { row: 6, col: 3 };
    level.set_cell(cell, 500).unwrap();

    let east = Cell { row: 6, col: 4 };
    assert_eq!(level.cell_heights(east).unwrap()[WORD_WEST], 500);
    // The other three of the neighbor are untouched.
    assert_eq!(level.cell_heights(east).unwrap()[WORD_EAST], VOID);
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
