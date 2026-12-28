# A level editor: Blender models, Rust compiles

The design for authoring new levels, and the reasoning behind each
decision rather than just its conclusion. `docs/level-format.md` is
the prerequisite: it says what a level IS in data, and this document
says how one gets made.

PART OF IT IS BUILT. `level-editor/` holds a Rust workspace: a `core`
crate with the lattice, the level model, the text interchange format,
a primitive library and a ray-cast preview; a `stamp` crate with the
cell classifier and the stamp derivation; an `mcp` crate that drives
`core` as tools; and a `cli` crate whose `level-editor` binary reads a
level file back, where `map` prints it, `render` draws it to a PNG and
`stamps` derives the library it needs. Both shells hold protocol or
argument parsing and no geometry. What is NOT built is the rest of the
way to a cartridge: no Blender plugin, no compiler to strips and
streams, no tile art. So the build order below is still the plan.

**WHY `stamp` IS NOT PART OF `core`.** That crate's own doc promises it
holds no ROM addresses and no classifier behavior, which is what keeps
the lattice and the level model arithmetic over bytes. Everything
Atari-specific sits in `stamp` instead, and that includes the two
tables the classifier reads: they are cartridge data, `atari-assets/`
is gitignored, and so `stamp::romdata` reads them at run time from a
directory the caller names. The editor carries the algorithm and never
the bytes, which is why the comparison against race 1 is an `#[ignore]`
test taking `SIS_ATARI_ASSETS=`, the same arrangement as
`check-phosphor` and its `MAME_ROMS=`.

The short version: Blender models the map and renders it, Rust turns
the model into level data and the render into tile art, and the
classifier and painter already ported to C are the oracles both halves
answer to.

## What the format forces on an editor

Three facts out of `docs/level-format.md` set every
constraint below.

**A level carries a height field, not pixels.** The cartridge holds
rows, strips, spans and corner heights; the graphics ROMs hold the
tile art; neither holds the other. So the authored product is integer
corner heights on a lattice: eight bytes a cell, four `int16_t` words,
which the painter writes and the editor now stores the same way.

**A cell owns its four corners.** It does not share them with the
cells beside it, even though they name the same points. That is how
the ROM writes a wall, by letting the two cells along an edge disagree
about it, and how it leaves a half painted cell on a course boundary.
Race 1 disagrees across 596 east/west edges, and 494 of its 2009
painted cells carry only some of their four words.

**The lattice is 22 wide and parity-narrowed**, 21 columns on an odd
row, which makes it a quincunx rather than a square grid. A band is 24
rows, 528 cells, `$420` longs, which is what `$1A4C4` clears.

**A cell's appearance is a table lookup, not a projection.**
`sis_1aa38` classifies a cell from its four corner heights, the row's
reference word and the row parity, and answers with an index;
`sis_1a9cc` packs those indices into the playfield, where the hardware
draws a predrawn tile. No geometry pipeline, no projection, no
polygons anywhere in the game.

That last one is why the authoring tool cannot be judged on how well
it renders. It is judged on whether the elevations it produces are
ones the classifier maps to the tiles the author meant.

## Decisions

### Blender models, Rust validates and compiles

Blender owns geometry: lattice generation, vertex editing, camera and
render. Rust owns everything that decides whether the result is a
usable level.

The split is not about which tool is nicer. Blender gives navigation,
selection, undo, snapping and a plugin API for free, and those are the
bulk of an editor's work and the least interesting part of it. What
Blender cannot do is decide validity, because validity here is
combinatorial: which classifier path a tuple takes, what index comes
out, whether the tile count fits the index space, whether the strip
decomposition reproduces the field exactly. None of that is visible in
a polygon surface.

### One model produces both halves

The same Blender model yields the elevation data and the tile art: the
mesh is sampled onto the lattice for elevations, and the render is cut
up for tiles. Atari's own art was rendered and stored as predrawn
bitmaps, so this reconstructs their pipeline rather than inventing one.

The property that makes it worth doing is agreement by construction.
If the elevations and the art come from one mesh, the picture and the
physics cannot disagree about where a surface is. Two pipelines fed
from two sources could, and nothing would say so until a marble rolled
through a wall.

### Rust drives the ported C and does not reimplement it

The classifier and the painter are already in this tree, run on the
host, and are verified against the board. Rust calls them through a
host binary rather than carrying its own copies.

This is the keystone, and it matters most for the classifier.
`sis_1aa38` does not always reach the key table: corner 0 non-zero and
below 4096 answers with corner 0, four equal corners answer
`corner0 - ref - 4032`, exactly two distinct values answer a band code,
and only what falls through all of those is looked up. So a cell's
tile index is often COMPUTED, and the tool has to know which path each
tuple takes to know where its art must live. Driving the ported
routine makes that correct by construction; a second implementation
would need its own differential before anyone could trust it, which is
the duplication `make audit` exists to prevent elsewhere.

