#!/usr/bin/env python3
"""Can this routine be substituted, and what has to be patched for it?

tools/substitute.py rewrites the operand of every direct JSR/JMP abs.l
that names a routine. That is the whole of its reach, and the question
this answers is the one asked before writing a shim: does the routine
HAVE such a call site, and is there any other way the ROM reaches it
that the patch would leave behind?

THE FAILURE THIS EXISTS TO CATCH is a partial redirect. A routine
called both by a direct JSR and by `movea.l #FUN,An` has the JSR
patched and the movea.l left alone, so some calls reach our port and
one reaches Atari's - and nothing says so. The comparison passes,
because the calls it records are the patched ones. Twelve routines in
this ROM are in that state.

WHAT IT REPORTS, per routine:

  sites     direct JSR/JMP abs.l, which substitute.py patches
  movea     `movea.l #FUN,An` immediates, which it does NOT
  bsr       relative calls, which it cannot reach either
  entry     whether six bytes of JMP would fit before the next
            entry, since entry patching is the fallback that
            catches every caller at once

A routine with sites and nothing else is clean. A routine with movea
or bsr as well is a partial redirect waiting to happen. A routine with
no sites at all cannot be substituted by call-site patching.

Usage:
    python3 tools/callsites.py                  # the summary
    python3 tools/callsites.py --all            # every routine
    python3 tools/callsites.py 1AA38 158AC      # these routines
    python3 tools/callsites.py --unpatchable    # only the problems
"""

import argparse
import os
import struct
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM_FUNCTIONS = os.path.join(REPO, "tools", "rom_functions.txt")
ROM_IMAGE = os.path.join(REPO, "atari-assets", "marble_program.bin")

# The cartridge region, as substitute.py carves it.
BASE = 0x10000
SIZE = 0x20000

JSR_ABS_L = 0x4EB9
JMP_ABS_L = 0x4EF9
# movea.l #imm32, An - 0x2x7C with x the register pair's low bit set;
# A0 is 0x207C and each register steps the middle digit by 2.
MOVEA_IMM = {0x207C + 0x200 * n: f"a{n}" for n in range(8)}
# bsr, whose displacement is in the opcode's low byte: zero means a
# word follows, $FF a long, anything else is the byte itself.
BSR_OP = 0x61
BSR_DISP_WORD = 0x00
BSR_DISP_LONG = 0xFF
# Six bytes: the JMP abs.l that entry patching would write.
JMP_BYTES = 6


def load_inventory():
    """{address: name} for every entry Ghidra found."""
    funcs = {}
    with open(ROM_FUNCTIONS, encoding="utf-8") as handle:
        for lineno, line in enumerate(handle, 1):
            line = line.strip()
            if not line:
                continue
            addr, _, name = line.partition(" ")
            try:
                funcs[int(addr, 16)] = name.strip()
            except ValueError:
                sys.exit(f"{ROM_FUNCTIONS}:{lineno}: bad entry {line!r}")
    return funcs


def load_image():
    with open(ROM_IMAGE, "rb") as handle:
        img = handle.read()
    if len(img) < BASE + SIZE:
        sys.exit(f"{ROM_IMAGE} is {len(img)} bytes, too small for the cartridge")
    return img[BASE : BASE + SIZE]


def scan(img, funcs):
    """Every reference to a known entry, by kind.

    One pass, stepping by instruction where an opcode is recognized and
    by a word elsewhere, which is the same walk substitute.py does: an
    operand consumed as part of its instruction cannot be mistaken for
    the opcode of another.
    """
    sites = {a: [] for a in funcs}
    movea = {a: [] for a in funcs}
    bsr = {a: [] for a in funcs}

    i = 0
    while i + 2 <= len(img):
        word = struct.unpack(">H", img[i : i + 2])[0]
        if word in (JSR_ABS_L, JMP_ABS_L) and i + 6 <= len(img):
            target = struct.unpack(">I", img[i + 2 : i + 6])[0]
            if target in funcs:
                kind = "JSR" if word == JSR_ABS_L else "JMP"
                sites[target].append((BASE + i, kind))
                i += 6
                continue
        if word in MOVEA_IMM and i + 6 <= len(img):
            target = struct.unpack(">I", img[i + 2 : i + 6])[0]
            if target in funcs:
                movea[target].append((BASE + i, MOVEA_IMM[word]))
                i += 6
                continue
        if (word >> 8) == BSR_OP:  # bsr, three displacement forms
            disp = word & 0xFF
            if disp == BSR_DISP_WORD and i + 4 <= len(img):
                target = BASE + i + 2 + struct.unpack(">h", img[i + 2 : i + 4])[0]
                step = 4
            elif disp == BSR_DISP_LONG and i + 6 <= len(img):
                target = BASE + i + 2 + struct.unpack(">i", img[i + 2 : i + 6])[0]
                step = 6
            else:
                target = BASE + i + 2 + struct.unpack(">b", bytes([disp]))[0]
                step = 2
            if target in funcs:
                bsr[target].append((BASE + i, "BSR"))
            i += step
            continue
        i += 2
    return sites, movea, bsr


