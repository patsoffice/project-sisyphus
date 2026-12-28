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

use crate::lattice::{self, Cell};
use crate::level::{CellKind, Level, VOID};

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
}

impl Default for Options {
    fn default() -> Self {
        Self {
            width: 640,
            height: 480,
            // Enough that a wall facing away still shows its edges.
            ambient: 0.35,
            shadows: true,
            // High and over the viewer's left shoulder, which is where
            // the reference art's own lighting reads from.
            light: Vec3::new(-0.4, -0.5, 1.0),
            height_unit: HEIGHT_UNIT,
            samples: SAMPLE_GRID,
            skirt: SKIRT,
            pattern: true,
        }
    }
}

/// An RGB image, row major.
pub struct Image {
    pub width: u32,
    pub height: u32,
    pub pixels: Vec<u8>,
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
}

/// One triangle of terrain, with the color it was built with.
#[derive(Clone, Copy)]
struct Tri {
    a: Vec3,
    ab: Vec3,
    ac: Vec3,
    normal: Vec3,
    base: [f64; 3],
    face: Face,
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
    let mut lo = (f64::MAX, f64::MAX);
    let mut hi = (f64::MIN, f64::MIN);
    for t in &tris {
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
        };
    }

    // One world-units-per-pixel for both axes, so nothing is stretched.
    let margin = 1.04;
    let span_u = (hi.0 - lo.0).max(1e-6) * margin;
    let span_v = (hi.1 - lo.1).max(1e-6) * margin;
    let scale = (span_u / f64::from(opts.width)).max(span_v / f64::from(opts.height));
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

                    let color = match view.trace(&tris, origin, cam.forward) {
                        Some((t, point)) => shade(
                            &tris[t],
                            point,
                            light,
                            cam.forward,
                            opts,
                            &tris,
                            shadow.as_ref(),
                        ),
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

fn shade(
    tri: &Tri,
    point: Vec3,
    light: Vec3,
    view: Vec3,
    opts: &Options,
    tris: &[Tri],
    shadow: Option<&Index>,
) -> [f64; 3] {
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

    if let Some(index) = shadow
        && diffuse > 0.0
    {
        // STEP OFF ALONG THE LIGHT, not along the normal. The normal's
        // sign depends on winding, and a wall's may point either way,
        // so offsetting by it can push the origin INTO the surface and
        // make every lit pixel shadow itself. The light direction is
        // where the ray is going, so it is always the right way out.
        let from = point.add(light.scale(1e-3));
        if index.occluded(tris, from, light) {
            diffuse = 0.0;
        }
    }

    // AMBIENT IS WHY A SHADOW IS NOT BLACK. With one light, everything
    // facing away would otherwise be the background color and the
    // level would read as holes rather than as relief.
    let lit = opts.ambient + (1.0 - opts.ambient) * diffuse;
    let mark = if opts.pattern {
        pattern(tri.face, point, n)
    } else {
        1.0
    };
    let k = lit * mark;
    [tri.base[0] * k, tri.base[1] * k, tri.base[2] * k]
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
const TOP: [f64; 3] = [0.74, 0.74, 0.76];
/// Side walls. Warm, so a rim separates from the surface above it
/// even where both face away from the light.
const WALL: [f64; 3] = [0.62, 0.42, 0.26];

/// Turn the level into triangles.
///
/// SOLID CELLS ONLY. An edge cell has some corners void, and void is
/// absence rather than a height, so there is no surface to place: the
/// rim is where the terrain stops. Those cells are what the format
/// gives its own classifier path, and what the art draws a skirt
/// under, which is the `skirt` walls below.
fn build(level: &Level, opts: &Options) -> Vec<Tri> {
    let solid: Vec<Cell> = level
        .lattice()
        .cells()
        .filter(|c| level.cell_kind(*c) == Ok(CellKind::Solid))
        .collect();
    let rim: Vec<Cell> = level
        .lattice()
        .cells()
        .filter(|c| level.cell_kind(*c) == Ok(CellKind::Edge))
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

    // Each cell with the four heights to draw it with, so the loops
    // below never go back to the level for a corner.
    //
    // RIM CELLS ARE NOT IN HERE, and filling their void corners to
    // make them full tiles was tried and is wrong: it closes the holes
    // the course is supposed to have, and the filled surface z-fights
    // the solid neighbor it was derived from.
    let mut drawn: Vec<(Cell, [i16; 4])> = Vec::with_capacity(solid.len());
    // THROUGH `cell_heights`, WHICH IS THE CELL'S OWN FOUR WORDS.
    //
    // This read `height(corner)` instead, which answers the FIRST live
    // copy of a shared corner, so two cells disagreeing across an edge
    // came out as one continuous surface. That is wrong, and the ROM
    // says so by storing four words a cell rather than a corner grid:
    // a disagreement at a shared corner is how Atari spells a STEP,
    // and a ramp is a run of them. Smoothing them away is what left
    // this race's lower half with ramps that slid into the terraces
    // they land on instead of meeting them.
    //
    // A FIXTURE MUST THEREFORE BE BUILT WITH set_cell_heights OR
    // set_cell, never by setting corners: `set_height` writes one
    // cell's word, so a fixture that raised a block corner by corner
    // used to render as a block here and now renders as four cells
    // each with one raised corner.
    for cell in &solid {
        let h = level.cell_heights(*cell).unwrap_or([0; 4]);
        drawn.push((*cell, h));
    }

    // World position to cell, so a neighbor lookup is by geometry and
    // not by re-deriving the stagger. The map is the derivation.
    let mut by_world = std::collections::HashMap::new();
    for (cell, _) in &drawn {
        by_world.insert(lattice::cell_world(*cell), *cell);
    }
    // THE RIM COUNTS AS TERRAIN FOR THE SKIRT. A solid cell beside a
    // rim cell must not drop a wall at their shared edge: the surface
    // carries on into the rim cell. Leaving them out walled every path
    // edge and read as a curb with a rail along the top.
    for cell in &rim {
        by_world.insert(lattice::cell_world(*cell), *cell);
    }

    let mut tris = Vec::with_capacity(solid.len() * 4);
    let mut lowest = f64::MAX;

    for (cell, heights) in &drawn {
        let corners = lattice::cell_corners(*cell);
        let mut p = [Vec3::new(0.0, 0.0, 0.0); 4];
        for (i, corner) in corners.iter().enumerate() {
            let (x, y) = lattice::corner_world(*corner);
            p[i] = Vec3::new(x, y, z_of(heights[i]));
            lowest = lowest.min(p[i].z);
        }

        // WIND COUNTER CLOCKWISE in xy so the normal points UP: going
        // north, west, south, east walks (-,-) (+,-) (+,+) (-,+)
        // around the square. The other order gives a downward normal,
        // which shaded fine through the abs() below and broke
        // shadows, since the ray was then offset INTO the surface it
        // started on.
        //
        // BY NAME, NOT BY POSITION. This read four literal indices,
        // so correcting the word constants against the painter would
        // have silently reversed the winding here.
        let n = p[lattice::WORD_NORTH];
        let e = p[lattice::WORD_EAST];
        let s = p[lattice::WORD_SOUTH];
        let w = p[lattice::WORD_WEST];
        push(&mut tris, n, w, s, Face::Top);
        push(&mut tris, n, s, e, Face::Top);
    }

    // The skirt: a wall on every edge the terrain stops at.
    let base = lowest - opts.skirt;
    for (cell, heights) in &drawn {
        let corners = lattice::cell_corners(*cell);
        let (wx, wy) = lattice::cell_world(*cell);
        let mut at = [Vec3::new(0.0, 0.0, 0.0); 4];
        for (i, corner) in corners.iter().enumerate() {
            let (x, y) = lattice::corner_world(*corner);
            at[i] = Vec3::new(x, y, z_of(heights[i]));
        }
        // Each square edge, with the world neighbor across it. By
        // name for the reason the winding above is.
        let n = at[lattice::WORD_NORTH];
        let e = at[lattice::WORD_EAST];
        let s = at[lattice::WORD_SOUTH];
        let w = at[lattice::WORD_WEST];
        let edges = [
            ((wx, wy - 1), n, w), // north to west
            ((wx + 1, wy), w, s), // west to south
            ((wx, wy + 1), s, e), // south to east
            ((wx - 1, wy), e, n), // east to north
        ];
        for (neighbor, a, b) in edges {
            if by_world.contains_key(&neighbor) {
                continue;
            }
            let fa = Vec3::new(a.x, a.y, base);
            let fb = Vec3::new(b.x, b.y, base);
            push(&mut tris, a, b, fb, Face::Wall);
            push(&mut tris, a, fb, fa, Face::Wall);
        }
    }

    // THE RIM, one piece per cell. The ROM draws these: sis_1aa38
    // sends a cell mixing zero with real heights into a band of its
    // own ($1AB36 forces 31) and picks the tile from a mask of WHICH
    // corners hold the value ($1AB5A on), so the cell is part terrain.
    //
    // ONE POLYGON, NOT A QUARTER PER CORNER. Race 1's rim pairs are
    // always adjacent, never opposite, so the live corners span one
    // edge of the square and the surface is the half on that side,
    // cut straight across the middle. Drawing each corner its own
    // quarter, each with its own skirt, put a dashed rail along every
    // path edge; that is what the quarter version looked like and why
    // it went.
    //
    // STILL NOT THE ARCADE. Against the vgmaps render of this course
    // the platforms and the terracing line up, and the ramps in the
    // lower half come out thin where the original has a broad white
    // ramp. The rule is a guess at a silhouette the stamp art decides,
    // so the gap closes by deriving stamps the way Atari did, not by
    // another rule here.
    for cell in &rim {
        let heights = match level.cell_heights(*cell) {
            Ok(h) => h,
            Err(_) => continue,
        };
        let corners = lattice::cell_corners(*cell);
        let at: Vec<(f64, f64)> = corners.iter().map(|c| lattice::corner_world(*c)).collect();
        // The square's own cycle, as the solid winding above walks it.
        let ccw = [
            lattice::WORD_NORTH,
            lattice::WORD_WEST,
            lattice::WORD_SOUTH,
            lattice::WORD_EAST,
        ];
        let live = |i: usize| heights[i] != VOID;
        let pt = |i: usize, h: i16| Vec3::new(at[i].0, at[i].1, z_of(h));
        let mid = |i: usize, j: usize, h: i16| {
            Vec3::new(
                (at[i].0 + at[j].0) / 2.0,
                (at[i].1 + at[j].1) / 2.0,
                z_of(h),
            )
        };

        // The pair spanning one edge: a, b live and the far two void.
        let span = (0..4).find(|j| {
            let (a, b, c, d) = (
                ccw[*j],
                ccw[(j + 1) % 4],
                ccw[(j + 2) % 4],
                ccw[(j + 3) % 4],
            );
            live(a) && live(b) && !live(c) && !live(d)
        });
        let Some(j) = span else {
            continue;
        };
        let (a, b, c, d) = (ccw[j], ccw[(j + 1) % 4], ccw[(j + 2) % 4], ccw[(j + 3) % 4]);

        // Half the square: the live edge, then straight across. The
        // cut sits at the midpoints, each at the height of the live
        // corner it runs back to, so the half is flat where the edge
        // is flat rather than sagging to the cell center.
        let pa = pt(a, heights[a]);
        let pb = pt(b, heights[b]);
        let m_bc = mid(b, c, heights[b]);
        let m_da = mid(d, a, heights[a]);
        push(&mut tris, pa, pb, m_bc, Face::Top);
        push(&mut tris, pa, m_bc, m_da, Face::Top);

        // The cut is where the terrain stops, so it needs a wall.
        let fa = Vec3::new(m_bc.x, m_bc.y, base);
        let fb = Vec3::new(m_da.x, m_da.y, base);
        push(&mut tris, m_bc, m_da, fb, Face::Wall);
        push(&mut tris, m_bc, fb, fa, Face::Wall);
    }

    tris
}

fn push(tris: &mut Vec<Tri>, a: Vec3, b: Vec3, c: Vec3, face: Face) {
    let ab = b.sub(a);
    let ac = c.sub(a);
    let normal = ab.cross(ac).norm();
    let base = match face {
        Face::Top => TOP,
        Face::Wall => WALL,
    };
    tris.push(Tri {
        a,
        ab,
        ac,
        normal,
        base,
        face,
    });
}

/// How much darker an outline or a band is than the face it sits on.
const OUTLINE: f64 = 0.62;

/// How wide a tile's outline is, as a fraction of a cell.
const OUTLINE_WIDTH: f64 = 0.07;

/// The pattern a face carries, as a multiplier on its color.
///
/// TILES ARE DIAMONDS WITH AN OUTLINE, which is what the arcade art's
/// platforms are and what makes a render read as terrain rather than
/// as a sheet. A cell is a unit square in world space centered on
/// integer coordinates, so how far a point sits from its own cell's
/// edge is just the distance to the nearest half-integer: no lattice
/// arithmetic, and it comes out as a diamond on screen because the
/// projection turns the square into one.
///
/// A wall gets vertical banding instead, as the art's skirts do.
/// Which horizontal axis to band along depends on which way the wall
/// faces, since the other one does not vary across it.
fn pattern(face: Face, point: Vec3, normal: Vec3) -> f64 {
    match face {
        Face::Top => {
            let dx = (point.x - point.x.round()).abs();
            let dy = (point.y - point.y.round()).abs();
            let to_edge = 0.5 - dx.max(dy);
            if to_edge < OUTLINE_WIDTH {
                OUTLINE
            } else {
                1.0
            }
        }
        Face::Wall => {
            let along = if normal.x.abs() > normal.y.abs() {
                point.y
            } else {
                point.x
            };
            if along.rem_euclid(1.0) < 0.5 {
                OUTLINE
            } else {
                1.0
            }
        }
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
