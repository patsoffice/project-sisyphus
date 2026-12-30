//! A level being authored: the lattice, and four heights per cell.
//!
//! HEIGHTS LIVE ON CELLS, not corners, and a cell owns its four
//! outright. This module stored one height per shared corner until the
//! ROM's own field was read back, and that model cannot hold what the
//! ROM writes:
//!
//! - A STEP. Where the course drops, two cells that meet along an edge
//!   hold different heights for the corners they share. Race 1 does
//!   this 1494 times. One value per corner has to pick one of the two,
//!   which pulls the wall into a slope.
//! - A BOUNDARY CELL. The painter writes a cell only the corners the
//!   strip owns, so a cell on the course rim carries two or three real
//!   heights and zeros elsewhere. 482 of race 1's 2009 painted cells
//!   are such cells, one deep all the way around.
//!
//! So the storage matches `paint_cell`: eight bytes a cell, four
//! `int16_t` words, independent of the neighbors. `lattice::cell_corners`
//! still says which corner each word IS, because the geometry has not
//! changed, and `set_height` still writes every cell's copy of a corner
//! at once for authoring. What is gone is the guarantee that they
//! agree, which was never the ROM's.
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

use std::collections::BTreeMap;

use crate::decal::Decal;
use crate::enemy::{Enemy, EnemyError};
use crate::lattice::{self, Cell, Corner, Lattice};
use crate::pipe::{self, Anchor, Pipe};

/// A corner height of zero: the cell is not there.
pub const VOID: i16 = 0;

/// Where a marble is put back after it falls off the course.
///
/// THE ROM CARRIES A LIST PER RACE: a directory of six pointers at
/// `$1EF1A`, race 1's list at `$1F1D8`, each entry four bytes of
/// `{tile_x, tile_y, attr, pad}` and the list closed by an entry whose
/// first byte is `$FF` rather than by a bare terminator word.
///
/// `group` IS THE ENTRY'S `attr`, AND IT IS A GROUP KEY RATHER THAN
/// AN ATTRIBUTE. `docs/level-format.md` is explicit about it:
/// `sis_rnear` matches a point's `attr` against the candidate
/// record's respawn group, so the byte selects WHICH points a given
/// record may come back on. It is carried rather than dropped because
/// a list stripped of it is a list that cannot be matched; nothing in
/// the editor matches on it yet, so the only thing this type does
/// with it is keep it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Respawn {
    /// The cell to come back on, in lattice coordinates.
    ///
    /// THE ROM STORES A TILE, not a cell, and the two are one
    /// derivation apart: `row = x + y - $15` and
    /// `col = (row >> 1) + $15 - x`, which inverts to
    /// `x = (row >> 1) + $15 - col` and `y = row - x + $15`. The
    /// lattice form is what is stored, so a point reads against the
    /// cells section it sits next to rather than against a tile grid
    /// this format does not carry.
    pub cell: Cell,
    /// The entry's `attr`: which records may use this point.
    pub group: u8,
}

/// What went wrong with a corner or cell a caller named.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LevelError {
    /// No cell names this corner, so it is not part of the lattice.
    NoSuchCorner(Corner),
    /// Outside the lattice's rows, or past the row's narrowed width.
    NoSuchCell(Cell),
    /// The creature's roam network is not one the cartridge could hold.
    BadEnemy(EnemyError),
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
            Self::BadEnemy(e) => write!(f, "{e}"),
        }
    }
}

impl std::error::Error for LevelError {}

