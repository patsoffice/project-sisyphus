//! Checks for art painted on a level's surface.

use level_editor_core::decal::{Art, Decal};
use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_core::raycast;

const H: i16 = 16384;

/// A flat plate, big enough that a decal has room in the middle of it.
fn plate() -> Level {
    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 18, 16, H)
        .unwrap();
    level
}

/// One ray a pixel, so a decal's pen is its own and not a blend of it
/// with the ground along every edge.
fn opts() -> raycast::Options {
    raycast::Options {
        width: 240,
        height: 180,
        samples: 1,
        ..raycast::Options::default()
    }
}

/// Art in one flat color, opaque throughout.
fn solid(side: u32, rgba: [u8; 4]) -> Art {
    let pixels = rgba.repeat(side as usize * side as usize);
    Art::new(side, side, pixels).unwrap()
}

/// BLUE IS A PEN THE TERRAIN CANNOT MAKE. Ground is neutral and a
/// skirt is warm with no blue in it at all, so a drawn pixel with more
/// blue than red came from the decal and from nothing else.
///
/// The void behind the level is itself a near navy, so it has to come
/// out before the count means anything: without that the empty frame
/// around a small plate reports fifteen thousand hits and every one of
/// these checks passes on a render with no decal in it.
fn blue(img: &raycast::Image) -> usize {
    let background = &img.pixels[0..3];
    img.pixels
        .chunks(3)
        .filter(|p| *p != background && p[2] > p[0] && p[2] > p[1])
        .count()
}

#[test]
fn a_decal_paints_the_ground_under_it() {
    let bare = raycast::render(&plate(), &opts());
    assert_eq!(blue(&bare), 0, "the bare plate already has blue in it");

    let mut level = plate();
    level.add_decal(
        Decal::new(
            "blue",
            solid(8, [0, 0, 255, 255]),
            Cell { row: 8, col: 8 },
            (2, 2),
        )
        .unwrap(),
    );
    let painted = raycast::render(&level, &opts());

    // Four cells of art. A cell draws as a diamond 16 by 8, so 64
    // pixels of it, and the frame here is not at arcade scale: the
    // floor only has to be past what a stray pixel could reach.
    assert!(
        blue(&painted) > 100,
        "the decal drew {} pixels",
        blue(&painted)
    );
}

#[test]
fn terrain_in_front_of_a_decal_hides_it() {
    // THE REASON A DECAL IS SAMPLED IN THE CASTER AND NOT PASTED ON
    // THE FINISHED PICTURE. Paint that goes on afterward covers
    // whatever stands between it and the camera; paint the caster
    // samples is only reached by a ray that got there, so a wall in
    // the way hides it for free. Race 1's switchbacks stack arms in
    // front of each other the whole way down, so this is the normal
    // case and not a corner of one.
    //
    // A cell's row IS its depth toward the camera: world x plus world
    // y comes out as the row exactly, so a higher row stands nearer.
    //
    // WHAT IS AND IS NOT TEETH TESTED HERE. Making the caster ignore
    // decals fails the first assert, so this cannot pass on a render
    // with no paint in it. The second assert is the design one, and
    // the edit that would break it is moving the paint out of `shade`
    // and into the pixel loop, keyed on screen position instead of on
    // the hit point: that edit is named rather than performed, since
    // it is a rewrite and not a line. The margin says the assert is
    // not idle either way: 473 pixels unobstructed, 8 left showing.
    let mut open = plate();
    open.add_decal(
        Decal::new(
            "blue",
            solid(8, [0, 0, 255, 255]),
            Cell { row: 6, col: 8 },
            (3, 3),
        )
        .unwrap(),
    );
    let seen = blue(&raycast::render(&open, &opts()));
    assert!(seen > 100, "the decal drew only {seen} pixels unobstructed");

    let mut blocked = open.clone();
    blocked
        .fill_cells(Cell { row: 11, col: 2 }, 3, 16, H + 300)
        .unwrap();
    let hidden = blue(&raycast::render(&blocked, &opts()));

    assert!(
        hidden < seen / 2,
        "a wall standing in front of the decal left {hidden} of its \
         {seen} pixels showing, so the paint is going on over the top \
         of the scene rather than into it"
    );
}

#[test]
fn a_clear_pixel_leaves_the_ground_showing() {
    let mut level = plate();
    level.add_decal(
        Decal::new(
            "clear",
            solid(8, [0, 0, 255, 0]),
            Cell { row: 8, col: 8 },
            (2, 2),
        )
        .unwrap(),
    );
    let img = raycast::render(&level, &opts());
    assert_eq!(
        blue(&img),
        0,
        "art with nothing but clear pixels in it still painted the ground"
    );
}

