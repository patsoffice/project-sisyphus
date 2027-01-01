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
import pathlib
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

import extents  # noqa: E402  (after sys.path)
import memmap  # noqa: E402  (after sys.path)
import scriptgen  # noqa: E402  (after sys.path)

# Cells this deliberately leaves out: the ROM kinds that are not data
# we could ever declare. A vector table is the CPU's, not a table of
# Atari's, and the cartridge header is reproduced by src/crt0.S.
SKIP_PREFIXES = ("sis_vec_", "sis_slap_")

# Atari's descriptor run. A cell outside it whose length divides by
# twelve is some other table and is not read as descriptors.
# objdump -h prints a section on one line; the VMA is the fourth
# field, so a shorter line is not a section at all.
SECT_FIELDS = 5

DESC_LO = 0x22852
DESC_HI = 0x22E8E

# Shortest cell whose bytes appearing in .rodata means anything. Four
# bytes is about one chance in 300 over a 13KB section; two bytes is a
# near certainty and tells you nothing.
BYTE_FLOOR = 4

# grep -n gives path:line:text, and a path with a colon in it would
# split into more. Three is what we split into, not what we accept.
GREP_FIELDS = 3

# `nm --print-size` gives addr, size, class, name. A symbol with no
# size prints three fields instead, and that missing size is the whole
# signal elf_objects is after.
NM_SIZE_FIELDS = 4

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
    """Every sis_* name declared extern in src/, C declaration or not.

    THE SAME READER tools/extents.py USES, because the two tools have to
    agree about what counts as declared: extents.py drops a cell from
    the image on this answer and romcells.py reports on it, so a name
    one of them sees and the other does not is a cell that reads
    unconverted forever while its bytes are already gone. They each had
    their own one-line grep until 2026-12-30, and both missed every
    declaration wrapped before its name.
    """
    return extents.declared_names()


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


# A DESCRIPTOR IS TWELVE BYTES: col, row, a string pointer, a depth
# byte, a zero and a link pointer. src/textdesc.h declares the struct
# and asserts the layout; this is the other half, which checks that
# what we emit says the same thing as Atari's record.
DESC_SIZE = 12
DESC_TEXT = 2
DESC_LINK = 8

# A 68010 pointer, for the tables that are pointers and nothing else.
PTR_SIZE = 4

# THE FOUR SHAPES src/textdesc.h DECLARES, as the patterns that tell
# them apart. The declaration is the registry: a hand-kept list beside
# it is one more thing to forget, and forgetting it here means a table
# that no check walks, which is the hole this grew out of.
#
# ORDER MATTERS. `char *const *const` is also a `char *const`, so the
# deeper pattern has to be tried first or sis_sidelabel reads as one
# hop and its second indirection goes unchecked.
DECL_PATTERNS = (
    ("desctab", re.compile(r"^extern const struct sis_text_desc \*const (\w+)\[")),
    ("desc", re.compile(r"^extern const struct sis_text_desc (\w+)\[")),
    ("strtab2", re.compile(r"^extern const char \*const \*const (\w+)\[")),
    ("strtab", re.compile(r"^extern const char \*const (\w+)[\[;]")),
)


def elf_symbols(path):
    """name -> address, from the linked image."""
    r = subprocess.run(["m68k-none-elf-nm", path], capture_output=True, text=True)
    if r.returncode != 0:
        return {}
    out = {}
    for line in r.stdout.splitlines():
        parts = line.split()
        if len(parts) == GREP_FIELDS:
            out[parts[2]] = int(parts[0], 16)
    return out


def elf_objects(path):
    """name -> size, for symbols the image DEFINES as real objects.

    A DECLARATION IS NOT A DEFINITION, AND THE LINKER WILL NOT SAY SO.
    `extern uint8_t sis_tile_pens[202];` in a header compiles, and the
    linker face in memmap.py resolves the symbol to Atari's address, so
    the link succeeds and every read goes to the cartridge. nm shows
    that symbol as class A with no size, next to the genuine arrays in
    .rodata. scan_declared() greps src/ for `extern` and cannot tell
    the two apart, so the cell reads as 'declared in C' while our build
    carries none of its bytes.

    That is not hypothetical: sis_tile_pens sat in exactly this state
    while a read-watch caught sis_decode_tile pulling all 202 bytes out
    of $2BE18 in attract. Size, not presence, is the question.
    """
    r = subprocess.run(
        ["m68k-none-elf-nm", "--print-size", "--defined-only", path],
        capture_output=True,
        text=True,
    )
    if r.returncode != 0:
        return None
    out = {}
    for line in r.stdout.splitlines():
        parts = line.split()
        # addr size class name - a symbol with no size drops to three.
        if len(parts) == NM_SIZE_FIELDS:
            size = int(parts[1], 16)
            if size:
                out[parts[3]] = size
    return out


def rodata_vma(path):
    """Where .rodata starts, so a symbol indexes into its bytes."""
    r = subprocess.run(
        ["m68k-none-elf-objdump", "-h", path], capture_output=True, text=True
    )
    for line in r.stdout.splitlines():
        parts = line.split()
        if len(parts) > SECT_FIELDS and parts[1] == ".rodata":
            return int(parts[3], 16)
    return None


def cstr(buf, off):
    """The NUL-terminated string at an offset, or None past the end."""
    end = buf.find(b"\x00", off)
    if off < 0 or off >= len(buf) or end < 0:
        return None
    return buf[off:end]


def desc_fields(buf, off):
    """One descriptor's six fields, from twelve bytes at an offset."""
    b = buf[off : off + DESC_SIZE]
    if len(b) != DESC_SIZE:
        return None
    return (
        b[0],
        b[1],
        int.from_bytes(b[DESC_TEXT : DESC_TEXT + 4], "big"),
        b[6],
        b[7],
        int.from_bytes(b[DESC_LINK : DESC_LINK + 4], "big"),
    )


