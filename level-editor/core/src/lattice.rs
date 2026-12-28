//! The cell and corner lattice a level is authored on.
//!
//! Everything here is derived from `paint_cell` in the strip painter
//! (`$1AD54`), which is the routine that decides where a height
//! lands. Our transcription of it is `old-ports/terrain.c`, which
//! `AGENTS.md` allows citing and warns may be wrong:
//!
//! ```text
//! sum = x + y - origin
//! r   = (skew - x) + (sum >> 1)
//! if (r >= 0 && r < 22 - (sum & 1))
//!     at = cells + (r + sum * 22) * 8
//! ```
//!
//! So a row holds 22 cells, 21 on an odd row, and a cell is eight
//! bytes of four words. Which word a sample lands in is chosen by
//! where the cell sits in the painting strip, and the four corner
//! cases spell out the geometry:
//!
//! ```text
//! x == col0 && y == row0   ->  +$4 alone
//! x == colN && y == rowN   ->  +$0 alone
//! x == colN && y == row0   ->  +$2 alone
//! x == col0 && y == rowN   ->  +$6 alone
//! x interior, y interior   ->  all four
//! ```
//!
//! THOSE SINGLE-CORNER CASES DO NOT NAME THE CORNER'S DIRECTION, and
//! reading them as (low, high) on each axis is how this module held
//! all four rotated by half a turn. At the strip's `(col0, row0)`
//! cell the one word written is the corner pointing INTO the strip,
//! not the one at the low end of both axes.
//!
//! Taking every branch together gives the rule that does name it: a
//! word is written exactly when all four cells sharing the corner it
//! names lie inside the strip. `+$4` goes down whenever
//! `x != colN && y != rowN`, which is the condition for the
//! `(+1/2, +1/2)` corner to be interior, so that is the corner it is;
//! `+$0` goes down whenever `x != col0 && y != row0`, so it is
//! `(-1/2, -1/2)`.
//!
//! The seam agrees from the other side. Where two strips share a
//! column, the lower-x strip writes `+$0` and `+$2` there and the
//! upper writes `+$4` and `+$6`, and each writes only the corners on
//! its own side of the seam.
//!
//! CORNERS ARE SHARED, which is why overlapping strips build a
//! continuous surface: a strip writes only the corners it owns and its
//! neighbor writes the rest. So the authored height field lives on the
//! CORNERS, not the cells, and a corner is shared by up to four cells.
//!
//! WORLD SPACE, NOT SCREEN SPACE. A cell is a unit SQUARE here and the
//! diamonds belong to the projection. An earlier version of this laid
//! cells out as diamonds directly, which drew correctly from straight
//! above and was wrong for everything else: a pre-projected grid is
//! sheared, so its face normals are not the terrain's, and anything
//! shading it shades a surface the game does not have.

use std::collections::HashMap;

/// Cells in an even row. `paint_cell`'s `r < 22 - (sum & 1)`.
pub const COLUMNS: i32 = 22;

/// The four words of a cell, in the order `old-ports/terrain.c` lays
/// them out. Index 0 is `+$0` and index 3 is `+$6`, so a caller
/// writing heights back into a cell can use the position directly.
///
/// The compass names are this module's own; the offsets are the ROM's,
/// and the pairing between them is what the painter fixes. See the
/// module header for the derivation.
///
/// TWO CHECKS, and the second is the one that cannot be argued with.
/// `each_word_is_the_corner_the_painter_writes_there` compares these
/// against the painter as this repo reads it, so a misreading would
/// rotate the test and the constants together and they would agree.
/// `the_rom_agrees_that_a_strips_first_cell_writes_its_south_corner`
/// compares them against words captured out of the cells buffer while
/// the ROM painted race 1, which no reading of ours can move.
pub const WORD_NORTH: usize = 0;
pub const WORD_EAST: usize = 1;
pub const WORD_SOUTH: usize = 2;
pub const WORD_WEST: usize = 3;

