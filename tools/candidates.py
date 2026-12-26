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

ATTRACT ALONE WAS RANKING THE WRONG ROUTINES, which is why --census
now runs the movie too. The demo loop only ever plays level 1, so
every routine that needs a later level reads as dead: $15884 is
entered twice in attract and eight or more times under the six-level
movie, and $18F46 - ten call sites - is entered ZERO times in attract
and eight or more under the movie. Ranking on attract buried both.

THE TWO COUNTS ARE NOT INTERCHANGEABLE, and the report keeps them
apart because they buy different instruments. A routine attract
enters can be checked by ab_sub, which needs both builds stepping the
same frames and is therefore barred from a played movie - two builds
drift. A routine only the movie enters can still be checked by
check-effects, which plants both calls from ONE snapshot. So an
attract count is the stronger currency and a movie-only count is a
real but narrower one; "NEVER ENTERED" now means neither found it.

Usage:
    python3 tools/candidates.py [--census MAME_ROMS] [--limit N]
                                [--movie PATH] [--movie-frames N]
                                [--no-movie]

Without --census it is static and instant. With it, the emulator runs
once over every candidate in attract and once under the movie.
"""

import argparse
import os
import re
import subprocess
import sys

import callsites
import coverage
import frontier

from romtools import CART_BASE, JMP_BYTES, REPO

STOCK = os.path.join(REPO, "atari-assets", "marble_stock.bin")
CENSUS = os.path.join(REPO, "tests", "phosphor", "census.rhai")
MOVIE_CENSUS = os.path.join(REPO, "tests", "phosphor", "movie_census.rhai")
# The six-level movie, the same one tools/audit.py tracks. Every level
# and the high-score entry, so it reaches what attract cannot.
MOVIE = os.path.join(
    REPO,
    "tests",
    "phosphor",
    "movies",
    "marblemadness-all-levels-highscore.phmi",
)
# The movie's own span. Passing a bound longer than the recording makes
# a routine past the end look dead rather than unreached, which is the
# failure movie_census.rhai's header warns about.
MOVIE_FRAMES = 13400
# CART_BASE and JMP_BYTES come from romtools. The JSR and JMP opcodes
# were here too and are gone rather than imported: this file never
# decoded an instruction, it calls callsites.scan to do that, so the
# two constants were a copy nothing read.

PROTO_RE = re.compile(
    r"(?m)^[A-Za-z_][\w \t\*]*?\b((?:sis|bios|board)_[a-z0-9_]+)\s*\(([^;]*)\);"
)
# The count field is ">=N" when the script's stop budget ran out before
# the address stopped firing, so it is not always an integer. A capped
# count is still a floor, which is all the ranking needs.
CENSUS_RE = re.compile(r"^census ([0-9a-f]+) (>=)?(\d+) (-?\d+)$")


def fail(msg):
    print(f"candidates: {msg}", file=sys.stderr)
    sys.exit(1)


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


def run_census(addrs, roms, movie=None, frames=MOVIE_FRAMES):
    """first-fire frame and entry count per address, from the emulator.

    With `movie`, drives movie_census.rhai over that recording instead
    of the attract loop. One --define carries one string and
    phosphor-script honours one, so the path and the frame bound are
    appended after colons - the addresses are bare hex and cannot
    contain one, which is what makes that unambiguous.
    """
    if not addrs:
        return {}
    spec = ",".join(f"{a:x}" for a in addrs)
    script = CENSUS
    if movie is not None:
        script = MOVIE_CENSUS
        spec = f"{spec}:{movie}:{frames}"
    args = [
        "phosphor-script",
        "run",
        script,
        "--machine",
        "marblemadness",
        roms,
        "--define",
        "addrs=" + spec,
    ]
    done = subprocess.run(args, capture_output=True, text=True, check=False)
    if done.returncode != 0:
        where = "movie census" if movie is not None else "census"
        fail(f"{where} failed:\n{done.stderr.strip()}")
    out = {}
    for line in done.stdout.splitlines():
        match = CENSUS_RE.match(line.strip())
        if match is not None:
            out[int(match.group(1), 16)] = (
                int(match.group(3)),
                int(match.group(4)),
                match.group(2) is not None,
            )
    return out


def port_of(claims, protos):
    """{address: (function name, signature)} for the few that have one.

    claims and protos were two parameters of collect_rows until the
    call graph made it six. They are only ever read together and only
    to answer one question - does any C already claim this address, and
    does its name have a prototype - so they belong joined.
    """
    out = {}
    for addr, names in claims.items():
        for name in sorted(names):
            if name in protos:
                out[addr] = (name, protos[name])
                break
    return out


def collect_rows(inventory, ports, refs, done, callees):
    """Every candidate that could be substituted, with what it closes.

    IT USED TO RANK ONLY WHAT WAS ALREADY WRITTEN, and that is why it
    reported "0 substitutable candidates" for a whole session. The old
    walk started from `claims` - addresses a port in src/ cites as its
    subject - and required a prototype in src/*.h for the name it found.
    Both sets were emptied when the ports moved to old-ports/, so the
    loop had nothing to iterate and said so in a way that read like
    "nothing is worth doing" rather than "this tool measures the wrong
    thing now".

    THE QUESTION IS NOW ASKED OF THE ROM. Every cartridge routine that
    could be substituted is a candidate whether or not any C exists for
    it, which is the whole situation after the move: the ranking has to
    come from the ROM's structure, not from our source tree.

    `ports` is still read, and still means something: a routine that HAS
    a port and a prototype carries its context count, which is the shim
    cost. A routine with neither is scored 0 there and the report says
    `no port yet` rather than pretending to know.
    """
    sites, movea, bsr = refs
    rows = []
    for addr in sorted(inventory):
        if addr < CART_BASE or addr in done:
            continue
        if not sites[addr]:
            continue  # no direct call site: not substitutable by one
        # A movea or bsr REFERENCE IS NOT A DISQUALIFICATION, and this
        # line used to `continue` past one as "a partial redirect waiting
        # to happen". $1A8D2 is why it does not any more: it has ZERO
        # direct call sites and twenty-three `jsr (A4)`, and it ports
        # correctly because every one of them arrives through the entry
        # JMP. substitute.py was relaxed to say so in the same session;
        # this filter was not, so it went on hiding $121B8, the highest
        # boundary reduction in the ROM at net +13, and $28DB8 at +1.
        # They are reported as partial instead, because what the operand
        # rewrite cannot reach the entry patch still catches.
        partial = bool(movea[addr] or bsr[addr])
        if room(addr, inventory) < JMP_BYTES:
            continue  # no room for the entry patch
        out = callees.get(addr, set())
        closes = len(out & done)
        adds = len(out - done)
        # A port and a prototype, if one exists; most now do not.
        name, sig = ports.get(addr, ("", None))
        rows.append(
            {
                "addr": addr,
                "name": name,
                "ctx": sig.count("struct") if sig else 0,
                "sites": len(sites[addr]),
                "sig": sig,
                "closes": closes,
                "adds": adds,
                "net": closes - adds,
                "partial": partial,
            }
        )
    return rows


def census_mark(row, census, movie):
    """One candidate's reachability, as the report spells it."""
    if not census:
        return ""

    def count(n, capped):
        return f"{'>=' if capped else ''}{n}"

    if row["entries"]:
        mark = f"  attract {count(row['entries'], row['capped'])} @{row['first']}"
    elif row["mentries"]:
        mark = "  attract none"
    else:
        mark = "  NEVER ENTERED"
    if movie and row["mentries"]:
        mark += f", movie {count(row['mentries'], row['mcapped'])} @{row['mfirst']}"
    elif movie and row["entries"]:
        mark += ", movie none"
    return mark


def report(rows, census, movie, limit):
    """Print the ranking, with what each count buys spelled out."""
    print(f"{len(rows)} substitutable candidates not yet done")
    if census:
        live = sum(1 for r in rows if r["entries"])
        print(f"{live} of them attract enters, so ab_sub can pair them")
    if census and movie:
        only = sum(1 for r in rows if not r["entries"] and r["mentries"])
        print(
            f"{only} more the movie enters and attract does not - "
            "check-effects only, ab_sub is barred from a played game"
        )
        dead = sum(1 for r in rows if not r["entries"] and not r["mentries"])
        print(f"{dead} neither one enters")
    net_positive = sum(1 for r in rows if r["net"] > 0)
    print(
        f"{net_positive} of them close more call boundaries than they open, "
        "which is the\nranking signal once nothing is left called out in our "
        "own source"
    )
    shown = rows[:limit]
    if any(r["partial"] for r in shown):
        print(
            "PARTIAL marks a routine with a movea or bsr reference whose "
            "operand\nsubstitute.py cannot rewrite. Those arrive through the "
            "entry JMP, which\nis how $1A8D2 works with no direct site at all, "
            "so it is a note and not\na blocker. Only --no-entry-patch makes it "
            "one."
        )
    print()
    for row in rows[:limit]:
        print(
            f"  ${row['addr']:05X}  {row['sites']} site(s), "
            f"closes {row['closes']} adds {row['adds']} net {row['net']:+d}"
            f"{census_mark(row, census, movie)}"
            f"{' PARTIAL' if row['partial'] else ''}"
        )
        if row["sig"] is not None:
            print(f"      {row['name']}({row['sig']}), {row['ctx']} struct(s)")
        else:
            print("      no port yet")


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
    parser.add_argument(
        "--movie",
        default=MOVIE,
        help="movie to census as well as attract (default: the six-level "
        "high-score movie)",
    )
    parser.add_argument(
        "--movie-frames",
        type=int,
        default=MOVIE_FRAMES,
        help=f"the movie's own span (default {MOVIE_FRAMES}); too long a "
        "bound makes a routine past the end look dead",
    )
    parser.add_argument(
        "--no-movie",
        action="store_true",
        help="census attract only, as this did before the movie existed",
    )
    args = parser.parse_args()

    inventory = coverage.load_inventory(coverage.ROM_FUNCTIONS)
    claims = coverage.collect_claims(inventory)
    sites, movea, bsr = references(inventory)
    protos = prototypes()
    done = frontier.substituted()
    callees, _callers, _indirect = frontier.call_graph(inventory)

    ports = port_of(claims, protos)
    rows = collect_rows(inventory, ports, (sites, movea, bsr), done, callees)

    census = {}
    movie = {}
    if args.census:
        addrs = [r["addr"] for r in rows]
        census = run_census(addrs, args.census)
        if not args.no_movie:
            if not os.path.isfile(args.movie):
                fail(f"no movie at {args.movie}")
            movie = run_census(addrs, args.census, args.movie, args.movie_frames)
        for row in rows:
            row["entries"], row["first"], row["capped"] = census.get(
                row["addr"], (0, -1, False)
            )
            row["mentries"], row["mfirst"], row["mcapped"] = movie.get(
                row["addr"], (0, -1, False)
            )
        # ATTRACT WINS THE TIE because it buys the stronger instrument:
        # ab_sub can pair two builds there and cannot on a movie. A
        # movie-only routine still ranks above a dead one - check-effects
        # plants both calls from one snapshot - so it sorts second.
        #
        # THEN BY ENTRY COUNT, NOT BY CALL SITES, and ranking those the
        # wrong way round is what buried $2BC5C: one site, no context
        # and 462 attract entries, sorted below $15884's eighteen sites
        # and TWO entries. Sites say how much of the game a substitution
        # redirects; entries say whether the differential has anything
        # to compare, and a row with two calls has almost nothing.
        # BOUNDARY REDUCTION RANKS BELOW REACHABILITY AND ABOVE EVERYTHING
        # ELSE. A routine the game never enters cannot be compared however
        # many boundaries it would close, so the census keys stay on top;
        # among routines the game does enter, net is what says whether a
        # conversion shrinks the ROM-call surface or grows it.
        rows.sort(
            key=lambda r: (
                -min(r["entries"], 1),
                -min(r["mentries"], 1),
                -r["net"],
                r["ctx"],
                -r["entries"],
                -r["mentries"],
                -r["sites"],
                r["addr"],
            )
        )
    else:
        rows.sort(key=lambda r: (-r["net"], r["ctx"], -r["sites"], r["addr"]))

    report(rows, census, movie, args.limit)
    return 0


if __name__ == "__main__":
    sys.exit(main())
