//! Compare a render's silhouette against the arcade's own art.
//!
//! THE REFERENCE IS NOT IN THIS REPO and must not be. It is read at
//! run time from a path, the way the cartridge images are, so nothing
//! derived from somebody else's art is committed here.
//!
//! WHAT A SILHOUETTE IS, AND WHY IT IS FLOOD FILLED. Atari draws a
//! platform's side wall as vertical stripes in several pens with dark
//! gaps between them. A mask built by thresholding brightness counts
//! those gaps as background, so our solid walls report as a
//! disagreement down the whole course: measured that way race 1 scored
//! 0.86 where the geometry actually agrees. The stripes are art INSIDE
//! the shape, so the background is flooded in from the border instead
//! and anything the outside cannot reach is course, whatever pen it
//! carries. That reads 0.94 on the same two images.
//!
//! The same rule runs on both pictures. A mask that treated the
//! reference more generously than our own render would report a
//! number that moves when the renderer's palette does.

/// A one bit picture: true where the course is.
pub struct Silhouette {
    pub width: usize,
    pub height: usize,
    pub on: Vec<bool>,
}

impl Silhouette {
    /// Flood the background in from every border pixel, and call
    /// everything it cannot reach course.
    ///
    /// `background` decides a single pixel, and the caller supplies it
    /// because the two pictures spell background differently: the
    /// reference uses black plus a blue surround, ours uses one flat
    /// fill.
    pub fn new(width: usize, height: usize, background: impl Fn(usize, usize) -> bool) -> Self {
        let mut outside = vec![false; width * height];
        let mut queue: Vec<(usize, usize)> = Vec::new();
        let seed = |x: usize, y: usize, outside: &mut Vec<bool>, q: &mut Vec<_>| {
            if !outside[y * width + x] && background(x, y) {
                outside[y * width + x] = true;
                q.push((x, y));
            }
        };
        for x in 0..width {
            seed(x, 0, &mut outside, &mut queue);
            seed(x, height - 1, &mut outside, &mut queue);
        }
        for y in 0..height {
            seed(0, y, &mut outside, &mut queue);
            seed(width - 1, y, &mut outside, &mut queue);
        }
        while let Some((x, y)) = queue.pop() {
            let step = |nx: usize, ny: usize, outside: &mut Vec<bool>, q: &mut Vec<_>| {
                if !outside[ny * width + nx] && background(nx, ny) {
                    outside[ny * width + nx] = true;
                    q.push((nx, ny));
                }
            };
            if x > 0 {
                step(x - 1, y, &mut outside, &mut queue);
            }
            if x + 1 < width {
                step(x + 1, y, &mut outside, &mut queue);
            }
            if y > 0 {
                step(x, y - 1, &mut outside, &mut queue);
            }
            if y + 1 < height {
                step(x, y + 1, &mut outside, &mut queue);
            }
        }
        Self {
            width,
            height,
            on: outside.into_iter().map(|o| !o).collect(),
        }
    }

    pub fn at(&self, x: isize, y: isize) -> bool {
        if x < 0 || y < 0 || x as usize >= self.width || y as usize >= self.height {
            return false;
        }
        self.on[y as usize * self.width + x as usize]
    }

    pub fn count(&self) -> usize {
        self.on.iter().filter(|b| **b).count()
    }

    /// Center of mass, or `None` when nothing is lit.
    fn centroid(&self) -> Option<(f64, f64)> {
        let (mut sx, mut sy, mut n) = (0f64, 0f64, 0usize);
        for y in 0..self.height {
            for x in 0..self.width {
                if self.on[y * self.width + x] {
                    sx += x as f64;
                    sy += y as f64;
                    n += 1;
                }
            }
        }
        (n > 0).then(|| (sx / n as f64, sy / n as f64))
    }
}

/// How well two silhouettes agree, and where.
pub struct Fit {
    pub iou: f64,
    pub dx: isize,
    pub dy: isize,
    pub both: usize,
    pub reference_only: usize,
    pub ours_only: usize,
}

