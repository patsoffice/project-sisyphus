//! A level being authored: the lattice, and a height per corner.
//!
//! HEIGHTS LIVE ON CORNERS, not cells. A cell's four words are its
//! four corners, shared with its neighbors, which is how overlapping
//! strips build one continuous surface in the ROM. Storing one value
//! per corner makes that sharing structural: a caller cannot set two
//! disagreeing values for the same point, because there is only one.
//!
//! ZERO MEANS VOID, not ground, and that is read off the classifier
//! rather than assumed. In the cell classifier (`$1AA38`), four equal
//! corners classify to code 0 when they are zero; the band test
//! exempts a zero corner outright; `tclass_general` (`$1AB7C`)
//! rebases only non-zero corners; and a cell mixing zero with a real
//! height takes a dedicated path. Zero is a sentinel everywhere it
//! appears, so a corner at 0 is absent rather than low.
//!
//! The ROM agrees from the painter's side: `sis_rcaba` applies a
//! terrain byte as `base + byte` but sets the corner to a flat 0 when
//! the byte is zero, skipping the base. `docs/level-format.md` has
//! both, and notes that whether a zeroed CORNER is the same condition
//! as a zeroed TILE has not been traced.
//!
//! `i16` because the ROM reads these words as `int16_t`. The authoring
//! range within that is not settled: real heights sit far above the
//! classifier's `< 4096` quick exit, which passes a small non-zero
//! value through as a literal code. Nothing here enforces that yet,
//! deliberately, since the validator is where such a rule belongs and
//! the `+$26` search table has not been read.

use crate::lattice::{self, Cell, Corner, Lattice};

/// A corner height of zero: the cell is not there.
pub const VOID: i16 = 0;

/// What went wrong with a corner or cell a caller named.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LevelError {
    /// No cell names this corner, so it is not part of the lattice.
    NoSuchCorner(Corner),
    /// Outside the lattice's rows, or past the row's narrowed width.
    NoSuchCell(Cell),
}

impl std::fmt::Display for LevelError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::NoSuchCorner(c) => {
                write!(f, "no cell names corner (row {}, k {})", c.row, c.k)
            }
            Self::NoSuchCell(c) => {
                write!(f, "no cell at (row {}, col {})", c.row, c.col)
            }
        }
    }
}

impl std::error::Error for LevelError {}

/// A level under edit.
#[derive(Clone, Debug)]
pub struct Level {
    lattice: Lattice,
    corners: Vec<Corner>,
    /// Indexed the same as `corners`, which is sorted by (row, k).
    heights: Vec<i16>,
}

impl Level {
    /// An empty level: every corner void, so nothing is there yet.
    ///
    /// Void rather than flat ground on purpose. A level is platforms
    /// over emptiness, so starting from emptiness means the author
    /// adds what exists instead of carving away what does not.
    pub fn new(rows: i32) -> Self {
        let lattice = Lattice::new(rows);
        let corners = lattice.corners();
        let heights = vec![VOID; corners.len()];
        Self {
            lattice,
            corners,
            heights,
        }
    }

    pub fn lattice(&self) -> Lattice {
        self.lattice
    }

    pub fn corners(&self) -> &[Corner] {
        &self.corners
    }

    pub fn corner_count(&self) -> usize {
        self.corners.len()
    }

    pub fn cell_count(&self) -> usize {
        self.lattice.cell_count()
    }

    /// Every height, in corner order. The authored field, as stored.
    pub fn heights(&self) -> &[i16] {
        &self.heights
    }

    fn slot(&self, corner: Corner) -> Result<usize, LevelError> {
        self.corners
            .binary_search(&corner)
            .map_err(|_| LevelError::NoSuchCorner(corner))
    }

    pub fn height(&self, corner: Corner) -> Result<i16, LevelError> {
        Ok(self.heights[self.slot(corner)?])
    }

    pub fn set_height(&mut self, corner: Corner, height: i16) -> Result<(), LevelError> {
        let slot = self.slot(corner)?;
        self.heights[slot] = height;
        Ok(())
    }

    /// Is this a cell the painter can actually write?
    pub fn has_cell(&self, cell: Cell) -> bool {
        cell.row >= 0
            && cell.row < self.lattice.rows
            && cell.col >= 0
            && cell.col < self.lattice.row_width(cell.row)
    }

    /// A cell's four heights, in WORD order: `+$0`, `+$2`, `+$4`, `+$6`.
    pub fn cell_heights(&self, cell: Cell) -> Result<[i16; 4], LevelError> {
        if !self.has_cell(cell) {
            return Err(LevelError::NoSuchCell(cell));
        }
        let corners = lattice::cell_corners(cell);
        let mut out = [VOID; 4];
        for (slot, corner) in out.iter_mut().zip(corners) {
            *slot = self.height(corner)?;
        }
        Ok(out)
    }

