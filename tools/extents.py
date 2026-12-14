#!/usr/bin/env python3
"""Extract the cartridge data runs our code cannot replace.

Most of the cartridge is code we port. Some of it is DATA - pointer
tables, record blobs, string tables - that routines reach by computed
base-plus-index, so it has to sit at the address the ROM put it. There
is nothing to port: the bytes are the behaviour.

tools/dualrun.py measures which runs those are. This script cuts them
out of the staged image and writes one file per run into atari-assets/,
which is gitignored: the dumps never enter the repo, exactly as
tools/roms.py arranges for the chip images. src/cartdata.S then
.incbin's them and sys1.ld places each at its own address.

Only the runs the port actually needs are listed. Adding another is a
line in RUNS plus a section in cartdata.S and sys1.ld - keeping the
list short keeps the code's share of $10000-$2FFFF as large as
possible, and our code is bigger than the ROM's.

Usage:
    python3 tools/extents.py [--image PATH] [--out DIR]

Needs atari-assets/marble_program.bin, which tools/roms.py writes.
"""

import argparse
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (lo, hi) INCLUSIVE, as tools/dualrun.py reports them.
#
# $1D35F-$251DD is the big one and the only one the cold boot needs:
# it carries $26B2A's table of $C3 destination pointers at $20534,
# its level slice at $1FC10 and the fixed tail at $1FBD0, plus the
# $22A1A and $228E2 descriptors bios_dereg dereferences.
RUNS = [
    (0x1D35F, 0x251DD),
]

# RELOCATABLE runs. These carry pointers INTO THEMSELVES, so a verbatim
# cut would only work at its original address - and ours is occupied by
# code. Emitted as assembler instead: every long whose value lands back
# inside the run becomes `<symbol> + (value - lo)`, so the linker places
# the blob wherever there is room and fixes the pointers. Everything
# else is copied byte for byte, including pointers to the $80000
# Slapstic window, which are hardware addresses and not array offsets.
#
# $2BE00-$2FF27 is the level data: a six-entry pointer table at $2BE00,
# the six $2E-byte descriptors it names, and the terrain tables those
# reach. Bounded above by code - tools/rom_functions.txt lists nothing
# between $2BC5C and $2FF28, and $2FF28/$2FF40/$2FFB8 sit above the
# data at the top of the cartridge.
#
# Pointers here are 2-ALIGNED, not 4: the first descriptor is at $2BEE2
# and its pointer fields land on $2BEEA and friends. A false positive
# would need its high word to read $0002, and a scan landing two bytes
# into a real pointer reads the PREVIOUS pointer's low word up there
# instead, so the shifted reads do not qualify.
# LEVEL 6 IS LEFT OUT, which is what makes this fit at all. The six
# descriptors sit at $2BEE2, $2C54C, $2CD9E, $2D648, $2DE1E and
# $2E790, and the data does NOT interleave: of the 206 in-blob
# pointers below $2E790, exactly one points at or above it - $2BE14,
# which is the table's own sixth entry. So the run can be cut there
# and nothing the first five levels reach is lost.
#
# That one slot still has to say something. It is patched to the
# level-1 record rather than zeroed, so a level word that ever
# selects six lands on a playable level instead of dereferencing
# null.
#
# LEVELS 5 AND 6 ARE LEFT OUT. Attract mode only ever shows 1 and 2,
# so the records above level 4 buy nothing until a round chain can
# reach them, and the image has no room to spare: sixty bytes of
# board wiring was enough to push this blob into the $17FFE fixup,
# because A1 is the only region with a hole big enough to hold it.
# Cutting at $2DE1E returns 2418 bytes.
#
# Both abandoned table slots are patched to the level-1 record rather
# than zeroed, so a level word that ever selects five or six lands on
# a playable level instead of dereferencing null.
#
# verify_no_dangling is what makes cutting lower safe rather than
# hopeful: a kept pointer aimed into the dropped bytes would be
# emitted verbatim, as an absolute address into data the image no
# longer carries.
#
# (lo, hi, symbol, [(offset, target_offset), ...])
RELOC_RUNS = [
    (0x2BE00, 0x2DE1D, "sis_level_data", [(0x10, 0xE2), (0x14, 0xE2)]),
]

# Where the level data actually ends in the ROM, so the cut above can
# be checked against what it discards.
LEVEL_DATA_END = 0x2FF27

IMAGE_SIZE = 0x88000


