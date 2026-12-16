#!/usr/bin/env python3
"""Cross-model for the $1A668 tile decoder.

Transcribed from the $1A668 disassembly, not from
src/tile.c: a second transcription by the same author
that catches slips, not shared misreadings. The 36-word
dest, the three stack longs (dest, bits, pen), and the
threaded D6 match the ROM entry; tables A and B are the
fixed ROM tables the routine addresses directly.

Usage: python3 tile_model.py (asserts both runs and
prints the live-table vectors)
"""

TWORDS = 36

SIGN32 = 0x80000000  # window sign bit for the ASR.L
CLS_A = 0x1C00  # class dispatching to table A
CLS_BMAX = 0x1000  # top class dispatching to table B

# Shared bit/pen streams, copied from tests/test_tile.c.
TBITS = bytes(
    [
        0x80,
        0x04,
        0x3B,
        0x8C,
        0x7A,
        0xF8,
        0x00,
        0x43,
        0x39,
        0x60,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
    ]
)
# Counts are decimal in the C fixture (5, 10, 25, 40);
# only the hi bytes are hex.
TPENS = bytes([5, 0x02, 10, 0x03, 25, 0x04, 40, 0x05])

# Synthetic tables from tests/test_tile.c, for the
# cross-check against the host twant vectors.
TA_SYN = bytes(
    [
        0x00,
        0x10,
        0x00,
        0x20,
        0x00,
        0x30,
        0x00,
        0x40,
        0x00,
        0x50,
        0x00,
        0x60,
        0x00,
        0x70,
        0x00,
        0x80,
        0x00,
        0x90,
        0x00,
        0xA0,
        0x00,
        0xB0,
        0x00,
        0xC0,
        0x00,
        0xD0,
        0x00,
        0xE0,
        0x00,
        0xF0,
        0x01,
        0x00,
    ]
)
TB_SYN = bytes(
    [
        0x01,
        0x00,
        0x01,
        0x10,
        0x01,
        0x20,
        0x01,
        0x30,
        0x01,
        0x40,
        0x01,
        0x50,
        0x01,
        0x60,
        0x01,
        0x70,
    ]
)
TWANT = [
    0x0200,
    0x0201,
    0x0202,
    0x0203,
    0x0204,
    0x0305,
    0x0306,
    0x0307,
    0x0308,
    0x0340,
    0x0410,
    0x0410,
    0x0410,
    0x0410,
    0x0410,
    0x0510,
    0x0510,
    0x0510,
    0x044D,
    0x044E,
    0x044D,
    0x044E,
    0x044D,
    0x044E,
    0x044D,
    0x044E,
    0x0400,
    0x0401,
    0x0402,
    0x0403,
    0x0404,
    0x0405,
    0x0406,
    0x0407,
    0x0460,
    0x0400,
]

# Live ROM tables the decoder reads ($2499A and $249DA,
# read in Ghidra).
TA_LIVE = bytes(
    [
        0x01,
        0x5F,
        0x01,
        0x60,
        0x01,
        0x72,
        0x01,
        0x71,
        0x01,
        0x51,
        0x01,
        0x52,
        0x0E,
        0x5D,
        0x01,
        0xC4,
        0x01,
        0xC5,
        0x0E,
        0x90,
        0x0E,
        0x91,
        0x02,
        0x45,
        0x00,
        0x3F,
        0x01,
        0x2A,
        0x01,
        0xA0,
        0x00,
        0x40,
        0x0D,
        0x55,
        0x01,
        0x6A,
        0x00,
        0x41,
        0x0D,
        0x54,
        0x00,
        0x1F,
        0x01,
        0x9F,
        0x01,
        0xD3,
        0x01,
        0xD6,
        0x04,
        0x3B,
        0x02,
        0xDD,
        0x02,
        0x44,
        0x01,
        0x68,
        0x04,
        0x26,
        0x0D,
        0xDA,
        0x0D,
        0xD9,
        0x01,
        0x9A,
    ]
)
TB_LIVE = bytes(
    [
        0xAB,
        0xCD,
        0x00,
        0x00,
        0x00,
        0x8A,
        0x00,
        0xAB,
        0x01,
        0x73,
        0x20,
        0x47,
        0x61,
        0x6D,
        0x65,
        0x20,
    ]
)


def u16(b, o):
    return (b[o] << 8) | b[o + 1]


def u32(b, o):
    return (b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]


def reprime(pens, pp, count, hi):
    """One pen reload and one decrement, as D2 and D3 do it.

    THE COUNT IS A BYTE. This used to sign-extend the run byte
    through an s8() helper and then decrement without wrapping,
    which is what src/tile.c did too - the model was written
    from the same reading of the stream as the port, so it
    agreed with it instead of checking it. $1A668 touches the
    count only as move.b, tst.b and subq.b, so a stored 0 goes
    to $FF and buys another 255 words.
    """
    if count == 0:
        count = pens[pp]
        hi = pens[pp + 1] << 8
        pp += 2
    return pp, (count - 1) & 0xFF, hi


