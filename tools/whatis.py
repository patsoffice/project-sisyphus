"""What does the project already know about a name or a cartridge address?

IT ALSO ANSWERS "WHERE IS $12896 PORTED?", which is the same question
from the other side and fails the same way. Grepping src/ for an
address finds the comments that MENTION a routine and misses the port,
because a port is named for what it does: $12896 is src/script.c and
$26B88 is sis_palette_drain. Both were called unported here on
2026-12-31 on the strength of a grep. tools/coverage.py already knows
the mapping - the parenthesized (FUN_000xxxxx) tag is how a port names
the routine it IS - so this asks it rather than parsing tags a third
time.

ONE QUESTION, ONE ANSWER. "Is $1E0D6 recovered?" had seven sources
before this: CELLS, ROMDATA, PORTED_ROMDATA, CONVERTED, NO_ROW,
tools/romdata.py's address constants, and the extern names in src/.
Each is correct and each is checked; none answers the question on its
own, and reading six of the seven is how a session concludes that
already-recovered data is a gap. On 2026-12-31 that cost an hour and a
half and a reverted commit, twice: $1E0D6's sight tables and $1EB16's
crossing tables were both re-derived from the image while romdata.py
was already emitting them as typed C.

THE SPANS COME FROM romdata.py --check AND NOT FROM A CONSTANT HERE.
A generator's base is often computed rather than written - the patch
records start at DSTTAB_ADDR + 4 * DSTTAB_ENTRIES - so scanning for hex
literals finds a table's name and misses its extent, and an address in
the middle of a carried table then reads as unclaimed. The --check
summaries already state each span, so this asks the generator what it
covers. That is also the only consumer of that mode, which ran from no
target and sat crashing on a renamed cell until 2026-12-31.

This decides nothing and checks nothing, so it cannot fail a gate: it is
the index, not a law.

    python3 tools/whatis.py '$1E0D6' sis_crossing 0x20AE4
"""

import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

import coverage  # noqa: E402
import extents  # noqa: E402
import memmap  # noqa: E402

RANGE_RE = r"\$([0-9A-Fa-f]{4,6})\.\.\$([0-9A-Fa-f]{4,6})"
ONE_RE = r"\$([0-9A-Fa-f]{4,6})\b"

ARGV_WITH_ONE = 2

CART_LO = 0x100C0
CART_HI = 0x30000


def parse_one(text):
    """An address, or None when the argument is a name."""
    t = text.strip()
    if t.startswith("$"):
        return int(t[1:], 16)
    if t.lower().startswith("0x"):
        return int(t, 16)
    return int(t) if re.fullmatch(r"\d+", t) else None


def generator_spans():
    """Every span romdata.py --check reports, as (name, lo, hi, line).

    A failure here is not fatal: the caller falls back and says so,
    because this tool has to answer while the generators are red.
    """
    r = subprocess.run(
        [
            sys.executable,
            "-I",
            os.path.join(REPO, "tools", "romdata.py"),
            "--out",
            os.path.join(REPO, "atari-assets"),
            "--check",
        ],
        capture_output=True,
        text=True,
        cwd=REPO,
    )
    seen = set()
    spans = []
    for line in r.stdout.splitlines():
        if not line.startswith("romdata: "):
            continue
        body = line[len("romdata: ") :]
        name = body.split()[0].rstrip(",:")
        # THE RANGES FIRST, THEN THE REST. A range's own endpoints are
        # addresses too, and scanning the whole line for both spells
        # each table three times and mangles the endpoint besides.
        pairs = [(int(lo, 16), int(hi, 16)) for lo, hi in re.findall(RANGE_RE, body)]
        rest = re.sub(RANGE_RE, " ", body)
        pairs += [(int(a, 16), int(a, 16)) for a in re.findall(ONE_RE, rest)]
        for lo, hi in pairs:
            if (name, lo, hi) not in seen:
                seen.add((name, lo, hi))
                spans.append((name, lo, hi, body))
    return spans, r.returncode


