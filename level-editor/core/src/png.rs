//! A minimal PNG writer: 8-bit RGB, no compression.
//!
//! WHY HAND ROLLED. An image is the only way to look at a render, and
//! reaching for the `png` crate would pull flate2 and miniz_oxide into
//! a crate that currently has no dependencies at all. Deflate has a
//! STORED block type that compresses nothing and is perfectly legal,
//! so a valid PNG costs a CRC32, an Adler32 and about eighty lines.
//!
//! The output is therefore larger than a real encoder's and exactly
//! reproducible, which is the trade worth making here: a preview is
//! looked at once and thrown away, and a gate can assert bytes.

const SIGNATURE: [u8; 8] = [0x89, b'P', b'N', b'G', 0x0D, 0x0A, 0x1A, 0x0A];

/// Deflate's stored block carries a 16-bit length, so the pixel data
/// is split at this boundary.
const MAX_STORED: usize = 0xFFFF;

/// Encode `width` x `height` RGB triples as a PNG.
///
/// `pixels` is row-major, three bytes per pixel. Panics if it is not
/// exactly the right length, because a caller that has miscounted has
/// a bug worth hearing about rather than a corrupt image.
pub fn rgb(width: u32, height: u32, pixels: &[u8]) -> Vec<u8> {
    let want = width as usize * height as usize * 3;
    assert_eq!(
        pixels.len(),
        want,
        "pixel buffer is {} bytes, {width}x{height} RGB needs {want}",
        pixels.len()
    );

    let mut out = Vec::from(SIGNATURE);

    let mut ihdr = Vec::with_capacity(13);
    ihdr.extend_from_slice(&width.to_be_bytes());
    ihdr.extend_from_slice(&height.to_be_bytes());
    ihdr.extend_from_slice(&[8, 2, 0, 0, 0]); // 8-bit, truecolor RGB
    chunk(&mut out, b"IHDR", &ihdr);

    // Each scanline carries a filter byte, and 0 means none.
    let mut raw = Vec::with_capacity(height as usize * (1 + width as usize * 3));
    for row in 0..height as usize {
        raw.push(0);
        let from = row * width as usize * 3;
        raw.extend_from_slice(&pixels[from..from + width as usize * 3]);
    }
    chunk(&mut out, b"IDAT", &zlib_stored(&raw));

    chunk(&mut out, b"IEND", &[]);
    out
}

/// A zlib stream whose deflate blocks all store rather than compress.
fn zlib_stored(data: &[u8]) -> Vec<u8> {
    // CMF 0x78: deflate, 32K window. FLG 0x01 makes the pair a
    // multiple of 31, which is the header's own check.
    let mut out = vec![0x78, 0x01];

    if data.is_empty() {
        out.extend_from_slice(&[0x01, 0, 0, 0xFF, 0xFF]);
    } else {
        for (i, block) in data.chunks(MAX_STORED).enumerate() {
            let last = (i + 1) * MAX_STORED >= data.len();
            out.push(if last { 1 } else { 0 });
            let len = block.len() as u16;
            out.extend_from_slice(&len.to_le_bytes());
            out.extend_from_slice(&(!len).to_le_bytes());
            out.extend_from_slice(block);
        }
    }

    out.extend_from_slice(&adler32(data).to_be_bytes());
    out
}

fn chunk(out: &mut Vec<u8>, kind: &[u8; 4], body: &[u8]) {
    out.extend_from_slice(&(body.len() as u32).to_be_bytes());
    out.extend_from_slice(kind);
    out.extend_from_slice(body);

    let mut crc = Crc::new();
    crc.push(kind);
    crc.push(body);
    out.extend_from_slice(&crc.finish().to_be_bytes());
}

/// The CRC32 PNG chunks carry, built on the fly rather than from a
/// static table, since it is computed a handful of times per image.
struct Crc(u32);

impl Crc {
    fn new() -> Self {
        Self(0xFFFF_FFFF)
    }

    fn push(&mut self, bytes: &[u8]) {
        for byte in bytes {
            self.0 ^= u32::from(*byte);
            for _ in 0..8 {
                let carry = self.0 & 1;
                self.0 >>= 1;
                if carry != 0 {
                    self.0 ^= 0xEDB8_8320;
                }
            }
        }
    }

    fn finish(self) -> u32 {
        self.0 ^ 0xFFFF_FFFF
    }
}

/// zlib's own checksum over the uncompressed data.
fn adler32(data: &[u8]) -> u32 {
    let mut a: u32 = 1;
    let mut b: u32 = 0;
    for byte in data {
        a = (a + u32::from(*byte)) % 65521;
        b = (b + a) % 65521;
    }
    (b << 16) | a
}
