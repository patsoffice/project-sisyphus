//! Checks for the preview renderer and the PNG it comes out as.

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_core::{png, raycast};

const H: i16 = 16384;

fn small() -> raycast::Options {
    raycast::Options {
        width: 120,
        height: 90,
        ..raycast::Options::default()
    }
}

fn built() -> Level {
    let mut level = Level::new(16);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 10, 10, H)
        .unwrap();
    level
}

fn brightest(img: &raycast::Image) -> u32 {
    img.pixels
        .chunks(3)
        .map(|p| u32::from(p[0]) + u32::from(p[1]) + u32::from(p[2]))
        .max()
        .unwrap_or(0)
}

#[test]
fn an_empty_level_renders_as_background() {
    let img = raycast::render(&Level::new(8), &small());
    assert_eq!(img.pixels.len(), 120 * 90 * 3);
    // Every pixel the same, and dark: there is nothing to draw.
    let first = &img.pixels[0..3];
    assert!(img.pixels.chunks(3).all(|p| p == first));
    assert!(
        first.iter().all(|c| *c < 40),
        "background is dark: {first:?}"
    );
}

#[test]
fn a_level_with_terrain_draws_something() {
    let img = raycast::render(&built(), &small());
    let background = &img.pixels[0..3];
    let drawn = img.pixels.chunks(3).filter(|p| *p != background).count();
    assert!(drawn > 500, "only {drawn} pixels drawn");
}

#[test]
fn shadows_do_not_darken_every_lit_surface() {
    // THE REGRESSION, and what it does and does not cover. The bug had
    // two halves: the top triangles were wound so their normal pointed
    // DOWN, and the shadow ray was offset along that normal, so the
    // origin landed inside the surface and every lit pixel shadowed
    // itself. The whole image fell to exactly the ambient term.
    //
    // Teeth-tested, and the result is worth recording: reverting the
    // offset ALONE leaves this passing, because the corrected winding
    // makes a normal offset harmless for a top face. Only reverting
    // both fails it. So this guards the symptom, not each half, and
    // the offset now runs along the light because that direction is
    // right whichever way a triangle happens to be wound.
    let level = built();
    let lit = raycast::render(&level, &small());

    let mut no_shadow = small();
    no_shadow.shadows = false;
    let plain = raycast::render(&level, &no_shadow);

    assert_eq!(
        brightest(&lit),
        brightest(&plain),
        "a surface facing the light must be as bright with shadows on"
    );
}

#[test]
fn ambient_sets_the_floor_and_is_not_black() {
    // With one light, a surface facing away would otherwise be the
    // background color and the level would read as holes.
    let level = built();
    let mut dim = small();
    dim.ambient = 0.0;
    let dark = raycast::render(&level, &dim);
    let normal = raycast::render(&level, &small());
    assert!(
        brightest(&normal) > brightest(&dark),
        "ambient lifts the image"
    );

    let mut flat = small();
    flat.ambient = 1.0;
    let full = raycast::render(&level, &flat);
    assert!(
        brightest(&full) > brightest(&normal),
        "full ambient is brightest"
    );
}

#[test]
fn a_taller_level_is_not_clipped_by_the_framing() {
    // The camera frames in its own basis, since a world bounding box
    // overestimates what an orthographic view must fit for a long
    // diagonal field, which is the shape a level is.
    let mut level = Level::new(40);
    level
        .fill_cells(Cell { row: 1, col: 1 }, 38, 20, H)
        .unwrap();
    let img = raycast::render(&level, &small());
    let background = img.pixels[0..3].to_vec();
    let w = 120usize;
    let row = |y: usize| -> Vec<&[u8]> {
        (0..w)
            .map(|x| &img.pixels[(y * w + x) * 3..][..3])
            .collect()
    };

    // THE TERRAIN FITS, so the top row is clear. This is the framing
    // check: a camera that fits a world bounding box instead of its
    // own basis cuts the ends off a long diagonal field.
    assert!(
        row(0).iter().all(|p| *p == background.as_slice()),
        "terrain is clipped at the top edge"
    );

    // AND THE SKIRT DOES NOT, so the bottom row is not. Atari never
    // ends a wall in mid air: a platform's side descends past the
    // edge of the screen, which is why the reference panel is 92 per
    // cent course by area. The corners stay background, since nothing
    // of the course is above them, so this asks only that some wall
    // reaches the edge.
    assert!(
        row(89).iter().any(|p| *p != background.as_slice()),
        "the skirt stops short of the bottom edge instead of running off it"
    );
}

