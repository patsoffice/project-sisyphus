//! A blank decal and the grid to draw it against.
//!
//! WHAT A DECAL'S ART IS LAID OUT ON IS FACETS, not the square grid
//! its pixels sit in. A decal covers a box of world space `wide` by
//! `tall` units, and every unit square of world space between the
//! integer lines is exactly one facet: its four corners are the four
//! cells around it. So a span of 8 by 3 covers 24 facets, one to a
//! grid square, and a template that rules those lines is showing the
//! artist the same squares the editor's readout names.
//!
//! The grid cannot be drawn into the art itself. Every pixel of a
//! decal paints, so a guide line left in would paint too: it goes in a
//! second image of the same shape, to lay over the first and throw
//! away.

use level_editor_core::decal::Art;

/// Pixels to a facet in finished decal art: what `plaque` uses and
/// what `art/goal.png` was cut at.
///
/// Eight is the ARCADE's figure rather than ours. A cell is 16 pixels
/// across and 8 down on screen, so art finer than this is thrown away
/// on the first render.
pub const SCALE: u32 = 8;

/// Pixels to a facet in a template meant to be drawn in.
///
/// Eight times `SCALE`, because a template is not the art: nothing can
/// be drawn by hand at eight pixels to a facet, and `downsample` is
/// what brings a drawing back down to it. Working large and reducing
/// also leaves the decision of which pen won a block to one place
/// that can be read, rather than to the artist's zoom.
pub const DRAFT: u32 = SCALE * 8;

/// The lines, and the lettering on them.
const RULE: [u8; 4] = [0, 180, 180, 255];
/// The box's near corner, where the origin cell is.
const ORIGIN: [u8; 4] = [255, 0, 255, 255];

/// A 3x5 digit, `#` where the pen goes. Comma is `,`.
///
/// Small on purpose: a facet is a handful of pixels across even on a
/// roomy template, and a label that does not fit inside its own square
/// is a label on the wrong square.
fn figure(ch: char) -> [&'static str; 5] {
    match ch {
        '0' => ["###", "#.#", "#.#", "#.#", "###"],
        '1' => [".#.", "##.", ".#.", ".#.", "###"],
        '2' => ["###", "..#", "###", "#..", "###"],
        '3' => ["###", "..#", "###", "..#", "###"],
        '4' => ["#.#", "#.#", "###", "..#", "..#"],
        '5' => ["###", "#..", "###", "..#", "###"],
        '6' => ["###", "#..", "###", "#.#", "###"],
        '7' => ["###", "..#", "..#", "..#", "..#"],
        '8' => ["###", "#.#", "###", "#.#", "###"],
        '9' => ["###", "#.#", "###", "..#", "###"],
        ',' => ["...", "...", "...", ".#.", "#.."],
        '-' => ["...", "...", "###", "...", "..."],
        _ => ["...", "...", "...", "...", "..."],
    }
}

/// A blank decal: `cells` facets across and down, every pixel clear.
///
/// `pixels` is how many pixels one facet gets. A decal's art is
/// stretched over its box however big it is, so this picks detail, not
/// size on the course.
pub fn canvas(cells: (u32, u32), pixels: u32) -> Result<Art, String> {
    let (w, h) = size(cells, pixels)?;
    Art::new(w, h, vec![0; (w * h * 4) as usize])
}

