//! The game's own terrain store, packed into the playfield's RAM.
//!
//! NOT THE HARDWARE TILEMAP, which shares the same rows. Each `$80`
//! row of playfield RAM carries 36 tilemap words at `+$06` and, at
//! `+$4E`, the first 50 bytes of a packed block that runs over the row
//! boundary into the next row's `+$00`. The game keeps its heights in
//! the columns the display never reaches, and `$1CABA` asks THAT when
//! it wants a height. See `docs/level-format.md`.
//!
//! A BLOCK IS A ROW PAIR. 54 bytes is 432 bits, which holds 43
//! complete ten-bit fields with two bits spare, and 43 is 22 + 21:
//! the even row's cells and the odd row's. The lattice's own shape is
//! what makes that the right reading rather than a coincidence of
//! arithmetic.

/// Bytes in one row pair's packed block.
pub const BLOCK_BYTES: usize = 0x36;

/// Ten-bit fields in a block: a lattice row pair.
pub const FIELDS: usize = 43;

/// Bits in one field. The value indexes the level's search table, so
/// it is a stamp index and not a tile code.
pub const FIELD_BITS: usize = 10;

/// The playfield region's base.
pub const PLAYFIELD_ADDR: u32 = 0x00A0_0000;

/// Pair 0's block, as an offset into the playfield region.
pub const FIRST_BASE: u32 = 0x4E;

/// The step between blocks while they are inside the playfield: one
/// hardware row, 64 words.
pub const PAIR_STRIDE: u32 = 0x80;

/// The last pair whose block is in the playfield region.
///
/// `$4E + 62 * $80 = $1F4E`, which ends at `$1F84`, inside the
/// region's `$2000`. Pair 63's entry is `$2400`, not `$1FCE`: the
/// table JUMPS into the unscanned motion-object banks and changes
/// stride, so continuing the `$80` arithmetic past here reads
/// somebody else's bytes and answers a height anyway.
pub const LAST_IN_PLAYFIELD: u32 = 62;

/// Where pair 63 and up continue, inside motion-object RAM.
pub const SPILL_ADDR: u32 = 0x00A0_2400;

/// Address of a row pair's packed block.
pub fn block_addr(pair: u32) -> u32 {
    if pair <= LAST_IN_PLAYFIELD {
        PLAYFIELD_ADDR + FIRST_BASE + pair * PAIR_STRIDE
    } else {
        // The spill band packs blocks back to back, so its stride is
        // the block itself rather than a hardware row.
        SPILL_ADDR + (pair - LAST_IN_PLAYFIELD - 1) * BLOCK_BYTES as u32
    }
}

/// The 43 ten-bit fields of one block, in the order they are packed.
///
/// A BIG-ENDIAN BIT STREAM, not an array of anything. Field `k` is
/// bits `[10k, 10k + 10)` counted from the top bit of byte 0, which is
/// what `$1CABA`'s offset and shift tables come to: its field position
/// is `(offset - 2) * 8 + 21 - shift`, and that is this same stream
/// read through a long at `base + offset - 2`.
pub fn unpack(block: &[u8]) -> Result<Vec<u16>, String> {
    if block.len() < BLOCK_BYTES {
        return Err(format!(
            "a block is {BLOCK_BYTES} bytes, got {}",
            block.len()
        ));
    }
    let mut out = Vec::with_capacity(FIELDS);
    for k in 0..FIELDS {
        let mut v = 0u16;
        for b in 0..FIELD_BITS {
            let bit = k * FIELD_BITS + b;
            let byte = block[bit / 8];
            v = (v << 1) | u16::from((byte >> (7 - (bit % 8))) & 1);
        }
        out.push(v);
    }
    Ok(out)
}

/// Pack 43 field values back into a block, the inverse of [`unpack`].
///
/// The two spare bits at the end are left zero. Round tripping is the
/// check that the bit order above is a reading and not a convention:
/// an off-by-one in either direction survives a round trip but not a
/// comparison with the board.
pub fn pack(values: &[u16]) -> Result<Vec<u8>, String> {
    if values.len() != FIELDS {
        return Err(format!("a block is {FIELDS} fields, got {}", values.len()));
    }
    let mut out = vec![0u8; BLOCK_BYTES];
    for (k, &v) in values.iter().enumerate() {
        for b in 0..FIELD_BITS {
            if (v >> (FIELD_BITS - 1 - b)) & 1 != 0 {
                let bit = k * FIELD_BITS + b;
                out[bit / 8] |= 1 << (7 - (bit % 8));
            }
        }
    }
    Ok(out)
}

/// Bytes out of a phosphor hexdump.
///
/// Reading a board's RAM means pasting what the debugger printed, so
/// the parser takes that format directly rather than asking anyone to
/// strip it: `$A00400  26 89 ... |&..h|`. The address column is
/// dropped and so is the ASCII gutter, which is the part that matters:
/// the gutter is full of characters that look like hex.
pub fn parse_hexdump(text: &str) -> Result<Vec<u8>, String> {
    let mut out = Vec::new();
    for (n, line) in text.lines().enumerate() {
        let body = line.split('|').next().unwrap_or("").trim();
        if body.is_empty() {
            continue;
        }
        let mut tokens = body.split_whitespace();
        // The address, which may or may not carry a $.
        let head = tokens.next().unwrap_or("");
        if !head.starts_with('$') && u32::from_str_radix(head, 16).is_err() {
            return Err(format!("line {}: {head:?} is not an address", n + 1));
        }
        for tok in tokens {
            out.push(
                u8::from_str_radix(tok, 16).map_err(|e| format!("line {}: {tok:?}: {e}", n + 1))?,
            );
        }
    }
    Ok(out)
}

/// The hardware tilemap words in one `$80` row of playfield RAM.
///
/// 36 words at `+$06`. The bytes on either side are the packed terrain
/// and a zero word, NOT tiles: handing the whole row to a renderer
/// draws the terrain store as if it were art, which comes out as
/// plausible looking noise down both edges.
pub const TILES_AT: usize = 0x06;
pub const TILES_PER_ROW: usize = 36;

/// Read one row's tilemap words.
pub fn row_tiles(row: &[u8]) -> Result<Vec<u16>, String> {
    let end = TILES_AT + TILES_PER_ROW * 2;
    if row.len() < end {
        return Err(format!("a row is {} bytes, needs {end}", row.len()));
    }
    Ok(row[TILES_AT..end]
        .as_chunks::<2>()
        .0
        .iter()
        .map(|w| u16::from_be_bytes(*w))
        .collect())
}
