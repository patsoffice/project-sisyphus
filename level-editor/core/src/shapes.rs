//! A library of terrain primitives, drawn from the real races.
//!
//! Every one of the six arcade levels is built from a handful of
//! recurring shapes: flat platforms, narrow walkways between them,
//! RAMPS joining two heights, STEPPED terraces descending, and
//! platforms carrying a raised RIM that keeps a marble from rolling
//! off. `Level::fill_cells` already covers the first two, since a
//! walkway is only a thin platform. This module is the rest.
//!
//! THEY ALL WORK IN CELL SPACE and grade along WORLD axes, which is
//! the division that makes them usable. An author thinks in rows and
//! columns, so that is what they take; but a corner's row and k carry
//! the stagger, so grading by k directly would skew a ramp. The world
//! diagonals have no such problem: a row steps world (1, 1) and a
//! column steps (-1, 1), so `x + y` measures along rows and `y - x`
//! along columns, with no parity anywhere.
//!
//! A RAMP MUST GRADE CORNERS, not cells. Setting each cell to its own
//! interpolated height writes all four of that cell's corners at once,
//! and the neighbor then overwrites the two they share, so the result
//! is a staircase of flats rather than a slope. Grading the corner set
//! directly is what makes a ramp a ramp.

use crate::lattice::{self, Cell, Corner};
use crate::level::{CellKind, Level, LevelError, VOID};

/// Which way a graded shape runs.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Axis {
    /// Along increasing cell rows, the world diagonal (1, 1), which an
    /// isometric camera shows as down the screen.
    Row,
    /// Along increasing cell columns, the world diagonal (-1, 1),
    /// which the same camera shows as across it.
    Col,
}

impl Axis {
    /// How far along this axis a corner sits, in world units.
    fn coord(self, corner: Corner) -> f64 {
        let (x, y) = lattice::corner_world(corner);
        match self {
            Self::Row => x + y,
            Self::Col => y - x,
        }
    }
}

/// A rectangle of cells, as every shape here takes one.
///
/// A struct rather than three loose arguments, because `steps` needed
/// eight parameters without it and nobody can read a call with eight
/// positional integers in it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Region {
    pub from: Cell,
    pub rows: i32,
    pub cols: i32,
}

impl Region {
    pub fn new(row: i32, col: i32, rows: i32, cols: i32) -> Self {
        Self {
            from: Cell { row, col },
            rows,
            cols,
        }
    }

    fn contains(&self, cell: Cell) -> bool {
        cell.row >= self.from.row
            && cell.row < self.from.row.saturating_add(self.rows)
            && cell.col >= self.from.col
            && cell.col < self.from.col.saturating_add(self.cols)
    }

    /// Every corner named by the cells in it, clipped to the lattice,
    /// with no duplicates.
    fn corners(&self, level: &Level) -> Vec<Corner> {
        let mut out = Vec::new();
        if self.rows < 1 || self.cols < 1 {
            return out;
        }
        for row in self.from.row..self.from.row.saturating_add(self.rows) {
            for col in self.from.col..self.from.col.saturating_add(self.cols) {
                let cell = Cell { row, col };
                if level.has_cell(cell) {
                    out.extend(lattice::cell_corners(cell));
                }
            }
        }
        out.sort_unstable();
        out.dedup();
        out
    }
}

/// Where each corner sits along `axis`, as 0.0 at the near end and
/// 1.0 at the far one.
///
/// Answers None for a region thin enough to have no extent, where
/// there is nothing to interpolate and a caller wants a flat fill.
fn graded(corners: &[Corner], axis: Axis) -> Option<Vec<(Corner, f64)>> {
    let mut lo = f64::MAX;
    let mut hi = f64::MIN;
    for c in corners {
        let v = axis.coord(*c);
        lo = lo.min(v);
        hi = hi.max(v);
    }
    if hi <= lo {
        return None;
    }
    Some(
        corners
            .iter()
            .map(|c| (*c, (axis.coord(*c) - lo) / (hi - lo)))
            .collect(),
    )
}

fn lerp(start: i16, end: i16, t: f64) -> i16 {
    let v = f64::from(start) + (f64::from(end) - f64::from(start)) * t;
    v.round().clamp(f64::from(i16::MIN), f64::from(i16::MAX)) as i16
}

