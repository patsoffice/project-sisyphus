#!/usr/bin/env python3
"""How much room is left in each of the cartridge's four code holes.

THE LINKER ALREADY FAILS when a section does not fit, so this is not
that check. It is the one the linker cannot give: how close each hole
is to full, printed on every `make game` so the margin is a number
somebody has seen rather than a surprise.

That distinction is the whole reason the whole-program link was
deleted once. The Makefile's note on `world` says it went because
"an unrelated routine growing" broke the build - a failure nobody
could act on, attached to work that was going fine. A link error says
only "will not fit"; it does not say which hole, by how much, or which
of the four had room to take the overflow. This says all three.

NAME THE EDIT THAT MAKES THIS FAIL: add a routine to any file placed
in a hole with less than its size spare. The exit code is 1 when a
hole is over, so this is a gate and not only a report.
"""

import re
import sys

# The four holes Atari's data runs leave in the cartridge, as sys1.ld
# places them. Each entry is the hole, its last usable address, and
# the sections that land in it.
HOLES = [
    ("A1", 0x100C0, 0x17FFD, ["text_a1", "level_data"]),
    ("A2", 0x18000, 0x1D35B, ["text_a2", "rodata"]),
    ("B1", 0x251DE, 0x27FFD, ["text_b1"]),
    ("B2", 0x28000, 0x2FFFD, ["text_b2", "slapswitch"]),
]


def read_sections(path):
    """Address and size of each output section in a linker map."""
    out = {}
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            m = re.match(r"^\.(\w+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)", line)
            if m:
                out[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))
    return out


# argv[0] and the map file.
ARGC = 2

# The cartridge, $010000-$02FFFF.
CART_SIZE = 131072

# Below this a hole is called tight: not an error, since the linker
# is what fails on an overflow, but less than one routine of room.
TIGHT = 256


def main():
    if len(sys.argv) != ARGC:
        print("usage: holes.py build/game.map", file=sys.stderr)
        return 2
    secs = read_sections(sys.argv[1])
    if not secs:
        print(f"holes: {sys.argv[1]} named no sections", file=sys.stderr)
        return 2

    bad = 0
    total = 0
    print("holes: room left in the cartridge's four code holes")
    for name, lo, hi, want in HOLES:
        here = [s for s in want if s in secs]
        if not here:
            print(f"   {name}  no sections placed")
            continue
        end = max(secs[s][0] + secs[s][1] for s in here) - 1
        spare = hi - end
        total += spare
        flag = ""
        if spare < 0:
            flag = "   OVER"
            bad += 1
        elif spare < TIGHT:
            flag = "   tight"
        print(
            f"   {name}  ${lo:05X}-${hi:05X}  ends ${end:05X}  {spare:6d} spare{flag}"
        )
    used = 100.0 * (CART_SIZE - total) / CART_SIZE
    print(f"   {total} bytes spare in {CART_SIZE}, {used:.1f}% used")
    if bad:
        print(
            f"holes: {bad} hole(s) over; move an object between the groups in sys1.ld",
            file=sys.stderr,
        )
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
