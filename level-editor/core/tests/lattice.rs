//! Checks for the authoring lattice.
//!
//! The geometry is derived from `paint_cell` in the strip painter
//! (`$1AD54`), transcribed in `old-ports/terrain.c`, rather than
//! guessed, so these assert the derivation against what the
//! painter does: the row widths it narrows, the cell count it walks,
//! and above all that neighboring cells AGREE about the corner between
//! them. That last one is the property overlapping strips depend on,
//! and the one a wrong stagger would break.
//!
//! Teeth-tested in the Python these were carried from: forcing the
//! stagger to zero failed the sharing checks and nothing else.

use std::collections::HashMap;

use level_editor_core::lattice::{
    self, Cell, Corner, Heading, Lattice, WORD_EAST, WORD_NORTH, WORD_SOUTH, WORD_WEST,
};

/// Level 1's own height, the header's `+$18`. `docs/level-format.md`.
const LEVEL1_ROWS: i32 = 0xA0;

/// 160 rows alternating 22 and 21.
const LEVEL1_CELLS: usize = 3440;

const EPSILON: f64 = 1e-9;

fn level1() -> Lattice {
    Lattice::new(LEVEL1_ROWS)
}

#[test]
fn row_widths_match_the_painters_range_test() {
    let l = level1();
    assert_eq!(l.row_width(0), lattice::COLUMNS);
    assert_eq!(l.row_width(1), lattice::COLUMNS - 1);
}

#[test]
fn negative_rows_use_euclidean_parity() {
    // Rust's `%` takes the sign of the dividend, so a naive port of the
    // Python would give row -1 a parity of -1 and a half of 0 instead
    // of 1 and -1. Corner row -1 is an ordinary case, not an edge one,
    // so this would be wrong everywhere the overhang is touched.
    assert_eq!((-1_i32).rem_euclid(2), 1);
    assert_eq!((-1_i32).div_euclid(2), -1);
    let (x, y) = lattice::cell_world(Cell { row: -1, col: 0 });
    assert_eq!((x, y), (-1, 0));
}

#[test]
fn level_one_holds_the_count_the_painter_walks() {
    let l = level1();
    assert_eq!(l.cell_count(), LEVEL1_CELLS);
    assert_eq!(l.cells().count(), LEVEL1_CELLS);
}

#[test]
fn every_cell_corner_exists_and_no_corner_goes_unused() {
    let l = level1();
    let index = l.corner_index();

    for cell in l.cells() {
        for corner in lattice::cell_corners(cell) {
            assert!(
                index.contains_key(&corner),
                "{cell:?} names a missing {corner:?}"
            );
        }
    }

    // THE CONVERSE, and it is the half that was missing first time
    // round. A width formula that over-generated left two corners no
    // cell referenced, which an exporter would have written as phantom
    // heights and nothing would have said so.
    let used: std::collections::HashSet<Corner> = l
        .cells()
        .flat_map(|cell| lattice::cell_corners(cell).into_iter())
        .collect();
    for corner in index.keys() {
        assert!(used.contains(corner), "{corner:?} belongs to no cell");
    }
}

#[test]
fn neighbors_agree_about_the_corner_between_them() {
    let l = level1();
    for cell in l.cells() {
        let here = lattice::cell_corners(cell);

        if cell.col + 1 < l.row_width(cell.row) {
            let east = lattice::cell_corners(Cell {
                col: cell.col + 1,
                ..cell
            });
            assert_eq!(here[WORD_EAST], east[WORD_WEST], "east/west at {cell:?}");
        }

        if cell.row + 2 < l.rows && cell.col < l.row_width(cell.row + 2) {
            let below = lattice::cell_corners(Cell {
                row: cell.row + 2,
                ..cell
            });
            assert_eq!(
                here[WORD_SOUTH], below[WORD_NORTH],
                "south/north at {cell:?}"
            );
        }

        // The corner on the row BETWEEN two such cells: a south corner
        // is also the west corner of a cell on the next row.
        let next_col = cell.col + cell.row.rem_euclid(2);
        if cell.row + 1 < l.rows && next_col < l.row_width(cell.row + 1) {
            let next = lattice::cell_corners(Cell {
                row: cell.row + 1,
                col: next_col,
            });
            assert_eq!(next[WORD_WEST], here[WORD_SOUTH], "side at {cell:?}");
        }
    }
}

