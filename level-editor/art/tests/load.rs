//! Checks for loading a decal's art off disk.

use std::path::PathBuf;

use level_editor_art as art;
use level_editor_core::format::FORMAT_VERSION;
use level_editor_core::png;

/// A fresh directory under the test's own temporary root, so two runs
/// cannot read each other's files.
fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("level-editor-art-{name}-{}", std::process::id()));
    std::fs::create_dir_all(&dir).expect("a scratch directory");
    dir
}

#[test]
fn a_png_loads_with_its_pixels_and_an_opaque_alpha() {
    // THE PIXELS ARE DISTINCT ON PURPOSE. A loader that transposed the
    // image, or read the rows backwards, would pass on a solid patch
    // and on anything symmetric, and so would one that dropped a
    // channel if every channel held the same value.
    let pixels: Vec<u8> = vec![
        10, 20, 30, // (0,0)
        40, 50, 60, // (1,0)
        70, 80, 90, // (0,1)
        100, 110, 120, // (1,1)
    ];
    let dir = scratch("opaque");
    let path = dir.join("patch.png");
    std::fs::write(&path, png::rgb(2, 2, &pixels)).expect("writes");

    let loaded = art::load(&path).expect("loads");
    assert_eq!((loaded.width(), loaded.height()), (2, 2));
    let want: Vec<u8> = pixels
        .chunks(3)
        .flat_map(|p| [p[0], p[1], p[2], 255])
        .collect();
    assert_eq!(loaded.pixels(), want.as_slice());
}

#[test]
fn art_in_a_format_this_does_not_read_is_refused() {
    // NAMED RATHER THAN SNIFFED, so a level that asks for art nobody
    // can decode says so at load instead of rendering without it. The
    // refusal has to name the extension: the whole point is telling an
    // author which of their files this cannot open.
    let dir = scratch("refuse");
    let path = dir.join("banner.svg");
    std::fs::write(&path, b"<svg/>").expect("writes");

    let e = art::load(&path).unwrap_err();
    assert!(
        e.contains("svg"),
        "the refusal does not name the format: {e}"
    );

    let bare = dir.join("banner");
    std::fs::write(&bare, b"nothing").expect("writes");
    let e = art::load(&bare).unwrap_err();
    assert!(e.contains("extension"), "unhelpful refusal: {e}");
}

#[test]
fn a_levels_art_is_found_beside_the_level_and_not_beside_the_process() {
    // RUN FROM A DIRECTORY THAT IS NOT THE LEVEL'S, which is the whole
    // check: resolving against the working directory would pass when
    // the test happens to run from the level's own folder, and the
    // cargo invocation decides that rather than the code.
    let dir = scratch("beside");
    let level = dir.join("tiny.level");
    std::fs::write(dir.join("dot.png"), png::rgb(1, 1, &[7, 8, 9])).expect("writes");
    std::fs::write(
        &level,
        // BUILT FROM THE CONSTANT, not spelled out. What this checks
        // is where the art is looked for; pinning a version here
        // would make every grammar change fail it for no reason, and
        // core's own format tests already guard the version.
        format!("sisyphus-level {FORMAT_VERSION}\nrows 1\ncolumns 1\ndecal\n0 0 1 1 0 lit dot.png\ncells\n0 .\n"),
    )
    .expect("writes");

    let loaded = art::load_level(&level).expect("loads");
    assert_eq!(loaded.decals().len(), 1);
    assert_eq!(loaded.decals()[0].source(), "dot.png");
    assert_eq!(loaded.decals()[0].art().pixels(), &[7, 8, 9, 255]);

    // And a level naming art that is not beside it fails, rather than
    // loading with the decal quietly left out.
    let orphan = dir.join("orphan.level");
    std::fs::write(
        &orphan,
        format!("sisyphus-level {FORMAT_VERSION}\nrows 1\ncolumns 1\ndecal\n0 0 1 1 0 lit gone.png\ncells\n0 .\n"),
    )
    .expect("writes");
    let e = art::load_level(&orphan).unwrap_err();
    assert!(e.contains("gone.png"), "the refusal does not name it: {e}");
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
    assert_eq!(goal.span(), (8, 3), "the sign is eight cells by three");
    assert!(
        !goal.is_lit(),
        "the lettering must carry its pen's own value, not a shaded one"
    );

    // THE ART REALLY DECODED. The sign is drawn by hand now rather
    // than cut by code, so there is no generator left to compare it
    // against; what can still go wrong is the stub loader answering
    // here, and that answers a single clear pixel. Eight facets at
    // the eight pixels finished art uses is 64 by 24, and a sign that
    // paints has more than one pen in it.
    let art = goal.art();
    assert_eq!(
        (art.width(), art.height()),
        (64, 24),
        "the sign did not decode: a stub loader answers 1x1"
    );
    let pens: std::collections::BTreeSet<&[u8]> = art.pixels().chunks(4).collect();
    assert!(pens.len() > 1, "the sign decoded to a single flat pen");
}
