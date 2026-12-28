//! `$1AA38` and `$1ABD4`: a cell's four corners to a stamp.
//!
//! Written from the behavior `src/tsearch.c` records, which is the
//! port's own verified transcription with its cycle measurements, not
//! from the ROM bytes again. Every arithmetic step here is a WORD step
//! because the 68010's is: the intermediate wrapping is part of the
//! answer, so the code computes in `i16` with explicit wrapping rather
//! than widening to `i32` and masking at the end.

use std::collections::BTreeMap;

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;

/// Half-width of the band a corner must sit in to be classified by
/// height rather than by the general path. `$1AA84` onward.
pub const BAND_WINDOW: i16 = 0x40;

/// A corner 0 below this, and non-zero, IS the code. `$1AA80`.
pub const LITERAL_CEILING: i16 = 0x1000;

/// The difference a pair gets when the SMALLER of the two is zero.
///
/// A SENTINEL AND NOT A MEASUREMENT. `$1AB14` and `$1AB26` use this
/// value when one side is void, and `$1AB30` turns it into a band
/// without consulting the difference table. A real difference reaches
/// that table only in `1..=0x60`.
pub const VOID_DIFF: i16 = 0x1000;

/// The band a void-adjacent pair takes. `$1AB36`.
pub const VOID_BAND: i16 = 31;

/// The largest real difference the table covers.
pub const MAX_DIFF: i16 = 0x60;

/// Which corner each flag marks, as the code's top nibble.
///
/// `$1AB5A` onward sets one bit per corner that holds the LARGER of
/// the pair, so a corner can set more than one bit.
pub const FLAG_WORD_2: i16 = 0x1000;
pub const FLAG_WORD_4: i16 = 0x2000;
pub const FLAG_WORD_6: i16 = 0x4000;
pub const FLAG_WORD_0: u16 = 0x8000;

/// Which of the classifier's five roads produced a code.
///
/// REPORTED, NOT INFERRED, so a caller can say why a cell needs the
/// stamp it needs and a test can fail a change that reaches the right
/// code by the wrong road.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub enum Road {
    /// `$1AA80`: corner 0 is non-zero and under `$1000`, so it is the
    /// code. Signed, so a NEGATIVE corner 0 comes this way too.
    Literal,
    /// Four equal corners, all of them zero: the cell is not there.
    Void,
    /// Four equal corners above zero.
    Flat,
    /// Exactly two distinct values, classified by their difference.
    Band,
    /// Anything else, including any corner outside the band and any
    /// pair the difference table refuses.
    General,
}

/// A cell's stamp code, and how it was reached.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Class {
    pub code: u16,
    pub road: Road,
}

/// What went wrong with a table a caller handed in.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum TableError {
    /// The key table has no `$FFFFFFFF`, so the general path's walk has
    /// nothing to stop it.
    KeysUnterminated,
    /// The difference table is too short to answer `MAX_DIFF`.
    DiffsTooShort(usize),
}

impl std::fmt::Display for TableError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::KeysUnterminated => write!(
                f,
                "the key table has no $FFFFFFFF terminator, so the general \
                 path's walk would run off the end"
            ),
            Self::DiffsTooShort(n) => write!(
                f,
                "the difference table holds {n} entries, too few to answer a \
                 difference of ${MAX_DIFF:X}"
            ),
        }
    }
}

impl std::error::Error for TableError {}

/// Atari's two tables, the classifier's inputs besides the cell itself.
///
/// BORROWED, NOT OWNED, and never built into this crate: they are ROM
/// data and live in `atari-assets/`, which is gitignored. `romdata`
/// reads them.
#[derive(Clone, Copy, Debug)]
pub struct Tables<'a> {
    diffs: &'a [i16],
    keys: &'a [u32],
}

impl<'a> Tables<'a> {
    /// Check the tables before anything reads them.
    ///
    /// THE TERMINATOR CHECK IS THE POINT. `general` walks the key table
    /// reading one entry ahead of its stop test, exactly as the ROM
    /// does, so a table without `$FFFFFFFF` would read past the end for
    /// any key it does not hold. Refusing it here means the walk itself
    /// needs no bounds test and still cannot run off.
    pub fn new(diffs: &'a [i16], keys: &'a [u32]) -> Result<Self, TableError> {
        if diffs.len() <= MAX_DIFF as usize {
            return Err(TableError::DiffsTooShort(diffs.len()));
        }
        if !keys.contains(&0xFFFF_FFFF) {
            return Err(TableError::KeysUnterminated);
        }
        Ok(Self { diffs, keys })
    }