#[test]
fn no_corner_serves_more_than_four_cells() {
    let l = level1();
    let mut users: HashMap<Corner, usize> = HashMap::new();
    for cell in l.cells() {
        for corner in lattice::cell_corners(cell) {
            *users.entry(corner).or_insert(0) += 1;
        }
    }
    assert_eq!(users.values().copied().max(), Some(4));
}

#[test]
fn a_cell_is_a_unit_square_in_world_space() {
    // The diamonds are the projection's job. A sheared, pre-projected
    // grid draws correctly from straight above and carries the wrong
    // face normals, so anything shading it shades a surface the game
    // does not have.
    for cell in [
        Cell { row: 0, col: 0 },
        Cell { row: 1, col: 0 },
        Cell { row: 7, col: 3 },
        Cell { row: 40, col: 21 },
    ] {
        let pts: Vec<(f64, f64)> = lattice::cell_corners(cell)
            .into_iter()
            .map(lattice::corner_world)
            .collect();
        let xs: Vec<f64> = dedup_sorted(pts.iter().map(|p| p.0));
        let ys: Vec<f64> = dedup_sorted(pts.iter().map(|p| p.1));
        assert_eq!(xs.len(), 2, "{cell:?} spans {xs:?} in x");
        assert_eq!(ys.len(), 2, "{cell:?} spans {ys:?} in y");
        assert!((xs[1] - xs[0] - 1.0).abs() < EPSILON);
        assert!((ys[1] - ys[0] - 1.0).abs() < EPSILON);
    }
}

#[test]
fn every_corner_role_agrees_on_its_position() {
    // `corner_world` is defined through the cell a corner is the WEST
    // corner of, so the north, south and east roles are the ones that
    // could disagree. A wrong world mapping shows up here rather than
    // in any index check.
    let l = level1();
    let offsets = [
        (WORD_WEST, 0.5, -0.5),
        (WORD_EAST, -0.5, 0.5),
        (WORD_NORTH, -0.5, -0.5),
        (WORD_SOUTH, 0.5, 0.5),
    ];
    for cell in l.cells() {
        let here = lattice::cell_corners(cell);
        let (cx, cy) = lattice::cell_world(cell);
        for (word, dx, dy) in offsets {
            let want = (f64::from(cx) + dx, f64::from(cy) + dy);
            let got = lattice::corner_world(here[word]);
            assert!(
                (got.0 - want.0).abs() < EPSILON && (got.1 - want.1).abs() < EPSILON,
                "{cell:?} word {word}: got {got:?}, want {want:?}"
            );
        }
    }
}

#[test]
fn rows_walk_one_world_diagonal_and_columns_the_other() {
    // Two rows on, because one row moves half a step on each axis in
    // turn. These are the diagonals a 45 degree orthographic camera
    // turns into screen down and screen right.
    let here = lattice::cell_world(Cell { row: 10, col: 4 });
    let down = lattice::cell_world(Cell { row: 12, col: 4 });
    let right = lattice::cell_world(Cell { row: 10, col: 5 });
    assert_eq!((down.0 - here.0, down.1 - here.1), (1, 1));
    assert_eq!((right.0 - here.0, right.1 - here.1), (-1, 1));
}

