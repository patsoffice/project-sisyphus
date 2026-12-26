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

WHICH BYTES ABSORB IT IS OURS TO CHOOSE, AND THE OBVIOUS CHOICE IS
WRONG. The BIOS only requires each pass to end $FF in both streams, so
any byte of the pass can take the adjustment - and the final word of
each 32KB pass looks like the natural knob. It is spare in three of
this cartridge's four passes. In the fourth it is $17FFE, a live BNE
inside the routine at $17F66, and writing the compensation there
corrupted the branch while the checksum went on verifying: the build
passed, `make check-sub` passed on all 741 calls, and the game took an
address error in play. What landed on that branch was whatever the
arithmetic needed, so one substituted routine more or less decided
between a harmless `asl.w` and a wrecked instruction stream.

So the fixups are SEARCHED FOR rather than assumed: each pass's last
run of filler bytes, which is padding between sections rather than
anything a routine reads. A pass with no run to offer stops the build
instead of guessing.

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

from romtools import CART_BASE, CART_SIZE, JMP_ABS_L, JSR_ABS_L, ROM_FUNCTIONS

# REGION_BASE and REGION_SIZE were this file's names for the cartridge
# window, the third pair of names for the same two numbers. They stay as
# local aliases rather than being renamed through: they appear in
# fourteen address translations below, and rewriting those lines would
# put a patching tool's arithmetic into a refactoring diff.
REGION_BASE = CART_BASE
REGION_SIZE = CART_SIZE
DIR_OFFSET = 0x80

# WHERE EACH PASS'S FIXUP BYTES GO, DECLARED RATHER THAN SEARCHED.
#
# This used to scavenge: find a run of eight or more identical $00 or
# $FF bytes and put the pair at its end. That is not an argument that
# nothing reads the bytes, and it was WRONG. The run it chose in pass
# $018000 was $01FF16-$01FF1D, six zeros sitting at the head of a
# color ramp - $01FF1C holds a BLACK palette entry, which the game
# copies verbatim into color RAM at $B00400. Every build was writing
# a fixup into it. The corruption only became visible when adding a
# redirect changed the fixup's value from $19E8, which is dim enough
# to pass for black, to $5A8F, which is purple: Atari System 1 keeps
# intensity in the high nibble.
#
# A ZERO RUN IS NOT EVIDENCE OF SPARE SPACE. A table of black is zeros
# too, and Ghidra cannot tell them apart either - $01FF1C has no xrefs,
# because nothing references the interior of a block-copied table. So
# the regions below are declared, with the evidence for each, and
# checked against the image at build time rather than rediscovered.
#
# This is what the 1985 build did: the linker ALLOCATED the checksum
# bytes rather than hunting for somewhere to put them.
#
# Two repeats of the unit, which is the least that can show a pattern
# at all. Every region below is far larger; this only guards against a
# declaration shrinking to something meaningless.
MIN_SPARE = 4

# Keyed by the pass's first address; (first, one past last, why).
SPARE = {
    0x010000: (
        0x010190,
        0x010390,
        "512 zero bytes between the rte at $01018E and the code at "
        "$010390 - a linker gap, not a table: nothing in it, and "
        "nothing either side of it, is data",
    ),
    0x018000: (
        0x01FFCC,
        0x020000,
        "52 bytes of $ABCD, Atari's own fill word, running to the end "
        "of the pass. The color ramps stop at $01FFCB",
    ),
    0x020000: (
        0x020160,
        0x0201A0,
        "64 bytes of $ABCD. This pass ends in live code, so its pad is "
        "in the middle rather than at the tail",
    ),
    0x028000: (
        0x02FFD8,
        0x030000,
        "40 zero bytes after the last rts in the cartridge, at $02FFD7",
    ),
}
# The entry patch: a JMP abs.l is an opcode word and a long operand.
JMP_BYTES = 6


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


def is_pad(img, lo, hi):
    """Does the declared region still hold one repeating unit?

    Two bytes wide, so it covers both of this cartridge's pad forms:
    $00 repeated, and Atari's $ABCD. A region that has stopped looking
    like padding means the image is not the dump these addresses were
    read off, and the build must stop rather than compensate into it.
    """
    blk = img[lo - REGION_BASE : hi - REGION_BASE]
    if len(blk) < MIN_SPARE:
        return False
    return all(blk[i] == blk[i % 2] for i in range(len(blk)))