def check_one_desc(where, theirs, ours, bufs):
    """One descriptor against Atari's. Returns how many fields differ.

    `bufs` is (Atari's image, our .rodata, its vma), which is what a
    pointer needs to be followed on either side.

    The pointers are FOLLOWED rather than compared: ours names our own
    copy of the string, so the addresses can never match and what has
    to match is the text.
    """
    img, rodata, vma = bufs
    bad = 0
    for i, what in ((0, "col"), (1, "row"), (3, "depth"), (4, "pad")):
        if theirs[i] != ours[i]:
            print(f"romcells: {where} {what} is {ours[i]}, Atari's is {theirs[i]}")
            bad += 1
    want = cstr(img, theirs[2])
    got = cstr(rodata, ours[2] - vma)
    if want is None or got is None or want != got:
        print(f"romcells: {where} points at {got!r}, Atari's points at {want!r}")
        bad += 1
    if (theirs[5] == 0) != (ours[5] == 0):
        said = "empty" if ours[5] == 0 else "set"
        theirsaid = "empty" if theirs[5] == 0 else "set"
        print(f"romcells: {where} link is {said}, Atari's is {theirsaid}")
        bad += 1
    return bad


def declared_tables():
    """What src/textdesc.h declares, by name, grouped by shape.

    Returns a dict of kind -> set of names: "desc" for a plain array of
    records, "desctab" for an array of pointers at records, "strtab"
    for an array of pointers at text, and "strtab2" for one more hop
    than that.

    A DECLARED TABLE THE LINKER DROPPED has to be reported rather than
    skipped: one that nothing references is discarded, and without this
    a check would pass on whichever few survive and say nothing about
    the rest.
    """
    out = {kind: set() for kind, _ in DECL_PATTERNS}
    hdr = os.path.join(REPO, "src", "textdesc.h")
    if not os.path.exists(hdr):
        return out
    with open(hdr, encoding="utf-8") as fh:
        for line in fh:
            stripped = line.strip()
            for kind, pat in DECL_PATTERNS:
                m = pat.match(stripped)
                if m:
                    out[kind].add(m.group(1))
                    break
    return out


def declared_descs():
    """Just the plain record arrays, which is what check_descs walks."""
    return declared_tables()["desc"]


def strtab_hops():
    """Each pointer-to-text table's name -> how many hops to the text.

    DERIVED AND NOT LISTED, so a sixth table is covered by declaring
    it. The type says the depth: one `char *const` is one hop, and
    sis_sidelabel's `char *const *const` is two.
    """
    decl = declared_tables()
    hops = {name: 1 for name in decl["strtab"]}
    hops.update({name: 2 for name in decl["strtab2"]})
    return hops


