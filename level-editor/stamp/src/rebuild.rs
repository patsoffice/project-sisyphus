//! Rebuild a height field from the stamp indices a board stored.
//!
//! THE CLASSIFIER RUN BACKWARDS, and it is worth being exact about why
//! that is possible. A class code carries everything the four corners
//! had, expressed against the row's reference: the flat road puts
//! `c0 - ref` in it, the band road puts the larger against the
//! reference, the difference table's index and a flag per corner
//! holding the larger, and the general road's code is a position in a
//! key table whose entry IS the four biased corners. So a code plus a
//! reference names a quadruple.
//!
//! WHAT THIS DOES NOT DO IS INVERT THE ARITHMETIC. Writing each road's
//! algebra backwards means four more chances to get a sign or a
//! half-open window wrong, and a wrong inverse produces a plausible
//! height field rather than an error. Instead the map is LEARNED by
//! running the classifier FORWARD over a level that already has
//! heights: every cell contributes `code -> what its corners were`,
//! and cells that disagree about a code are reported rather than
//! averaged. A code the forward run never produces has no entry, and a
//! cell wanting it is left alone and counted.
//!
//! So this corrects a level against a board WHERE THE TWO ALREADY
//! SHARE A VOCABULARY. It cannot invent a stamp the level never used.

use std::collections::BTreeMap;

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;

use crate::classify::{self, Tables};
use crate::playfield::{self, Dump};

/// What one corner was, relative to its row's reference.
///
/// A zero corner is VOID and stays zero at any reference: it is not
/// `ref + delta` for some delta, and storing it as one would make the
/// rim move with the terrain under it.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CornerSpec {
    Void,
    Delta(i16),
}

impl CornerSpec {
    fn of(height: i16, reference: i16) -> Self {
        if height == 0 {
            Self::Void
        } else {
            Self::Delta(height.wrapping_sub(reference))
        }
    }

    /// The height this corner takes against a given row reference.
    pub fn at(self, reference: i16) -> i16 {
        match self {
            Self::Void => 0,
            Self::Delta(d) => reference.wrapping_add(d),
        }
    }
}

/// `code -> the quadruple that produces it`, learned forward.
#[derive(Default)]
pub struct Vocabulary {
    specs: BTreeMap<u16, [CornerSpec; 4]>,
    /// Codes whose cells did not all agree on a quadruple.
    pub conflicts: Vec<u16>,
}

impl Vocabulary {
    /// Learn every code a level's own cells produce.
    pub fn learn(level: &Level, references: &[i16], tables: &Tables) -> Result<Self, String> {
        let mut out = Self::default();
        for (cell, class) in classify::classes(level, references, tables)? {
            let reference = references[cell.row as usize];
            let corners = level
                .cell_heights(cell)
                .map_err(|e| format!("cell (row {}, col {}): {e}", cell.row, cell.col))?;
            let spec = [
                CornerSpec::of(corners[0], reference),
                CornerSpec::of(corners[1], reference),
                CornerSpec::of(corners[2], reference),
                CornerSpec::of(corners[3], reference),
            ];
            match out.specs.get(&class.code) {
                Some(seen) if *seen != spec => {
                    if !out.conflicts.contains(&class.code) {
                        out.conflicts.push(class.code);
                    }
                }
                Some(_) => {}
                None => {
                    out.specs.insert(class.code, spec);
                }
            }
        }
        Ok(out)
    }

    pub fn len(&self) -> usize {
        self.specs.len()
    }

    pub fn is_empty(&self) -> bool {
        self.specs.is_empty()
    }

    pub fn get(&self, code: u16) -> Option<[CornerSpec; 4]> {
        self.specs.get(&code).copied()
    }
}

/// One cell the board and the level disagree about.
pub struct Disagreement {
    pub cell: Cell,
    pub ours: usize,
    pub theirs: usize,
    pub our_code: u16,
    pub their_code: u16,
    /// Whether the vocabulary could supply heights for their code.
    pub fixed: bool,
}

/// The outcome of a sweep.
#[derive(Default)]
pub struct Sweep {
    pub pairs: usize,
    pub cells: usize,
    pub agreed: usize,
    pub disagreements: Vec<Disagreement>,
    /// Pairs whose block was not in the dump at all.
    pub missing: Vec<u32>,
}

/// Compare every row pair against a board's store, and optionally
/// correct the level to match.
///
/// A PAIR THE DUMP DOES NOT HOLD IS REPORTED, NOT READ AS ZEROS. Zeros
/// unpack into 43 perfectly good indices of 0, which classify as void,
/// so a missing block would quietly erase a band of the course and
/// report every cell as agreeing.
pub fn sweep(
    level: &mut Level,
    references: &[i16],
    tables: &Tables,
    search: &[u16],
    dump: &Dump,
    vocabulary: &Vocabulary,
    apply: bool,
) -> Result<Sweep, String> {
    let lattice = level.lattice();
    let mut out = Sweep::default();

    for pair in 0..(lattice.rows as u32).div_ceil(2) {
        let addr = playfield::block_addr(pair);
        if dump.covers(addr, playfield::BLOCK_BYTES) < playfield::BLOCK_BYTES {
            out.missing.push(pair);
            continue;
        }
        out.pairs += 1;
        let live = playfield::unpack(&dump.get(addr, playfield::BLOCK_BYTES))?;

        let rows = [pair as i32 * 2, pair as i32 * 2 + 1];
        let mut k = 0usize;
        for row in rows {
            if row >= lattice.rows {
                break;
            }
            let reference = references[row as usize];
            for col in 0..lattice.row_width(row) {
                let cell = Cell { row, col };
                let corners = level
                    .cell_heights(cell)
                    .map_err(|e| format!("cell (row {row}, col {col}): {e}"))?;
                let class = classify::classify(tables, reference, corners);
                let (ours, _) = classify::search(search, class.code);
                let theirs = usize::from(live[k]);
                k += 1;

                out.cells += 1;
                if ours == theirs {
                    out.agreed += 1;
                    continue;
                }

                let their_code = search.get(theirs).copied().unwrap_or(0);
                let spec = vocabulary.get(their_code);
                if let (true, Some(spec)) = (apply, spec) {
                    level
                        .set_cell_heights(
                            cell,
                            [
                                spec[0].at(reference),
                                spec[1].at(reference),
                                spec[2].at(reference),
                                spec[3].at(reference),
                            ],
                        )
                        .map_err(|e| format!("cell (row {row}, col {col}): {e}"))?;
                }
                out.disagreements.push(Disagreement {
                    cell,
                    ours,
                    theirs,
                    our_code: class.code,
                    their_code,
                    fixed: spec.is_some(),
                });
            }
        }
    }
    Ok(out)
}
