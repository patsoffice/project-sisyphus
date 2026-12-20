//! Print a small worked level in the interchange format.
//!
//! `cargo run -p level-editor-core --example sample`. It exists so the
//! format can be eyeballed without a round trip through MCP, and so a
//! reviewer can see what a committed level looks like.

use level_editor_core::format;
use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_core::render;

fn main() {
    let mut level = Level::new(8);
    level
        .fill_cells(Cell { row: 2, col: 3 }, 3, 4, 16384)
        .unwrap();
    print!("{}", render::ascii(&level));
    println!();
    print!("{}", format::write(&level));
}
