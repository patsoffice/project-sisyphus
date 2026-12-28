//! A ray caster, to see what a level will look like.
//!
//! A PREVIEW, NOT THE TILE PIPELINE, and the distinction decides what
//! is allowed in here. The eventual atlas renderer must make a cell's
//! pixels a pure function of that cell's own corner heights, or the
//! slice cannot dedup into a tile vocabulary; so it may have no cast
//! shadows and nothing else position-dependent. This one answers a
//! different question, "does the level I just built look right", and
//! a cast shadow helps answer it. Keep them separate.
//!
//! THE PROJECTION IS DERIVED, not copied. For an orthographic camera
//! at elevation phi above the horizon, a square on the ground keeps
//! its horizontal extent and has its vertical extent scaled by
//! sin(phi), so turned 45 degrees to the view it reads as a diamond of
//! ratio 1/sin(phi). Marble Madness draws 2:1 diamonds, so
//! sin(phi) = 1/2 and phi is 30 degrees. True isometric would be
//! sin(phi) = 1/sqrt(3), phi 35.26, and is NOT what this game uses.

use crate::decal::{self, Decal};
use crate::lattice::{self, Cell, Corner};
use crate::level::{CellKind, Level, VOID};
use crate::pipe::{self, Anchor};

/// Elevation above the horizon that makes a ground square read as a
/// 2:1 diamond.
pub const ELEVATION_DEG: f64 = 30.0;
/// Azimuth: the camera faces a corner of the world grid.
pub const AZIMUTH_DEG: f64 = 45.0;

/// How much world height one unit of the format's height makes.
///
/// MEASURED, and `docs/level-format.md` is where. `sis_rground`
/// multiplies a corner height by `$10000`, which is the published unit
/// exactly, and the publish puts eight published units in a tile. So a
/// corner height is one eighth of a cell and eight of them make one
/// cell of world height.
///
/// It read 64 for as long as the ratio was taken as unmeasured, which
/// drew every level eight times flatter than the hardware does.
pub const HEIGHT_UNIT: f64 = 8.0;

/// Rays a pixel, as the side of a square grid. 4 gives 16.
///
/// ATARI'S NUMBER, not a quality setting picked here. Cerny's GDC
/// postmortem states the pipeline outright: define a height field,
/// ray trace 16 rays a pixel on a VAX minicomputer, touch up by hand,
/// then derive the stamp library from the render and burn it. The
/// tiles in the ROM ARE that render, so the sampling is part of what
/// the art looks like rather than a knob over it.
pub const SAMPLE_GRID: u32 = 4;

/// How much of the direct light a cast shadow leaves behind.
///
/// A SHADOWED FACE AND A FACE TURNED AWAY ARE NOT THE SAME SHADE IN
/// THE ARCADE'S ART, and cutting the diffuse term to zero made them
/// one. The map paints a wall in three warm pens and each carries its
/// own gray outline: yellow with 70, orange with 33, dark orange with
/// 24. Pairing the map against our own render pixel by pixel says what
/// the three are: a wall turned away from the light is the dark orange
/// (98% of 17,258 px), a lit wall is the yellow (65% of 12,943), and a
/// wall our caster finds an occluder for is the orange (87% of 4,099).
/// So a shadow lands BETWEEN the other two, not on the bottom one.
///
/// THE AMBIENT FLOOR DECIDES HOW DARK A SHADOW CAN BE, not this. At
/// an ambient of 0.2 nothing in the picture could fall below 51 of
/// 255 whatever this held, and the arcade paints its cast shadows on
/// the checkered ground at 24 and 33. The first value here was 0.23,
/// solved off the wall outlines for a shadowed wall at 33/70 of a lit
/// one, and it was right about the walls and still left the ground
/// shadows at 80. They have to come down together: see the ambient in
/// Options::default.
///
/// Scaling the diffuse term rather than the whole shade is what keeps
/// the picture monotone: a face barely turned toward the light fades
/// into one turned away as it should, instead of dropping through it.
pub const SHADOW: f64 = 0.08;

/// How far a platform's side wall drops, in cells.
///
/// Without walls a level renders as floating paper. The real art
/// draws a skirt under every rim, which is what makes a platform read
/// as solid, and this is that skirt as geometry.
pub const SKIRT: f64 = 3.0;

#[derive(Clone, Copy, Debug)]
pub struct Vec3 {
    pub x: f64,
    pub y: f64,
    pub z: f64,
}

impl Vec3 {
    pub const fn new(x: f64, y: f64, z: f64) -> Self {
        Self { x, y, z }
    }

    fn add(self, o: Self) -> Self {
        Self::new(self.x + o.x, self.y + o.y, self.z + o.z)
    }

    fn sub(self, o: Self) -> Self {
        Self::new(self.x - o.x, self.y - o.y, self.z - o.z)
    }

    fn scale(self, k: f64) -> Self {
        Self::new(self.x * k, self.y * k, self.z * k)
    }

    fn dot(self, o: Self) -> f64 {
        self.x * o.x + self.y * o.y + self.z * o.z
    }

    fn cross(self, o: Self) -> Self {
        Self::new(
            self.y * o.z - self.z * o.y,
            self.z * o.x - self.x * o.z,
            self.x * o.y - self.y * o.x,
        )
    }

    fn norm(self) -> Self {
        let len = self.dot(self).sqrt();
        if len == 0.0 {
            self
        } else {
            self.scale(1.0 / len)
        }
    }
}

/// What to draw and how.
#[derive(Clone, Copy, Debug)]
pub struct Options {
    pub width: u32,
    pub height: u32,
    /// Fraction of full brightness a surface gets with the light
    /// behind it. Not zero, so the dark side reads as shape rather
    /// than as a hole.
    pub ambient: f64,
    /// Cast shadows. A second ray per hit; fine here, and forbidden in
    /// the atlas renderer for the reason in this module's header.
    pub shadows: bool,
    /// Where the light comes FROM, in world space.
    pub light: Vec3,
    pub height_unit: f64,
    /// Rays a pixel, as a square grid: 4 means Atari's 16. Lower it
    /// only to draft, never to judge an edge against the arcade.
    pub samples: u32,
    pub skirt: f64,
    /// Draw tiles as outlined diamonds and skirts as banded, which is
    /// what the arcade art does and what makes a render read as
    /// terrain rather than as a smooth sheet.
    pub pattern: bool,
    /// How many pixels wide to draw one cell, or `None` to scale the
    /// course to fill the image.
    ///
    /// SIXTEEN IS THE ARCADE'S OWN NUMBER, not a zoom setting: a cell
    /// is a diamond 16 pixels across and 8 tall, which is where the
    /// 2:1 ratio that fixes the camera's elevation comes from. Pass
    /// it and a render is directly comparable to the arcade's art,
    /// pixel for pixel, instead of only by eye. Filling the image is
    /// convenient for looking at a whole course at once, but it puts
    /// the output at whatever scale the course's extent implies, so
    /// nothing measured off it means anything to the reference.
    pub cell_pixels: Option<f64>,
    /// Record what the ray through each pixel's center struck, in
    /// `Image::picks`. Off by default: it costs an allocation the size
    /// of the picture and nothing that only wants the picture needs it.
    pub pick: bool,
}

