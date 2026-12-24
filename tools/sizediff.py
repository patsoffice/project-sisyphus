#!/usr/bin/env python3
"""Per-routine size: our compiled C against the Atari original.

The cartridge has to fit. Our code is bigger than the ROM's - portable
C with explicit big-endian accessors costs more than hand-written
68000 - and tools/dualrun.py reports that as one number. This reports
it per routine, so the cost can be spent where it is worth it and
found where it is not.

The ROM side is tools/dualrun.py's flow_extent: a walk from the entry
to the terminator no internal branch passes. Gap-to-next-symbol would
be wrong, sometimes wildly - $2BC5C's gap is 17100 bytes where the
function is 108.

The port side is the ELF symbol sizes out of build/game.elf. Static
helpers are folded into the routine they serve by name prefix, so
sis_1101e_s1 and sis_1464a_slots count against their parent rather
than appearing as orphans.

THAT FOLDING IS A HEURISTIC AND IT HAS A HOLE. Where the port splits
a ROM routine into several DIFFERENTLY named functions - $10504 is a
driver plus sis_round_prep, _cont, _text, _offer and _tail - the
prefix never matches, our side is under-counted, and the row reads as
a huge win. $10504 comes out at 0.03x. Those rows are marked `split?`
and a second total excludes them; closing the hole properly needs a
declared routine-to-symbol map rather than a naming guess.

Names are matched automatically where the port carries the address -
sis_11452 against FUN_00011452 - and through ALIASES where it does
not, because much of the port is named descriptively (sis_armreset is
$10392). Anything unmatched is listed rather than silently dropped;
when the list looks wrong, the fix is a line in ALIASES.

Usage:
    python3 tools/sizediff.py [--elf build/game.elf] [--top N]

Every matched routine is listed by default, worst delta first; --top
trims to the N worst.

Report-only, like tools/coverage.py and tools/dualrun.py. Needs
atari-assets/marble_program.bin, which tools/roms.py writes.
"""

import argparse
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

import dualrun  # noqa: E402
import romtools  # noqa: E402
from romtools import ROM_FUNCTIONS  # noqa: E402

NM = os.environ.get("SIZEDIFF_NM", "m68k-none-elf-nm")
HEX_NAME = re.compile(r"^(?:sis|bios)_([0-9a-f]{4,5})$")
# `addr size type name` out of nm -S. The inventory's own field count
# left with this file's copy of the parser.
NM_FIELDS = 4
# Below this, our side is almost certainly under-counted rather than
# genuinely smaller: $10504 reads as 0.03x because the port splits it
# into a driver plus five differently-named sub-contexts.
SPLIT_RATIO = 0.55

# Routines the port names for what they do rather than where they
# were. Derived from each header's own "On the board" note or the
# FUN_000xxxxx its doc comment cites.
ALIASES = {
    "sis_armreset": 0x10392,
    "sis_slotreset": 0x10456,
    "sis_palclear": 0x121A6,
    "sis_lvltable": 0x26B2A,
    "sis_tabtail": 0x26B10,
    "sis_tablecopy": 0x1A41E,
    "sis_qpush": 0x26B66,
    "sis_sound": 0x158AC,
    "sis_diesound": 0x15884,
    "sis_delay": 0x28DB8,
    "sis_frame_wait": 0x28DEA,
    "sis_irq_unmask": 0x1010A,
    "sis_irq_mask": 0x10110,
    "sis_rand": 0x13A98,
    "sis_wordcopy": 0x11AC2,
    "sis_freescan": 0x12D6E,
    "sis_marbfree": 0x1599A,
    "sis_marbmatch": 0x159D8,
    "sis_foefree": 0x14BCE,
    "sis_foeheld": 0x14C0C,
    "sis_curseed": 0x26E14,
    "bios_desc": 0x255A,
    "bios_dereg": 0x2678,
    "bios_erase": 0x2ABC,
    "bios_register": 0x2A24,
    "bios_vinit": 0x31D0,
    "bios_vpoke": 0x3784,
    "bios_vaddr": 0x37E4,
    "bios_tpoke": 0x383A,
    "bios_fmt_dec": 0x3874,
    "bios_classify": 0x3F3E,
    "bios_budget": 0x3F78,
    "bios_afford": 0x3FC6,
    "bios_spend": 0x4008,
    "bios_counter": 0x40D8,
    "bios_hiscore": 0x41C8,
    "bios_account": 0x43D6,
    "bios_startgame": 0x472A,
    "bios_popev": 0x4D68,
    "bios_vmode": 0x4D98,
}