def ported_as(addr):
    """The function that names `addr` as its subject, with its file.

    coverage.py's own reader, not a fourth tag parser: it distinguishes
    the parenthesized subject tag from a bare mention, which is the
    whole difference between the port and a comment about it.
    """
    try:
        inv = coverage.load_inventory(coverage.ROM_FUNCTIONS)
        claims = coverage.collect_claims(inv)
    except (OSError, ValueError) as exc:
        print(f"  ported as   (coverage.py could not answer: {exc})")
        return None
    hit = claims.get(addr)
    if not hit:
        print(
            "  ported as   no function names it as its subject - which "
            "means untagged, not unported"
        )
        return None
    for fn, files in sorted(hit.items()):
        print(f"  ported as   {fn}  ({', '.join(sorted(files))})")
    return sorted(hit)[0]


def find_cell(addr, name):
    for row in memmap.CELLS:
        if name is not None and row[0] == name:
            return row
        if addr is not None and row[2] and row[1] <= addr < row[1] + row[2]:
            return row
    return None


def report_cell(cell, addr):
    """The map's answer: where it is, how it is typed, and its exemptions."""
    name, at, length, kind = cell[0], cell[1], cell[2], cell[3]
    off = f" (+{addr - at})" if addr is not None and addr != at else ""
    print(
        f"  cell        {name}  ${at:05X}..${at + length:05X}  "
        f"{length} bytes  {kind}{off}"
    )
    for row in memmap.ROMDATA:
        if row[0] == name:
            print(f"  typed as    {row[1]} x {row[2]}")
    if name in memmap.CONVERTED:
        print("  CONVERTED   no SIS_*_ADDR emitted: src/ names the array")
    carried = memmap.PORTED_ROMDATA.get(name)
    if carried:
        print(f"  carried by  {carried[0]}  ({carried[1]})")
    note = memmap.NO_ROW.get(name)
    if note:
        print(f"  NO_ROW      {note.split('.')[0][:180]}")
    return name


def report_generator(addr, name, spans):
    """Which generator covers it, by span for an address and by name."""
    if addr is not None:
        hit = [s for s in spans if s[1] <= addr <= s[2]]
    else:
        hit = [s for s in spans if s[0] == name]
    for nm, lo, hi, body in hit[:3]:
        where = f"${lo:05X}" if lo == hi else f"${lo:05X}..${hi:05X}"
        print(f"  generator   romdata.py emits {nm} over {where}")
        print(f"              {body[:150]}")
    return bool(hit)


def verdict(name, carried, gen, port=None):
    if port and not (name or carried or gen):
        print(
            f"  VERDICT     THIS IS CODE, ported as {port}. The "
            f"registries here describe data, so their silence says "
            f"nothing about it"
        )
    elif name and name in extents.declared_names():
        print(f"  VERDICT     RECOVERED: src/ declares {name}")
    elif carried:
        print(f"  VERDICT     RECOVERED: carried by {carried}")
    elif gen:
        print(
            "  VERDICT     RECOVERED: a generator already emits these "
            "bytes as C - find the array before giving them a cell"
        )
    else:
        print(
            "  VERDICT     NOT RECOVERED by any registry here - go to the "
            "reader before deciding the shape"
        )


def answer(text, spans):
    addr = parse_one(text)
    name = None if addr is not None else text.strip()
    print(f"{text}:")
    if addr is not None and not CART_LO <= addr < CART_HI:
        print(f"  note        outside the cartridge (${CART_LO:05X}..${CART_HI:05X})")
    cell = find_cell(addr, name)
    cname = report_cell(cell, addr) if cell else None
    if not cell:
        print("  cell        none covers it")
    port = ported_as(addr) if addr is not None else None
    gen = report_generator(addr, cname or name, spans)
    carried = memmap.PORTED_ROMDATA.get(cname or name or "")
    verdict(cname or name, carried[0] if carried else None, gen, port)
    print()


def main():
    if len(sys.argv) < ARGV_WITH_ONE:
        print(__doc__.strip())
        return 2
    spans, rc = generator_spans()
    if rc:
        print(
            f"note: romdata.py --check exited {rc}, so the spans below may be short\n"
        )
    for text in sys.argv[1:]:
        answer(text, spans)
    return 0


if __name__ == "__main__":
    sys.exit(main())