#[test]
fn the_png_is_well_formed() {
    let img = raycast::render(&built(), &small());
    let bytes = png::rgb(img.width, img.height, &img.pixels);

    assert_eq!(&bytes[0..8], b"\x89PNG\r\n\x1a\n");
    assert_eq!(&bytes[12..16], b"IHDR");
    assert_eq!(&bytes[16..20], &120u32.to_be_bytes());
    assert_eq!(&bytes[20..24], &90u32.to_be_bytes());
    // 8 bits per channel, color type 2 (truecolor RGB).
    assert_eq!(&bytes[24..29], &[8, 2, 0, 0, 0]);
    assert_eq!(&bytes[bytes.len() - 8..bytes.len() - 4], b"IEND");

    // The zlib stream stores rather than compresses, so the payload is
    // a little larger than the raw scanlines and never smaller.
    let raw = 90 * (1 + 120 * 3);
    assert!(bytes.len() > raw, "{} bytes for {raw} raw", bytes.len());
}

#[test]
fn the_png_encoder_refuses_a_miscounted_buffer() {
    let r = std::panic::catch_unwind(|| png::rgb(4, 4, &[0u8; 10]));
    assert!(r.is_err(), "a short buffer is a caller bug worth hearing");
}

#[test]
fn flipping_the_light_changes_the_picture() {
    // THE TWO-SIDED REGRESSION, and the check is chosen because the
    // broken version CANNOT pass it. Shading once took the magnitude
    // of N . L, which lights a surface from both sides; |N . L| is
    // unchanged by negating L, so the two renders below were byte
    // identical. The symptom was faces turned away from the sun coming
    // out bright, which a cast shadow then darkened again, so the
    // picture looked right and the shading was wrong.
    let level = built();

    let mut from_one_side = small();
    from_one_side.shadows = false;
    from_one_side.light = raycast::Vec3::new(1.0, 0.2, 0.25);

    let mut from_the_other = from_one_side;
    from_the_other.light = raycast::Vec3::new(-1.0, -0.2, -0.25);

    let a = raycast::render(&level, &from_one_side);
    let b = raycast::render(&level, &from_the_other);
    assert_ne!(
        a.pixels, b.pixels,
        "the sun moved to the opposite side and nothing changed"
    );
}

#[test]
fn a_raised_block_casts_a_shadow() {
    // Shadows must actually darken something. Nothing else here
    // asserts that they do anything at all, so a shadow pass that
    // silently found no occluders would have gone unnoticed.
    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 18, 16, H)
        .unwrap();
    // A STEP OF 64, WHICH IS THE SCALE THE ROM WORKS AT: a band code
    // spans $40 either side of its row's reference, so this is about
    // as tall as a real cell-to-cell step gets. It used to be 640,
    // from when the caster read shared corners and smoothed a block's
    // edge down into the plate; now that a cell owns its four words
    // the block is a true prism, and 640 made it an eighty unit tower
    // over a sixteen unit plate.
    level
        .fill_cells(Cell { row: 6, col: 6 }, 6, 5, H + 64)
        .unwrap();

    let mut lit = small();
    // HIGH ENOUGH THAT THE SHADOW LANDS ON THE PLATE. A raking light
    // throws it clean past the terrain: the plate is a diamond about
    // sixteen units across, and at an 18 degree elevation even this
    // block puts its shadow beyond the far edge, so the render came
    // out identical with shadows on and off. That is the check doing
    // its job, not a renderer bug.
    lit.light = raycast::Vec3::new(-1.0, -0.8, 2.4);
    let mut plain = lit;
    plain.shadows = false;

    let with = raycast::render(&level, &lit);
    let without = raycast::render(&level, &plain);
    assert_ne!(with.pixels, without.pixels, "shadows changed nothing");

    let sum = |img: &raycast::Image| -> u64 { img.pixels.iter().map(|p| u64::from(*p)).sum() };
    assert!(
        sum(&with) < sum(&without),
        "shadows must darken the scene, not lighten it"
    );
}

