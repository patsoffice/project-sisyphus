#!/usr/bin/env python3
"""Extract the cartridge data runs our code cannot replace.

Most of the cartridge is code we port. Some of it is DATA - pointer
tables, record blobs, string tables - that routines reach by computed
base-plus-index, so it has to sit at the address the ROM put it. There
is nothing to port: the bytes are the behaviour.

tools/dualrun.py measures which runs those are. This script cuts them
out of the staged image and writes one file per run into atari-assets/,
which is gitignored: the dumps never enter the repo, exactly as
tools/roms.py arranges for the chip images. src/cartdata.S then
.incbin's them and sys1.ld places each at its own address.

Only the runs the port actually needs are listed. Adding another is a
line in RUNS plus a section in cartdata.S and sys1.ld - keeping the
list short keeps the code's share of $10000-$2FFFF as large as
possible, and our code is bigger than the ROM's.

Usage:
    python3 tools/extents.py [--image PATH] [--out DIR]

Needs atari-assets/marble_program.bin, which tools/roms.py writes.
"""

import argparse
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (lo, hi) INCLUSIVE, as tools/dualrun.py reports them.
#
# $1D35F-$251DD is the big one and the only one the cold boot needs:
# it carries $26B2A's table of $C3 destination pointers at $20534,
# its level slice at $1FC10 and the fixed tail at $1FBD0, plus the
# $22A1A and $228E2 descriptors bios_dereg dereferences.
RUNS = [
    (0x1D35F, 0x251DD),
]

IMAGE_SIZE = 0x88000


def fail(msg):
    print(f"extents: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--image",
        default=os.path.join(REPO, "atari-assets", "marble_program.bin"),
        help="the unified image tools/roms.py writes",
    )
    ap.add_argument(
        "--out",
        default=os.path.join(REPO, "atari-assets"),
        help="directory to write the run files into",
    )
    args = ap.parse_args()

    if not os.path.exists(args.image):
        fail(f"{args.image} is missing; run python3 tools/roms.py first")
    with open(args.image, "rb") as fh:
        img = fh.read()
    if len(img) != IMAGE_SIZE:
        fail(f"{args.image} is {len(img)} bytes, want {IMAGE_SIZE}")

    os.makedirs(args.out, exist_ok=True)
    total = 0
    for lo, hi in RUNS:
        size = hi - lo + 1
        name = os.path.join(args.out, f"extent_{lo:05x}.bin")
        with open(name, "wb") as fh:
            fh.write(img[lo : hi + 1])
        total += size
        print(
            f"extents: ${lo:05X}-${hi:05X}  {size:6d} bytes  -> "
            f"{os.path.basename(name)}"
        )
    print(f"extents: {len(RUNS)} run(s), {total} bytes")


if __name__ == "__main__":
    main()
