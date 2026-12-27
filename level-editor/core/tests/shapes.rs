//! Checks for the terrain primitives.

use level_editor_core::lattice::{self, Cell, Corner};
use level_editor_core::level::{CellKind, Level};
use level_editor_core::shapes::{Axis, MAX_GRADE, Region};

const LOW: i16 = 16384;
/// Five cells above LOW, since eight height units make one cell.
/// This was 320, which is five cells only under the ratio of 64 these
/// tests were written against.
const HIGH: i16 = 16424;

fn heights_at(level: &Level, row: i32) -> Vec<i16> {
    level
        .corners()
        .iter()
        .filter(|c| c.row == row)
        .map(|c| level.height(*c).unwrap())
        .collect()
}

#[test]
fn a_ramp_is_a_slope_and_not_a_staircase() {
    // THE POINT OF GRADING CORNERS. Setting each cell to its own
    // interpolated height writes all four of its corners, and the
    // neighbor overwrites the two they share, so the result is flats.
    // A ramp must leave no cell flat in the middle of the run.
    let mut level = Level::new(20);
    level
        .ramp(Region::new(2, 4, 12, 6), LOW, HIGH, Axis::Row)
        .unwrap();

    let middle: Vec<Cell> = (4..12)
        .map(|row| Cell { row, col: 6 })
        .filter(|c| level.cell_kind(*c) == Ok(CellKind::Solid))
        .collect();
    assert!(middle.len() > 4, "expected a run of solid cells");
    for cell in middle {
        assert!(
            !level.is_flat(cell).unwrap(),
            "{cell:?} is flat, so the ramp came out as steps"
        );
    }
}

#[test]
fn a_ramp_runs_from_start_to_end() {
    let mut level = Level::new(20);
    level
        .ramp(Region::new(2, 4, 12, 6), LOW, HIGH, Axis::Row)
        .unwrap();

    // Along the row axis the world coordinate x + y IS the corner row,
    // since floor(r/2) + ceil(r/2) = r. So the run spans corner rows 1
    // to 14 for cells 2 to 13: one above and one below, because corner
    // rows overhang the cells they serve.
    let near = heights_at(&level, 1);
    let far = heights_at(&level, 14);
    assert!(!near.is_empty() && !far.is_empty());
    assert_eq!(*near.iter().max().unwrap(), LOW, "the near end is `start`");
    assert_eq!(*far.iter().max().unwrap(), HIGH, "the far end is `end`");

    // And nothing overshoots either end.
    let all: Vec<i16> = level
        .corners()
        .iter()
        .map(|c| level.height(*c).unwrap())
        .filter(|h| *h != 0)
        .collect();
    assert_eq!(*all.iter().min().unwrap(), LOW);
    assert_eq!(*all.iter().max().unwrap(), HIGH);
}

#[test]
fn a_column_ramp_does_not_skew_on_the_stagger() {
    // Grading by a corner's k would skew, because k carries the
    // stagger. Grading by the world diagonal does not: every corner at
    // the same distance along the axis must land on the same height,
    // whatever row it sits in.
    let mut level = Level::new(16);
    level
        .ramp(Region::new(2, 2, 10, 12), LOW, HIGH, Axis::Col)
        .unwrap();

    let mut by_coord: std::collections::HashMap<i64, Vec<i16>> = std::collections::HashMap::new();
    for corner in level.corners() {
        let h = level.height(*corner).unwrap();
        if h == 0 {
            continue;
        }
        let (x, y) = lattice::corner_world(*corner);
        by_coord.entry((y - x) as i64).or_default().push(h);
    }
    for (coord, heights) in by_coord {
        let first = heights[0];
        assert!(
            heights.iter().all(|h| *h == first),
            "column {coord} holds {heights:?}, so the ramp skewed"
        );
    }
}

#[test]
fn steps_are_flat_treads() {
    let mut level = Level::new(24);
    level
        .steps(Region::new(2, 4, 18, 6), LOW, HIGH, 4, Axis::Row)
        .unwrap();

    // Exactly the treads asked for, and both ends among them.
    let mut seen: Vec<i16> = level
        .corners()
        .iter()
        .map(|c| level.height(*c).unwrap())
        .filter(|h| *h != 0)
        .collect();
    seen.sort_unstable();
    seen.dedup();
    assert_eq!(seen.len(), 4, "expected four treads, got {seen:?}");
    assert_eq!(seen[0], LOW);
    assert_eq!(seen[3], HIGH);
}