impl Level {
    /// A continuous slope from `start` to `end` across a rectangle.
    ///
    /// How a marble gets between two platforms, and the shape the real
    /// races use most after the platform itself. Answers how many
    /// corners it wrote.
    pub fn ramp(
        &mut self,
        region: Region,
        start: i16,
        end: i16,
        axis: Axis,
    ) -> Result<usize, LevelError> {
        let corners = region.corners(self);
        let Some(graded) = graded(&corners, axis) else {
            // No extent along the axis: a flat fill is what a caller
            // asking for a slope across nothing can sensibly get.
            for c in &corners {
                self.set_height(*c, start)?;
            }
            return Ok(corners.len());
        };
        for (corner, t) in &graded {
            self.set_height(*corner, lerp(start, end, *t))?;
        }
        Ok(graded.len())
    }

    /// A flight of flat terraces from `start` to `end`.
    ///
    /// The Aerial Race's descents are these: each tread level, each
    /// riser the one-cell ramp the shared corners force. `treads` is
    /// how many flats, so 1 is a plain platform at `start`.
    pub fn steps(
        &mut self,
        region: Region,
        start: i16,
        end: i16,
        treads: i32,
        axis: Axis,
    ) -> Result<usize, LevelError> {
        if treads < 1 {
            return Ok(0);
        }
        let corners = region.corners(self);
        let Some(graded) = graded(&corners, axis) else {
            for c in &corners {
                self.set_height(*c, start)?;
            }
            return Ok(corners.len());
        };
        for (corner, t) in &graded {
            // Quantize the run into treads, then take each tread's own
            // fraction so the first sits at `start` and the last at
            // `end` rather than one step short of it.
            let band = ((t * f64::from(treads)).floor() as i32).min(treads - 1);
            let at = if treads == 1 {
                0.0
            } else {
                f64::from(band) / f64::from(treads - 1)
            };
            self.set_height(*corner, lerp(start, end, at))?;
        }
        Ok(graded.len())
    }

    /// Raise the rim of a rectangle by `delta`, leaving the inside.
    ///
    /// The border a platform carries so a marble does not roll off.
    /// A RIM CORNER is one shared with a cell outside the rectangle,
    /// or named by no other cell at all, which is the same test the
    /// painter's own corner sharing implies: the edge of a region is
    /// exactly where its corners stop being private to it.
    ///
    /// Relative, not absolute, so a lip can be put on a ramp as
    /// readily as on a flat.
    pub fn rim(&mut self, region: Region, delta: i16) -> Result<usize, LevelError> {
        if region.rows < 1 || region.cols < 1 {
            return Ok(0);
        }

        // How many cells of the rectangle each corner belongs to, and
        // how many cells it belongs to in total.
        let mut mine: std::collections::HashMap<Corner, (u32, u32)> =
            std::collections::HashMap::new();
        for cell in self.lattice().cells() {
            let within = region.contains(cell);
            for corner in lattice::cell_corners(cell) {
                let entry = mine.entry(corner).or_insert((0, 0));
                entry.1 += 1;
                if within {
                    entry.0 += 1;
                }
            }
        }

        let mut raised = 0;
        for (corner, (ours, all)) in mine {
            if ours == 0 || ours == all {
                continue;
            }
            // A void corner stays void: a rim is a lip on terrain that
            // exists, and raising nothing would conjure a cell out of
            // the surrounding emptiness.
            //
            // PER COPY, not per corner. Each cell holds its own height
            // for a shared corner now, so a rim corner on the boundary
            // is real in the cells inside the region and void in the
            // ones outside. Lifting the corner wholesale raised the
            // void copies too and turned 38 empty cells into rim.
            let mut lifted = false;
            for (cell, word) in self.corner_copies(corner) {
                let mut heights = self.cell_heights(cell)?;
                if heights[word] == VOID {
                    continue;
                }
                heights[word] = heights[word].saturating_add(delta);
                self.set_cell_heights(cell, heights)?;
                lifted = true;
            }
            if lifted {
                raised += 1;
            }
        }
        Ok(raised)
    }
}

