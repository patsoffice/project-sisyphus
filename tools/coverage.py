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

Unit-tested only is the difference. Report-only: prints
numbers for the README, never fails.

Usage:
    python3 tools/coverage.py [--redump]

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

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM_FUNCTIONS = os.path.join(REPO, "tools", "rom_functions.txt")
ROM_IMAGE = os.path.join(REPO, "atari-assets", "marble_program.bin")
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
# Where the cartridge image begins. Below it is motherboard BIOS,
# which the port models but does not count.
CART_BASE = 0x10000


def load_inventory(path):
    """Read the persisted function list into {address: name}."""
    funcs = {}
    with open(path, encoding="utf-8") as handle:
        for lineno, line in enumerate(handle, 1):
            line = line.strip()
            if not line:
                continue
            addr, _, name = line.partition(" ")
            try:
                funcs[int(addr, 16)] = name.strip()
            except ValueError:
                sys.exit(f"{path}:{lineno}: bad entry {line!r}")
    return funcs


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
    args = parser.parse_args()
    if args.redump:
        inventory = redump(ROM_FUNCTIONS)
    else:
        if not os.path.isfile(ROM_FUNCTIONS):
            sys.exit(f"missing {ROM_FUNCTIONS}; rerun with --redump")
        inventory = load_inventory(ROM_FUNCTIONS)
    ported = collect_ported(inventory)
    verified, silent = collect_verified(inventory)
    report(inventory, ported, verified, silent)


if __name__ == "__main__":
    main()
