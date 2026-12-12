#!/usr/bin/env python3
"""Which differentials can run against OUR cartridge, and which wait?

A differential hardcodes ROM addresses. Most of those are RAM or
hardware, which our cartridge shares with the board, so the script
would work against either image once the entry point can be named.
Some reach into the ROM's DATA, which our image does not carry until
tools/cartrom.py splices it in from the user's own ROM.

This splits the suite on that line, so the dual-run work can start on
the half that needs nothing and the other half can be tracked as the
data extents land. Report-only, like tools/coverage.py.

The data extents below are measured, not guessed: they are the
contiguous runs inside $10000-$2FFFF that no function's flow extent
covers and that hold more than a handful of non-zero bytes. Regenerate
them with --extents if the inventory changes.

Usage:
    python3 tools/dualrun.py [--extents] [--list]
"""

import argparse
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PHOSPHOR = os.path.join(REPO, "tests", "phosphor")
ROM_FUNCTIONS = os.path.join(REPO, "tools", "rom_functions.txt")
ROM_IMAGE = os.path.join(REPO, "atari-assets", "marble_program.bin")
CART_BASE, CART_END = 0x10000, 0x30000
CART_SIZE = CART_END - CART_BASE
# An inventory line is 'ADDR NAME'.
INV_FIELDS = 2
# Below this many non-zero bytes a run is padding, not a table.
PADDING_NZ = 16
# Addresses listed per differential in the --list output.
SHOW_ADDRS = 6
# The ROM's own code, for the budget line.
ROM_CODE_BYTES = 72744

# The contiguous data runs the cartridge has to carry. Addresses, not
# just sizes: the tables are reached by computed base-plus-index, so
# they have to land where the ROM put them.
#
# $10000-$100DF is deliberately absent. It is the jump table and the
# reserved self-test hook slot, which our cartridge supplies itself.
DATA_EXTENTS = [
    (0x1D35F, 0x251DD),  # 32383 bytes, the largest by far
    (0x2BCC7, 0x2FF27),  # 16993
    (0x29011, 0x29CCD),  # 3261
    (0x16657, 0x16A1F),  # 969
    (0x19F03, 0x1A235),  # 819
    (0x1B907, 0x1B9CB),  # 197
    (0x2FF5D, 0x2FFB7),  # 91
]

HEX_RE = re.compile(r"0x([0-9A-Fa-f]{4,6})")


def in_data(addr):
    """Does this address fall in a run we have to extract?"""
    return any(lo <= addr <= hi for lo, hi in DATA_EXTENTS)


def classify():
    """Split the differentials on whether they read extracted data."""
    clean, need = [], {}
    for name in sorted(os.listdir(PHOSPHOR)):
        if not name.startswith("diff_") or not name.endswith(".rhai"):
            continue
        with open(os.path.join(PHOSPHOR, name), encoding="utf-8") as fh:
            text = fh.read()
        hits = sorted(
            {
                int(m.group(1), 16)
                for m in HEX_RE.finditer(text)
                if in_data(int(m.group(1), 16))
            }
        )
        if hits:
            need[name[:-5]] = hits
        else:
            clean.append(name[:-5])
    return clean, need


def measure_extents():
    """Recompute the data runs from the ROM and the function inventory.

    A run is non-code space holding real content: the flow extent of
    every inventoried function is subtracted, and runs with only a
    handful of non-zero bytes are dropped as padding.
    """
    funcs = []
    with open(ROM_FUNCTIONS, encoding="utf-8") as fh:
        for line in fh:
            parts = line.split()
            if len(parts) >= INV_FIELDS and CART_BASE <= int(parts[0], 16) < CART_END:
                funcs.append(int(parts[0], 16))

    with open(ROM_IMAGE, "rb") as fh:
        blob = fh.read()

    covered = bytearray(CART_END - CART_BASE)
    for addr in funcs:
        end = min(addr + flow_extent(addr), CART_END)
        for i in range(addr, end):
            covered[i - CART_BASE] = 1

    runs, start = [], None
    for i in range(CART_END - CART_BASE):
        if not covered[i] and start is None:
            start = i
        elif covered[i] and start is not None:
            runs.append((start, i))
            start = None
    if start is not None:
        runs.append((start, CART_END - CART_BASE))

    out = []
    for lo, hi in runs:
        nz = sum(1 for i in range(lo, hi) if blob[CART_BASE + i] != 0)
        if nz > PADDING_NZ:
            out.append((CART_BASE + lo, CART_BASE + hi - 1, hi - lo, nz))
    return sorted(out, key=lambda r: -r[2])