#[test]
fn word_names_index_the_right_points() {
    // `cell_corners` fills by word index, so the correspondence is
    // positional and a reordering would survive the sharing checks if
    // the constants moved with it. Pin it against geometry instead.
    let c = lattice::cell_corners(Cell { row: 2, col: 5 });
    let north = lattice::corner_world(c[WORD_NORTH]);
    let south = lattice::corner_world(c[WORD_SOUTH]);
    let west = lattice::corner_world(c[WORD_WEST]);
    let east = lattice::corner_world(c[WORD_EAST]);
    // Screen down is world (1, 1), so south is further along both.
    assert!(south.0 > north.0 && south.1 > north.1);
    // Screen right is world (-1, 1), so east is lower in x, higher in y.
    assert!(east.0 < west.0 && east.1 > west.1);
}

/// A painting strip, in the world tile coordinates `paint_cell` is
/// handed. `colN` and `rowN` are inclusive, as the painter's own
/// `(col0 - 1) + cspan` makes them.
struct Strip {
    col0: i32,
    coln: i32,
    row0: i32,
    rown: i32,
}

/// Which of a cell's words a visit to `(x, y)` writes.
///
/// Transcribed branch for branch from `paint_cell`, `old-ports/
/// terrain.c:385-414`, and answering BYTE OFFSETS so it reads against
/// that source rather than against this crate's word indices. The
/// nesting is the painter's: `col0` is tested before `colN`, so a
/// one-cell strip writes `+$4` alone.
fn words_written(x: i32, y: i32, s: &Strip) -> Vec<usize> {
    if x == s.col0 {
        if y == s.row0 {
            vec![4]
        } else if y == s.rown {
            vec![6]
        } else {
            vec![4, 6]
        }
    } else if x == s.coln {
        if y == s.row0 {
            vec![2]
        } else if y == s.rown {
            vec![0]
        } else {
            vec![0, 2]
        }
    } else if y == s.row0 {
        vec![2, 4]
    } else if y == s.rown {
        vec![0, 6]
    } else {
        vec![0, 2, 4, 6]
    }
}

/// The cell a world tile belongs to, inverting `cell_world`.
///
/// `cell_world` is `(row/2 - col, (row+1)/2 + col)`, whose halves sum
/// to `row`, so `row` is `x + y` and `col` follows. The painter's
/// `origin` and `skew` are a constant translation this module drops,
/// which is why no bias appears here.
fn cell_of(x: i32, y: i32) -> Cell {
    let row = x + y;
    Cell {
        row,
        col: row.div_euclid(2) - x,
    }
}

/// Does the strip own this corner: are all four cells that share it
/// inside the strip?
fn owned(s: &Strip, corner: Corner) -> bool {
    let (cx, cy) = lattice::corner_world(corner);
    cx - 0.5 >= f64::from(s.col0) - EPSILON
        && cx + 0.5 <= f64::from(s.coln) + EPSILON
        && cy - 0.5 >= f64::from(s.row0) - EPSILON
        && cy + 0.5 <= f64::from(s.rown) + EPSILON
}

#[test]
fn world_to_cell_inverts_cell_to_world() {
    // `cell_of` is the bridge the painter check below stands on, so it
    // is checked before anything leans on it.
    for row in 0..24 {
        for col in 0..22 {
            let cell = Cell { row, col };
            let (x, y) = lattice::cell_world(cell);
            assert_eq!(cell_of(x, y), cell);
        }
    }
}