impl Default for Options {
    fn default() -> Self {
        Self {
            width: 640,
            height: 480,
            // ENOUGH THAT A WALL FACING AWAY STILL SHOWS ITS EDGES,
            // AND NO MORE. This is the floor under everything, so it
            // is also the darkest the picture can go: at 0.2 a cast
            // shadow could not fall below 51 of 255, and the arcade
            // paints its ground shadows at 24 and 33.
            //
            // Dropping it alone darkens the lit ground with it, so
            // the light stands a little higher to put back what the
            // floor gave up. Over the pyramid field the pair of
            // checker grays then comes out 150 and 183, against the
            // 150 and 180 the art has.
            ambient: 0.09,
            shadows: true,
            // MEASURED OFF THE ARCADE'S PYRAMIDS, which are the best
            // light gauge in the map: each has one face at full white
            // and the opposite face near black, with flat ground
            // sitting between them around 180.
            //
            // Solve those three for a lambert term over this ambient
            // and the light stands about 44 degrees up, which fixes z
            // at 1.35 against a horizontal of (1, -1).
            //
            // It was 1.13 while the ambient was 0.2. Lowering that
            // floor far enough to let a shadow reach the values the
            // art uses took the lit ground down with it, and raising
            // the sun is what puts that back: a flat top faces the
            // light more squarely than anything else in the picture,
            // so it gains the most from the climb.
            //
            // The azimuth is what puts the white on a
            // pyramid's LEFT face, as the arcade does.
            //
            // The old (-0.4, -0.5, 1.0) was nearly overhead: 0.84 of
            // the way up, so flat ground rendered at 84% and every
            // slope could only come out DARKER than the ground it sat
            // on. That is why this render had no contrast and no
            // shadow worth seeing, and it is the one thing the
            // arcade's art never does.
            light: Vec3::new(1.0, -1.0, 1.35),
            height_unit: HEIGHT_UNIT,
            samples: SAMPLE_GRID,
            skirt: SKIRT,
            pattern: true,
            cell_pixels: None,
            pick: false,
        }
    }
}

/// An RGB image, row major.
pub struct Image {
    pub width: u32,
    pub height: u32,
    pub pixels: Vec<u8>,
    /// What the ray through each pixel's center struck, in the same
    /// order as `pixels`. Empty unless `Options::pick` asked for it.
    pub picks: Vec<Option<Pick>>,
    /// WHERE on the course that ray landed, in world units, for the
    /// same pixels as `picks`.
    ///
    /// THE FACET CANNOT ANSWER THIS. A facet's middle is a CELL'S
    /// CORNER, equidistant from the four cells that seat it, so a pick
    /// naming the facet leaves the cell a four way tie. Anything
    /// addressed by cell, which is every decal, needs the point the
    /// ray actually reached.
    pub spots: Vec<Option<(f32, f32)>>,
}

/// What a ray struck, named as something a level can be edited
/// through rather than as geometry.
///
/// AN EDITOR HAS TO HIT TEST WHAT IT DREW, NOT WHAT IT MEANT TO.
/// Inverting the projection to turn a click back into a facet answers
/// for flat ground and lies everywhere else: it cannot tell a facet
/// from the skirt hanging off it, or from the rail standing in front
/// of it, because those three are at the same place on screen and
/// differ only in what the ray reached first. The caster already knows
/// which triangle it hit, so this is that answer kept rather than a
/// second one derived from the picture.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Pick {
    /// The walkable diamond at this facet.
    Top(Corner),
    /// The skirt hanging off this facet's rim.
    Wall(Corner),
    /// A rail, by its index among the level's runs.
    Rail(usize),
}

/// Which part of the terrain a triangle is, which decides the pattern
/// drawn on it as well as its color.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Face {
    /// A cell's walkable surface. Drawn as a diamond with an outlined
    /// rim, which is what the arcade art's platforms are.
    Top,
    /// The skirt hanging from a rim. Drawn with vertical banding, as
    /// the art's own skirts are.
    Wall,
    /// A rail. Drawn plain: a tube's shape comes from its curvature,
    /// and a diamond outline across one would read as damage.
    Pipe,
}

/// One triangle of terrain. Its `face` is what its color comes from,
/// so there is no color stored here to drift away from it.
#[derive(Clone, Copy)]
struct Tri {
    a: Vec3,
    ab: Vec3,
    ac: Vec3,
    normal: Vec3,
    face: Face,
    pick: Pick,
}

/// The camera's basis. Orthographic, so there is no eye point that
/// matters: every ray runs along `forward`.
struct Camera {
    right: Vec3,
    up: Vec3,
    forward: Vec3,
}

impl Camera {
    fn dimetric() -> Self {
        let phi = ELEVATION_DEG.to_radians();
        let az = AZIMUTH_DEG.to_radians();
        // Looking down at the scene from azimuth `az`, elevation `phi`.
        let forward = Vec3::new(-az.cos() * phi.cos(), -az.sin() * phi.cos(), -phi.sin()).norm();
        // Horizontal, perpendicular to the view: screen right.
        let right = Vec3::new(-az.sin(), az.cos(), 0.0).norm();
        let up = right.cross(forward).norm();
        Self { right, up, forward }
    }
}