    /// Set all four of a cell's corners at once.
    ///
    /// A convenience with a sharp edge worth naming: corners are
    /// SHARED, so this also moves the neighboring cells that use them.
    /// That is the format's own behavior and not a flaw here, but a
    /// caller expecting a cell to be independent will be surprised.
    pub fn set_cell(&mut self, cell: Cell, height: i16) -> Result<(), LevelError> {
        if !self.has_cell(cell) {
            return Err(LevelError::NoSuchCell(cell));
        }
        for corner in lattice::cell_corners(cell) {
            self.set_height(corner, height)?;
        }
        Ok(())
    }

    /// Cells with at least one corner that is not void.
    ///
    /// The count that says how much of a level exists, as against how
    /// much the lattice could hold.
    pub fn occupied_cells(&self) -> usize {
        self.lattice
            .cells()
            .filter(|cell| {
                self.cell_heights(*cell)
                    .map(|h| h.iter().any(|v| *v != VOID))
                    .unwrap_or(false)
            })
            .count()
    }
}

/// What a cell is, by how many of its corners exist.
///
/// THE DISTINCTION MATTERS and conflating it was the first thing
/// driving the tool exposed. Setting 28 corners to make a 4x4 block
/// left 42 cells with a non-void corner: 16 solid and 26 EDGE, which
/// picked up one or two corners through sharing. Counting them
/// together reports a number that is true and answers nothing.
///
/// An edge cell is not a mistake. It is the platform rim, and the
/// classifier gives it a path of its own: a cell mixing zero with a
/// real height takes the band-31 case rather than any height code.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CellKind {
    /// Every corner absent.
    Void,
    /// Some corners absent, some present. The rim.
    Edge,
    /// Every corner present. Flat when all four agree, sloped when not.
    Solid,
}

/// How many cells of each kind a level holds.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Counts {
    pub void: usize,
    pub edge: usize,
    pub solid: usize,
}

impl Level {
    /// Whether a cell is void, rim or solid.
    pub fn cell_kind(&self, cell: Cell) -> Result<CellKind, LevelError> {
        let heights = self.cell_heights(cell)?;
        let present = heights.iter().filter(|h| **h != VOID).count();
        Ok(match present {
            0 => CellKind::Void,
            4 => CellKind::Solid,
            _ => CellKind::Edge,
        })
    }

    /// A solid cell whose four corners all agree.
    pub fn is_flat(&self, cell: Cell) -> Result<bool, LevelError> {
        let heights = self.cell_heights(cell)?;
        Ok(heights[0] != VOID && heights.iter().all(|h| *h == heights[0]))
    }

    /// The three counts in one pass.
    pub fn counts(&self) -> Counts {
        let mut counts = Counts::default();
        for cell in self.lattice.cells() {
            match self.cell_kind(cell) {
                Ok(CellKind::Void) | Err(_) => counts.void += 1,
                Ok(CellKind::Edge) => counts.edge += 1,
                Ok(CellKind::Solid) => counts.solid += 1,
            }
        }
        counts
    }

    /// Set every corner named by the cells in a rectangle.
    ///
    /// EVERY CORNER THE REGION'S CELLS NAME, which makes those cells
    /// solid and necessarily leaves a rim of edge cells around them,
    /// because the boundary corners are shared outward. That is the
    /// format's own behavior rather than a leak: a platform HAS a rim,
    /// and the alternative - setting only the corners interior to the
    /// region - leaves the cells the caller asked for ragged.
    ///
    /// Clipped to the lattice rather than refused, so a rectangle
    /// running off a narrowed odd row does the sensible thing. Answers
    /// how many cells it covered.
    pub fn fill_cells(
        &mut self,
        from: Cell,
        rows: i32,
        cols: i32,
        height: i16,
    ) -> Result<usize, LevelError> {
        if rows < 1 || cols < 1 {
            return Ok(0);
        }
        let mut filled = 0;
        for row in from.row..from.row.saturating_add(rows) {
            for col in from.col..from.col.saturating_add(cols) {
                let cell = Cell { row, col };
                if !self.has_cell(cell) {
                    continue;
                }
                self.set_cell(cell, height)?;
                filled += 1;
            }
        }
        Ok(filled)
    }
}

impl Level {
    /// An empty level on a lattice with a stated column count.
    ///
    /// For the reader, which takes the lattice from the FILE rather
    /// than from a constant here. That indirection is the whole point
    /// of writing `columns` out: a revision to the port's reading of
    /// the painter's range test should cost a format version, not a
    /// recompile.
    pub fn new_with_columns(rows: i32, columns: i32) -> Self {
        let lattice = Lattice { rows, columns };
        let corners = lattice.corners();
        let heights = vec![VOID; corners.len()];
        Self {
            lattice,
            corners,
            heights,
        }
    }
}
