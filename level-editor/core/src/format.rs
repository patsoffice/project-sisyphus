//! The level interchange format: the committed artifact.
//!
//! LINE ORIENTED TEXT, not JSON and not TOML, and the reason is the
//! diff. A level 1 height field is 3643 numbers; as a JSON array one
//! changed corner reflows the blob and the diff says nothing. One
//! line per corner row means one changed corner is one changed line,
//! which is what makes a level reviewable in a pull request and
//! bisectable in git.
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
//! sisyphus-level 1
//! rows 14
//! columns 22
//! heights
//! -1 0 . . . . 16384 16384 .
//!  0 0 . . . . 16384 16384 .
//! ```
//!
//! A heights line is `<row> <first_k> <value>...`, values by
//! increasing k. `.` is void. THE FIRST K IS WRITTEN rather than
//! assumed, because corner rows do not all start at zero: the last
//! one begins at 1, since the final cell row is narrowed and its
//! south corners are offset by the stagger. Writing it makes the file
//! say what it means, and gives the reader something to check the
//! lattice against rather than trusting it.
//!
//! UNKNOWN KEYS ARE AN ERROR, not ignored. The header fields this
//! format does not carry yet - the origin, the player start tiles,
//! the spawn points, the side-table values - arrive when the oracle
//! has read them, and each addition bumps the version. A reader that
//! quietly skipped what it did not understand would load half a level
//! and say nothing.

use std::collections::HashMap;
use std::fmt;

use crate::lattice::{Corner, Lattice};
use crate::level::{Level, VOID};

/// What this code reads and writes. Bumped by any grammar change.
pub const FORMAT_VERSION: u32 = 1;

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

/// A level as text, ready to commit.
pub fn write(level: &Level) -> String {
    let lattice = level.lattice();
    let mut out = String::new();
    out.push_str("# A Sisyphus level height field. docs/level-editor.md.\n");
    out.push_str("# heights: <row> <first_k> <value>...   '.' is void.\n");
    out.push_str(&format!("{MAGIC} {FORMAT_VERSION}\n"));
    out.push_str(&format!("rows {}\n", lattice.rows));
    out.push_str(&format!("columns {}\n", lattice.columns));
    out.push_str("heights\n");

    let mut row = None;
    let mut line = String::new();
    for (corner, height) in level.corners().iter().zip(level.heights()) {
        if row != Some(corner.row) {
            if row.is_some() {
                out.push_str(line.trim_end());
                out.push('\n');
            }
            row = Some(corner.row);
            line = format!("{} {}", corner.row, corner.k);
        }
        if *height == VOID {
            line.push_str(" .");
        } else {
            line.push_str(&format!(" {height}"));
        }
    }
    if row.is_some() {
        out.push_str(line.trim_end());
        out.push('\n');
    }
    out
}

/// Read a level back, refusing anything it cannot account for.
pub fn parse(text: &str) -> Result<Level, ParseError> {
    let mut rows: Option<i32> = None;
    let mut columns: Option<i32> = None;
    let mut seen_magic = false;
    let mut in_heights = false;
    let mut values: HashMap<Corner, i16> = HashMap::new();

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

        if in_heights {
            read_height_line(body, line, &mut values)?;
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
            "heights" => in_heights = true,
            other => {
                return Err(err(
                    line,
                    format!("unknown key `{other}`; this format carries rows, columns, heights"),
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
    // builds a lattice with no cells, so it has no corners, so the
    // both-directions check in `build` has nothing to compare and
    // passes: the reader answered a level with no terrain in it and
    // reported success.
    if columns < 1 {
        return Err(err(
            0,
            format!("columns must be at least 1, found {columns}"),
        ));
    }

    build(rows, columns, values)
}

/// Turn the parsed values into a level, checking them against the
/// lattice the header declared.
///
/// BOTH DIRECTIONS. A corner the lattice does not have is a file
/// describing a different shape, and a corner the file omits would
/// silently load as void, which is a real height here and not an
/// absence. Neither is allowed to pass.
fn build(rows: i32, columns: i32, values: HashMap<Corner, i16>) -> Result<Level, ParseError> {
    let lattice = Lattice { rows, columns };
    let corners = lattice.corners();

    if let Some(extra) = values.keys().find(|c| corners.binary_search(c).is_err()) {
        return Err(err(
            0,
            format!(
                "corner (row {}, k {}) is not on a {rows}x{columns} lattice",
                extra.row, extra.k
            ),
        ));
    }
    if let Some(missing) = corners.iter().find(|c| !values.contains_key(c)) {
        return Err(err(
            0,
            format!(
                "corner (row {}, k {}) is missing; every corner must be written, \
                 since void is a value and not an absence",
                missing.row, missing.k
            ),
        ));
    }

    let mut level = Level::new_with_columns(rows, columns);
    for (corner, height) in values {
        level
            .set_height(corner, height)
            .map_err(|e| err(0, e.to_string()))?;
    }
    Ok(level)
}

fn read_height_line(
    body: &str,
    line: usize,
    values: &mut HashMap<Corner, i16>,
) -> Result<(), ParseError> {
    let mut words = body.split_whitespace();
    let row = parse_i32(words.next(), line, "a corner row")?;
    let first_k = parse_i32(words.next(), line, "a first k")?;

    let mut k = first_k;
    for word in words {
        let height = if word == VOID_TOKEN {
            VOID
        } else {
            word.parse::<i16>()
                .map_err(|_| err(line, format!("`{word}` is not a height or `.`")))?
        };
        if values.insert(Corner { row, k }, height).is_some() {
            return Err(err(
                line,
                format!("corner (row {row}, k {k}) written twice"),
            ));
        }
        k += 1;
    }
    if k == first_k {
        return Err(err(line, format!("row {row} has no values")));
    }
    Ok(())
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
