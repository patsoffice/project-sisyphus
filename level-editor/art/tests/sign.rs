//! Checks for the signs a level paints on itself.

use std::path::PathBuf;

use level_editor_art::{self as art, sign};

fn committed(name: &str) -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR"))
        .join("../levels/art")
        .join(name)
}

#[test]
fn the_committed_goal_sign_is_what_the_code_cuts() {
    // THE ONE CHECK THAT KEEPS A PNG FROM GOING STALE. The level reads
    // a file, so the file has to be committed; the letterforms live in
    // code, so the two can drift, and nothing else in the suite looks
    // at both. Changing a glyph fails this until
    // `cargo run -p level-editor-art --example signs` has been run.
    let path = committed("goal.png");
    let read = art::load(&path).expect("the committed sign loads");
    let cut = sign::goal();
    assert_eq!(
        (read.width(), read.height()),
        (cut.width(), cut.height()),
        "{} is a different size from what sign::goal cuts",
        path.display()
    );
    let differ = read
        .pixels()
        .iter()
        .zip(cut.pixels())
        .filter(|(a, b)| a != b)
        .count();
    assert_eq!(
        differ,
        0,
        "{} differs from sign::goal in {differ} bytes; rerun the signs example",
        path.display()
    );
}

#[test]
fn the_sign_carries_its_three_pens_and_nothing_else() {
    // A SIGN IS FLAT PENS, not a gradient and not a blend. The palette
    // pass has to find the lettering as ONE reserved entry, because
    // the hardware recolors it to the winning marble; a fourth value
    // from a stray antialiased edge is an entry that pass would have
    // to guess about.
    let art = sign::goal();
    let mut seen: Vec<[u8; 4]> = Vec::new();
    for p in art.pixels().chunks(4) {
        let p: [u8; 4] = p.try_into().expect("four bytes a pixel");
        if !seen.contains(&p) {
            seen.push(p);
        }
    }
    seen.sort_unstable();
    let mut want = [sign::BORDER, sign::FACE, sign::LETTER];
    want.sort_unstable();
    assert_eq!(seen, want, "the sign uses pens outside its three");

    // And the lettering pen is distinct from the edge it sits next to,
    // which is the whole reason it can be cycled on its own.
    assert_ne!(sign::LETTER, sign::BORDER);
}

#[test]
fn a_plaque_refuses_a_word_it_cannot_fit() {
    // SIZED AGAINST THE BOX, so a sign that would run off its own
    // plaque says so instead of drawing a word with its ends cut off.
    let e = sign::plaque("GOAL", (2, 3)).unwrap_err();
    assert!(e.contains("plaque is"), "unhelpful refusal: {e}");
    let e = sign::plaque("GOAL", (8, 1)).unwrap_err();
    assert!(e.contains("plaque is"), "unhelpful refusal: {e}");
    let e = sign::plaque("STOP", (8, 3)).unwrap_err();
    assert!(e.contains("does not cut"), "unhelpful refusal: {e}");
}

#[test]
fn the_practice_race_loads_with_the_sign_it_paints() {
    // THE CHECK THE STUBS IN core AND stamp LEAN ON. Both parse this
    // same level with a loader that answers one clear pixel, because
    // neither crate can decode a PNG; that is only honest while
    // somewhere loads it for real. Here is that somewhere.
    let level = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../levels/practice-race.level");
    let loaded = art::load_level(&level).unwrap_or_else(|e| panic!("{e}"));
    let decals = loaded.decals();
    assert_eq!(decals.len(), 1, "the practice race paints one sign");

    let goal = &decals[0];
    assert_eq!(goal.source(), "art/goal.png");
    assert_eq!(goal.span(), (8, 3), "the plaque is eight cells by three");
    assert!(
        !goal.is_lit(),
        "the lettering must carry its pen's own value, not a shaded one"
    );
    // Its art is the committed sign and not some other file that
    // happens to be there.
    assert_eq!(goal.art().pixels(), sign::goal().pixels());
}
