//! Atari's tile art: the graphics ROMs, decoded as the board reads them.
//!
//! THE STAMPS ARE PIXELS AND THE LEVEL IS NOT. A level file carries a
//! height field; the derivation in [`crate::classify`] turns that into
//! a stamp per cell; this module is where a stamp finally becomes
//! something you can look at. Nothing here is committed: the chips are
//! read from a MAME style romset directory at run time, the same
//! arrangement [`crate::romdata`] uses for the program images.
//!
//! EVERY CONSTANT HERE IS THE BOARD'S, and the board is the authority
//! rather than our own documents: the layout, the plane spacing, the
//! chip placement, the PROM's fields and the palette's format are all
//! as `machines/src/atari/system1/board.rs` and `marblemadness.rs`
//! have them in the emulator this project is verified against. Where a
//! comment here states a fact about the hardware, that is where it
//! comes from, and a disagreement between this and the board is this
//! file's bug.

use std::collections::HashMap;
use std::path::Path;

/// The tile region the board addresses, in bytes.
pub const TILE_REGION: usize = 0x10_0000;

/// One gfx bank: `0x80000` bytes, 4096 tiles of 8 by 8.
pub const BANK_SIZE: usize = 0x8_0000;
pub const TILES_PER_BANK: usize = 4096;
pub const TILE_W: usize = 8;
pub const TILE_H: usize = 8;

/// Planes sit `0x10000` BYTES apart, which the decode counts in bits.
const PLANE_STRIDE_BITS: usize = 0x8_0000;
/// Bits per tile per plane: 8 by 8 one-bit pixels.
const CHAR_INCREMENT: usize = 64;

/// Where each chip lands in the region.
///
/// Bank 1 is the playfield's, five planes two chips each, the planes
/// `0x10000` apart and the second chip of a plane at `+0x4000`. Bank 2
/// starts at `0x80000` and is the sprites', three planes with gaps: its
/// absent plane 3 is what keeps a sprite pen inside 0 to 7.
pub const CHIPS: &[(&str, usize)] = &[
    ("136033.137", 0x0_0000),
    ("136033.138", 0x0_4000),
    ("136033.139", 0x1_0000),
    ("136033.140", 0x1_4000),
    ("136033.141", 0x2_0000),
    ("136033.142", 0x2_4000),
    ("136033.143", 0x3_0000),
    ("136033.144", 0x3_4000),
    ("136033.145", 0x4_0000),
    ("136033.146", 0x4_4000),
    ("136033.149", 0x8_4000),
    ("136033.151", 0x9_4000),
    ("136033.153", 0xA_4000),
];

/// The two graphics mapping PROMs, 512 bytes each.
pub const PROM1: &str = "136033.118";
pub const PROM2: &str = "136033.119";

/// PROM1's fields. The bank selects are ACTIVE LOW.
/// `$0F` is positive logic, unlike PROM2's color field.
const PROM1_OFFSET_MASK: u8 = 0x0F;
/// THE BANK BITS RUN HIGH TO LOW: bit 7 is bank 4 and bit 4 is bank 1,
/// and the search below takes the LOWEST numbered bank whose bit is
/// clear. Numbering them the other way round sends every entry to bank
/// 4, which is past the region, and the fallback then quietly draws
/// blanks: the sheet comes out empty rather than wrong.
const PROM1_BANK_4: u8 = 0x80;
const PROM1_BANK_3: u8 = 0x40;
const PROM1_BANK_2: u8 = 0x20;
const PROM1_BANK_1: u8 = 0x10;

/// PROM2's fields. The plane enables are active HIGH and the color
/// masks are negative logic, which is why they are complemented below
/// and the bank bits are not.
const PROM2_BANK_6_OR_7: u8 = 0x80;
const PROM2_BANK_5: u8 = 0x40;
const PROM2_PLANE_5_ENABLE: u8 = 0x20;
const PROM2_PLANE_4_ENABLE: u8 = 0x10;
const PROM2_PF_COLOR_MASK: u8 = 0x0F;
const PROM2_BANK_7: u8 = 0x08;

/// A decoded bank: one pen per pixel, `tile * 64 + y * 8 + x`.
pub struct Bank {
    pub pixels: Vec<u8>,
    pub bpp: u8,
}

