#!/usr/bin/env python3
"""Which work-RAM cells are named by more than one context, and how.

src/board.c is the one place every board address is written down, so
it is the one place the question can be asked. Each context struct
carries the addresses its routine needs, and nothing checks that two
contexts naming the same cell agree about what lives there.

WHAT THIS DOES NOT FIND, said first because it is the more useful
half. Different names for one cell are mostly noise - each routine
was ported on its own and named the cell for its own use, so $400018
collects five names across twelve contexts and all five are right.
Nor does a shared cell mean a shared LAYOUT: $400A9C is both a
25-record block at stride $56 and the terrain grid walked at stride
$B0, and the ROM does exactly the same thing, base and stride
checked against $1A452 and $1A5E4. Reuse is the design.

The failure that cost a day was TEMPORAL: the terrain classifier
read back slot indices the record block had left in that memory,
because our order of writing differs from the board's. An inventory
of names cannot see that, and `make check-writers` can - it answers
who wrote a given cell.

So this is a map, not a verdict: which cells more than one context
reaches, so that when a cell does misbehave the other claimants on
it are one command away instead of a day of bisection.

The region names come from tests/phosphor/ab_ram.rhai, so there is
one work-RAM map in the tree rather than two.

Report-only. Usage:
    python3 tools/ramaudit.py [--all] [--json PATH]
"""

import argparse
import json
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BOARD = os.path.join(REPO, "src", "board.c")
AB_RAM = os.path.join(REPO, "tests", "phosphor", "ab_ram.rhai")

RAM_LO = 0x400000
RAM_HI = 0x401FFF

DEFINE_RE = re.compile(r"^#define\s+(B_[A-Z0-9_]+)\s+0x([0-9A-Fa-f]+)u?\b")
# `.field = 0x400390u` or `.field = B_MASTER`, one or many per line.
FIELD_RE = re.compile(r"\.([a-z_][a-z_0-9]*)\s*=\s*(0x[0-9A-Fa-f]+u?|B_[A-Z0-9_]+)")
# The initialiser a field belongs to: `static const struct sis_x y = {`.
CTX_RE = re.compile(
    r"^(?:static\s+)?(?:const\s+)?struct\s+([A-Za-z_][A-Za-z0-9_]*)\s+"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*=\s*\{"
)
REGION_RE = re.compile(
    r'\["([^"]+)",\s*0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+),\s*(true|false)\]'
)


def load_regions():
    """[(name, lo, hi)] from ab_ram.rhai's declared work-RAM map."""
    out = []
    with open(AB_RAM, encoding="utf-8") as fh:
        for line in fh:
            m = REGION_RE.search(line)
            if m:
                out.append(
                    (m.group(1).strip(), int(m.group(2), 16), int(m.group(3), 16))
                )
    return out


def region_of(regions, addr):
    for name, lo, hi in regions:
        if lo <= addr <= hi:
            return name
    return "(outside the map)"


def scan_board():
    """[(addr, field, context)] for every work-RAM address named."""
    with open(BOARD, encoding="utf-8") as fh:
        lines = fh.read().splitlines()

    macros = {}
    for line in lines:
        m = DEFINE_RE.match(line)
        if m:
            macros[m.group(1)] = int(m.group(2), 16)

    out = []
    ctx = "(file scope)"
    depth = 0
    for line in lines:
        m = CTX_RE.match(line)
        if m:
            ctx = m.group(2)
            depth = 1
        elif depth and line.startswith("};"):
            ctx = "(file scope)"
            depth = 0
        for fm in FIELD_RE.finditer(line):
            raw = fm.group(2)
            if raw.startswith("B_"):
                if raw not in macros:
                    continue
                addr = macros[raw]
            else:
                addr = int(raw.rstrip("u"), 16)
            if RAM_LO <= addr <= RAM_HI:
                out.append((addr, fm.group(1), ctx))
    return out, macros


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--all",
        action="store_true",
        help="list every named cell, not only the shared ones",
    )
    ap.add_argument("--json", help="write the map as JSON")
    args = ap.parse_args()

    regions = load_regions()
    named, _macros = scan_board()

    by_addr = {}
    for addr, field, ctx in named:
        by_addr.setdefault(addr, []).append((ctx, field))

    shared = {a: v for a, v in by_addr.items() if len({c for c, _ in v}) > 1}

    print(
        f"ramaudit: {len(named)} work-RAM addresses named across "
        f"{len({c for _, _, c in named})} contexts"
    )
    print(
        f"ramaudit: {len(by_addr)} distinct cells, {len(shared)} named by "
        f"more than one context"
    )

    for addr in sorted(shared if not args.all else by_addr):
        users = by_addr[addr]
        if not args.all and addr not in shared:
            continue
        names = sorted({f for _, f in users})
        ctxs = sorted({c for c, _ in users})
        print(f"ramaudit: ${addr:06X}  {region_of(regions, addr)}")
        print(f"ramaudit:     as {', '.join(names)}")
        print(f"ramaudit:     in {', '.join(ctxs)}")

    if args.json:
        with open(args.json, "w", encoding="utf-8") as fh:
            json.dump(
                {
                    f"{a:06X}": [{"context": c, "field": f} for c, f in v]
                    for a, v in sorted(by_addr.items())
                },
                fh,
                indent=1,
            )
        print(f"ramaudit: wrote {args.json}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
