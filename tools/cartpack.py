#!/usr/bin/env python3
"""Place .rodata arrays in the holes the data extent frees.

tools/extents.py stops the image carrying Atari's copy of a table we
have transcribed, which leaves holes between the surviving runs. The
holes are where they are, scattered through $1D35F-$251DD, and `ld`
fills an output section and then errors rather than spilling into the
next one, so freeing the space does not by itself let .rodata use it.
Something has to say WHICH array goes in WHICH hole, and that is this.

WHY THIS IS NOT THE LINKER'S JOB: an output section takes every input
section its patterns match, and overflows if they do not fit. There is
no "fill this one until full, then move on". The assignment has to be
computed and written down, and because both the holes and the array
sizes move as the port proceeds, it has to be computed every build.

-fdata-sections is what makes it possible: without it romdata.o hands
the linker 16718 bytes as ONE input section and no hole can take it.

Usage:
    python3 tools/cartpack.py [--out build/cartfill.ld]

Needs build/cart/*.o, so it runs after the objects and before the link.
"""

import argparse
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

import extents  # noqa: E402  (after sys.path)

# The four code holes. A tail stops two bytes short of the next hole's
# start because a fixup sits there: the checksum tool solves those two
# bytes, so a byte of array on one would be overwritten in the shipped
# image. sys1.ld's header has the reasoning.
A1 = (0x100C0, 0x17FFD)
A2 = (0x18000, 0x1D35B)
B1 = (0x251DE, 0x27FFD)
B2 = (0x28000, 0x2FFFD)

# sis_bank_write_at, Atari's thirty bytes, at Atari's address. It is the
# one thing in the cartridge whose address is NOT negotiable: its first
# slapstic transition is a prefetch of its own $2FF5A, so it selects
# nothing anywhere else. sys1.ld places it and asserts both the address
# and the size.
#
# IT IS A CEILING ON B2 AND NOT A SIZE ADDED TO .text_b2, which is the
# distinction this constant exists to hold. The section it replaced,
# .slapswitch, was modeled as a size because it sat immediately above
# the text; this one sits at a fixed address with a gap below it, so
# modeling it as a size would hand the packer the bytes it occupies.
SLAPSTIC_AT = 0x2FF40

# The sections whose bodies name objects one at a time. .text_b2 is the
# catch-all and is measured as the remainder, which is why it is not
# here: parsing `*(.text)` would mean re-deciding what the linker has
# already decided.
NAMED = (".text_a1", ".text_a2", ".text_b1")
TEXT_PATS = (".text", ".text.setup", ".text.atl", ".text.startup")

# objdump -h writes one row per section, "Idx Name Size VMA LMA Off
# Algn", with the flags on the line after. Seven fields, alignment
# last, as a power of two.
HDR_FIELDS = 7
ALIGN_RE = re.compile(r"2\*\*(\d+)")


# Spare bytes left unassigned in every stretch, for the one alignment
# boundary this cannot model: a hole begins wherever Atari's dead bytes
# begin, so its base can be ODD, and `ld` aligns an input section to an
# absolute address while pack() counts offsets from that base. Every
# other boundary IS modeled, because roundup() uses each section's own
# recorded alignment, which is what ld aligns to.
#
# IT IS THE LARGEST ALIGNMENT IN PLAY AND NOT A ROUND NUMBER. A flat 16
# held back 528 bytes across 33 stretches where the holes have 398 of
# real headroom, so the carry that brought the frames and the mob parts
# failed to place by 68 bytes with the space sitting in the guard. All
# 614 arrays ask for 1 or 2, measured, so one boundary is two bytes; an
# array that ever asks for more raises this with it.
def slack_for(arrays):
    return max((align for _s, _sec, _o, align in arrays), default=2)


# A tail is anchored at the TOP of its code hole, and its base is
# aligned down to this so the offsets packed into it keep the alignment
# they were given.
#
# ANCHORED AT THE TOP BECAUSE THE BOTTOM CANNOT BE KNOWN. Where a
# tail begins is where its hole's text ends, and text_sizes measures
# that from the objects, which undercounts the padding the linker puts
# between input sections - by 8, 2 and 44 bytes in A1, B1 and B2 when
# this was first run, each one a section overlap and a failed link.
# Measuring DOWN from the hole's end needs no such estimate: the
# capacity is a claim this makes, and if the text ever grows into the
# claim the linker reports the overlap instead of this guessing wrong.
TAIL_ALIGN = 16

