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
//! AN ANCHOR IS A PLACE, NOT A HEIGHT. A rail rides a little way over
//! the field it is fastened to, so an anchor names a cell and the
//! height is read from the terrain there. Two consequences, and both
//! are the point:
//!
//! - Over a slope, both ends of a leg sit the same distance above the
//!   ground, so the leg takes the ground's own pitch. Nobody has to
//!   work out the height of a rail on a ramp, and nobody can get it
//!   wrong.
//! - Edit the terrain and every rail over it moves with it. A height
//!   written down in the file would have been right when it was typed
//!   and silently wrong afterwards, and a rail half sunk into a hill
//!   is the kind of wrong that only shows up in a render.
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
//! A POST IS A LEG, NOT A CASE. The art stands its fences on short
//! vertical posts at the free ends, and without them a rail reads as a
//! stripe floating over the floor rather than something fastened to
//! it. The way to get one here is a FOOT: an anchor on the same cell
//! that sits ON the ground instead of over it. The leg between a
//! cell's foot and its ordinary anchor is vertical, and the caster
//! lays a tube along it like any other leg, so a post costs no
//! geometry of its own, no cap and no end detection.
//!
//! WHICH ENDS GET A POST IS NOT GUESSABLE, which is why nothing here
//! guesses. Posting every free end automatically would be wrong for
//! exactly the fences the merge above exists for: a bent fence written
//! as two runs shares an anchor that is a free end of both halves, and
//! a post would sprout from the middle of a straight rail. So the
//! anchors say where the posts are, and splitting a run stays
//! invisible.
//!
//! ANCHORED AT FACET CENTERS. A facet is the diamond the caster draws:
//! one polygon of the dual lattice, indexed by a lattice corner, with
//! its four vertices at the surrounding cell centers. Its middle is
//! `lattice::corner_world`, half a cell away from any cell center.
//!
//! A CELL CENTER WOULD BE A SEAM, which is what these were anchored to
//! first and what the arcade's art says they are not. Four facets meet
//! at a cell center and the surface is discontinuous across it wherever
//! the course steps, so a rail laid along cell centers stands on
//! creases and a post comes down on the one line where the ground has
//! two heights at once. A facet center is in the middle of a face,
//! where there is a single height and where the art's rails stand.

use crate::lattice::Corner;

/// A point a pipe passes through: a facet, whose terrain decides how
/// high the rail is there.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Anchor {
    /// The facet this stands in the middle of, named by the lattice
    /// corner that indexes it.
    pub facet: Corner,
    /// On the ground rather than over it. The leg from a facet's foot
    /// to its ordinary anchor is the post a fence stands on.
    pub foot: bool,
}

impl Anchor {
    /// An anchor riding `RISE` over the terrain, which is where a rail
    /// runs.
    pub fn at(row: i32, k: i32) -> Self {
        Self {
            facet: Corner { row, k },
            foot: false,
        }
    }

    /// An anchor on the ground, which is where a post ends.
    pub fn foot(row: i32, k: i32) -> Self {
        Self {
            facet: Corner { row, k },
            foot: true,
        }
    }
}

/// How far over the field a rail rides, in the words the height field
/// is written in.
///
/// MEASURED OFF THE ARCADE'S OWN RAILS, not reasoned from the marble.
/// Anchored at facet centers, five words puts the practice race's
/// upper fences within a pixel of where the art has them: our bare
/// chevron spans screen rows 162 to 214 against their 162 to 213, and
/// the lower one's foot lands on 241 exactly. Ten words, which is what
/// a marble's height suggested, drew the whole fence six pixels high.
///
/// IT IS ALSO WHY THE ART'S POSTS LOOK LIKE STUBS. A post runs the
/// full rise to the ground, and five words draws about six pixels at
/// the arcade's own cell, so a correct post is short. Nothing is cut
/// off: the rails were simply twice as high as they should be.
pub const RISE: i16 = 5;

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
    ///
    /// WHAT A CELL HOLDS IS NOT CHECKED HERE, because this type does
    /// not have the level. `Level::add_pipe` is where an anchor meets
    /// the lattice it has to be on.
    pub fn new(anchors: Vec<Anchor>) -> Result<Self, String> {
        if anchors.len() < 2 {
            return Err(format!(
                "a pipe runs between anchors and this one has {}",
                anchors.len()
            ));
        }
        // A LEG OF NO LENGTH HAS NO DIRECTION, and a tube built along
        // one comes out as a normal of zeros that lights black and
        // shadows nothing. Two anchors on one facet are the same point
        // only if they agree about the foot: a facet's foot and its
        // ordinary anchor are a post, which has a direction, so
        // comparing the whole anchor catches the whole of it.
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