def decode_1a668(bits, pens, ta, tb, d6):
    """Run $1A668."""
    dest = []
    b = 0
    o = 0
    count = 0
    hi = 0
    pp = 0
    while len(dest) < TWORDS:
        w = u32(bits, o)
        s = (0x12 - b) & 0x3F
        # ASR.L sign-fills, but the 0x1FFF mask keeps only
        # bits the fill cannot reach on live streams.
        sw = w - 2 * SIGN32 if w >= SIGN32 else w
        v = sw >> s
        flag = (v >> 13) & 1
        code = v & 0x1FFF
        cls = code & 0x1C00
        if flag:
            pp, count, hi = reprime(pens, pp, count, hi)
            if code & 1:
                d6 = (code >> 1) & 0xFFFF
            dest.append((hi + (code >> 1)) & 0xFFFF)
            b += 14
        elif cls == 0:
            k = ((code >> 7) & 7) + 1
            for _ in range(k):
                pp, count, hi = reprime(pens, pp, count, hi)
                d6 = (d6 + 1) & 0xFFFF
                dest.append((hi + d6) & 0xFFFF)
            b += 7
        elif cls == CLS_A:
            pp, count, hi = reprime(pens, pp, count, hi)
            dest.append((hi + u16(ta, (code >> 4) & 0x3E)) & 0xFFFF)
            b += 9
        elif cls <= CLS_BMAX:
            sv = u16(tb, (code >> 9) & 0xE)
            k = ((code >> 7) & 7) + 1
            for _ in range(k):
                pp, count, hi = reprime(pens, pp, count, hi)
                dest.append((hi + sv) & 0xFFFF)
            b += 7
        else:
            u = 0x4D if (code & 0x400) else 0x4E
            k = ((code >> 7) & 7) + 1
            for _ in range(k):
                pp, count, hi = reprime(pens, pp, count, hi)
                dest.append((hi + u) & 0xFFFF)
                u ^= 3
            b += 7
        if b & 0x10:
            o += 2
        b &= 0xEF
    return dest, d6


# BIOS video addressing ($37E4) and the $16E8E row-table zeroer.
# The mode word picks the layout: clear is row major at 64 words
# to the row with a column shift of 0, set is the rotated layout
# counting rows down from $29 with a shift of 6.
TZROWS = 0x1E
TZCOL = 3
TZNWORDS = 36
TZSHIFT = (0, 6)


def tz_vaddr(mode, col, row):
    """A video word offset, as $37E4 computes it."""
    rterm = (0x29 - row) if mode else (row << 6)
    return ((col << TZSHIFT[mode]) + rterm) * 2


def tz_zeroed(mode, start):
    """The distinct word offsets $16E8E clears."""
    out = set()
    row = start & 0xFF
    # The loop tests before the body and exits on equality.
    while row != TZROWS:
        base = tz_vaddr(mode, TZCOL, row)
        for k in range(TZNWORDS):
            out.add(base + k * 2)
        row = (row + 1) & 0xFF
    return out


def tz_vectors():
    """Print the numbers tests/test_tile.c asserts."""
    for mode, start in ((0, 4), (0, 0), (0, 29), (0, 30), (1, 4)):
        z = tz_zeroed(mode, start)
        rows = (TZROWS - start) if start < TZROWS else 0
        # Row major never overlaps, so the count is exact there.
        if mode == 0:
            assert len(z) == rows * TZNWORDS, (mode, start, len(z))
        lo = min(z) if z else 0
        hi = max(z) if z else 0
        print(
            f"/* $16E8E mode {mode} start {start}: {len(z)} words,"
            f" +{lo:#06x}..+{hi:#06x} */"
        )


def run_vectors():
    tz_vectors()
    synth, _ = decode_1a668(TBITS, TPENS, TA_SYN, TB_SYN, 0)
    assert synth == TWANT
    print("synthetic run matches twant")
    live, d6 = decode_1a668(TBITS, TPENS, TA_LIVE, TB_LIVE, 0)
    print("static const uint16_t tlive[36] = {")
    for r in range(6):
        row = live[r * 6 : (r + 1) * 6]
        print("    " + ", ".join(f"0x{v:04X}" for v in row) + ",")
    print("};")
    print(f"/* final d6: 0x{d6:04X} */")
    exp = []
    for v in live:
        exp += [f"0x{(v >> 8) & 0xFF:02X}", f"0x{v & 0xFF:02X}"]
    print("m.write_bytes(0, 0x400890, [" + ", ".join(exp) + "]);")


if __name__ == "__main__":
    run_vectors()