/// A level under edit.
#[derive(Clone, Debug)]
pub struct Level {
    lattice: Lattice,
    /// Four words a cell, in `Lattice::cells` order, indexed by
    /// `Lattice::cell_index`. The ROM's eight bytes a cell.
    words: Vec<[i16; 4]>,
    /// Derived from the lattice, kept so callers can borrow it.
    corners: Vec<Corner>,
    /// IN THE ROM'S OWN ORDER, which is why this is a list and not a
    /// set keyed by cell. The order is the list's, the game walks it
    /// from the top, and two entries may name one cell with different
    /// groups; sorting or deduplicating would quietly answer a
    /// different list than the cartridge holds.
    respawns: Vec<Respawn>,
    /// Art painted on the surface, bottom of the stack first. Not a
    /// game object: these go into the playfield image with the terrain
    /// and are cut into tiles with it.
    decals: Vec<Decal>,
    /// The rails fencing the course. Geometry rather than paint, and
    /// placed independently of the height field: a rail runs over cell
    /// centers at heights of its own.
    pipes: Vec<Pipe>,
    /// The creatures the race spawns, in the order the cartridge's own
    /// per-level table holds them.
    ///
    /// NOT DERIVED FROM THE TERRAIN AND NOT STORED WITH IT in the
    /// cartridge either: the spawn tables sit below every level blob
    /// and are reached by a hardcoded immediate, so this list is
    /// carried beside the height field rather than read out of it.
    enemies: Vec<Enemy>,
    /// What the file said about itself, kept so writing it back does
    /// not throw it away.
    notes: Notes,
}

/// The prose a level file carries: for each section, the comment lines
/// that stood immediately before its head.
///
/// ON THE LEVEL AND NOT BESIDE IT, because the trip that loses them is
/// read, edit, write, and anything held beside the level has to be
/// carried through that by every caller in turn. One of them forgetting
/// is a file that silently comes back shorter, which is how 62 lines of
/// where-this-came-from went in the first place: a save rebuilt the
/// file from the model, and the model had never been told.
///
/// EMPTY MEANS THE WRITER'S OWN. A level built in code has nothing to
/// say about itself and gets the stock heading for each section it
/// writes; one read from a file answers with what that file said.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Notes {
    blocks: BTreeMap<String, String>,
}

impl Notes {
    /// The block that stood before `section`, if the file had one.
    ///
    /// `""` is a block of its own and not an absence: a file whose
    /// section had its heading deleted on purpose gets it left off,
    /// rather than the stock one put back under it.
    pub fn before(&self, section: &str) -> Option<&str> {
        self.blocks.get(section).map(String::as_str)
    }

    /// Keep `text` as the block before `section`. Lines arrive already
    /// spelled as comments, newline terminated.
    pub fn set_before(&mut self, section: &str, text: impl Into<String>) {
        self.blocks.insert(section.to_string(), text.into());
    }

    pub fn is_empty(&self) -> bool {
        self.blocks.is_empty()
    }

    /// Which sections carry a block, in name order.
    pub fn sections(&self) -> impl Iterator<Item = &str> {
        self.blocks.keys().map(String::as_str)
    }
}

impl Level {
    /// An empty level: every corner void, so nothing is there yet.
    ///
    /// Void rather than flat ground on purpose. A level is platforms
    /// over emptiness, so starting from emptiness means the author
    /// adds what exists instead of carving away what does not.
    pub fn new(rows: i32) -> Self {
        Self::on(Lattice::new(rows))
    }

    /// An empty level on a lattice with a stated column count.
    ///
    /// For the reader, which takes the lattice from the FILE rather
    /// than from a constant here. That indirection is the whole point
    /// of writing `columns` out: a revision to the port's reading of
    /// the painter's range test should cost a format version, not a
    /// recompile.
    pub fn new_with_columns(rows: i32, columns: i32) -> Self {
        Self::on(Lattice { rows, columns })
    }

    fn on(lattice: Lattice) -> Self {
        let words = vec![[VOID; 4]; lattice.cell_count()];
        let corners = lattice.corners();
        Self {
            lattice,
            words,
            corners,
            respawns: Vec::new(),
            decals: Vec::new(),
            pipes: Vec::new(),
            enemies: Vec::new(),
            notes: Notes::default(),
        }
    }

    /// The art painted on this level's surface, in the order it was
    /// laid: see `decal::paint` for why that order is kept.
    pub fn decals(&self) -> &[Decal] {
        &self.decals
    }

    /// Lay a decal over whatever is already there.
    pub fn add_decal(&mut self, decal: Decal) {
        self.decals.push(decal);
    }

    /// Take one decal off, by its index among `decals`, and hand it
    /// back. `None` where there is no such decal.
    ///
    /// BY INDEX, for the reason `remove_pipe` gives: the picture is
    /// what can name it. Two decals can agree on source, span and
    /// cell, because laying one piece of art twice over itself is how
    /// a marking is deepened, so contents cannot tell them apart.
    pub fn remove_decal(&mut self, index: usize) -> Option<Decal> {
        (index < self.decals.len()).then(|| self.decals.remove(index))
    }

