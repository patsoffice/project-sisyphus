#!/usr/bin/env python3
"""Map each ported C function to the ROM routine it reimplements.

tools/coverage.py answers "is $XXXXX ported" by looking for the
address anywhere in the sources, which is right for coverage and
useless for tracing: it never records WHICH C function carries the
tag. Roughly half our ports are role-named - sis_hitbox, sis_orient,
sis_lvltable - so the name cannot supply the address either.

tests/phosphor/ab_calls.rhai needs that association: our ports are
symbols at OUR link addresses and the ROM's are FUN_ tags at its own,
so without a map a PC on one machine says nothing about the other.

WHERE THE ADDRESS IS WRITTEN DOWN, in the four shapes this codebase
actually uses:

  - the doc block directly above a declaration or definition;
  - the doc block above the port's CONTEXT STRUCT, which is the
    dominant idiom here - the function is declared after the struct's
    closing brace, out of the block's reach, and the two share a name;
  - a tag in the FILE header, for a file that is one routine;
  - the `sis_<hex>` name itself, which beats any of the above.

THREE SELF-CHECKS, because every one of these is a heuristic:

  - a mapped address must be a real entry in rom_functions.txt;
  - one ROM routine gets one C function;
  - a port named for its own address must agree with its own doc tag.

The last is the strong one - it covers about half the map and a
disagreement means a block was attributed to the wrong declaration.
--check fails the build on one.

Usage:
    python3 tools/callmap.py [--check] [--gaps] [--json PATH]
                             [--rhai PATH] [--why FUNC]
"""

import argparse
import glob
import json
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(REPO, "src")
ROM_FUNCTIONS = os.path.join(REPO, "tools", "rom_functions.txt")
CART_BASE = 0x10000
CART_TOP = 0x30000