/// Why a connection could not be fitted.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum ConnectError {
    /// There is nothing to connect: an endpoint is not solid ground.
    NotSolid(Cell),
    /// The endpoints share neither a row nor a column. A run has to
    /// follow one of the two world diagonals the lattice is built on,
    /// so a connection that turns a corner is two of these.
    NotAligned { from: Cell, to: Cell },
    /// The drop is too sharp for the distance. Carries what the run
    /// would need and what it was allowed, so a caller can move an
    /// endpoint, lower a platform, or raise the limit knowing by how
    /// much.
    TooSteep { needed: f64, allowed: f64 },
    /// The endpoints are the same cell.
    Degenerate,
    /// Something named a cell the lattice does not have.
    OffLattice(LevelError),
}

impl std::fmt::Display for ConnectError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::NotSolid(c) => write!(
                f,
                "cell (row {}, col {}) is not solid ground to connect from",
                c.row, c.col
            ),
            Self::NotAligned { from, to } => write!(
                f,
                "(row {}, col {}) and (row {}, col {}) share neither a row \
                 nor a column; a run follows one axis, so turn the corner \
                 with two connections",
                from.row, from.col, to.row, to.col
            ),
            Self::TooSteep { needed, allowed } => write!(
                f,
                "the run needs {needed:.1} of height per cell and is allowed \
                 {allowed:.1}; move an endpoint further away, level the \
                 platforms, or raise max_grade"
            ),
            Self::Degenerate => write!(f, "the endpoints are the same cell"),
            Self::OffLattice(e) => write!(f, "{e}"),
        }
    }
}

impl std::error::Error for ConnectError {}

/// A fitted connection, and what it came out as.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Connection {
    /// Cells along the run, endpoints included.
    pub length: i32,
    /// Cells across it.
    pub width: i32,
    pub from_height: i16,
    pub to_height: i16,
    /// Height per cell the finished run actually climbs.
    pub grade: f64,
}

/// The steepest run worth laying by default, in height per cell.
///
/// FORTY FIVE DEGREES: one tile of rise per tile of run. A cell is
/// eight published units across and a corner height is one published
/// unit, so eight is the grade at which a ramp stands as tall as it
/// is long.
///
/// GEOMETRIC, NOT MEASURED, and the difference is worth keeping in
/// view. Nothing has been read off Atari's six races about what they
/// actually use, and a marble ramp is likely far shallower than this;
/// 45 degrees is the angle past which a run stops being a ramp at
/// all, which makes it a ceiling rather than a recommendation. A
/// caller overrides it.
///
/// It read 64 until the height ratio was measured, justified by the
/// classifier banding a corner within 64 of its row's reference. That
/// is a span of tile CODES and says nothing about elevation; in the
/// ratio `docs/level-format.md` settles, 64 is eight tiles of rise
/// per tile of run, so the old default refused almost nothing.
pub const MAX_GRADE: f64 = 8.0;

impl Level {
    /// The mean height of a cell's four corners.
    fn cell_level(&self, cell: Cell) -> Result<i16, LevelError> {
        let h = self.cell_heights(cell)?;
        let sum: i32 = h.iter().map(|v| i32::from(*v)).sum();
        Ok((sum / 4) as i16)
    }

    /// Step from `at` toward `other` while the ground stays flat at
    /// `height`, and answer the last cell that does.
    ///
    /// That is the platform's edge in the direction of travel. The
    /// walk stops on anything that is not flat ground at the same
    /// level, so it does not wander onto a neighboring platform or
    /// down a ramp that is already there.
    fn edge_toward(&self, at: Cell, other: Cell, height: i16) -> Cell {
        let step = ((other.row - at.row).signum(), (other.col - at.col).signum());
        let mut here = at;
        loop {
            let next = Cell {
                row: here.row + step.0,
                col: here.col + step.1,
            };
            if next == other {
                return here;
            }
            let flat = self.is_flat(next).unwrap_or(false);
            if !flat || self.cell_level(next).unwrap_or(0) != height {
                return here;
            }
            here = next;
        }
    }