def fail(msg):
    print(f"sizediff: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def load_inventory():
    """romtools' now, and this was the copy that differed most.

    It split on whitespace and took field 1, where the shared reading
    partitions on the FIRST space and keeps the rest, so a name with a
    space in it parsed differently here than anywhere else. No name in
    rom_functions.txt has one, so the two agree on today's file; the
    divergence was waiting rather than acting.
    """
    return romtools.load_inventory(ROM_FUNCTIONS)


def load_symbols(elf):
    """ELF symbol sizes: {name: size}, functions only."""
    out = subprocess.run(
        [NM, "-S", "--defined-only", elf],
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    syms = {}
    for line in out.splitlines():
        parts = line.split()
        # addr size type name, for sized symbols only
        if len(parts) == NM_FIELDS and parts[2] in ("T", "t"):
            syms[parts[3]] = int(parts[1], 16)
    return syms


def resolve(text, inventory):
    """A hex name to a ROM address, checked against the inventory.

    The port abbreviates: sis_bc88 is $1BC88, not $BC88, because the
    leading digit gets dropped when it is unambiguous. So try the
    literal first, then the cartridge banks, and take whichever the
    inventory actually knows. Answers None if none of them is a
    routine, which keeps a coincidence out of the report.
    """
    value = int(text, 16)
    for candidate in (value, 0x10000 | value, 0x20000 | value):
        if candidate in inventory:
            return candidate
    return None


def match(syms, inventory):
    """{rom_addr: (name, our_size)}, helpers folded into parents."""
    direct = {}
    unresolved = []
    for name in syms:
        hit = HEX_NAME.match(name)
        if hit:
            addr = resolve(hit.group(1), inventory)
            if addr is None:
                unresolved.append(name)
            else:
                direct[name] = addr
        elif name in ALIASES:
            direct[name] = ALIASES[name]

    sizes = dict.fromkeys(direct, 0)
    for name, size in syms.items():
        if name in direct:
            sizes[name] += size
            continue
        # A static helper belongs to the routine it serves.
        owner = None
        for parent in direct:
            if name.startswith(parent + "_") and (
                owner is None or len(parent) > len(owner)
            ):
                owner = parent
        if owner is not None:
            sizes[owner] += size

    out = {}
    for name, addr in direct.items():
        out[addr] = (name, sizes[name])
    return out, unresolved


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--elf",
        default=os.path.join(REPO, "build", "game.elf"),
        help="the cartridge ELF to measure",
    )
    ap.add_argument(
        "--top",
        type=int,
        default=0,
        help="show only the N worst rows (default: every row)",
    )
    args = ap.parse_args()

    if not os.path.exists(args.elf):
        fail(f"{args.elf} is missing; run make first")
    if not os.path.exists(dualrun.ROM_IMAGE):
        fail(f"{dualrun.ROM_IMAGE} is missing; run python3 tools/roms.py")

    inventory = load_inventory()
    matched, unresolved = match(load_symbols(args.elf), inventory)

    rows = []
    bios_cost = 0
    bios_n = 0
    for addr in sorted(matched):
        name, ours = matched[addr]
        if addr not in inventory:
            continue
        if addr < dualrun.CART_BASE:
            # Motherboard BIOS. It lives at $0-$7FFF and was never in
            # the cartridge's budget, so there is nothing to compare
            # our bytes against - tools/coverage.py draws the same
            # line. Counted apart, because our reimplementation does
            # take cartridge ROM even though Atari's cartridge paid
            # nothing for it.
            bios_cost += ours
            bios_n += 1
            continue
        theirs = dualrun.flow_extent(addr)
        rows.append((ours - theirs, addr, name, theirs, ours))

    rows.sort(reverse=True)
    shown = rows[: args.top] if args.top else rows

    print(f"{'routine':22s} {'addr':>7s} {'ROM':>7s} {'ours':>7s} {'delta':>7s}  ratio")
    for delta, addr, name, theirs, ours in shown:
        ratio = (ours / theirs) if theirs else 0.0
        mark = "  split?" if ratio < SPLIT_RATIO else ""
        print(
            f"{name:22s} ${addr:05X} {theirs:7d} {ours:7d} "
            f"{delta:+7d}  {ratio:5.2f}x{mark}"
        )

    split = [r for r in rows if r[3] and (r[4] / r[3]) < SPLIT_RATIO]
    solid = [r for r in rows if r not in split]
    rom_total = sum(r[3] for r in rows)
    our_total = sum(r[4] for r in rows)
    print()
    print(
        f"{len(rows)} routines matched: ROM {rom_total}, ours "
        f"{our_total}, {our_total - rom_total:+d} "
        f"({(our_total / rom_total if rom_total else 0):.2f}x)"
    )

    if bios_n:
        print(
            f"plus {bios_n} BIOS services modelled in C, {bios_cost} bytes "
            f"of cartridge ROM"
        )
        print("that Atari's cartridge did not spend - it called $100-$257 instead. Not")
        print("compared above: the BIOS is not cartridge code.")

    if split:
        rom_s = sum(r[3] for r in solid)
        our_s = sum(r[4] for r in solid)
        print(
            f"{len(split)} marked `split?` - the port implements these as "
            f"several differently-named"
        )
        print(
            "functions, so our side is UNDER-counted and the totals above "
            "understate it."
        )
        print(
            f"Excluding them: ROM {rom_s}, ours {our_s}, "
            f"{our_s - rom_s:+d} "
            f"({(our_s / rom_s if rom_s else 0):.2f}x) over "
            f"{len(solid)} routines."
        )

    if unresolved:
        print(f"hex names that are not routines: {', '.join(sorted(unresolved))}")


if __name__ == "__main__":
    main()
