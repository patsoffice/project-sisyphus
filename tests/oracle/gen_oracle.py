"""Pinned input generator for the marble-love oracle backfill.

Usage: gen_oracle.py <routine> (e.g. gen_oracle.py 15bd0).
Writes tests/oracle/inputs_<routine>.bin. Every record is a
full 8 KB work-RAM image; both harnesses stage it verbatim,
so the only per-address choices live here, not in two
harnesses. Bytes are drawn from a fibits LCG modeled on
the 1C014 suite family: state advances as
state = (state * 1103515245 + 12345) & 0x7FFFFFFF from the
per-routine seed, and each draw takes (state >> 16) % n.
Rerunning reproduces the bins byte for byte.

Constraints are ROM-contract only, never judgement calls:
out-of-domain inputs (trap-class, like the 1C014 skip
list) are excluded by construction, and interface seams
are pinned to ROM-verified values with the reason noted.
Everything else is full-range random.

$15BD0 slot kill (64 records, seed 0x15BD0):
  gates arg2b/arg3b cover {0, 1} x {0, 1} plus 2 and 0xFF
  queue $4003BC holds spawn slot indices 0..30, 0xFF ends
  the scan (the live ROM table $1F0E2 maps slots to the
  $4001DC spawn records, verified by Phosphor read)
  struct $4009A4 +0x18 in {0, 1, 5}, +0x19 full range
  slots $400018 + k * 0xE2 +0x18: four pinned from
  {0, 1, 2, 3}, the rest random
  count $400396 in 0..127 (above that the ROM byte counter
  wraps while both transcriptions linearize, so larger
  counts are out of the comparison domain)
  gate cells $400400 (arg2b, Block B) and $400401 (arg3b,
  Block A) carry the call gates; both harnesses read them
  from the image, so no call signature crosses the bins
  t2 $400410 words and t3 $400418 longs are interface
  seam: the C port reads RAM tables where the TS reads
  live ROM tables, so t2[3] and t3[3] are pinned to the
  ROM score/pointer values read from the program blob at
  generation time ($23CD4/$23CF6); the other entries stay
  random
  accum cell $400430 random but unwritten by either side:
  the game wires the accum flag to $40039C (the ROM writes
  it directly, verified against the TS replica), so both
  harnesses compare that cell and the C replayer passes
  $40039C as accflag; entry table $400440 holds
  t1[i] = $4001DC + i * 0x0E, the verified ROM stride
  output record: the full 8 KB work RAM after the call
"""

import struct
import sys

MASK = 0x7FFFFFFF
MULT = 1103515245
INC = 12345
WORK = 0x2000
BASE = 0x400000

Q = 0x4003BC
SPN = 0x4001DC
STRUCT = 0x4009A4
SLOTS = 0x400018
CNT = 0x400396
G2 = 0x400400
G3 = 0x400401
T2 = 0x400410
T3 = 0x400418
AF = 0x400430
T1 = 0x400440


def draw(state, n):
    state[0] = (state[0] * MULT + INC) & MASK
    return (state[0] >> 16) % n


def put16(img, addr, v):
    img[addr - BASE] = (v >> 8) & 0xFF
    img[addr - BASE + 1] = v & 0xFF


def put32(img, addr, v):
    img[addr - BASE] = (v >> 24) & 0xFF
    img[addr - BASE + 1] = (v >> 16) & 0xFF
    img[addr - BASE + 2] = (v >> 8) & 0xFF
    img[addr - BASE + 3] = v & 0xFF


def gen_15bd0(rom):
    nrec = 64
    out = bytearray()
    state = [0x15BD0]
    t2v = (rom[0x23CD4 + 3 * 2] << 8) | rom[0x23CD4 + 3 * 2 + 1]
    t3v = (
        (rom[0x23CF6 + 3 * 4] << 24)
        | (rom[0x23CF6 + 3 * 4 + 1] << 16)
        | (rom[0x23CF6 + 3 * 4 + 2] << 8)
        | rom[0x23CF6 + 3 * 4 + 3]
    )
    gates = [(0, 0), (0, 1), (0, 1), (1, 0), (1, 1), (2, 0xFF), (1, 0), (0, 1)]
    for i in range(nrec):
        cls = i % 8
        a2b, a3b = gates[cls]
        img = bytearray(draw(state, 256) for _ in range(WORK))
        img[G2 - BASE] = a2b
        img[G3 - BASE] = a3b
        img[Q - BASE : Q - BASE + 32] = bytes(0xFF for _ in range(32))
        for k in range(31):
            put32(img, T1 + k * 4, 0x4001DC + k * 0x0E)
        for k in range(4):
            put16(img, T2 + k * 2, draw(state, 65536))
            put32(img, T3 + k * 4, draw(state, 0x100000000))
        put16(img, T2 + 3 * 2, t2v)
        put32(img, T3 + 3 * 4, t3v)
        img[STRUCT - BASE + 0x18] = [0, 1, 5][draw(state, 3)]
        img[STRUCT - BASE + 0x19] = draw(state, 256)
        for k in range(4):
            img[SLOTS + k * 0xE2 + 0x18 - BASE] = [0, 1, 2, 3][draw(state, 4)]
        put16(img, CNT, draw(state, 128))
        img[AF - BASE] = draw(state, 256)
        sid = img[STRUCT - BASE + 0x19]
        if cls in (1, 4):
            hit = draw(state, 31)
            img[SPN + hit * 0x0E - BASE] = 2
            img[SPN + hit * 0x0E + 1 - BASE] = sid
            pos = draw(state, 4)
            for k in range(pos):
                img[Q - BASE + k] = draw(state, 31)
            img[Q - BASE + pos] = hit
        elif cls == 2:
            for k in range(4):
                img[Q - BASE + k] = draw(state, 31)
            for k in range(31):
                if img[SPN + k * 0x0E - BASE] == 2:
                    img[SPN + k * 0x0E - BASE] = 1
        elif cls == 7:
            pass
        elif cls == 5:
            for k in range(32):
                img[Q - BASE + k] = draw(state, 31)
        else:
            for k in range(draw(state, 5)):
                img[Q - BASE + k] = draw(state, 31)
        if cls == 6:
            put16(img, CNT, 0)
        if cls == 3:
            put16(img, CNT, 1 + draw(state, 6))
        out.extend(img)
    return bytes(out)


def gen_28608(rom):
    # $28608 object accum flag: 64 full-RAM records, no
    # constraints at all (every byte range behaves
    # identically on both sides). Value long at $400400.
    del rom
    nrec = 64
    out = bytearray()
    state = [0x28608]
    for _ in range(nrec):
        img = bytearray(draw(state, 256) for _ in range(WORK))
        out.extend(img)
    return bytes(out)


GEMS = {"15bd0": gen_15bd0, "28608": gen_28608}


def main():
    if len(sys.argv) != 2 or sys.argv[1] not in GEMS:
        print("usage: gen_oracle.py <routine>")
        sys.exit(1)
    tag = sys.argv[1]
    with open("atari-assets/marble_program.bin", "rb") as f:
        rom = f.read()
    data = GEMS[tag](rom)
    with open("tests/oracle/inputs_%s.bin" % tag, "wb") as f:
        f.write(data)
    print("wrote %d bytes" % len(data))


main()
