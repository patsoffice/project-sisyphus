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
//! sisyphus-level 3
//! rows 14
//! columns 22
//! respawn
//! 11 16 0
//! 11 4 0
//! cells
//! 0 . . 16384,16384,16384,16384 .,.,16384,16384 .
//! 1 . 16384,16384,16384,16384 . .
//! ```
//!
//! A cells line is `<row> <cell>...`, one cell per column from 0, each
//! either `.` for a cell with no height at all or four words
//! `+$0,+$2,+$4,+$6` with `.` for a void word.
//!
//! A respawn line is `<row> <col> <group>`, one point per line, IN
//! THE ROM'S ORDER. The section is written before the cells because
//! the cells run to the end of the file and a short list reads better
//! above a long one; the reader takes the sections in any order.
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
//! the side-table values - arrive when the oracle has read them, and
//! each addition bumps the version. A reader that quietly skipped
//! what it did not understand would load half a level and say
//! nothing.

use std::collections::HashMap;
use std::fmt;

use crate::decal::{Art, Decal};
use crate::enemy::{Enemy, Kind, Node};
use crate::lattice::{Cell, Lattice};
use crate::level::{Level, Notes, Respawn, VOID};
use crate::pipe::{Anchor, Pipe};

/// What this code reads and writes. Bumped by any grammar change.
///
/// 2 moved the field from one height per shared corner to the ROM's
/// four words per cell. 3 added the respawn section. 4 added the decal
/// section. 5 added the pipe section. 6 took the height off a pipe's
/// anchor, which now rides the terrain under it. 7 added the foot
/// anchor a post stands on. 8 moved an anchor from a cell to the facet
/// it is in the middle of, so the pair names a corner and the same
/// numbers mean a different place. 9 added the enemy and roam
/// sections: the creatures a race spawns and the node networks they
/// walk, which the cartridge keeps outside the level blob entirely.
pub const FORMAT_VERSION: u32 = 9;

const MAGIC: &str = "sisyphus-level";
const VOID_TOKEN: &str = ".";
const CELLS: &str = "cells";
const RESPAWN: &str = "respawn";
const DECAL: &str = "decal";
const PIPE: &str = "pipe";
const ENEMY: &str = "enemy";
const ROAM: &str = "roam";
/// Marks an anchor that sits on the ground rather than over it.
const FOOT: &str = "f";
const LIT: &str = "lit";
const UNLIT: &str = "unlit";

/// Which block of data lines the reader is inside.
///
/// A SECTION HEAD IS A WORD AND A DATA LINE STARTS WITH A NUMBER, so
/// the two never collide and the sections may be given in any order.
/// Before this the reader set a flag at `cells` and treated every
/// later line as a cell row, which made `cells` final: any second
/// section had to precede it or be mis-parsed.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Section {
    None,
    Cells,
    Respawn,
    Decal,
    Pipe,
    Enemy,
    Roam,
}

impl Section {
    /// The section a head opens, or `None` if the word is not one.
    fn of(head: &str) -> Option<(Section, &'static str)> {
        match head {
            CELLS => Some((Section::Cells, CELLS)),
            RESPAWN => Some((Section::Respawn, RESPAWN)),
            DECAL => Some((Section::Decal, DECAL)),
            PIPE => Some((Section::Pipe, PIPE)),
            ENEMY => Some((Section::Enemy, ENEMY)),
            ROAM => Some((Section::Roam, ROAM)),
            _ => None,
        }
    }
}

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
/// The section names a comment block can be kept against, which are
/// the heads this writer emits.
pub const HEAD: &str = "head";

/// Put the block that belongs before `section` into `out`.
///
/// WHAT THE FILE SAID WINS. A level read from a file answers with that
/// file's own heading, and `stock` is what a level built in code gets
/// instead. A block kept as empty is kept as empty: a heading somebody
/// deleted on purpose stays deleted rather than growing back.
fn heading(out: &mut String, level: &Level, section: &str, stock: &str) {
    match level.notes().before(section) {
        Some(kept) => out.push_str(kept),
        None => out.push_str(stock),
    }
}