impl Bank {
    /// One tile's eight pens on row `y`.
    pub fn row(&self, tile: usize, y: usize) -> &[u8] {
        let at = (tile % TILES_PER_BANK) * TILE_W * TILE_H + y * TILE_W;
        &self.pixels[at..at + TILE_W]
    }
}

/// The tile graphics, as the board resolves them.
pub struct TileGfx {
    /// 256 playfield remap entries: `offset | bank << 8 | color << 12`.
    pub lookup: [u16; 256],
    /// `banks[0]` is a blank placeholder so a real bank is 1-indexed,
    /// which is what an unmapped entry resolves to.
    pub banks: Vec<Bank>,
}

/// What a playfield word selects, once the PROM has had its say.
pub struct Selected {
    pub bank: usize,
    pub code: usize,
    /// The base index into palette RAM, before the pen is added.
    pub pal_base: usize,
    pub hflip: bool,
}

impl TileGfx {
    /// Resolve one playfield tilemap word.
    ///
    /// THE WORD IS NOT A TILE NUMBER. Bit 15 mirrors the tile, bits 14
    /// to 8 index the PROM (with the `$860001` latch's bit 2 as an
    /// eighth bit), and only the low byte is the code's own: the PROM
    /// supplies the high byte, the bank, the depth and the color. A
    /// reader that takes the low ten bits as a tile gets tile art from
    /// the wrong bank for every entry whose PROM row differs.
    pub fn select(&self, word: u16, tile_bank: usize) -> Selected {
        let lookup = self.lookup[((word >> 8) as usize & 0x7F) | (tile_bank << 7)];
        let bank = ((lookup >> 8) & 0x0F) as usize;
        let code = (((lookup & 0xFF) as usize) << 8) | (word & 0xFF) as usize;
        let palcolor = ((lookup >> 12) & 0x0F) as usize;
        let bpp = self.banks.get(bank).map_or(4, |b| b.bpp);
        // The playfield's palette bank is $20 up, and a deeper tile
        // eats more of the color field: `color << (bpp - 3)`.
        let color = 0x20 + (palcolor << (bpp - 3));
        Selected {
            bank,
            code,
            pal_base: 0x100 + color * 8,
            hflip: word & 0x8000 != 0,
        }
    }
}

/// Read the chips and build the region the board addresses.
///
/// ERASE TO `$FF`, PLACE, THEN INVERT THE WHOLE BUFFER. The region is
/// `ROMREGION_INVERT | ROMREGION_ERASEFF`, so a gap ends up `$00` and
/// every chip byte ends up complemented. Skipping the inversion gives
/// a picture: it is the right shapes with the pens inverted, which
/// looks like a palette problem rather than a load problem.
pub fn load_region(dir: &Path) -> Result<Vec<u8>, String> {
    let mut region = vec![0xFFu8; TILE_REGION];
    for (name, offset) in CHIPS {
        let path = dir.join(name);
        let bytes = std::fs::read(&path).map_err(|e| format!("{}: {e}", path.display()))?;
        let end = offset + bytes.len();
        if end > TILE_REGION {
            return Err(format!("{name} at ${offset:X} runs past the region"));
        }
        region[*offset..end].copy_from_slice(&bytes);
    }
    for b in region.iter_mut() {
        *b = !*b;
    }
    Ok(region)
}

/// Decode `count` tiles from `region`, `bpp` planes deep.
///
/// A pen's bit `p` comes from plane `p`, and a plane is the same tile
/// `0x10000` bytes further on. Within a plane a tile is 8 bytes, one
/// per row, MSB first, which is why the planes are listed low bit
/// first here and reversed from how the board stores them.
pub fn decode_bank(region: &[u8], base: usize, bpp: u8, count: usize) -> Bank {
    let mut pixels = vec![0u8; count * TILE_W * TILE_H];
    let base_bits = base * 8;
    for tile in 0..count {
        let tile_bits = base_bits + tile * CHAR_INCREMENT;
        for y in 0..TILE_H {
            for x in 0..TILE_W {
                let mut pen = 0u8;
                for p in 0..bpp as usize {
                    let bit = tile_bits + p * PLANE_STRIDE_BITS + y * 8 + x;
                    let byte = bit / 8;
                    if byte < region.len() {
                        pen |= ((region[byte] >> (7 - (bit & 7))) & 1) << p;
                    }
                }
                pixels[tile * TILE_W * TILE_H + y * TILE_W + x] = pen;
            }
        }
    }
    Bank { pixels, bpp }
}