/// Walking the diamond's rim, for anything that needs a polygon rather
/// than word order.
pub const FACE_ORDER: [usize; 4] = [WORD_NORTH, WORD_EAST, WORD_SOUTH, WORD_WEST];

/// A cell, by the painter's own `(sum, r)` indexing.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Cell {
    pub row: i32,
    pub col: i32,
}

/// A corner, named for the cell whose WEST corner it is. Ordered by
/// row then k, which is the order `Lattice::corners` returns and the
/// order every index into it assumes.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Corner {
    pub row: i32,
    pub k: i32,
}

/// The lattice's shape.
///
/// READ THESE FROM THE LEVEL FILE rather than spelling them in a
/// caller. `rows` is the header's `+$18` and varies per level;
/// `columns` comes from the painter's range test and would change only
/// if the port's reading of it changed, which is the churn this
/// indirection absorbs.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Lattice {
    pub rows: i32,
    pub columns: i32,
}

impl Lattice {
    pub fn new(rows: i32) -> Self {
        Self {
            rows,
            columns: COLUMNS,
        }
    }

    /// Cells in `row`: 22, or 21 where the painter narrows an odd row.
    ///
    /// `rem_euclid`, NOT `%`. Rust's remainder takes the sign of the
    /// dividend, so `-1 % 2` is `-1` where Python gives `1`, and a
    /// corner row of -1 is an ordinary case here rather than an edge
    /// one. Every parity and halving in this module uses the Euclidean
    /// form for that reason.
    pub fn row_width(&self, row: i32) -> i32 {
        self.columns - row.rem_euclid(2)
    }

    /// Every `(row, col)` the painter can write, in storage order.
    pub fn cells(&self) -> impl Iterator<Item = Cell> + '_ {
        (0..self.rows)
            .flat_map(move |row| (0..self.row_width(row)).map(move |col| Cell { row, col }))
    }

    /// How many cells a level of this height has.
    ///
    /// The painter's own count, which makes it a check rather than a
    /// restatement: 160 rows alternate 22 and 21, so level 1 holds
    /// 3440.
    pub fn cell_count(&self) -> usize {
        (0..self.rows).map(|row| self.row_width(row) as usize).sum()
    }

    /// Every corner some cell names, ordered by `(row, k)`.
    ///
    /// DERIVED FROM THE CELLS, not from a width formula, and that is a
    /// correction rather than a preference. A formula of
    /// `columns + 1 - (row % 2)` over-generated on the last row: for
    /// 160 rows the final cell row is odd, 21 wide with a stagger of
    /// one, so its south corners occupy k 1 through 21 of the row
    /// below while the formula produced 0 through 22. The two extra
    /// corners belonged to no cell, and an exporter would have written
    /// them as phantom heights.
    pub fn corners(&self) -> Vec<Corner> {
        let mut seen: Vec<Corner> = self
            .cells()
            .flat_map(|cell| cell_corners(cell).into_iter())
            .collect();
        seen.sort_unstable();
        seen.dedup();
        seen
    }

    /// A corner to its position in `corners`, for indexing heights.
    pub fn corner_index(&self) -> HashMap<Corner, usize> {
        self.corners()
            .into_iter()
            .enumerate()
            .map(|(i, c)| (c, i))
            .collect()
    }

    /// A cell's position in `cells` order, which is storage order.
    ///
    /// Summed rather than multiplied, because odd rows are narrowed:
    /// `row * columns` would drift by one per odd row above the cell
    /// and index a neighbor's words.
    pub fn cell_index(&self, cell: Cell) -> Option<usize> {
        if cell.row < 0 || cell.row >= self.rows || cell.col < 0 {
            return None;
        }
        if cell.col >= self.row_width(cell.row) {
            return None;
        }
        let before: i32 = (0..cell.row).map(|row| self.row_width(row)).sum();
        Some((before + cell.col) as usize)
    }
}

