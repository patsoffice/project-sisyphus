//! Render a worked level to a PNG, to look at without MCP.
//!
//! `cargo run -p level-editor-core --example preview -- /tmp/out.png`
//!
//! The scene is chosen to exercise the shader rather than to be a
//! plausible level: a wide base, a block raised above it so there is
//! something to cast a shadow ONTO, and a graded run so slopes shade.

use level_editor_core::lattice::{Cell, Corner};
use level_editor_core::level::Level;
use level_editor_core::{png, raycast};

const BASE: i16 = 16384;

fn main() {
    let path = std::env::args().nth(1).unwrap_or("/tmp/preview.png".into());

    let mut level = Level::new(24);
    level
        .fill_cells(Cell { row: 2, col: 2 }, 18, 16, BASE)
        .unwrap();
    // A block standing well above the base, to cast onto it.
    level
        .fill_cells(Cell { row: 6, col: 6 }, 6, 5, BASE + 320)
        .unwrap();

    // A graded run down one side: each corner row a step lower, so the
    // surface slopes and the diffuse term has something to vary over.
    for row in 2..20 {
        for k in 12..17 {
            let step = i16::try_from(row - 2).unwrap() * 12;
            let _ = level.set_height(Corner { row, k }, BASE + 220 - step);
        }
    }

    let opts = raycast::Options::default();
    let image = raycast::render(&level, &opts);
    let bytes = png::rgb(image.width, image.height, &image.pixels);
    std::fs::write(&path, &bytes).unwrap();
    println!(
        "{path}: {}x{}, {} bytes",
        image.width,
        image.height,
        bytes.len()
    );
}