pub fn write(level: &Level) -> String {
    let lattice = level.lattice();
    let mut out = String::new();
    heading(
        &mut out,
        level,
        HEAD,
        "# A Sisyphus level height field. docs/level-editor.md.\n\
         # cells: <row> <cell>...   a cell is '.' or +$0,+$2,+$4,+$6.\n",
    );
    out.push_str(&format!("{MAGIC} {FORMAT_VERSION}\n"));
    out.push_str(&format!("rows {}\n", lattice.rows));
    out.push_str(&format!("columns {}\n", lattice.columns));

    // OMITTED WHEN EMPTY rather than written as a bare head, so a
    // level with no points reads the same as it did before the
    // section existed. An empty section and a missing one both mean no
    // points, and there is nothing for the reader to tell apart.
    if !level.respawns().is_empty() {
        heading(
            &mut out,
            level,
            RESPAWN,
            "# respawn: <row> <col> <group>, in the ROM's order.\n",
        );
        out.push_str(&format!("{RESPAWN}\n"));
        for point in level.respawns() {
            out.push_str(&format!(
                "{} {} {}\n",
                point.cell.row, point.cell.col, point.group
            ));
        }
    }

    // TWO SECTIONS FOR ONE THING, because a roam network is a graph
    // and the grammar gives a record one line. Putting thirteen nodes
    // on an enemy's line would make the file unreadable at exactly the
    // place a human wants to read it; keying the nodes by enemy index
    // keeps both shapes one-record-per-line and lets the node count on
    // the enemy line check the pairing.
    if !level.enemies().is_empty() {
        heading(
            &mut out,
            level,
            ENEMY,
            "# enemy: <type> <row> <col> <span lo> <span hi> <nodes>.\n\
             # type is the cartridge's: 2 a steel marble, 4 a Muncher.\n\
             # The span is when the creature is triggered, not where.\n",
        );
        out.push_str(&format!("{ENEMY}\n"));
        for enemy in level.enemies() {
            out.push_str(&format!(
                "{} {} {} {} {} {}\n",
                enemy.kind.number(),
                enemy.cell.row,
                enemy.cell.col,
                enemy.span_lo,
                enemy.span_hi,
                enemy.nodes.len(),
            ));
        }

        heading(
            &mut out,
            level,
            ROAM,
            "# roam: <enemy> <node> <row> <col> <exit>...\n\
             # Node 0 is where the creature appears. The exits index\n\
             # this enemy's own nodes: four for a steel marble, which\n\
             # chooses, one for a Muncher, which patrols a fixed walk.\n",
        );
        out.push_str(&format!("{ROAM}\n"));
        for (e, enemy) in level.enemies().iter().enumerate() {
            for (n, node) in enemy.nodes.iter().enumerate() {
                out.push_str(&format!("{e} {n} {} {}", node.cell.row, node.cell.col));
                for exit in &node.exits {
                    out.push_str(&format!(" {exit}"));
                }
                out.push('\n');
            }
        }
    }

    if !level.decals().is_empty() {
        heading(
            &mut out,
            level,
            DECAL,
            "# decal: <row> <col> <wide> <tall> <turns> lit|unlit <art>,\n\
             # bottom of the stack first. Sizes are in cells.\n",
        );
        out.push_str(&format!("{DECAL}\n"));
        for decal in level.decals() {
            let (wide, tall) = decal.span();
            out.push_str(&format!(
                "{} {} {wide} {tall} {} {} {}\n",
                decal.origin().row,
                decal.origin().col,
                decal.turns(),
                if decal.is_lit() { LIT } else { UNLIT },
                decal.source(),
            ));
        }
    }

    if !level.pipes().is_empty() {
        heading(
            &mut out,
            level,
            PIPE,
            "# pipe: <row>,<k> ..., one run a line. A run bends at each\n\
             # anchor, and two runs sharing one join there. A pair names\n\
             # the FACET an anchor stands in the middle of, which is the\n\
             # diamond a render draws, not the height cell: the two sit\n\
             # half a cell apart. A rail rides a little over the terrain,\n\
             # so no height is written here. A pair ending in f is a\n\
             # foot: it sits on the ground, so the leg into it from the\n\
             # same facet draws the post a fence stands on.\n",
        );
        out.push_str(&format!("{PIPE}\n"));
        for pipe in level.pipes() {
            let run: Vec<String> = pipe
                .anchors()
                .iter()
                .map(|a| {
                    let foot = if a.foot { FOOT } else { "" };
                    format!("{},{}{foot}", a.facet.row, a.facet.k)
                })
                .collect();
            out.push_str(&run.join(" "));
            out.push('\n');
        }
    }

    heading(&mut out, level, CELLS, "");
    out.push_str(&format!("{CELLS}\n"));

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
///
/// REFUSES A DECAL rather than dropping one, because a level that
/// quietly loads without its paint renders as a level that never had
/// any, and the difference only shows up as a stamp count that moved.
/// Callers that can reach the art use `parse_with_art`.
pub fn parse(text: &str) -> Result<Level, ParseError> {
    parse_with_art(text, |source| {
        Err(format!(
            "this level paints `{source}` on its surface, and it was \
             read by a caller with no way to load art"
        ))
    })
}

/// Read a level back, asking `art` for each decal's art by the name
/// the file gives it.
///
/// The loader is the caller's because `core` reads no files and holds
/// no decoder: what a source name means, and whether it is a path, a
/// key or something else, belongs to whoever wrote it down.
pub fn parse_with_art(
    text: &str,
    mut art: impl FnMut(&str) -> Result<Art, String>,
) -> Result<Level, ParseError> {
    let art = &mut art;
    let mut decals: Vec<Decal> = Vec::new();
    let mut pipes: Vec<Pipe> = Vec::new();
    let mut rows: Option<i32> = None;
    let mut columns: Option<i32> = None;
    let mut seen_magic = false;
    let mut section = Section::None;
    let mut opened: Vec<&str> = Vec::new();
    // THE PROSE, SO WRITING THE FILE BACK DOES NOT EAT IT. Comment
    // lines pile up here and are handed to whichever head they turn
    // out to precede; a data line throws them away, which is the one
    // place a comment is not kept and the reason the writer never
    // puts one there.
    let mut notes = Notes::default();
    let mut pending = String::new();
    let mut values: HashMap<Cell, [i16; 4]> = HashMap::new();
    let mut respawns: Vec<Respawn> = Vec::new();
    // GATHERED SEPARATELY AND JOINED AT THE END, because the sections
    // may be given in any order: a roam line can name an enemy whose
    // own line has not been read yet.
    let mut enemy_rows: Vec<EnemyRow> = Vec::new();
    let mut roam_rows: Vec<RoamRow> = Vec::new();

    for (i, raw) in text.lines().enumerate() {
        let line = i + 1;
        let body = raw.split('#').next().unwrap_or("").trim();
        if body.is_empty() {
            if raw.contains('#') {
                pending.push_str(raw);
                pending.push('\n');
            }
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
            // WHAT STOOD ABOVE THE MAGIC LINE IS THE FILE'S OWN
            // HEADING, kept even when it is nothing: a file whose
            // heading was deleted on purpose should not grow a stock
            // one back on the next save.
            notes.set_before(HEAD, std::mem::take(&mut pending));
            seen_magic = true;
            continue;
        }

        // A SECTION HEAD FIRST, so a section can follow a section. A
        // REPEAT IS AN ERROR for the reason a repeated key is: two
        // `cells` blocks would merge, and the cell-written-twice check
        // would report the collision at a line that looks fine.
        if let Some((opens, name)) = Section::of(head) {
            if opened.contains(&name) {
                return Err(err(line, format!("`{head}` is given twice")));
            }
            notes.set_before(name, std::mem::take(&mut pending));
            opened.push(name);
            section = opens;
            continue;
        }

        // A COMMENT ABOVE A DATA LINE IS NOT KEPT, and must not drift
        // down to the next head: a note between two rails would come
        // back above `cells`, which is worse than losing it. The data
        // lines are rebuilt from the model, so there is nothing for
        // such a comment to be anchored to.
        pending.clear();

        match section {
            Section::Cells => {
                read_cell_line(body, line, &mut values)?;
                continue;
            }
            Section::Respawn => {
                respawns.push(read_respawn_line(body, line)?);
                continue;
            }
            Section::Decal => {
                decals.push(read_decal_line(body, line, art)?);
                continue;
            }
            Section::Pipe => {
                pipes.push(read_pipe_line(body, line)?);
                continue;
            }
            Section::Enemy => {
                enemy_rows.push(read_enemy_line(body, line)?);
                continue;
            }
            Section::Roam => {
                roam_rows.push(read_roam_line(body, line)?);
                continue;
            }
            Section::None => {}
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
            other => {
                return Err(err(
                    line,
                    format!(
                        "unknown key `{other}`; this format carries rows, columns, \
                         and the {RESPAWN}, {DECAL}, {PIPE}, {ENEMY}, {ROAM} and \
                         {CELLS} sections"
                    ),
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

    let sections = Sections {
        respawns,
        decals,
        pipes,
        enemies: join_enemies(enemy_rows, roam_rows)?,
    };
    build(rows, columns, values, sections, notes)
}

/// Everything the reader gathers that is not a cell.
///
/// ONE PARAMETER RATHER THAN FOUR, and the grouping is the honest one:
/// these are exactly the lists the reader accumulates as it walks the
/// sections, and `build` adds every one of them to the level after the
/// cells are in. Passing them separately said they were unrelated.
struct Sections {
    respawns: Vec<Respawn>,
    decals: Vec<Decal>,
    pipes: Vec<Pipe>,
    enemies: Vec<Enemy>,
}

/// Turn the parsed cells into a level, checking them against the
/// lattice the header declared.
///
/// BOTH DIRECTIONS. A cell the lattice does not have is a file
/// describing a different shape, and a cell the file omits would
/// silently load as void, which is a real height here and not an
/// absence. Neither is allowed to pass.
fn build(
    rows: i32,
    columns: i32,
    values: HashMap<Cell, [i16; 4]>,
    sections: Sections,
    notes: Notes,
) -> Result<Level, ParseError> {
    let Sections {
        respawns,
        decals,
        pipes,
        enemies,
    } = sections;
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
    // ADDED AFTER THE CELLS, and the order is not cosmetic: a point
    // off the lattice is refused here, and the refusal has to be the
    // lattice's answer rather than the section's position in the file.
    for point in respawns {
        level.add_respawn(point).map_err(|e| {
            err(
                0,
                format!(
                    "respawn point (row {}, col {}): {e}",
                    point.cell.row, point.cell.col
                ),
            )
        })?;
    }
    // A DECAL'S ORIGIN IS NOT CHECKED AGAINST THE LATTICE, and that is
    // deliberate rather than an omission. Paint that runs off the edge
    // of a course is paint on nothing: the rays there hit no surface
    // and the art never appears. A respawn point off the lattice is a
    // level that cannot be played; a decal off it is one that draws
    // what it drew before.
    for decal in decals {
        level.add_decal(decal);
    }
    // AFTER THE CELLS, and the order is not cosmetic: a rail takes its
    // height from the terrain under it, so adding one before the cells
    // were set would read every anchor as void and refuse the file.
    //
    // A PIPE'S ANCHORS ARE CHECKED, where a decal's origin is not. The
    // difference is that an anchor is a POINT and a decal is an AREA:
    // paint that runs off the course falls on nothing and draws
    // nothing, but an anchor over void has no terrain to take a height
    // from at all.
    for pipe in pipes {
        level.add_pipe(pipe).map_err(|e| err(0, e))?;
    }
    // AFTER THE CELLS FOR THE SAME REASON a respawn point is: every
    // node has to name a cell the lattice has. Unlike a rail it takes
    // no height from the terrain, since a creature's node is a tile
    // and the creature rides whatever is under it.
    for enemy in enemies {
        let (row, col) = (enemy.cell.row, enemy.cell.col);
        let number = enemy.kind.number();
        level.add_enemy(enemy).map_err(|e| {
            err(
                0,
                format!("type {number} enemy at (row {row}, col {col}): {e}"),
            )
        })?;
    }
    level.set_notes(notes);
    Ok(level)
}

/// `<row>,<k>[f] ...`, one run of pipe.
///
/// A RUN A LINE, AND A PAIR A WORD, which is the same shape the cells
/// section already uses: a line is one thing, and the comma groups
/// what belongs to one anchor. Two loose numbers a space apart would
/// read the same to a parser and tell a person nothing about where one
/// anchor ends.
///
/// A PAIR IS A FACET, NOT A CELL, and the pair looks identical either
/// way: the same two numbers name a corner of the lattice and the
/// diamond that corner indexes, half a cell from the cell of the same
/// name. That is the whole reason the version went to 8 rather than
/// this being read leniently. A file written against 7 parses here
/// perfectly and draws its fences in the wrong place.
///
/// NO HEIGHT, because a rail takes it from the field it is fastened
/// to. See `pipe.rs`: a height written down here would be right when
/// it was typed and silently wrong the next time the terrain moved.
///
/// A TRAILING `f` IS THE ONE THING AN ANCHOR CARRIES BESIDES ITS
/// FACET. It marks a foot, which sits on the ground rather than over
/// it, so the leg from a facet's foot to its ordinary anchor is the
/// post the fence stands on. A letter rather than a field of its own
/// because the alternative is a column of `0`s and `1`s down every
/// run, read by eye against a header that is not on the line.
fn read_pipe_line(body: &str, line: usize) -> Result<Pipe, ParseError> {
    let mut anchors = Vec::new();
    for word in body.split_whitespace() {
        let (pair, foot) = match word.strip_suffix(FOOT) {
            Some(pair) => (pair, true),
            None => (word, false),
        };
        let mut parts = pair.split(',');
        let mut next = |what: &str| -> Result<i32, ParseError> {
            match parts.next() {
                Some(t) => t.trim().parse::<i32>().map_err(|_| {
                    err(
                        line,
                        format!("expected {what} in anchor `{word}`, found `{t}`"),
                    )
                }),
                None => Err(err(line, format!("anchor `{word}` is missing {what}"))),
            }
        };
        let row = next("a row")?;
        let k = next("a facet column")?;
        if parts.next().is_some() {
            return Err(err(
                line,
                format!("anchor `{word}` carries more than a row and a column"),
            ));
        }
        anchors.push(if foot {
            Anchor::foot(row, k)
        } else {
            Anchor::at(row, k)
        });
    }
    Pipe::new(anchors).map_err(|e| err(line, e))
}

/// `<row> <col> <span x> <span y> <turns> <lit|unlit> <source>`, one
/// decal. The source is the rest of the line, so it may hold spaces.
fn read_decal_line(
    body: &str,
    line: usize,
    art: &mut impl FnMut(&str) -> Result<Art, String>,
) -> Result<Decal, ParseError> {
    let mut words = body.split_whitespace();
    let row = parse_i32(words.next(), line, "a decal row")?;
    let col = parse_i32(words.next(), line, "a decal column")?;
    let wide = parse_u32(words.next(), line, "a decal width in cells")?;
    let tall = parse_u32(words.next(), line, "a decal height in cells")?;
    let turns = parse_u32(words.next(), line, "a decal's quarter turns")?;
    if turns > 3 {
        return Err(err(
            line,
            format!("a decal turns 0 to 3 quarters, not {turns}"),
        ));
    }
    let lit = match words.next() {
        Some(w) if w == LIT => true,
        Some(w) if w == UNLIT => false,
        Some(other) => {
            return Err(err(
                line,
                format!("expected `{LIT}` or `{UNLIT}`, found `{other}`"),
            ));
        }
        None => return Err(err(line, format!("expected `{LIT}` or `{UNLIT}`"))),
    };

    // THE REST OF THE LINE, not the next word. A name with a space in
    // it is ordinary on every platform this runs on, and splitting at
    // one would read half a file name and then refuse the other half
    // as an unknown key, pointing at a line that looks correct.
    let rest = words.collect::<Vec<_>>().join(" ");
    if rest.is_empty() {
        return Err(err(line, "a decal names no art"));
    }

    let art = art(&rest).map_err(|e| err(line, format!("art `{rest}`: {e}")))?;
    let decal = Decal::new(&rest, art, Cell { row, col }, (wide, tall))
        .map_err(|e| err(line, e))?
        .turned(turns as u8);
    Ok(if lit { decal } else { decal.unlit() })
}

/// One `enemy` line, before it is paired with its nodes.
struct EnemyRow {
    line: usize,
    kind: Kind,
    cell: Cell,
    span_lo: u8,
    span_hi: u8,
    nodes: usize,
}

/// One `roam` line, before it is filed under its enemy.
struct RoamRow {
    line: usize,
    enemy: usize,
    node: usize,
    cell: Cell,
    exits: Vec<u8>,
}

/// `<type> <row> <col> <span lo> <span hi> <nodes>`, one creature.
fn read_enemy_line(body: &str, line: usize) -> Result<EnemyRow, ParseError> {
    let mut words = body.split_whitespace();
    let number = parse_u32(words.next(), line, "an enemy type")?;
    let number = u8::try_from(number).ok().unwrap_or(0);
    // THE TYPE IS THE CARTRIDGE'S and only two of them spawn a creature
    // that roams. A file naming another number is describing a table
    // row this format has not read, which is refused rather than
    // carried as an opaque byte: carrying it would mean writing back a
    // network whose stride nothing here knows.
    let kind = Kind::from_number(number).ok_or_else(|| {
        err(
            line,
            format!("enemy type {number} is not one this carries; 2 and 4 are"),
        )
    })?;
    let row = parse_i32(words.next(), line, "an enemy row")?;
    let col = parse_i32(words.next(), line, "an enemy column")?;
    let span_lo = parse_byte(words.next(), line, "a trigger span start")?;
    let span_hi = parse_byte(words.next(), line, "a trigger span end")?;
    let nodes = parse_u32(words.next(), line, "a node count")? as usize;
    if let Some(extra) = words.next() {
        return Err(err(
            line,
            format!(
                "`{extra}` is extra; an {ENEMY} line is \
                 `<type> <row> <col> <span lo> <span hi> <nodes>`"
            ),
        ));
    }
    Ok(EnemyRow {
        line,
        kind,
        cell: Cell { row, col },
        span_lo,
        span_hi,
        nodes,
    })
}

/// `<enemy> <node> <row> <col> <exit>...`, one roam node.
fn read_roam_line(body: &str, line: usize) -> Result<RoamRow, ParseError> {
    let mut words = body.split_whitespace();
    let enemy = parse_u32(words.next(), line, "an enemy index")? as usize;
    let node = parse_u32(words.next(), line, "a node index")? as usize;
    let row = parse_i32(words.next(), line, "a node row")?;
    let col = parse_i32(words.next(), line, "a node column")?;
    // THE EXIT COUNT IS NOT CHECKED HERE because it depends on the
    // enemy's type, which is on a line this one has not seen. The join
    // below is where a Muncher carrying four exits is caught.
    let mut exits = Vec::new();
    for word in words {
        exits.push(
            word.parse::<u8>()
                .map_err(|_| err(line, format!("`{word}` is not an exit index")))?,
        );
    }
    if exits.is_empty() {
        return Err(err(
            line,
            format!("a {ROAM} line needs at least one exit index"),
        ));
    }
    Ok(RoamRow {
        line,
        enemy,
        node,
        cell: Cell { row, col },
        exits,
    })
}

/// A byte-valued field, refused rather than truncated when it is too
/// big: see `read_respawn_line` for why.
fn parse_byte(word: Option<&str>, line: usize, what: &str) -> Result<u8, ParseError> {
    let value = parse_u32(word, line, what)?;
    u8::try_from(value).map_err(|_| err(line, format!("{what} of {value} does not fit in a byte")))
}

/// Pair each `enemy` line with the `roam` lines that name it.
///
/// EVERY REFUSAL HERE CAN FIRE, and each one names a real way to get
/// this wrong by hand: a roam line naming an enemy that is not there,
/// two lines claiming one node, a node index past the count its enemy
/// declared, a count that does not match the nodes supplied, and a
/// Muncher given a steel marble's four exits.
fn join_enemies(enemies: Vec<EnemyRow>, nodes: Vec<RoamRow>) -> Result<Vec<Enemy>, ParseError> {
    let mut slots: Vec<Vec<Option<RoamRow>>> = enemies
        .iter()
        .map(|e| (0..e.nodes).map(|_| None).collect())
        .collect();

    for row in nodes {
        let Some(slot) = slots.get_mut(row.enemy) else {
            return Err(err(
                row.line,
                format!(
                    "{ROAM} names enemy {} but the file has {}",
                    row.enemy,
                    enemies.len()
                ),
            ));
        };
        let count = slot.len();
        let Some(cell) = slot.get_mut(row.node) else {
            return Err(err(
                row.line,
                format!(
                    "node {} is past enemy {}'s {count} node(s)",
                    row.node, row.enemy
                ),
            ));
        };
        if let Some(first) = cell {
            return Err(err(
                row.line,
                format!(
                    "enemy {} node {} is already given on line {}",
                    row.enemy, row.node, first.line
                ),
            ));
        }
        *cell = Some(row);
    }

    let mut out = Vec::new();
    for (e, row) in enemies.into_iter().enumerate() {
        let mut got = Vec::new();
        for (n, slot) in std::mem::take(&mut slots[e]).into_iter().enumerate() {
            let Some(node) = slot else {
                return Err(err(
                    row.line,
                    format!(
                        "enemy {e} declares {} node(s) but node {n} is missing",
                        row.nodes
                    ),
                ));
            };
            got.push(Node {
                cell: node.cell,
                exits: node.exits,
            });
        }
        let enemy = Enemy {
            kind: row.kind,
            cell: row.cell,
            span_lo: row.span_lo,
            span_hi: row.span_hi,
            nodes: got,
        };
        enemy.check().map_err(|e2| err(row.line, e2.to_string()))?;
        out.push(enemy);
    }
    Ok(out)
}

/// `<row> <col> <group>`, one respawn point.
fn read_respawn_line(body: &str, line: usize) -> Result<Respawn, ParseError> {
    let mut words = body.split_whitespace();
    let row = parse_i32(words.next(), line, "a respawn row")?;
    let col = parse_i32(words.next(), line, "a respawn column")?;
    let group = parse_u32(words.next(), line, "a respawn group")?;
    // THE GROUP IS A BYTE in the cartridge, so a file naming 256 is
    // describing something the record cannot hold. Refused rather than
    // truncated, which would load a different level than the file says.
    let group = u8::try_from(group)
        .map_err(|_| err(line, format!("group {group} does not fit in a byte")))?;
    if let Some(extra) = words.next() {
        return Err(err(
            line,
            format!("`{extra}` is extra; a respawn line is `<row> <col> <group>`"),
        ));
    }
    Ok(Respawn {
        cell: Cell { row, col },
        group,
    })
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
