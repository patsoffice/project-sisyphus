#!/usr/bin/env python3
"""Which ROM cells are still an ADDRESS rather than a C declaration.

THE QUESTION THIS ANSWERS: the goal is to replicate the source Atari
wrote, and every table in that source was a declaration. A cell that
our code reaches as `SIS_X_ADDR` is a declaration we have not recovered
yet. This lists them, says where each is referenced, and says what
evidence there is that it has already been converted under another
name.

WHY A TOOL AND NOT A SCAN I WRITE EACH TIME: a one-off script prints a
number and a plausible number gets believed. Three facts here were
found the hard way and are encoded so they cannot be lost again:

  - CELLS is IMPORTED, never parsed. Its entries span several lines, a
    regex over them silently found 253 of 316, and the missing ones
    read as zero-length.
  - a cell's C name need not be its cell name. $1EDA2 is `sis_sinetab`
    in the map and `sis_sine` in romdata.
  - the byte search is over the whole image and address-independent,
    because a walk stepping by two from an ODD base visits only odd
    addresses. $1D35F is odd. That bug has cost this project twice.

PORTED_ROMDATA ANSWERS THE MAIN QUESTION AND THE BYTES DO NOT. The map
already records cell -> (array, provenance) for every table a romdata
array carries, and memmap.py emits that array's DECLARATION with the
map's count while romdata.py writes the DEFINITION with its own, so the
compiler compares two independent authorings and a stale transcription
is `error: conflicting types`. That is a fact; a byte search is a
guess. This tool read the bytes first and reported 113 cells where the
answer is 136, because a `computed` table's array is derived rather
than copied and so never matches, while a short cell matches by
coincidence.

The byte search keeps ONE job: a cell whose bytes are in .rodata with
no PORTED_ROMDATA row and no extern is either a conversion nobody
recorded or a coincidence, and both are worth a look. 28 cells are in
that state.

A cell can also be carried and still read raw - four are - so the axes
stay separate and are never collapsed into one verdict.

AND A CELL NAME IS NOT A SYMBOL NAME. `sis_sndcue` is a romdata array
in .rodata; there is no sis_sndcue cell and no SIS_SNDCUE_ADDR macro.
Reading a name out of build/game.map and calling it a map cell is a
mistake this tool exists partly to stop, so `--cell` takes a name from
CELLS and says so plainly when it does not know one.
"""

import argparse
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

import memmap  # noqa: E402  (after sys.path)

# Cells this deliberately leaves out: the ROM kinds that are not data
# we could ever declare. A vector table is the CPU's, not a table of
# Atari's, and the cartridge header is reproduced by src/crt0.S.
SKIP_PREFIXES = ("sis_vec_", "sis_slap_")

# Shortest cell whose bytes appearing in .rodata means anything. Four
# bytes is about one chance in 300 over a 13KB section; two bytes is a
# near certainty and tells you nothing.
BYTE_FLOOR = 4

# grep -n gives path:line:text, and a path with a colon in it would
# split into more. Three is what we split into, not what we accept.
GREP_FIELDS = 3

# A line matching this reaches a cell's address to CHECK it, not to
# read through it. A comment naming a macro is the same: prose, not a
# reference.
ASSERT_RE = re.compile(r"SIS_CT_ASSERT|^\s*\*|^\s*/\*|^\s*//")

# A reference site is one of these in src/, optionally plus an offset.
REF_RE = re.compile(r"(SIS_[A-Z0-9_]+_ADDR)(?:\s*\+\s*0x([0-9A-Fa-f]+)u?)?")


def fail(msg):
    print(f"romcells: {msg}", file=sys.stderr)
    raise SystemExit(1)


def cell_macro(name):
    """The map spells sis_foo's macro SIS_FOO_ADDR."""
    return name.upper() + "_ADDR"


