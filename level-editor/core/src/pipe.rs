//! The rails a course is fenced with.
//!
//! GEOMETRY HERE, PAINT IN THE ARCADE. Atari's rails were drawn by
//! hand into the tile bitmaps: a tube that reads as round from the one
//! camera the machine had, with its highlight placed by eye rather
//! than computed. Ours are real tubes in the scene, which costs a few
//! thousand triangles nobody in 1984 could spend and buys the thing
//! hand drawing cannot give: a rail that is still right after the
//! terrain under it moves, and that casts its own shadow.
//!
//! A PIPE IS ANCHORS, AND MERGING IS NOT A FEATURE. A run is a
//! polyline through anchors, and the caster draws a tube along each
//! leg AND A BALL AT EVERY ANCHOR, of the same radius. That ball is
//! why a bend has no notch on its outside, and it is also why two
//! separate runs that happen to share an anchor join seamlessly: the
//! union is the same solid either way. There is no elbow case, no
//! junction case and no tee case to get wrong, because there is no
//! code for any of them. A free end gets the same ball, which rounds
//! it off the way the art's ends are rounded.
//!
//! ANCHORED AT CELL CENTERS. A center is at integer world
//! coordinates, and on the dual lattice it is a VERTEX of four surface
//! facets rather than the middle of one, so a rail laid along cell
//! centers runs down facet boundaries and sits where the terrain has
//! a seam instead of across the face of a tile.

use crate::lattice::Cell;

/// A point a pipe passes through.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Anchor {
    /// Which cell's center the pipe passes over.
    pub cell: Cell,
    /// How high, in the same words the height field uses, so an anchor
    /// placed on the surface carries the surface's own number and
    /// follows it when the terrain is edited.
    pub height: i16,
}

/// How thick a rail is, in world units, where one unit is the distance
/// between two cell centers.
///
/// MEASURED OFF THE ARCADE ART, loosely, because there is nothing
/// exact to measure: the tube there is hand drawn and about four
/// screen pixels across. A world unit draws as a shade under nine
/// pixels, so a quarter of one is close and round.
pub const RADIUS: f64 = 0.25;

/// A run of pipe through two or more anchors.
#[derive(Clone, Debug)]
pub struct Pipe {
    anchors: Vec<Anchor>,
}

impl Pipe {
    /// Build a run, refusing one that cannot be drawn.
    pub fn new(anchors: Vec<Anchor>) -> Result<Self, String> {
        if anchors.len() < 2 {
            return Err(format!(
                "a pipe runs between anchors and this one has {}",
                anchors.len()
            ));
        }
        // A LEG OF NO LENGTH HAS NO DIRECTION, and a tube built along
        // one comes out as a normal of zeros that lights black and
        // shadows nothing. Refusing it here beats a stripe of void in
        // the middle of a rail that nobody can explain.
        if let Some(i) = anchors.windows(2).position(|w| w[0] == w[1]) {
            return Err(format!(
                "anchors {i} and {} are the same point, so the leg between them has no direction",
                i + 1
            ));
        }
        Ok(Self { anchors })
    }

    pub fn anchors(&self) -> &[Anchor] {
        &self.anchors
    }

    /// The legs, as pairs of anchors.
    pub fn legs(&self) -> impl Iterator<Item = (Anchor, Anchor)> + '_ {
        self.anchors.windows(2).map(|w| (w[0], w[1]))
    }
}