/// Draw the level.
pub fn render(level: &Level, opts: &Options) -> Image {
    let cam = Camera::dimetric();
    let tris = build(level, opts);

    // Frame the geometry in the camera's own basis. A world bounding
    // box badly overestimates what an orthographic camera must fit for
    // a long diagonal field, which is the shape a level is.
    //
    // THE TERRAIN FRAMES THE PICTURE, NOT THE SKIRT. The walls now run
    // off the bottom deliberately, so fitting them too would shrink
    // the course to whatever fraction of the image the terrain is and
    // defeat the thing they were lengthened for.
    let mut lo = (f64::MAX, f64::MAX);
    let mut hi = (f64::MIN, f64::MIN);
    for t in tris.iter().filter(|t| t.face == Face::Top) {
        for p in [t.a, t.a.add(t.ab), t.a.add(t.ac)] {
            let u = p.dot(cam.right);
            let v = p.dot(cam.up);
            lo = (lo.0.min(u), lo.1.min(v));
            hi = (hi.0.max(u), hi.1.max(v));
        }
    }

    let mut pixels = vec![0u8; opts.width as usize * opts.height as usize * 3];
    if tris.is_empty() {
        paint_background(&mut pixels);
        return Image {
            width: opts.width,
            height: opts.height,
            pixels,
            picks: Vec::new(),
            spots: Vec::new(),
        };
    }

    // One world-units-per-pixel for both axes, so nothing is stretched.
    let margin = 1.04;
    let span_u = (hi.0 - lo.0).max(1e-6) * margin;
    let span_v = (hi.1 - lo.1).max(1e-6) * margin;
    let scale = match opts.cell_pixels {
        // MEASURED OFF THE LATTICE, not derived from the camera's
        // angles. One column step is one cell across, so projecting
        // that step and dividing says what a pixel is worth, and it
        // stays right if the azimuth is ever rephrased.
        Some(px) if px > 0.0 => {
            let step = Vec3::new(-1.0, 1.0, 0.0);
            step.dot(cam.right).abs() / px
        }
        _ => (span_u / f64::from(opts.width)).max(span_v / f64::from(opts.height)),
    };
    let mid = ((lo.0 + hi.0) / 2.0, (lo.1 + hi.1) / 2.0);

    let light = opts.light.norm();
    let view = Index::build(&tris, cam.right, cam.up, scale);
    // A SECOND INDEX, along the light. Shadow rays do not run parallel
    // to the camera, so the view's buckets say nothing about them; an
    // index in the light's own basis makes them the same bucketed walk
    // rather than a sweep over every triangle.
    let shadow = opts.shadows.then(|| {
        let (r, u) = basis_for(light);
        Index::build(&tris, r, u, scale)
    });
    let scene = Scene {
        tris: &tris,
        light,
        // ONE HALF VECTOR FOR THE WHOLE PICTURE. The camera is
        // orthographic and the light is directional, so the direction
        // that mirrors the light into the eye is the same at every
        // pixel and there is nothing per sample to compute.
        half: light.sub(cam.forward.norm()).norm(),
        shadow: shadow.as_ref(),
        decals: level.decals(),
    };

    // SIXTEEN RAYS A PIXEL, which is Atari's own number. The GDC
    // postmortem's "Concept" slide gives the pipeline as: define a
    // height field, ray trace 16 rays a pixel on a VAX minicomputer,
    // touch up by hand; then derive the stamp library from the result
    // and burn it. The art in the ROM is this render, so matching it
    // means matching the sampling.
    //
    // It is what makes the course EDGE read right. At one ray a pixel
    // a boundary running along the lattice comes out a hard staircase;
    // the arcade's is a smooth scallop, and the difference is nothing
    // but these samples. A 4 by 4 grid, offset to miss the pixel
    // center, so a sample never lands exactly on a cell boundary.
    let grid = opts.samples.max(1);
    let step = 1.0 / f64::from(grid);
    // THE CENTER SAMPLE ANSWERS FOR THE PIXEL. The grid is offset to
    // miss the center, so there is no ray exactly through it; this is
    // the nearest one, and at one ray a pixel it is the only one. A
    // majority over the samples would be a different answer at an edge
    // and the same one everywhere else, for sixteen times the
    // bookkeeping.
    let center = grid / 2;
    let mut picks = if opts.pick {
        vec![None; opts.width as usize * opts.height as usize]
    } else {
        Vec::new()
    };
    let mut spots = if opts.pick {
        vec![None; opts.width as usize * opts.height as usize]
    } else {
        Vec::new()
    };
    for py in 0..opts.height {
        for px in 0..opts.width {
            let mut acc = [0.0f64; 3];
            for sy in 0..grid {
                for sx in 0..grid {
                    let ox = (f64::from(sx) + 0.5) * step - 0.5;
                    let oy = (f64::from(sy) + 0.5) * step - 0.5;
                    let u =
                        mid.0 + (f64::from(px) - f64::from(opts.width) / 2.0 + 0.5 + ox) * scale;
                    let v =
                        mid.1 - (f64::from(py) - f64::from(opts.height) / 2.0 + 0.5 + oy) * scale;
                    let origin = cam
                        .right
                        .scale(u)
                        .add(cam.up.scale(v))
                        .sub(cam.forward.scale(1e6));

                    let hit = view.trace(&tris, origin, cam.forward);
                    if opts.pick && sx == center && sy == center {
                        let at = py as usize * opts.width as usize + px as usize;
                        picks[at] = hit.as_ref().map(|(t, _)| tris[*t].pick);
                        spots[at] = hit.as_ref().map(|(_, p)| (p.x as f32, p.y as f32));
                    }
                    let color = match hit {
                        Some((t, point)) => shade(&tris[t], point, cam.forward, opts, &scene),
                        None => BACKGROUND,
                    };
                    for c in 0..3 {
                        acc[c] += color[c];
                    }
                }
            }

            let n = f64::from(grid * grid);
            let at = (py as usize * opts.width as usize + px as usize) * 3;
            for c in 0..3 {
                pixels[at + c] = ((acc[c] / n).clamp(0.0, 1.0) * 255.0).round() as u8;
            }
        }
    }

    Image {
        width: opts.width,
        height: opts.height,
        pixels,
        picks,
        spots,
    }
}

/// The void behind the level. Near black, like the reference art's
/// own background, but not quite, so a silhouette still reads.
const BACKGROUND: [f64; 3] = [0.055, 0.055, 0.09];

fn paint_background(pixels: &mut [u8]) {
    for (i, byte) in pixels.iter_mut().enumerate() {
        *byte = (BACKGROUND[i % 3] * 255.0).round() as u8;
    }
}

/// Everything a shaded point needs that is not the point: one per
/// render, built once and borrowed by every ray.
///
/// Gathered into a struct when the decals arrived and `shade` reached
/// eight arguments. They belong together anyway: each is scene wide
/// and constant for the whole picture, where `tri`, `point` and the
/// view direction change per ray.
struct Scene<'a> {
    tris: &'a [Tri],
    light: Vec3,
    /// Halfway between the light and the eye: the direction a surface
    /// has to face to mirror one into the other.
    half: Vec3,
    shadow: Option<&'a Index>,
    decals: &'a [Decal],
}