/// How far from the centroid guess the search looks, in pixels.
///
/// SMALL ON PURPOSE. The lattice to pixel mapping is already known and
/// was checked against all 59 respawn points, so this is confirming an
/// offset rather than fitting one. A window wide enough to rescue a
/// badly placed render would also hide the fact that it was badly
/// placed.
const WINDOW: isize = 12;

/// Slide `ours` over `reference` and keep the best agreement.
///
/// Rigid and integer: one offset, no scaling and no rotation. That is
/// what lets the resulting number mean something about scale, because
/// a render at the wrong scale cannot be brought into line by sliding
/// it, however far the search looks.
pub fn fit(reference: &Silhouette, ours: &Silhouette) -> Option<Fit> {
    let (rx, ry) = reference.centroid()?;
    let (ox, oy) = ours.centroid()?;
    let (gx, gy) = ((rx - ox).round() as isize, (ry - oy).round() as isize);

    let mut best: Option<Fit> = None;
    for dy in gy - WINDOW..=gy + WINDOW {
        for dx in gx - WINDOW..=gx + WINDOW {
            let f = score(reference, ours, dx, dy);
            if best.as_ref().is_none_or(|b| f.iou > b.iou) {
                best = Some(f);
            }
        }
    }
    best
}

fn score(reference: &Silhouette, ours: &Silhouette, dx: isize, dy: isize) -> Fit {
    let (mut both, mut ref_only, mut our_only) = (0usize, 0usize, 0usize);
    for y in 0..reference.height as isize {
        for x in 0..reference.width as isize {
            let r = reference.at(x, y);
            let o = ours.at(x - dx, y - dy);
            match (r, o) {
                (true, true) => both += 1,
                (true, false) => ref_only += 1,
                (false, true) => our_only += 1,
                (false, false) => {}
            }
        }
    }
    let union = both + ref_only + our_only;
    Fit {
        iou: if union == 0 {
            0.0
        } else {
            both as f64 / union as f64
        },
        dx,
        dy,
        both,
        reference_only: ref_only,
        ours_only: our_only,
    }
}

/// How many horizontal bands `bands` cuts the course into.
pub const BANDS: usize = 8;

/// Agreement within each horizontal band of the course.
///
/// THE WHOLE PICTURE'S IoU IS TOO BLUNT TO GATE ON. A render 12.5 per
/// cent too large still covers the reference almost entirely, so the
/// overlap only falls from 0.94 to 0.92: the excess is penalized but
/// the agreement is not, and area overlap of one big blob with
/// another is forgiving. Measured in bands the same error is obvious,
/// because one offset cannot hold both ends of a course at the wrong
/// pitch and the end bands drift apart by tens of pixels.
///
/// So this is the measure worth a floor, and the whole figure is for
/// reporting.
///
/// AN OUTLINE SCORE WOULD BE BETTER AND IS NOT AVAILABLE. Comparing
/// the two silhouettes' outlines is the standard answer to a measure
/// that area overlap flatters, and it was tried: the reference panel
/// is cropped so tightly that the course covers 92 per cent of the
/// frame, leaving 1226 outline pixels where a course that size should
/// have thousands. Almost all of its boundary IS the crop, which is
/// not a boundary at all. Band 0 is the one that carries the jagged
/// top edge, and it is where a scale error shows: at 12.5 per cent
/// too large it alone fell, 0.984 to 0.779, while the solid middle
/// bands did not move to three decimals. Read band 0 as the scale
/// check and the rest as placement.
pub fn bands(reference: &Silhouette, ours: &Silhouette, at: &Fit) -> Vec<f64> {
    let rows = reference.height.div_ceil(BANDS).max(1);
    let mut out = Vec::with_capacity(BANDS);
    for band in 0..BANDS {
        let (lo, hi) = (band * rows, ((band + 1) * rows).min(reference.height));
        let (mut both, mut union) = (0usize, 0usize);
        for y in lo..hi {
            for x in 0..reference.width {
                let r = reference.at(x as isize, y as isize);
                let o = ours.at(x as isize - at.dx, y as isize - at.dy);
                both += usize::from(r && o);
                union += usize::from(r || o);
            }
        }
        // A band with no course in either picture is not a
        // disagreement, so it scores a perfect 1 rather than a zero
        // that would drag the worst band down for free.
        out.push(if union == 0 {
            1.0
        } else {
            both as f64 / union as f64
        });
    }
    out
}