#[test]
fn turning_a_decal_moves_its_art() {
    // Opaque down the left half and clear down the right, so a
    // quarter turn has to put the paint somewhere else. Art that is
    // the same all over could not tell a turn from a no-op.
    let mut pixels = Vec::new();
    for _ in 0..8 {
        for x in 0..8u32 {
            pixels.extend_from_slice(&[0, 0, 255, if x < 4 { 255 } else { 0 }]);
        }
    }
    let art = Art::new(8, 8, pixels).unwrap();

    let at = Cell { row: 8, col: 8 };
    let mut flat = plate();
    flat.add_decal(Decal::new("half", art.clone(), at, (2, 2)).unwrap());
    let mut turned = plate();
    turned.add_decal(Decal::new("half", art, at, (2, 2)).unwrap().turned(1));

    let a = raycast::render(&flat, &opts());
    let b = raycast::render(&turned, &opts());
    assert!(a.pixels != b.pixels, "a quarter turn changed nothing");
    assert!(
        blue(&a) > 50 && blue(&b) > 50,
        "one of the two drew nothing"
    );
}

#[test]
fn art_refuses_a_size_its_bytes_do_not_match() {
    // A silent mismatch would read the wrong row of the art for every
    // pixel after the first, which looks like a skew rather than like
    // an error and would be chased in the renderer.
    let e = Art::new(4, 4, vec![0; 4 * 4 * 3]).unwrap_err();
    assert!(e.contains("64"), "unhelpful refusal: {e}");
    assert!(Art::new(0, 4, Vec::new()).is_err());
    assert!(Art::new(4, 4, vec![0; 64]).is_ok());
}

#[test]
fn a_decal_covering_no_cells_is_refused() {
    let art = || solid(4, [1, 2, 3, 255]);
    let at = Cell { row: 4, col: 4 };
    let e = Decal::new("flat", art(), at, (0, 2)).unwrap_err();
    assert!(e.contains("no surface"), "unhelpful refusal: {e}");

    // A decal with no source could not be written down and read back:
    // the line would name no art and the reader would refuse it, so
    // the refusal belongs here where the mistake is made.
    let e = Decal::new("  ", art(), at, (2, 2)).unwrap_err();
    assert!(e.contains("source"), "unhelpful refusal: {e}");
}

#[test]
fn the_arts_bottom_left_sits_at_the_origin_cell() {
    // FOUR DISTINCT CORNERS, because a probe that is symmetric in
    // either axis passes on a mapping that transposes or reflects.
    // Red top left, green top right, blue bottom left, white bottom
    // right, in the art's own row order.
    let art = Art::new(
        2,
        2,
        vec![
            255, 0, 0, 255, 0, 255, 0, 255, // top row
            0, 0, 255, 255, 255, 255, 255, 255, // bottom row
        ],
    )
    .unwrap();
    let origin = Cell { row: 8, col: 8 };
    let (ox, oy) = level_editor_core::lattice::cell_world(origin);
    let decal = Decal::new("corners", art, origin, (2, 2)).unwrap();

    // A quarter of the way in from each corner of the two by two box.
    let at = |fx: f64, fy: f64| {
        decal
            .paint(f64::from(ox) + fx * 2.0, f64::from(oy) + fy * 2.0)
            .expect("inside the box")
            .color
            .map(|c| (c * 255.0).round() as u8)
    };

    // The art's BOTTOM row is at low world y, so world +y walks UP the
    // art. Transposing u and v would swap green and blue and pass
    // every symmetric check; this one fails.
    assert_eq!(at(0.25, 0.25), [0, 0, 255], "bottom left of the art");
    assert_eq!(at(0.75, 0.25), [255, 255, 255], "bottom right of the art");
    assert_eq!(at(0.25, 0.75), [255, 0, 0], "top left of the art");
    assert_eq!(at(0.75, 0.75), [0, 255, 0], "top right of the art");
}