# Held back from every tail's CAPACITY, for the same reason the base is
# measured from the top: text_sizes undercounts, so the hole has less
# spare than it appears to. Anchoring at the top keeps the start safe
# but not the claim, and B2 overran its 300 real bytes by 44 with the
# claim unadjusted. 128 covers the padding the linker puts between the
# input sections of a catch-all holding forty-odd objects.
TAIL_MARGIN = 128

OBJ_RE = re.compile(r"\*(\S+\.o)\(([^)]*)\)")
SEC_RE = re.compile(r"^  (\.[a-z0-9_]+)[^\n{]*\n  \{(.*?)\n  \}", re.S | re.M)


def fail(msg):
    print(f"cartpack: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def obj_sections(build):
    """{object: {section: size}} for every cartridge object."""
    if not os.path.isdir(build):
        fail(f"{build} is missing; build the cartridge objects first")
    out = {}
    for name in sorted(os.listdir(build)):
        if not name.endswith(".o"):
            continue
        txt = subprocess.run(
            ["m68k-none-elf-objdump", "-h", os.path.join(build, name)],
            capture_output=True,
            text=True,
            check=False,
        ).stdout
        out[name] = parse_headers(txt)
    return out


def parse_headers(txt):
    """{section: (size, alignment)} from objdump -h.

    ALIGNMENT AND NOT JUST SIZE. The linker pads between input
    sections, so packing a hole by sizes alone overruns it: the first
    run of this packed A2 to one byte spare and the link would have
    failed on the first array wanting a 4-byte boundary.
    """
    per = {}
    for line in txt.splitlines():
        parts = line.split()
        if len(parts) < HDR_FIELDS or not parts[1].startswith("."):
            continue
        m = ALIGN_RE.fullmatch(parts[HDR_FIELDS - 1])
        if not m:
            continue
        try:
            per[parts[1]] = (int(parts[2], 16), 1 << int(m.group(1)))
        except ValueError:
            continue
    return per


def text_sizes(objs, script):
    """Bytes of text in each of A1, A2, B1 and B2."""
    claims = dict.fromkeys(NAMED, 0)
    for m in SEC_RE.finditer(script):
        sec, body = m.group(1), m.group(2)
        if sec not in claims:
            continue
        for om in OBJ_RE.finditer(body):
            per = objs.get(om.group(1), {})
            for pat in om.group(2).split():
                if pat in TEXT_PATS:
                    claims[sec] += size_of(per, pat)
                elif pat == ".text.*":
                    claims[sec] += sum(
                        v[0]
                        for k, v in per.items()
                        if k.startswith(".text.") and k != ".text"
                    )
    total = sum(
        sum(v[0] for k, v in per.items() if k.startswith(".text"))
        for per in objs.values()
    )
    named = sum(claims.values())
    return claims[".text_a1"], claims[".text_a2"], claims[".text_b1"], (total - named)


def bins_for(objs, script):
    """Every stretch an array may be placed in, as (lo, hi, label).

    A2's stretch is .rodata's own room and is the one that needs no
    naming: whatever is not assigned a hole lands there by the wildcard
    sys1.ld keeps. The three tails are what is left of a code hole once
    its text is in, and `ld` reports an overlap if this is wrong, so a
    mistake here fails the link rather than shipping.
    """
    a1, a2, b1, b2 = text_sizes(objs, script)
    level = sum(size_of(per, ".leveldata") for per in objs.values())
    out = []
    for lo, hi, used, label in (
        (A1[0], A1[1], a1 + level, "a1"),
        (B1[0], B1[1], b1, "b1"),
        # B2 STOPS BELOW sis_bank_write_at rather than at the hole's
        # top. The routine is pinned at SLAPSTIC_AT with a gap under it,
        # so the bytes between there and $2FFFD are not the packer's to
        # give away even though the text ends far below them.
        (B2[0], SLAPSTIC_AT - 1, b2, "b2"),
    ):
        if lo + used + TAIL_MARGIN <= hi:
            out.append((lo + used + TAIL_MARGIN, hi, label))
    _, dead = extents.derive_runs()
    out += [(lo, hi, "hole") for lo, hi, _ in dead]
    return sorted(out), A2[0] + a2


def is_tail(label):
    """A tail is measured down from its hole's end; a hole is exact."""
    return label != "hole"


def rodata_sections(objs):
    """Every .rodata input section, largest first."""
    out = []
    for obj, per in objs.items():
        for sec, (size, align) in per.items():
            if sec.startswith(".rodata") and size:
                out.append((size, sec, obj, align))
    out.sort(key=lambda r: (-r[0], r[1], r[2]))
    return out


def size_of(per, sec):
    """One section's size, 0 if the object has none."""
    return per.get(sec, (0, 1))[0]


def roundup(value, align):
    return (value + align - 1) // align * align


def pack(arrays, slots, a2_room, slack):
    """Move the fewest arrays that make .rodata fit; (placed, spare).

    MOVE BY BYTES, NOT BY COUNT. Only the overflow has to leave A2, and
    moving the largest arrays clears it with the fewest named lines: an
    earlier version filled A2 greedily instead and named 145 arrays to
    shift the same bytes. Whatever is not placed here is left to
    .rodata's wildcard and needs no line at all.

    First fit over the stretches in address order, each array aligned
    the way the linker will align it.
    """
    total = sum(a for a, _, _, _ in arrays)
    need = total - (a2_room - slack)
    if need <= 0:
        return {}, a2_room - total
    room = {}
    at = {}
    for i, (lo, hi, _) in enumerate(slots):
        room[i] = hi - lo + 1 - slack
        at[i] = 0
    placed = {}
    moved = 0
    for size, sec, obj, align in arrays:
        if moved >= need:
            break
        for i in range(len(slots)):
            off = roundup(at[i], align)
            if off + size <= room[i]:
                placed.setdefault(i, []).append((off, size, sec, obj))
                at[i] = off + size
                moved += size
                break
    if moved < need:
        spare = [room[i] - at[i] for i in range(len(slots))]
        fail(
            f"{need} bytes must leave .rodata and only {moved} could be "
            f"placed; {sum(spare)} bytes free across {len(slots)} "
            f"stretch(es), largest {max(spare) if spare else 0}"
        )
    return placed, a2_room - (total - moved)


def emit(slots, placed, path):
    """One output section per filled stretch."""
    lines = [
        "/* Generated by tools/cartpack.py -- do not edit.",
        " * Arrays placed in the holes tools/extents.py frees, and in",
        " * what is left of each code hole once its text is in. Declared",
        " * BEFORE .rodata because the linker gives an input section to",
        " * the first output section that matches, and .rodata's",
        " * wildcard would otherwise take them all. */",
        "",
    ]
    for i, (lo, hi, label) in enumerate(slots):
        entries = placed.get(i)
        if not entries:
            continue
        span = max(off + size for off, size, _, _ in entries)
        if is_tail(label):
            # Measured DOWN from the hole's end, so the start never
            # rests on an estimate of where this hole's text stops.
            base = (hi + 1 - span) // TAIL_ALIGN * TAIL_ALIGN
            base = max(base, lo)
        else:
            base = lo
        lines += [
            f"  /* {label} ${lo:05X}-${hi:05X}, {hi - lo + 1} bytes; "
            f"{len(entries)} array(s), {span} bytes at ${base:05X} */",
            f"  .cartfill_{base:05x} 0x{base:X} :",
            "  {",
        ]
        lines += [f"    *{obj}({sec})" for _, _, sec, obj in entries]
        lines += ["  } > CART", ""]
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build", default=os.path.join(REPO, "build", "cart"))
    ap.add_argument("--out", default=os.path.join(REPO, "build", "cartfill.ld"))
    args = ap.parse_args()

    objs = obj_sections(args.build)
    with open(os.path.join(REPO, "sys1.ld"), encoding="utf-8") as fh:
        script = fh.read()
    slots, rodata_at = bins_for(objs, script)
    a2_room = A2[1] - rodata_at + 1
    arrays = rodata_sections(objs)
    slack = slack_for(arrays)
    placed, a2_left = pack(arrays, slots, a2_room, slack)

    moved = sum(len(v) for v in placed.values())
    bytes_moved = sum(size for secs in placed.values() for _, size, _, _ in secs)
    emit(slots, placed, args.out)
    print(
        f"cartpack: {len(arrays)} array(s), "
        f"{sum(a for a, _, _, _ in arrays)} bytes; {moved} array(s) "
        f"({bytes_moved} bytes) placed in {len(placed)} stretch(es); "
        f".rodata at ${rodata_at:05X} with {a2_left} of {a2_room} "
        f"spare, {slack} held back per stretch"
    )


if __name__ == "__main__":
    main()