/// The facet grid for a decal of this span.
///
/// Clear but for the lines and their labels, so it goes over the art
/// as its own layer and comes off again.
///
/// A SQUARE IS NUMBERED FROM THE DECAL, NOT FROM THE COURSE. One piece
/// of art is laid on every level at whatever cell that level puts it,
/// so the facet a given square lands on is different each time and
/// cannot be written here. What does hold is the square's place inside
/// the decal, counted from the origin corner, and that is what names a
/// spot in a conversation about the drawing.
pub fn guide(cells: (u32, u32), pixels: u32) -> Result<Art, String> {
    let (w, h) = size(cells, pixels)?;
    let mut px = vec![0u8; (w * h * 4) as usize];
    let mut put = |x: u32, y: u32, pen: [u8; 4]| {
        if x < w && y < h {
            let at = ((y * w + x) * 4) as usize;
            px[at..at + 4].copy_from_slice(&pen);
        }
    };

    // EVERYTHING SCALES WITH THE FACET. A guide is read at whatever
    // size it was asked for, and a rule a pixel wide under lettering
    // five pixels tall is unreadable on the template a hand drawing
    // actually wants. Both follow `pixels` so the guide looks the same
    // at every scale.
    let thick = (pixels / 32).max(1);
    let text = (pixels / 16).max(1);

    // The lines, one to a facet boundary and one closing each far
    // edge, so a span's last facet is boxed like the rest.
    for i in 0..=cells.0 {
        for t in 0..thick {
            let x = (i * pixels + t).min(w - 1);
            for y in 0..h {
                put(x, y, RULE);
            }
        }
    }
    for j in 0..=cells.1 {
        for t in 0..thick {
            let y = (j * pixels + t).min(h - 1);
            for x in 0..w {
                put(x, y, RULE);
            }
        }
    }

    // WHICH CORNER THE ORIGIN IS. The art's bottom row sits at the
    // origin cell and world +y runs UP the art, so the near corner is
    // the bottom left in the file and the top left on screen. An
    // artist who has it upside down draws a sign that reads backwards
    // and only finds out on the course.
    let arm = (pixels / 2).max(1);
    for i in 0..arm {
        for t in 0..thick * 2 {
            put(i, h - 1 - t.min(h - 1), ORIGIN);
            put(t.min(w - 1), h - 1 - i.min(h - 1), ORIGIN);
        }
    }

    // TWO LINES, BECAUSE ONE DOES NOT FIT. A label that runs past its
    // own rule is a label on the square next door, which is the one
    // mistake this whole image exists to prevent. Across goes above
    // up, and the lettering shrinks until both lines fit inside a
    // facet rather than the facet growing to hold them.
    let labels: Vec<(u32, u32, String, String)> = (0..cells.1)
        .flat_map(|j| (0..cells.0).map(move |i| (i, j)))
        .map(|(i, j)| (i, j, i.to_string(), j.to_string()))
        .collect();
    let widest = labels
        .iter()
        .map(|(_, _, r, k)| r.len().max(k.len()) as u32)
        .max()
        .unwrap_or(1);
    let room = pixels.saturating_sub(2 * thick);
    let text = text.min(room / (4 * widest)).min(room / 12).max(1);

    for (i, j, row, k) in &labels {
        let mut draw = |line: &str, top: u32| {
            let mut pen_x = i * pixels + thick + text;
            for ch in line.chars() {
                for (r, bits) in figure(ch).iter().enumerate() {
                    for (c, got) in bits.chars().enumerate() {
                        if got != '#' {
                            continue;
                        }
                        for dy in 0..text {
                            for dx in 0..text {
                                put(
                                    pen_x + c as u32 * text + dx,
                                    top + r as u32 * text + dy,
                                    RULE,
                                );
                            }
                        }
                    }
                }
                pen_x += 4 * text;
            }
        };
        // The square's bottom left, clear of the rule, counted down
        // from the top the way art space runs.
        let foot = (cells.1 - j) * pixels - thick;
        draw(row, foot - 12 * text);
        draw(k, foot - 6 * text);
    }

    Art::new(w, h, px)
}