# A top-level definition: an identifier-and-paren line starting hard
# against column 0, not a label, not a call, not a continuation.
DEF_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_ \t\*]*?([A-Za-z_][A-Za-z0-9_]*)\s*\(")
STRUCT_RE = re.compile(r"^struct\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{")
ADDR_RE = re.compile(r"FUN_00([0-9A-Fa-f]{6})|\$([0-9A-Fa-f]{4,8})\b")
# sis_1a9cc: the port named for its own entry. A SUFFIXED name -
# sis_1101e_s1, sis_11452_clear - names its PARENT and carries its own
# distinct entry, so it is not a cross-check candidate.
SELF_RE = re.compile(r"^sis_([0-9a-f]{4,5})$")
SKIP_STARTS = ("/*", " ", "\t", "}", "#", "*")


def cited(block):
    """Every cartridge routine a comment block names, primary first.

    An 8-digit FUN_ tag wins wherever it appears: it is the explicit
    subject marker, and a block that carries one often cites a caller
    or callee in prose first - sis_158f6's names $121B8 two lines
    above its own FUN_000158f6. Only with no FUN_ tag does the first
    `$` citation stand in.

    ALL the FUN_ tags, not just the first: one C function can answer
    for several ROM entries. $1216A and $1B5A6 are the same routine
    assembled twice and share a port. The first is the primary and
    the rest are aliases onto it - but see the caller, because a
    multi-tag block can equally be describing a family.
    """
    dollar = None
    funs = []
    for line in block:
        for m in ADDR_RE.finditer(line):
            v = int(m.group(1) or m.group(2), 16)
            if not CART_BASE <= v < CART_TOP:
                continue
            if m.group(1) is not None:
                if v not in funs:
                    funs.append(v)
            elif dollar is None:
                dollar = v
    if funs:
        return funs
    return [dollar] if dollar is not None else []


def block_above(lines, i):
    """The comment block directly above line i, or None.

    The block usually ends with `text */` rather than a bare `*/`, so
    the test is on the line's tail and not on the whole line.
    """
    j = i - 1
    while j >= 0 and not lines[j].strip():
        j -= 1
    if j < 0 or not lines[j].rstrip().endswith("*/"):
        return None
    end = j
    while j >= 0 and not lines[j].lstrip().startswith("/*"):
        j -= 1
    if j < 0:
        return None
    return lines[j : end + 1]


def file_header(lines):
    """(func, addrs) from a tagged file header, or None.

    delay.c's header carries FUN_00028db8 and sis_delay is three
    lines further down, past the includes and far out of any block's
    reach. LAST RESORT - see scan().
    """
    if not lines or not lines[0].lstrip().startswith("/*"):
        return None
    end = 0
    while end < len(lines) and not lines[end].rstrip().endswith("*/"):
        end += 1
    if end >= len(lines):
        return None
    addrs = cited(lines[: end + 1])
    if not addrs:
        return None
    for line in lines[end + 1 :]:
        m = DEF_RE.match(line)
        if m and not line.startswith(SKIP_STARTS):
            return (m.group(1), addrs)
    return None


def subject(line):
    """The name a top-level line declares, or None.

    A definition OR a declaration: most ports carry their doc comment
    above the PROTOTYPE in the header, so rejecting `;` lines would
    drop most of the map. Structs count, since a port's block sits
    above its context struct and they share a name.
    """
    if line.startswith(SKIP_STARTS):
        return None
    m = DEF_RE.match(line) if "(" in line else STRUCT_RE.match(line)
    if not m or not line.rstrip().endswith(("{", ")", ",", ";")):
        return None
    # `__attribute__((section(...)))` alone on a line parses as a
    # definition called _attribute__ and would hold the tag meant for
    # the function below. No port starts with an underscore.
    if m.group(1).startswith("_"):
        return None
    return m.group(1)


def scan(path, named=None):
    """[(func, [addr, ...])] for one file, primary address first.

    `named` collects EVERY name seen, tagged or not: a port called
    sis_28788 is mapped by its name whether or not a block sits above
    it, and relying on the tag alone lost it to bios_nargs_for, whose
    comment only mentions the address.

    The file-header pair is appended LAST so a function with a doc
    block of its own wins: a header describes the whole file and
    often cites several routines. tile.h's cites $2FFB8 and would
    otherwise claim sis_decode_tile, whose own block names
    FUN_0001A668.
    """
    with open(path, encoding="utf-8") as fh:
        lines = fh.read().splitlines()
    # A standalone `__attribute__((section(...)))` sits BETWEEN a doc
    # comment and the function it decorates, breaking the comment out
    # of reach. Dropping those closes the gap back up; only relative
    # positions matter below.
    lines = [n for n in lines if not n.lstrip().startswith("__attribute__")]

    out = []
    for i, line in enumerate(lines):
        name = subject(line)
        if name is None:
            continue
        if named is not None:
            named.add(name)
        block = block_above(lines, i)
        if block is None:
            continue
        addrs = cited(block)
        if addrs:
            out.append((name, addrs))

    head = file_header(lines)
    return out + ([head] if head else [])


def load_inventory():
    """{address: name} from the persisted Ghidra function list."""
    inventory = {}
    with open(ROM_FUNCTIONS, encoding="utf-8") as fh:
        for line in fh:
            addr, _, name = line.strip().partition(" ")
            if addr:
                inventory[int(addr, 16)] = name
    return inventory


def collect(named):
    """Scan src/, headers first: a prototype's block is the port's."""
    pairs = []
    for ext in (".h", ".c"):
        for name in sorted(os.listdir(SRC)):
            if name.endswith(ext):
                pairs.extend(scan(os.path.join(SRC, name), named))
    return pairs


def by_name(pairs, inventory, named):
    """Fold the scanned pairs into {func: addr} plus the aliases.

    Where a function is named for its entry the NAME wins: a doc tag
    can go stale against a rename, and sis_1a236's says $10FCE. This
    runs over every name, not just the tagged ones, so an untagged
    sis_28788 is still mapped.
    """
    mapping = {}
    extra = {}
    for func, addrs in pairs:
        mapping.setdefault(func, addrs[0])
        for alias in addrs[1:]:
            # Keyed by ADDRESS, not by name: the name may lose the
            # dedupe below to another name for the same routine, and
            # the alias relation holds between the ROM entries
            # whichever of our names survives to carry them.
            extra.setdefault(alias, addrs[0])

    selfnamed = set()
    for func in sorted(named):
        m = SELF_RE.match(func)
        if not m:
            continue
        want = int(m.group(1), 16)
        if want not in inventory and (0x10000 | want) in inventory:
            want = 0x10000 | want  # sis_bc88 is $1BC88
        if want in inventory:
            mapping[func] = want
            selfnamed.add(func)
    return mapping, extra, selfnamed


def crosscheck(mapping):
    """(agree, [(func, tagged, named)]) over the self-named ports."""
    agree = 0
    bad = []
    for func, addr in sorted(mapping.items()):
        m = SELF_RE.match(func)
        if not m:
            continue
        # sis_bc88 is $1BC88: a name may carry only the low digits.
        want = int(m.group(1), 16)
        if want == addr or f"{addr:05X}".endswith(m.group(1).upper()):
            agree += 1
        else:
            bad.append((func, addr, want))
    return agree, bad


def dedupe(mapping, extra, inventory, selfnamed):
    """Drop strays and second names; return (mapping, extra, stats)."""
    stray = sorted((f, a) for f, a in mapping.items() if a not in inventory)
    for func, _ in stray:
        del mapping[func]

    # One ROM routine, one function. Two names can carry the same
    # address - bios_nargs_for's comment mentions $28788 and
    # sis_28788 IS it - and leaving both plants two breakpoints for
    # one routine, so a caller's hit reads as the callee's.
    best = {}
    for func, addr in sorted(mapping.items()):
        if addr not in best or (func in selfnamed and best[addr] not in selfnamed):
            best[addr] = func
    shared = len(mapping) - len(best)
    mapping = {func: addr for addr, func in best.items()}

    # An address with a port of its own is never an alias. The three
    # bank switchers share one doc comment and are three ROUTINES -
    # machine.h describes each separately - so taking every tag in
    # that block as an alias merged them, and a hit at $2FFB8 was
    # reported as $2FF28. A multi-tag block can describe a FAMILY as
    # easily as it can declare one function answering for several
    # entries, and only the absence of a port of its own tells them
    # apart without reading the prose.
    primary = set(mapping.values())
    extra = {a: p for a, p in extra.items() if a not in primary and p in primary}
    return mapping, extra, stray, shared


def report_gaps(mapping, extra, inventory):
    """Name every cartridge entry no C function is attributed to.

    "Unmapped" is a hole in this attribution, not a property of the
    ROM, so each is printed with whether the sources cite the address
    at all: a cited address IS ported and the hole is ours, while an
    uncited one is a genuine port gap.
    """
    text = {}
    for path in glob.glob(os.path.join(SRC, "*.[ch]")):
        with open(path, encoding="utf-8") as fh:
            text[os.path.basename(path)] = fh.read()

    have = set(mapping.values()) | set(extra)
    holes = 0
    for addr in sorted(a for a in inventory if a >= CART_BASE):
        if addr in have:
            continue
        holes += 1
        tag = f"{addr:05X}"
        where = [
            f
            for f, t in sorted(text.items())
            if f"${tag}" in t.upper() or f"FUN_000{tag}" in t.upper()
        ]
        note = ("cited in " + ", ".join(where[:3])) if where else "NOT CITED"
        print(f"callmap: gap ${tag} {inventory[addr]:<22} {note}")
    print(f"callmap: {holes} cartridge entries unattributed")


def emit_rhai(path, mapping, extra):
    """Write the map as a Rhai source file ab_calls.rhai imports."""
    rows = ",\n ".join(
        f'["{func}", 0x{addr:05x}]' for func, addr in sorted(mapping.items())
    )
    alias = ",\n ".join(f"[0x{a:05x}, 0x{p:05x}]" for a, p in sorted(extra.items()))
    with open(path, "w", encoding="utf-8") as fh:
        # Functions, not consts: a top-level Rhai const is invisible
        # inside fn bodies.
        fh.write(
            "// Generated by tools/callmap.py. Each row pairs one of our\n"
            "// ported C functions with the ROM routine it reimplements,\n"
            "// so a PC on either machine reduces to the same key.\n"
            f"fn callmap() {{ [\n {rows}\n] }}\n\n"
            "// ROM entries that share a port with another entry: the\n"
            "// ROM assembles the same routine twice, or one of our\n"
            "// functions answers for a chain. Each maps onto the\n"
            "// primary so both sides canonicalise alike.\n"
            f"fn aliases() {{ [\n {alias}\n] }}\n"
        )
    print(f"callmap: wrote {path}")


def parse_args():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--check",
        action="store_true",
        help="fail if a tag disagrees with its function name",
    )
    ap.add_argument("--json", help="write the map as JSON")
    ap.add_argument("--rhai", help="write the map as a Rhai source file")
    ap.add_argument(
        "--why", metavar="FUNC", help="show every address candidate found for FUNC"
    )
    ap.add_argument(
        "--gaps",
        action="store_true",
        help="list cartridge entries with no C function mapped",
    )
    return ap.parse_args()


