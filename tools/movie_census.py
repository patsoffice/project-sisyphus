#!/usr/bin/env python3
"""Which routines a recorded session reaches, and what is still dark.

THE QUESTION THIS ANSWERS. tools/candidates.py says which candidates
ATTRACT enters, because that is what gates a pick. It cannot say
whether a routine attract misses is unreachable in the GAME or only in
the demo - and the difference decides whether a port can ever be
compared against hardware or has to stay on host fixtures forever.

Give it a movie and it censuses that session instead, then crosses the
result against the substituted rows and the ported set and prints what
NOTHING reaches. Report-only, like `coverage`: it never fails a build.

    python3 tools/movie_census.py --roms ~/ws/mame-runtime/roms \\
        [--movie PATH --frames N] [--bios] [--only ADDR,ADDR]

THE FRAME BOUND MATTERS MORE THAN IT LOOKS. A bound short of the
movie's span reports routines as never-entered that simply had not run
yet - a 4000-frame census of a 7450-frame movie reported nothing at all
- and a bound set from a guess once moved 38 routines that did run into
a tail that did not exist. Pass --frames with the movie's own span,
which `disasm replay --movie M --no-verify <roms>` prints as
"movie spans N". Without --movie the default bound censuses attract.
"""

import argparse
import glob
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRIPT = os.path.join("tests", "phosphor", "movie_census.rhai")
ROM_FUNCTIONS = os.path.join(REPO, "tools", "rom_functions.txt")
REDIRECTS = os.path.join(REPO, "build", "redirects.txt")
CART_BASE = 0x10000

CENSUS = re.compile(r"census ([0-9a-f]+) (>?=?\d+) (-?\d+)\s*$")
FUN = re.compile(r"FUN_00([0-9A-Fa-f]{6})")
LEAD = re.compile(r"/\*+\s*(?:Sisyphus |One )?\$([0-9A-Fa-f]{4,8})\b")


def inventory(bios):
    """(address, name) for one half of the Ghidra function list."""
    out = []
    with open(ROM_FUNCTIONS) as f:
        for line in f:
            parts = line.split()
            if not parts:
                continue
            a = int(parts[0], 16)
            if (a < CART_BASE) == bios:
                out.append((a, parts[1]))
    return out


def substituted():
    """Addresses actually redirected, from build/redirects.txt.

    IT USED TO READ routines.rhai AND THAT WAS WRONG BY A FACTOR OF TEN.
    That table carries a row for every routine ever substituted, retired
    rows included, so after the ports moved to old-ports/ it reported
    $1CC62, $18E6C, $1C014 and $25B40 as "substituted" while
    build/redirects.txt held four entries and none of those was among
    them. A census is read to decide what to convert NEXT, so labeling
    unconverted routines as done is the one error that makes the whole
    output useless.

    build/redirects.txt is derived from the rom3_<addr> symbols in the
    linked image, so it cannot disagree with what the romset patches.
    """
    if not os.path.isfile(REDIRECTS):
        sys.exit(f"movie_census: no {REDIRECTS}; run `make` first")
    done = set()
    with open(REDIRECTS, encoding="utf-8") as handle:
        for line in handle:
            line = line.split("#", 1)[0].strip()
            if line:
                done.add(int(line.split("=")[0], 16))
    return done


def ported():
    """Routines the C cites as its subject, as coverage.py reads them."""
    out = set()
    for path in glob.glob(os.path.join(REPO, "src", "*.c")) + glob.glob(
        os.path.join(REPO, "src", "*.h")
    ):
        with open(path) as f:
            txt = f.read()
        out |= {int(m.group(1), 16) for m in FUN.finditer(txt)}
        out |= {int(m.group(1), 16) for m in LEAD.finditer(txt)}
    return out


def run(addrs, roms, movie, frames, romset):
    define = ",".join(f"{a:X}" for a in addrs)
    if movie or frames or romset:
        define += ":" + (movie or "")
    if frames or romset:
        define += f":{frames or ''}"
    if romset:
        define += f":{romset}"
    proc = subprocess.run(
        [
            "phosphor-script",
            "run",
            SCRIPT,
            "--machine",
            "marblemadness",
            roms,
            "--define",
            f"addrs={define}",
        ],
        capture_output=True,
        text=True,
        cwd=REPO,
        check=False,
    )
    if proc.returncode != 0:
        sys.exit(f"movie_census: phosphor-script failed:\n{proc.stdout}\n{proc.stderr}")
    seen = {}
    for line in proc.stdout.splitlines():
        m = CENSUS.search(line)
        if m:
            seen[int(m.group(1), 16)] = (m.group(2), int(m.group(3)))
    return seen


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--roms", required=True)
    ap.add_argument("--movie", default=None)
    ap.add_argument("--frames", type=int, default=None)
    ap.add_argument(
        "--bios",
        action="store_true",
        help="census the 119 BIOS routines instead of the 221 cartridge ones",
    )
    ap.add_argument(
        "--only",
        default=None,
        help="comma-separated hex addresses, instead of the "
        "whole half - for re-checking a dark set",
    )
    ap.add_argument(
        "--set",
        dest="romset",
        default=None,
        help="ROM set directory to replay on, default build/romset-stock. "
        "A movie recorded on OUR build has to be censused on that build "
        "or the replay drifts and the reported frames are a different "
        "session's",
    )
    args = ap.parse_args()

    inv = dict(inventory(args.bios))
    if args.only:
        want = [int(a, 16) for a in args.only.split(",")]
        inv = {a: inv.get(a, f"FUN_{a:08x}") for a in want}

    seen = run(sorted(inv), args.roms, args.movie, args.frames, args.romset)
    subs, port = substituted(), ported()

    which = "BIOS" if args.bios else "cartridge"
    where = args.movie if args.movie else "attract"
    print(
        f"movie_census: {len(seen)} of {len(inv)} {which} routines "
        f"entered under {where}" + (f", bound {args.frames}" if args.frames else "")
    )

    dark = sorted(a for a in inv if a not in seen)
    nsub = sum(1 for a in seen if a in subs)
    nport = sum(1 for a in seen if a in port and a not in subs)
    print(
        f"  of those entered: {nsub} substituted, {nport} ported, "
        f"{len(seen) - nsub - nport} neither"
    )

    for a in sorted(seen, key=lambda x: seen[x][1]):
        tag = "SUBSTITUTED" if a in subs else "ported" if a in port else "NOT PORTED"
        print(f"  ${a:06X} {seen[a][0]:>6} hits  frame {seen[a][1]:>6}  {tag}")

    print(f"\nnot entered ({len(dark)}):")
    for a in dark:
        tag = "SUBSTITUTED" if a in subs else "ported" if a in port else "NOT PORTED"
        print(f"  ${a:06X}  {inv[a]:<24} {tag}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