def scan_refs():
    """Every SIS_*_ADDR site in src/, as macro -> [(file, line, off)]."""
    out = subprocess.run(
        [
            "grep",
            "-rnE",
            r"SIS_[A-Z0-9_]+_ADDR",
            os.path.join(REPO, "src"),
        ],
        capture_output=True,
        text=True,
    ).stdout
    refs = {}
    for line in out.splitlines():
        parts = line.split(":", 2)
        if len(parts) != GREP_FIELDS:
            continue
        path, lineno, txt = parts
        # A LINKAGE ASSERTION IS NOT A READ, and counting one as a read
        # is worse than noise: it says a converted table is still being
        # reached raw, and the obvious cleanup is to delete the check
        # that holds the transcription to its address.
        # SIS_CT_ASSERT(SIS_ORITAB_ADDR == 0x24ADEu) is the mechanism
        # working, not a cell left behind. Three of the four cells this
        # tool first called "carried and still read raw" were these.
        if ASSERT_RE.search(txt):
            continue
        for m in REF_RE.finditer(txt):
            off = int(m.group(2), 16) if m.group(2) else None
            refs.setdefault(m.group(1), []).append(
                (os.path.relpath(path, REPO), int(lineno), off)
            )
    return refs


def scan_declared():
    """Every sis_* name declared extern in src/, C declaration or not."""
    out = subprocess.run(
        ["grep", "-rhE", r"^\s*extern\s", os.path.join(REPO, "src")],
        capture_output=True,
        text=True,
    ).stdout
    names = set()
    for line in out.splitlines():
        names.update(re.findall(r"\b(sis_\w+)\b", line))
    return names


def load_rodata(path):
    """Our image's .rodata bytes, for the byte-identity search.

    objcopy and not a map walk: the section's CONTENTS are the
    question, and asking the linker for them cannot be off by a byte.
    """
    if not os.path.exists(path):
        return None
    out = os.path.join(os.path.dirname(path), ".romcells_rodata.bin")
    r = subprocess.run(
        ["m68k-none-elf-objcopy", "-O", "binary", "-j", ".rodata", path, out],
        capture_output=True,
        text=True,
    )
    if r.returncode != 0:
        return None
    with open(out, "rb") as fh:
        data = fh.read()
    os.unlink(out)
    return data


def carried_rows(rows):
    """Cells PORTED_ROMDATA says a C array already carries."""
    return [r for r in rows if r["carried"]]


def to_convert(rows):
    """The worklist: no declaration of any kind names these bytes."""
    return [r for r in rows if not r["declared"] and not r["carried"]]


def state_of(row):
    """One cell's state. PORTED_ROMDATA first, because it is a FACT.

    The byte search is not a second opinion on a cell the map has
    already answered for - it cannot see a `computed` table, whose
    array is derived rather than copied, and on a short cell it
    matches by coincidence. Its one real job is the last branch here.
    """
    if row["carried"]:
        ours, prov = row["carried"]
        return f"carried by {ours} ({prov})"
    if row["declared"]:
        return "declared in C"
    if row["in_rodata"]:
        # A CONVERSION NOBODY RECORDED, which is a finding and not a
        # guess: the bytes are in our .rodata and no PORTED_ROMDATA row
        # says so, so either the table was converted without being
        # written down or the match is a coincidence worth a look.
        return "bytes in .rodata with NO PORTED_ROMDATA row"
    if row["sites"]:
        return "ADDRESS ONLY"
    return "address only, unreferenced"


def report_cell(rows, want):
    for r in rows:
        if r["name"] != want:
            continue
        print(f"{r['name']}  ${r['addr']:05X}  {r['len']} bytes")
        if r["carried"]:
            ours, prov = r["carried"]
            print(f"   PORTED_ROMDATA   : {ours} ({prov})")
        else:
            print("   PORTED_ROMDATA   : no row")
        print(f"   declared in src/ : {'yes' if r['declared'] else 'no'}")
        print(f"   bytes in .rodata : {'yes' if r['in_rodata'] else 'no'}")
        print(f"   reference sites  : {len(r['sites'])}")
        for path, lineno, off in sorted(r["sites"]):
            where = f" + 0x{off:X}" if off is not None else ""
            print(f"      {path}:{lineno}{where}")
        return
    fail(f"no ROM cell named {want}")


def report_worklist(rows):
    for r in sorted(to_convert(rows), key=lambda r: -r["len"]):
        print(f"{r['name']} ${r['addr']:05X} {r['len']} {len(r['sites'])}")