    /// Fit a ramp between two platforms, or say why it will not fit.
    ///
    /// The shape every race is made of: two flats with a run joining
    /// them. Takes the endpoints' OWN heights rather than being told
    /// them, so the run meets what is already there instead of
    /// stopping short of it.
    ///
    /// CONSTRAINED ON PURPOSE. A connection that is too steep is a
    /// design mistake rather than a thing to draw, and refusing it
    /// with the numbers is more use than drawing a cliff: the caller
    /// learns how much further apart the endpoints have to be.
    pub fn connect(
        &mut self,
        from: Cell,
        to: Cell,
        width: i32,
        max_grade: f64,
    ) -> Result<Connection, ConnectError> {
        if from == to {
            return Err(ConnectError::Degenerate);
        }
        for end in [from, to] {
            if self.cell_kind(end) != Ok(CellKind::Solid) {
                return Err(ConnectError::NotSolid(end));
            }
        }

        let axis = if from.row == to.row {
            Axis::Col
        } else if from.col == to.col {
            Axis::Row
        } else {
            return Err(ConnectError::NotAligned { from, to });
        };

        let start = self.cell_level(from).map_err(ConnectError::OffLattice)?;
        let end = self.cell_level(to).map_err(ConnectError::OffLattice)?;

        // WALK OUT TO EACH PLATFORM'S EDGE FIRST. An endpoint names a
        // place ON a platform, not where that platform stops, so
        // running from the named cell lays the ramp over ground that
        // is already there and tilts it. Stepping toward the other end
        // while the ground stays flat at the same height finds the
        // last cell that belongs to the platform, and the gap between
        // those two edges is what actually needs a run.
        let near = self.edge_toward(from, to, start);
        let far = self.edge_toward(to, from, end);
        let length = match axis {
            Axis::Col => (far.col - near.col).abs() + 1,
            Axis::Row => (far.row - near.row).abs() + 1,
        };
        let (from, to) = (near, far);

        // Over `length` cells the run climbs across `length - 1` gaps.
        let gaps = f64::from((length - 1).max(1));
        let needed = (f64::from(end) - f64::from(start)).abs() / gaps;
        if needed > max_grade {
            return Err(ConnectError::TooSteep {
                needed,
                allowed: max_grade,
            });
        }

        let width = width.max(1);
        // Centered on the line between the endpoints, so a wide run
        // straddles them rather than hanging off one side.
        let half = (width - 1) / 2;

        // STRICTLY BETWEEN THE ENDPOINTS. Including them in the graded
        // run tilts the platforms it is supposed to meet: the endpoint
        // cell picks up its share of the gradient and stops being
        // flat. Ramping only the gap leaves both platforms as they
        // are, and the junction still matches, because the corners the
        // gap shares with them are written to exactly the heights
        // those platforms already hold.
        let span = length - 2;
        if span > 0 {
            let (origin, rows, cols, lo, hi) = match axis {
                Axis::Col => {
                    let lower = from.col.min(to.col);
                    let near = if from.col <= to.col { start } else { end };
                    let far = if from.col <= to.col { end } else { start };
                    (
                        Cell {
                            row: from.row - half,
                            col: lower + 1,
                        },
                        width,
                        span,
                        near,
                        far,
                    )
                }
                Axis::Row => {
                    let lower = from.row.min(to.row);
                    let near = if from.row <= to.row { start } else { end };
                    let far = if from.row <= to.row { end } else { start };
                    (
                        Cell {
                            row: lower + 1,
                            col: from.col - half,
                        },
                        span,
                        width,
                        near,
                        far,
                    )
                }
            };
            self.ramp(
                Region {
                    from: origin,
                    rows,
                    cols,
                },
                lo,
                hi,
                axis,
            )
            .map_err(ConnectError::OffLattice)?;
        }

        Ok(Connection {
            length,
            width,
            from_height: start,
            to_height: end,
            grade: needed,
        })
    }
}

/// How a corner's position along the column axis is numbered.
///
/// For a corner at `(row, k)` the world column coordinate is
/// `y - x`, and substituting `corner_world` gives
///
/// ```text
/// c = 2k - 1 + (row mod 2)
/// ```
///
/// so the stagger shows up as a one-unit offset between even and odd
/// rows, and `k` recovers from `c` as `(c + 1 - row mod 2) / 2`. That
/// pair is what makes a mirror expressible at all.
fn column_coord(corner: Corner) -> i32 {
    2 * corner.k - 1 + corner.row.rem_euclid(2)
}