fn shade(tri: &Tri, point: Vec3, view: Vec3, opts: &Options, scene: &Scene<'_>) -> [f64; 3] {
    let light = scene.light;
    // TWO SIDED, BUT ORIENTED TO THE CAMERA AND NOT THE LIGHT. A
    // triangle's winding decides its normal's sign, and a wall's can
    // point either way, so the normal has to be flipped to face the
    // viewer before it means anything.
    //
    // An earlier version took the magnitude of N . L instead, which
    // lights a surface from BOTH sides: with the sun behind a
    // platform, the faces turned away from it came out bright. The
    // shadow ray then darkened them again and the picture looked
    // right, which is how the bug survived being looked at once.
    let mut n = tri.normal;
    if n.dot(view) > 0.0 {
        n = n.scale(-1.0);
    }
    let mut diffuse = n.dot(light).max(0.0);
    let mut occluded = false;

    if let Some(index) = scene.shadow
        && diffuse > 0.0
    {
        // STEP OFF ALONG THE LIGHT, not along the normal. The normal's
        // sign depends on winding, and a wall's may point either way,
        // so offsetting by it can push the origin INTO the surface and
        // make every lit pixel shadow itself. The light direction is
        // where the ray is going, so it is always the right way out.
        let from = point.add(light.scale(1e-3));
        if index.occluded(scene.tris, from, light) {
            occluded = true;
            diffuse *= SHADOW;
        }
    }

    // AMBIENT IS WHY A FACE TURNED AWAY IS NOT BLACK. With one light,
    // everything facing away would otherwise be the background color
    // and the level would read as holes rather than as relief. It is
    // the floor a shadow falls toward and never reaches, since `SHADOW`
    // scales the diffuse term alone.
    let mut lit = opts.ambient + (1.0 - opts.ambient) * diffuse;

    // A HIGHLIGHT, AND ONLY ON A RAIL. The arcade's terrain is matte:
    // every pen on a platform is its own ramp times the light, and a
    // sheen there would wash out the banding the stamps get cut from.
    // Its rails are not, and the top of the pipe ramp is where that
    // shows.
    //
    // KILLED BY SHADOW, like the diffuse term. A rail under a
    // platform's shadow with a highlight still on it reads as lit from
    // somewhere there is no light.
    if matches!(tri.face, Face::Pipe) && !occluded {
        lit = (lit + PIPE_GLOSS * n.dot(scene.half).max(0.0).powi(PIPE_SHINE)).min(1.0);
    }

    let mark = if opts.pattern {
        pattern(tri.face, point, n)
    } else {
        Mark::Face
    };
    let surface = match mark {
        // AN OUTLINE IS NEUTRAL WHATEVER IT IS RULED AROUND. The
        // arcade's walls are warm and the lines between their bands
        // are not: the map pairs yellow with a gray 70, orange with 33
        // and dark orange with 24, and this puts those at 79, 37 and
        // 24 without a wall pen in sight. Carrying the face's own
        // color down into its outline instead would make a lit wall's
        // line the orange one pen below it, which is the pen Atari
        // reserves for a wall in shadow.
        Mark::Outline => {
            let k = lit * OUTLINE;
            [k, k, k]
        }
        Mark::Face => sample(ramp(tri.face), lit),
    };

    // PAINT GOES OVER THE WHOLE SURFACE, outline included. A decal is
    // art laid on the ground, not a second kind of face, so the
    // diamonds show around it and nothing of them through it.
    //
    // TOPS ONLY, FOR NOW. A wall is banded along one horizontal axis
    // and a decal is placed by both, so putting one on a skirt needs
    // the wall's own surface coordinates worked out first. The
    // arcade's rails sit on rims, and those are geometry here rather
    // than paint, so nothing yet needs it.
    if tri.face != Face::Top {
        return surface;
    }
    match decal::paint(scene.decals, point.x, point.y) {
        Some(p) => {
            let k = if p.lit { lit } else { 1.0 };
            [0, 1, 2].map(|i| surface[i] * (1.0 - p.alpha) + p.color[i] * k * p.alpha)
        }
        None => surface,
    }
}

/// The color a ramp carries at this share of full light.
///
/// Stops are in order and the ends clamp, so a face lit past the top
/// stop or darker than the bottom one keeps that stop's color rather
/// than running off into a pen the hardware has no entry for.
fn sample(stops: &[(f64, [f64; 3])], lit: f64) -> [f64; 3] {
    let mut prev = *stops.first().expect("a ramp has stops");
    if lit <= prev.0 {
        return prev.1;
    }
    for &(at, color) in &stops[1..] {
        if lit < at {
            let span = at - prev.0;
            let t = if span > 0.0 {
                ((lit - prev.0) / span).clamp(0.0, 1.0)
            } else {
                1.0
            };
            return [0, 1, 2].map(|i| prev.1[i] + (color[i] - prev.1[i]) * t);
        }
        prev = (at, color);
    }
    prev.1
}

/// Any two axes perpendicular to `forward`, for an index's own basis.
fn basis_for(forward: Vec3) -> (Vec3, Vec3) {
    // Pick the world axis least aligned with `forward`, so the cross
    // product is never near zero.
    let seed = if forward.z.abs() < 0.9 {
        Vec3::new(0.0, 0.0, 1.0)
    } else {
        Vec3::new(1.0, 0.0, 0.0)
    };
    let right = seed.cross(forward).norm();
    (right, right.cross(forward).norm())
}

/// Top surfaces. Gray, as the reference art's platforms are.
///
/// WHITE, AND NEUTRAL, BECAUSE THE LIGHT DOES THE DARKENING. Three
/// readings off the arcade map agree on it: flat ground at 180, a
/// pyramid's lit face at full 255, its opposite at about 60. Under
/// this ambient and light those are 0.70, 1.0 and 0.2 of the base,
/// which puts the base at 255 and nowhere else.
///
/// The 0.74 this replaces capped flat ground at 132 and the brightest
/// pixel anywhere at 189, so no surface could reach the white the
/// arcade's lit faces are drawn in. The slight blue in it went too:
/// the map's terrain pens are all neutral, 150 and 180 and 90 and 70
/// with equal channels.
///
/// Two stops from black to white is the plain multiply this grew out
/// of: sampled at `lit` it returns `lit` in all three channels.
const TOP_RAMP: [(f64, [f64; 3]); 2] = [(0.0, [0.0; 3]), (1.0, [1.0; 3])];

/// Side walls, on the arcade's own warm ramp.
///
/// A WALL'S BANDING CHANGES HUE, SO NO ONE COLOR TIMES THE LIGHT CAN
/// DRAW IT. The map spends three pens on a skirt and they are not a
/// value ramp: 255/238/0, 238/119/0 and 170/51/0. Red falls by a
/// sixth across the whole run while green falls to a fifth, which is
/// the shape of a fire ramp in a palette and not of anything a
/// multiply can reach. The brown this replaces had a lit wall at
/// 102/69/43 where the arcade has a saturated yellow, and scaling
/// that brown to the dark end gave an olive where the arcade has
/// orange.
///
/// Where the three stops sit comes from pairing our render against
/// the map, which puts a wall turned away from the light on the dark
/// orange, a wall in cast shadow on the orange, and a lit wall on the
/// yellow. Under the default light those three states land at 0.090,
/// 0.127 and 0.556 of full.
///
/// THE STOPS ARE WHERE THE LIGHT PUTS THEM, so they move when it
/// does: these were 0.20, 0.30 and 0.64 under an ambient of 0.2 and
/// a sun at 39 degrees. Lowering the floor and raising the sun shifts
/// every wall state down, and a stop left behind paints a lit wall
/// orange. Changing one without the other is what makes a skirt go
/// brown. A diagonal cut's wall falls between stops
/// and gets a blend, which is what keeps the skirt continuous rather
/// than quantizing it into three bands of its own.
const WALL_RAMP: [(f64, [f64; 3]); 3] = [
    (0.090, [0.667, 0.200, 0.000]),
    (0.127, [0.933, 0.467, 0.000]),
    (0.556, [1.000, 0.933, 0.000]),
];

/// A rail, on the arcade's own red.
///
/// SEVEN STOPS BECAUSE THE ART HAS SEVEN, all one hue and all the same
/// ramp: 120/32/32, 180/48/48, 210/56/56, 255/68/68, 255/102/102,
/// 255/153/153 and 255/204/204 over the practice race's rails. Red
/// saturates a third of the way up and the other two channels carry
/// the rest, which is what a tube's own curvature asks for: the
/// terminator wants a lot of range at the dark end and the highlight
/// wants a little at the top.
///
/// Hand drawn, every one of them, so this is a ramp fitted to a look
/// and not recovered from one. The stops are spaced the way the pixel
/// counts are: the two darkest pens carry most of the tube, because
/// most of a cylinder faces away from any one light.
const PIPE_RAMP: [(f64, [f64; 3]); 7] = [
    (0.00, [0.471, 0.125, 0.125]),
    (0.55, [0.706, 0.188, 0.188]),
    (0.78, [0.824, 0.220, 0.220]),
    (0.88, [1.000, 0.267, 0.267]),
    (0.94, [1.000, 0.400, 0.400]),
    (0.97, [1.000, 0.600, 0.600]),
    (1.00, [1.000, 0.800, 0.800]),
];