    pub fn diffs(&self) -> &'a [i16] {
        self.diffs
    }

    pub fn keys(&self) -> &'a [u32] {
        self.keys
    }
}

/// A cell's four corner words to a stamp code.
///
/// `corners` is in WORD order, `+$0`, `+$2`, `+$4`, `+$6`, which is
/// what `Level::cell_heights` answers. `reference` is the row's own
/// height reference, out of the level header's `+$0C` stream, NOT the
/// header's origin at `+$10`.
pub fn classify(tables: &Tables, reference: i16, corners: [i16; 4]) -> Class {
    let [c0, c1, c2, c3] = corners;

    // $1AA80. SIGNED, so a negative corner 0 takes this exit with
    // itself as the code. The ROM reaches it as `c0 == 0 || c0 >= $1000`
    // guarding everything below, which is the same test inverted.
    if c0 != 0 && c0 < LITERAL_CEILING {
        return Class {
            code: c0 as u16,
            road: Road::Literal,
        };
    }

    let lo = reference.wrapping_sub(BAND_WINDOW);
    let hi = reference.wrapping_add(BAND_WINDOW);

    if in_band(c0, lo, hi) && in_band(c1, lo, hi) && in_band(c2, lo, hi) && in_band(c3, lo, hi) {
        if c1 == c0 && c2 == c1 && c3 == c2 {
            return if c0 == 0 {
                Class {
                    code: 0,
                    road: Road::Void,
                }
            } else {
                Class {
                    code: c0.wrapping_sub(reference).wrapping_sub(0xFC0) as u16,
                    road: Road::Flat,
                }
            };
        }

        // $1AAE0. The other value is the first of the three that differs
        // from corner 0. All four being equal is already gone above, so
        // one of them does.
        let other = if c0 != c1 {
            c1
        } else if c0 != c2 {
            c2
        } else {
            c3
        };

        // $1AAF8. Two distinct values and NO MORE, which is every
        // remaining corner being one of the pair. The band code can
        // still refuse, which is the ROM's two branches to $1AB7C from
        // inside this block and why this is one chain and not a nest.
        if (c2 == c0 || c2 == other)
            && (c3 == c0 || c3 == other)
            && let Some(code) = band(tables, reference, corners, other)
        {
            return Class {
                code,
                road: Road::Band,
            };
        }
    }

    Class {
        code: general(tables, reference, corners),
        road: Road::General,
    }
}

/// `$1AA84` through `$1AAC0`, four times.
///
/// A zero corner is exempt outright; any other must satisfy
/// `ref - 64 <= v` and `v < ref + 64`. The ROM spells those as a `bgt`
/// and a `ble`, so the window is HALF OPEN at the top and `ref + 64`
/// itself is outside it.
fn in_band(v: i16, lo: i16, hi: i16) -> bool {
    v == 0 || (lo <= v && v < hi)
}

/// `$1AB0A`: the two-value band code, or `None` to fall to the general
/// path. The ROM spells the `None` as two branches to `$1AB7C` from
/// inside this block.
fn band(tables: &Tables, reference: i16, corners: [i16; 4], other: i16) -> Option<u16> {
    let [c0, c1, c2, c3] = corners;

    // $1AB0A branches on `ble`, so an EQUAL pair takes `other`. The two
    // are equal in value here, not in provenance, and which one is
    // called the larger decides the corner flags below.
    let (larger, diff) = if c0 > other {
        (c0, if other == 0 { VOID_DIFF } else { c0 - other })
    } else {
        (other, if c0 == 0 { VOID_DIFF } else { other - c0 })
    };

    let index = if diff == VOID_DIFF {
        VOID_BAND
    } else if diff > MAX_DIFF {
        return None;
    } else {
        // $1AB4C. A NEGATIVE ENTRY IS A REFUSAL, not an index: the
        // difference has no band and the cell goes the general way.
        let found = tables.diffs[diff as usize];
        if found < 0 {
            return None;
        }
        found
    };

    // $1AB4E. The larger against the reference, the band above it, then
    // one bit per corner holding the larger.
    let mut code = larger
        .wrapping_sub(reference)
        .wrapping_add(BAND_WINDOW)
        .wrapping_add(index.wrapping_shl(7));

    if larger == c1 {
        code = code.wrapping_add(FLAG_WORD_2);
    }
    if larger == c2 {
        code = code.wrapping_add(FLAG_WORD_4);
    }
    if larger == c3 {
        code = code.wrapping_add(FLAG_WORD_6);
    }
    let mut code = code as u16;
    if larger == c0 {
        code = code.wrapping_add(FLAG_WORD_0);
    }

    Some(code)
}