fn corner_at_column(row: i32, c: i32) -> Option<Corner> {
    let num = c + 1 - row.rem_euclid(2);
    // Only an even numerator lands on a real corner; an odd one names
    // a point half a column off the lattice.
    if num.rem_euclid(2) != 0 {
        return None;
    }
    Some(Corner { row, k: num / 2 })
}

impl Level {
    /// Reflect a region left to right, about its own center.
    ///
    /// THE SHAPE MARBLE MADNESS II IS BUILT ON. Nearly every maze in
    /// it is bilaterally symmetric, so the way to author one is to
    /// build half and mirror it, and that is not something the other
    /// primitives compose into.
    ///
    /// THE MIRROR LINE SNAPS, and it has to. A corner's column
    /// coordinate is `2k - 1 + (row mod 2)`, so corners on even and
    /// odd rows sit on opposite parities; a reflection about an
    /// arbitrary line would send half of them to points half a column
    /// off the lattice. Rounding the line to an even sum of
    /// coordinates keeps every corner landing on a corner, at the cost
    /// of moving the axis by at most half a cell. Answers how many
    /// corners it wrote.
    pub fn mirror(&mut self, region: Region) -> Result<usize, LevelError> {
        let corners = region.corners(self);
        if corners.is_empty() {
            return Ok(0);
        }

        let mut lo = i32::MAX;
        let mut hi = i32::MIN;
        for c in &corners {
            let v = column_coord(*c);
            lo = lo.min(v);
            hi = hi.max(v);
        }
        // The sum that defines the axis: c + c' = sum. Rounded to even
        // so every reflection lands on the lattice.
        let sum = {
            let raw = lo + hi;
            raw - raw.rem_euclid(2)
        };

        // ONE WAY, LEFT ONTO RIGHT, which is what makes this usable
        // and what makes it idempotent. A full reflection is not an
        // involution here: the parity snap moves the axis by up to
        // half a cell, so reflecting the whole set maps it onto a
        // SHIFTED set and a second pass gives a third answer. Copying
        // the near half onto the far one leaves the source untouched,
        // so running it twice writes the same values twice.
        //
        // Near is the lower column coordinate, which an isometric
        // camera puts on the left, so this is "author the left half
        // and reflect it".
        let axis = sum / 2;
        let mut writes = Vec::new();
        for corner in &corners {
            let c = column_coord(*corner);
            if c >= axis {
                continue;
            }
            let Some(target) = corner_at_column(corner.row, sum - c) else {
                continue;
            };
            if self.height(target).is_err() {
                continue;
            }
            writes.push((target, self.height(*corner)?));
        }

        let mut wrote = 0;
        for (target, height) in writes {
            self.set_height(target, height)?;
            wrote += 1;
        }
        Ok(wrote)
    }

    /// Fill only the border of a rectangle, leaving the inside alone.
    ///
    /// The frame a maze is made of, and what the concentric rings in
    /// Marble Madness II's Astral maze are: a few of these at
    /// decreasing size. `thickness` is how many cells deep the band
    /// is; a thickness that swallows the rectangle is just a fill.
    ///
    /// Height zero clears the band to void, which is how a moat or a
    /// gap in a floor gets cut.
    pub fn ring(
        &mut self,
        region: Region,
        thickness: i32,
        height: i16,
    ) -> Result<usize, LevelError> {
        if region.rows < 1 || region.cols < 1 || thickness < 1 {
            return Ok(0);
        }
        let inner = Region {
            from: Cell {
                row: region.from.row + thickness,
                col: region.from.col + thickness,
            },
            rows: region.rows - 2 * thickness,
            cols: region.cols - 2 * thickness,
        };

        let mut filled = 0;
        for row in region.from.row..region.from.row.saturating_add(region.rows) {
            for col in region.from.col..region.from.col.saturating_add(region.cols) {
                let cell = Cell { row, col };
                if inner.rows > 0 && inner.cols > 0 && inner.contains(cell) {
                    continue;
                }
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