def report_table(rows, no_rodata, elf):
    print(f"romcells: {len(rows)} ROM cells in the map\n")
    print(f"{'cell':<26} {'addr':<8} {'bytes':>6} {'sites':>5}  state")
    for r in sorted(rows, key=lambda r: -r["len"]):
        print(
            f"{r['name']:<26} ${r['addr']:05X} {r['len']:>6} "
            f"{len(r['sites']):>5}  {state_of(r)}"
        )
    todo = to_convert(rows)
    both = [r for r in rows if r["sites"] and (r["declared"] or r["carried"])]
    # A cell DECLARED in src/ is recorded, just not by PORTED_ROMDATA -
    # sis_tile_pens is an extern with a linker address, which is a
    # different and equally deliberate mechanism. Only a cell no
    # mechanism names belongs on this list.
    loose = [
        r for r in rows if r["in_rodata"] and not r["carried"] and not r["declared"]
    ]
    print(f"\n   to convert : {len(todo)} cells, {sum(r['len'] for r in todo)} bytes")
    print(f"   carried by a C array already  : {len(carried_rows(rows))} cells")
    print(f"   carried AND still read raw    : {len(both)} cells")
    if loose:
        print(
            f"   bytes in .rodata with no row  : {len(loose)} cells "
            "(unrecorded, or a coincidence)"
        )
        for r in sorted(loose, key=lambda r: -r["len"])[:6]:
            print(f"      {r['name']:<24} ${r['addr']:05X} {r['len']:>5}")
    if no_rodata:
        print(
            f"\n   NOTE: {elf} was not read, so the cross-check for an "
            "unrecorded\n   conversion did not run. PORTED_ROMDATA is "
            "unaffected and the\n   worklist above is still right."
        )


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument(
        "--image",
        default=os.path.join(REPO, "atari-assets", "marble_program.bin"),
        help="the unified image tools/roms.py writes",
    )
    ap.add_argument(
        "--elf",
        default=os.path.join(REPO, "build", "game.elf"),
        help="our image, for the byte-identity check",
    )
    ap.add_argument(
        "--worklist",
        action="store_true",
        help="only the cells still to convert, one per line",
    )
    ap.add_argument("--cell", help="report one cell in full, with every site")
    args = ap.parse_args()

    img = b""
    try:
        with open(args.image, "rb") as fh:
            img = fh.read()
    except OSError as exc:
        fail(f"cannot read {args.image}: {exc}")
    # The highest ROM cell has to be inside the image, or every byte
    # check below reads past the end and answers "not converted" for
    # the whole list without saying why.
    top = max(a + n for _, a, n, k, *_ in memmap.CELLS if k == memmap.ROM)
    if len(img) < top:
        fail(f"{args.image} is {len(img)} bytes, short of ${top:05X}")

    rodata = load_rodata(args.elf)
    refs = scan_refs()
    declared = scan_declared()

    rows = []
    for name, addr, length, kind, *_ in memmap.CELLS:
        if kind != memmap.ROM:
            continue
        if name.startswith(SKIP_PREFIXES):
            continue
        sites = refs.get(cell_macro(name), [])
        # BYTES, not the name: a converted cell may carry another one.
        #
        # THE FLOOR IS NOT CAUTION, IT IS THE DIFFERENCE BETWEEN A CHECK
        # AND A COIN TOSS. A two-byte run turns up somewhere in 13KB of
        # .rodata nearly always, so below BYTE_FLOOR a match says
        # nothing and the cell is reported as unchecked rather than
        # converted. Without it the one-byte sis_startlevel read as
        # "already in .rodata" and the worklist lost cells it should
        # have listed.
        in_rodata = False
        byte_check = False
        if rodata is not None and length >= BYTE_FLOOR:
            byte_check = True
            if length <= len(rodata):
                in_rodata = img[addr : addr + length] in rodata
        rows.append(
            {
                "name": name,
                "addr": addr,
                "len": length,
                "sites": sites,
                "declared": name in declared,
                "in_rodata": in_rodata,
                "checked": byte_check,
                "carried": memmap.PORTED_ROMDATA.get(name),
            }
        )

    if args.cell:
        report_cell(rows, args.cell)
    elif args.worklist:
        report_worklist(rows)
    else:
        report_table(rows, rodata is None, args.elf)


if __name__ == "__main__":
    main()
