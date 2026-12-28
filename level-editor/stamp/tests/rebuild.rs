//! Checks for the dump reader and the learned code vocabulary.
//!
//! NO ROM IMAGES AND NO BOARD. The difference table below is the same
//! hand-built one `classify.rs` uses, so a level's heights classify
//! here without the cartridge, and the vocabulary can then be asked
//! whether it gives those heights back.

use level_editor_core::lattice::Cell;
use level_editor_core::level::Level;
use level_editor_stamp::classify::{self, Tables};
use level_editor_stamp::playfield::Dump;
use level_editor_stamp::rebuild::{CornerSpec, Vocabulary};

const REF: i16 = 0x4000;

fn diffs() -> Vec<i16> {
    let mut out = vec![-1i16; 0x100];
    for (diff, band) in [
        (1, 0),
        (2, 1),
        (3, 2),
        (4, 3),
        (5, 4),
        (6, 5),
        (7, 6),
        (8, 7),
    ] {
        out[diff] = band;
    }
    out[10] = 8;
    out
}

#[test]
fn a_dump_keeps_each_run_at_its_own_address() {
    // THE ADDRESS KEYED PROPERTY, and the edit that breaks it is
    // reading the dump as one contiguous block from the first address:
    // the second run would then land at $A00010 instead of $A01000 and
    // every block past the gap would be read from the wrong bytes.
    let dump = Dump::parse(
        "$A00000  01 02 03 04 05 06 07 08  09 0A 0B 0C 0D 0E 0F 10\n\
         $A01000  11 12 13 14 15 16 17 18  19 1A 1B 1C 1D 1E 1F 20\n",
    )
    .expect("two runs");
    assert_eq!(dump.len(), 32, "both runs are held");
    assert_eq!(dump.get(0xA0_0000, 4), vec![1, 2, 3, 4]);
    assert_eq!(
        dump.get(0xA0_1000, 4),
        vec![0x11, 0x12, 0x13, 0x14],
        "the second run answers at its own address, not after the first"
    );
    assert_eq!(
        dump.get(0xA0_0010, 4),
        vec![0, 0, 0, 0],
        "the gap is not the second run slid down"
    );
}

#[test]
fn a_dump_reports_what_it_does_not_hold() {
    // A BLOCK THAT IS ONLY PARTLY READ MUST BE REFUSABLE. Zeros unpack
    // into perfectly good stamp indices of 0, which classify as void,
    // so a caller that could not tell a missing block from an empty
    // one would quietly erase a band of the course and report every
    // cell in it as agreeing.
    let dump = Dump::parse("$A00000  01 02 03 04 05 06 07 08\n").expect("one run");
    assert_eq!(dump.covers(0xA0_0000, 8), 8, "all of it is there");
    assert_eq!(dump.covers(0xA0_0000, 16), 8, "half of it is there");
    assert_eq!(dump.covers(0xA0_1000, 8), 0, "none of it is there");
    assert_eq!(
        dump.get(0xA0_0000, 16)[8..],
        [0u8; 8],
        "what is missing reads as zero"
    );
}

#[test]
fn a_dump_drops_the_ascii_gutter_and_the_address_sigil() {
    let dump = Dump::parse("$A00000  41 42 43 44  |ABCD|\n").expect("a gutter");
    assert_eq!(dump.len(), 4, "the gutter is not four more bytes");
    assert_eq!(dump.get(0xA0_0000, 4), vec![0x41, 0x42, 0x43, 0x44]);
}

#[test]
fn a_void_corner_stays_void_at_every_reference() {
    // VOID IS ABSOLUTE AND NOT A DELTA. Storing a zero corner as
    // `Delta(-reference)` would reproduce it at the reference it was
    // learned at and nowhere else, so the rim would drift row by row
    // as the reference stream moved under it.
    let void = CornerSpec::Void;
    for reference in [0i16, 0x0080, 0x4000, 0x7000] {
        assert_eq!(
            void.at(reference),
            0,
            "a void corner moved with the reference"
        );
    }
    let delta = CornerSpec::Delta(0x40);
    assert_eq!(delta.at(0x4000), 0x4040, "a live corner does follow it");
    assert_eq!(delta.at(0x0080), 0x00C0);
}

#[test]
fn a_learned_code_gives_back_heights_that_classify_to_it() {
    // THE WHOLE POINT OF THE VOCABULARY, run as a round trip. Learn
    // every code a level produces, then ask each code for a quadruple
    // and classify that quadruple: it must come back as the same code.
    // An inverse that dropped the reference, mixed up the corner
    // order, or read the band's smaller corner as the larger would
    // fail here, and would otherwise only show up as a level that
    // rendered slightly wrong.
    let d = diffs();
    let keys = vec![0x0000_0000u32, 0xFFFF_FFFF];
    let tables = Tables::new(&d, &keys).expect("well formed tables");

    let mut level = Level::new(8);
    // A flat shelf, a step across it, and a void edge, so the flat,
    // band and void roads are all represented.
    level
        .fill_cells(Cell { row: 2, col: 2 }, 4, 6, REF)
        .unwrap();
    level
        .set_cell_heights(Cell { row: 3, col: 3 }, [REF + 4, REF + 4, REF, REF])
        .unwrap();
    level
        .set_cell_heights(Cell { row: 3, col: 4 }, [REF + 8, REF, REF, REF + 8])
        .unwrap();
    level
        .set_cell_heights(Cell { row: 4, col: 3 }, [0, REF, REF, 0])
        .unwrap();

    let references = vec![REF; 8];
    let vocab = Vocabulary::learn(&level, &references, &tables).expect("learned");
    assert!(
        vocab.conflicts.is_empty(),
        "two cells disagreed about what a code means: {:?}",
        vocab.conflicts
    );
    assert!(vocab.len() >= 4, "only {} codes learned", vocab.len());

    let mut checked = 0;
    for (cell, class) in classify::classes(&level, &references, &tables).expect("classes") {
        let spec = vocab.get(class.code).unwrap_or_else(|| {
            panic!(
                "code ${:04X} from cell {cell:?} was not learned",
                class.code
            )
        });
        let heights = [
            spec[0].at(REF),
            spec[1].at(REF),
            spec[2].at(REF),
            spec[3].at(REF),
        ];
        let again = classify::classify(&tables, REF, heights);
        assert_eq!(
            again.code, class.code,
            "code ${:04X} rebuilt as {heights:?}, which classifies as ${:04X}",
            class.code, again.code
        );
        checked += 1;
    }
    assert!(
        checked > 0,
        "nothing was classified, so nothing was checked"
    );
}