/// `$1AB7C`: bias every non-zero corner by `$80 - ref`, pack the four
/// into a long, and find that long in the level's key table. The answer
/// is a BYTE OFFSET into the same table.
///
/// THE TERMINATOR IS TESTED ONE ENTRY BEHIND THE KEY. `$1ABAA` compares
/// entry `i` against -1 while `$1ABB2` compares entry `i + 1` against
/// the key, and both exits report four bytes past whichever entry
/// stopped the walk. So entry 0 is never compared against a key, and the
/// reachable offsets for a table of n entries run from 4 to 4(n-1).
fn general(tables: &Tables, reference: i16, corners: [i16; 4]) -> u16 {
    let bias = 0x80i16.wrapping_sub(reference);
    let bump = |c: i16| if c != 0 { c.wrapping_add(bias) } else { c };

    // Bumped in the ROM's order, which does not matter to the result
    // but keeps the two readable side by side.
    let c1 = bump(corners[1]);
    let c2 = bump(corners[2]);
    let c3 = bump(corners[3]);
    let c0 = bump(corners[0]);

    // $1AB9A. AN ADD AND NOT AN OR, and the shift is a WORD shift: a
    // biased corner above $FF carries into the byte above it and loses
    // its top bits, both of which the ROM does and neither of which an
    // or-and-mask would.
    let high = ((c1 as u16) << 8).wrapping_add(c2 as u16);
    let low = ((c3 as u16) << 8).wrapping_add(c0 as u16);
    let key = ((high as u32) << 16) | low as u32;

    let mut off: u16 = 0;
    loop {
        let here = tables.keys[off as usize / 4];
        // $1ABB8 is `sub.w D6w,D1w`, a WORD subtract, so this wraps at
        // 64K rather than widening.
        off = off.wrapping_add(4);
        if here == 0xFFFF_FFFF {
            break;
        }
        if tables.keys[off as usize / 4] == key {
            break;
        }
    }
    off
}

/// `$1ABD4`: the code to the word index the packer stores.
///
/// A POWER-OF-TWO WALK rather than a halving interval. The cursor
/// starts at the first entry with a step of 1024 BYTES, moves a whole
/// step toward the key, is clamped back inside the bounds, and the step
/// halves. The clamp is what makes it work on a table that is not a
/// power of two.
///
/// THE COMPARISON IS UNSIGNED, because `$1ABF0` is `bcc`, so an entry of
/// `$8004` orders above one of `$7FFC` rather than beneath it.
///
/// WHERE THIS STOPS AND THE ROM DOES NOT. The ROM's step reaches 0 and
/// its cursor then stops moving, so a key the table has not got spins
/// forever: the routine assumes the code it is handed is present, which
/// it always is for a level shipped with its own table. An editor's
/// whole job here is the other case, so this runs the ROM's eleven
/// steps and then reports failure instead of hanging. The index it
/// answers for an absent key is the one the hardware would draw, which
/// is why `Library::missing` exists rather than a panic: a missing
/// stamp draws some other tile and says nothing.
pub fn search(table: &[u16], key: u16) -> (usize, bool) {
    if table.is_empty() {
        return (0, false);
    }
    let last = ((table.len() - 1) * 2) as isize;
    let mut cur: isize = 0;
    let mut step: isize = 1024;

    while step > 0 {
        let v = table[cur as usize / 2];
        if key == v {
            return (cur as usize / 2, true);
        }
        cur = if key < v { cur - step } else { cur + step };
        // $1AC06 CLAMPS HIGH FIRST AND LOW SECOND. Only one of the two
        // can fire after a given move, so the order is the ROM's rather
        // than a decision.
        if cur > last {
            cur = last;
        } else if cur < 0 {
            cur = 0;
        }
        step >>= 1;
    }

    (cur as usize / 2, table[cur as usize / 2] == key)
}

/// How many cells took each of the classifier's five roads.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Roads {
    pub literal: usize,
    pub void: usize,
    pub flat: usize,
    pub band: usize,
    pub general: usize,
}

impl Roads {
    pub fn total(&self) -> usize {
        self.literal + self.void + self.flat + self.band + self.general
    }
}

