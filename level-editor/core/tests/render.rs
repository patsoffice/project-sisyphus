//! Checks for the ASCII map and the cell classification under it.

use level_editor_core::lattice::Cell;
use level_editor_core::level::{CellKind, Level};
use level_editor_core::render;

const H: i16 = 16384;

#[test]
fn an_empty_level_is_all_void() {
    let level = Level::new(6);
    let map = render::ascii(&level);
    assert!(map.contains("nothing placed yet"), "{map}");
    assert!(map.contains("0 solid, 0 edge"), "{map}");
    // The map BODY only: "legend:" and "counts:" carry colons of
    // their own, which is what made the first draft of this check
    // fail against correct output.
    assert!(
        !body(&map).contains(':'),
        "no rim without anything placed:\n{map}"
    );
}

#[test]
fn a_filled_block_is_solid_with_no_rim() {
    // Filling used to leave a ring of edge cells, because the corners
    // were shared storage and writing the block's wrote its neighbors'
    // too. A cell owns its four words now, so the caller gets the 16
    // it asked for and nothing else.
    let mut level = Level::new(12);
    let filled = level.fill_cells(Cell { row: 4, col: 8 }, 4, 4, H).unwrap();
    assert_eq!(filled, 16);

    let counts = level.counts();
    assert_eq!(counts.solid, 16, "the cells asked for");
    assert_eq!(counts.edge, 0, "and no rim around them");
    assert_eq!(
        counts.solid + counts.edge + counts.void,
        level.cell_count(),
        "every cell is exactly one kind"
    );

    assert_eq!(
        level.cell_kind(Cell { row: 5, col: 9 }).unwrap(),
        CellKind::Solid
    );
    assert!(level.is_flat(Cell { row: 5, col: 9 }).unwrap());
    assert_eq!(
        level.cell_kind(Cell { row: 4, col: 7 }).unwrap(),
        CellKind::Void
    );
}

#[test]
fn a_cell_holding_some_of_its_words_is_an_edge_cell() {
    // How the ROM's own rim arrives: the strip painter writes a cell
    // only the corners the strip owns, so a cell on the course
    // boundary carries two or three real heights and zeros elsewhere.
    // 482 of race 1's 2009 painted cells are these. The kind has to
    // survive the move to per-cell storage or the import loses the rim.
    let mut level = Level::new(12);
    let cell = Cell { row: 5, col: 9 };
    level.set_cell_heights(cell, [H, H, 0, 0]).unwrap();

    assert_eq!(level.cell_kind(cell).unwrap(), CellKind::Edge);
    assert!(!level.is_flat(cell).unwrap());
    let counts = level.counts();
    assert_eq!(counts.edge, 1);
    assert_eq!(counts.solid, 0);
}

#[test]
fn the_map_shows_the_block_its_edges_and_the_legend() {
    let mut level = Level::new(12);
    level.fill_cells(Cell { row: 4, col: 8 }, 4, 4, H).unwrap();
    // A half written cell beside the block, which is the shape the
    // strip painter leaves on a course boundary. Without one there is
    // no edge cell on the map at all, since filling no longer makes a
    // rim, and the ':' check below would be asserting nothing.
    level
        .set_cell_heights(Cell { row: 4, col: 12 }, [H, H, 0, 0])
        .unwrap();
    let map = render::ascii(&level);

    assert!(
        map.contains(&format!("0={H}")),
        "legend names the height:\n{map}"
    );
    assert!(map.contains('0'), "a flat cell shows its legend char");
    assert!(body(&map).contains(':'), "the edge cell shows:\n{map}");
    assert!(map.contains('.'), "void shows");
    assert!(map.contains("16 solid"), "{map}");

    // Odd rows are shifted one character, which is the stagger at the
    // only resolution ASCII has. Without it the map is a lie: a column
    // of characters would not be a column of cells.
    let lines: Vec<&str> = map.lines().collect();
    let row4 = lines.iter().find(|l| l.starts_with("   4 ")).unwrap();
    let row5 = lines.iter().find(|l| l.starts_with("   5 ")).unwrap();
    assert_eq!(&row4[5..6], ".", "an even row starts at its first cell");
    assert_eq!(&row5[5..6], " ", "an odd row is indented one");
}

#[test]
fn a_sloped_cell_is_summarized_rather_than_described() {
    let mut level = Level::new(8);
    level.fill_cells(Cell { row: 2, col: 2 }, 2, 2, H).unwrap();
    // Lift one corner so a solid cell stops being flat.
    let cell = Cell { row: 2, col: 2 };
    let corner = level_editor_core::lattice::cell_corners(cell)[0];
    level.set_height(corner, H + 64).unwrap();

    assert_eq!(level.cell_kind(cell).unwrap(), CellKind::Solid);
    assert!(!level.is_flat(cell).unwrap(), "no longer flat");
    let map = render::ascii(&level);
    assert!(map.contains('*'), "a slope is marked:\n{map}");
}

#[test]
fn filling_off_the_edge_clips_rather_than_failing() {
    // An odd row holds 21 cells, so a rectangle reaching column 21 on
    // one row and not the next must do the sensible thing.
    let mut level = Level::new(6);
    let filled = level.fill_cells(Cell { row: 0, col: 20 }, 3, 5, H).unwrap();
    // Rows 0 and 2 hold columns 20 and 21; row 1 holds only 20.
    assert_eq!(filled, 5);
    assert_eq!(level.counts().solid, 5);
}

#[test]
fn a_degenerate_fill_does_nothing() {
    let mut level = Level::new(6);
    assert_eq!(
        level.fill_cells(Cell { row: 0, col: 0 }, 0, 4, H).unwrap(),
        0
    );
    assert_eq!(
        level.fill_cells(Cell { row: 0, col: 0 }, 4, -1, H).unwrap(),
        0
    );
    assert_eq!(level.counts().solid, 0);
}

/// The grid rows only, without the ruler, legend or counts lines.
fn body(map: &str) -> String {
    map.lines()
        .filter(|l| l.len() > 4 && l[..4].trim().parse::<i32>().is_ok())
        .collect::<Vec<_>>()
        .join("\n")
}