/// Bring a drawing down to `pixels` to a facet, over `cells` facets.
///
/// THE COMMONEST PEN IN A BLOCK WINS, not the average of them. A mean
/// invents a pen that is in neither the drawing nor the arcade's
/// palette, and every invented pen is a stamp the decomposer has to
/// carry: `Art::at` samples nearest neighbor for exactly this reason,
/// and an averaging reduction would put back along every edge what
/// that was avoiding. A tie goes to the pen nearest the block's middle,
/// which is what an artist aiming at a facet drew.
///
/// Clear pixels count as a pen of their own, so a drawing that leaves
/// the ground showing keeps doing so: making them lose every tie would
/// close up the gaps a sign is drawn around.
pub fn downsample(art: &Art, cells: (u32, u32), pixels: u32) -> Result<Art, String> {
    let (w, h) = size(cells, pixels)?;
    if art.width() < w || art.height() < h {
        return Err(format!(
            "art is {}x{}, which is smaller than the {w}x{h} asked for",
            art.width(),
            art.height()
        ));
    }
    let src = art.pixels();
    let mut out = vec![0u8; (w * h * 4) as usize];
    for y in 0..h {
        for x in 0..w {
            // The block of the drawing this pixel stands for. Counted
            // from the edges rather than by a fixed step, so a size
            // that does not divide evenly still covers every pixel.
            // The `max` keeps a block from coming out empty, which
            // would leave the pixel clear with no pen having lost.
            // AGAINST x0, NOT x: the first version compared the far
            // edge of a source block against an OUTPUT coordinate,
            // which is a different space and happened to be harmless
            // only because refusing an enlargement already made x1
            // exceed x0 on its own.
            let x0 = (x * art.width() / w) as usize;
            let x1 = (((x + 1) * art.width()).div_ceil(w) as usize).max(x0 + 1);
            let y0 = (y * art.height() / h) as usize;
            let y1 = (((y + 1) * art.height()).div_ceil(h) as usize).max(y0 + 1);
            let (mx, my) = ((x0 + x1) / 2, (y0 + y1) / 2);

            let mut seen: Vec<([u8; 4], u32, u32)> = Vec::new();
            for sy in y0..y1.min(art.height() as usize) {
                for sx in x0..x1.min(art.width() as usize) {
                    let at = (sy * art.width() as usize + sx) * 4;
                    let pen = [src[at], src[at + 1], src[at + 2], src[at + 3]];
                    let near = mx.abs_diff(sx) + my.abs_diff(sy);
                    match seen.iter_mut().find(|(p, _, _)| *p == pen) {
                        Some((_, n, close)) => {
                            *n += 1;
                            *close = (*close).min(near as u32);
                        }
                        None => seen.push((pen, 1, near as u32)),
                    }
                }
            }
            let won = seen
                .into_iter()
                .max_by_key(|&(_, n, close)| (n, std::cmp::Reverse(close)))
                .map(|(pen, _, _)| pen)
                .unwrap_or([0; 4]);
            let at = ((y * w + x) * 4) as usize;
            out[at..at + 4].copy_from_slice(&won);
        }
    }
    Art::new(w, h, out)
}

