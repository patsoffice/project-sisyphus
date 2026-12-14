#!/usr/bin/env python3
"""Redirect a routine's call sites in the Atari cartridge to ROM3.

Our port can be linked into the cartridge's empty 17/18 sockets at
$30000 (rom3.ld). This rewrites the genuine ROM's call sites so the
real game reaches OUR routine instead of its own, with its real inputs
in its real order - see rom3.ld for why, and
tests/phosphor/callrec.rhai for how the two runs are compared.

THE CHECKSUM IS THE PART THAT BITES. The BIOS sums the cartridge
against the directory at $10080 and refuses a cartridge that fails,
and it does not say why - a wrong sum reads as "substitution broke the
game". So this verifies the image against the BIOS's own loop BEFORE
patching, compensates the two fixup bytes of the affected pass, and
verifies again. Either check failing stops the build.

COMPENSATE, NOT RE-SOLVE. tools/checksum.py solves our image's fixups
from scratch, which it can because they start as padding. Atari's are
already solved, so the only safe move is to adjust them by exactly
what the patch changed: a byte at an even address shifts the even
accumulator, one at an odd address the odd, and the fixups absorb the
difference. Nothing else in the image moves.

The patched image is a local artifact under atari-assets/, gitignored
like every other ROM-derived file.

Usage:
    python3 tools/substitute.py --image IN --out OUT \\
        [--redirects-from build/redirects.txt] \\
        [--redirect 1ABD4=30002 ...] [--verify-only]

The build uses --redirects-from, derived from the ROM3 ELF; --redirect
is for trying one by hand.
"""

import argparse
import struct
import sys

REGION_BASE = 0x10000
REGION_SIZE = 0x20000
DIR_OFFSET = 0x80
JSR_ABS_L = 0x4EB9
JMP_ABS_L = 0x4EF9