## The render settings are correctness, not style

The playfield names one tile per cell, so the number of distinct tile
images is bounded by the index space. The slice therefore has to
dedup, and it dedups only if a cell's pixels are a pure function of
that cell's own corner tuple.

Mandatory, and owned by the plugin so they cannot be set wrong:

- orthographic camera
- directional light only: no cast shadows, no ambient occlusion, no
  global illumination
- shading from the surface normal alone
- no anti-aliasing across cell boundaries
- palette quantization to the bit depth the stuffed planes give

Anything position-dependent makes two cells with identical corner
heights render differently, and the result is thousands of
near-identical tiles instead of a vocabulary. The failure is silent:
the render looks better and the tile budget is gone.

With those settings, the key table falls out of the art. Every cell
with the same corner tuple renders to identical pixels, so deduping
the slice yields exactly one tile per distinct tuple, and that set IS
the key table. Art and classification table are generated together
from one source instead of being matched up by hand.

## Render an atlas, and use the level render to check it

Rather than rendering the whole level and slicing it, enumerate the
corner tuples the level uses and render each one in isolation. That
gives the tile set with no alignment problem and dedup guaranteed.

Then render the whole level as well, and require that slicing it
reproduces the atlas applied to the elevation field. That agreement is
a gate in the shape this tree already uses: two routes to the same
bytes, and a mismatch names the cell that disagrees. It catches the
whole class of faults where the render picked up something
position-dependent nobody intended.

## Division of labor

**The Blender plugin** generates the lattice, constrains vertex
movement to integer Z steps, installs the camera and render preset,
and exports. It does not let the author configure the render, and it
makes no judgment about validity.

**Rust** reads the export, validates it, assigns tile indices by
driving the ported classifier, bakes the render into bitplane images,
compiles the elevation field into strips, streams, patches, a header
and the side tables, verifies the compile by running the ported
painter over the emitted blob and diffing against the authored field,
and emits the blob as assembler with symbol-relative pointers.

**The ported C** supplies the two oracles, through one host binary
that loads a blob and a memory image and reports what the classifier
and the painter did with it. That binary is independently useful for
reading Atari's own six levels.

## What the model has to respect

- **Heightfield only.** No overhangs, no undercuts. Not one Z per
  lattice vertex, though: a vertex carries one Z PER CELL THAT TOUCHES
  IT, up to four, and a vertical wall is two of those copies
  disagreeing rather than two adjacent vertices at different heights.
  A model that samples one Z per vertex cannot export a wall.
- **Integer Z on the lattice.** Corner heights are bytes. Sculpting
  smooth and quantizing afterward renders the smooth surface while the
  physics uses the stair-stepped one, so the marble will not go where
  the picture says. Model on the quantized lattice and render that
  mesh.
- **The quincunx, not a square grid.** 21 columns on odd rows, or the
  extraction will not line up.

Sampling and exporting from Blender is less work than parsing meshes in
Rust, and gives the same result.

## Artifacts, and which of them is the source of truth

Committed: a text height field, the atlas and level renders as images,
and a manifest carrying the level's own metadata (row count, origin,
player start tiles, spawn points with their class, side-table values).

Scratch: the `.blend`. It is the author's working file and git cannot
diff it. Treating it as the source of truth gives two sources of
truth, only one of which is reviewable.

## Where the new data lives

`docs/cartridge-expansion.md` has the budgets, and they are not
interchangeable.

**Program space.** ROM3 at `$30000-$3FFFF` is confirmed wired and
empty: 64KB with 16KB parts, 128KB with 32KB parts and OP3 strapped to
256. Our own height streams, our own key table and the new level blobs
go there. Nothing in the painter requires a stream to live in the
banked window: `sis_1ad54` resolves a pointer out of the level's own
table and then reads bytes through ordinary memory, so a level can
carry its own streams, which also keeps ported code out of the
`$080000` window that `docs/hw-seam-audits.md` forbids it to read.

**Graphics.** 19 empty sockets, with the pixel pipeline already
supporting the unstuffed planes. The empties split two ways and only
one of them gives more tiles: a socket on an unstuffed plane of a bank
already in use buys color depth, while more tiles needs another bank
and a reburned 6A PROM, with no PCB change. Tiles and motion objects
share one plane pool, so new tile art and new sprites compete for the
same sockets.

**Relocation already exists.** `tools/extents.py` rewrites every long
landing back inside the level blob as `sis_level_data + delta`, and
carries a patch mechanism for table slots. An emitter writing a new
blob is that machinery pointed the other way.

