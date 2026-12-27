//! The level interchange format: the committed artifact.
//!
//! LINE ORIENTED TEXT, not JSON and not TOML, and the reason is the
//! diff. A level 1 field is 3440 cells of four words; as a JSON array
//! one changed cell reflows the blob and the diff says nothing. One
//! line per cell row means one changed cell is one changed line, which
//! is what makes a level reviewable in a pull request and bisectable
//! in git.
//!
//! NO DEPENDENCIES. The grammar is small enough that a hand parser is
//! shorter than wiring serde plus a format crate, and it buys errors
//! that carry a line number and say what was expected. Keeping `core`
//! dependency-free is worth more than the few lines saved.
//!
//! The shape:
//!
//! ```text
//! # comments run to end of line
//! sisyphus-level 2
//! rows 14
//! columns 22
//! cells
//! 0 . . 16384,16384,16384,16384 .,.,16384,16384 .
//! 1 . 16384,16384,16384,16384 . .
//! ```
//!
//! A cells line is `<row> <cell>...`, one cell per column from 0, each
//! either `.` for a cell with no height at all or four words
//! `+$0,+$2,+$4,+$6` with `.` for a void word.
//!
//! FOUR WORDS A CELL, because that is what the ROM stores and a single
//! height per shared corner cannot hold a step or a half painted rim
//! cell. See `level.rs` for which of the ROM's behaviors forced it.
//!
//! THE COLUMN COUNT IS NOT WRITTEN PER ROW. An earlier version wrote
//! each row's first index, which for cells would be 0 on every line
//! and could never disagree with anything. The row's LENGTH is the
//! check instead: it has to match the lattice's width for that row, so
//! a file that gets the odd-row narrowing wrong is refused.
//!
//! UNKNOWN KEYS ARE AN ERROR, not ignored. The header fields this
//! format does not carry yet - the origin, the player start tiles,
//! the spawn points, the side-table values - arrive when the oracle
//! has read them, and each addition bumps the version. A reader that
//! quietly skipped what it did not understand would load half a level
//! and say nothing.

use std::collections::HashMap;
use std::fmt;

use crate::lattice::{Cell, Lattice};
use crate::level::{Level, VOID};

/// What this code reads and writes. Bumped by any grammar change.
///
/// 2 moved the field from one height per shared corner to the ROM's
/// four words per cell.
pub const FORMAT_VERSION: u32 = 2;

const MAGIC: &str = "sisyphus-level";
const VOID_TOKEN: &str = ".";

/// A refusal, with the line that caused it.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ParseError {
    pub line: usize,
    pub message: String,
}

impl fmt::Display for ParseError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "line {}: {}", self.line, self.message)
    }
}

impl std::error::Error for ParseError {}

fn err(line: usize, message: impl Into<String>) -> ParseError {
    ParseError {
        line,
        message: message.into(),
    }
}

fn word(height: i16) -> String {
    if height == VOID {
        VOID_TOKEN.to_string()
    } else {
        height.to_string()
    }
}

/// A level as text, ready to commit.
pub fn write(level: &Level) -> String {
    let lattice = level.lattice();
    let mut out = String::new();
    out.push_str("# A Sisyphus level height field. docs/level-editor.md.\n");
    out.push_str("# cells: <row> <cell>...   a cell is '.' or +$0,+$2,+$4,+$6.\n");
    out.push_str(&format!("{MAGIC} {FORMAT_VERSION}\n"));
    out.push_str(&format!("rows {}\n", lattice.rows));
    out.push_str(&format!("columns {}\n", lattice.columns));
    out.push_str("cells\n");

    for row in 0..lattice.rows {
        let mut line = format!("{row}");
        for col in 0..lattice.row_width(row) {
            let heights = level.cell_heights(Cell { row, col }).unwrap_or([VOID; 4]);
            if heights.iter().all(|h| *h == VOID) {
                line.push_str(" .");
            } else {
                line.push(' ');
                let words: Vec<String> = heights.iter().map(|h| word(*h)).collect();
                line.push_str(&words.join(","));
            }
        }
        out.push_str(&line);
        out.push('\n');
    }
    out
}