#[test]
fn a_half_turn_reads_the_art_from_the_other_end() {
    // TWO QUARTER TURNS GET BACK TO THE START. A `turns` table whose
    // entries are not each other's rotations would pass the check
    // above, which only looks at turns 0.
    let art = Art::new(
        2,
        2,
        vec![
            255, 0, 0, 255, 0, 255, 0, 255, //
            0, 0, 255, 255, 255, 255, 255, 255,
        ],
    )
    .unwrap();
    let origin = Cell { row: 8, col: 8 };
    let (ox, oy) = level_editor_core::lattice::cell_world(origin);
    let half = Decal::new("corners", art, origin, (2, 2))
        .unwrap()
        .turned(2);
    let at = |fx: f64, fy: f64| {
        half.paint(f64::from(ox) + fx * 2.0, f64::from(oy) + fy * 2.0)
            .expect("inside the box")
            .color
            .map(|c| (c * 255.0).round() as u8)
    };

    // Every corner swaps with the one across the box from it.
    assert_eq!(at(0.25, 0.25), [0, 255, 0], "was the top right");
    assert_eq!(at(0.75, 0.25), [255, 0, 0], "was the top left");
    assert_eq!(at(0.25, 0.75), [255, 255, 255], "was the bottom right");
    assert_eq!(at(0.75, 0.75), [0, 0, 255], "was the bottom left");
}

#[test]
fn a_decal_moves_without_losing_its_art() {
    // Moving one is what an editor does oftenest, and rebuilding it
    // from its source would mean reloading the file for every cell a
    // drag crosses.
    let art = Art::new(2, 2, vec![255; 2 * 2 * 4]).unwrap();
    let mut decal = Decal::new("a.png", art, Cell { row: 4, col: 6 }, (3, 1)).unwrap();
    decal.set_origin(Cell { row: 9, col: 2 });
    assert_eq!(decal.origin(), Cell { row: 9, col: 2 });
    assert_eq!(decal.span(), (3, 1), "the move disturbed the span");
    assert_eq!(decal.art().width(), 2, "the move disturbed the art");
}

#[test]
fn a_span_with_a_zero_side_is_refused_after_the_fact_too() {
    // `new` refuses one, and an editor stepping a span down a cell at
    // a time walks straight into the same hole. A decal that covers no
    // surface is simply not drawn, so accepting it here would look
    // like the art failing to load.
    let art = Art::new(2, 2, vec![255; 2 * 2 * 4]).unwrap();
    let mut decal = Decal::new("a.png", art, Cell { row: 4, col: 6 }, (3, 2)).unwrap();
    let e = decal.set_span((3, 0)).unwrap_err();
    assert!(e.contains("3x0"), "unhelpful refusal: {e}");
    assert_eq!(decal.span(), (3, 2), "a refused span was written anyway");
    assert!(decal.set_span((1, 1)).is_ok());
    assert_eq!(decal.span(), (1, 1));
}

#[test]
fn one_decal_comes_off_without_disturbing_the_others() {
    // The index has to keep naming what the picture named. Taking the
    // wrong one off is a deletion that looks like it worked.
    let art = || Art::new(1, 1, vec![255; 4]).unwrap();
    let mut level = plate();
    for (i, row) in [4, 6, 8].into_iter().enumerate() {
        let source = format!("{i}.png");
        level.add_decal(Decal::new(source, art(), Cell { row, col: 2 }, (2, 2)).unwrap());
    }
    let gone = level.remove_decal(1).expect("no decal at 1");
    assert_eq!(gone.source(), "1.png");
    let left: Vec<&str> = level.decals().iter().map(Decal::source).collect();
    assert_eq!(left, vec!["0.png", "2.png"]);
    assert!(
        level.remove_decal(2).is_none(),
        "removed a decal off the end"
    );
}

#[test]
fn a_decal_is_changed_where_it_lies() {
    // THE ORDER IS THE PAINT ORDER. Taking one off and putting a
    // rebuilt copy back would send it to the end of the list, where it
    // would start covering art it used to lie under.
    let art = || Art::new(1, 1, vec![255; 4]).unwrap();
    let mut level = plate();
    level.add_decal(Decal::new("under.png", art(), Cell { row: 4, col: 2 }, (2, 2)).unwrap());
    level.add_decal(Decal::new("over.png", art(), Cell { row: 4, col: 2 }, (2, 2)).unwrap());
    level
        .decal_mut(0)
        .expect("no decal at 0")
        .set_origin(Cell { row: 9, col: 3 });
    let order: Vec<&str> = level.decals().iter().map(Decal::source).collect();
    assert_eq!(
        order,
        vec!["under.png", "over.png"],
        "the change reordered them"
    );
    assert_eq!(level.decals()[0].origin(), Cell { row: 9, col: 3 });
    assert!(level.decal_mut(2).is_none());
}
