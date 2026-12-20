//! A scene built only from the primitive library, to look at.
//!
//! `cargo run -p level-editor-core --example primitives -- /tmp/out.png`
//!
//! Two platforms at different heights joined by a FITTED run, a
//! flight of terraces beside them, and a rim on the upper platform:
//! the shapes the arcade races are made of.
//!
//! THE HEIGHTS HERE ARE SMALL ON PURPOSE. One world unit is
//! `height_unit` of the format's height, 64 by default, so a step of
//! a few hundred becomes several cells of relief and the skirt turns
//! every platform into a tower. That ratio is unmeasured, and this
//! scene is a reminder of how much it decides.

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_core::shapes::{Axis, MAX_GRADE, Region};
use level_editor_core::{png, raycast};

const LOW: i16 = 16384;
const RISE: i16 = 160;

fn main() {
    let path = std::env::args()
        .nth(1)
        .unwrap_or("/tmp/primitives.png".into());
    let mut level = Level::new(34);

    level
        .fill_cells(Cell { row: 2, col: 3 }, 6, 7, LOW)
        .unwrap();
    level
        .fill_cells(Cell { row: 24, col: 3 }, 6, 7, LOW + RISE)
        .unwrap();

    let made = level
        .connect(
            Cell { row: 5, col: 6 },
            Cell { row: 26, col: 6 },
            3,
            MAX_GRADE,
        )
        .expect("the run fits");
    println!(
        "connect: {} cells long, {} wide, {} to {}, {:.1} per cell",
        made.length, made.width, made.from_height, made.to_height, made.grade
    );

    level
        .steps(Region::new(8, 12, 16, 6), LOW, LOW + RISE, 5, Axis::Row)
        .unwrap();

    let lifted = level.rim(Region::new(24, 3, 6, 7), 40).unwrap();
    println!("rim: {lifted} corners lifted");

    let opts = raycast::Options {
        skirt: 1.5,
        ..raycast::Options::default()
    };
    let image = raycast::render(&level, &opts);
    let bytes = png::rgb(image.width, image.height, &image.pixels);
    std::fs::write(&path, &bytes).unwrap();
    println!("{path}: {}x{}", image.width, image.height);
}
