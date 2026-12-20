//! A Marble Madness II style maze, built from the primitives.
//!
//! `cargo run -p level-editor-core --example maze -- /tmp/maze.png`
//!
//! MM2's levels are mazes and almost all of them are bilaterally
//! symmetric, so the way to author one is to build the left half and
//! reflect it. This does exactly that: concentric rings, a corridor
//! cut through them, a run down to the middle, and one `mirror` call
//! to make the right half.

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_core::shapes::Region;
use level_editor_core::{png, raycast};

const FLOOR: i16 = 16384;
const STEP: i16 = 56;

fn main() {
    let path = std::env::args().nth(1).unwrap_or("/tmp/maze.png".into());
    let mut level = Level::new(28);
    let board = Region::new(2, 2, 24, 18);

    // Concentric rings, each a little higher: the Astral maze's own
    // shape, and three calls rather than a hand-placed frame.
    for (i, inset) in [0, 3, 6].into_iter().enumerate() {
        let ring = Region::new(
            board.from.row + inset,
            board.from.col + inset,
            board.rows - 2 * inset,
            board.cols - 2 * inset,
        );
        level.ring(ring, 2, FLOOR + STEP * i as i16).unwrap();
    }

    // A corridor cut through the left side, so there is a way in.
    level
        .fill_cells(Cell { row: 11, col: 2 }, 3, 8, FLOOR)
        .unwrap();

    // Build only the LEFT half, then reflect it.
    let wrote = level.mirror(board).unwrap();
    println!("mirror: {wrote} corners reflected");

    let counts = level.counts();
    println!(
        "{} solid, {} edge, {} void",
        counts.solid, counts.edge, counts.void
    );

    let opts = raycast::Options {
        skirt: 1.5,
        ..raycast::Options::default()
    };
    let image = raycast::render(&level, &opts);
    let bytes = png::rgb(image.width, image.height, &image.pixels);
    std::fs::write(&path, &bytes).unwrap();
    println!("{path}: {}x{}", image.width, image.height);
}
