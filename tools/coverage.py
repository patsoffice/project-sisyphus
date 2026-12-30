#!/usr/bin/env python3
"""ROM port coverage: ported share and ROM-verified share.

Reads tools/rom_functions.txt (one `ADDR NAME` per line, from the
Ghidra function list) and cross-references two sets:

Both percentages are over the 221 CARTRIDGE functions at or above
$10000. The 119 motherboard BIOS routines below it are in the
inventory and eleven are modelled in src/bios.c, but they are
neither numerator nor denominator - see the head of src/bios.h.

- Ported: routines the C sources cite as their subject. The
  convention is an 8-digit FUN_ tag in the port's own doc
  comment; a few older ports use a short $ tag in the same
  lead position instead, which counts too. Mid-comment
  mentions (callers, tables, data) do not count.
- ROM-verified: routines a differential actually calls, seen
  either as set_reg pc targets or as the entry argument of a
  mach.rhai plant() in tests/phosphor/diff_*.rhai, plus the
  routines named by differential and oracle filenames.

  The plant form matters: almost every script calls routines
  through that helper rather than setting pc itself, so counting
  only set_reg missed every entry a script planted beyond the one
  its filename named.

Unit-tested only is the difference. The report is advisory and
never fails on a number.

IT FAILS ON TWO THINGS, and `make audit` runs both alone through
--ports-only:

- a routine two functions name as their subject, which means it
  is ported twice. The numbers above cannot show this defect -
  they count a routine once however many ports it has - and
  $1B12A had two for months because of it.
- an exported function whose subject is nowhere written, which
  is the hole that hid the first one: sis_extents carried no tag
  at all, so nothing counted it and nothing collided with it.
  A RATCHET - the 40 unclassified exports of 2026-12-15 are
  grandfathered in UNTAGGED_OK and a new one fails.

Usage:
    python3 tools/coverage.py [--redump] [--ports-only]

--redump refreshes tools/rom_functions.txt through headless
Ghidra (analyzeHeadless plus a JVM) and reports inventory
drift for review.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

from romtools import (
    CART_BASE,
    REPO,
    ROM_FUNCTIONS,
    ROM_IMAGE,
    load_inventory,
)

GHIDRA_SCRIPTS = os.path.join(REPO, "tools", "ghidra")
LANGUAGE = "68000:BE:32:CPU32"

FUN_RE = re.compile(r"FUN_00([0-9A-Fa-f]{6})")
LEAD_RE = re.compile(r"/\*+\s*(?:Sisyphus |One )?\$([0-9A-Fa-f]{4,8})\b")
PC_RE = re.compile(r'set_reg\(\s*\d+\s*,\s*"pc"\s*,\s*0[xX]([0-9A-Fa-f]+)\s*\)')
# plant(m, sp, entry, label, bound, args) from tests/phosphor/mach.rhai.
PLANT_RE = re.compile(
    r"plant\(\s*\w+\s*,\s*0[xX][0-9A-Fa-f]+\s*,\s*0[xX]([0-9A-Fa-f]+)"
)
FILENAME_RE = re.compile(r"(?:^|_)([0-9a-zA-Z]{1,8})\.[^.]+$")
DUMP_RE = re.compile(r"\bFUNC ([0-9A-Fa-f]+) (\S+)")
# CART_BASE is romtools' now. Below it is motherboard BIOS, which the
# port models but does not count; this file's percentages are taken over
# the cartridge functions at or above it, so the constant decides a
# published number here rather than merely bounding a scan.
#
# load_inventory is romtools' too, and this file's copy was the strict
# one the shared version took: it is re-exported above rather than
# redefined, because four tools import `coverage.load_inventory` by
# that name.


def ported_in_text(text, inventory):
    """Routines the text declares as its subject."""
    found = set()
    for match in FUN_RE.finditer(text):
        addr = int(match.group(1), 16)
        if addr in inventory:
            found.add(addr)
    for match in LEAD_RE.finditer(text):
        addr = int(match.group(1), 16)
        if addr in inventory:
            found.add(addr)
    return found


def collect_ported(inventory):
    """Routines the C sources port, plus test-file subjects."""
    found = set()
    for dirpath, _dirnames, filenames in os.walk(os.path.join(REPO, "src")):
        for name in sorted(filenames):
            if not (name.endswith(".c") or name.endswith(".h")):
                continue
            with open(os.path.join(dirpath, name), encoding="utf-8") as handle:
                found |= ported_in_text(handle.read(), inventory)
    test_dir = os.path.join(REPO, "tests")
    for name in sorted(os.listdir(test_dir)):
        if not (name.startswith("test_") and name.endswith(".c")):
            continue
        with open(os.path.join(test_dir, name), encoding="utf-8") as handle:
            head = []
            for line in handle:
                if line.startswith("#include"):
                    break
                head.append(line)
        found |= ported_in_text("".join(head), inventory)
    return found


# THE SUBJECT TAG, which is the parenthesised form. A comment mentions
# other routines freely - callers, siblings, the table it reads - so a
# bare FUN_ tag anywhere proves nothing. `(FUN_000193d8)` is how a port
# names the routine it IS, and the claimant is the first
# sis_/bios_/board_ function after the comment.
SUBJECT_RE = re.compile(r"\(FUN_00([0-9A-Fa-f]{6})\)")
CLAIMANT_RE = re.compile(r"\b((?:sis|bios|board)_[a-z0-9_]+)\s*\(")
COMMENT_RE = re.compile(r"/\*.*?\*/", re.S)
# How many functions may name one routine as their subject.
ONE_PORT = 1

# Routines two functions name on purpose, with the reason. A split is
# not a duplicate: one routine can be ported as an inner loop and the
# wrapper around it, and both are honestly its subject.
SHARED_OK = {
    # $16F6C STOOD HERE WITH THE SAME REASON $26B66 GIVES, and it was
    # not true. sis_paint_rows was not an inner loop sis_16f6c called -
    # tile.h's own description of it said sis_16f6c "writes the loop
    # out again" - and nothing in src/ called it at all. A second port
    # of one routine, with this entry telling the duplicate check not
    # to count it. Both are retired; see src/tile.c.
    #
    # AN ENTRY HERE HAS TO BE CHECKED AGAINST THE CALL GRAPH. $26B66's
    # below says "sis_qpush is the push five other call sites share",
    # which is a claim about callers and is verifiable by grep. "The
    # wrapper around it" was the same kind of claim and was false.
    0x26B66: (
        {"sis_26b66", "sis_qpush"},
        "a deliberate split: sis_qpush is the push five other call "
        "sites share, and cannot be specialized because the board "
        "wires two different queues through it; sis_26b66 carries "
        "$26B66's own cursor and cap the way the ROM does, which is "
        "what lets rom3_26b66 be a tail jump",
    ),
}


def claims_in_text(text, inventory, where, claims):
    """Record which function each doc comment claims as its subject.

    ONE ROUTINE, ONE PORT. The same subject tag under two different
    function names means the routine is ported twice, which is how
    $1B12A came to have sis_extents and sis_hitbox, each right where
    the other was wrong. A declaration in a header and its definition
    in the .c file name the SAME function, so they collapse rather
    than collide.

    THIS WOULD NOT HAVE CAUGHT $1B12A, and the reason is worth having
    in writing: sis_extents carried no tag at all, in neither its .c
    nor its .h, so the routine was attributed to sis_hitbox alone and
    there was nothing to collide with. An untagged port is invisible
    to every count here. The check earns its place against the NEXT
    one - it found $193D8 the first time it ran - but the habit that
    makes it work is tagging the port, not running the tool.
    """
    for match in COMMENT_RE.finditer(text):
        tags = {int(t.group(1), 16) for t in SUBJECT_RE.finditer(match.group())}
        tags &= set(inventory)
        if not tags:
            continue
        after = CLAIMANT_RE.search(text, match.end())
        if after is None:
            continue
        name = after.group(1)
        for addr in tags:
            claims.setdefault(addr, {}).setdefault(name, set()).add(where)


# A non-static definition of an exported name at column 0, and the
# names that carry their subject in the identifier.
EXPORT_RE = re.compile(
    r"(?m)^(?!static)[A-Za-z_][\w \t\*]*?\b"
    r"((?:sis|bios|board)_[a-z0-9_]+)\s*\("
)
NAMED_RE = re.compile(r"^sis_([0-9a-f]{4,6})$")

# EXPORTS THAT ARE NOT A PORT OF ONE ROUTINE, as of 2026-12-15. A
# RATCHET, not an endorsement: the check fails on a NEW untagged
# export rather than on these, because 40 at once is not a thing to
# resolve in one go and a growing list is the thing worth stopping.
#
# Most are honestly not single-routine ports - board entry points,
# the sysctl primitives, the olist helpers, the round orchestration -
# and the honest end state is a tag for those that are and a note for
# those that are not. TWO ARE KNOWN SUSPECTS: sis_table_lookup is
# $1C61E's algorithm under a second name, with sis_1c61e the first,
# and sis_overlap compares extents the way the tagged sis_boxover
# does. Both are the shape the last two duplicates had.
#
# FIVE ENTRIES CAME OFF THIS LIST ON 2026-12-21 BY BEING DELETED, and
# they are the clearest argument yet that the ratchet is a liability.
# sis_scroll, sis_publish, sis_quantize, sis_walk and sis_ground were
# second ports of $1B9CC, $1BAB2, $1BB50, $1CABA and $1CC62, every one
# of which was already ported AND SUBSTITUTED under another name. The
# duplicate check could not see any of the five: it compares TAGS, and
# sitting here is what let these claim no address at all. That is the
# same hole sis_1281c, sis_hitbox, sis_25b40 and sis_height fell into.
# Anything still listed below may be hiding the same way.
#
# THREE MORE CAME OFF ON 2026-12-22, and none of them was hiding: the
# tool had been asking for all three for a while and nobody read the
# line. sis_bc88 and sis_cd00 carry (FUN_0001bc88) and (FUN_0001cd00)
# in collide.h, so they have claimed their addresses the whole time -
# a name that resolves to $BC88 rather than $1BC88 is why they ever
# looked untagged. sis_randb was DELETED, as a second port of $13A98;
# see the note standing where it was in collide.c. A stale entry here
# is not harmless: it is a name the duplicate check agrees to ignore.
#
# TWENTY-THREE MORE CAME OFF when the ports moved to old-ports/, which
# is the largest this list has ever shrunk and the clearest evidence
# for what it was. What remains is SIX, every one of them in sysctl.c:
# the watchdog, the halt, the two interrupt masks, the stack mark and
# the deadman. Those are hardware control rather than ports of a ROM
# routine, so there is no address for them to claim and they are the
# only honest kind of entry here.
#
# Everything else that sat here was a PORT with no tag, which is
# exactly the thing the duplicate check cannot see. That the list fell
# from 29 to 6 the moment the ports left says the other 23 were not
# exceptions to the rule, they were the rule going unenforced.
#
# So treat an addition here as a bug report. A port belongs in the
# count with a (FUN_000xxxxx) tag or a name that is its address; the
# only thing that belongs below is code the ROM has no routine for.
UNTAGGED_OK = {
    # $2FF40'S FOUR SELECTORS, which sis_bank_write_at is tagged for.
    # They are not four ports: they are one routine's four reachable
    # index values, each a proven alternate-select FRAGMENT in
    # src/slapswitch.S, and tagging any of them would make the duplicate
    # check report one routine with five ports. They carry no C body to
    # tag either - the declarations here are of assembly the linker
    # places at a fixed org, and what binds them to $2FF40 is the
    # dispatch in sis_bank_write_at plus diff_2ff28's J6, which asserts
    # each selects $87A48 + N * 2.
    "sis_slap_sel0",
    "sis_slap_sel1",
    "sis_slap_sel2",
    "sis_slap_sel3",
    # THE TWO HALVES OF $117B2, which sis_main_loop is tagged for. The
    # routine never returns, so a fixture can enter it but never leave
    # it: the prologue and one pass of the body are separate functions
    # so that both can be entered, and tagging either would make the
    # duplicate check report one routine with two ports.
    "sis_main_boot",
    "sis_main_frame",
    "sis_halt",
    # sis_irq_mask is gone from here because src/sysctl.c's comment tags
    # $10110 (FUN_00010110), which claims it: the ratchet below reported
    # the entry as stale and this is that report being acted on. Its
    # partner stays, the same comment's $1010A tag binding to only one
    # function.
    "sis_irq_unmask",
    "sis_stack_mark",
    "sis_watchdog_pet",
    # THE crt0.S SEAM, neither half a port of any one routine. The reset
    # prologue at $100A8 is not in rom_functions.txt at all - it is
    # reached from the vector rather than called - and sis_board_entry
    # is only its C half, the five cell writes, with crt0.S owning the
    # stack, the .data copy and the .bss clear. sis_board_vblank is
    # thinner still: the handler's register discipline is crt0.S's and
    # the body is sis_vblank_isr, which already tags $10116, so tagging
    # this one would report a single routine with two ports.
    "sis_board_entry",
    "sis_board_vblank",
}


def collect_exports(root=None):
    """Exported definitions in the C sources, as {name: files}."""
    out = {}
    base = root if root is not None else os.path.join(REPO, "src")
    for dirpath, _dirnames, filenames in os.walk(base):
        for name in sorted(filenames):
            if not name.endswith(".c"):
                continue
            path = os.path.join(dirpath, name)
            with open(path, encoding="utf-8") as handle:
                text = handle.read()
            for match in EXPORT_RE.finditer(text):
                out.setdefault(match.group(1), set()).add(name)
    return out


def untagged_ports(claims, inventory, exports):
    """Report exports whose subject is nowhere written. True if any.

    AN UNTAGGED PORT IS INVISIBLE, which is the hole the duplicate
    check could not see: sis_extents carried no tag, so $1B12A was
    credited to sis_hitbox alone and the two never collided. A name
    like sis_1b12a carries its subject in the identifier and counts;
    bios_ models sit below the cartridge base and are outside the
    count by design.
    """
    tagged = set()
    for names in claims.values():
        tagged |= set(names)

    # A RATCHET THAT NEVER SHRINKS IS A LIST OF LIES. sis_sight sat in
    # UNTAGGED_OK while being a complete port of $264AA, so every tool
    # that reads the port reported that routine as having no C at all -
    # for long enough that it was picked as a porting job. Entries that
    # have since been tagged, or that are no longer exported, are
    # reported so they go rather than rot. Same discipline as
    # tools/libcalls.py's ALLOWED.
    stale = sorted(n for n in UNTAGGED_OK if n in tagged or n not in exports)
    for name in stale:
        why = "is tagged now" if name in tagged else "is no longer exported"
        print(f"coverage: {name} {why} - drop it from UNTAGGED_OK")

    bad = []
    for name in sorted(exports):
        if name in tagged or name in UNTAGGED_OK:
            continue
        if name.startswith("bios_"):
            continue
        match = NAMED_RE.match(name)
        if match is not None and int(match.group(1), 16) in inventory:
            continue
        bad.append(name)
    if not bad:
        return False
    print("\nEXPORTED, WITH NO SUBJECT:", file=sys.stderr)
    for name in bad:
        print(f"  {name}  in {', '.join(sorted(exports[name]))}", file=sys.stderr)
    print(
        "\nName it after the routine (sis_1b12a) or tag it in the doc\n"
        "comment as (FUN_0001b12a). An untagged port is counted by\n"
        "nothing and collides with nothing - which is how one routine\n"
        "came to have two of them. If it is not a port of one routine,\n"
        "add it to UNTAGGED_OK with the reason.",
        file=sys.stderr,
    )
    return True


def collect_claims(inventory, root=None):
    """addr -> {function name -> files}, over the C sources."""
    claims = {}
    base = root if root is not None else os.path.join(REPO, "src")
    for dirpath, _dirnames, filenames in os.walk(base):
        for name in sorted(filenames):
            if not (name.endswith(".c") or name.endswith(".h")):
                continue
            path = os.path.join(dirpath, name)
            with open(path, encoding="utf-8") as handle:
                claims_in_text(
                    handle.read(), inventory, os.path.relpath(path, REPO), claims
                )
    return claims


def duplicate_ports(claims, inventory):
    """Report routines claimed by more than one function. True if any."""
    bad = []
    for addr, names in sorted(claims.items()):
        if len(names) < ONE_PORT + 1:
            continue
        allowed = SHARED_OK.get(addr)
        if allowed is not None and set(names) == allowed[0]:
            continue
        bad.append(addr)
    if not bad:
        return False
    print("\nTWO PORTS OF ONE ROUTINE:", file=sys.stderr)
    for addr in bad:
        print(f"  ${addr:05X} {inventory[addr]}", file=sys.stderr)
        for name, files in sorted(claims[addr].items()):
            print(f"      {name}  in {', '.join(sorted(files))}", file=sys.stderr)
    print(
        "\nOne ROM routine gets one port. Two drift apart, and the "
        "coverage\nnumbers above count the routine once either way - "
        "which is exactly\nhow this went unnoticed before.",
        file=sys.stderr,
    )
    return True


def verified_in_diff(path, inventory):
    """Routines one differential file actually calls."""
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    found = set()
    for pattern in (PC_RE, PLANT_RE):
        for match in pattern.finditer(text):
            addr = int(match.group(1), 16)
            if addr in inventory:
                found.add(addr)
    match = FILENAME_RE.search(os.path.basename(path))
    if match:
        try:
            addr = int(match.group(1), 16)
        except ValueError:
            addr = None
        if addr is not None and addr in inventory:
            found.add(addr)
    return found


def collect_verified(inventory):
    """Routines the ROM-vs-C differentials check."""
    found = set()
    silent = []
    phosphor = os.path.join(REPO, "tests", "phosphor")
    for name in sorted(os.listdir(phosphor)):
        if not (name.startswith("diff_") and name.endswith(".rhai")):
            continue
        got = verified_in_diff(os.path.join(phosphor, name), inventory)
        if not got:
            silent.append(name)
        found |= got
    oracle = os.path.join(REPO, "tests", "oracle")
    for name in sorted(os.listdir(oracle)):
        match = FILENAME_RE.search(name)
        if match:
            try:
                addr = int(match.group(1), 16)
            except ValueError:
                continue
            if addr in inventory:
                found.add(addr)
    return found, silent


def report(inventory, ported, verified, silent):
    """Print the coverage report."""
    unit_only = sorted(ported - verified)
    verified_only = sorted(verified - ported)
    checked = sorted(verified & ported)
    # The denominator is the CARTRIDGE, which is what the port is
    # building. The inventory also holds 119 motherboard BIOS
    # routines below $10000; counting those made the headline read
    # 43.2% when cartridge coverage was 65.6%, because the BIOS is
    # mostly a seam the port models rather than work it owes.
    cart_inv = {a for a in inventory if a >= CART_BASE}
    cart_ported = {a for a in ported if a >= CART_BASE}
    cart_checked = {a for a in checked if a >= CART_BASE}
    total = len(cart_inv)
    print(
        f"ROM functions (inventory): {len(inventory)}"
        f" ({total} cartridge, {len(inventory) - total} BIOS)"
    )
    print(
        f"Ported to C: {len(cart_ported)} of {total} cartridge"
        f" ({100 * len(cart_ported) / total:.1f}%)"
    )
    print(f"ROM-verified: {len(cart_checked)}", end="")
    if cart_ported:
        print(f" ({100 * len(cart_checked) / len(cart_ported):.1f}% of ported)")
    else:
        print()
    # cart_checked, not checked: the count on the line above is
    # cartridge-only, so listing the BIOS entries under it made the
    # list two longer than the number it illustrates. The BIOS ones
    # are modeled and verified, they are just not what is counted -
    # the same split the unported listing below already makes.
    for addr in sorted(cart_checked):
        print(f"  ${addr:X} {inventory[addr]}")
    print(f"Unit-tested only: {len(unit_only)}")
    for addr in unit_only:
        print(f"  ${addr:X} {inventory[addr]}")
    # The cartridge starts at $10000; anything below that is
    # motherboard BIOS. Those routines have C entries in
    # src/bios.c, but the percentages above count CARTRIDGE
    # functions, so they are reported apart rather than as
    # missing work.
    bios = [a for a in verified_only if a < CART_BASE]
    cart = [a for a in verified_only if a >= CART_BASE]
    if bios:
        print("BIOS, modelled in src/bios.c and outside the cartridge count:")
        for addr in bios:
            print(f"  ${addr:X} {inventory[addr]}")
    if cart:
        print("Verified but unported (no dedicated C entry):")
        for addr in cart:
            print(f"  ${addr:X} {inventory[addr]}")
    if silent:
        print("Differentials with no detected subject:")
        for name in silent:
            print(f"  {name}")


def find_headless():
    """Locate analyzeHeadless: PATH first, then beside ghidra."""
    tool = shutil.which("analyzeHeadless")
    if tool is not None:
        return tool
    ghidra = shutil.which("ghidra")
    if ghidra is not None:
        base = os.path.dirname(os.path.realpath(ghidra))
        for sibling in (
            os.path.join(base, "support", "analyzeHeadless"),
            os.path.join(base, "..", "support", "analyzeHeadless"),
        ):
            sibling = os.path.normpath(sibling)
            if os.path.isfile(sibling) and os.access(sibling, os.X_OK):
                return sibling
    return None


def redump(path):
    """Refresh the persisted list through headless Ghidra."""
    tool = find_headless()
    if tool is None:
        sys.exit("analyzeHeadless not on PATH")
    if not os.path.isfile(ROM_IMAGE):
        sys.exit(f"ROM image missing: {ROM_IMAGE}")
    project = tempfile.mkdtemp(prefix="cov-")
    cmd = [
        tool,
        project,
        "CovDump",
        "-import",
        ROM_IMAGE,
        "-processor",
        LANGUAGE,
        "-scriptPath",
        GHIDRA_SCRIPTS,
        "-postScript",
        "DumpInventory",
        "-deleteProject",
    ]
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    except OSError as exc:
        sys.exit(f"headless run failed: {exc}")
    if proc.returncode != 0:
        sys.exit(f"headless run failed:\n{proc.stderr[-2000:]}")
    funcs = {}
    for match in DUMP_RE.finditer(proc.stdout):
        funcs[int(match.group(1), 16)] = match.group(2)
    if not funcs:
        sys.exit("no functions in headless output")
    old = load_inventory(path) if os.path.isfile(path) else {}
    with open(path, "w", encoding="utf-8") as handle:
        for addr in sorted(funcs):
            handle.write(f"{addr:08X} {funcs[addr]}\n")
    print(f"redumped {len(funcs)} functions to {path}")
    for addr in sorted(set(funcs) - set(old)):
        print(f"  + ${addr:X} {funcs[addr]}")
    for addr in sorted(set(old) - set(funcs)):
        print(f"  - ${addr:X} {old[addr]}")
    return funcs


def main():
    """Print the coverage report, refreshing the inventory on demand."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--redump",
        action="store_true",
        help="refresh tools/rom_functions.txt through headless Ghidra",
    )
    parser.add_argument(
        "--ports-only",
        action="store_true",
        help="run only the one-routine-one-port check and exit, which "
        "is what `make audit` wants: no Ghidra, no report",
    )
    args = parser.parse_args()
    if args.redump:
        inventory = redump(ROM_FUNCTIONS)
    else:
        if not os.path.isfile(ROM_FUNCTIONS):
            sys.exit(f"missing {ROM_FUNCTIONS}; rerun with --redump")
        inventory = load_inventory(ROM_FUNCTIONS)
    if args.ports_only:
        claims = collect_claims(inventory)
        exports = collect_exports()
        bad = duplicate_ports(claims, inventory)
        bad = untagged_ports(claims, inventory, exports) or bad
        if bad:
            return 1
        print(
            f"coverage: one port per routine, {len(exports)} exports all accounted for"
        )
        return 0
    ported = collect_ported(inventory)
    verified, silent = collect_verified(inventory)
    report(inventory, ported, verified, silent)
    # THE ONE THING THIS FAILS ON. The report is advisory, but a
    # routine ported twice is a defect the report itself cannot show.
    if duplicate_ports(collect_claims(inventory), inventory):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
