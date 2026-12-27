//! The committed levels, as artifacts the format has to keep reading.
//!
//! `levels/practice-race.level` was not authored: it is race 1's own
//! height field, captured from the cells buffer while the ROM built it.
//! That makes it the one test input here that no change to this crate
//! can quietly move, so it is where the format and the storage get
//! checked against something outside themselves.

use std::path::PathBuf;

use level_editor_core::format;
use level_editor_core::lattice::{Cell, WORD_EAST, WORD_NORTH, WORD_SOUTH, WORD_WEST};
use level_editor_core::level::{CellKind, Level, VOID};

fn practice() -> Level {
    let path: PathBuf = [
        env!("CARGO_MANIFEST_DIR"),
        "..",
        "levels",
        "practice-race.level",
    ]
    .iter()
    .collect();
    let text = std::fs::read_to_string(&path)
        .unwrap_or_else(|e| panic!("reading {}: {e}", path.display()));
    format::parse(&text).unwrap_or_else(|e| panic!("parsing {}: {e}", path.display()))
}

#[test]
fn the_practice_race_loads_with_the_counts_the_rom_painted() {
    let level = practice();
    let lattice = level.lattice();
    assert_eq!(lattice.rows, 160, "the header's +$18");
    assert_eq!(lattice.columns, 22);
    assert_eq!(level.cell_count(), 3440, "160 rows alternating 22 and 21");

    let counts = level.counts();
    assert_eq!(counts.solid, 1515);
    assert_eq!(counts.edge, 494);
    assert_eq!(counts.void, 1431);
    assert_eq!(level.occupied_cells(), 2009, "what the painter touched");
}

#[test]
fn the_practice_race_still_holds_its_walls() {
    // THE ASSERTION THAT CATCHES A SLIDE BACK TO SHARED CORNERS. Each
    // of these is two cells side by side that disagree about the edge
    // between them, which is a wall rather than a slope. One height per
    // shared corner has to pick one of the two, so this count would
    // collapse rather than fail loudly.
    let level = practice();
    let mut walls = 0;
    for cell in level.lattice().cells() {
        let east = Cell {
            row: cell.row,
            col: cell.col + 1,
        };
        let (Ok(here), Ok(there)) = (level.cell_heights(cell), level.cell_heights(east)) else {
            continue;
        };
        if here[WORD_EAST] != VOID
            && there[WORD_WEST] != VOID
            && here[WORD_EAST] != there[WORD_WEST]
        {
            walls += 1;
        }
    }
    assert_eq!(walls, 596, "east/west edges the two cells disagree about");
}

#[test]
fn the_practice_race_survives_the_round_trip() {
    let level = practice();
    let text = format::write(&level);
    let back = format::parse(&text).expect("parses what it wrote");
    assert_eq!(back.words(), level.words());
}

#[test]
fn every_rim_cell_of_the_practice_race_has_two_adjacent_corners() {
    // Read off sis_1aa38 and then checked here: a cell mixing zero with
    // one real height takes the band-31 path at $1AB36, and the tile is
    // picked by a mask of WHICH corners hold the real value ($1AB5A
    // onward). Every two-corner rim cell in race 1 has its pair
    // ADJACENT, never opposite, so a rim cell is a half cell along one
    // edge and never a bowtie. A renderer may rely on that.
    let level = practice();
    let opposite = [[WORD_EAST, WORD_WEST], [WORD_NORTH, WORD_SOUTH]];
    let mut rim = 0;
    for cell in level.lattice().cells() {
        if level.cell_kind(cell) != Ok(CellKind::Edge) {
            continue;
        }
        rim += 1;
        let h = level.cell_heights(cell).unwrap();
        let present: Vec<usize> = (0..4).filter(|i| h[*i] != VOID).collect();
        if present.len() != 2 {
            continue;
        }
        for pair in opposite {
            assert!(
                present != pair.to_vec(),
                "{cell:?} holds only opposite corners {present:?}"
            );
        }
    }
    assert_eq!(rim, 494, "and every one of them was looked at");
}
