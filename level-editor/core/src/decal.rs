//! Art painted onto a level's surface.
//!
//! A DECAL IS A BUILD STAGE, NOT A GAME OBJECT. Nothing draws one at
//! runtime: it goes into the playfield image with the terrain, and the
//! stamp pass then cuts both into tiles together. So a decal costs
//! stamps and nothing else, and the question it has to answer is where
//! its pixels land, not when.
//!
//! IN SURFACE SPACE, NOT ON THE FINISHED PICTURE. Pasting art onto the
//! render after the fact is simpler and wrong here for three reasons
//! this course supplies: the switchbacks stack platforms in front of
//! each other, so a paste would cover whatever stands between the
//! decal and the camera; a paste sits at a pixel offset of its own and
//! straddles the stamp cut, where art laid on the lattice lands on
//! boundaries the cut already follows; and a paste does not move when
//! the terrain under it does. Sampling in the caster costs one texture
//! fetch and gives all three away free.
//!
//! The caster already proves the mechanism. `pattern` turns a world
//! point into a mark, which is a procedural texture over the same
//! surface; a decal is that lookup with art behind it.

use crate::lattice::{self, Cell};

/// An RGBA bitmap, row major, four bytes a pixel.
///
/// Raw bytes rather than a decoded file, because `core` carries no
/// dependencies and a PNG decoder is one. The CLI reads the file.
#[derive(Clone)]
pub struct Art {
    width: u32,
    height: u32,
    pixels: Vec<u8>,
}

/// Not the pixels. A level prints in error messages and a Debug that
/// spelled out forty thousand bytes would bury what went wrong.
impl std::fmt::Debug for Art {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "Art({}x{})", self.width, self.height)
    }
}

impl Art {
    /// Fails if the bytes are not exactly four a pixel, or if either
    /// side is zero.
    pub fn new(width: u32, height: u32, pixels: Vec<u8>) -> Result<Self, String> {
        if width == 0 || height == 0 {
            return Err(format!(
                "art is {width}x{height}, which has no pixels in it"
            ));
        }
        let want = width as usize * height as usize * 4;
        if pixels.len() != want {
            return Err(format!(
                "art is {width}x{height}, so it wants {want} bytes of RGBA, and {} were given",
                pixels.len()
            ));
        }
        Ok(Self {
            width,
            height,
            pixels,
        })
    }

    pub fn width(&self) -> u32 {
        self.width
    }

    /// The bytes, four a pixel, in row order from the top left.
    pub fn pixels(&self) -> &[u8] {
        &self.pixels
    }

    pub fn height(&self) -> u32 {
        self.height
    }

    /// The pixel at a point in the unit square, or `None` outside it.
    ///
    /// NEAREST NEIGHBOR, DELIBERATELY. Every stamp this render cuts is
    /// a distinct pattern or it is not, so a filter that blends two
    /// pens into a third along every edge buys smoothness and pays for
    /// it in vocabulary, which is the one budget that matters here.
    fn at(&self, u: f64, v: f64) -> Option<[u8; 4]> {
        if !(0.0..1.0).contains(&u) || !(0.0..1.0).contains(&v) {
            return None;
        }
        let x = ((u * f64::from(self.width)) as u32).min(self.width - 1);
        let y = ((v * f64::from(self.height)) as u32).min(self.height - 1);
        let at = (y as usize * self.width as usize + x as usize) * 4;
        Some([
            self.pixels[at],
            self.pixels[at + 1],
            self.pixels[at + 2],
            self.pixels[at + 3],
        ])
    }
}

/// What a decal contributes at a point: a color, how much of it, and
/// whether the surface's own light applies.
#[derive(Clone, Copy, Debug)]
pub struct Paint {
    pub color: [f64; 3],
    pub alpha: f64,
    pub lit: bool,
}

/// A piece of art laid flat on the level's surface.
#[derive(Clone, Debug)]
pub struct Decal {
    source: String,
    art: Art,
    origin: Cell,
    span: (u32, u32),
    turns: u8,
    lit: bool,
}

impl Decal {
    /// Lay `art` over the world box that starts at `origin`'s center
    /// and runs `span` cells along the world axes.
    ///
    /// A CELL CENTER IS AN INTEGER WORLD POINT AND A FACET BOUNDARY IS
    /// TOO, so a box anchored at one and a whole number of cells on a
    /// side covers whole facets. That is what keeps a decal cheap: its
    /// edges fall where the surface already has an edge, instead of
    /// cutting new partial tiles across the middle of old ones.
    ///
    /// EIGHT ART PIXELS TO THE CELL, each way, is the size that lands
    /// one art pixel on one screen pixel. A cell draws as a diamond 16
    /// across and 8 tall, so it covers 64 pixels, and an 8 by 8 patch
    /// of art has 64 in it. Other sizes work and simply scale.
    /// `source` NAMES THE ART AND IS NOT READ HERE. It is what a level
    /// file writes down and what a caller hands back to its own
    /// loader, so a level refers to its art by a name it chose rather
    /// than by a path this crate would have to resolve. `core` reads
    /// no files, and this is how it stays that way with the art kept
    /// outside the level.
    pub fn new(
        source: impl Into<String>,
        art: Art,
        origin: Cell,
        span: (u32, u32),
    ) -> Result<Self, String> {
        let source = source.into();
        if source.trim().is_empty() {
            return Err("a decal needs a source to name its art".into());
        }
        if source.contains('\n') {
            return Err(format!("a decal's source spans lines: {source:?}"));
        }
        if span.0 == 0 || span.1 == 0 {
            return Err(format!(
                "a decal spanning {}x{} cells covers no surface",
                span.0, span.1
            ));
        }
        Ok(Self {
            source,
            art,
            origin,
            span,
            turns: 0,
            lit: true,
        })
    }