/// How tight a rail's highlight is, and how far up its ramp it pushes
/// the surface.
///
/// THE TOP TWO STOPS ARE A HIGHLIGHT AND NOTHING ELSE. Diffuse alone
/// never reached them: the brightest a rail came out was 255/94/94,
/// just short of the 255/102/102 stop, so the arcade's 255/153/153 and
/// 255/204/204 were pens our rails could not produce. Spending 46 and
/// 11 pixels on them across a whole course is what a specular stripe
/// costs, and a rail without one reads as matte plastic.
///
/// A STRIPE, BECAUSE A TUBE HERE HAS FLAT SIDES. It brightens
/// whichever ones face nearest the mirror direction, and the art has
/// a stripe too, because a hand drawn highlight is one. The exponent
/// only means something once there are enough sides to choose
/// between: see PIPE_SIDES. At twenty and 34 the stripe is a tenth of
/// the rail against the art's 7%, with 3% of it at the top pen.
///
/// A SHADOWED RAIL CATCHES NOTHING. The highlight is light arriving
/// by the same path the diffuse term uses, so whatever blocks one
/// blocks the other.
const PIPE_SHINE: i32 = 34;
const PIPE_GLOSS: f64 = 1.0;

/// The ramp a face is colored from.
fn ramp(face: Face) -> &'static [(f64, [f64; 3])] {
    match face {
        Face::Top => &TOP_RAMP,
        Face::Wall => &WALL_RAMP,
        Face::Pipe => &PIPE_RAMP,
    }
}

/// One edge of the dual surface, named by the two cell centers it
/// runs between. Cell coordinates are integers, so an edge two
/// polygons share keys to the same pair exactly, with no rounding.
type EdgeKey = ((i32, i32), (i32, i32));

/// One facet's surface, clipped: each vertex paired with the cell
/// center it was cut toward, which is what names the edges a skirt
/// hangs from.
type Surface = Vec<((i32, i32), Vec3)>;

/// Clip the square around one corner to the cells that are really
/// there, walking it counter clockwise.
///
/// `seat` is the four cells sharing that corner in counter clockwise
/// order, each as its center in cell coordinates and the height it
/// carries for the corner, or `None` where the cell is off the
/// lattice or holds void there.
///
/// CUT AT THE MIDPOINT, NOT ACROSS THE DIAGONAL. Joining the live
/// centers straight to each other slices the square corner to corner,
/// and that false edge is what curled the end of race 1's middle ramp
/// into a lip and hung it over nothing. The surface instead runs
/// HALFWAY toward a cell that is not there and stops, which is what
/// makes a clean half diamond.
///
/// The cut sits at the height of the live center it runs back from,
/// so the piece stays flat out to its edge rather than sagging toward
/// a neighbor that does not exist.
///
/// TWO LIVE CELLS FACING EACH OTHER GIVE A HEXAGON, not a bowtie: the
/// square with its two dead corners cut off, which is convex, so the
/// fan triangulates it correctly. An earlier guard dropped that case
/// as degenerate and punched diamond holes clean through race 1's
/// switchbacks, where a hairpin lays its two arms diagonally across a
/// corner and leaves exactly that pair.
///
/// Keys are DOUBLED cell coordinates, so a midpoint is still an exact
/// integer pair and two polygons naming one cut agree on it without
/// any rounding.
fn clip_square(seat: &[((i32, i32), Option<f64>); 4]) -> Vec<((i32, i32), Vec3)> {
    let mut poly: Vec<((i32, i32), Vec3)> = Vec::with_capacity(8);
    for i in 0..4 {
        let ((ax, ay), az) = seat[i];
        let ((bx, by), bz) = seat[(i + 1) % 4];
        if let Some(az) = az {
            poly.push((
                (ax * 2, ay * 2),
                Vec3::new(f64::from(ax), f64::from(ay), az),
            ));
        }
        // A side with one live end and one dead one is cut in half.
        let cut = match (az, bz) {
            (Some(z), None) | (None, Some(z)) => Some(z),
            _ => None,
        };
        if let Some(z) = cut {
            poly.push((
                (ax + bx, ay + by),
                Vec3::new(f64::from(ax + bx) / 2.0, f64::from(ay + by) / 2.0, z),
            ));
        }
    }
    poly
}