/// Paint the comparison: gray where both agree, green where only the
/// reference has course, red where only ours does.
pub fn overlay(reference: &Silhouette, ours: &Silhouette, at: &Fit) -> Vec<u8> {
    let mut out = vec![0u8; reference.width * reference.height * 3];
    for y in 0..reference.height as isize {
        for x in 0..reference.width as isize {
            let r = reference.at(x, y);
            let o = ours.at(x - at.dx, y - at.dy);
            let rgb = match (r, o) {
                (true, true) => [150, 150, 150],
                (true, false) => [0, 220, 0],
                (false, true) => [230, 0, 0],
                (false, false) => [0, 0, 0],
            };
            let i = (y as usize * reference.width + x as usize) * 3;
            out[i..i + 3].copy_from_slice(&rgb);
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A silhouette from a picture drawn as text, one char a pixel.
    /// `.` is background and anything else is ink.
    fn from_art(art: &[&str]) -> Silhouette {
        let height = art.len();
        let width = art[0].len();
        let rows: Vec<Vec<char>> = art.iter().map(|r| r.chars().collect()).collect();
        Silhouette::new(width, height, |x, y| rows[y][x] == '.')
    }

    #[test]
    fn a_shape_agrees_with_itself_exactly() {
        let art = ["....", ".##.", ".##.", "...."];
        let fit = fit(&from_art(&art), &from_art(&art)).unwrap();
        assert_eq!((fit.iou, fit.dx, fit.dy), (1.0, 0, 0));
    }

    #[test]
    fn a_shifted_copy_is_found_at_its_offset() {
        let a = from_art(&["......", ".##...", ".##...", "......"]);
        let b = from_art(&["......", "...##.", "...##.", "......"]);
        let fit = fit(&a, &b).unwrap();
        assert_eq!((fit.iou, fit.dx, fit.dy), (1.0, -2, 0));
    }

    #[test]
    fn a_striped_wall_counts_as_one_shape() {
        // ATARI'S WALLS, IN MINIATURE: lit stripes with dark gaps
        // between them, capped top and bottom by the platform's edge.
        // Thresholding on brightness alone would call the gaps
        // background and leave a comb; the flood fill reaches none of
        // them, so the wall is solid and matches our own solid wall.
        //
        // THE CAPS ARE THE POINT. Without them the gap runs out to the
        // border, and then it really is outside: the first draft of
        // this fixture left the top row clear and failed, which is the
        // rule working rather than a bug.
        let striped = from_art(&["......", ".####.", ".#.##.", ".####.", "......"]);
        let solid = from_art(&["......", ".####.", ".####.", ".####.", "......"]);
        assert_eq!(striped.count(), solid.count());
        let fit = fit(&striped, &solid).unwrap();
        assert_eq!(fit.iou, 1.0);
    }

    #[test]
    fn background_the_border_reaches_is_not_course() {
        // The same dark pixels, but open to the edge rather than
        // enclosed, so they are outside and must stay outside.
        let open = from_art(&["..#...", ".##...", "..#...", "......"]);
        assert_eq!(open.count(), 4);
    }

    #[test]
    fn disagreement_is_counted_on_both_sides() {
        let a = from_art(&["......", ".###..", ".###..", "......"]);
        let b = from_art(&["......", ".##...", ".##...", "......"]);
        let fit = fit(&a, &b).unwrap();
        assert_eq!(fit.both, 4);
        assert_eq!(fit.reference_only, 2);
        assert_eq!(fit.ours_only, 0);
        assert!(fit.iou > 0.66 && fit.iou < 0.67, "{}", fit.iou);
    }
}
