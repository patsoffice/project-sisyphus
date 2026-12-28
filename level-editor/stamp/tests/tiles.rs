//! The cartridge's tile art, decoded as the board decodes it.
//!
//! The pure checks run anywhere. The ones that read chips are
//! `#[ignore]` and need a romset directory in `$SIS_MAME_ROMS`, the
//! same arrangement the ROM image tests use:
//!
//! ```text
//! SIS_MAME_ROMS=~/ws/mame-runtime/roms/marble \
//!     cargo test -p level-editor-stamp --test tiles -- --ignored
//! ```

use std::path::PathBuf;

use level_editor_stamp::tiles;

fn romdir() -> PathBuf {
    PathBuf::from(
        std::env::var("SIS_MAME_ROMS")
            .expect("set SIS_MAME_ROMS to a directory of the loose marble chips"),
    )
}

#[test]
fn the_prom_bank_bits_run_from_bank_four_down_to_bank_one() {
    // THE BUG THIS CATCHES COSTS A BLANK SHEET, NOT A WRONG ONE. Bit 7
    // is bank 4 and bit 4 is bank 1. Number them the other way round
    // and the cartridge's own $E0 picks bank 4, whose base is past the
    // end of a $100000 region, so every entry falls back to a blank
    // tile and the decode reports success.
    //
    // $E0 is not invented: it is 136033.118's entry 0.
    assert_eq!(tiles::bank_for(0xE0, 0x1F), Some(1), "$E0 clears bit 4");
    assert_eq!(tiles::bank_for(0xD0, 0xFF), Some(2), "$D0 clears bit 5");
    assert_eq!(tiles::bank_for(0xB0, 0xFF), Some(3), "$B0 clears bit 6");
    assert_eq!(tiles::bank_for(0x70, 0xFF), Some(4), "$70 clears bit 7");

    // PROM2 is consulted only once PROM1 has declined, and bank 7 is
    // bank 6's bit with $08 also clear.
    assert_eq!(tiles::bank_for(0xF0, 0xBF), Some(5));
    assert_eq!(tiles::bank_for(0xF0, 0x7F), Some(6));
    assert_eq!(tiles::bank_for(0xF0, 0x77), Some(7));
    assert_eq!(tiles::bank_for(0xF0, 0xFF), None, "nothing selected");

    // The lowest numbered clear bit wins, so a word clearing several
    // takes bank 1 and not bank 4.
    assert_eq!(tiles::bank_for(0x00, 0x00), Some(1));
}

#[test]
fn full_intensity_passes_a_component_through_and_zero_blacks_it() {
    // IIII RRRR GGGG BBBB, each nibble widened by replication. At
    // intensity $F the scale is (255 * c) >> 8, which is c - 1 for a
    // full component, so white comes out $FE and not $FF: the board
    // does not reach 255 and a renderer that "corrects" that is
    // drawing something the cabinet never showed.
    assert_eq!(tiles::irgb4444(0xFFFF), [0xFE, 0xFE, 0xFE]);
    assert_eq!(tiles::irgb4444(0x0FFF), [0, 0, 0], "no intensity, no color");
    assert_eq!(tiles::irgb4444(0xFF00), [0xFE, 0, 0], "red only");
    assert_eq!(tiles::irgb4444(0xF0F0), [0, 0xFE, 0], "green only");
    assert_eq!(tiles::irgb4444(0xF00F), [0, 0, 0xFE], "blue only");
}

#[test]
#[ignore = "needs SIS_MAME_ROMS"]
fn the_region_is_erased_to_ff_and_then_inverted_whole() {
    let region = tiles::load_region(&romdir()).expect("load the chips");
    assert_eq!(region.len(), tiles::TILE_REGION);

    // A GAP READS ZERO, which is what the inversion is for: the region
    // is erased to $FF and then complemented, so a byte no chip covers
    // ends up 0 and an absent bitplane contributes nothing to a pen.
    // $50000 to $7FFFF is bank 1's unpopulated tail.
    assert!(
        region[0x5_0000..0x8_0000].iter().all(|&b| b == 0),
        "the gap above bank 1's five planes is not erased to zero"
    );

    // And a byte a chip DOES cover is that chip's byte complemented.
    let chip = std::fs::read(romdir().join("136033.137")).expect("read 136033.137");
    for at in [0usize, 1, 0x100, 0x3FFF] {
        assert_eq!(
            region[at], !chip[at],
            "region byte ${at:X} is not 136033.137's complement"
        );
    }
}

#[test]
#[ignore = "needs SIS_MAME_ROMS"]
fn the_playfield_banks_decode_and_carry_art() {
    let gfx = tiles::build(&romdir()).expect("build the tile graphics");
    assert!(gfx.banks.len() > 1, "no bank was decoded at all");

    let bank = &gfx.banks[1];
    assert_eq!(bank.bpp, 5, "the playfield's bank is five planes deep");

    // THE SHEET MUST NOT BE BLANK, and must not be solid either. A
    // reversed plane list or a missed inversion gives a uniform field,
    // which is exactly what an unmapped bank gives, so counting
    // distinct pens is what tells a decode from a fallback.
    let mut seen = [false; 32];
    for tile in 0..tiles::TILES_PER_BANK {
        for y in 0..tiles::TILE_H {
            for &pen in bank.row(tile, y) {
                seen[pen as usize] = true;
            }
        }
    }
    let used = seen.iter().filter(|&&s| s).count();
    assert!(
        used > 16,
        "only {used} of 32 pens appear, which is a bank that did not decode"
    );
}

#[test]
#[ignore = "needs SIS_MAME_ROMS"]
fn a_playfield_word_resolves_through_the_prom_and_not_by_its_low_bits() {
    let gfx = tiles::build(&romdir()).expect("build the tile graphics");

    // $0062 is a real word from the live playfield at $A00406. Its
    // PROM row is 0, so the code is the low byte alone and the bank is
    // whatever entry 0 names.
    let sel = gfx.select(0x0062, 0);
    assert_eq!(sel.bank, 1);
    assert_eq!(sel.code & 0xFF, 0x62);
    assert!(!sel.hflip);

    // Bit 15 is the mirror and is NOT part of the code: a reader that
    // masks the low ten bits would make these two the same tile.
    let flipped = gfx.select(0x8062, 0);
    assert!(flipped.hflip);
    assert_eq!(flipped.code, sel.code, "the mirror changed the code");
}