#[test]
fn the_rim_puts_terrain_where_a_solid_only_cast_drew_none() {
    // An edge cell is half terrain: the ROM draws it, through band 31
    // in sis_1aa38, and the caster gives it the half of the square its
    // live corners span. Without that, race 1's paths to the goal came
    // out a cell narrower than the arcade's.
    //
    // A HOLE IN THE MIDDLE, not a cell stuck on the side. The caster
    // frames the scene by its own extent, so a cell added outside the
    // block zooms the camera out and LOWERS the lit count whatever it
    // drew. Punching the hole inside leaves the bounds alone.
    //
    // Pixels rather than triangles because the mesh is private.
    // Deleting the rim loop makes the two counts equal.
    let hole = Cell { row: 7, col: 7 };
    let mut plain = Level::new(16);
    plain.fill_cells(Cell { row: 4, col: 4 }, 6, 6, H).unwrap();
    plain.set_cell_heights(hole, [0; 4]).unwrap();

    let mut with_rim = plain.clone();
    // Two ADJACENT corners, which is the only shape race 1's rim
    // cells take: north and east, the pair along one square edge.
    with_rim.set_cell_heights(hole, [H, H, 0, 0]).unwrap();

    // COUNT TERRAIN, NOT BRIGHTNESS. A hole in a plate is floored by
    // the surrounding skirts, so the rim cell does not add lit area so
    // much as turn wall into ground, and a threshold on brightness
    // only tracks that while a wall happens to be dark. Once the
    // walls moved onto the arcade's warm ramp a wall turned away from
    // the light summed to 221 where the brown had summed to 66, and
    // the two counts came out equal at 5254 with nothing wrong.
    //
    // Flat fills, so the two materials stay apart: terrain is neutral
    // and a wall is not, but an outline is neutral on both.
    let mut opts = small();
    opts.pattern = false;
    let a = raycast::render(&plain, &opts);
    let b = raycast::render(&with_rim, &opts);
    assert_eq!(a.pixels.len(), b.pixels.len());

    let ground = |img: &raycast::Image| {
        let background = &img.pixels[0..3];
        img.pixels
            .chunks(3)
            .filter(|p| *p != background && p[0] == p[1] && p[1] == p[2])
            .count()
    };
    let (before, after) = (ground(&a), ground(&b));
    assert!(
        after > before,
        "the rim cell drew nothing: {before} ground pixels before, {after} after"
    );
}

#[test]
fn sixteen_rays_a_pixel_puts_tones_on_an_edge_that_one_ray_cannot() {
    // Atari's own sampling: the GDC postmortem gives the pipeline as a
    // height field ray traced at 16 rays a pixel, then cut into
    // stamps, so the ROM's art IS an antialiased render and the
    // course edge in it is a smooth scallop rather than a staircase.
    //
    // One ray a pixel can only ever write a surface tone or the
    // background, so the silhouette has no intermediate tones at all.
    // Averaging 16 puts them there. Counting DISTINCT tones is what
    // makes this fail if `samples` stops being read: the two renders
    // would then be identical.
    let mut level = Level::new(16);
    level.fill_cells(Cell { row: 3, col: 3 }, 8, 8, H).unwrap();

    let one = raycast::Options {
        samples: 1,
        ..small()
    };
    let many = raycast::Options {
        samples: 4,
        ..small()
    };

    let tones = |img: &raycast::Image| -> usize {
        let mut seen = std::collections::HashSet::new();
        for p in img.pixels.chunks(3) {
            seen.insert([p[0], p[1], p[2]]);
        }
        seen.len()
    };

    let flat = tones(&raycast::render(&level, &one));
    let smooth = tones(&raycast::render(&level, &many));
    assert!(
        smooth > flat,
        "16 rays a pixel added no tones: {flat} distinct with one ray, {smooth} with sixteen"
    );
}

