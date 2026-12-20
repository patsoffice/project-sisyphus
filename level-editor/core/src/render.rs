//! An ASCII map of a level, in world space.
//!
//! WHY THIS EXISTS. A raw dump of heights per corner row is correct
//! and unreadable: rows differ in length, and the stagger puts each
//! row's `k = 0` at a different world x, so three rows of numbers
//! cannot be compared down a column and the shape of what was built
//! is invisible. Resolving the stagger is the whole job.
//!
//! Two character columns per cell, with odd rows shifted one, which
//! is the quincunx drawn at the only resolution ASCII has. A cell is
//! one significant character:
//!
//! ```text
//! .  void: every corner absent
//! :  edge: some corners absent, some not, which is the platform rim
//!    and the case the classifier gives its own path
//! *  solid but SLOPED: four corners present, not all equal
//! 0-9A-Z  solid and FLAT, at the height the legend names
//! ```
//!
//! A sloped cell is summarized rather than described, because one
//! character cannot carry four heights. `cell_at` is where to look.

use crate::lattice::Cell;
use crate::level::{CellKind, Level};

/// Characters a height can be shown as, in assignment order.
const LEGEND: &[u8] = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

const VOID_CH: char = '.';
const EDGE_CH: char = ':';
const SLOPE_CH: char = '*';
/// Shown when a level holds more distinct flat heights than the
/// legend has characters. Better than silently reusing one.
const OVERFLOW_CH: char = '?';

/// The map, its legend and its counts, as one block of text.
pub fn ascii(level: &Level) -> String {
    let lattice = level.lattice();
    let heights = flat_heights(level);

    let mut out = String::new();
    out.push_str(&ruler(lattice.columns));

    for row in 0..lattice.rows {
        out.push_str(&format!("{row:4} "));
        // The stagger, at the only resolution ASCII has.
        if row.rem_euclid(2) == 1 {
            out.push(' ');
        }
        for col in 0..lattice.row_width(row) {
            out.push(cell_char(level, Cell { row, col }, &heights));
            out.push(' ');
        }
        out.push('\n');
    }

    out.push_str(&legend(&heights));
    let counts = level.counts();
    out.push_str(&format!(
        "counts: {} solid, {} edge, {} void\n",
        counts.solid, counts.edge, counts.void
    ));
    out
}

/// Every distinct height a FLAT cell sits at, sorted.
///
/// Flat cells only, because those are the ones a legend character has
/// to stand for. A sloped cell shows as `*` and names no height, so
/// including its corners would spend legend characters on nothing.
fn flat_heights(level: &Level) -> Vec<i16> {
    let mut seen: Vec<i16> = level
        .lattice()
        .cells()
        .filter_map(|cell| level.cell_heights(cell).ok())
        .filter(|h| h[0] != 0 && h.iter().all(|v| *v == h[0]))
        .map(|h| h[0])
        .collect();
    seen.sort_unstable();
    seen.dedup();
    seen
}

fn cell_char(level: &Level, cell: Cell, heights: &[i16]) -> char {
    let Ok(kind) = level.cell_kind(cell) else {
        return VOID_CH;
    };
    match kind {
        CellKind::Void => VOID_CH,
        CellKind::Edge => EDGE_CH,
        CellKind::Solid => {
            let h = level.cell_heights(cell).unwrap_or([0; 4]);
            if h.iter().any(|v| *v != h[0]) {
                return SLOPE_CH;
            }
            match heights.iter().position(|v| *v == h[0]) {
                Some(i) if i < LEGEND.len() => LEGEND[i] as char,
                _ => OVERFLOW_CH,
            }
        }
    }
}

fn ruler(columns: i32) -> String {
    let mut tens = String::from("     ");
    let mut ones = String::from("     ");
    for col in 0..columns {
        if col % 5 == 0 {
            tens.push_str(&format!("{:<2}", col % 100 / 10));
            ones.push_str(&format!("{:<2}", col % 10));
        } else {
            tens.push_str("  ");
            ones.push_str("  ");
        }
    }
    format!("{}\n{}\n", tens.trim_end(), ones.trim_end())
}

fn legend(heights: &[i16]) -> String {
    if heights.is_empty() {
        return String::from("legend: nothing placed yet\n");
    }
    let mut out = String::from("legend:");
    for (i, h) in heights.iter().enumerate() {
        let ch = if i < LEGEND.len() {
            LEGEND[i] as char
        } else {
            OVERFLOW_CH
        };
        out.push_str(&format!(" {ch}={h}"));
    }
    out.push_str("   . void   : edge   * sloped\n");
    out
}
