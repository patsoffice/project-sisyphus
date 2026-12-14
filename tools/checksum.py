#!/usr/bin/env python3
"""Sisyphus cartridge checksummer -- patch BIOS-compatible checksums.

Reads the checksum directory out of the built image, at the offset
tools/memmap.py names sis_cartdir: entries of (start, the bound that
decides how many passes the entry runs, pairs-per-pass, nonzero flags),
terminated by a zero second long. For each 32KB pass it solves the two
fixup bytes (last even/odd byte of the pass) so the BIOS accumulators
(seed = start divided by 4096, odd stream seeded one higher) both end
in low byte $FF, then re-verifies with an independent pass and fails
loud on any mismatch.

Usage: python3 tools/checksum.py build/game.bin   (pads to 128KB and
patches the fixup bytes in place)

Must run on a fresh objcopy image: every fixup byte has to read zero,
otherwise it fails instead of silently overwriting code. The Makefile
always runs objcopy first, so a normal build satisfies this.
"""

import struct
import sys

import memmap

# The cartridge base and the directory's place in it come from the map,
# not from here: they are sis_cart_entry and sis_cartdir, and this was
# the fourth and fifth spelling of them.
#
# THE PASSES DO NOT. This tool reads the directory back out of the
# BUILT IMAGE, which is what makes it a verification instead of a
# restatement - if the directory it checks and the directory crt0.S
# emits both came from the PASSES table, a wrong table would produce a
# self-consistently wrong image and nothing here would notice.
REGION_BASE = memmap.addr("sis_cart_entry")
DIR_OFFSET = memmap.addr("sis_cartdir") - REGION_BASE
REGION_SIZE = 0x20000  # $10000-$2FFFF
EXPECTED_ARGC = 2


def fail(msg):
    print(f"checksum: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def read_entries(img):
    entries = []
    off = DIR_OFFSET
    while True:
        if off + 16 > len(img):
            fail("no table terminator in image")
        start, end, count, flags = struct.unpack(">IIII", img[off : off + 16])
        if end == 0:
            break
        if not flags:
            fail(f"entry at ${REGION_BASE + off:06X} has zero flags")
        entries.append((start, end, count))
        off += 16
    if not entries:
        fail("checksum directory is empty")
    return entries


def solve_passes(img):
    for start, end, count in read_entries(img):
        addr = start
        while addr <= end:
            seed = (addr >> 12) & 0xFFFFFFFF
            # last even/odd byte of this pass; must be padding
            fe = addr + count * 2 - 2
            fo = addr + count * 2 - 1
            for fx, nm in ((fe, "even"), (fo, "odd")):
                if img[fx - REGION_BASE] != 0:
                    fail(f"fixup byte ${fx:06X} ({nm}) is not padding")
            even = seed
            odd = ((seed & 0xFFFF) + 1) & 0xFFFFFFFF
            for i in range(count):
                a = addr + 2 * i
                if a != fe:
                    even = (even + img[a - REGION_BASE]) & 0xFFFFFFFF
                if a + 1 != fo:
                    odd = (odd + img[a + 1 - REGION_BASE]) & 0xFFFFFFFF
            img[fe - REGION_BASE] = (0xFF - even) & 0xFF
            img[fo - REGION_BASE] = (0xFF - odd) & 0xFF
            addr += count * 2


def verify_passes(img):
    # independent verification: the exact BIOS loop
    bad = 0
    for start, end, count in read_entries(img):
        addr = start
        while addr <= end:
            d0 = (addr >> 12) & 0xFFFFFFFF
            d1 = ((d0 & 0xFFFF) + 1) & 0xFFFFFFFF
            d2 = count - 1
            while True:
                d0 = (d0 + img[addr - REGION_BASE]) & 0xFFFFFFFF
                addr += 1
                d1 = (d1 + img[addr - REGION_BASE]) & 0xFFFFFFFF
                addr += 1
                d2 -= 1
                if d2 == -1:
                    break
            if (d0 & 0xFF, d1 & 0xFF) != (0xFF, 0xFF):
                bad += 1
            if addr > end + 2 * count:
                break
    if bad:
        fail(f"{bad} passes do not verify")


def main():
    if len(sys.argv) != EXPECTED_ARGC:
        print(__doc__.strip().splitlines()[-2])
        sys.exit(2)
    path = sys.argv[1]
    with open(path, "rb") as f:
        img = bytearray(f.read())
    if len(img) > REGION_SIZE:
        fail(f"image {len(img)} bytes exceeds 128KB cartridge region")
    img.extend(b"\x00" * (REGION_SIZE - len(img)))

    solve_passes(img)
    verify_passes(img)
    with open(path, "wb") as f:
        f.write(img)
    print(f"checksum: patched {path} ({len(img)} bytes), all passes verify")


if __name__ == "__main__":
    main()