#[test]
fn flat_ground_leaves_room_for_a_slope_to_be_brighter() {
    // THE DEFAULT LIGHT MUST NOT STAND OVERHEAD. With it near the
    // zenith, a flat plate takes almost the full lambert term and
    // every slope on the course can only come out DARKER than the
    // ground around it. The arcade's art never does that: its
    // pyramids put a white face against mid gray ground, so the
    // light has to leave headroom above flat.
    //
    // This fails on the light this test was written against,
    // (-0.4, -0.5, 1.0), which sat 0.84 of the way up and rendered
    // flat ground at 84% with only 16% left for anything facing the
    // light. It is the whole reason this render had no contrast.
    let opts = small();
    // Straight up dotted with the normalized light is just how far up
    // the light stands, which is the whole quantity in question.
    let l = opts.light;
    let rise = l.z / (l.x * l.x + l.y * l.y + l.z * l.z).sqrt();
    let flat = opts.ambient + (1.0 - opts.ambient) * rise.max(0.0);
    assert!(
        flat < 0.75,
        "flat ground renders at {flat:.2} of full, leaving a slope \
         facing the light only {:.2} to be brighter by",
        1.0 - flat
    );

    // And the headroom has to be reachable: a face tilted toward the
    // light by a cell's own slope must actually read brighter than
    // the plate it sits on, not merely be allowed to.
    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 18, 16, H)
        .unwrap();
    let plate = raycast::render(&level, &opts);

    // A TENT, NOT A BLOCK. Filling a rectangle at one height gives a
    // flat top on vertical sides, and neither of those is tilted
    // toward anything: the first draft of this check raised a 2x2
    // block and compared equal, because a prism has no slope on it.
    // A ridge that climbs and then falls across the columns has to
    // put one of its two faces toward the light whichever way the
    // light happens to point.
    let mut tent = Level::new(24);
    for c in 0..16i32 {
        let rise = 8 * c.min(15 - c);
        tent.fill_cells(Cell { row: 2, col: 2 + c }, 18, 1, H + rise as i16)
            .unwrap();
    }
    let bumped = raycast::render(&tent, &opts);

    let brightest = |img: &raycast::Image| {
        img.pixels
            .chunks(3)
            .map(|p| u32::from(p[0]) + u32::from(p[1]) + u32::from(p[2]))
            .max()
            .unwrap_or(0)
    };
    assert!(
        brightest(&bumped) > brightest(&plate),
        "a raised bump's lit face is no brighter ({}) than the flat \
         plate's ({})",
        brightest(&bumped),
        brightest(&plate)
    );
}

#[test]
fn a_face_turned_to_the_light_reaches_white() {
    // THE BASE COLOR MUST LEAVE WHITE REACHABLE. The arcade draws a
    // pyramid's lit face at a full 255, and a surface can only get
    // there if the color it starts from is white: the light's term
    // tops out at 1.0 and multiplies, so a base of 0.74 caps the
    // whole render at 189 and the brightest thing on a course comes
    // out a mid gray.
    //
    // A tent, as above, because a flat topped block has no face
    // turned toward anything.
    let mut tent = Level::new(24);
    for c in 0..16i32 {
        let rise = 8 * c.min(15 - c);
        tent.fill_cells(Cell { row: 2, col: 2 + c }, 18, 1, H + rise as i16)
            .unwrap();
    }

    let img = raycast::render(&tent, &small());
    let peak = img
        .pixels
        .chunks(3)
        .map(|p| u32::from(p[0]).min(u32::from(p[1])).min(u32::from(p[2])))
        .max()
        .unwrap_or(0);
    assert!(
        peak > 200,
        "the brightest face on a ridge reaches only {peak}, so nothing \
         in a render can be drawn in the white the arcade's lit faces \
         are"
    );
}