#[test]
fn one_tread_is_just_a_platform() {
    let mut level = Level::new(12);
    level
        .steps(Region::new(2, 2, 6, 6), LOW, HIGH, 1, Axis::Row)
        .unwrap();
    let seen: std::collections::HashSet<i16> = level
        .corners()
        .iter()
        .map(|c| level.height(*c).unwrap())
        .filter(|h| *h != 0)
        .collect();
    assert_eq!(seen.len(), 1);
    assert!(seen.contains(&LOW), "a single tread sits at `start`");
}

#[test]
fn a_rim_raises_the_edge_and_leaves_the_middle() {
    let mut level = Level::new(16);
    let at = Cell { row: 3, col: 3 };
    level.fill_cells(at, 8, 8, LOW).unwrap();
    let raised = level.rim(Region::new(at.row, at.col, 8, 8), 96).unwrap();
    assert!(raised > 0, "a rim raised nothing");

    // A cell well inside is untouched and still flat.
    let inside = Cell { row: 6, col: 6 };
    assert_eq!(level.cell_heights(inside).unwrap(), [LOW; 4]);

    // A cell on the boundary has at least one corner lifted.
    let edge = Cell { row: 3, col: 3 };
    assert!(
        level.cell_heights(edge).unwrap().iter().any(|h| *h > LOW),
        "the boundary cell was not lifted"
    );
}

#[test]
fn a_rim_does_not_conjure_terrain_out_of_the_void() {
    // A rim is a lip on terrain that exists. Raising a void corner
    // would make the surrounding emptiness into edge cells.
    let mut level = Level::new(16);
    let at = Cell { row: 3, col: 3 };
    level.fill_cells(at, 6, 6, LOW).unwrap();
    let before = level.counts();
    level.rim(Region::new(at.row, at.col, 6, 6), 96).unwrap();
    let after = level.counts();
    assert_eq!(before.void, after.void, "a rim changed what exists");
    assert_eq!(before.edge, after.edge);
    assert_eq!(before.solid, after.solid);
}

#[test]
fn a_degenerate_shape_does_nothing() {
    let mut level = Level::new(12);
    assert_eq!(level.rim(Region::new(0, 0, 0, 4), 10).unwrap(), 0);
    assert_eq!(
        level
            .steps(Region::new(0, 0, 4, 4), LOW, HIGH, 0, Axis::Row)
            .unwrap(),
        0
    );
    assert_eq!(level.counts().solid, 0);
}

#[test]
fn a_shape_clipped_by_a_narrowed_row_still_works() {
    // An odd row holds 21 cells, so a rectangle reaching column 21 is
    // present on some rows and not others.
    let mut level = Level::new(10);
    let wrote = level
        .ramp(Region::new(0, 19, 6, 5), LOW, HIGH, Axis::Row)
        .unwrap();
    assert!(wrote > 0);
    assert!(
        level.height(Corner { row: 0, k: 19 }).unwrap() != 0,
        "the in-range part was written"
    );
}

#[test]
fn connect_fits_a_run_between_two_platforms() {
    let mut level = Level::new(30);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 5, 6, LOW)
        .unwrap();
    level
        .fill_cells(Cell { row: 20, col: 2 }, 5, 6, HIGH)
        .unwrap();

    let made = level
        .connect(
            Cell { row: 4, col: 4 },
            Cell { row: 22, col: 4 },
            3,
            MAX_GRADE,
        )
        .expect("the run fits");

    assert_eq!(made.width, 3);
    assert_eq!(made.from_height, LOW);
    assert_eq!(made.to_height, HIGH);
    assert!(made.grade > 0.0 && made.grade <= MAX_GRADE);

    // The gap between them is now solid ground the whole way.
    for row in 8..18 {
        assert_eq!(
            level.cell_kind(Cell { row, col: 4 }),
            Ok(CellKind::Solid),
            "row {row} is not connected"
        );
    }
}