def check_descs(img, elf):
    """Every descriptor we declare, against Atari's bytes.

    WHAT THIS CATCHES that a compile cannot: a wrong column or row, a
    pointer aimed at the wrong string, a link that Atari leaves empty
    or fills where we do the opposite. The struct's layout asserts hold
    the shape; nothing else holds the CONTENT, because our descriptor
    lands at our own address and a byte compare against $22852 would
    only ever report the pointers as different.

    The text pointer is followed on both sides and the STRINGS are
    compared, which is the point: our pointer naming our own copy of
    the same text is what moves the string into our image.
    """
    syms = elf_symbols(elf)
    vma = rodata_vma(elf)
    if not syms or vma is None:
        print(f"romcells: no symbols in {elf}, skipping the descriptor check")
        return 0
    rodata = load_rodata(elf)
    if rodata is None:
        print("romcells: no .rodata, skipping the descriptor check")
        return 0

    declared = declared_descs()
    bad = 0
    seen = 0
    missing = []
    for name, addr, length, kind, *_ in memmap.CELLS:
        if kind != memmap.ROM:
            continue
        if length % DESC_SIZE or not DESC_LO <= addr < DESC_HI:
            continue
        if name not in syms:
            if name in declared:
                missing.append(name)
            continue
        base = syms[name] - vma
        for i in range(length // DESC_SIZE):
            theirs = desc_fields(img, addr + i * DESC_SIZE)
            ours = desc_fields(rodata, base + i * DESC_SIZE)
            if ours is None or theirs is None:
                print(f"romcells: {name}[{i}] is not in .rodata")
                bad += 1
                continue
            seen += 1
            where = f"{name}[{i}] (${addr + i * DESC_SIZE:05X})"
            bad += check_one_desc(where, theirs, ours, (img, rodata, vma))
    if missing:
        print(
            f"romcells: {len(missing)} declared tables are not in the image, "
            f"so nothing checked them: {' '.join(sorted(missing))}"
        )
        bad += len(missing)
    if bad:
        print(f"romcells: {bad} descriptor problems")
    else:
        print(f"romcells: {seen} descriptors agree with Atari")
    return bad


def ptr_at(buf, off):
    """The big-endian long at an offset, or None past either end."""
    if off < 0:
        return None
    b = buf[off : off + PTR_SIZE]
    if len(b) != PTR_SIZE:
        return None
    return int.from_bytes(b, "big")


def chase(buf, value, hops, vma):
    """Follow a table entry to its text.

    `value` is what the entry holds. One more hop per level of
    indirection past the first, then the string. `vma` turns an address
    into an offset into our .rodata and is 0 for Atari's image, where
    the two are already the same.
    """
    for _ in range(hops - 1):
        value = ptr_at(buf, value - vma)
        if value is None:
            return None
    return cstr(buf, value - vma)


def check_strtabs(img, elf):
    """Every pointer-to-string table we declare, against Atari's.

    THE POINTERS ARE FOLLOWED AND THE STRINGS COMPARED, for
    check_one_desc's reason: ours names our own copy, so the addresses
    can never match and the text is the only thing that can.

    A DECLARED TABLE THE LINKER DROPPED IS A FAILURE, not a skip. These
    are reached only through an & at a call site, so losing the last
    reference would leave the array out of the image and a check that
    iterated whatever survived would say nothing about the rest.
    """
    syms = elf_symbols(elf)
    vma = rodata_vma(elf)
    if not syms or vma is None:
        print(f"romcells: no symbols in {elf}, skipping the string table check")
        return 0
    rodata = load_rodata(elf)
    if rodata is None:
        print("romcells: no .rodata, skipping the string table check")
        return 0

    by_name = {e[0]: e for e in memmap.CELLS}
    bad = 0
    seen = 0
    for name, hops in sorted(strtab_hops().items()):
        row = by_name.get(name)
        if row is None:
            print(f"romcells: {name} is declared but has no cell, so nothing sites it")
            bad += 1
            continue
        addr, length = row[1], row[2]
        if length % PTR_SIZE:
            print(f"romcells: {name} is {length} bytes, not whole pointers")
            bad += 1
            continue
        if name not in syms:
            print(
                f"romcells: {name} is declared but not in the image, "
                "so nothing checked it"
            )
            bad += 1
            continue
        base = syms[name] - vma
        for i in range(length // PTR_SIZE):
            theirs = ptr_at(img, addr + i * PTR_SIZE)
            ours = ptr_at(rodata, base + i * PTR_SIZE)
            where = f"{name}[{i}] (${addr + i * PTR_SIZE:05X})"
            if theirs is None or ours is None:
                print(f"romcells: {where} is not readable on both sides")
                bad += 1
                continue
            seen += 1
            want = chase(img, theirs, hops, 0)
            got = chase(rodata, ours, hops, vma)
            if want is None or got is None or want != got:
                print(f"romcells: {where} reaches {got!r}, Atari's reaches {want!r}")
                bad += 1
    if bad:
        print(f"romcells: {bad} string table problems")
    else:
        print(f"romcells: {seen} string pointers agree with Atari")
    return bad


def check_desctabs(img, elf):
    """Every pointer-to-record table we declare, against Atari's.

    WHAT THIS CATCHES AND check_descs CANNOT. A directory's entries are
    four bytes, so `length % DESC_SIZE` drops all five of these, and
    four of them sit outside $22852-$22E8D as well. The records they
    name are compared by check_descs through their own cells; what was
    unchecked is WHICH record each entry names, and that is the thing
    that actually went wrong once: $181F0 indexed sis_chasetextdir and
    the port handed out the pointer from Atari's $242AA instead, so
    editing the chase text changed nothing on screen.

    THE POINTED-AT RECORD IS COMPARED, not the pointer. Ours names our
    own copy and can never equal Atari's, so entry i is checked by
    asking whether the record it reaches says what Atari's entry i
    reaches says.
    """
    syms = elf_symbols(elf)
    vma = rodata_vma(elf)
    if not syms or vma is None:
        print(f"romcells: no symbols in {elf}, skipping the directory check")
        return 0
    rodata = load_rodata(elf)
    if rodata is None:
        print("romcells: no .rodata, skipping the directory check")
        return 0

    by_name = {e[0]: e for e in memmap.CELLS}
    bad = 0
    seen = 0
    for name in sorted(declared_tables()["desctab"]):
        row = by_name.get(name)
        if row is None:
            print(f"romcells: {name} is declared but has no cell, so nothing sites it")
            bad += 1
            continue
        addr, length = row[1], row[2]
        if length % PTR_SIZE:
            print(f"romcells: {name} is {length} bytes, not whole pointers")
            bad += 1
            continue
        if name not in syms:
            print(
                f"romcells: {name} is declared but not in the image, "
                "so nothing checked it"
            )
            bad += 1
            continue
        base = syms[name] - vma
        for i in range(length // PTR_SIZE):
            theirs = ptr_at(img, addr + i * PTR_SIZE)
            ours = ptr_at(rodata, base + i * PTR_SIZE)
            where = f"{name}[{i}] (${addr + i * PTR_SIZE:05X})"
            if theirs is None or ours is None:
                print(f"romcells: {where} is not readable on both sides")
                bad += 1
                continue
            their_rec = desc_fields(img, theirs)
            our_rec = desc_fields(rodata, ours - vma)
            if their_rec is None or our_rec is None:
                print(f"romcells: {where} does not reach a record on both sides")
                bad += 1
                continue
            seen += 1
            bad += check_one_desc(where, their_rec, our_rec, (img, rodata, vma))
    if bad:
        print(f"romcells: {bad} directory problems")
    else:
        print(f"romcells: {seen} directory entries agree with Atari")
    return bad


def check_coverage():
    """That some check walks every converted table.

    THE HOLE THIS CLOSES was not a wrong answer, it was no answer: five
    directories were declared, converted and reached by src/, and
    check_descs skipped each one on `length % DESC_SIZE` without
    printing a word. A table nothing walks is indistinguishable from a
    table that agrees.

    NAME THE EDIT THAT MAKES IT FAIL: add a cell to CONVERTED without
    declaring it in src/textdesc.h, or delete a declaration whose cell
    is still listed there.
    """
    decl = declared_tables()
    walked = set()
    for name in decl["desc"]:
        row = next((e for e in memmap.CELLS if e[0] == name), None)
        # check_descs walks it only if BOTH its gates let it through.
        if row and row[2] % DESC_SIZE == 0 and DESC_LO <= row[1] < DESC_HI:
            walked.add(name)
    walked |= decl["desctab"] | decl["strtab"] | decl["strtab2"]

    bad = 0
    for name in sorted(memmap.CONVERTED):
        if name not in walked:
            print(
                f"romcells: {name} is converted but no check walks it, "
                "so nothing compares our copy with Atari's"
            )
            bad += 1
    if bad:
        print(f"romcells: {bad} converted tables have no check")
    else:
        print(f"romcells: all {len(memmap.CONVERTED)} converted tables are walked")
    return bad


# Where OUR image lives. rom3.ld's MEMORY gives the four socket pairs
# $30000-$4FFFF; everything below that is the motherboard BIOS and
# Atari's own cartridge program, which nothing of ours may be assigned
# into. See rom3.ld.
ROM3_BASE = 0x30000

# ASSIGNMENTS IN rom3.ld THAT POINT INTO ATARI'S IMAGE, with the reason
# each is still there. The project invariant is that every byte ends up
# in C or in a blob we link, and NOTHING references Atari's ROMs, so an
# entry here is debt with a date on it rather than a design.
# EMPTY, AND THAT IS THE POINT. It held sis_level_data until level 1 was
# transcribed: the directory was assigned $2BE00 in rom3.ld, which made
# every level's terrain an Atari read under our own name. The directory
# is a real object now, so the excuse went with the assignment - and the
# check below reports an entry here that no longer matches an
# assignment, which is how this one was noticed.
LD_ATARI_OK = {}


def ld_assignments(path):
    """name -> address, for `sym = 0xNNNN;` lines in a linker script."""
    pat = re.compile(r"^\s*(\w+)\s*=\s*0x([0-9A-Fa-f]+)\s*;")
    out = {}
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            m = pat.match(line)
            if m:
                out[m.group(1)] = int(m.group(2), 16)
    return out


# A CELL THAT HOLDS MORE THAN ONE SCRIPT ON PURPOSE. The rule below is
# that a terminator inside a cell is that cell's last long, and this one
# breaks it with reason: sis_driveanim1's note records that $13068 moves
# between its two halves, the forward sweep ending on $211F2 to restart
# the backward one and the backward ending on $211CE to restart the
# forward. Splitting the cell would hide that they are one mechanism.
# The exemption is per cell, so any OTHER cell with a long past its
# terminator still fails.
ANIM_MULTI_SCRIPT = ("sis_driveanim1",)
# THE MAP SAYS THESE ARE NOT FRAME LISTS, and one of them opens
# with a frame pointer anyway, so the roots below would count it
# as a script. Their longs come in pairs; see their cell notes.
ANIM_NOT_A_SCRIPT = "sis_drawreq_"

ANIM_END = 0xFFFFFFFF
ANIM_FRAME_SIZE = 0x0C
ANIM_LIST_TERM = 0xFFFFFFFF
ANIM_MAX_FRAMES = 512
ANIM_LONG = 4


ANIM_PART_LO = 0x29000
ANIM_PART_HI = 0x29D00
# A group's first byte is its part count, unless it is $FF: then the
# count is at +2 and each part carries its own y as well as its
# attribute, four bytes instead of two ($1A964 against $1A9A2).
# A list entry is one long: the address of a frame.
ANIM_LIST_ENTRY = 4
ANIM_PART_FLAG = 0xFF
ANIM_PART_HEAD = 4
ANIM_AREA_LO = 0x20000
ANIM_AREA_HI = 0x23000


ANIM_PART_HEADER = 4
ANIM_PART_B = 0xFF
ANIM_PART_CELL_A = 2
ANIM_PART_CELL_B = 4


def anim_part_len(img, at):
    """One sprite group's length, the way $1A8D2 decides it.

    Format A opens with the cell count; format B opens with $FF, skips a
    byte and takes the count from +$2. A's cells are two bytes, the
    attribute word the emitter ors the caller's attr into; B's are four,
    an attribute byte and a y offset ahead of that word.
    """
    if img[at] != ANIM_PART_B:
        return ANIM_PART_HEADER + ANIM_PART_CELL_A * img[at]
    return ANIM_PART_HEADER + ANIM_PART_CELL_B * img[at + 2]


STRIP_HEADER = 2
TAIL_HEADER = 4
DRAW_WORD = 2


def check_drawparts(img):
    """Each strip and tail is as long as its own header says.

    THE HEADERS ARE READ THE WAY THE ROM READS THEM, which is the only
    thing this check is really for. A strip's width and span are two
    BYTES ($13490: move.b (A2),D3b then move.b (A5),D4b), and a tail's
    index and count are two WORDS ($13620 doubles the index, $13630
    takes the count). Read a strip's pair as one word and you see $0A06
    for 10 and 6; read a tail's pair as one long and you get the right
    length from the wrong shape, because EVERY INDEX IN THE IMAGE IS
    ZERO. That second mistake is the one that went in first.

    WHAT THIS CHECK CANNOT DO, said plainly. For a strip the two
    readings give different lengths, so the byte pair is pinned here. For
    a tail they give the SAME length while every index is zero, so
    reading the pair as one long passes this check and will keep
    passing. The tail's shape rests on the disassembly at $13620 and
    $13630, not on anything here. What is pinned is that the index is
    zero in every tail the map names, so the day one is not, this fails
    and the arithmetic gets looked at again.
    """
    bad = 0
    n_s = n_t = 0
    for name, a, length, kind, *_ in memmap.CELLS:
        if kind != memmap.ROM:
            continue
        if name.startswith("sis_strip_"):
            want = STRIP_HEADER + DRAW_WORD * img[a] * img[a + 1]
            n_s += 1
        elif name.startswith("sis_tail_"):
            idx = int.from_bytes(img[a : a + 2], "big")
            cnt = int.from_bytes(img[a + 2 : a + 4], "big")
            want = TAIL_HEADER + DRAW_WORD * cnt
            n_t += 1
            if idx != 0:
                print(
                    f"romcells: {name}'s index word is {idx}, not zero. The "
                    f"length arithmetic and the two-word reading both need "
                    f"checking again: see $13620"
                )
                bad += 1
        else:
            continue
        if want != length:
            print(
                f"romcells: {name} is {length} bytes and its own header makes it {want}"
            )
            bad += 1
    if bad == 0:
        print(
            f"romcells: draw parts ok, {n_s} strips and {n_t} tails, each "
            f"as long as its own header says, every tail index zero"
        )
    return bad


def _anim_named_in_src():
    """Every cell name src/ mentions, by symbol or by SIS_<CELL>_ADDR."""
    text = "\n".join(
        f.read_text()
        for f in pathlib.Path(REPO, "src").iterdir()
        if f.suffix in (".c", ".h")
    )
    return set(re.findall(r"\bsis_[a-z0-9_]+\b", text)) | {
        m.lower() for m in re.findall(r"\bSIS_([A-Z0-9_]+)_ADDR\b", text)
    }


def anim_is_frame(img, v):
    """A FRAME IS ITS +$8, a group pointer with the flip bit masked off."""
    if not 0 < v < len(img) - ANIM_FRAME_SIZE:
        return False
    at = int.from_bytes(img[v + 8 : v + 12], "big") & ~1
    return ANIM_PART_LO <= at < ANIM_PART_HI


def anim_roots(img):
    """Where the descent starts: what the SCRIPTS and the C both name.

    A list is reached one of two ways and this collects both. The
    scripts name 19 of them outright, as the long operand of SCR_FRAMES,
    and tools/scriptgen.py already extracts those. The rest are chosen
    in C by mode or by award, so the root is wherever src/ names the
    cell. A frame can be a root on its own too: display_list.c names one
    directly rather than walking a list to it.
    """
    lists = {
        f[1]
        for f in scriptgen.find_frames_cuts(
            scriptgen.decode(
                scriptgen.Image(
                    os.path.join(REPO, "atari-assets", "marble_program.bin")
                )
            )
        )
    }
    named, frames = _anim_named_in_src(), set()
    for name, a, n, kind, *_ in memmap.CELLS:
        if kind != memmap.ROM:
            continue
        sym = memmap.PORTED_ROMDATA.get(name, (name,))[0]
        if anim_is_frame(img, a):
            if name in named or name[4:] in named or sym in named:
                frames.update(range(a, a + n, ANIM_FRAME_SIZE))
        elif n >= ANIM_LIST_ENTRY and n % ANIM_LIST_ENTRY == 0:
            vals = [
                int.from_bytes(img[x : x + ANIM_LIST_ENTRY], "big")
                for x in range(a, a + n, ANIM_LIST_ENTRY)
            ]
            body = [v for v in vals if v != ANIM_LIST_TERM]
            if body and all(anim_is_frame(img, v) for v in body):
                lists.add(a)
    return lists, frames


def walk_anim_graph(img):
    """Descend from the roots: every list, frame and group, with extents.

    THE GRAPH IS CLOSED, SO IT IS WALKED RATHER THAN GUESSED AT. A list
    ends at its terminator, a frame is twelve bytes and its +$8 names a
    group, and a group's own count byte gives its length. Nothing here
    is a range or a signature: each level's extent comes from the level
    above it, which is why this finds what a signature scan cannot and
    why it can say a thing is UNREACHED.

    A terminator that is not at the cell's end means the cell holds
    MORE THAN ONE LIST, and the second is walked as its own root:
    sis_driveanim1 is a forward walk at $211FE and the same frames back
    down at $2121E. Two lists do not terminate at all; they are
    reported, and their extent is the cell's.
    """
    roots, direct = anim_roots(img)
    lists, frames, groups, loose, counted = {}, {}, {}, [], []
    queue, seen = sorted(roots), set()
    while queue:
        a = queue.pop()
        if a in seen:
            continue
        seen.add(a)
        row = anim_cell_of(a)
        if row is None:
            loose.append(f"the list at ${a:05X} is in no cell")
            continue
        name, base, span = row
        pair, stop = name.startswith("sis_drawreq_"), base + span
        at, ents, term = a, [], False
        while at < stop:
            v = int.from_bytes(img[at : at + 4], "big")
            at += 8 if pair else 4
            if v == ANIM_LIST_TERM:
                term = True
                break
            ents.append(v)
        lists[a] = (name, ents, term)
        if term and at < stop and not pair:
            queue.append(at)
        elif not term:
            # A COUNTED ARRAY, NOT A FAULT. sis_awardlong is exactly
            # SIS_AWARD_COUNT entries and sis_anim_aux is 45: the reader
            # knows the length, so there is no terminator to find and
            # the entries fill the cell.
            counted.append(name)
        for v in ents:
            if anim_is_frame(img, v):
                frames.setdefault(v, set()).add(a)
            elif not pair:
                loose.append(f"{name} entry ${v:05X} is not a frame")
    for a in direct:
        frames.setdefault(a, set()).add("src/")
    for a in frames:
        g = int.from_bytes(img[a + 8 : a + 12], "big") & ~1
        cnt = img[g + 2] if img[g] == ANIM_PART_FLAG else img[g]
        groups[g] = (
            ANIM_PART_HEAD + 4 * cnt
            if img[g] == ANIM_PART_FLAG
            else ANIM_PART_HEAD + 2 * cnt
        )
    return lists, frames, groups, loose, counted


def check_animwalk(img):
    """What the descent reaches must be exactly what the map declares.

    NAME THE EDIT: drop the sis_anim_21ef2 cell and the frame at $21EDA
    goes unreached, because that twelve-byte list is the only long in
    the image that names it. Give a group cell a different length and
    the count byte disagrees here. Both were how this was confirmed able
    to fail.
    """
    lists, frames, groups, loose, counted = walk_anim_graph(img)
    bad = list(loose)
    for a, want in sorted(groups.items()):
        row = anim_cell_of(a)
        if row is None:
            bad.append(f"the group at ${a:05X} is in no cell")
        elif row[2] != want:
            bad.append(f"{row[0]} is {row[2]} bytes and its count byte makes it {want}")
    typed = {r[0]: r[1] for r in memmap.ROMDATA}
    for a in sorted(frames):
        row = anim_cell_of(a)
        if row is None:
            bad.append(f"the frame at ${a:05X} is in no cell")
        elif (a - row[1]) % ANIM_FRAME_SIZE:
            bad.append(f"the frame at ${a:05X} is off {row[0]}'s twelve-byte grid")
        elif typed.get(row[0]) != "struct sis_frame":
            # A FRAME CELL TYPED AS BYTES IS EMITTED AS BYTES, so its +$8
            # stays a literal and the group it names is reached by
            # nothing: sis_mini8frames_anim was uint8_t and the linker
            # dropped sis_mobparts_29b9a under it.
            bad.append(
                f"{row[0]} holds the frame at ${a:05X} but is typed "
                f"{typed.get(row[0], 'nothing')}, not struct sis_frame"
            )
    for name, a, n, kind, *_ in memmap.CELLS:
        if kind == memmap.ROM and name.startswith("sis_mobparts_") and a not in groups:
            bad.append(f"{name} is declared but no frame reaches it")
    for msg in bad:
        print(f"romcells: {msg}", file=sys.stderr)
    if not bad:
        print(
            f"romcells: anim walk ok, {len(lists)} lists reaching {len(frames)} "
            f"frames and {len(groups)} groups, every extent the map's; "
            f"{len(counted)} of the lists are counted, not terminated"
        )
    return len(bad)


def check_animparts(img):
    """The sprite groups tile their region, each one a cell.

    WHY TILING IS THE CHECK. A group's length is not in the map and not
    in a header: it is the count byte, read the way the emitter reads
    it. If that reading were wrong the groups would not abut, so walking
    the region group by group and landing exactly on the end is what
    says the reading is right. 218 groups over 3258 bytes, no slack.

    Three of them are pointed at by no frame and tile anyway, which is
    the useful kind of leftover: the walk found them rather than a guess
    about where the data stops.
    """
    bad = 0
    starts = sorted(
        a
        for _n, a, _l, kind, *_ in memmap.CELLS
        for _n2 in [0]
        if kind == memmap.ROM and _n.startswith("sis_mobparts_")
    )
    if not starts:
        print("romcells: no sis_mobparts_ cells, so nothing tiles")
        return 1

    byaddr = {
        a: (name, length)
        for name, a, length, kind, *_ in memmap.CELLS
        if kind == memmap.ROM and name.startswith("sis_mobparts_")
    }
    at = starts[0]
    end = max(a + n for a, (_nm, n) in byaddr.items())
    while at < end:
        want = anim_part_len(img, at)
        if at not in byaddr:
            print(
                f"romcells: the sprite group at ${at:05X} has no cell, so "
                f"the groups do not tile their region"
            )
            bad += 1
            break
        name, have = byaddr[at]
        if have != want:
            print(
                f"romcells: {name} is {have} bytes and its count byte makes "
                f"it {want}, so the groups after it do not tile"
            )
            bad += 1
            break
        at += want

    if bad == 0:
        print(
            f"romcells: sprite groups ok, {len(byaddr)} tiling "
            f"${starts[0]:05X}..${end:05X} with no slack, each length the "
            f"count byte's"
        )
    return bad


def anim_frames_by_signature(img):
    """Every frame in the area, found by what a frame IS.

    A FRAME'S +$8 NAMES A PART LIST, with bit 0 carrying the horizontal
    flip rather than address ($1A91E clears it with bclr.l and tests the
    bit it cleared). That signature is the frame, so this looks for it
    instead of trusting a lower bound.

    It had to. The window this check first used began at $211CE because
    that was the lowest frame the named scripts reached, and eleven
    frames sat below it at $21082 and $21126 reached from tables four
    and eight bytes apart. Nothing reported them, because the check was
    only ever going to look where it had been told to.

    A neighbor twelve away is required so that a lone long that
    happens to name the part region is not read as a frame. A frame a
    list NAMES is kept whatever sits beside it: see anim_frames_named.
    """
    cand = {
        a
        for a in range(ANIM_AREA_LO, ANIM_AREA_HI, 2)
        if ANIM_PART_LO
        <= (int.from_bytes(img[a + 8 : a + 12], "big") & ~1)
        < ANIM_PART_HI
    }
    paired = {
        a
        for a in cand
        if (a + ANIM_FRAME_SIZE) in cand or (a - ANIM_FRAME_SIZE) in cand
    }
    return paired | (cand & anim_frames_named(img))


def anim_frames_named(img):
    """Every frame pointer a carried frame list holds.

    ADJACENCY IS NOT THE ONLY EVIDENCE, and it is not the best. The
    neighbor test keeps a lone long from being read as a frame, and it
    costs the frames that stand alone: $2200A and $2209A are each twelve
    bytes from $22016 and $220A6, which are their OWN lists, so the long
    at the neighbor's +$8 is the $FFFFFFFF terminator and never a part
    pointer. Both are real, both are entry 1 of the list that abuts
    them, and the scan returned neither.

    A LIST IS THE AUTHORITY. These cells are typed `struct sis_frame
    *const` in the map and tools/romdata.py checks every entry against
    the part region before transcribing it, so an address one of them
    holds is a frame on better grounds than what happens to lie twelve
    bytes away.
    """
    rows = {r[0]: r[1] for r in memmap.ROMDATA}
    out = set()
    for cell in memmap.PORTED_ROMDATA:
        if rows.get(cell) != "struct sis_frame *const":
            continue
        at = memmap.addr(cell)
        for a in range(at, at + memmap.length(cell), 4):
            v = int.from_bytes(img[a : a + 4], "big")
            if v != ANIM_LIST_TERM:
                out.add(v)
    return out


def anim_cell_of(addr):
    """The ROM cell holding an address, or None."""
    for name, a, n, kind, *_ in memmap.CELLS:
        if kind == memmap.ROM and a <= addr < a + n:
            return name, a, n
    return None


def anim_walk(img, at):
    """A script's length in longs, terminator included, or None."""
    n = 0
    while n < ANIM_MAX_FRAMES:
        if int.from_bytes(img[at + n * 4 : at + n * 4 + 4], "big") == ANIM_END:
            return n + 1
        n += 1
    return None


def anim_script_roots(img, bysig):
    """Every ROM cell that opens with a frame pointer.

    A FRAME IS WHAT THE SIGNATURE SAYS, not what lands in a
    range. This asked for $211CE..$224CA once, which is how
    sis_anim_210ca went unseen: its frames sit below that.
    """
    roots = set()
    for _name, a, n, kind, *_ in memmap.CELLS:
        if kind != memmap.ROM or n < ANIM_LONG:
            continue
        if _name.startswith(ANIM_NOT_A_SCRIPT):
            continue
        # A MULTIPLE OF FOUR OR IT IS NOT AN ARRAY OF LONGS.
        # sis_spawnrgn3b is fourteen bytes of region indices whose first
        # four happen to read as a frame address, and without this it
        # was walked as a script and ran 512 longs without an end.
        head = int.from_bytes(img[a : a + 4], "big")
        if n % ANIM_LONG == 0 and head in bysig:
            roots.add(a)
    return roots


def anim_walk_scripts(img, roots, bysig):
    """Check each script's terminator and collect the frames it names."""
    bad = 0
    frames = set()
    for at in sorted(roots):
        longs = anim_walk(img, at)
        own = anim_cell_of(at)
        if own is None:
            print(f"romcells: the script at ${at:05X} is in no cell")
            bad += 1
            continue
        here = own[2] // 4
        if longs is not None and longs < here and own[0] not in ANIM_MULTI_SCRIPT:
            print(
                f"romcells: {own[0]}'s terminator is at +{(longs - 1) * 4} "
                f"and the cell runs {own[2]} bytes, so {here - longs} longs "
                f"sit past the end of the script"
            )
            bad += 1
        for i in range(min(longs or here, here)):
            v = int.from_bytes(img[at + i * 4 : at + i * 4 + 4], "big")
            if v in bysig:
                frames.add(v)
    return bad, frames


def anim_check_frames(frames):
    """Each frame is in a cell and on that cell's twelve-byte grid."""
    bad = 0
    for f in sorted(frames):
        own = anim_cell_of(f)
        if own is None:
            print(f"romcells: the frame at ${f:05X} is in no cell")
            bad += 1
        elif (f - own[1]) % ANIM_FRAME_SIZE != 0:
            print(
                f"romcells: the frame at ${f:05X} is {f - own[1]} into "
                f"{own[0]}, which is not a multiple of twelve"
            )
            bad += 1
    return bad


def check_animgraph(img):
    """Every animation frame a script names has a cell, on its grid.

    WHAT MAKES THE CELLS IN THIS AREA FALSIFIABLE. The frames a script
    points INTO had no cells at all until this check went in, 2220
    bytes that no count had ever included, and nothing would have said
    so: no code reads those cells yet, so the overlap check was the
    only thing they had to satisfy.

    NOT EVERY SCRIPT ENDS IN $FFFFFFFF, which this check learned by
    contradicting itself. $26070 tests that long, so the scripts a
    record's +$5A cursor walks do end there and their cells are the
    terminator's length exactly. The +$62 auxiliary cursor is gated by
    +$67 instead and just advances, so sis_anim_aux's cell holds no
    terminator at all and claiming one for it was wrong. The rule kept
    here is therefore the narrow one: where a terminator falls inside a
    cell it must be that cell's LAST long, which a cell one long short
    or one long long both break.
    """
    bysig = anim_frames_by_signature(img)
    roots = anim_script_roots(img, bysig)
    bad, frames = anim_walk_scripts(img, roots, bysig)

    # AND EVERY FRAME THE SIGNATURE FINDS, not only the ones a named
    # script reached: a frame block whose scripts are all still unnamed
    # is invisible to the walk above and not to this.
    bad += anim_check_frames(frames | bysig)

    if bad == 0:
        print(
            f"romcells: anim graph ok, {len(roots)} scripts naming "
            f"{len(frames)} frames and {len(bysig)} found by signature, "
            f"every one in a cell and on its block's twelve-byte grid"
        )
    return bad


def check_ld_atari(path):
    """No linker assignment may hand our name to Atari's address.

    THIS IS THE MECHANISM THAT HID A WHOLE TABLE. rom3.ld carried
    `sis_tile_pens = 0x2BE18` on the line after the level directory's
    assignment, with no comment of its own. src/level.h declared
    `extern uint8_t sis_tile_pens[202];`, nothing defined it, and the
    assignment resolved it, so the link succeeded and all 202 bytes were
    read out of the cartridge every frame. Neither the compiler, nor the
    linker, nor romcells' own table had anything to say about it.

    build/memmap.ld cannot do this - its ROM cells are atari_-prefixed,
    so they will not satisfy a sis_ extern - which is exactly why the
    hand-written script is where to look.
    """
    bad = 0
    for name, addr in sorted(ld_assignments(path).items()):
        if addr >= ROM3_BASE or name in LD_ATARI_OK:
            continue
        print(
            f"romcells: {os.path.basename(path)} assigns {name} = "
            f"0x{addr:05X}, inside Atari's image. Our code would read "
            f"Atari's bytes under our own name. Define the data in C, or "
            f"record the reason in LD_ATARI_OK."
        )
        bad += 1
    stale = sorted(set(LD_ATARI_OK) - set(ld_assignments(path)))
    for name in stale:
        print(f"romcells: LD_ATARI_OK excuses {name}, which {path} no longer assigns")
        bad += 1
    return bad


def check_rom_externs(elf):
    """Every sis_* extern naming a ROM cell must be a DEFINED object.

    scan_declared() greps for `extern` and cannot tell a declaration from
    a definition, so a cell with no storage anywhere reads as 'declared
    in C' forever. elf_objects asks the linked image for a SIZE instead,
    which is the question the grep cannot put.
    """
    objs = elf_objects(elf)
    if objs is None:
        print(f"romcells: cannot read {elf}, so the extern check did not run")
        return 1
    rom = {n: (a, ln) for n, a, ln, k, *_ in memmap.CELLS if k == memmap.ROM}
    bad = 0
    for name in sorted(scan_declared()):
        if name not in rom or name in objs:
            continue
        addr, length = rom[name]
        carrier = memmap.PORTED_ROMDATA.get(name)
        if carrier and carrier[0] in objs:
            continue
        print(
            f"romcells: src/ declares {name} and nothing defines it, so "
            f"the linker resolves it to ${addr:05X} and all {length} "
            f"bytes are read out of Atari's ROM"
        )
        bad += 1
    return bad


def check_recovered_sites(elf):
    """A cell we carry must not ALSO be reached by its _ADDR macro.

    The third route, and the one the chase text took: the descriptors
    were declared, nothing read them, and src/speed.c went on pulling a
    pointer out of $242AA + sound * 4, so editing the string changed
    nothing on screen. REF_RE already excludes an assert and a comment -
    a line naming the macro to CHECK the address is not a read through
    it - so a site reaching one of these is a genuine relapse.

    The default table has counted these as 'carried AND still read raw'
    for a while. Counting is not failing, which is the whole lesson.
    """
    objs = elf_objects(elf)
    if objs is None:
        print(f"romcells: cannot read {elf}, so the site check did not run")
        return 1
    declared = scan_declared()
    refs = scan_refs()
    bad = 0
    for name, _addr, length, kind, *_ in memmap.CELLS:
        if kind != memmap.ROM or name.startswith(SKIP_PREFIXES):
            continue
        carrier = memmap.PORTED_ROMDATA.get(name)
        ours = carrier[0] if carrier else name
        if ours not in objs and name not in declared:
            continue
        for path, lineno, off in sorted(refs.get(cell_macro(name), [])):
            where = f" + 0x{off:X}" if off is not None else ""
            print(
                f"romcells: {path}:{lineno} reaches {cell_macro(name)}"
                f"{where}, but {ours} already carries those {length} "
                f"bytes. Read the declaration."
            )
            bad += 1
    return bad


def check_carried_extent(elf):
    """A cell we claim to carry must be IN the image, at its full extent.

    THE FOURTH ROUTE, AND THE ONE A GREEN SUITE CANNOT SEE. The other
    three ask what a NAME resolves to. This asks what the image
    CONTAINS, which is a different question: ROM3 links with
    -fdata-sections and --gc-sections, so an array nothing reads is
    dropped from the image without a word, and every check that only
    reads source still passes. "Our image carries X" was about intent
    rather than a build once before, and dropping the extent linked
    EXIT 0.

    THE SIZE IS CHECKED, NOT JUST THE SYMBOL, because a short array is
    the same failure wearing a name: the cell says how many bytes were
    recovered, and anything less means some of them are still only in
    Atari's ROM. All 70 agreed exactly the first time this ran, so it
    starts clean and is about the next one.
    """
    objs = elf_objects(elf)
    if objs is None:
        print(f"romcells: cannot read {elf}, so the extent check did not run")
        return 1
    bad = 0
    for cell, carrier in sorted(memmap.PORTED_ROMDATA.items()):
        arr = carrier[0] if isinstance(carrier, tuple) else carrier
        want = memmap.length(cell)
        got = objs.get(arr)
        if got is None:
            print(
                f"romcells: {cell} says it is carried by {arr}, and {arr} is "
                f"not in {os.path.basename(elf)}: the linker dropped it, so "
                f"all {want} bytes are still only in Atari's ROM"
            )
            bad += 1
        elif got != want:
            print(
                f"romcells: {arr} carries {cell}'s {want} bytes but is "
                f"{got} bytes in {os.path.basename(elf)}, so "
                f"{want - got} of them are not in our image"
            )
            bad += 1
    if not bad:
        print(
            f"romcells: all {len(memmap.PORTED_ROMDATA)} carried cells are in "
            f"{os.path.basename(elf)} at their full extent"
        )
    return bad


def check_invariants(elf):
    """NOTHING references Atari's ROMs: the four routes that can break it.

    Three ask what a NAME resolves to; check_carried_extent asks what
    the IMAGE contains, which no amount of reading source can answer.
    """
    bad = check_rom_externs(elf)
    bad += check_recovered_sites(elf)
    bad += check_carried_extent(elf)
    bad += check_ld_atari(os.path.join(REPO, "rom3.ld"))
    if bad:
        print(f"romcells: {bad} invariant problem(s)")
    else:
        print(
            "romcells: no sis_ name resolves into Atari's image "
            f"({len(LD_ATARI_OK)} assignment(s) excused with a reason)"
        )
    return bad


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
    ap.add_argument(
        "--desc",
        action="store_true",
        help="check every descriptor we declare against Atari's bytes",
    )
    ap.add_argument(
        "--invariants",
        action="store_true",
        help="check that no sis_ name resolves into Atari's image",
    )
    args = ap.parse_args()

    if args.invariants:
        sys.exit(1 if check_invariants(args.elf) else 0)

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

    if args.desc:
        # EVERY FACE OF THE SAME DATA, and one exit for the set: a
        # record carries its position in its fields, a string table
        # carries it in the call, and a directory carries neither and
        # only says which record. Running one of them would leave the
        # others' tables checked by nothing, which is what check_coverage
        # is here to keep saying out loud.
        sys.exit(
            1
            if check_descs(img, args.elf)
            + check_desctabs(img, args.elf)
            + check_strtabs(img, args.elf)
            + check_coverage()
            + check_animgraph(img)
            + check_animwalk(img)
            + check_animparts(img)
            + check_drawparts(img)
            else 0
        )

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
