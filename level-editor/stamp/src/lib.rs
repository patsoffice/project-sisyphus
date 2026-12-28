//! Deriving a level's stamp library, the way Atari derived theirs.
//!
//! THE GAME DOES NOT RENDER A LEVEL. Cerny's GDC postmortem gives the
//! pipeline as: define a height field, ray trace it at 16 rays a pixel
//! on a VAX, touch it up by hand, then "derive required library of
//! stamps" and burn a ROM holding them. In play the playfield hardware
//! draws predrawn tiles, one per cell, and the level data carries no
//! pixels at all.
//!
//! So a stamp's IDENTITY comes from the geometry even though its pixels
//! do not. The cell classifier (`$1AA38`) turns a cell's four corner
//! heights into a `code`, the search (`$1ABD4`) turns that code into a
//! word index, and the index is what the packer writes. The set of
//! distinct codes a level's cells produce IS the library that level
//! needs, and `docs/level-format.md` records the check: race 1's field
//! needs 152 codes, 151 of which are in the cartridge's own 160-entry
//! `+$26` table, and the difference is accounted for exactly by the
//! twelve patch-list cells the capture excludes.
//!
//! WHY THIS IS A CRATE OF ITS OWN. `level-editor-core` promises to hold
//! no ROM addresses and no classifier behavior, so that it stays
//! arithmetic over the lattice. Everything Atari-specific is here.
//!
//! NO ROM DATA IS COMMITTED. Two of the classifier's inputs are Atari's
//! tables, and `atari-assets/` is gitignored in the port's checkout
//! with "do not edit, do not commit" at the head of every generated
//! header. `romdata` reads them at run time from a directory the caller
//! names, so this crate carries the ALGORITHM and never the bytes.
//!
//! The race 1 comparison therefore cannot run without those images and
//! is marked `#[ignore]`, the same arrangement as the port's
//! `check-phosphor`, which needs `MAME_ROMS=` passed explicitly:
//!
//! ```text
//! SIS_ATARI_ASSETS=~/ws/project-sisyphus/atari-assets \
//!     cargo test -p level-editor-stamp -- --ignored
//! ```
//!
//! The classifier's own checks need no images and always run.

pub mod classify;

pub mod romdata;

pub mod tiles;

pub mod playfield;

pub mod rebuild;