/// Turn the level into triangles.
///
/// EVERY LIVE CORNER CARRIES A VERTEX, edge cells included. This used
/// to draw solid cells only and then bolt a hand written rim rule on
/// the side, which guessed a silhouette and admitted in its own
/// comment that race 1's ramps came out thin against the arcade. The
/// dual surface needs no such rule: an edge cell contributes the
/// corners it has and withholds the ones it does not, so a polygon
/// short of a vertex IS the half diamond at the course edge, and the
/// skirt falls where only one polygon names an edge.
///
/// `solid` survives only to set the floor, which wants a height that
/// is really terrain rather than a void zero.
fn build(level: &Level, opts: &Options) -> Vec<Tri> {
    let solid: Vec<Cell> = level
        .lattice()
        .cells()
        .filter(|c| level.cell_kind(*c) == Ok(CellKind::Solid))
        .collect();
    if solid.is_empty() {
        return Vec::new();
    }

    // Heights sit far from zero (level 1's reference is $4000), so
    // relief is measured from the level's own floor rather than from
    // the origin. Otherwise everything is one slab miles up.
    let floor = solid
        .iter()
        .filter_map(|c| level.cell_heights(*c).ok())
        .flat_map(|h| h.into_iter())
        .min()
        .unwrap_or(0);

    let z_of = |h: i16| f64::from(h - floor) / opts.height_unit;

    // THE SURFACE IS THE DUAL LATTICE, OFFSET HALF A CELL.
    //
    // A cell's four words are its OWN copies of its four corners, and
    // neighbors disagree at a shared corner wherever the course steps.
    // So a quad per cell draws a terrace with a wall at every
    // boundary, and every surface comes out parallel to XY. That is
    // not the surface the game uses.
    //
    // $1CC62 takes ONE corner from EACH OF FOUR neighboring cells:
    // $401C2C, $401C36, $401C38 and $401C42 are word 2 of group 0,
    // word 3 of group 1, word 0 of group 2 and word 1 of group 3 of
    // sis_heightgrid, and the four groups are four different cells.
    // It interpolates across them, so the two gradients it publishes
    // at $4006A4 and $4006A6 are differences BETWEEN cells. Read live
    // on race 1 at frame 1100 the whole window is $3FD3 and $3FD6,
    // every cell internally flat, and the gradient is still -3.
    //
    // So the polygon belongs BETWEEN the samples: its four vertices
    // are the CENTERS of the four cells that share one corner, each
    // carrying that cell's own word for that corner. The surface is
    // then continuous across a terrace instead of stepping, and the
    // course EDGE comes out as a half diamond, because only two or
    // three of the four cells are there to carry a vertex.
    let mut tris = Vec::with_capacity(solid.len() * 4);
    let mut lowest = f64::MAX;

    // Every polygon, and how many name each edge. An edge two
    // polygons share is interior; one that a single polygon names is
    // the silhouette, and that is exactly where a skirt belongs.
    // Keyed by cell coordinates, which are integers, so the key is
    // exact rather than a rounded float.
    let mut edge_use: std::collections::HashMap<EdgeKey, u32> = std::collections::HashMap::new();
    let mut faces: Vec<(Corner, Surface)> = Vec::new();

    for corner in level.lattice().corners() {
        // COUNTER CLOCKWISE IN XY, so the normal points up. The four
        // cells' centers walk the square west, south, east, north;
        // taking corner_cells' own order instead walks it backwards
        // and turns every surface normal over.
        let around = lattice::corner_cells(corner);
        let order = [
            lattice::WORD_WEST,
            lattice::WORD_SOUTH,
            lattice::WORD_EAST,
            lattice::WORD_NORTH,
        ];
        // Each of the four, whether it carries this corner or not: the
        // center is wanted even for one that does not, because the cut
        // runs to the midpoint between them.
        let mut seat = [((0i32, 0i32), None::<f64>); 4];
        for (i, slot) in order.into_iter().enumerate() {
            let (cell, word) = around[slot];
            let at = lattice::cell_world(cell);
            // VOID IS ABSENCE, NOT A HEIGHT: a cell that does not
            // carry this corner seats no vertex, and the cut below
            // runs halfway toward it instead.
            let z = match level.cell_heights(cell) {
                Ok(h) if h[word] != VOID => Some(z_of(h[word])),
                _ => None,
            };
            if let Some(z) = z {
                lowest = lowest.min(z);
            }
            seat[i] = (at, z);
        }
        let poly = clip_square(&seat);
        if poly.len() < 3 {
            continue;
        }
        for i in 1..poly.len() - 1 {
            push(
                &mut tris,
                poly[0].1,
                poly[i].1,
                poly[i + 1].1,
                Face::Top,
                Pick::Top(corner),
            );
        }
        for i in 0..poly.len() {
            let a = poly[i].0;
            let b = poly[(i + 1) % poly.len()].0;
            *edge_use
                .entry(if a <= b { (a, b) } else { (b, a) })
                .or_insert(0) += 1;
        }
        faces.push((corner, poly));
    }

    if tris.is_empty() {
        return Vec::new();
    }

    // The skirt: a wall under every edge only one polygon names.
    //
    // IT RUNS OFF THE BOTTOM OF THE PICTURE, as the arcade's does.
    // Atari never ends a wall in mid air: a platform's side descends
    // past the edge of the screen, which is why the reference panel is
    // 92 per cent course by area. Dropping a fixed distance instead
    // left every platform floating over background, and it is most of
    // what the parity diff still disagreed about: the bottom eighth of
    // race 1 scored 0.599 where every other band scored 0.986.
    //
    // The drop is the surface's own world extent plus the margin,
    // which is certainly enough to leave a frame fitted to that
    // surface however the camera is angled, and costs two triangles an
    // edge whatever its value.
    let reach = {
        let (mut lo, mut hi) = ([f64::MAX; 3], [f64::MIN; 3]);
        for (_, poly) in &faces {
            for (_, p) in poly {
                for (i, c) in [p.x, p.y, p.z].into_iter().enumerate() {
                    lo[i] = lo[i].min(c);
                    hi[i] = hi[i].max(c);
                }
            }
        }
        (0..3).map(|i| (hi[i] - lo[i]).max(0.0)).sum::<f64>()
    };
    let base = lowest - reach - opts.skirt;
    for (corner, poly) in &faces {
        for i in 0..poly.len() {
            let (ka, a) = poly[i];
            let (kb, b) = poly[(i + 1) % poly.len()];
            let key = if ka <= kb { (ka, kb) } else { (kb, ka) };
            if edge_use.get(&key).copied().unwrap_or(0) != 1 {
                continue;
            }
            let fa = Vec3::new(a.x, a.y, base);
            let fb = Vec3::new(b.x, b.y, base);
            push(&mut tris, a, b, fb, Face::Wall, Pick::Wall(*corner));
            push(&mut tris, a, fb, fa, Face::Wall, Pick::Wall(*corner));
        }
    }

    for (run, pipe) in level.pipes().iter().enumerate() {
        // THE TERRAIN DECIDES THE HEIGHT, which is what makes a leg
        // over a slope take the slope: both its ends ride the same
        // distance over the ground, so the line between them has the
        // ground's own pitch. An anchor over void cannot happen here,
        // because `Level::add_pipe` refuses one; if a later edit hollows
        // the ground out from under a rail, it hangs where it was.
        //
        // A FOOT IS THE ONE ANCHOR THAT DOES NOT RIDE, and that is all
        // a post is: the leg from a facet's foot to its ordinary anchor
        // comes out vertical, and the tube below knows nothing about
        // it.
        //
        // THE MIDDLE OF A FACET, not a cell center. `corner_world` is
        // half a cell off the integer grid, which puts the rail across
        // a tile's face instead of down the seam where four of them
        // meet.
        let at = |a: Anchor| {
            let (x, y) = lattice::corner_world(a.facet);
            let h = level.anchor_height(a).unwrap_or(VOID);
            Vec3::new(x, y, z_of(h))
        };
        for (from, to) in pipe.legs() {
            tube(&mut tris, at(from), at(to), pipe::RADIUS, Pick::Rail(run));
        }
        // A BALL AT EVERY ANCHOR, ends included. See pipe.rs: this is
        // the whole of the merging, and the reason there is no elbow,
        // junction or cap case anywhere.
        for anchor in pipe.anchors() {
            ball(&mut tris, at(*anchor), pipe::RADIUS, Pick::Rail(run));
        }
    }

    tris
}

/// How many faces around a tube, and around a ball's equator.
///
/// THE HIGHLIGHT SETS THIS, NOT THE SILHOUETTE. Eight was enough to
/// draw a four pixel tube, and the supersampling smoothed the rest.
/// But a flat side takes one shade over its whole width, so eight
/// sides make the specular stripe a quarter of the visible tube and
/// no exponent can narrow it: the lobe either catches a side whole or
/// falls between two and vanishes. Twenty sides cost a second of
/// render over the whole course and let the exponent choose the
/// width.
const PIPE_SIDES: usize = 20;

/// A ring of points around `center`, in the plane `u` and `v` span.
fn ring(center: Vec3, u: Vec3, v: Vec3, radius: f64) -> Vec<Vec3> {
    (0..PIPE_SIDES)
        .map(|i| {
            let t = std::f64::consts::TAU * i as f64 / PIPE_SIDES as f64;
            center
                .add(u.scale(radius * t.cos()))
                .add(v.scale(radius * t.sin()))
        })
        .collect()
}

