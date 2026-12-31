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
# places them: the hole and its last usable address.
#
# WHAT LANDS IN EACH IS NOT LISTED, and used to be. A name list went
# stale twice over: it said "level_data" where the section is
# ".leveldata", so A1 was reported with 17250 bytes spare when
# .leveldata was holding 16410 of them, and it could not see the
# .cartfill_* sections tools/cartpack.py names, which are created per
# build. Every section whose address falls inside a hole is counted
# instead, which needs no list to keep up to date.
HOLES = [
    ("A1", 0x100C0, 0x17FFD),
    ("A2", 0x18000, 0x1D35B),
    ("B1", 0x251DE, 0x27FFD),
    ("B2", 0x28000, 0x2FFFD),
]


def read_sections(path):
    """Address and size of each output section in a linker map.

    A NAME OVER FOURTEEN CHARACTERS WRAPS, and the address and size
    land on the line after it. Reading only the one-line form missed
    every .cartfill_* section, which is how A1 came to report 840
    bytes free while 704 of them held an array.
    """
    out = {}
    pending = None
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            m = re.match(r"^\.(\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)", line)
            if m:
                out[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))
                pending = None
                continue
            m = re.match(r"^\.(\S+)\s*$", line)
            if m:
                pending = m.group(1)
                continue
            if pending:
                m = re.match(r"^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)", line)
                if m:
                    out[pending] = (int(m.group(1), 16), int(m.group(2), 16))
                pending = None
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
    for name, lo, hi in HOLES:
        here = [(at, size) for at, size in secs.values() if size and lo <= at <= hi]
        if not here:
            print(f"   {name}  no sections placed")
            continue
        # FREE IS THE HOLE LESS WHAT IS IN IT, not the gap above the
        # last section. A tail placed at the top of a hole leaves its
        # room in the middle, so measuring down from `hi` would call a
        # hole with 700 bytes free full.
        spare = (hi - lo + 1) - sum(size for _, size in here)
        total += spare
        flag = ""
        if spare < 0:
            flag = "   OVER"
            bad += 1
        elif spare < TIGHT:
            flag = "   tight"
        print(
            f"   {name}  ${lo:05X}-${hi:05X}  {len(here):2d} section(s)  "
            f"{spare:6d} free{flag}"
        )
    used = 100.0 * (CART_SIZE - total) / CART_SIZE
    print(f"   {total} bytes free in {CART_SIZE}, {used:.1f}% used")
    if bad:
        print(
            f"holes: {bad} hole(s) over; move an object between the groups in sys1.ld",
            file=sys.stderr,
        )
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