    /// The name this decal's art is known by, as the level file spells
    /// it.
    pub fn source(&self) -> &str {
        &self.source
    }

    /// Turn the art a quarter at a time inside its box, counting
    /// counter clockwise. The box does not turn with it, so a decal
    /// that is not square wants its span transposed as well.
    ///
    /// Needed because a course's long runs lie along both world axes:
    /// the goal banner's lettering reads along world x, where a rail
    /// on the facing edge of the same platform reads along y.
    pub fn turned(mut self, turns: u8) -> Self {
        self.turns = turns & 3;
        self
    }

    /// Paint the art at full value, ignoring the light on the surface
    /// under it.
    ///
    /// The default is lit, because the arcade's own markings darken
    /// with the ground they sit on: the goal banner lies on a slab
    /// turned away from the light and its lettering is dark with it.
    pub fn unlit(mut self) -> Self {
        self.lit = false;
        self
    }

    pub fn origin(&self) -> Cell {
        self.origin
    }

    pub fn span(&self) -> (u32, u32) {
        self.span
    }

    pub fn turns(&self) -> u8 {
        self.turns
    }

    pub fn is_lit(&self) -> bool {
        self.lit
    }

    pub fn art(&self) -> &Art {
        &self.art
    }

    /// Lay this decal at another cell.
    pub fn set_origin(&mut self, origin: Cell) {
        self.origin = origin;
    }

    /// Cover a different number of cells, keeping the art.
    ///
    /// Refuses a span with a zero side, for the reason `new` does: it
    /// covers no surface, so the decal silently stops being drawn. An
    /// editor stepping a span down one cell at a time walks straight
    /// into it, which is exactly where a silent vanishing is hardest
    /// to read as a mistake.
    pub fn set_span(&mut self, span: (u32, u32)) -> Result<(), String> {
        if span.0 == 0 || span.1 == 0 {
            return Err(format!(
                "a decal spanning {}x{} cells covers no surface",
                span.0, span.1
            ));
        }
        self.span = span;
        Ok(())
    }

    /// Turn the art inside its box, as `turned` does.
    pub fn set_turns(&mut self, turns: u8) {
        self.turns = turns & 3;
    }

    /// Take the light on the surface, or ignore it.
    pub fn set_lit(&mut self, lit: bool) {
        self.lit = lit;
    }

    /// What this decal paints at a world point, or `None` where it
    /// does not reach or its art is clear.
    pub fn paint(&self, x: f64, y: f64) -> Option<Paint> {
        let (ox, oy) = lattice::cell_world(self.origin);
        let u = (x - f64::from(ox)) / f64::from(self.span.0);
        let v = (y - f64::from(oy)) / f64::from(self.span.1);
        if !(0.0..1.0).contains(&u) || !(0.0..1.0).contains(&v) {
            return None;
        }
        // THE ART'S BOTTOM ROW SITS AT THE ORIGIN, not its top, and
        // this is the one place that decides it. World +y runs UP the
        // art, the way it runs up a graph.
        //
        // The alternative looks tidier and cannot draw a sign. Put the
        // art's top row at the origin and `turns` covers four
        // orientations, none of which is text lying on the floor the
        // way a floor reads: the camera sees world +x and +y as a
        // clockwise pair, so pairing art +u with +x and art DOWN with
        // +y is already a reflection, and no rotation undoes one. Every
        // lettered decal would then have to be stored mirrored, which
        // is a file nobody can proofread. Flipping v here costs a
        // subtraction and makes all four turns honest.
        let (au, av) = match self.turns {
            1 => (v, u),
            2 => (1.0 - u, v),
            3 => (1.0 - v, 1.0 - u),
            _ => (u, 1.0 - v),
        };
        let rgba = self.art.at(au, av)?;
        let alpha = f64::from(rgba[3]) / 255.0;
        if alpha <= 0.0 {
            return None;
        }
        Some(Paint {
            color: [
                f64::from(rgba[0]) / 255.0,
                f64::from(rgba[1]) / 255.0,
                f64::from(rgba[2]) / 255.0,
            ],
            alpha,
            lit: self.lit,
        })
    }
}

/// What the decals paint at a world point, the last one laid winning.
///
/// LAST WINS, so the list's order is the author's stacking order and
/// not a set. Two markings that overlap are a thing an author does on
/// purpose, and sorting or merging them would answer a different
/// picture than the one they laid out.
pub fn paint(decals: &[Decal], x: f64, y: f64) -> Option<Paint> {
    decals.iter().rev().find_map(|d| d.paint(x, y))
}