def plan_fixups(img):
    """Each pass as (first address, size, even fixup, odd fixup).

    CHOSEN ONCE, from the staged image, because a fixup write turns a
    filler byte into something that is no longer filler. Searching again
    after each patch would walk the choice back down the run and leave a
    trail of modified bytes behind it; deciding up front means every
    patch in a pass adjusts the same pair.

    The pair is the last even/odd one in the pass's declared spare
    region. SPARE says where that is and why it is spare; this only
    checks the image still agrees.
    """
    out = []
    for start, end, count in read_entries(img):
        size = count * 2
        addr = start
        while addr <= end:
            if addr not in SPARE:
                fail(
                    f"pass ${addr:06X} has no declared spare region. Add "
                    f"one to SPARE with the evidence that nothing reads "
                    f"it; do NOT go back to searching for filler"
                )
            lo, hi, why = SPARE[addr]
            if lo < addr or hi > addr + size:
                fail(
                    f"pass ${addr:06X}'s spare region ${lo:06X}-${hi:06X} "
                    f"is not inside it"
                )
            if not is_pad(img, lo, hi):
                fail(
                    f"${lo:06X}-${hi:06X} no longer reads as padding, so "
                    f"it is not the region SPARE describes ({why}). The "
                    f"image is not the dump those addresses came from"
                )
            # The first byte has to be EVEN: the two accumulators are the
            # even and odd streams, not an arbitrary adjacent pair.
            even = (hi - 2) & ~1
            if even < lo:
                fail(f"${lo:06X}-${hi:06X} is too small for a fixup pair")
            print(
                f"substitute: pass ${addr:06X} fixups ${even:06X}/"
                f"${even + 1:06X}, in declared spare ${lo:06X}-${hi:06X}"
            )
            out.append((addr, size, even, even + 1))
            addr += size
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