    /// The decal at `index`, to be changed where it lies.
    ///
    /// Needed because an editor moves a decal far oftener than it lays
    /// one, and taking it off to put a rebuilt copy back would send it
    /// to the end of the list. THE ORDER IS THE PAINT ORDER: `paint`
    /// lays each over the last, so a decal that moved to the end would
    /// start covering art it used to lie under.
    pub fn decal_mut(&mut self, index: usize) -> Option<&mut Decal> {
        self.decals.get_mut(index)
    }

    /// The rails on this level.
    pub fn pipes(&self) -> &[Pipe] {
        &self.pipes
    }

    /// Take every rail off, and say how many went.
    ///
    /// THE COUNT IS THE POINT. Clearing a level that had no rails and
    /// clearing one that had four look the same from outside, and a
    /// caller that has just lost four runs should be told so.
    pub fn clear_pipes(&mut self) -> usize {
        let gone = self.pipes.len();
        self.pipes.clear();
        gone
    }

    /// Take one rail off, by its index among `pipes`, and hand it back.
    ///
    /// BY INDEX, BECAUSE THAT IS WHAT A PICTURE CAN NAME. A click lands
    /// on a pixel the caster drew, and what the caster recorded there
    /// is which run it was drawing. Matching on the run's contents
    /// instead would have to decide what makes two runs the same, and
    /// two anchors on one facet are the ordinary way a post is written.
    ///
    /// `None` where there is no such run, so a stale selection removes
    /// nothing rather than the wrong thing.
    pub fn remove_pipe(&mut self, index: usize) -> Option<Pipe> {
        (index < self.pipes.len()).then(|| self.pipes.remove(index))
    }

    /// The ground in the middle of a facet, or `None` where the facet
    /// has no terrain in it.
    ///
    /// THE MEAN OF THE VERTICES IT HAS, where a cell center had to take
    /// the highest of four disagreeing words. The difference is that a
    /// facet is ONE polygon: it carries a height at each of its four
    /// corners and the surface across it is single valued, so its
    /// middle is simply the average and no tie has to be broken.
    ///
    /// A VOID CELL CARRIES NO CORNER and is left out rather than
    /// counted as zero. Averaging in a void would drag the ground to
    /// the bottom of the world at exactly the facets a fence wants,
    /// because the arcade runs its rails along platform EDGES, where
    /// one or two of the four cells are always missing.
    pub fn facet_height(&self, facet: Corner) -> Option<i16> {
        let (mut sum, mut seated) = (0i32, 0i32);
        for (cell, word) in lattice::corner_cells(facet) {
            let Ok(heights) = self.cell_heights(cell) else {
                continue;
            };
            if heights[word] != VOID {
                sum += i32::from(heights[word]);
                seated += 1;
            }
        }
        (seated > 0).then(|| (sum / seated) as i16)
    }

    /// How high the rail runs at an anchor, or `None` where the facet
    /// under it is void.
    ///
    /// A FOOT SITS ON THE GROUND and every other anchor rides
    /// `pipe::RISE` over it. That one difference is the whole of a
    /// post: both ends name the same facet, so the leg between them is
    /// vertical and as long as the rail is high, and the caster lays a
    /// tube along it knowing nothing about posts.
    pub fn anchor_height(&self, anchor: Anchor) -> Option<i16> {
        let ground = self.facet_height(anchor.facet)?;
        Some(if anchor.foot {
            ground
        } else {
            ground.saturating_add(pipe::RISE)
        })
    }

    /// Whether any of the four cells around a facet is on the lattice.
    ///
    /// SEPARATE FROM HAVING GROUND, so that `add_pipe` can tell a typo
    /// from a placement: a facet off the end of the lattice is a number
    /// somebody got wrong, and one over void is a fence somebody put in
    /// the wrong place.
    fn facet_on_lattice(&self, facet: Corner) -> bool {
        lattice::corner_cells(facet)
            .iter()
            .any(|(cell, _)| self.lattice.cell_index(*cell).is_some())
    }

