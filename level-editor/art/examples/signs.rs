//! Cut the signs the levels paint on themselves.
//!
//! `cargo run -p level-editor-art --example signs` rewrites them in
//! place. A check in `art/tests/sign.rs` fails when the committed file
//! and the code that draws it have come apart, so running this is how
//! a change to a letterform reaches the level.

use std::path::PathBuf;

use level_editor_art::sign;

fn main() {
    let into = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../levels/art");
    let at = into.join("goal.png");
    match level_editor_art::save(&sign::goal(), &at) {
        Ok(()) => println!("{}", at.display()),
        Err(e) => {
            eprintln!("{e}");
            std::process::exit(1);
        }
    }
}