## Build order, each stage gated by something that already exists

1. **The C host oracle.** A `tools/` binary exposing the classifier
   and the painter over a supplied blob and memory image. HALF DONE,
   and from the other end: the classifier is in `level-editor/stamp`
   in Rust rather than exposed from C, and it is checked against the
   cartridge instead of against a port, which is the stronger
   comparison. Race 1's captured field needs 152 stamps, 151 of them
   in Atari's own 160-entry table, and the difference is the twelve
   patch-list cells the capture excludes. The painter is still only
   in C.
2. **Extract Atari's six levels** into the text height field format
   with it. Ground truth, and six worked examples of the real visual
   language to author against. Race 1 is done and committed at
   `level-editor/levels/practice-race.level`; the other five are not.
3. **The Rust compiler**, gated by byte-identical re-encode of those
   six. A tool that cannot reproduce level 1 exactly does not
   understand the format.
4. **The plugin**, gated by a round trip: import level 1's height
   field, export it untouched, compile, and require the original bytes
   back. That tests the whole chain and makes it impossible to ship a
   plugin whose export the compiler cannot read.

## Why the compiler is tractable

Decomposing a height field into strips looks like an open-ended
covering problem and is not, because the tiling discipline is fixed
and Atari's own data shows it.

Level 1's first strip records start at `(19,7)`, `(13,13)`, `(7,19)`,
all summing to `$1A`, with `cspan` and `rspan` of 7 and a step of 6
between groups. Since `colN` is `(col0 - 1) + cspan`, a span of 7
covers `col0` through `col0 + 6` and the next group starting 6 later
shares exactly one cell. One cell of overlap is what the corner
ownership rule requires: a cell at a strip's edge receives only the
corner words lying inside that strip, so the neighbor supplies the
rest. The strips overlap by one because the format makes them.

With the tiling fixed, each strip's sample sequence is determined by
the authored heights, and the only freedom left is which streams
exist. That is deduplication rather than search: `base` translates a
stream for free, the negate bit mirrors it, and the direction bits
give eight walk orders, so the job is to canonicalize each sequence
under those and hash it. Atari covers level 1's 66 strips with 12
streams that way.

The `$80` restart does the rest. A stream shorter than the walk loops,
so a flat diamond costs ONE BYTE with its height in `base`, and a
regular slope costs its period. That gives the editor a live authoring
signal worth showing: flat and periodic regions are nearly free, noisy
ones cost a byte per cell.

Two cautions for whoever writes it. A strip's stream restarts at its
head on every call, and the painter is called once
per strip per band, so stream position never carries across bands.
And a patch writes a cell's FIRST corner word only, so patches are
single-corner touch-ups and not a general fallback for a region the
strips got wrong.

## What is not settled

- **What a reference word means.** `+$18` is both the row count and
  the count of reference words, and classification bands are relative
  to the per-row value, so authored heights are coupled to it. Level 1
  uses `$0080` and `$4000`, and `$4000` is not a plausible height.
  Minting our own key table and reference stream defuses this for
  appearance, since we would control both ends, but not for physics:
  The height walker adds the per-row value to a per-cell delta in the
  height query, so it decides where the marble actually sits.
- ~~**How many 8x8 playfield tiles one terrain cell occupies.**~~
  SETTLED, and `docs/level-format.md` carries it. A playfield entry is
  TEN BITS, measured rather than inferred: the height walker
  (`$1CABA`) reads one back through a precomputed byte offset and
  shift per column, and the field's bit position relative to the row
  base comes out 0, 10, 20, 30 and on. Verified live at frame 600.
  So it is one entry per cell, the 54 bytes for 44 cells are not a
  coincidence, and the class table it indexes has 1024 entries. What
  remains open here is only how the isometric stagger aligns to the
  tile grid.
- **Whether band codes collide.** The dilemma this bullet used to
  pose, that the `$1000` through `$8000` corner flags sit above a ten
  bit field so either the pack truncates them or they are consumed
  first, is answered: they are consumed. A search sits between the
  classifier and the playfield, the wide code is its KEY and the
  narrow index is what gets stored. What is still open is whether two
  distinct codes can search to the same index. A collision means two
  different cell shapes drawing the same tile, so this has to be
  pinned before any art layout is committed.
- **The GCS bank mapping**, which sizes the art budget and says
  whether a 6A PROM reburn is needed. SP-276 Sheets 3B through 5A
  against the MAME driver.
- **Adding a seventh level** touches five per-level tables and four of
  them sit inside the verbatim ROM cut at `$1D35F-$251DD`, so the
  directory extension is its own decision. That is `z8r` territory and
  does not block the compiler.