    /// Add a rail, refusing one that is not over the course.
    ///
    /// ORDER CARRIES NOTHING HERE, unlike a decal's. Two runs meeting
    /// at an anchor make the same solid whichever was added first, so
    /// this is a list only because the file is one.
    ///
    /// CHECKED WHERE A DECAL'S ORIGIN IS NOT, and the difference is
    /// that an anchor is a POINT and a decal is an AREA. Paint that
    /// runs off the course falls on nothing and draws nothing, but an
    /// anchor over void has no terrain to take its height from, and a
    /// rail drawn from one plunges to the bottom of the world.
    ///
    /// NOT RECHECKED AFTERWARDS. Carving the ground out from under a
    /// rail that is already here leaves it hanging, and this will not
    /// say so. That is a render away from being obvious, where a rail
    /// placed over void in the first place is a typo in a file.
    pub fn add_pipe(&mut self, pipe: Pipe) -> Result<(), String> {
        for anchor in pipe.anchors() {
            let facet = anchor.facet;
            if !self.facet_on_lattice(facet) {
                return Err(format!(
                    "anchor (row {}, k {}) is not on a {}x{} lattice",
                    facet.row, facet.k, self.lattice.rows, self.lattice.columns
                ));
            }
            if self.facet_height(facet).is_none() {
                return Err(format!(
                    "anchor (row {}, k {}) is over void, so there is nothing to fasten a rail to",
                    facet.row, facet.k
                ));
            }
        }
        self.pipes.push(pipe);
        Ok(())
    }

    pub fn lattice(&self) -> Lattice {
        self.lattice
    }

    /// What the file this level was read from said about itself.
    pub fn notes(&self) -> &Notes {
        &self.notes
    }

    pub fn notes_mut(&mut self) -> &mut Notes {
        &mut self.notes
    }