def read_redirects(path, into):
    """Append the FROM=TO lines of `path` to `into`.

    A FILE RATHER THAN FLAGS, because a shim's address is a LINKER
    OUTPUT. It falls out of how many shims there are and how big each
    one is, so writing it on a command line - or in a table anywhere -
    records a consequence as though it were a choice, and goes stale
    silently the first time a shim changes size. The ELF knows, and the
    shim's own NAME carries the ROM address it stands in for, so `nm`
    yields both halves of every redirect with nothing written by hand.
    """
    with open(path, encoding="utf-8") as handle:
        for n, line in enumerate(handle, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            if "=" not in line:
                fail(f"{path}:{n} wants FROM=TO, got {line!r}")
            into.append(line)
    if not into:
        # NO REDIRECTS IS A VALID STATE, not a forgotten shim. With the
        # ports moved to old-ports/ the ROM3 image carries none of them,
        # and the image this writes is then Atari's own code with only
        # the checksum passes applied. Refusing it here would fail the
        # baseline for being the baseline.
        #
        # It is announced rather than passed over in silence, because an
        # unpatched image that was MEANT to carry a routine looks
        # exactly like a working one until the game shows otherwise.
        # The count is checked against the ELF's symbols in the Makefile
        # rule that writes this file, which is where a broken spelling
        # or section name can actually be seen.
        print(f"substitute: {path} is empty, so this image is unpatched")


def next_entry(target):
    """The inventory entry above `target`, which bounds an entry patch."""
    best = None
    with open(ROM_FUNCTIONS, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line:
                continue
            addr = int(line.partition(" ")[0], 16)
            if addr > target and (best is None or addr < best):
                best = addr
    return best if best is not None else REGION_BASE + REGION_SIZE


def patch_entry(img, target, dest, fixups):
    """Overwrite the ROM routine's own entry with a JMP to our shim.

    THE BACKSTOP, and the reason it exists is that call-site patching
    enumerates. It rewrites the JSR and JMP operands that name a
    routine, and anything else that reaches the routine is simply
    missed: $158AC was reached by 61 of those AND by five
    `movea.l #$158AC,An` immediates, two of whose routines call through
    the register nine times between them. Those nine calls ran ATARI's
    sound routine in an image that reported the routine as substituted,
    and the comparison could not see it, because it watches the shim
    and those calls never reach it.

    Six bytes of JMP at the entry closes every path at once - direct,
    cached in a register, relative, computed - because they all arrive
    HERE. Atari's body stops being reachable by construction rather
    than by enumeration, which is the invariant worth having: no ROM
    code runs where ours exists.

    IT ALSO LEAVES THE VALUE ALONE, which patching a movea.l would not.
    $253EC loads $158AC into a1 and immediately copies it to d2, so the
    address is data there, not only a call target; rewriting the
    immediate would change program-visible state. Rewriting the entry
    redirects the call and leaves every cached copy of the address
    reading $158AC, which is what the ROM expects to find.
    """
    room = next_entry(target) - target
    if room < JMP_BYTES:
        fail(
            f"${target:05X} has {room} bytes before the next entry, too few "
            f"for a {JMP_BYTES}-byte JMP; substitute it by call site alone"
        )
    at = target - REGION_BASE
    old = bytes(img[at : at + JMP_BYTES])
    new = struct.pack(">HI", JMP_ABS_L, dest)
    img[at : at + JMP_BYTES] = new
    print(f"substitute:   entry ${target:05X} now JMP ${dest:05X}")
    compensate(img, target, old, new, fixups)


def compensate(img, addr, old, new, fixups):
    """Shift the affected pass's fixups by what these bytes changed.

    A byte at an even address feeds the even accumulator and one at an
    odd address the odd, so the two deltas are independent and each
    fixup absorbs its own.

    Any length, not four: a call-site operand is four bytes and an
    entry patch is six, and the arithmetic never cared which.
    """
    n = len(new)
    deven = sum(new[k] - old[k] for k in range(n) if (addr + k) % 2 == 0)
    dodd = sum(new[k] - old[k] for k in range(n) if (addr + k) % 2 == 1)
    for first, size, fe, fo in fixups:
        if first <= addr < first + size:
            if fe in range(addr, addr + n) or fo in range(addr, addr + n):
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
    ap.add_argument(
        "--no-entry-patch",
        action="store_true",
        help="rewrite call sites only, leaving the ROM routine's own entry "
        "intact and its body reachable by any path the scan missed. For "
        "measuring what call-site patching alone covers; not for a build",
    )
    args = ap.parse_args()

    if args.redirects_from:
        read_redirects(args.redirects_from, args.redirect)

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

    # Before any patch, while every filler run is still filler.
    fixups = plan_fixups(img)

    for spec in args.redirect:
        if "=" not in spec:
            ap.error(f"--redirect wants FROM=TO, got {spec!r}")
        lhs, rhs = spec.split("=", 1)
        target = int(lhs, 16)
        dest = int(rhs, 16)
        sites = find_sites(img, target)
        # ZERO DIRECT SITES IS LEGAL WHEN THE ENTRY PATCH IS ON, and
        # $1A8D2 is why this is not a blanket refusal any more: all 23
        # of its callers are `jsr (A4)` against the entry that $26F46
        # loads once, so find_sites answers nothing and the entry JMP
        # catches every one of them. That is the case patch_entry's own
        # docstring was written for.
        #
        # IT STILL FAILS WITH --no-entry-patch, because then nothing at
        # all would be rewritten and the redirect would be a silent
        # no-op. The mirrored oracle asks for exactly that combination,
        # so the refusal has to stay reachable rather than become a
        # warning.
        if not sites and args.no_entry_patch:
            fail(
                f"no direct JSR or JMP to ${target:05X} in the cartridge and "
                f"--no-entry-patch leaves nothing to rewrite"
            )
        if not sites:
            print(
                f"substitute: ${target:05X} -> ${dest:05X}, reached only "
                f"indirectly; the entry JMP is the whole redirect"
            )
        else:
            print(
                f"substitute: ${target:05X} -> ${dest:05X}, {len(sites)} call site(s)"
            )
        for addr, op in sites:
            at = addr + 2 - REGION_BASE
            old = bytes(img[at : at + 4])
            new = struct.pack(">I", dest)
            img[at : at + 4] = new
            kind = "JSR" if op == JSR_ABS_L else "JMP"
            print(f"substitute:   {kind} at ${addr:06X} operand rewritten")
            compensate(img, addr + 2, old, new, fixups)
        # The call sites say how many callers there were, which is worth
        # reporting; the entry patch is what makes the redirect total.
        if not args.no_entry_patch:
            patch_entry(img, target, dest, fixups)

    verify(img, "output")
    with open(args.out, "wb") as fh:
        fh.write(bytes(img))
    print(f"substitute: wrote {args.out} ({len(img)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