#[test]
fn a_shadow_leaves_a_face_brighter_than_one_turned_away() {
    // THREE LEVELS, NOT TWO. Cutting the diffuse term to zero in a
    // shadow puts a shadowed face on exactly the ambient floor, which
    // is where a face turned away from the light already sits, so a
    // render can only ever draw two wall shades. The arcade draws
    // three, and a pixel by pixel pairing of the map against our own
    // render says a shadowed wall is the middle one.
    //
    // A plate with a pillar standing on it, so the pillar's shadow
    // falls on terrain whose own facing is unchanged: the only thing
    // separating the two readings of a pixel here is the shadow ray.
    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 18, 16, H)
        .unwrap();
    level
        .fill_cells(Cell { row: 8, col: 8 }, 4, 4, H + 120)
        .unwrap();

    // Flat fills only: the outlined diamonds would otherwise supply
    // plenty of pixels darker than ambient that have nothing to do
    // with a shadow.
    let mut opts = small();
    opts.pattern = false;
    let shadowed = raycast::render(&level, &opts);
    opts.shadows = false;
    let plain = raycast::render(&level, &opts);

    // Ground is white based, so a neutral pixel's value IS its share
    // of full light. A wall is warm and would not read that way.
    let floor = (small().ambient * 255.0).round() as u32;
    let (mut count, mut darkest) = (0usize, u32::MAX);
    for (a, b) in shadowed.pixels.chunks(3).zip(plain.pixels.chunks(3)) {
        if a == b || a[0] != a[1] || a[1] != a[2] {
            continue;
        }
        count += 1;
        darkest = darkest.min(u32::from(a[0]));
    }

    assert!(
        count > 200,
        "the pillar casts no shadow worth measuring: {count} pixels of \
         ground changed when shadows were switched on"
    );
    assert!(
        darkest > floor,
        "a shadowed face renders at {darkest}, at or under the {floor} \
         a face turned away from the light gets, so the two cannot be \
         told apart"
    );
}

#[test]
fn a_wall_shifts_hue_down_its_ramp_as_the_arcade_does() {
    // THE BANDING CHANGES HUE, NOT JUST VALUE. The map's skirts run
    // 255/238/0, 238/119/0 and 170/51/0: red falls by a sixth across
    // the whole run while green falls to a fifth. One base color times
    // the light cannot do that, because a multiply holds every ratio
    // between the channels fixed, and the brown this replaces had
    // green at 0.68 of red on its lit band and on its dark one alike.
    //
    // One ray a pixel and flat fills, so every wall pixel is a point
    // on the ramp rather than a blend of one with the sky.
    let mut opts = small();
    opts.pattern = false;
    opts.samples = 1;
    let img = raycast::render(&built(), &opts);

    let background = &img.pixels[0..3];
    let walls: Vec<&[u8]> = img
        .pixels
        .chunks(3)
        .filter(|p| *p != background && p[0] != p[1])
        .collect();
    assert!(
        walls.len() > 200,
        "only {} wall pixels to read a ramp off",
        walls.len()
    );

    let lit = walls.iter().max_by_key(|p| p[0]).unwrap();
    let away = walls.iter().min_by_key(|p| p[0]).unwrap();
    let green = |p: &[u8]| f64::from(p[1]) / f64::from(p[0]).max(1.0);
    assert!(
        green(lit) - green(away) > 0.30,
        "a wall's lit band holds green at {:.2} of red and its dark \
         band at {:.2}, so the two differ only in value: {lit:?} \
         against {away:?}",
        green(lit),
        green(away)
    );
}

#[test]
fn a_skirt_spends_a_quarter_of_a_band_on_its_line() {
    // THE MAP RULES ITS SKIRTS ON A RIGID GRID: six pixels of face
    // and a two pixel line, over and over, with not one wall pixel
    // at an x of 7 or 0 modulo 8 anywhere in race 1. Our bands were
    // a half unit block starting at each integer, which drew the line
    // at half the wall's width and a quarter unit off the facet
    // boundary it belongs on.
    //
    // Two renders name the wall exactly: with the pattern off every
    // wall pixel is a warm ramp color, so a pixel that turns neutral
    // once the pattern is on turned into a line.
    let mut opts = raycast::Options {
        cell_pixels: Some(16.0),
        samples: 1,
        pattern: false,
        ..raycast::Options::default()
    };
    let flat = raycast::render(&built(), &opts);
    opts.pattern = true;
    let marked = raycast::render(&built(), &opts);

    let background = &flat.pixels[0..3];
    let (mut face, mut line) = (0usize, 0usize);
    for (f, m) in flat.pixels.chunks(3).zip(marked.pixels.chunks(3)) {
        if f == background || f[0] == f[1] {
            continue;
        }
        if m[0] == m[1] && m[1] == m[2] {
            line += 1;
        } else {
            face += 1;
        }
    }

    assert!(face + line > 2000, "only {} wall pixels", face + line);
    let share = line as f64 / (face + line) as f64;
    assert!(
        (0.18..0.32).contains(&share),
        "a skirt spends {:.0}% of itself on its lines, where the \
         arcade spends 25%: {line} line pixels against {face} of face",
        100.0 * share
    );
}