#[test]
fn each_word_is_the_corner_the_painter_writes_there() {
    // THE CHECK THE WORD CONSTANTS ACTUALLY NEED, and the one the
    // other word test cannot be: that one compares this module's
    // labels against this module's own `corner_world`, so it holds
    // under any rotation of the four as long as the labels turn with
    // them. This compares them against the PAINTER.
    //
    // The painter's rule, read off its branches: it writes a word
    // exactly when the corner that word names has all four of its
    // sharing cells inside the strip. `+$4` goes down whenever
    // `x != colN && y != rowN`, which is the condition for the
    // `(+1/2, +1/2)` corner to be interior, and `+$0` whenever
    // `x != col0 && y != row0`, the condition for `(-1/2, -1/2)`.
    // Rotating the four constants breaks the equivalence on every
    // boundary cell.
    //
    // The strip is placed so its cells land inside a 24-row lattice:
    // x + y gives rows 7 through 19 and the columns come out 3
    // through 9.
    let l = Lattice::new(24);
    let s = Strip {
        col0: -3,
        coln: 3,
        row0: 10,
        rown: 16,
    };

    let mut checked = 0;
    for x in s.col0..=s.coln {
        for y in s.row0..=s.rown {
            let cell = cell_of(x, y);
            assert!(
                cell.row >= 0 && cell.col >= 0 && cell.col < l.row_width(cell.row),
                "{cell:?} is off the lattice, so the strip is misplaced"
            );
            let wrote = words_written(x, y, &s);
            let corners = lattice::cell_corners(cell);
            for (word, corner) in corners.iter().enumerate() {
                let offset = word * 2;
                assert_eq!(
                    wrote.contains(&offset),
                    owned(&s, *corner),
                    "at world ({x}, {y}), {cell:?}: the painter writes \
                     +${offset:X} {}, but that word names {corner:?}, which \
                     the strip {} own",
                    if wrote.contains(&offset) { "yes" } else { "no" },
                    if owned(&s, *corner) {
                        "does"
                    } else {
                        "does not"
                    }
                );
                checked += 1;
            }
        }
    }
    assert_eq!(checked, 7 * 7 * 4);
}

fn dedup_sorted(vals: impl Iterator<Item = f64>) -> Vec<f64> {
    let mut v: Vec<f64> = vals.map(|x| (x * 1e6).round() / 1e6).collect();
    v.sort_by(|a, b| a.partial_cmp(b).unwrap());
    v.dedup();
    v
}

/// `paint_cell`'s own indexing, from the disassembly at `$1AD54`:
/// `sum = x + y - origin` and `r = (skew - x) + (sum >> 1)`, with `x`
/// the loop variable the painter bounds by `col0`/`colN` (it compares
/// `A3` against `-$2(A6)` and `-$4(A6)`, which the prologue loads with
/// those two) and `y` the one it bounds by `row0`/`rowN` (`D6` against
/// `-$8(A6)` and `-$6(A6)`).
fn painted(x: i32, y: i32, origin: i32, skew: i32) -> Cell {
    let sum = x + y - origin;
    Cell {
        row: sum,
        col: (skew - x) + sum.div_euclid(2),
    }
}

#[test]
fn every_corner_cell_names_the_corner_back() {
    // corner_cells is the inverse of cell_corners and set_height walks
    // it, so a copy it missed would leave one cell behind on an edit:
    // a crack in the surface that nothing else reports.
    let l = Lattice::new(24);
    let mut checked = 0;
    for cell in l.cells() {
        for (word, corner) in lattice::cell_corners(cell).iter().enumerate() {
            let back = lattice::corner_cells(*corner);
            assert!(
                back.contains(&(cell, word)),
                "{cell:?} word {word} names {corner:?}, which does not \
                 name it back: {back:?}"
            );
            checked += 1;
        }
    }
    assert_eq!(checked, l.cell_count() * 4);
}

