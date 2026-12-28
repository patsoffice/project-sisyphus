//! Race 1's derived library against the cartridge's own `+$26` table.
//!
//! IGNORED BECAUSE IT NEEDS IMAGES THIS REPO CANNOT CARRY.
//! `atari-assets/` is gitignored in the port's checkout and its
//! generated headers say "do not commit", so there is nothing to read
//! without a directory passed in, the same arrangement as the port's
//! `check-phosphor` and its `MAME_ROMS=`:
//!
//! ```text
//! SIS_ATARI_ASSETS=~/ws/project-sisyphus/atari-assets \
//!     cargo test -p level-editor-stamp -- --ignored
//! ```
//!
//! `#[ignore]` rather than a conditional skip on purpose. A test that
//! returns early when the variable is unset reports a pass, and a pass
//! is exactly what it has not earned; an ignored test is counted and
//! printed as ignored.

use std::path::PathBuf;

use level_editor_core::format;
use level_editor_core::level::Level;
use level_editor_stamp::classify::{self, Tables};
use level_editor_stamp::romdata::{ASSETS_ENV, Assets};

fn assets() -> Assets {
    match Assets::from_env() {
        Ok(Some(a)) => a,
        Ok(None) => panic!("{ASSETS_ENV} is not set; see this file's header"),
        Err(e) => panic!("{e}"),
    }
}

fn practice() -> Level {
    let path: PathBuf = [
        env!("CARGO_MANIFEST_DIR"),
        "..",
        "levels",
        "practice-race.level",
    ]
    .iter()
    .collect();
    let text = std::fs::read_to_string(&path)
        .unwrap_or_else(|e| panic!("reading {}: {e}", path.display()));
    // A STUB LOADER. These checks are about the stamps the height
    // field needs, and a decal costs stamps only once the render is
    // cut up, which is not what this file measures.
    let art = |_: &str| level_editor_core::decal::Art::new(1, 1, vec![0, 0, 0, 0]);
    format::parse_with_art(&text, art).unwrap_or_else(|e| panic!("parsing {}: {e}", path.display()))
}

#[test]
#[ignore = "needs the decoded images; set SIS_ATARI_ASSETS"]
fn the_header_states_the_same_counts_twice_over() {
    let assets = assets();
    let header = assets.header(0).expect("level 1's header");

    assert_eq!(header.addr, 0x2_BEE2, "the first of the six at $2BE00");
    assert_eq!(header.rows, 160, "+$18");
    assert_eq!(header.search_count, 160, "+$24");
    assert_eq!(header.search_tab, 0x8_1874, "+$26");
    // The key table begins two bytes past the search table's last
    // entry, so the two abut: $81874 + 160 * 2 is $819B4.
    assert_eq!(header.keytab, 0x8_19B4, "+$00");
    assert_eq!(
        header.search_tab + u32::from(header.search_count) * 2,
        header.keytab,
        "the search table should run right up to the key table"
    );
}

#[test]
#[ignore = "needs the decoded images; set SIS_ATARI_ASSETS"]
fn the_reference_stream_covers_exactly_the_painted_rows() {
    // 5 rows of $0080, 125 of $4000, 30 of $0080. The $4000 block is
    // rows 5 through 129, which is exactly the range the capture found
    // painted, and nothing in the level file told the stream that.
    let assets = assets();
    let header = assets.header(0).expect("header");
    let refs = assets.references(&header).expect("the +$0C stream");

    assert_eq!(refs.len(), 160);
    assert!(refs[0..5].iter().all(|r| *r == 0x0080), "the empty top");
    assert!(
        refs[5..130].iter().all(|r| *r == 0x4000),
        "the painted body"
    );
    assert!(
        refs[130..160].iter().all(|r| *r == 0x0080),
        "the empty tail"
    );
}

#[test]
#[ignore = "needs the decoded images; set SIS_ATARI_ASSETS"]
fn the_search_table_is_one_bank_and_it_is_sorted() {
    let assets = assets();
    let tables = assets.level_tables(0).expect("level 1's tables");

    assert_eq!(tables.bank, 0, "race 1's tables are in the first bank");
    assert_eq!(tables.search.len(), 160);
    assert!(
        tables.search.windows(2).all(|w| w[0] < w[1]),
        "the search compares unsigned on a sorted table"
    );
    assert_eq!(tables.search[0], 0x0000, "the all-void cell");
    assert_eq!(*tables.search.last().unwrap(), 0xF048);
    // 19 longs and the terminator.
    assert_eq!(tables.keys.len(), 20);
    assert_eq!(*tables.keys.last().unwrap(), 0xFFFF_FFFF);
}