/// Which bank a PROM pair selects, or `None` when it selects none.
///
/// Public because it is the one place a transcription error is both
/// easy and invisible: get the bit order backwards and every entry
/// picks a bank past the end of the region, the unmapped fallback
/// draws blanks, and the result is an empty sheet rather than a wrong
/// one. An empty sheet reads as "the ROMs did not load".
pub fn bank_for(prom1: u8, prom2: u8) -> Option<usize> {
    if prom1 & PROM1_BANK_1 == 0 {
        Some(1)
    } else if prom1 & PROM1_BANK_2 == 0 {
        Some(2)
    } else if prom1 & PROM1_BANK_3 == 0 {
        Some(3)
    } else if prom1 & PROM1_BANK_4 == 0 {
        Some(4)
    } else if prom2 & PROM2_BANK_5 == 0 {
        Some(5)
    } else if prom2 & PROM2_BANK_6_OR_7 == 0 {
        Some(if prom2 & PROM2_BANK_7 == 0 { 7 } else { 6 })
    } else {
        None
    }
}

/// Build the playfield remap and decode the banks it reaches.
///
/// Only the playfield half is built: `prom1` at `$000` with `prom2` at
/// `$200`. The motion-object half at `$100` and `$300` selects the
/// same banks at its own depths and colors, and an editor that draws
/// terrain has no use for it.
pub fn build(dir: &Path) -> Result<TileGfx, String> {
    let region = load_region(dir)?;
    let p1 = std::fs::read(dir.join(PROM1)).map_err(|e| format!("{PROM1}: {e}"))?;
    let p2 = std::fs::read(dir.join(PROM2)).map_err(|e| format!("{PROM2}: {e}"))?;
    if p1.len() < 256 || p2.len() < 256 {
        return Err(format!(
            "the PROMs are {} and {} bytes, under the 256 the playfield half needs",
            p1.len(),
            p2.len()
        ));
    }

    let mut gfx = TileGfx {
        lookup: [0; 256],
        banks: vec![Bank {
            pixels: vec![0; TILE_W * TILE_H],
            bpp: 4,
        }],
    };
    let mut seen: HashMap<(u8, usize), usize> = HashMap::new();

    for i in 0..256 {
        let (a, b) = (p1[i], p2[i]);
        let bpp = if b & PROM2_PLANE_4_ENABLE != 0 {
            if b & PROM2_PLANE_5_ENABLE != 0 { 6 } else { 5 }
        } else {
            4
        };
        let mut offset = (a & PROM1_OFFSET_MASK) as u16;
        let mut color = (((!b) & PROM2_PF_COLOR_MASK) >> (bpp - 4)) as u16;

        let mut id = 0usize;
        if let Some(index) = bank_for(a, b) {
            let at = BANK_SIZE * (index - 1);
            if at < region.len() {
                id = match seen.get(&(bpp, index)) {
                    Some(&id) => id,
                    None => {
                        let bank = decode_bank(&region, at, bpp, TILES_PER_BANK);
                        gfx.banks.push(bank);
                        let id = gfx.banks.len() - 1;
                        seen.insert((bpp, index), id);
                        id
                    }
                };
            }
        }
        // An unmapped playfield entry falls back to a blank tile of the
        // first real bank rather than to nothing: the playfield has no
        // transparency to fall back to.
        if id == 0 {
            id = 1;
            offset = 0;
            color = 0;
        }
        gfx.lookup[i] = offset | ((id as u16) << 8) | (color << 12);
    }
    Ok(gfx)
}

/// One IRGB-4444 palette word as RGB.
///
/// `IIII RRRR GGGG BBBB`: a four bit intensity scales each four bit
/// component. Each nibble widens to eight bits by replication first,
/// so a component is `(i * c) >> 8` and full intensity is a no-op.
pub fn irgb4444(raw: u16) -> [u8; 3] {
    let wide = |n: u16| -> u32 {
        let n = (n & 0x0F) as u32;
        (n << 4) | n
    };
    let i = wide(raw >> 12);
    [
        ((i * wide(raw >> 8)) >> 8) as u8,
        ((i * wide(raw >> 4)) >> 8) as u8,
        ((i * wide(raw)) >> 8) as u8,
    ]
}