    pub fn set_notes(&mut self, notes: Notes) {
        self.notes = notes;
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

    /// Every cell's four words, in cell order. The authored field, as
    /// stored and as the ROM lays it out.
    pub fn words(&self) -> &[[i16; 4]] {
        &self.words
    }

    /// Is this a cell the painter can actually write?
    pub fn has_cell(&self, cell: Cell) -> bool {
        self.lattice.cell_index(cell).is_some()
    }

    fn slot(&self, cell: Cell) -> Result<usize, LevelError> {
        self.lattice
            .cell_index(cell)
            .ok_or(LevelError::NoSuchCell(cell))
    }

    /// A cell's four heights, in WORD order: `+$0`, `+$2`, `+$4`, `+$6`.
    pub fn cell_heights(&self, cell: Cell) -> Result<[i16; 4], LevelError> {
        Ok(self.words[self.slot(cell)?])
    }

    /// Write a cell's four words, independent of its neighbors.
    ///
    /// THE PRIMARY SETTER now that storage matches the ROM. A step
    /// between two cells is written by giving them different heights
    /// for the edge they share, which is exactly what the ROM does and
    /// what the corner-shaped API cannot express.
    pub fn set_cell_heights(&mut self, cell: Cell, heights: [i16; 4]) -> Result<(), LevelError> {
        let slot = self.slot(cell)?;
        self.words[slot] = heights;
        Ok(())
    }

    /// Set all four of one cell's corners to the same height.
    ///
    /// Only this cell. It used to move the neighbors too, because the
    /// corners were shared storage; they are not any more.
    pub fn set_cell(&mut self, cell: Cell, height: i16) -> Result<(), LevelError> {
        self.set_cell_heights(cell, [height; 4])
    }

    /// Every copy of a corner that is on the lattice: which cell holds
    /// it, and which of that cell's words it is.
    ///
    /// Up to four, and they may disagree. Answers in `cell_corners`
    /// word order for the cells that exist.
    pub fn corner_copies(&self, corner: Corner) -> Vec<(Cell, usize)> {
        lattice::corner_cells(corner)
            .into_iter()
            .filter(|(cell, _)| self.has_cell(*cell))
            .collect()
    }

    /// A corner's height, taking the first cell that gives it one.
    ///
    /// THE COPIES CAN DISAGREE, which is the point of the storage, so
    /// this is a convenience and not the whole truth: use
    /// `corner_copies` when the difference matters. Void only when
    /// every cell holding the corner has it void.
    pub fn height(&self, corner: Corner) -> Result<i16, LevelError> {
        let copies = self.corner_copies(corner);
        if copies.is_empty() {
            return Err(LevelError::NoSuchCorner(corner));
        }
        for (cell, word) in copies {
            let value = self.words[self.slot(cell)?][word];
            if value != VOID {
                return Ok(value);
            }
        }
        Ok(VOID)
    }

    /// Set every cell's copy of a corner, so they agree.
    ///
    /// The authoring shortcut the shape builders use: moving a point of
    /// the surface moves it for every cell that touches it. Writing a
    /// step is `set_cell_heights` instead.
    pub fn set_height(&mut self, corner: Corner, height: i16) -> Result<(), LevelError> {
        let copies = self.corner_copies(corner);
        if copies.is_empty() {
            return Err(LevelError::NoSuchCorner(corner));
        }
        for (cell, word) in copies {
            let slot = self.slot(cell)?;
            self.words[slot][word] = height;
        }
        Ok(())
    }

    /// The respawn list, in the order the ROM holds it.
    pub fn respawns(&self) -> &[Respawn] {
        &self.respawns
    }

    /// Append a respawn point, refusing a cell the lattice has not got.
    ///
    /// ON THE LATTICE, BUT NOT NECESSARILY ON TERRAIN. A point over a
    /// void cell is accepted here on purpose: the ROM's list is read
    /// before the course is painted, a level under edit spends time
    /// with its points ahead of its ground, and refusing that would
    /// make the two sections depend on the order they are written in.
    /// Whether race 1's points land on painted cells is a question
    /// about race 1, and `levels.rs` asks it there.
    pub fn add_respawn(&mut self, point: Respawn) -> Result<(), LevelError> {
        if !self.has_cell(point.cell) {
            return Err(LevelError::NoSuchCell(point.cell));
        }
        self.respawns.push(point);
        Ok(())
    }

    /// Drop every respawn point.
    pub fn clear_respawns(&mut self) {
        self.respawns.clear();
    }

    /// The creatures this race spawns, in the cartridge's order.
    pub fn enemies(&self) -> &[Enemy] {
        &self.enemies
    }

    /// Append a creature, refusing one whose network the cartridge
    /// could not hold or whose cells the lattice has not got.
    ///
    /// THE NETWORK IS CHECKED HERE AND THE TERRAIN IS NOT, for the
    /// reason `add_respawn` gives: a level under edit spends time with
    /// its creatures ahead of its ground, and whether race 2's nodes
    /// land on painted cells is a question about race 2. The network's
    /// own consistency is different; an exit past the end of the list
    /// is wrong in every level and at every moment.
    pub fn add_enemy(&mut self, enemy: Enemy) -> Result<(), LevelError> {
        enemy.check().map_err(LevelError::BadEnemy)?;
        if !self.has_cell(enemy.cell) {
            return Err(LevelError::NoSuchCell(enemy.cell));
        }
        if let Some(node) = self.enemies_off_lattice(&enemy) {
            return Err(LevelError::NoSuchCell(node));
        }
        self.enemies.push(enemy);
        Ok(())
    }

    fn enemies_off_lattice(&self, enemy: &Enemy) -> Option<Cell> {
        enemy
            .nodes
            .iter()
            .map(|n| n.cell)
            .find(|c| !self.has_cell(*c))
    }

    /// Drop every creature.
    pub fn clear_enemies(&mut self) {
        self.enemies.clear();
    }

    /// Cells with at least one corner that is not void.
    ///
    /// The count that says how much of a level exists, as against how
    /// much the lattice could hold.
    pub fn occupied_cells(&self) -> usize {
        self.words
            .iter()
            .filter(|h| h.iter().any(|v| *v != VOID))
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
/// 482 of race 1's painted cells are edge cells.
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

    /// Set every cell in a rectangle to one height.
    ///
    /// EXACTLY THE CELLS NAMED, with no rim. Filling used to write the
    /// region's shared corners and so left a ring of edge cells around
    /// it; a cell owns its words now, so the caller gets the block it
    /// asked for and the neighbors stay void.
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