#[test]
#[ignore = "needs the decoded images; set SIS_ATARI_ASSETS"]
fn the_vocabulary_has_no_entry_for_two_opposite_corners() {
    // THE RIM RULE, FROM THE CARTRIDGE'S SIDE. The corner flags are
    // $1000 for +$2, $2000 for +$4, $4000 for +$6 and $8000 for +$0,
    // so $5000 is west with east and $A000 is north with south. Both
    // are absent and every other combination is present, which is the
    // same fact core's own
    // `every_rim_cell_of_the_practice_race_has_two_adjacent_corners`
    // measures from the painted field.
    let assets = assets();
    let tables = assets.level_tables(0).expect("tables");

    let mut seen = [false; 16];
    for code in &tables.search {
        seen[(code >> 12) as usize] = true;
    }
    assert!(!seen[0x5], "$5000 is west with east, an opposite pair");
    assert!(!seen[0xA], "$A000 is north with south, an opposite pair");
    for (flags, present) in seen.iter().enumerate() {
        if flags == 0x5 || flags == 0xA {
            continue;
        }
        assert!(present, "${flags:X}000 has no entries");
    }
}

#[test]
#[ignore = "needs the decoded images; set SIS_ATARI_ASSETS"]
fn our_height_field_needs_the_stamps_the_cartridge_carries() {
    // THE WHOLE POINT. Classifying the captured field and collecting
    // the distinct codes answers the library that field requires. If
    // the height field, the lattice, the word to corner mapping or the
    // classifier were wrong, the codes would land outside Atari's own
    // 160 entries, because those 160 are the library THIS geometry
    // implies and nothing else.
    let assets = assets();
    let diffs = assets.difftab().expect("$1EC28");
    let rom = assets.level_tables(0).expect("tables");
    let tables = Tables::new(&diffs, &rom.keys).expect("well formed");

    let level = practice();
    let lib = classify::library(&level, &rom.references, &tables).expect("classifies");

    assert_eq!(lib.len(), 152, "distinct codes the field needs");

    // THE ONE CODE THE TABLE HAS NOT GOT, and it is accounted for: the
    // twelve patch-list cells in rows 11 through 16. The capture
    // excludes the patch passes $1ABC4 and $1A658, so corner +$0 is
    // still zero where the finished level holds a literal tile code,
    // and the file's own header says so.
    assert_eq!(lib.missing(&rom.search), vec![0x7FC0]);
    assert_eq!(lib.demand[&0x7FC0], 12, "the patch list's cells");

    // THE SAME TWELVE CELLS FROM THE OTHER SIDE. What the table holds
    // and the field never asks for is exactly the literal codes those
    // cells take once patched.
    assert_eq!(
        lib.unused(&rom.search),
        vec![
            0x0800, 0x0802, 0x0804, 0x0806, 0x0808, 0x080A, 0x080C, 0x080E, 0x0810
        ]
    );

    // And the two sides close over the whole table with nothing left
    // over: 151 shared plus those 9 is 160.
    let shared = lib.len() - lib.missing(&rom.search).len();
    assert_eq!(shared, 151);
    assert_eq!(shared + lib.unused(&rom.search).len(), rom.search.len());
}

#[test]
#[ignore = "needs the decoded images; set SIS_ATARI_ASSETS"]
fn every_entry_of_the_real_table_searches_to_its_own_index() {
    // $1ABD4 on the table it was written for: 160 entries, not a power
    // of two, spanning $0000 to $F048 so the unsigned comparison is
    // load bearing at the top end.
    let assets = assets();
    let rom = assets.level_tables(0).expect("tables");

    for (want, key) in rom.search.iter().copied().enumerate() {
        let (index, found) = classify::search(&rom.search, key);
        assert!(found, "${key:04X} is an entry and the search missed it");
        assert_eq!(index, want, "${key:04X} answered index {index}");
    }
}

#[test]
#[ignore = "needs the decoded images; set SIS_ATARI_ASSETS"]
fn the_program_image_that_does_not_map_one_to_one_is_refused() {
    // program.bin carries the difference table $10000 below its
    // address. Reading it there answers band indices wrong by three
    // bands that look entirely well formed: 20 of race 1's codes fell
    // outside the table instead of 1, every one a plausible band code.
    // The refusal is what makes that a failure rather than an answer.
    let dir = match std::env::var_os(ASSETS_ENV) {
        Some(d) => PathBuf::from(d),
        None => panic!("{ASSETS_ENV} is not set; see this file's header"),
    };
    if !dir.join("program.bin").exists() {
        return;
    }

    // Open a directory holding only the off-by-$10000 image under the
    // name the reader wants, so the mapping check is what fires.
    let tmp = std::env::temp_dir().join("sis-stamp-mapping-check");
    std::fs::create_dir_all(&tmp).expect("a scratch directory");
    std::fs::copy(dir.join("program.bin"), tmp.join("marble_program.bin"))
        .expect("copying the wrong image into place");
    std::fs::copy(dir.join("slapstic.bin"), tmp.join("slapstic.bin")).expect("copying the bank");

    let e = Assets::open(&tmp).expect_err("program.bin does not map 1:1");
    let text = e.to_string();
    assert!(text.contains("does not map 1:1"), "{text}");
    assert!(
        text.contains("$10000 off"),
        "it should say how far off: {text}"
    );

    std::fs::remove_dir_all(&tmp).ok();
}