/// Lay a tube from `from` to `to`.
///
/// OPEN AT BOTH ENDS, with no cap. Every end of every leg has a ball
/// sitting on it, so a cap would be a surface inside a solid: invisible
/// when it is not coincident with the ball's and a seam of z fighting
/// when it is.
fn tube(tris: &mut Vec<Tri>, from: Vec3, to: Vec3, radius: f64, pick: Pick) {
    let axis = to.sub(from);
    let (u, v) = basis_for(axis);
    let a = ring(from, u, v, radius);
    let b = ring(to, u, v, radius);
    for i in 0..PIPE_SIDES {
        let j = (i + 1) % PIPE_SIDES;
        push(tris, a[i], b[i], b[j], Face::Pipe, pick);
        push(tris, a[i], b[j], a[j], Face::Pipe, pick);
    }
}

/// Put a ball at `center`.
fn ball(tris: &mut Vec<Tri>, center: Vec3, radius: f64, pick: Pick) {
    let stacks = PIPE_SIDES / 2;
    let point = |lat: usize, lon: usize| {
        let phi = std::f64::consts::PI * lat as f64 / stacks as f64;
        let theta = std::f64::consts::TAU * lon as f64 / PIPE_SIDES as f64;
        Vec3::new(
            center.x + radius * phi.sin() * theta.cos(),
            center.y + radius * phi.sin() * theta.sin(),
            center.z + radius * phi.cos(),
        )
    };
    for lat in 0..stacks {
        for lon in 0..PIPE_SIDES {
            let (a, b) = (point(lat, lon), point(lat, lon + 1));
            let (c, d) = (point(lat + 1, lon), point(lat + 1, lon + 1));
            // The caps degenerate to a point, so the pole rows are one
            // triangle each rather than a quad with a zero length side.
            if lat > 0 {
                push(tris, a, b, c, Face::Pipe, pick);
            }
            if lat + 1 < stacks {
                push(tris, b, d, c, Face::Pipe, pick);
            }
        }
    }
}

fn push(tris: &mut Vec<Tri>, a: Vec3, b: Vec3, c: Vec3, face: Face, pick: Pick) {
    let ab = b.sub(a);
    let ac = c.sub(a);
    let normal = ab.cross(ac).norm();
    tris.push(Tri {
        a,
        ab,
        ac,
        normal,
        face,
        pick,
    });
}

/// How much darker an outline or a band is than the face it sits on.
///
/// MEASURED OFF A FLAT PATCH OF THE ARCADE MAP. Its terrain there
/// runs on two fill levels, 180 and 150, each with an outline under
/// it at 90 and 70: a little under half the face it sits on, both
/// times. The 0.62 this replaces left the outline so pale that the
/// diamonds ran together.
pub const OUTLINE: f64 = 0.48;

/// How wide a tile's outline is, as a fraction of a cell.
///
/// TUNED UNTIL THE OUTLINE TAKES THE SAME SHARE OF THE GROUND AS THE
/// ARCADE'S DOES. Counting the neutral gray pixels of a flat patch
/// and splitting them at 120, the map spends 38.6% of its ground on
/// outline; this width puts us at 38.7%.
///
/// Measure the share, never the pens. Reading the histogram instead
/// sent this the wrong way twice: the render's most common pen looked
/// like an outline and was a second FILL level, so the width came
/// down to 0.055 and the share with it, to 17.8%.
pub const OUTLINE_WIDTH: f64 = 0.120;

/// Half the width of the line between two of a skirt's bands, in world
/// units along the wall.
///
/// COUNTED OFF THE MAP, WHICH RULES ITS SKIRTS ON A RIGID GRID. Over
/// the whole of race 1 there is not one wall pixel at an x of 7 or 0
/// modulo 8: every band is six pixels of face with a two pixel line
/// between, and the lines never drift off that phase. A cell is
/// sixteen pixels across and a world unit along a wall is eight, so
/// two pixels is a quarter of a unit and this is half of that.
///
/// The band this replaces was a half unit block starting at each
/// integer, which came out twice too wide AND a quarter unit off
/// phase. Measuring from the nearest integer puts the line ON the
/// boundary between two facets, where the top faces already put
/// theirs, which is why the arcade's lines sit on the lattice.
pub const BAND_WIDTH: f64 = 0.125;

/// What the tile pattern makes of one point: the body of a face, or
/// the line ruled around it.
///
/// A MARK, NOT A MULTIPLIER, because the two are not drawn from the
/// same place. A face takes its color from its material's ramp and an
/// outline is neutral whatever it is ruled around, so the caller has
/// to know which of the two it is looking at rather than just how
/// much to darken by.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Mark {
    Face,
    Outline,
}

/// The pattern a face carries at one point.
///
/// TILES ARE DIAMONDS WITH AN OUTLINE, which is what the arcade art's
/// platforms are and what makes a render read as terrain rather than
/// as a sheet.
///
/// A DIAMOND IS ONE DUAL POLYGON, not one height cell, and the two sit
/// half a cell apart. The surface is built on the dual lattice, so a
/// facet runs between four cell centers and is bounded by the INTEGER
/// lines; a cell center is a facet's vertex, not its middle. Outlining
/// the cell instead drew every diamond across four facets with a
/// crease through its middle, which is the one place a flat face has
/// no business showing an edge.
///
/// So the distance that matters is to the nearest integer, and the
/// nearer of the two axes gives the distance to the facet's boundary.
/// Still no lattice arithmetic, and it still comes out a diamond on
/// screen because the projection turns a square into one.
///
/// A wall gets vertical banding instead, as the art's skirts do, and
/// it is the same rule: a line on the boundary between two facets.
/// Which horizontal axis to band along depends on which way the wall
/// faces, since the other one does not vary across it.
fn pattern(face: Face, point: Vec3, normal: Vec3) -> Mark {
    match face {
        Face::Top => {
            let dx = (point.x - point.x.round()).abs();
            let dy = (point.y - point.y.round()).abs();
            let to_edge = dx.min(dy);
            if to_edge < OUTLINE_WIDTH {
                Mark::Outline
            } else {
                Mark::Face
            }
        }
        Face::Wall => {
            let along = if normal.x.abs() > normal.y.abs() {
                point.y
            } else {
                point.x
            };
            if (along - along.round()).abs() < BAND_WIDTH {
                Mark::Outline
            } else {
                Mark::Face
            }
        }
        // NOTHING RULED ON A RAIL. The other two faces are flat, so
        // they need a line to say where one cell ends; a tube is read
        // from its own shading and a line across it reads as a dent.
        Face::Pipe => Mark::Face,
    }
}

/// Pixels to a bucket, so a ray tests a handful of triangles instead
/// of all of them.
///
/// A naive caster is O(pixels * triangles): a 160-row level is about
/// 14,000 triangles against 300,000 pixels, which is four billion
/// intersection tests and minutes per frame. Because the camera is
/// orthographic the projection is affine, so every triangle covers one
/// fixed rectangle of buckets and the sort is done once.
const BUCKET: u32 = 16;

struct Index {
    right: Vec3,
    up: Vec3,
    origin: (f64, f64),
    scale: f64,
    cols: u32,
    rows: u32,
    buckets: Vec<Vec<u32>>,
}