#[test]
fn the_rom_agrees_that_a_strips_first_cell_writes_its_south_corner() {
    // THE PAIRING AGAINST THE ROM, not against the transcription.
    // `each_word_is_the_corner_the_painter_writes_there` reaches the
    // painter through `painted` and `words_written` above, so if that
    // reading were rotated the constants would be rotated with it and
    // the two would agree all the way down. These three cells come
    // from the cells buffer at $400A9C, captured while the ROM built
    // race 1 (frames 300-367, every write to the buffer logged).
    //
    // Band 0 paints with origin and skew both $15, from `top + $15`
    // and `(top >> 1) + $15` at top 0. Its first three strip records
    // start at (col0, row0) of (19, 7), (13, 13) and (7, 19). The
    // painter writes a cell at (col0, row0) ONE word, `+$4`, and the
    // capture holds exactly one word in each of these three cells.
    const ORIGIN: i32 = 0x15;
    const SKEW: i32 = 0x15;
    let starts = [(19, 7), (13, 13), (7, 19)];
    // (row, col, the four words as captured, in +$0 +$2 +$4 +$6 order)
    let captured = [
        (5, 4, [0, 0, 0x400C, 0]),
        (5, 10, [0, 0, 0x400C, 0]),
        (5, 16, [0, 0, 0x400C, 0]),
    ];

    for ((x, y), (row, col, words)) in starts.into_iter().zip(captured) {
        let cell = painted(x, y, ORIGIN, SKEW);
        assert_eq!(cell, Cell { row, col }, "where the painter puts ({x}, {y})");

        let set: Vec<usize> = (0..4).filter(|i| words[*i] != 0).collect();
        assert_eq!(set, vec![WORD_SOUTH], "the ROM wrote only +$4 here");

        // And +$4 is south because south is the corner pointing INTO
        // the strip: the one whose four sharing cells are the four at
        // (x, y), (x+1, y), (x, y+1) and (x+1, y+1). Rotating the word
        // constants breaks the first assert; moving south off
        // (row + 1, col + stagger) breaks this one.
        let inward = lattice::cell_corners(cell)[WORD_SOUTH];
        for (dx, dy) in [(0, 0), (1, 0), (0, 1), (1, 1)] {
            let sharer = painted(x + dx, y + dy, ORIGIN, SKEW);
            assert!(
                lattice::cell_corners(sharer).contains(&inward),
                "{sharer:?} shares the strip's first corner {inward:?}"
            );
        }
    }
}

#[test]
fn a_world_point_names_the_cell_it_is_the_center_of() {
    // THE ROUND TRIP, over a whole lattice rather than a handful of
    // cells, because what the inverse can get wrong is the stagger:
    // odd rows have one fewer cell and sit half a step over, so a
    // formula that works on the even rows looks right until it is
    // asked for an odd one.
    let lattice = Lattice::new(24);
    for cell in lattice.cells() {
        let (x, y) = lattice::cell_world(cell);
        assert_eq!(
            lattice::cell_from_world(x, y),
            cell,
            "world ({x}, {y}) did not come back to its own cell"
        );
    }
    // And off the lattice too, where there is no cell list to agree
    // with: the map is total, and negative coordinates are where a
    // Euclidean division differs from a truncating one.
    for x in -8..8 {
        for y in -8..8 {
            let cell = lattice::cell_from_world(x, y);
            assert_eq!(lattice::cell_world(cell), (x, y));
        }
    }
}

#[test]
fn a_heading_walks_one_world_axis_and_not_the_other() {
    // WHAT A RUN ALONG A HEADING HAS TO BE. Stepping in cell
    // coordinates instead, which is the obvious wrong way to write
    // this, moves BOTH world coordinates and draws a staircase where
    // a straight rail was asked for. That is the edit this fails on.
    let start = Cell { row: 110, col: 4 };
    let (x0, y0) = lattice::cell_world(start);
    for heading in [
        lattice::Heading::Northeast,
        lattice::Heading::Northwest,
        lattice::Heading::Southeast,
        lattice::Heading::Southwest,
    ] {
        let end = lattice::cell_along(start, heading, 4);
        let (x, y) = lattice::cell_world(end);
        assert!(
            (x == x0) != (y == y0),
            "{heading:?} moved from ({x0}, {y0}) to ({x}, {y}), which is not one axis"
        );
        assert_eq!(
            (x - x0).abs() + (y - y0).abs(),
            4,
            "{heading:?} went the wrong distance"
        );
        // Four steps of one is one step of four.
        let mut walked = start;
        for _ in 0..4 {
            walked = lattice::cell_along(walked, heading, 1);
        }
        assert_eq!(walked, end, "{heading:?} does not compose");
    }

    // Southeast four from row 110 column 4 reaches row 114 column 6:
    // the column moves by two where the row moves by four, which is
    // the stagger showing up in the answer.
    assert_eq!(
        lattice::cell_along(start, lattice::Heading::Southeast, 4),
        Cell { row: 114, col: 6 }
    );
    // The four names are a closed set, and a misspelling is refused
    // rather than read as north.
    assert_eq!(
        lattice::Heading::parse("SouthEast"),
        Some(lattice::Heading::Southeast)
    );
    assert_eq!(lattice::Heading::parse("south"), None);
    assert_eq!(lattice::Heading::parse(""), None);
}

