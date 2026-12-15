#!/usr/bin/env python3
"""Rank the routines worth substituting next.

PICKING ONE USED TO TAKE LONGER THAN PORTING IT, which is the reason
this exists. Three things decide whether a candidate is worth the
next commit, and only one of them is visible in the source:

- CAN IT BE SUBSTITUTED AT ALL. tools/substitute.py needs a direct
  JSR or JMP to the entry, and a routine reached only through a
  register cannot be redirected by call site; one with too little
  room before the next entry cannot take the 6-byte JMP either.
- WHAT THE SHIM COSTS. A port taking plain scalars is a one-line
  shim. One taking a context of sub-contexts - $13EE6 carries 27
  address fields, three sub-contexts and a counter - is a day, and
  worse if any of them is unwired.
- WHETHER THE GAME ENTERS IT. This is the one that bites, and it is
  invisible from the source: $160D4 is a two-line shim with five
  call sites that attract never enters and the recorded game never
  enters, so a differential has nothing to compare. --census answers
  it by running tests/phosphor/census.rhai, which also reports the
  first-fire frame a row's warmup needs.

Usage:
    python3 tools/candidates.py [--census MAME_ROMS] [--limit N]

Without --census it is static and instant. With it, the emulator
runs once over every candidate at once.
"""

import argparse
import os
import re
import subprocess
import sys

import callsites
import coverage

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REDIRECTS = os.path.join(REPO, "build", "redirects.txt")
STOCK = os.path.join(REPO, "atari-assets", "marble_stock.bin")
CENSUS = os.path.join(REPO, "tests", "phosphor", "census.rhai")
CART_BASE = 0x10000
JSR_ABS_L = 0x4EB9
JMP_ABS_L = 0x4EF9
JMP_BYTES = 6

PROTO_RE = re.compile(
    r"(?m)^[A-Za-z_][\w \t\*]*?\b((?:sis|bios|board)_[a-z0-9_]+)\s*\(([^;]*)\);"
)
CENSUS_RE = re.compile(r"^census ([0-9a-f]+) (\d+) (-?\d+)$")


def fail(msg):
    print(f"candidates: {msg}", file=sys.stderr)
    sys.exit(1)


def substituted():
    """Addresses already redirected, from the derived list."""
    done = set()
    if not os.path.isfile(REDIRECTS):
        return done
    with open(REDIRECTS, encoding="utf-8") as handle:
        for line in handle:
            line = line.split("#", 1)[0].strip()
            if line:
                done.add(int(line.split("=")[0], 16))
    return done


def prototypes():
    """Every header prototype, as {function name: argument text}."""
    out = {}
    for dirpath, _dirnames, filenames in os.walk(os.path.join(REPO, "src")):
        for name in sorted(filenames):
            if not name.endswith(".h"):
                continue
            with open(os.path.join(dirpath, name), encoding="utf-8") as handle:
                text = handle.read()
            for match in PROTO_RE.finditer(text):
                out[match.group(1)] = " ".join(match.group(2).split())
    return out


def references(inventory):
    """callsites.scan's three reference kinds, which is the authority.

    REUSED RATHER THAN REDONE. A routine with a direct call site AND a
    `movea.l #addr,An` or a bsr is a PARTIAL REDIRECT if substituted -
    the patched sites go to our port and the register-cached ones keep
    running Atari's, which is the failure $158AC taught, and a check
    that only looked for a JSR would offer those as candidates. That
    walk already exists.
    """
    image = callsites.load_image()
    return callsites.scan(image, inventory)


def room(addr, inventory):
    """Bytes before the next inventory entry, which bounds an entry patch."""
    above = [a for a in inventory if a > addr]
    return (min(above) if above else addr + JMP_BYTES) - addr


def run_census(addrs, roms):
    """first-fire frame and entry count per address, from the emulator."""
    if not addrs:
        return {}
    args = [
        "phosphor-script",
        "run",
        CENSUS,
        "--machine",
        "marblemadness",
        roms,
        "--define",
        "addrs=" + ",".join(f"{a:x}" for a in addrs),
    ]
    done = subprocess.run(args, capture_output=True, text=True, check=False)
    if done.returncode != 0:
        fail(f"census failed:\n{done.stderr.strip()}")
    out = {}
    for line in done.stdout.splitlines():
        match = CENSUS_RE.match(line.strip())
        if match is not None:
            out[int(match.group(1), 16)] = (
                int(match.group(2)),
                int(match.group(3)),
            )
    return out


def collect_rows(inventory, claims, refs, protos, done):
    """Every candidate that could be substituted, with its shim cost."""
    sites, movea, bsr = refs
    rows = []
    for addr, names in claims.items():
        if addr < CART_BASE or addr in done:
            continue
        if not sites[addr]:
            continue  # no direct call site: not substitutable by one
        if movea[addr] or bsr[addr]:
            continue  # a partial redirect waiting to happen
        if room(addr, inventory) < JMP_BYTES:
            continue  # no room for the entry patch
        for name in sorted(names):
            sig = protos.get(name)
            if sig is None:
                continue
            rows.append(
                {
                    "addr": addr,
                    "name": name,
                    "ctx": sig.count("struct"),
                    "sites": len(sites[addr]),
                    "sig": sig,
                }
            )
    return rows


def main():
    """Print the ranked candidates."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--census",
        metavar="MAME_ROMS",
        help="also run the reachability census, which needs a ROM dir "
        "and build/romset-stock",
    )
    parser.add_argument(
        "--limit", type=int, default=20, help="how many to print (default 20)"
    )
    args = parser.parse_args()

    inventory = coverage.load_inventory(coverage.ROM_FUNCTIONS)
    claims = coverage.collect_claims(inventory)
    sites, movea, bsr = references(inventory)
    protos = prototypes()
    done = substituted()

    rows = collect_rows(inventory, claims, (sites, movea, bsr), protos, done)

    census = {}
    if args.census:
        census = run_census([r["addr"] for r in rows], args.census)
        for row in rows:
            row["entries"], row["first"] = census.get(row["addr"], (0, -1))
        # Reached first, then cheapest shim, then best connected.
        rows.sort(
            key=lambda r: (-min(r["entries"], 1), r["ctx"], -r["sites"], r["addr"])
        )
    else:
        rows.sort(key=lambda r: (r["ctx"], -r["sites"], r["addr"]))

    print(f"{len(rows)} substitutable candidates not yet done")
    if census:
        live = sum(1 for r in rows if r["entries"])
        print(f"{live} of them the game actually enters")
    print()
    for row in rows[: args.limit]:
        mark = ""
        if census:
            mark = (
                (f"  {row['entries']:4} entries, first frame {row['first']}")
                if row["entries"]
                else "  NEVER ENTERED"
            )
        print(
            f"  ${row['addr']:05X}  {row['sites']} site(s), "
            f"{row['ctx']} struct(s){mark}"
        )
        print(f"      {row['name']}({row['sig']})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