/// Read a level back, refusing anything it cannot account for.
pub fn parse(text: &str) -> Result<Level, ParseError> {
    let mut rows: Option<i32> = None;
    let mut columns: Option<i32> = None;
    let mut seen_magic = false;
    let mut in_cells = false;
    let mut values: HashMap<Cell, [i16; 4]> = HashMap::new();

    for (i, raw) in text.lines().enumerate() {
        let line = i + 1;
        let body = raw.split('#').next().unwrap_or("").trim();
        if body.is_empty() {
            continue;
        }
        let mut words = body.split_whitespace();
        let head = words.next().unwrap();

        if !seen_magic {
            if head != MAGIC {
                return Err(err(
                    line,
                    format!("expected `{MAGIC} <version>`, found `{head}`"),
                ));
            }
            let version = parse_u32(words.next(), line, "a format version")?;
            if version != FORMAT_VERSION {
                return Err(err(
                    line,
                    format!("format version {version}, this reads {FORMAT_VERSION}"),
                ));
            }
            seen_magic = true;
            continue;
        }

        if in_cells {
            read_cell_line(body, line, &mut values)?;
            continue;
        }

        match head {
            // A REPEAT IS AN ERROR for the same reason an unknown key
            // is. Taking the last quietly makes two files that differ
            // load as the same level, and the one that got ignored is
            // the one a reader's eye lands on first.
            "rows" => {
                if rows.is_some() {
                    return Err(err(line, "`rows` is given twice"));
                }
                rows = Some(parse_i32(words.next(), line, "a row count")?);
            }
            "columns" => {
                if columns.is_some() {
                    return Err(err(line, "`columns` is given twice"));
                }
                columns = Some(parse_i32(words.next(), line, "a column count")?);
            }
            "cells" => in_cells = true,
            other => {
                return Err(err(
                    line,
                    format!("unknown key `{other}`; this format carries rows, columns, cells"),
                ));
            }
        }
    }

    if !seen_magic {
        return Err(err(1, format!("not a level file: no `{MAGIC}` line")));
    }
    let rows = rows.ok_or_else(|| err(0, "no `rows` line"))?;
    let columns = columns.ok_or_else(|| err(0, "no `columns` line"))?;
    if rows < 1 {
        return Err(err(0, format!("rows must be at least 1, found {rows}")));
    }
    // COLUMNS NEEDS THE SAME GUARD. Without it a `columns 0` file
    // builds a lattice with no cells, so the both-directions check in
    // `build` has nothing to compare and passes: the reader answered a
    // level with no terrain in it and reported success.
    if columns < 1 {
        return Err(err(
            0,
            format!("columns must be at least 1, found {columns}"),
        ));
    }

    build(rows, columns, values)
}

/// Turn the parsed cells into a level, checking them against the
/// lattice the header declared.
///
/// BOTH DIRECTIONS. A cell the lattice does not have is a file
/// describing a different shape, and a cell the file omits would
/// silently load as void, which is a real height here and not an
/// absence. Neither is allowed to pass.
fn build(rows: i32, columns: i32, values: HashMap<Cell, [i16; 4]>) -> Result<Level, ParseError> {
    let lattice = Lattice { rows, columns };

    if let Some(extra) = values.keys().find(|c| lattice.cell_index(**c).is_none()) {
        return Err(err(
            0,
            format!(
                "cell (row {}, col {}) is not on a {rows}x{columns} lattice",
                extra.row, extra.col
            ),
        ));
    }
    if let Some(missing) = lattice.cells().find(|c| !values.contains_key(c)) {
        return Err(err(
            0,
            format!(
                "cell (row {}, col {}) is missing; every cell must be written, \
                 since void is a value and not an absence",
                missing.row, missing.col
            ),
        ));
    }

    let mut level = Level::new_with_columns(rows, columns);
    for (cell, heights) in values {
        level
            .set_cell_heights(cell, heights)
            .map_err(|e| err(0, e.to_string()))?;
    }
    Ok(level)
}

fn read_cell_line(
    body: &str,
    line: usize,
    values: &mut HashMap<Cell, [i16; 4]>,
) -> Result<(), ParseError> {
    let mut words = body.split_whitespace();
    let row = parse_i32(words.next(), line, "a cell row")?;

    let mut col = 0;
    for token in words {
        let heights = read_cell(token, line)?;
        if values.insert(Cell { row, col }, heights).is_some() {
            return Err(err(
                line,
                format!("cell (row {row}, col {col}) written twice"),
            ));
        }
        col += 1;
    }
    if col == 0 {
        return Err(err(line, format!("row {row} has no cells")));
    }
    Ok(())
}

fn read_cell(token: &str, line: usize) -> Result<[i16; 4], ParseError> {
    if token == VOID_TOKEN {
        return Ok([VOID; 4]);
    }
    let mut out = [VOID; 4];
    let mut seen = 0;
    for (slot, part) in token.split(',').enumerate() {
        if slot >= 4 {
            return Err(err(line, format!("`{token}` has more than four words")));
        }
        out[slot] = if part == VOID_TOKEN {
            VOID
        } else {
            part.parse::<i16>().map_err(|_| {
                err(
                    line,
                    format!("`{part}` in `{token}` is not a height or `.`"),
                )
            })?
        };
        seen += 1;
    }
    if seen != 4 {
        return Err(err(
            line,
            format!("`{token}` has {seen} words, a cell has four"),
        ));
    }
    Ok(out)
}

fn parse_i32(word: Option<&str>, line: usize, what: &str) -> Result<i32, ParseError> {
    let word = word.ok_or_else(|| err(line, format!("expected {what}")))?;
    word.parse()
        .map_err(|_| err(line, format!("expected {what}, found `{word}`")))
}

fn parse_u32(word: Option<&str>, line: usize, what: &str) -> Result<u32, ParseError> {
    let word = word.ok_or_else(|| err(line, format!("expected {what}")))?;
    word.parse()
        .map_err(|_| err(line, format!("expected {what}, found `{word}`")))
}