/// The stamps a level needs.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Library {
    /// Every distinct code, with how many cells need it. A `BTreeMap`
    /// because the cartridge's table is sorted ascending and the search
    /// needs it that way, so sorted IS the shape, not a presentation.
    pub demand: BTreeMap<u16, usize>,
    pub roads: Roads,
}

impl Library {
    /// The codes alone, ascending: the `+$26` table this level implies.
    pub fn codes(&self) -> Vec<u16> {
        self.demand.keys().copied().collect()
    }

    pub fn len(&self) -> usize {
        self.demand.len()
    }

    pub fn is_empty(&self) -> bool {
        self.demand.is_empty()
    }

    /// Codes this level needs that a given table has not got.
    ///
    /// THE FAILURE AN EDITOR EXISTS TO CATCH. The search answers an
    /// index for an absent code just as readily as for a present one,
    /// so the hardware draws a wrong tile and nothing reports it.
    pub fn missing(&self, table: &[u16]) -> Vec<u16> {
        self.demand
            .keys()
            .copied()
            .filter(|c| !table.contains(c))
            .collect()
    }

    /// Entries a table holds that this level never asks for.
    pub fn unused(&self, table: &[u16]) -> Vec<u16> {
        table
            .iter()
            .copied()
            .filter(|c| !self.demand.contains_key(c))
            .collect()
    }
}

/// Where the hardware puts a cell, in pixels, before any origin.
///
/// NOT A DRAWING CONVENTION. `docs/level-format.md` gives the
/// projection as 2:1 isometric with a cell 16 by 8 pixels, reached
/// from a published point as `pub_y - pub_x` across and
/// `(pub_x + pub_y) / 2` down, and a tile is eight published units.
/// The cell under a tile is `x = (row >> 1) + $15 - col` and
/// `y = row - x + $15`, which race 1's 59 respawn points confirmed by
/// landing every one of them on painted ground.
///
/// Substituting the one into the other collapses both to arithmetic on
/// the cell:
///
/// ```text
/// x + y = row + $15          y - x = (row & 1) + 2 * col - $15
/// ```
///
/// so a column step is 16 across and nothing down, a row step is 8
/// across and 4 down, and 22 columns span 352 pixels against the 336
/// pixel display. The `- $15` and the `+ $15` are kept as the offsets
/// they are rather than folded away, so the two halves stay readable
/// against the document.
pub fn cell_pixel(cell: Cell) -> (i32, i32) {
    (
        16 * cell.col + 8 * (cell.row & 1) - 0x15 * 8,
        4 * cell.row + 0x15 * 4,
    )
}

/// Every cell with its class, in `Lattice::cells` order.
///
/// THE PER-CELL ANSWER, which `library` then counts. Kept separate
/// because a library says what a level needs and this says WHERE, and
/// drawing the playfield needs the second.
pub fn classes(
    level: &Level,
    references: &[i16],
    tables: &Tables,
) -> Result<Vec<(Cell, Class)>, String> {
    let lattice = level.lattice();
    if references.len() < lattice.rows as usize {
        return Err(format!(
            "{} height references for a {} row lattice",
            references.len(),
            lattice.rows
        ));
    }

    let mut out = Vec::with_capacity(level.cell_count());
    for cell in lattice.cells() {
        let corners = level
            .cell_heights(cell)
            .map_err(|e| format!("cell (row {}, col {}): {e}", cell.row, cell.col))?;
        out.push((
            cell,
            classify(tables, references[cell.row as usize], corners),
        ));
    }
    Ok(out)
}

/// Classify every cell of a level and collect what it needs.
///
/// `references` is one height reference per row, which the level
/// header's `+$0C` stream expands to. A row past its end is refused
/// rather than defaulted: a missing reference silently reclassifies
/// every cell in the row, and for race 1 the whole painted body shares
/// one value, so a default that happened to be right for most rows
/// would hide the error in the rest.
pub fn library(level: &Level, references: &[i16], tables: &Tables) -> Result<Library, String> {
    let lattice = level.lattice();
    if references.len() < lattice.rows as usize {
        return Err(format!(
            "{} height references for a {} row lattice",
            references.len(),
            lattice.rows
        ));
    }

    let mut out = Library::default();
    for (_, class) in classes(level, references, tables)? {
        *out.demand.entry(class.code).or_insert(0) += 1;
        match class.road {
            Road::Literal => out.roads.literal += 1,
            Road::Void => out.roads.void += 1,
            Road::Flat => out.roads.flat += 1,
            Road::Band => out.roads.band += 1,
            Road::General => out.roads.general += 1,
        }
    }
    Ok(out)
}