fn size(cells: (u32, u32), pixels: u32) -> Result<(u32, u32), String> {
    if cells.0 == 0 || cells.1 == 0 {
        return Err(format!(
            "a decal spanning {}x{} cells covers no surface",
            cells.0, cells.1
        ));
    }
    if pixels == 0 {
        return Err("a template needs at least one pixel to a facet".into());
    }
    Ok((cells.0 * pixels, cells.1 * pixels))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_blank_template_paints_nothing() {
        // Every pixel clear, or the first thing an artist does is
        // erase a background that was never theirs.
        let art = canvas((8, 3), SCALE).unwrap();
        assert_eq!((art.width(), art.height()), (64, 24));
        assert!(
            art.pixels().iter().all(|&b| b == 0),
            "the canvas is not clear"
        );
    }

    #[test]
    fn a_guide_rules_every_facet_boundary() {
        // One line a boundary and one closing each far edge: a span of
        // 4 has 5 lines across it. Counting the interior ones only
        // leaves the last facet open on two sides, which reads as a
        // facet half again as wide.
        let art = guide((4, 2), 16).unwrap();
        let (w, h) = (art.width(), art.height());
        assert_eq!((w, h), (64, 32));
        let ruled = |x: u32| {
            (0..h).all(|y| {
                let at = ((y * w + x) * 4) as usize;
                art.pixels()[at + 3] != 0
            })
        };
        for i in 0..=4u32 {
            let x = (i * 16).min(w - 1);
            assert!(ruled(x), "no rule down x {x}");
        }
        assert!(!ruled(8), "a rule through the middle of a facet");
    }

    /// A drawing `w` by `h` with `fill` everywhere, to paint into.
    fn drawn(w: u32, h: u32, fill: [u8; 4]) -> Vec<u8> {
        fill.iter()
            .copied()
            .cycle()
            .take((w * h * 4) as usize)
            .collect()
    }

    #[test]
    fn a_reduction_keeps_the_pens_it_was_given() {
        // THE WHOLE POINT. Averaging two pens makes a third that is in
        // neither the drawing nor the arcade's palette, and every one
        // of those is another stamp to carry.
        let (w, h) = (16u32, 16u32);
        let red = [210, 56, 56, 255];
        let white = [255, 255, 255, 255];
        let mut px = drawn(w, h, red);
        // The right half white, so each reduced pixel's block is one
        // pen or the other and never a mix.
        for y in 0..h {
            for x in w / 2..w {
                let at = ((y * w + x) * 4) as usize;
                px[at..at + 4].copy_from_slice(&white);
            }
        }
        let art = Art::new(w, h, px).unwrap();
        let small = downsample(&art, (2, 2), 1).unwrap();
        assert_eq!((small.width(), small.height()), (2, 2));
        let pen = |i: usize| {
            let p = small.pixels();
            [p[i * 4], p[i * 4 + 1], p[i * 4 + 2], p[i * 4 + 3]]
        };
        assert_eq!(pen(0), red);
        assert_eq!(pen(1), white);
        assert_eq!(pen(2), red);
        assert_eq!(pen(3), white);
    }

    #[test]
    fn a_pen_in_the_minority_does_not_survive_a_reduction() {
        // A stray pixel of the wrong pen is what a hand drawing leaves
        // at every edge. Letting one win its block would put a speck
        // of it in the finished art, where a facet is a few pixels
        // across and a speck is a quarter of one.
        let (w, h) = (4u32, 4u32);
        let red = [210, 56, 56, 255];
        let mut px = drawn(w, h, red);
        px[0..4].copy_from_slice(&[255, 255, 255, 255]);
        let art = Art::new(w, h, px).unwrap();
        let small = downsample(&art, (1, 1), 1).unwrap();
        let p = small.pixels();
        assert_eq!([p[0], p[1], p[2], p[3]], red, "a stray pixel won its block");
    }

    #[test]
    fn clear_counts_as_a_pen_of_its_own() {
        // A sign is drawn around the ground it lets show. If clear
        // lost every tie, the gaps would close up on reduction and the
        // decal would paint a solid block.
        let (w, h) = (4u32, 4u32);
        let mut px = drawn(w, h, [0, 0, 0, 0]);
        px[0..4].copy_from_slice(&[255, 255, 255, 255]);
        let art = Art::new(w, h, px).unwrap();
        let small = downsample(&art, (1, 1), 1).unwrap();
        assert_eq!(small.pixels()[3], 0, "clear lost to one opaque pixel");
    }

    #[test]
    fn art_blown_up_to_a_template_comes_back_exactly() {
        // THE WHOLE WORKFLOW, END TO END. Art at its finished size is
        // enlarged to draw on, and whatever is not drawn over has to
        // return byte for byte. Checked against the real
        // `art/goal.png` by hand on 2026-12-28, which reproduced its
        // sha256.
        //
        // WHAT THIS DOES NOT CATCH is block arithmetic off by less
        // than a block. The enlargement makes every block one flat
        // pen, so a reduction reading a pixel either side of the
        // right bounds still finds the same pen and still passes.
        // That is the behavior wanted here rather than a hole in the
        // check: which BLOCK each pixel comes from is what decides
        // the picture, and a shift of a whole one does fail this.
        let (cells, draft) = ((8u32, 3u32), 8u32);
        let (w, h) = (cells.0 * SCALE, cells.1 * SCALE);
        // A pen per pixel that no block shares with its neighbor, so
        // any shift at all shows up.
        let small: Vec<u8> = (0..w * h)
            .flat_map(|i| {
                [
                    (i % 251) as u8,
                    (i / 7 % 251) as u8,
                    (i / 13 % 251) as u8,
                    255,
                ]
            })
            .collect();
        let art = Art::new(w, h, small.clone()).unwrap();

        let (bw, bh) = (w * draft, h * draft);
        let mut big = vec![0u8; (bw * bh * 4) as usize];
        for y in 0..bh {
            for x in 0..bw {
                let from = ((y / draft * w + x / draft) * 4) as usize;
                let to = ((y * bw + x) * 4) as usize;
                big[to..to + 4].copy_from_slice(&small[from..from + 4]);
            }
        }
        let drawn = Art::new(bw, bh, big).unwrap();

        let back = downsample(&drawn, cells, SCALE).unwrap();
        assert_eq!((back.width(), back.height()), (art.width(), art.height()));
        assert_eq!(back.pixels(), art.pixels(), "the round trip moved a pen");
    }

    #[test]
    fn a_reduction_that_would_be_an_enlargement_is_refused() {
        // Asking for more pixels than were drawn cannot invent them,
        // and a silent upscale would hand back art that looks right
        // and carries no more detail than it started with.
        let art = canvas((2, 2), 4).unwrap();
        assert!(downsample(&art, (2, 2), 8).is_err());
        assert!(downsample(&art, (2, 2), 4).is_ok());
    }

    #[test]
    fn a_span_with_a_zero_side_is_refused() {
        assert!(canvas((0, 3), SCALE).is_err());
        assert!(guide((8, 0), SCALE).is_err());
        assert!(canvas((8, 3), 0).is_err());
    }
}