def fail(msg):
    print(f"substitute: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def read_entries(img):
    """(start, inclusive end, pairs) per directory entry."""
    entries = []
    off = DIR_OFFSET
    while True:
        if off + 16 > len(img):
            fail("no table terminator in image")
        start, end, count, flags = struct.unpack(">IIII", img[off : off + 16])
        if end == 0:
            break
        if not flags:
            fail(f"entry at ${REGION_BASE + off:06X} has zero flags")
        entries.append((start, end, count))
        off += 16
    if not entries:
        fail("checksum directory is empty")
    return entries


def passes(img):
    """(first address, even fixup, odd fixup) for every pass."""
    out = []
    for start, end, count in read_entries(img):
        addr = start
        while addr <= end:
            out.append((addr, addr + count * 2 - 2, addr + count * 2 - 1))
            addr += count * 2
    return out


def verify(img, label):
    """The BIOS's own loop: every pass must end $FF in both streams."""
    bad = []
    for start, end, count in read_entries(img):
        addr = start
        while addr <= end:
            d0 = (addr >> 12) & 0xFFFFFFFF
            d1 = ((d0 & 0xFFFF) + 1) & 0xFFFFFFFF
            base = addr
            for i in range(count):
                d0 = (d0 + img[base + 2 * i - REGION_BASE]) & 0xFFFFFFFF
                d1 = (d1 + img[base + 2 * i + 1 - REGION_BASE]) & 0xFFFFFFFF
            if (d0 & 0xFF, d1 & 0xFF) != (0xFF, 0xFF):
                bad.append((base, d0 & 0xFF, d1 & 0xFF))
            addr += count * 2
    if bad:
        for base, e, o in bad:
            print(
                f"substitute: pass ${base:06X} ends ${e:02X}/${o:02X}, want $FF/$FF",
                file=sys.stderr,
            )
        fail(f"{label}: {len(bad)} pass(es) do not verify")
    print(f"substitute: {label} verifies against the BIOS loop")


def find_sites(img, target):
    """Every direct JSR/JMP to `target`, as (address, opcode)."""
    sites = []
    want = struct.pack(">I", target)
    i = 0
    while i + 6 <= len(img):
        op = struct.unpack(">H", img[i : i + 2])[0]
        if op in (JSR_ABS_L, JMP_ABS_L) and img[i + 2 : i + 6] == want:
            sites.append((REGION_BASE + i, op))
            i += 6
            continue
        i += 2
    return sites


def compensate(img, addr, old, new):
    """Shift the affected pass's fixups by what these bytes changed.

    A byte at an even address feeds the even accumulator and one at an
    odd address the odd, so the two deltas are independent and each
    fixup absorbs its own.
    """
    deven = sum(new[k] - old[k] for k in range(4) if (addr + k) % 2 == 0)
    dodd = sum(new[k] - old[k] for k in range(4) if (addr + k) % 2 == 1)
    for first, fe, fo in passes(img):
        if first <= addr < first + (fe - first) + 2:
            if fe in range(addr, addr + 4) or fo in range(addr, addr + 4):
                fail(
                    f"patch at ${addr:06X} overlaps its own pass's fixups "
                    f"${fe:06X}/${fo:06X}"
                )
            img[fe - REGION_BASE] = (img[fe - REGION_BASE] - deven) & 0xFF
            img[fo - REGION_BASE] = (img[fo - REGION_BASE] - dodd) & 0xFF
            print(
                f"substitute:   pass ${first:06X}: fixups ${fe:06X}/${fo:06X} "
                f"adjusted by {-deven:+d}/{-dodd:+d}"
            )
            return
    fail(f"${addr:06X} is in no checksum pass")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--image", required=True, help="the staged cartridge image")
    ap.add_argument("--out", help="where to write the patched image")
    ap.add_argument(
        "--redirect",
        action="append",
        default=[],
        metavar="FROM=TO",
        help="hex ROM address to redirect, and the ROM3 address to reach",
    )
    ap.add_argument(
        "--redirects-from",
        metavar="FILE",
        help="a file of FROM=TO lines, one per routine, blank lines and "
        "# comments ignored. The build derives this from the ROM3 ELF, "
        "which is the only thing that knows a shim's address",
    )
    ap.add_argument(
        "--verify-only",
        action="store_true",
        help="check the input against the BIOS loop and stop",
    )
    args = ap.parse_args()

    # A FILE RATHER THAN FLAGS, because a shim's address is a LINKER
    # OUTPUT. It falls out of how many shims there are and how big each
    # one is, so writing it on a command line - or in a table anywhere -
    # records a consequence as though it were a choice, and goes stale
    # silently the first time a shim changes size. The ELF knows, and
    # the shim's own NAME carries the ROM address it stands in for, so
    # `nm` yields both halves of every redirect with nothing written by
    # hand.
    if args.redirects_from:
        with open(args.redirects_from, encoding="utf-8") as fh:
            for n, line in enumerate(fh, 1):
                line = line.split("#", 1)[0].strip()
                if not line:
                    continue
                if "=" not in line:
                    fail(f"{args.redirects_from}:{n} wants FROM=TO, got {line!r}")
                args.redirect.append(line)
        if not args.redirect:
            fail(
                f"{args.redirects_from} names no redirects - is any shim "
                f"linked into the ROM3 window?"
            )

    with open(args.image, "rb") as fh:
        img = bytearray(fh.read())
    if len(img) < REGION_BASE + REGION_SIZE:
        fail(f"{args.image} is {len(img)} bytes, too small for the cartridge")
    img = bytearray(img[REGION_BASE : REGION_BASE + REGION_SIZE])

    verify(img, "input")
    if args.verify_only:
        return 0
    if not args.out:
        ap.error("--out is required without --verify-only")

    for spec in args.redirect:
        if "=" not in spec:
            ap.error(f"--redirect wants FROM=TO, got {spec!r}")
        lhs, rhs = spec.split("=", 1)
        target = int(lhs, 16)
        dest = int(rhs, 16)
        sites = find_sites(img, target)
        if not sites:
            fail(f"no direct JSR or JMP to ${target:05X} in the cartridge")
        print(f"substitute: ${target:05X} -> ${dest:05X}, {len(sites)} call site(s)")
        for addr, op in sites:
            at = addr + 2 - REGION_BASE
            old = bytes(img[at : at + 4])
            new = struct.pack(">I", dest)
            img[at : at + 4] = new
            kind = "JSR" if op == JSR_ABS_L else "JMP"
            print(f"substitute:   {kind} at ${addr:06X} operand rewritten")
            compensate(img, addr + 2, old, new)

    verify(img, "output")
    with open(args.out, "wb") as fh:
        fh.write(bytes(img))
    print(f"substitute: wrote {args.out} ({len(img)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
