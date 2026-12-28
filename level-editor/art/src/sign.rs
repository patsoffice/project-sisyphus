//! Drawing the signs a level paints on itself.
//!
//! AS CODE, NOT AS A COMMITTED PICTURE NOBODY CAN EDIT. A PNG in the
//! tree is a dead end: nothing says what pen a stroke is, nothing says
//! why the word sits where it does, and the next change to it is a
//! paint program and a guess. The picture is still committed, because
//! the level reads a file, but it is this module's output and a test
//! holds the two together.
//!
//! NOT ATARI'S LETTERFORMS. Theirs were drawn by hand straight into
//! the tile bitmaps, already sheared, so there is nothing to copy even
//! if copying were wanted: a shape that was fitted by eye to one
//! projection is not a glyph. These are ours, cut to the same box.

use level_editor_core::decal::Art;

/// Art pixels to a cell, each way. A cell draws as a diamond 16 across
/// and 8 tall, which is 64 pixels, and an 8 by 8 patch has 64 in it,
/// so this is one art pixel on one screen pixel.
pub const SCALE: u32 = 8;

/// The plaque's dark edge.
pub const BORDER: [u8; 4] = [24, 24, 24, 255];
/// The plaque's face, behind the lettering.
pub const FACE: [u8; 4] = [135, 135, 135, 255];

/// The lettering.
///
/// A PEN OF ITS OWN, and not an arbitrary dark. The hardware cycles
/// this one and sets it to the winning marble's color at the end of a
/// race, so it has to survive the palette pass as a single reserved
/// entry rather than being folded into whatever dark is nearest. That
/// is also why a sign is laid `unlit`: a shaded pen is a different
/// color on every facet, and there would be nothing left to reserve.
///
/// Atari's own band says the same thing from the other side. The
/// letters there measure 33 and the box edge 24, two darks nobody
/// would spend two entries on unless one of them was going to move.
pub const LETTER: [u8; 4] = [33, 33, 33, 255];

const GLYPH_W: u32 = 9;
const GLYPH_H: u32 = 14;
const GAP: u32 = 2;

/// One glyph's rows, top to bottom, `#` where the pen goes.
///
/// Two pixel strokes, because one pixel does not survive the
/// projection: a cell is 8 pixels tall on screen, so a stroke running
/// across the short axis is already down to a couple of pixels before
/// anything is sampled.
fn glyph(ch: char, row: u32) -> &'static str {
    let last = GLYPH_H - 1;
    match ch {
        'O' => {
            if row == 0 || row == last {
                ".#######."
            } else {
                "##.....##"
            }
        }
        'G' => {
            if row == 0 || row == last {
                ".#######."
            } else if row == 1 || row >= GLYPH_H - 7 {
                "##.....##"
            } else if row == GLYPH_H - 8 {
                "##...####"
            } else {
                "##......."
            }
        }
        'A' => {
            if row == 0 {
                ".#######."
            } else if row == GLYPH_H / 2 {
                "#########"
            } else {
                "##.....##"
            }
        }
        'L' => {
            if row == last {
                "#########"
            } else {
                "##......."
            }
        }
        _ => ".........",
    }
}

/// Whether this module can set a word.
pub fn can_set(word: &str) -> bool {
    word.chars().all(|c| "GOAL".contains(c))
}

/// A bordered plaque `cells` across and down, with `word` centered.
///
/// CENTERED ON THE BOX, which puts the lettering across all three
/// rows of the goal sign. Atari's artist kept it inside two of the
/// three, which is what hand drawing into tiles rewards and what a
/// renderer has no reason to copy.
pub fn plaque(word: &str, cells: (u32, u32)) -> Result<Art, String> {
    if !can_set(word) {
        return Err(format!("`{word}` uses letters this does not cut"));
    }
    let n = word.chars().count() as u32;
    if n == 0 {
        return Err("a plaque with no word on it".into());
    }
    let (w, h) = (cells.0 * SCALE, cells.1 * SCALE);
    let run = n * GLYPH_W + (n - 1) * GAP;
    if run + 4 > w || GLYPH_H + 4 > h {
        return Err(format!(
            "`{word}` needs {}x{} pixels and the plaque is {w}x{h}",
            run + 4,
            GLYPH_H + 4
        ));
    }

    let mut px = vec![0u8; (w * h * 4) as usize];
    let mut put = |x: u32, y: u32, c: [u8; 4]| {
        if x < w && y < h {
            let at = ((y * w + x) * 4) as usize;
            px[at..at + 4].copy_from_slice(&c);
        }
    };
    for y in 0..h {
        for x in 0..w {
            let edge = x < 2 || x + 2 >= w || y < 2 || y + 2 >= h;
            put(x, y, if edge { BORDER } else { FACE });
        }
    }

    let left = (w - run) / 2;
    let top = (h - GLYPH_H) / 2;
    for (i, ch) in word.chars().enumerate() {
        let x0 = left + i as u32 * (GLYPH_W + GAP);
        for row in 0..GLYPH_H {
            for (x, c) in glyph(ch, row).chars().enumerate() {
                if c == '#' {
                    put(x0 + x as u32, top + row, LETTER);
                }
            }
        }
    }
    Art::new(w, h, px)
}

/// The GOAL sign the practice race paints on its finish strip.
pub fn goal() -> Art {
    plaque("GOAL", (8, 3)).expect("GOAL fits an eight by three plaque")
}