/// The cells that name a corner, and which word of each one it is.
///
/// The inverse of `cell_corners`: up to four cells share a corner, and
/// each holds its OWN height for it. Some of the four fall off the
/// lattice at an edge, so a caller filters by `Level::has_cell`.
///
/// Derived by solving each arm of `cell_corners` for the cell, so
/// `every_corner_cell_names_the_corner_back` can fail if either side
/// moves without the other.
pub fn corner_cells(corner: Corner) -> [(Cell, usize); 4] {
    let north_row = corner.row + 1;
    let south_row = corner.row - 1;
    [
        (
            Cell {
                row: north_row,
                col: corner.k - north_row.rem_euclid(2),
            },
            WORD_NORTH,
        ),
        (
            Cell {
                row: corner.row,
                col: corner.k - 1,
            },
            WORD_EAST,
        ),
        (
            Cell {
                row: south_row,
                col: corner.k - south_row.rem_euclid(2),
            },
            WORD_SOUTH,
        ),
        (
            Cell {
                row: corner.row,
                col: corner.k,
            },
            WORD_WEST,
        ),
    ]
}

/// A cell's four corners, in WORD order.
///
/// The sharing falls out of this and is what the tests check: the cell
/// to the east must agree about the corner between them, and so must
/// the cell two rows down.
pub fn cell_corners(cell: Cell) -> [Corner; 4] {
    let stagger = cell.row.rem_euclid(2);
    let mut out = [Corner { row: 0, k: 0 }; 4];
    out[WORD_SOUTH] = Corner {
        row: cell.row + 1,
        k: cell.col + stagger,
    };
    out[WORD_WEST] = Corner {
        row: cell.row,
        k: cell.col,
    };
    out[WORD_NORTH] = Corner {
        row: cell.row - 1,
        k: cell.col + stagger,
    };
    out[WORD_EAST] = Corner {
        row: cell.row,
        k: cell.col + 1,
    };
    out
}

/// A cell's center in WORLD space, where the grid is square.
///
/// The painter indexes cells by `(sum, r)`, which is a sheared storage
/// layout and not a shape. Inverting its own arithmetic recovers the
/// square grid underneath:
///
/// ```text
/// sum = x + y - origin        ->  x + y = row + origin
/// r   = (skew - x) + sum>>1   ->  x = skew + (row >> 1) - r
/// ```
///
/// with `origin` and `skew` both the band top plus 21, which cancels
/// to a constant translation and is dropped here. So increasing the
/// row walks the world diagonal `(1, 1)` and increasing the column
/// walks `(-1, 1)`: the two diagonals a 45 degree orthographic camera
/// turns into screen down and screen right.
pub fn cell_world(cell: Cell) -> (i32, i32) {
    (
        cell.row.div_euclid(2) - cell.col,
        (cell.row + 1).div_euclid(2) + cell.col,
    )
}

/// The cell a world point falls in: `cell_world` run backwards.
///
/// SOLVED, NOT SEARCHED. `cell_world` is
/// `(row/2 - col, (row+1)/2 + col)`, and the two halves of a row sum
/// back to the row itself however it rounds, so `x + y` IS the row.
/// The column then falls out of `y - x`, with the odd row's half cell
/// stagger taken off first.
///
/// THIS IS WHAT A DECAL NEEDS AND A FACET CANNOT GIVE. A facet's
/// middle is a cell's corner, so naming the facet under a cursor
/// leaves the cell a four way tie; the point the ray reached settles
/// it.
pub fn cell_at(x: f64, y: f64) -> Cell {
    let row = (x + y).floor() as i32;
    let col = ((y - x - f64::from(row.rem_euclid(2))) / 2.0).floor() as i32;
    Cell { row, col }
}

/// A corner's position in world space, in cell units.
///
/// A corner is named for the cell whose WEST corner it is, so this is
/// that cell's center offset by `(+1/2, -1/2)`. The identity holds for
/// corners reached as a north, south or east corner instead, which the
/// tests check directly.
pub fn corner_world(corner: Corner) -> (f64, f64) {
    let (cx, cy) = cell_world(Cell {
        row: corner.row,
        col: corner.k,
    });
    (f64::from(cx) + 0.5, f64::from(cy) - 0.5)
}