/// THE RAMP'S STOPS ARE WHERE THE LIGHT PUTS THEM.
///
/// WALL_RAMP maps a shade to one of the arcade's three skirt pens,
/// and its stops were solved for one ambient and one sun. Move either
/// and every wall state slides off them. The hue check above survives
/// that, because it only asks which end is which: with the sun raised
/// and the stops left behind it passed while a lit wall was coming
/// out orange.
///
/// So this asks for the pens themselves, which ties the stops, the
/// ambient and the light together. Change one alone and the wall
/// facing the light stops short of the yellow.
#[test]
fn a_wall_reaches_the_pens_at_both_ends_of_its_ramp() {
    let mut opts = small();
    opts.pattern = false;
    opts.samples = 1;
    let img = raycast::render(&built(), &opts);

    let background = &img.pixels[0..3];
    let walls: Vec<&[u8]> = img
        .pixels
        .chunks(3)
        .filter(|p| *p != background && p[0] != p[1])
        .collect();
    assert!(
        walls.len() > 200,
        "only {} wall pixels to read a ramp off",
        walls.len()
    );

    let reached = |pen: [u8; 3]| walls.iter().any(|p| p[0] == pen[0] && p[1] == pen[1]);
    let brightest = walls.iter().max_by_key(|p| p[0]).unwrap();
    assert!(
        reached([255, 238, 0]),
        "no wall reaches the arcade's yellow; the brightest is \
         {brightest:?}, so the ramp's top stop sits above anything \
         this light puts on a wall"
    );
    let darkest = walls.iter().min_by_key(|p| p[0]).unwrap();
    assert!(
        reached([170, 51, 0]),
        "no wall reaches the arcade's dark orange; the darkest is \
         {darkest:?}, so the ramp's bottom stop sits below the ambient"
    );
}

/// A PICK NAMES WHAT THE RAY REACHED FIRST, NOT WHAT IS UNDER IT.
///
/// The point of recording this in the caster rather than inverting the
/// projection later is that a facet, the skirt hanging off its rim and
/// a rail standing over it all land on the same screen pixels and
/// differ only in depth. So this puts a rail over known ground and
/// asks three things of the buffer: that every colored pixel names
/// something, that the pixels the rail drew come back as that rail,
/// and that ground is still named behind and beside it.
#[test]
fn a_pick_names_the_rail_in_front_and_the_ground_behind() {
    use level_editor_core::pipe::{Anchor, Pipe};
    use level_editor_core::raycast::Pick;

    let mut level = built();
    level
        .add_pipe(Pipe::new(vec![Anchor::at(6, 3), Anchor::at(10, 5)]).expect("a rail"))
        .expect("a rail on the built level");

    let mut opts = small();
    opts.samples = 1;
    opts.pick = true;
    let img = raycast::render(&level, &opts);

    assert_eq!(
        img.picks.len(),
        (img.width * img.height) as usize,
        "the pick buffer does not cover the picture"
    );

    let background = &img.pixels[0..3];
    let mut named = 0;
    let mut unnamed = 0;
    for (i, p) in img.pixels.chunks(3).enumerate() {
        if p == background {
            continue;
        }
        if img.picks[i].is_some() {
            named += 1;
        } else {
            unnamed += 1;
        }
    }
    assert!(named > 500, "only {named} drawn pixels name anything");
    assert_eq!(unnamed, 0, "{unnamed} drawn pixels name nothing");

    let rails = img
        .picks
        .iter()
        .filter(|p| matches!(p, Some(Pick::Rail(0))))
        .count();
    assert!(rails > 50, "the rail owns only {rails} pixels");

    let tops = img
        .picks
        .iter()
        .filter(|p| matches!(p, Some(Pick::Top(_))))
        .count();
    assert!(
        tops > rails * 4,
        "the ground owns {tops} pixels against the rail's {rails}, so the \
         rail is hiding the surface rather than standing on it"
    );
}