def main():
    args = parse_args()
    named = set()
    pairs = collect(named)

    if args.why:
        hits = [p for p in pairs if p[0] == args.why]
        print(f"callmap: {len(hits)} candidate(s) for {args.why}")
        for _, addrs in hits:
            print("callmap:   " + ", ".join(f"${a:05X}" for a in addrs))

    inventory = load_inventory()
    mapping, extra, selfnamed = by_name(pairs, inventory, named)
    mapping, extra, stray, shared = dedupe(mapping, extra, inventory, selfnamed)

    print(
        f"callmap: {len(mapping)} ported functions tagged, "
        f"{len(set(mapping.values()))} distinct ROM addresses, "
        f"{len(extra)} shared entries"
    )
    print(f"callmap: {shared} dropped - a second name for the same routine")
    print(
        f"callmap: {len(stray)} dropped - the tagged address is not a "
        f"ROM function entry"
    )
    for func, addr in stray[:12]:
        print(f"callmap:   {func} -> ${addr:05X} (not an entry)")

    agree, bad = crosscheck(mapping)
    print(f"callmap: self-named cross-check {agree} agree, {len(bad)} differ")
    for func, addr, want in bad:
        print(f"callmap:   {func} tagged ${addr:05X}, name says ${want:05X}")

    if args.json:
        with open(args.json, "w", encoding="utf-8") as fh:
            json.dump({k: f"{v:05X}" for k, v in sorted(mapping.items())}, fh, indent=1)
        print(f"callmap: wrote {args.json}")
    if args.gaps:
        report_gaps(mapping, extra, inventory)
    if args.rhai:
        emit_rhai(args.rhai, mapping, extra)

    if args.check and bad:
        print(
            "callmap: FAIL: a doc tag disagrees with its function name",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