impl Index {
    /// Index the triangles in the plane `right` and `up` span.
    ///
    /// The ray direction is not needed here, only the two axes across
    /// it: a bucket is a region of that plane, and `trace` is handed
    /// the direction when it walks one.
    fn build(tris: &[Tri], right: Vec3, up: Vec3, scale: f64) -> Self {
        let mut lo = (f64::MAX, f64::MAX);
        let mut hi = (f64::MIN, f64::MIN);
        for t in tris {
            for p in [t.a, t.a.add(t.ab), t.a.add(t.ac)] {
                let (u, v) = (p.dot(right), p.dot(up));
                lo = (lo.0.min(u), lo.1.min(v));
                hi = (hi.0.max(u), hi.1.max(v));
            }
        }
        if tris.is_empty() {
            lo = (0.0, 0.0);
            hi = (1.0, 1.0);
        }

        let cols = (((hi.0 - lo.0) / scale) as u32 / BUCKET + 2).max(1);
        let rows = (((hi.1 - lo.1) / scale) as u32 / BUCKET + 2).max(1);
        let mut me = Self {
            right,
            up,
            origin: lo,
            scale,
            cols,
            rows,
            buckets: vec![Vec::new(); (cols * rows) as usize],
        };

        for (i, t) in tris.iter().enumerate() {
            let pts = [t.a, t.a.add(t.ab), t.a.add(t.ac)];
            let us: Vec<f64> = pts.iter().map(|p| p.dot(right)).collect();
            let vs: Vec<f64> = pts.iter().map(|p| p.dot(up)).collect();
            let (c0, c1) = me.span(us.iter().copied(), me.origin.0, me.cols);
            let (r0, r1) = me.span(vs.iter().copied(), me.origin.1, me.rows);
            for r in r0..=r1 {
                for c in c0..=c1 {
                    me.buckets[(r * me.cols + c) as usize].push(i as u32);
                }
            }
        }
        me
    }

    fn span(&self, vals: impl Iterator<Item = f64>, base: f64, limit: u32) -> (u32, u32) {
        let mut lo = f64::MAX;
        let mut hi = f64::MIN;
        for v in vals {
            lo = lo.min(v);
            hi = hi.max(v);
        }
        let to = |v: f64| {
            let b = ((v - base) / self.scale / f64::from(BUCKET)).floor();
            b.clamp(0.0, f64::from(limit - 1)) as u32
        };
        (to(lo), to(hi))
    }

    fn bucket_of(&self, p: Vec3) -> usize {
        let c = self.span(std::iter::once(p.dot(self.right)), self.origin.0, self.cols);
        let r = self.span(std::iter::once(p.dot(self.up)), self.origin.1, self.rows);
        (r.0 * self.cols + c.0) as usize
    }

    /// Nearest hit along `dir` from `origin`, as (triangle, point).
    fn trace(&self, tris: &[Tri], origin: Vec3, dir: Vec3) -> Option<(usize, Vec3)> {
        let mut best: Option<(f64, usize)> = None;
        for i in &self.buckets[self.bucket_of(origin)] {
            let t = &tris[*i as usize];
            if let Some(dist) = intersect(t, origin, dir)
                && best.is_none_or(|(b, _)| dist < b)
            {
                best = Some((dist, *i as usize));
            }
        }
        best.map(|(dist, i)| (i, origin.add(dir.scale(dist))))
    }

    /// Is anything between `from` and the light?
    fn occluded(&self, tris: &[Tri], from: Vec3, toward: Vec3) -> bool {
        self.buckets[self.bucket_of(from)]
            .iter()
            .any(|i| intersect(&tris[*i as usize], from, toward).is_some())
    }
}

/// Moller-Trumbore. Answers the distance along `dir`, front faces and
/// back faces alike: terrain is closed enough that culling would only
/// hide a surface the author meant to see.
fn intersect(t: &Tri, origin: Vec3, dir: Vec3) -> Option<f64> {
    let h = dir.cross(t.ac);
    let det = t.ab.dot(h);
    if det.abs() < 1e-12 {
        return None;
    }
    let inv = 1.0 / det;
    let s = origin.sub(t.a);
    let u = inv * s.dot(h);
    if !(0.0..=1.0).contains(&u) {
        return None;
    }
    let q = s.cross(t.ab);
    let v = inv * dir.dot(q);
    if v < 0.0 || u + v > 1.0 {
        return None;
    }
    let dist = inv * t.ac.dot(q);
    if dist > 1e-6 { Some(dist) } else { None }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The four cells around one corner, in the order `build` walks
    /// them and at unit spacing. Which of them carry the corner is
    /// the argument; the heights do not matter to the shape.
    fn seats(live: [bool; 4]) -> [((i32, i32), Option<f64>); 4] {
        let at = [(0, 0), (0, -1), (1, -1), (1, 0)];
        let mut seat = [((0, 0), None); 4];
        for (i, slot) in seat.iter_mut().enumerate() {
            *slot = (at[i], if live[i] { Some(0.0) } else { None });
        }
        seat
    }

    /// Counter clockwise with no reflex corner, which is what the fan
    /// triangulation from vertex zero needs to be correct.
    fn is_convex_ccw(poly: &[((i32, i32), Vec3)]) -> bool {
        (0..poly.len()).all(|i| {
            let a = poly[i].1;
            let b = poly[(i + 1) % poly.len()].1;
            let c = poly[(i + 2) % poly.len()].1;
            (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x) >= 0.0
        })
    }

    #[test]
    fn four_live_cells_give_the_whole_square() {
        let poly = clip_square(&seats([true; 4]));
        assert_eq!(poly.len(), 4, "{poly:?}");
        assert!(is_convex_ccw(&poly), "{poly:?}");
    }

    #[test]
    fn a_missing_cell_has_its_corner_cut_off() {
        // Three live centers and the two midpoints the cut runs
        // through, rather than a triangle drawn across the diagonal.
        let poly = clip_square(&seats([true, true, true, false]));
        assert_eq!(poly.len(), 5, "{poly:?}");
        assert!(is_convex_ccw(&poly), "{poly:?}");
    }

    #[test]
    fn two_cells_side_by_side_give_the_half_diamond() {
        let poly = clip_square(&seats([true, true, false, false]));
        assert_eq!(poly.len(), 4, "{poly:?}");
        assert!(is_convex_ccw(&poly), "{poly:?}");
    }

    #[test]
    fn two_cells_facing_each_other_still_give_a_surface() {
        // THE SWITCHBACK CASE. A hairpin lays its two arms diagonally
        // across a corner, so the live pair there is opposite rather
        // than adjacent. Dropping it as a degenerate bowtie punched
        // diamond holes clean through the ramps at the end of race 1.
        // It is the square with its two dead corners cut off: six
        // vertices, and convex, so the fan handles it.
        let poly = clip_square(&seats([true, false, true, false]));
        assert_eq!(poly.len(), 6, "{poly:?}");
        assert!(is_convex_ccw(&poly), "{poly:?}");
    }

    #[test]
    fn a_lone_cell_gives_its_quarter() {
        let poly = clip_square(&seats([true, false, false, false]));
        assert_eq!(poly.len(), 3, "{poly:?}");
    }

    #[test]
    fn no_live_cell_gives_nothing() {
        assert!(clip_square(&seats([false; 4])).is_empty());
    }
}
