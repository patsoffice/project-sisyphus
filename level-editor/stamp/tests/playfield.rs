//! The packed terrain store's bit order and its row table.
//!
//! No images and no board: every expectation here is worked out by
//! hand from the packing, so these run everywhere.

use level_editor_core::lattice::Lattice;
use level_editor_stamp::playfield;

#[test]
fn a_block_holds_exactly_one_lattice_row_pair() {
    // TWO INDEPENDENT SIDES, which is the only reason this is a check
    // and not a restatement. The left is the LATTICE's shape, out of
    // core: a row pair is 22 cells then 21. The right is the BLOCK's
    // capacity, from the byte count the row table's stride gives and
    // the field width $1CABA's shift tables give. Neither knows about
    // the other, and they have to come out equal.
    //
    // An earlier version of this compared FIELDS * FIELD_BITS against
    // a literal 430, which is the same file's constants multiplied
    // out: it could only fail if somebody edited one of the two and
    // not the literal, which is a typo check wearing a proof's
    // clothes. Clippy called it constant and clippy was right.
    let lattice = Lattice::new(2);
    let pair = (lattice.row_width(0) + lattice.row_width(1)) as usize;
    assert_eq!(pair, playfield::FIELDS, "a block is not a lattice row pair");

    // And the block is the tightest fit for that many fields: one
    // more would not go in. Change FIELDS to 44 and the first of
    // these fails; shrink BLOCK_BYTES and it fails too.
    let capacity = playfield::BLOCK_BYTES * 8;
    assert!(
        playfield::FIELDS * playfield::FIELD_BITS <= capacity,
        "the fields do not fit in the block"
    );
    assert!(
        (playfield::FIELDS + 1) * playfield::FIELD_BITS > capacity,
        "another field would fit, so the block is bigger than a pair"
    );
}

#[test]
fn field_zero_is_the_top_ten_bits_of_byte_zero() {
    // THE BIT ORDER, PINNED. Field 0 full on is ten set bits from the
    // very top: 11111111 11000000. A round trip cannot catch a
    // consistent off-by-one or an LSB-first reading, so the expected
    // bytes are spelled out rather than compared with pack's own idea.
    let mut v = vec![0u16; playfield::FIELDS];
    v[0] = 0x3FF;
    let block = playfield::pack(&v).expect("pack");
    assert_eq!(block[0], 0xFF);
    assert_eq!(block[1], 0xC0);
    assert!(block[2..].iter().all(|&b| b == 0), "field 0 spilled");
}

#[test]
fn field_one_starts_at_bit_ten_and_not_at_a_byte() {
    // Field 1 is bits 10 to 19, so it straddles: the low six bits of
    // byte 1 and the top four of byte 2. A packing that aligned fields
    // to bytes or to words would put it somewhere tidier, and would
    // disagree with the board on every field after the first.
    let mut v = vec![0u16; playfield::FIELDS];
    v[1] = 0x3FF;
    let block = playfield::pack(&v).expect("pack");
    assert_eq!(block[0], 0x00);
    assert_eq!(block[1], 0x3F);
    assert_eq!(block[2], 0xF0);
    assert!(block[3..].iter().all(|&b| b == 0));
}

#[test]
fn the_last_field_ends_two_bits_short_of_the_block() {
    let mut v = vec![0u16; playfield::FIELDS];
    v[playfield::FIELDS - 1] = 0x3FF;
    let block = playfield::pack(&v).expect("pack");
    // Bits 420 to 429: the low four bits of byte 52, then the top six
    // of byte 53, leaving the block's last two bits clear. That `$FC`
    // and not `$C0` is the whole claim that the spare bits are at the
    // END of the block rather than distributed through it.
    assert_eq!(block[51], 0x00);
    assert_eq!(block[52], 0x0F, "field 42 starts at bit 420, byte 52 bit 4");
    assert_eq!(block[53], 0xFC, "and the block's last two bits stay clear");
}

#[test]
fn every_field_survives_a_round_trip() {
    let v: Vec<u16> = (0..playfield::FIELDS)
        .map(|k| ((k * 37 + 11) % 1024) as u16)
        .collect();
    let block = playfield::pack(&v).expect("pack");
    assert_eq!(playfield::unpack(&block).expect("unpack"), v);
}

#[test]
fn a_short_block_is_refused_rather_than_padded() {
    let short = vec![0u8; playfield::BLOCK_BYTES - 1];
    assert!(playfield::unpack(&short).is_err());
}

#[test]
fn the_row_table_jumps_bands_at_pair_sixty_three() {
    // THE JUMP IS THE POINT. Pairs 0 to 62 step $80, a hardware row,
    // and pair 62's block ends at $A01F84, inside the playfield. Pair
    // 63 is NOT $A01FCE: the table leaves for the unscanned
    // motion-object banks and changes to a $36 stride, packing blocks
    // back to back. Carrying the $80 arithmetic across that boundary
    // reads somebody else's bytes and answers a height anyway.
    assert_eq!(playfield::block_addr(0), 0x00A0_004E);
    assert_eq!(playfield::block_addr(8), 0x00A0_044E, "the pair read live");
    assert_eq!(playfield::block_addr(62), 0x00A0_1F4E);
    assert_eq!(
        playfield::block_addr(62) + playfield::BLOCK_BYTES as u32,
        0x00A0_1F84,
        "the last playfield block ends inside the region"
    );

    assert_eq!(playfield::block_addr(63), 0x00A0_2400);
    assert_ne!(
        playfield::block_addr(63),
        playfield::block_addr(62) + playfield::PAIR_STRIDE,
        "pair 63 must not continue the playfield's stride"
    );
    assert_eq!(playfield::block_addr(64), 0x00A0_2436);
    assert_eq!(playfield::block_addr(79), 0x00A0_2400 + 16 * 0x36);
}