def flow_extent(addr):
    """Walk from an entry to the terminator no internal branch passes.

    Gap-to-next-symbol counts trailing data: $2BC5C's gap is 17100
    bytes where the function is 108. This walks instead.
    """
    cmd = [
        "m68k-none-elf-objdump",
        "-D",
        "-b",
        "binary",
        "-m",
        "m68k:68010",
        f"--start-address=0x{addr:x}",
        f"--stop-address=0x{min(addr + 0x4000, CART_END):x}",
        ROM_IMAGE,
    ]
    text = subprocess.run(cmd, capture_output=True, text=True, check=True).stdout
    line_re = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2,4} )+)\s*(\S+)\s*(.*)$")
    tgt_re = re.compile(r"0x([0-9a-f]+)")
    term = ("rts", "rte", "rtr", "rtd", "jmp", "bra", "illegal", "reset", "stop")
    far = addr
    for line in text.splitlines():
        m = line_re.match(line)
        if not m:
            continue
        at = int(m.group(1), 16)
        nbytes = len(m.group(2).split())
        mnem, ops = m.group(3), m.group(4)
        t = tgt_re.search(ops)
        if t and mnem.startswith(("b", "dbra", "dbf")) and not mnem.startswith("bsr"):
            v = int(t.group(1), 16)
            if addr < v < addr + 0x4000:
                far = max(far, v)
        if mnem.startswith(term) and at >= far:
            return at + nbytes - addr
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--extents", action="store_true", help="recompute the data runs from the ROM"
    )
    ap.add_argument(
        "--list", action="store_true", help="name every differential in each group"
    )
    args = ap.parse_args()

    if args.extents:
        if not os.path.isfile(ROM_IMAGE):
            sys.exit(f"no {ROM_IMAGE} - run tools/roms.py first")
        print("measured data runs (address, size, non-zero):")
        total = 0
        for lo, hi, n, nz in measure_extents():
            total += n
            print(f"  ${lo:05X}-${hi:05X}  {n:7d} {nz:7d}")
        print(f"  total {total} bytes")
        return

    clean, need = classify()
    total = len(clean) + len(need)
    print(f"Differentials: {total}")
    print(
        f"  RAM and hardware only: {len(clean)} "
        f"({100 * len(clean) / total:.0f}%) - dual-run needs only the shims"
    )
    print(f"  read extracted data:   {len(need)} - dual-run waits on the data extents")
    print()
    reserved = sum(hi - lo + 1 for lo, hi in DATA_EXTENTS)
    print(
        f"Data extents to reserve and extract: {reserved} bytes "
        f"in {len(DATA_EXTENTS)} runs"
    )
    print(f"  leaves {131072 - reserved} for our code, against the ROM's 72744")

    if args.list:
        print()
        print("RAM and hardware only:")
        for name in clean:
            print(f"  {name}")
        print()
        print("read extracted data:")
        for name in sorted(need):
            addrs = " ".join(f"${a:X}" for a in need[name][:SHOW_ADDRS])
            more = " ..." if len(need[name]) > SHOW_ADDRS else ""
            print(f"  {name:<26} {addrs}{more}")


if __name__ == "__main__":
    main()