#[test]
fn a_facet_walks_the_same_world_axis_its_cell_does() {
    // A FACET'S MIDDLE IS ITS CELL'S CENTER PLUS A CONSTANT, so
    // walking the two along one heading has to keep them exactly that
    // far apart. If `facet_along` ever stops agreeing with
    // `cell_along`, a fence drawn by walking lands somewhere a fence
    // laid by naming its anchors does not, and only a render says so.
    let start = Corner { row: 10, k: 4 };
    let cell = Cell {
        row: start.row,
        col: start.k,
    };
    for heading in [
        Heading::Northeast,
        Heading::Northwest,
        Heading::Southeast,
        Heading::Southwest,
    ] {
        for steps in [1, 4, 9] {
            let facet = lattice::facet_along(start, heading, steps);
            let walked = lattice::cell_along(cell, heading, steps);
            let (fx, fy) = lattice::corner_world(facet);
            let (cx, cy) = lattice::cell_world(walked);
            assert_eq!(
                (fx - f64::from(cx), fy - f64::from(cy)),
                (0.5, -0.5),
                "{heading:?} by {steps} put the facet somewhere other than over its cell"
            );
        }
    }

    // AND IT ACTUALLY MOVES, which the offset check alone would not
    // catch: a `facet_along` that ignored its steps would hold the
    // constant offset perfectly at every one of them.
    assert_ne!(
        lattice::facet_along(start, Heading::Southeast, 4),
        start,
        "walking four cells southeast left the facet where it was"
    );
}

/// EVERY CELL'S OWN WORLD POINT NAMES IT BACK, which is the only
/// claim `cell_at` makes and the one a decal placed from a cursor
/// rests on. Off by one in the stagger term would answer a neighbor
/// on every odd row, and odd rows are half the course.
#[test]
fn a_cell_world_point_names_the_cell_back() {
    for row in -4..40 {
        for col in -4..26 {
            let cell = Cell { row, col };
            let (x, y) = lattice::cell_world(cell);
            let back = lattice::cell_at(f64::from(x), f64::from(y));
            assert_eq!(
                back, cell,
                "{cell:?} went to ({x},{y}) and came back {back:?}"
            );
        }
    }
}

/// AND A POINT INSIDE A CELL STILL NAMES IT.
///
/// A CELL IS A DIAMOND IN WORLD SPACE, not an axis aligned square:
/// the row walks the `(1, 1)` diagonal and the column walks
/// `(-1, 1)`, so stepping a fraction in both x and y leaves the cell
/// rather than moving about inside it. The interior is named in the
/// coordinates the mapping is actually built on, `sum = x + y` across
/// one row and `diff = y - x` across two columns, which is the whole
/// reason this is a second test and not more offsets in the first.
#[test]
fn a_point_inside_a_cell_names_that_cell() {
    for row in 0..24 {
        for col in 0..20 {
            let cell = Cell { row, col };
            let (x, y) = lattice::cell_world(cell);
            let (sum0, diff0) = (f64::from(x + y), f64::from(y - x));
            for (ds, dd) in [(0.1, 0.1), (0.5, 1.0), (0.9, 1.9), (0.5, 0.1)] {
                let (sum, diff) = (sum0 + ds, diff0 + dd);
                let back = lattice::cell_at((sum - diff) / 2.0, (sum + diff) / 2.0);
                assert_eq!(
                    back, cell,
                    "{cell:?} at sum+{ds} diff+{dd} came back {back:?}"
                );
            }
        }
    }
}