/// The cell whose center is at these world coordinates.
///
/// THE INVERSE OF `cell_world`, and exact rather than a search,
/// because both halves of that map are divisions by two. Adding the
/// two world coordinates cancels the column and leaves the row
/// outright: `row/2 + (row+1)/2` is `row` for every sign, which is why
/// the floor division has to be Euclidean. The column then falls out
/// of either coordinate.
///
/// WHAT A GUI NEEDS TO TURN A CLICK INTO A CELL, by way of the screen
/// projection, and what any run along a world axis needs: a diagonal
/// across the course is a staircase in cell coordinates, where in
/// world coordinates it is one number going up.
pub fn cell_from_world(x: i32, y: i32) -> Cell {
    let row = x + y;
    Cell {
        row,
        col: y - (row + 1).div_euclid(2),
    }
}

/// Which way a run goes across the course.
///
/// COMPASS NAMES, because the camera never moves and the course is
/// always seen from the same corner: a direction on the screen is a
/// direction on the course, and the person laying a rail is reading a
/// picture rather than a coordinate system. Each one is a WORLD AXIS,
/// so a run along it is a straight line rather than the staircase the
/// same run is in cell coordinates.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Heading {
    /// World `-x`: up and to the right on screen.
    Northeast,
    /// World `-y`: up and to the left.
    Northwest,
    /// World `+y`: down and to the right.
    Southeast,
    /// World `+x`: down and to the left.
    Southwest,
}

impl Heading {
    /// The step this heading takes in world coordinates.
    pub fn step(self) -> (i32, i32) {
        match self {
            Heading::Northeast => (-1, 0),
            Heading::Northwest => (0, -1),
            Heading::Southeast => (0, 1),
            Heading::Southwest => (1, 0),
        }
    }

    /// Read a heading by name, or `None`.
    ///
    /// BY NAME AND NOT BY NUMBER, and refused rather than defaulted: a
    /// run laid in the wrong direction is a shape nobody asked for,
    /// and it draws without complaint.
    pub fn parse(word: &str) -> Option<Self> {
        match word.trim().to_ascii_lowercase().as_str() {
            "northeast" | "ne" => Some(Heading::Northeast),
            "northwest" | "nw" => Some(Heading::Northwest),
            "southeast" | "se" => Some(Heading::Southeast),
            "southwest" | "sw" => Some(Heading::Southwest),
            _ => None,
        }
    }

    pub const NAMES: [&'static str; 4] = ["northeast", "northwest", "southeast", "southwest"];
}

/// The cell `steps` away from `cell` along `heading`.
///
/// Through world coordinates rather than by adding to the row and the
/// column, because a world axis is not a cell axis: the column of a
/// run going southeast advances every OTHER row, which is the
/// lattice's stagger and the thing nobody should have to work out by
/// hand.
pub fn cell_along(cell: Cell, heading: Heading, steps: i32) -> Cell {
    let (x, y) = cell_world(cell);
    let (dx, dy) = heading.step();
    cell_from_world(x + dx * steps, y + dy * steps)
}

/// The facet `steps` away from `facet` along `heading`.
///
/// THE SAME WALK AS `cell_along`, which is why this defers to it rather
/// than repeating the arithmetic. A facet's middle is its index cell's
/// center offset by a CONSTANT `(+1/2, -1/2)`, so moving the index cell
/// by a whole number of world units moves the facet by the same amount
/// and the half cancels. Were the offset not constant this would have
/// to go through world space in its own right.
pub fn facet_along(facet: Corner, heading: Heading, steps: i32) -> Corner {
    let cell = cell_along(
        Cell {
            row: facet.row,
            col: facet.k,
        },
        heading,
        steps,
    );
    Corner {
        row: cell.row,
        k: cell.col,
    }
}