#[test]
fn connect_takes_the_endpoints_own_heights() {
    // It is told WHERE, not how high, so the run meets what is
    // already there rather than stopping short of it.
    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 4, 4, LOW)
        .unwrap();
    level
        .fill_cells(Cell { row: 16, col: 2 }, 4, 4, HIGH)
        .unwrap();

    level
        .connect(
            Cell { row: 3, col: 3 },
            Cell { row: 17, col: 3 },
            1,
            MAX_GRADE,
        )
        .unwrap();

    // The platforms kept their own heights, so nothing was flattened.
    assert_eq!(
        level.cell_heights(Cell { row: 3, col: 3 }).unwrap(),
        [LOW; 4]
    );
    assert_eq!(
        level.cell_heights(Cell { row: 17, col: 3 }).unwrap(),
        [HIGH; 4]
    );
}

#[test]
fn a_run_that_is_too_steep_is_refused_with_the_numbers() {
    // Refusing beats drawing a cliff: the caller learns how much
    // further apart the endpoints have to be.
    use level_editor_core::shapes::ConnectError;
    let mut level = Level::new(16);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 3, 4, LOW)
        .unwrap();
    level
        .fill_cells(Cell { row: 7, col: 2 }, 3, 4, LOW + 200)
        .unwrap();

    let before = level.counts();
    let err = level
        .connect(
            Cell { row: 3, col: 3 },
            Cell { row: 8, col: 3 },
            1,
            MAX_GRADE,
        )
        .unwrap_err();
    match err {
        ConnectError::TooSteep { needed, allowed } => {
            assert!(needed > allowed, "{needed} is not steeper than {allowed}");
            assert_eq!(allowed, MAX_GRADE);
        }
        other => panic!("expected TooSteep, got {other:?}"),
    }

    // A refusal leaves the level alone. Checked by the counts rather
    // than by a named cell, because two platforms this close are
    // already joined by the corner sharing before any run is laid:
    // five rows apart, their rims meet and the cell between them is
    // solid without anyone asking for it.
    assert_eq!(level.counts(), before, "a refusal changed the level");
}

#[test]
fn the_default_grade_is_the_forty_five_degree_ceiling() {
    // MAX_GRADE is a number in a header, so something has to hold it
    // to a meaning: eight height units per cell is one tile of rise
    // per tile of run, and the default must sit exactly there. The
    // two cases bracket it, so moving the constant either way breaks
    // one of them. Raising it back to the 64 it read before the
    // height ratio was measured lets the steep run through.
    use level_editor_core::shapes::ConnectError;

    // Platforms at rows 2..=6 and 20..=24. connect walks out to their
    // facing edges, rows 6 and 20, so the run spans 15 cells and
    // climbs across 14 gaps.
    let laid = |rise: i16| {
        let mut level = Level::new(30);
        level
            .fill_cells(Cell { row: 2, col: 2 }, 5, 6, LOW)
            .unwrap();
        level
            .fill_cells(Cell { row: 20, col: 2 }, 5, 6, LOW + rise)
            .unwrap();
        level.connect(
            Cell { row: 4, col: 4 },
            Cell { row: 22, col: 4 },
            3,
            MAX_GRADE,
        )
    };

    // 112 over 14 gaps is 8.0: the ceiling itself, which is allowed.
    let made = laid(112).expect("a run at exactly 45 degrees is allowed");
    assert_eq!(made.grade, 8.0, "the geometry is not 14 gaps");

    // 280 over the same 14 gaps is 20.0: past 45 degrees, and well
    // short of the old 64, which is what gives this test its teeth.
    match laid(280).unwrap_err() {
        ConnectError::TooSteep { needed, allowed } => {
            assert_eq!(needed, 20.0);
            assert_eq!(allowed, 8.0, "MAX_GRADE is no longer 45 degrees");
        }
        other => panic!("a 20.0 run was not refused: {other:?}"),
    }
}