def fail(msg):
    print(f"extents: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def be32(buf, at):
    return int.from_bytes(buf[at : at + 4], "big")


def verify_no_dangling(img, run, name):
    """Nothing kept may point into the part of the run that was cut.

    emit_reloc only relocates a long landing INSIDE [lo, hi]. One
    aimed past `hi` is not a pointer it recognises, so it is copied
    verbatim - an absolute address into bytes the image no longer
    carries, and nothing says so until the game follows it. Cutting a
    run shorter is only safe while this finds nothing.

    LEVEL_DATA_END is where the data actually ends, so everything
    between `hi` and it is what this cut discards. Patched slots are
    exempt: they are the ones deliberately repointed.
    """
    lo, hi, _, patches = run
    drop_to = LEVEL_DATA_END
    if drop_to <= hi:
        return
    fix = dict(patches)
    bad = []
    i = 0
    while lo + i <= hi - 3:
        if i not in fix and i % 2 == 0:
            v = be32(img, lo + i)
            if hi < v <= drop_to:
                bad.append((lo + i, v))
        i += 2
    if bad:
        where = ", ".join(f"${a:05X}->${v:05X}" for a, v in bad[:6])
        fail(
            f"{os.path.basename(name)}: {len(bad)} kept pointer(s) aim "
            f"into the dropped ${hi + 1:05X}-${drop_to:05X}: {where}"
        )


def verify_rebuild(blob, lo, hi, patches, name):
    """Rebuild the blob from the decisions emit_reloc just made.

    Each reloc back as lo + delta, every other byte verbatim, and the
    result required byte for byte. That catches an encoding bug, a
    dropped raw run or a mis-flushed chunk without needing the
    assembler.

    It does NOT catch a false positive. A non-pointer long that
    happens to land in range rebuilds identically here and only goes
    wrong once the blob is placed somewhere other than `lo`. The
    guard against that is the alignment argument in RELOC_RUNS, and
    the proof is the game running with the blob moved.
    """
    fix = dict(patches)
    rebuilt = bytearray()
    i = 0
    while i < len(blob):
        if i in fix:
            rebuilt += (lo + fix[i]).to_bytes(4, "big")
            i += 4
            continue
        if i + 4 <= len(blob) and i % 2 == 0:
            v = be32(blob, i)
            if lo <= v <= hi:
                rebuilt += v.to_bytes(4, "big")
                i += 4
                continue
        rebuilt.append(blob[i])
        i += 1
    want = bytearray(blob)
    for at, target in patches:
        want[at : at + 4] = (lo + target).to_bytes(4, "big")
    if bytes(rebuilt) != bytes(want):
        fail(f"{os.path.basename(name)} does not rebuild its source")


def emit_reloc(img, run, out):
    """Write one relocatable run as assembler; return (bytes, relocs).

    Walks 2-aligned, because that is the alignment the pointers
    actually have. A long landing inside [lo, hi] becomes a
    symbol-relative expression and consumes four bytes; anything else
    emits one byte and advances two... no: one byte and advances ONE,
    so a pointer starting on the next odd boundary is still seen.

    `run` is one RELOC_RUNS entry, passed whole rather than spread:
    the four fields travel together everywhere they go.
    """
    lo, hi, sym, patches = run
    blob = img[lo : hi + 1]
    name = os.path.join(out, f"level_{lo:05x}.S")
    relocs = 0
    i = 0
    lines = [
        "| Generated by tools/extents.py. Do not edit, do not commit:",
        "| this is ROM data and atari-assets/ is gitignored.",
        "|",
        f"| Run ${lo:05X}-${hi:05X}, relocated against {sym}. Every long",
        "| pointing back inside the run is emitted symbol-relative so the",
        "| linker can place this anywhere; everything else is verbatim.",
        "",
        f"    .global {sym}",
        f"{sym}:",
    ]
    raw = []

    def flush():
        while raw:
            chunk = raw[:16]
            del raw[:16]
            lines.append("    .byte " + ",".join(f"0x{b:02x}" for b in chunk))

    fix = dict(patches)
    while i < len(blob):
        if i in fix:
            flush()
            lines.append(
                f"    .long {sym} + 0x{fix[i]:x}  | patched, was ${be32(blob, i):05X}"
            )
            relocs += 1
            i += 4
            continue
        if i + 4 <= len(blob) and i % 2 == 0:
            v = be32(blob, i)
            if lo <= v <= hi:
                flush()
                lines.append(f"    .long {sym} + 0x{v - lo:x}")
                relocs += 1
                i += 4
                continue
        raw.append(blob[i])
        i += 1
    flush()
    lines.append("")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))

    verify_no_dangling(img, run, name)
    verify_rebuild(blob, lo, hi, patches, name)
    return len(blob), relocs, name


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--image",
        default=os.path.join(REPO, "atari-assets", "marble_program.bin"),
        help="the unified image tools/roms.py writes",
    )
    ap.add_argument(
        "--out",
        default=os.path.join(REPO, "atari-assets"),
        help="directory to write the run files into",
    )
    args = ap.parse_args()

    if not os.path.exists(args.image):
        fail(f"{args.image} is missing; run python3 tools/roms.py first")
    with open(args.image, "rb") as fh:
        img = fh.read()
    if len(img) != IMAGE_SIZE:
        fail(f"{args.image} is {len(img)} bytes, want {IMAGE_SIZE}")

    os.makedirs(args.out, exist_ok=True)
    total = 0
    for lo, hi in RUNS:
        size = hi - lo + 1
        name = os.path.join(args.out, f"extent_{lo:05x}.bin")
        with open(name, "wb") as fh:
            fh.write(img[lo : hi + 1])
        total += size
        print(
            f"extents: ${lo:05X}-${hi:05X}  {size:6d} bytes  -> "
            f"{os.path.basename(name)}"
        )
    print(f"extents: {len(RUNS)} run(s), {total} bytes")

    for run in RELOC_RUNS:
        size, relocs, name = emit_reloc(img, run, args.out)
        print(
            f"extents: ${run[0]:05X}-${run[1]:05X}  {size:6d} bytes  "
            f"{relocs:4d} relocs -> {os.path.basename(name)}"
        )


if __name__ == "__main__":
    main()
