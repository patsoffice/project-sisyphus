//! The committed levels, as artifacts the format has to keep reading.
//!
//! `levels/practice-race.level` was not authored: it is race 1's own
//! height field, captured from the cells buffer while the ROM built it.
//! That makes it the one test input here that no change to this crate
//! can quietly move, so it is where the format and the storage get
//! checked against something outside themselves.

use std::path::PathBuf;

use level_editor_core::decal::Art;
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
    // A STUB LOADER, because this crate holds no decoder and these
    // checks are about the height field. The art is checked where it
    // can be read: `level-editor-art` loads this same level with its
    // real signs, so the stub here hides nothing.
    let art = |_: &str| Art::new(1, 1, vec![0, 0, 0, 0]);
    format::parse_with_art(&text, art).unwrap_or_else(|e| panic!("parsing {}: {e}", path.display()))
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
    let art = |_: &str| Art::new(1, 1, vec![0, 0, 0, 0]);
    let back = format::parse_with_art(&text, art).expect("parses what it wrote");
    assert_eq!(back.words(), level.words());
    // THE POINTS TOO, or the writer could drop the whole section and
    // only the height field would notice nothing was wrong.
    assert_eq!(back.respawns(), level.respawns());
    // AND THE SIGNS, for the same reason. The art itself is a stub
    // here; what this holds is that the placement survived.
    let placed = |l: &Level| {
        l.decals()
            .iter()
            .map(|d| {
                (
                    d.source().to_string(),
                    d.origin(),
                    d.span(),
                    d.turns(),
                    d.is_lit(),
                )
            })
            .collect::<Vec<_>>()
    };
    assert_eq!(placed(&back), placed(&level));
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

#[test]
fn the_practice_race_carries_the_roms_respawn_list() {
    // The cartridge's own list for this race, at $1F1D8 through the
    // six-pointer directory at $1EF1A: 59 entries, plus a terminating
    // entry whose first byte is $FF that the file drops.
    let level = practice();
    let points = level.respawns();
    assert_eq!(points.len(), 59, "entries, the terminator dropped");

    // EVERY POINT ON PAINTED GROUND, which is what says the tile to
    // lattice mapping is right rather than merely plausible. 1431 of
    // the 3440 cells are void, 42% of the lattice, so a wrong row or
    // column would drop points into the gaps instead of landing all
    // 59 on terrain. Moving the $15 origin breaks this.
    let mut solid = 0;
    let mut edge = 0;
    for point in points {
        match level.cell_kind(point.cell) {
            Ok(CellKind::Solid) => solid += 1,
            Ok(CellKind::Edge) => edge += 1,
            other => panic!("{:?} is on {other:?}, not on terrain", point.cell),
        }
    }
    assert_eq!(solid, 37, "points on a full cell");
    assert_eq!(edge, 22, "points on the rim");

    // The groups as the cartridge holds them. The byte is a group key
    // and not an attribute: sis_rnear matches it against a candidate
    // record's respawn group, so it decides which points that record
    // may come back on. Nothing here matches on it, which is exactly
    // why the count is asserted: a list that silently lost the byte
    // would still load, still render and still pass every other check.
    let mut groups = [0usize; 8];
    for point in points {
        let group = usize::from(point.group);
        assert!(group < 8, "group {group} is outside this race's eight");
        groups[group] += 1;
    }
    assert_eq!(
        groups,
        [23, 5, 3, 10, 8, 2, 3, 5],
        "mostly 0, as the doc says"
    );
}