#[test]
fn connect_refuses_what_it_cannot_fit() {
    use level_editor_core::shapes::ConnectError;
    let mut level = Level::new(20);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 4, 4, LOW)
        .unwrap();

    // Nothing at the far end to connect to.
    let err = level
        .connect(
            Cell { row: 3, col: 3 },
            Cell { row: 15, col: 3 },
            1,
            MAX_GRADE,
        )
        .unwrap_err();
    assert!(matches!(err, ConnectError::NotSolid(_)), "{err:?}");

    // A diagonal shares neither a row nor a column.
    level
        .fill_cells(Cell { row: 12, col: 12 }, 4, 4, LOW)
        .unwrap();
    let err = level
        .connect(
            Cell { row: 3, col: 3 },
            Cell { row: 13, col: 13 },
            1,
            MAX_GRADE,
        )
        .unwrap_err();
    assert!(matches!(err, ConnectError::NotAligned { .. }), "{err:?}");

    let err = level
        .connect(
            Cell { row: 3, col: 3 },
            Cell { row: 3, col: 3 },
            1,
            MAX_GRADE,
        )
        .unwrap_err();
    assert_eq!(err, ConnectError::Degenerate);
}

#[test]
fn mirroring_makes_an_asymmetric_region_symmetric() {
    // The shape Marble Madness II is built on: author half a maze and
    // reflect it. Nearly every one of its levels is bilaterally
    // symmetric.
    let mut level = Level::new(20);
    let region = Region::new(2, 2, 14, 16);
    level.fill_cells(region.from, 14, 16, LOW).unwrap();
    // A lump on one side only.
    level
        .fill_cells(Cell { row: 5, col: 4 }, 5, 3, HIGH)
        .unwrap();

    level.mirror(region).unwrap();

    // Mirroring again must change nothing: a symmetric field is a
    // fixed point of its own reflection.
    let before: Vec<[i16; 4]> = level.words().to_vec();
    level.mirror(region).unwrap();
    assert_eq!(
        level.words(),
        before.as_slice(),
        "not symmetric after one pass"
    );
}

#[test]
fn mirroring_reads_every_source_before_writing_any() {
    // Writing as it goes would let a corner already mirrored become
    // the source for its own partner, and the far half would come out
    // of the near half's reflection rather than the original.
    let mut level = Level::new(16);
    let region = Region::new(2, 2, 10, 12);
    level.fill_cells(region.from, 10, 12, LOW).unwrap();
    level
        .fill_cells(Cell { row: 4, col: 3 }, 3, 2, HIGH)
        .unwrap();

    let highs_before = level
        .corners()
        .iter()
        .filter(|c| level.height(**c).unwrap() == HIGH)
        .count();
    level.mirror(region).unwrap();
    let highs_after = level
        .corners()
        .iter()
        .filter(|c| level.height(**c).unwrap() == HIGH)
        .count();
    assert!(
        highs_after >= highs_before,
        "the lump was lost: {highs_before} became {highs_after}"
    );
}

#[test]
fn a_ring_is_a_frame_and_leaves_its_middle() {
    let mut level = Level::new(20);
    let region = Region::new(2, 2, 12, 14);
    let filled = level.ring(region, 2, LOW).unwrap();
    assert!(filled > 0);

    // The band is ground.
    assert_eq!(
        level.cell_kind(Cell { row: 2, col: 2 }),
        Ok(CellKind::Solid)
    );
    // The middle is untouched, so still void.
    assert_eq!(level.cell_kind(Cell { row: 7, col: 8 }), Ok(CellKind::Void));
}

#[test]
fn a_thick_enough_ring_is_just_a_fill() {
    let mut level = Level::new(16);
    let region = Region::new(2, 2, 6, 6);
    level.ring(region, 9, LOW).unwrap();
    assert_eq!(
        level.cell_kind(Cell { row: 4, col: 4 }),
        Ok(CellKind::Solid)
    );
}

#[test]
fn a_ring_of_void_cuts_a_moat() {
    // Height zero clears, which is how a gap gets cut in a floor.
    let mut level = Level::new(20);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 14, 14, LOW)
        .unwrap();
    let solid_before = level.counts().solid;
    level.ring(Region::new(5, 5, 8, 8), 1, 0).unwrap();
    assert!(
        level.counts().solid < solid_before,
        "the moat removed no ground"
    );
}
