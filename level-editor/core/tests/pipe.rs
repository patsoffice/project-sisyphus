//! Checks for the rails a course is fenced with.

use level_editor_core::lattice::{self, Cell, Corner};
use level_editor_core::level::Level;
use level_editor_core::pipe::{self, Anchor, Pipe};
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
fn a_rail_draws_over_the_facets_its_anchors_name() {
    // MOVING AN ANCHOR MOVES THE RAIL, which is the check that fails
    // if the anchor's facet were read as something else: one of its
    // cells, the other diagonal, or the facet half a cell away.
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
    //
    // A RAMP LINEAR IN THE WORLD ROW, which is what makes the answer
    // something this test knows rather than something it reads back
    // from the code. A lattice row IS a world row, and a facet's
    // middle sits at the world row its corner is named for, so a ramp
    // of `PITCH` a row puts a facet at `PITCH` over the facet one row
    // up the course, exactly, whatever the four cells under it do.
    const PITCH: i16 = 40;
    let mut ramp = plate();
    for row in 3..13 {
        ramp.fill_cells(Cell { row, col: 2 }, 1, 16, H + PITCH * (row as i16 - 4))
            .expect("a terrace");
    }

    let low = ramp.anchor_height(Anchor::at(4, 5)).expect("ground");
    let high = ramp.anchor_height(Anchor::at(11, 5)).expect("ground");
    assert!(
        high > low,
        "the ramp did not rise: {low} at its foot and {high} at its head"
    );
    assert_eq!(
        high - low,
        PITCH * 7,
        "seven rows up a ramp of {PITCH} a row, the rail rose {}",
        high - low
    );

    // AND IT RIDES THE RAMP RATHER THAN STARTING FROM IT. The pitch
    // alone would pass for a rail that sat in the ground, since both
    // ends would sink by the same amount.
    assert_eq!(
        low,
        H + pipe::RISE,
        "the rail at the ramp's foot is not a rail's height over it"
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

#[test]
fn a_foot_stands_a_rail_on_the_ground() {
    // A POST IS A LEG, and this is the check that says so. The same
    // run with a foot added reaches DOWN to the terrain from its end,
    // so it draws rail pixels below everything the unfooted run drew.
    // A foot read as an ordinary anchor would put both ends at the
    // same height, the post would be a leg of no length, and the two
    // renders would come out identical.
    let run = |foot: bool| {
        let mut level = plate();
        let mut anchors = vec![Anchor::at(8, 4), Anchor::at(8, 11)];
        if foot {
            anchors.push(Anchor::foot(8, 11));
        }
        level
            .add_pipe(Pipe::new(anchors).expect("a straight run"))
            .expect("over the plate");
        rail(&raycast::render(&level, &opts()))
    };

    let bare = run(false);
    let footed = run(true);
    assert!(!bare.is_empty(), "the rail drew nothing");

    // The plate is flat, so the whole bare run is at one height and
    // its lowest pixel is as far down the screen as a rail gets. The
    // post hangs off the end, under that.
    let lowest = |px: &[(u32, u32)]| px.iter().map(|p| p.1).max().expect("a lowest pixel");
    assert!(
        lowest(&footed) > lowest(&bare),
        "the footed run reached down to {} against the bare run's {}, \
         so the post has no length",
        lowest(&footed),
        lowest(&bare)
    );

    // AND IT IS A POST, not a rail going somewhere: the extra pixels
    // are all in the columns the end anchor already occupied, give or
    // take the tube's own width.
    let end = bare.iter().map(|p| p.0).max().expect("a last column");
    let below = lowest(&bare);
    for (x, _) in footed.iter().filter(|p| p.1 > below) {
        assert!(
            *x + 8 >= end,
            "a post pixel at column {x} is nowhere near the run's end at {end}"
        );
    }
}

#[test]
fn a_foot_lands_in_the_middle_of_its_facet() {
    // WHERE A POST STOPS. A facet is one polygon with a height at each
    // of its four corners, and when they disagree its middle is the
    // average of them. The highest or the first would both pass every
    // other check in this file, and both would stand the post somewhere
    // the surface is not.
    let facet = Corner { row: 7, k: 5 };
    let heights = [H, H + 400, H + 800, H + 1200];
    let mut step = plate();
    for ((cell, word), h) in lattice::corner_cells(facet).into_iter().zip(heights) {
        let mut words = step.cell_heights(cell).expect("a cell under the facet");
        words[word] = h;
        step.set_cell_heights(cell, words).expect("a stepped cell");
    }

    let mean = heights.iter().map(|h| i32::from(*h)).sum::<i32>() / 4;
    let on = step
        .anchor_height(Anchor::foot(facet.row, facet.k))
        .expect("ground under the foot");
    assert_eq!(
        i32::from(on),
        mean,
        "the post stops at {on} where the facet's corners are {heights:?}"
    );
    assert_eq!(
        step.anchor_height(Anchor::at(facet.row, facet.k)),
        Some(on + pipe::RISE),
        "the rail over the post is not a rail's height above its foot"
    );
}

/// A RAIL CATCHES THE LIGHT, AND THE DIFFUSE TERM CANNOT DO IT.
///
/// The arcade's rails are painted from seven pens, and the top two
/// (255,153,153) and (255,204,204) are a highlight: a thin bright
/// stripe along the edge that faces the light. Shading a tube by its
/// diffuse term alone never reaches them. Measured on the practice
/// race before the highlight went in, the brightest rail pixel in the
/// whole course was (255,94,94), four pixels of it; after, 136.
///
/// So this asks for two things at once. Some rail must be brighter
/// than diffuse can paint it, and most of the rail must not be: a
/// highlight that covers the tube is a wash, not a highlight.
#[test]
fn a_rail_catches_a_highlight_the_diffuse_alone_cannot_reach() {
    let mut level = plate();
    level
        .add_pipe(Pipe::new(vec![Anchor::at(8, 4), Anchor::at(16, 8)]).expect("a straight rail"))
        .expect("a rail on the plate");

    let img = raycast::render(&level, &opts());
    let rail = rail(&img);
    assert!(rail.len() > 200, "the rail drew only {} pixels", rail.len());

    let bright = rail
        .iter()
        .filter(|(x, y)| {
            let p = &img.pixels[(((y * img.width) + x) * 3) as usize..][..3];
            p[0] >= 250 && p[1] >= 140
        })
        .count();

    let share = bright as f64 / rail.len() as f64;
    assert!(
        share > 0.02,
        "no part of the rail is brighter than the diffuse term reaches: \
         {bright} of {} pixels",
        rail.len()
    );
    assert!(
        share < 0.40,
        "the highlight covers {:.0}% of the rail, which is a wash rather \
         than a stripe",
        share * 100.0
    );
}

/// TAKING ONE RAIL OFF LEAVES THE REST WHERE THEY WERE.
///
/// The index a click resolves to is an index into this list, so the
/// list has to keep its order across a removal: if taking the first
/// run off renumbered the others, a second click on the same rail
/// would delete a different one.
#[test]
fn one_rail_comes_off_without_disturbing_the_others() {
    let mut level = plate();
    for k in [3, 5, 7] {
        level
            .add_pipe(Pipe::new(vec![Anchor::at(8, k), Anchor::at(16, k)]).expect("a rail"))
            .expect("a rail on the plate");
    }
    assert_eq!(level.pipes().len(), 3);

    let gone = level.remove_pipe(1).expect("the middle run");
    assert_eq!(gone.anchors()[0].facet.k, 5, "the wrong run came off");
    assert_eq!(level.pipes().len(), 2);
    assert_eq!(
        level
            .pipes()
            .iter()
            .map(|p| p.anchors()[0].facet.k)
            .collect::<Vec<_>>(),
        vec![3, 7],
        "the runs left behind are not the ones that should be"
    );

    assert!(
        level.remove_pipe(2).is_none(),
        "an index past the end took something off"
    );
    assert_eq!(level.pipes().len(), 2);
}