def report(addr, name, refs, room):
    """One routine's line, and the verdict that goes with it."""
    sites, movea, bsr = refs
    bits = [f"${addr:05X} {name:22s}"]
    bits.append(f"sites {len(sites):3d}")
    bits.append(f"movea {len(movea)}")
    bits.append(f"bsr {len(bsr)}")
    bits.append("entry ok " if room >= JMP_BYTES else f"entry {room}B!")
    if not sites and not movea and not bsr:
        verdict = "UNREFERENCED - computed dispatch or dead"
    elif not sites:
        verdict = "NO DIRECT SITE - patch the entry instead"
    elif movea or bsr:
        verdict = f"PARTIAL REDIRECT - {len(movea) + len(bsr)} reference(s) unpatched"
    else:
        verdict = "clean"
    return "  " + "  ".join(bits) + "  " + verdict


def summarize(cart, refs, room):
    """The whole-cartridge counts, which is what the bare command says."""
    sites, movea, bsr = refs
    total = sum(len(sites[a]) for a in cart)
    clean = [a for a in cart if sites[a] and not movea[a] and not bsr[a]]
    partial = [a for a in cart if sites[a] and (movea[a] or bsr[a])]
    nodirect = [a for a in cart if not sites[a]]
    tight = [a for a in cart if room(a) < JMP_BYTES]
    print(f"cartridge routines: {len(cart)}")
    print(f"  clean to substitute by call site: {len(clean)}")
    print(f"  PARTIAL REDIRECT if substituted:  {len(partial)}")
    print(f"  no direct call site at all:       {len(nodirect)}")
    print(f"direct call sites in all:           {total}")
    print(f"entries with under {JMP_BYTES} bytes of room: {len(tight)}")
    if partial:
        print("partial:", " ".join(f"${a:05X}" for a in partial))
    if nodirect:
        print("no site:", " ".join(f"${a:05X}" for a in nodirect))
    if tight:
        print("tight:  ", " ".join(f"${a:05X}" for a in tight))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "routines",
        nargs="*",
        metavar="ADDR",
        help="hex addresses to report on; omit for the summary",
    )
    parser.add_argument(
        "--all", action="store_true", help="a line for every cartridge routine"
    )
    parser.add_argument(
        "--unpatchable",
        action="store_true",
        help="only the routines a call-site patch would get wrong",
    )
    args = parser.parse_args()

    funcs = load_inventory()
    img = load_image()
    sites, movea, bsr = scan(img, funcs)
    cart = sorted(a for a in funcs if a >= BASE)
    nxt = dict(zip(cart, cart[1:]))

    def room(a):
        return nxt.get(a, BASE + SIZE) - a

    chosen = []
    if args.routines:
        for spec in args.routines:
            addr = int(spec.lstrip("$"), 16)
            if addr not in funcs:
                sys.exit(f"${addr:05X} is not an entry in {ROM_FUNCTIONS}")
            chosen.append(addr)
    elif args.all:
        chosen = cart
    elif args.unpatchable:
        chosen = [a for a in cart if not sites[a] or movea[a] or bsr[a]]

    if chosen:
        for addr in chosen:
            refs = (sites[addr], movea[addr], bsr[addr])
            print(report(addr, funcs[addr], refs, room(addr)))
            for off, kind in sites[addr]:
                print(f"      {kind} at ${off:06X}")
            for off, reg in movea[addr]:
                print(f"      movea.l #,{reg} at ${off:06X}  NOT PATCHED")
            for off, kind in bsr[addr]:
                print(f"      {kind} at ${off:06X}  NOT PATCHED")
        return 0

    summarize(cart, (sites, movea, bsr), room)
    return 0


if __name__ == "__main__":
    sys.exit(main())
