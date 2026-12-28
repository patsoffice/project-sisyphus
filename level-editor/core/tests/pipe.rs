//! Checks for the rails a course is fenced with.

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_core::pipe::{Anchor, Pipe};
use level_editor_core::raycast::{self, Options};

const H: i16 = 16384;

fn plate() -> Level {
    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 18, 16, H)
        .expect("a plate to stand rails on");
    level
}

fn opts() -> Options {
    Options {
        width: 240,
        height: 180,
        samples: 1,
        ..Options::default()
    }
}

/// Where a rail drew. A rail's ramp is one hue with the green and blue
/// channels equal, which no terrain ramp is: the top ramp is neutral
/// and the wall ramp runs orange to yellow, both with blue below
/// green. So this picks out rails and nothing else.
fn rail(img: &raycast::Image) -> Vec<(u32, u32)> {
    let mut out = Vec::new();
    for y in 0..img.height {
        for x in 0..img.width {
            let p = &img.pixels[((y * img.width + x) * 3) as usize..][..3];
            if p[1] == p[2] && p[0] > p[1] + 20 {
                out.push((x, y));
            }
        }
    }
    out
}

#[test]
fn two_runs_sharing_an_anchor_draw_as_one_bend() {
    // THE MERGE, AND THE WHOLE REASON FOR A BALL AT EVERY ANCHOR.
    // Mitering a bend inside a run would pass every other check here
    // and fail this one, because two separate runs have no bend to
    // miter: they would meet in a notch while the single run did not.
    let (a, b, c) = (Anchor::at(6, 4), Anchor::at(6, 9), Anchor::at(14, 9));

    let mut bent = plate();
    bent.add_pipe(Pipe::new(vec![a, b, c]).expect("a bent run"))
        .expect("over the plate");

    let mut split = plate();
    split
        .add_pipe(Pipe::new(vec![a, b]).expect("the first leg"))
        .expect("over the plate");
    split
        .add_pipe(Pipe::new(vec![b, c]).expect("the second leg"))
        .expect("over the plate");

    let one = raycast::render(&bent, &opts());
    let two = raycast::render(&split, &opts());
    assert!(!rail(&one).is_empty(), "the bent run drew nothing");
    assert_eq!(
        one.pixels, two.pixels,
        "two runs meeting at an anchor drew something other than one bent run"
    );
}

#[test]
fn a_rails_end_is_round_and_not_cut_off() {
    // THE BALL AT A FREE END. A tube with no ball stops on the plane
    // of its last ring, so its final column is the tube's FULL
    // thickness; a ball tapers to a point. Comparing the end against
    // the body says which, and needs no measurement written down
    // here to go stale.
    let mut level = plate();
    // Along a row, which draws horizontally, so a column of the image
    // is a cross section of the rail.
    level
        .add_pipe(Pipe::new(vec![Anchor::at(8, 4), Anchor::at(8, 11)]).expect("a straight run"))
        .expect("over the plate");
    // DRAWN BIG ON PURPOSE. At the arcade's own cell the rail is four
    // pixels across, and a round end against a flat one is then a
    // difference of one pixel: the check passed on both. Twice the
    // cell puts nine pixels across the tube, which is enough to tell
    // a taper from a cut.
    let img = raycast::render(
        &level,
        &Options {
            width: 700,
            height: 500,
            cell_pixels: Some(32.0),
            ..opts()
        },
    );

    let px = rail(&img);
    assert!(!px.is_empty(), "the rail drew nothing");
    let left = px.iter().map(|p| p.0).min().expect("a leftmost column");
    let thick = |x: u32| px.iter().filter(|p| p.0 == x).count();

    let tip = thick(left);
    let body = thick(left + 5);
    assert!(
        tip * 2 < body,
        "the rail's end column is {tip} thick against {body} in its body, \
         which is a tube cut off flat rather than a rounded end"
    );
}

#[test]
fn a_rail_draws_over_the_cells_its_anchors_name() {
    // MOVING AN ANCHOR MOVES THE RAIL, which is the check that fails
    // if the anchor's cell were read as something else: a corner, or
    // the other diagonal, or a cell center half a cell away.
    let mut near = plate();
    near.add_pipe(Pipe::new(vec![Anchor::at(6, 4), Anchor::at(6, 9)]).expect("a run"))
        .expect("over the plate");
    let mut far = plate();
    far.add_pipe(Pipe::new(vec![Anchor::at(14, 4), Anchor::at(14, 9)]).expect("the same run"))
        .expect("over the plate");

    let a = rail(&raycast::render(&near, &opts()));
    let b = rail(&raycast::render(&far, &opts()));
    assert!(!a.is_empty() && !b.is_empty(), "a rail drew nothing");

    let depth = |px: &[(u32, u32)]| px.iter().map(|p| p.1).sum::<u32>() / px.len() as u32;
    assert!(
        depth(&b) > depth(&a) + 10,
        "eight rows further down the course drew at {} against {}",
        depth(&b),
        depth(&a)
    );
}

#[test]
fn a_rail_over_a_slope_takes_the_slope() {
    // AN ANCHOR IS A PLACE, NOT A HEIGHT, and this is what that buys.
    // Both ends of a leg ride the same distance over the ground, so a
    // leg laid up a ramp comes out pitched like the ramp and nobody
    // writes a height down. A rail at one fixed height would draw
    // level here, and the gap under its high end would be the only
    // sign.
    let step = |level: &mut Level, row: i32, h: i16| {
        level
            .fill_cells(Cell { row, col: 2 }, 1, 16, h)
            .expect("a terrace");
    };
    let mut ramp = plate();
    for (i, row) in (4..12).enumerate() {
        step(&mut ramp, row, H + 40 * i as i16);
    }

    let low = ramp.rail_height(Cell { row: 4, col: 5 }).expect("ground");
    let high = ramp.rail_height(Cell { row: 11, col: 5 }).expect("ground");
    assert!(
        high > low,
        "the ramp did not rise: {low} at its foot and {high} at its head"
    );

    // The rail's own rise is the same at both ends, so the difference
    // between them is the GROUND's, which is what matching the slope
    // means.
    let ground = |level: &Level, row: i32| {
        level
            .cell_heights(Cell { row, col: 5 })
            .expect("a cell")
            .into_iter()
            .max()
            .expect("a height")
    };
    assert_eq!(
        high - low,
        ground(&ramp, 11) - ground(&ramp, 4),
        "the rail's pitch is not the ground's"
    );
}

#[test]
fn a_run_that_cannot_be_drawn_is_refused() {
    let e = Pipe::new(vec![Anchor::at(6, 4)]).unwrap_err();
    assert!(e.contains("anchors"), "unhelpful refusal: {e}");
    let e = Pipe::new(Vec::new()).unwrap_err();
    assert!(e.contains("anchors"), "unhelpful refusal: {e}");

    // A LEG OF NO LENGTH HAS NO DIRECTION. Allowed through, it builds
    // a tube whose normals are all zero, which lights black and casts
    // no shadow: a stripe of void in the middle of a rail.
    let e = Pipe::new(vec![Anchor::at(6, 4), Anchor::at(6, 4), Anchor::at(9, 4)]).unwrap_err();
    assert!(e.contains("no direction"), "unhelpful refusal: {e}");
}
