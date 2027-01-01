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
import glob
import json
import os
import pathlib
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

import memmap  # noqa: E402  (after sys.path)

# (lo, hi) INCLUSIVE, as tools/dualrun.py reports them.
#
# $1D35F-$251DD is the big one and the only one the cold boot needs:
# it carries $26B2A's table of $C3 destination pointers at $20534,
# its level slice at $1FC10 and the fixed tail at $1FBD0, plus the
# $22A1A and $228E2 descriptors bios_dereg dereferences.
#
# AND ALL OF THE TEXT, which is worth spelling out because it is the
# largest single thing in here and it has been mistaken for a gap:
# $22852-$2398B is 133 twelve-byte descriptors, then fourteen longs at
# $22E8E that name a STRING rather than a descriptor, then 150
# NUL-terminated strings. Every byte of it is inside this run, so the
# whole-program image already carries it at Atari's own addresses and
# nothing about it is still read out of Atari's chips once sys1.ld
# links. romset-mod is the exception and not a gap: there ROM3 is a
# third bank and ROM1/ROM2 are genuine, by construction.
#
# A DESCRIPTOR IS HANDED TO BIOS $142 BY ITS ADDRESS; $2A3C stores
# that address into a registration table in work RAM and $2ABC reads it
# back and follows both the +$2 string pointer and the +$8 link. The
# BIOS is motherboard ROM this port does not replace.
#
# THAT DOES NOT PIN THE DATA TO ATARI'S ADDRESS, and this comment used
# to say it did - "a C array is the wrong shape for this one,
# PERMANENTLY". That was wrong twice over:
#   - on the board a C array's address IS a 32-bit value. It fits the
#     registration cell exactly, the BIOS follows a pointer to wherever
#     the array lives, and nothing requires $22852
#   - the eight-against-four-byte problem is the HOST MODEL only, where
#     a native pointer does not fit a four-byte cell. SIS_OFF answers
#     that and already exists
# Checked 2026-12-30: of the pointers anywhere in the image aiming at
# sis_gameover_desc, sis_contmsg, sis_cointext, sis_readystr,
# sis_creditsdesc_a and sis_faultdesc, every one is in the cartridge
# and none in the BIOS - and the cartridge is our C now.
#
# So converting this region is ordinary work, not a thing to refuse.
# tools/romdata.py's emit_textstr already carries twenty of the strings
# src/ reaches. What the cut above still answers for is the data the
# COLD BOOT needs before any of our code runs.
#
# THREE THINGS THE REGION'S SHAPE HIDES, each of which cost a wrong
# reading first:
#   - the fourteen longs sit immediately after the last descriptor and
#     look exactly like a descriptor's text field, so a twelve-byte
#     walk sized from the region alone runs straight through them
#   - five pointer tables OUTSIDE the region hold descriptor
#     addresses: sis_coinrule $23C04, sis_roundhud $1F15E,
#     sis_roundbonus $1F176, the chase text $242AA and sis_sidelabel
#     $1EEF0. THE FIRST TWO ABUT AND ARE EASY TO READ AS ONE: both are
#     six longs for the same six levels, sis_roundhud's the
#     "PRACTICE RACE:" lines and sis_roundbonus's the bare "PRACTICE"
#     names, so taking the pair for one twelve-long table indexes a
#     different string than it meant to. $10504 reads both, four
#     instructions apart at $10958 and $1096E
#   - sis_sidelabel is TWO LEVELS DEEP: its longs are the addresses of
#     two of $22E8E's longs, because $286B0 takes a table and
#     dereferences twice
# THE EXTENT dualrun.py measured. WHAT OF IT THE IMAGE CARRIES IS
# DERIVED AND NOT LISTED HERE: derive_runs subtracts every cell whose
# bytes a C array already holds, so carrying one more table shrinks the
# extent with no edit to this file, to cartdata.S or to sys1.ld. The
# end state of the port is an extent of nothing, and a hand-kept list
# would have to be walked there by hand.
EXTENT = (0x1D35F, 0x251DD)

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
# ALL SIX LEVELS, which this did not always carry. The six descriptors
# sit at $2BEE2, $2C54C, $2CD9E, $2D648, $2DE1E and $2E790, and the run
# was cut at $2DE1E for a long time: levels 5 and 6 were dropped and the
# table's fifth and sixth slots patched to the level-1 record, so that a
# level word selecting either landed on a playable level instead of
# dereferencing null.
#
# THE REASON WAS SPACE AND THE SPACE IS NO LONGER SHORT. The note here
# said "the image has no room to spare", from when sixty bytes of board
# wiring was enough to push this blob into the $17FFE fixup. That is
# settled, so the cut and both patches are gone and the run reaches
# $2FF27, where the data actually ends.
#
# WHAT THE CUT COST IS MEASURABLE, AND IT IS WHY THE PATCHES EXISTED:
# scanning every 2-aligned position for a long that lands back inside
# the run finds 164 in-blob and 128 bank-window pointers when the run
# stops at $2DE1D, and TWO DANGLING - $2BE10 and $2BE14, the two slots.
# At $2FF27 it finds 354 in-blob, 216 bank-window and none dangling, so
# the patches are not merely unnecessary now, there is nothing left for
# them to point around.
#
# verify_no_dangling stays and is what made cutting safe rather than
# hopeful: a kept pointer aimed into the dropped bytes would be emitted
# verbatim, as an absolute address into data the image no longer
# carried. With nothing dropped it has nothing to find, which is the
# answer it should give.
#
# (lo, hi, symbol, [(offset, target_offset), ...])
#
# EMPTY SINCE ALL SIX LEVELS WERE TRANSCRIBED. $2BE00-$2FF27 was here,
# emitted as level_2be00.S and included by src/cartdata.S. romdata.py
# now writes the same terrain as C arrays, so keeping both gave the
# whole-program link two definitions of sis_level_data and of
# sis_tile_pens, and the image carried 16,680 bytes of Atari's bytes
# beside our own copy of them. sys1.ld places our .leveldata where this
# run used to sit.
#
# THE MACHINERY BELOW IS KEPT AND IS CURRENTLY UNREACHED. It is the
# only thing that can relocate a data run, and the next run needing one
# wants it; with no entries it does nothing, which is the honest state
# rather than a check that cannot fail.
RELOC_RUNS = []

# MORE THAN ONE TABLE LIVES IN THE RUN, and the port reaches each as a
# global rather than through the first one plus an offset. Atari's code
# reaches them by literal - $1358E does `addi.l #$2BE18,D1` - and a
# literal cannot follow a relocated symbol, so each table the port
# names gets its own label here and src/ declares it extern.
#
# NAME THE EDIT THAT MAKES THIS FAIL: drop a label and the
# whole-program link has an undefined reference from whichever file
# declares it.
#
# {run_lo: [(offset, symbol), ...]}
# Empty with RELOC_RUNS: sis_tile_pens was the one label, and
# romdata.py has carried it since the pen table was transcribed.
RUN_LABELS = {}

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
    labels = {}
    for off, label in RUN_LABELS.get(lo, []):
        labels.setdefault(off, []).append(label)
    while i < len(blob):
        if i in labels:
            flush()
            for label in labels[i]:
                lines.append(f"    .global {label}")
                lines.append(f"{label}:")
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


# A LINKAGE ASSERTION IS NOT A READ, and nor is a comment. This is
# tools/romcells.py's ASSERT_RE and the rule has to be the same one: a
# transcribed table keeps SIS_CT_ASSERT(SIS_ORITAB_ADDR == 0x24ADEu) to
# hold the array to Atari's address, and counting that as a read would
# keep the table's bytes in the extent forever. Four cells were kept
# that way before this matched romcells - sis_ringoffs, sis_interptab,
# sis_oritab and sis_oribias, 157 bytes between them.
ASSERT_RE = re.compile(r"SIS_CT_ASSERT|^\s*\*|^\s*/\*|^\s*//")
MACRO_RE = re.compile(r"SIS_[A-Z0-9_]+_ADDR")


def src_macros():
    """Every SIS_*_ADDR src/ actually reads a cell through.

    THE SPELLING IS THE READ. A cell our C reaches, it reaches through
    this macro - a literal cartridge address in src/ is barred and the
    audit catches one - so a macro absent from every line of src/ is a
    cell nothing in our image can name.
    """
    out = subprocess.run(
        ["grep", "-rhE", r"SIS_[A-Z0-9_]+_ADDR", os.path.join(REPO, "src")],
        capture_output=True,
        text=True,
        check=False,
    ).stdout
    macros = set()
    for line in out.splitlines():
        if ASSERT_RE.search(line):
            continue
        macros.update(MACRO_RE.findall(line))
    return macros


def src_externs():
    r"""Every sis_* name declared extern in src/, C or assembler.

    A DECLARATION IS READ TO ITS SEMICOLON, not to its newline. The
    first version of this grepped for `^\s*extern\s` and took the names
    off that line, which cannot see a declaration whose type and name
    are on separate lines:

        extern const struct sis_script_entry *const
            sis_script_levels[SIS_SCRIPT_LEVELS];

    Both sis_script_levels and sis_script_subtabs are written that way,
    so both read as undeclared and their cells stayed in the extent
    while the arrays were generated, linked and read. The failure is
    silent in the direction that costs bytes: a missed extern can only
    keep a cell, never drop one.
    """
    names = set()
    for path in sorted(pathlib.Path(REPO, "src").rglob("*")):
        if path.suffix not in (".c", ".h", ".S", ".s"):
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for decl in re.findall(r"^[ \t]*extern\s[^;]*;", text, re.MULTILINE):
            names.update(re.findall(r"\b(sis_\w+)\b", decl))
    return names


def declared_names():
    """Every cell name our own C declares, wherever the declaration is.

    src_externs() walks src/ and is deliberately literal about it. The
    record tables are declared in the GENERATED recmap.h instead, beside
    the record array each one names, because that is where the binding
    and the count already live - so a tool asking "does our C declare
    this?" has to ask both. Two tools asked only the first and both
    reported five carried tables as unrecovered.
    """
    return src_externs() | memmap.RECORD_TABLES_CARRIED


def recovered_cells():
    """The extent's cells a C array holds and no src/ line still reads.

    TWO CONDITIONS AND BOTH ARE NEEDED. Carried alone is not enough: a
    table can be transcribed into romdata.py and still be read out of
    Atari's bytes at its old address, which is exactly what the chase
    text did for weeks. Unread alone is not enough either - that is
    most of the extent, and dropping bytes nothing has gotten round to
    reading yet would lose data we have not recovered.
    """
    macros = src_macros()
    declared = declared_names()
    lo, hi = EXTENT
    out = []
    for row in memmap.CELLS:
        name, addr, length = row[0], row[1], row[2]
        if not lo <= addr <= hi:
            continue
        carried = memmap.PORTED_ROMDATA.get(name) is not None
        if not (carried or name in declared):
            continue
        if (name.upper() + "_ADDR") in macros:
            continue
        out.append((addr, addr + length - 1, name))
    out.sort()
    return out


# SPANS A GENERATOR EMITS AND THE CARTRIDGE STILL CARRIES, with the
# bytes each one doubles. Every entry here is a generator whose total is
# spread over regions it does not state separately: sis_crossing reports
# 600 bytes from $1EB16, but sis_pf_rowbase sits at $1EB3A inside that
# range, so the lists are placed apart and the base plus the total is
# not the span. Claiming one of these means going to the emitter for its
# real regions, not arithmetic on the report.
#
# THE NUMBERS ARE THE POINT. check_spans fails when a span not listed
# here is doubled, when a listed one changes size, or when a listed one
# stops being doubled - that last is a claim landing, and the entry goes.
# It has already earned its keep: sis_crossing's reported range covers
# $1ECEA, so converting sis_steps took 32 bytes off its count and the
# check failed with both numbers rather than quietly agreeing.
UNCLAIMED = {
    "sis_scenepal": 96,
    "sis_crossing": 36,
    "sis_birdspawn": 30,
    "sis_gridstep": 28,
    "sis_actspawn": 24,
    "sis_rlink_word": 3,
}


def check_spans(runs):
    """Every generated span the image still carries, against UNCLAIMED.

    WHY THE PROSE AND NOT THE MANIFEST. The manifest says what a
    generator claimed; this has to catch the spans it did not, and the
    only other place an emitter states its range is the line it prints
    under --check. Parsing that is too weak to carve by - a generator
    that fails prints nothing - but it is exactly strong enough to
    notice a span nobody claimed. So this is a gate leg and the image
    build does not depend on it.
    """
    import whatis

    got = whatis.generator_spans()
    spans = got[0] if isinstance(got, tuple) else got
    if not spans:
        fail("no generator reported a span, so this check proves nothing")

    carried = set()
    for lo, hi in runs:
        carried.update(range(lo, hi + 1))

    doubled = {}
    for name, _lo, _hi, line in spans:
        rng = re.search(r"\$([0-9A-F]{4,5})\.\.\$([0-9A-F]{4,5})", line)
        if rng:
            lo, hi = int(rng.group(1), 16), int(rng.group(2), 16)
        else:
            base = re.search(r"\$([0-9A-F]{4,5})", line)
            count = re.search(r"(\d+) bytes", line)
            if not base or not count:
                continue
            lo = int(base.group(1), 16)
            hi = lo + int(count.group(1)) - 1
        n = len(set(range(lo, hi + 1)) & carried)
        if n:
            doubled[name] = max(doubled.get(name, 0), n)

    bad = []
    for name, n in sorted(doubled.items()):
        if name not in UNCLAIMED:
            bad.append(
                f"{name} emits {n} byte(s) the cartridge also carries as "
                f"Atari's, so the image holds both copies; claim the span "
                f"in the emitter or add it to UNCLAIMED"
            )
        elif UNCLAIMED[name] != n:
            bad.append(f"{name} doubles {n} byte(s), UNCLAIMED says {UNCLAIMED[name]}")
    for name in sorted(set(UNCLAIMED) - set(doubled)):
        bad.append(
            f"{name} is in UNCLAIMED but doubles nothing now, so the entry "
            f"is stale and should go"
        )
    if bad:
        fail("; ".join(bad))
    total = sum(doubled.values())
    print(
        f"extents: {len(doubled)} generated span(s) still doubled, "
        f"{total} byte(s), all of them listed"
    )


def recovered_spans():
    """The bytes a generator says its C replaces; (lo, hi, name).

    WHY A MANIFEST AND NOT A CELL ROW. A generator is the only thing
    that knows which of Atari's bytes its array stands for, and plenty
    of those spans have no cell row: sis_sightcol covers $1E0D6..$1EA29
    and is named by no row at all, and sis_rectab's row covers the
    80-byte table at $20AE4 while the emitter also tiles the 408 bytes
    of records below it. recovered_cells() asks the map, so it could not
    see either, and the cartridge shipped both copies - 5785 bytes of
    the 9689 it carried, measured before this existed.

    THE SAME TWO CONDITIONS STILL APPLY. The generator's own verify
    stands in for "carried": it ran before it wrote the manifest, and
    romdata.py and scriptgen.py both fail rather than write a span they
    could not reproduce. "Unread" is checked here, against every cell a
    claimed span contains, so claiming a span src/ still reads through
    SIS_*_ADDR carves nothing and says why.
    """
    macros = src_macros()
    read_at = {row[1] for row in memmap.CELLS if (row[0].upper() + "_ADDR") in macros}
    lo, hi = EXTENT
    out = []
    for path in sorted(glob.glob(os.path.join(REPO, "build", "spans_*.json"))):
        with open(path, encoding="utf-8") as fh:
            doc = json.load(fh)
        for span in doc.get("spans", []):
            s_lo, s_hi, name = span["lo"], span["hi"], span["name"]
            if not (lo <= s_lo and s_hi <= hi):
                continue
            still = sorted(a for a in read_at if s_lo <= a <= s_hi)
            if still:
                where = ", ".join(f"${a:05X}" for a in still)
                print(
                    f"extents: {name} claims ${s_lo:05X}..${s_hi:05X} but src/ "
                    f"still reads {where} through a SIS_*_ADDR macro, so the "
                    f"bytes stay",
                    file=sys.stderr,
                )
                continue
            out.append((s_lo, s_hi, name))
    out.sort()
    return out


def derive_runs():
    """The extent minus its recovered cells; (runs, dead spans).

    Adjacent cells merge into one span, so the runs are the gaps
    between the merged spans. A run is emitted at its own absolute
    address, which is why carving changes no offset anywhere: every
    table our code still reaches by SIS_*_ADDR stays exactly where it
    is, and a hole is bytes the image no longer carries.
    """
    dead = []
    for addr, end, name in sorted(recovered_cells() + recovered_spans()):
        if dead and addr <= dead[-1][1] + 1:
            dead[-1][1] = max(dead[-1][1], end)
            dead[-1][2].append(name)
        else:
            dead.append([addr, end, [name]])

    lo, hi = EXTENT
    runs = []
    at = lo
    for span_lo, span_hi, _ in dead:
        if span_lo > at:
            runs.append((at, span_lo - 1))
        at = max(at, span_hi + 1)
    if at <= hi:
        runs.append((at, hi))
    return runs, dead


def verify_runs_cover_reads(runs):
    """Every cell src/ still reads must survive the carve WHOLE.

    recovered_cells already skips a cell src/ reads, so a read cell
    cannot be carved outright and this is not what catches that. WHAT
    IT CATCHES IS A PARTIAL CARVE: cells are declared independently and
    a length is often the documented indexing rather than a measured
    extent, so widening one can run it into a neighbor that has been
    recovered. The bytes under the overlap would not be in the image
    and nothing else would say so.

    NAME THE EDIT THAT MAKES THIS FAIL: widen sis_steps in memmap.py
    from 32 bytes to 130. It is read through SIS_STEPS_ADDR and sits at
    the top of the run ending $1ED61, so 130 bytes reach into the hole
    that starts at $1ED62 and this reports it by name. Verified
    2026-12-30, with the off-by-one in derive_runs as the companion
    check on verify_runs_partition.
    """
    macros = src_macros()
    lo, hi = EXTENT
    bad = []
    for row in memmap.CELLS:
        name, addr, length = row[0], row[1], row[2]
        if not lo <= addr <= hi:
            continue
        if (name.upper() + "_ADDR") not in macros:
            continue
        if not any(r_lo <= addr and addr + length - 1 <= r_hi for r_lo, r_hi in runs):
            bad.append((name, addr))
    if bad:
        where = ", ".join(f"{n} ${a:05X}" for n, a in bad[:6])
        fail(f"{len(bad)} cell(s) src/ reads fall outside the kept runs: {where}")


def verify_runs_partition(runs, dead):
    """The runs and the dead spans must tile the extent exactly.

    An off-by-one here moves every table in a run, silently, because
    the runs are placed by absolute address. Adding the two back up and
    requiring the extent is cheap and catches it.
    """
    lo, hi = EXTENT
    covered = sorted(
        [(r_lo, r_hi) for r_lo, r_hi in runs] + [(d_lo, d_hi) for d_lo, d_hi, _ in dead]
    )
    at = lo
    for c_lo, c_hi in covered:
        if c_lo != at:
            fail(f"the runs leave ${at:05X}-${c_lo - 1:05X} unaccounted for")
        at = c_hi + 1
    if at != hi + 1:
        fail(f"the runs stop at ${at - 1:05X}, not ${hi:05X}")


def emit_asm(runs, path):
    """One .incbin section per run, for src/cartdata.S to include.

    NO .align AND FLAGS "a" NOT "ax", for the reason cartdata.S states:
    a run can start on an ODD address and an alignment directive would
    push it a byte up, moving every table inside it.
    """
    lines = [
        "| Generated by tools/extents.py -- do not edit.",
        "| One section per surviving run of the cartridge data extent.",
        "| src/cartdata.S includes this; sys1.ld places each section at",
        "| its own absolute address, so a table keeps the address Atari",
        "| gave it however many runs the extent is cut into.",
        "",
    ]
    for lo, hi in runs:
        sym = f"_cartdata_{lo:05x}"
        lines += [
            f"| ${lo:05X}-${hi:05X}  {hi - lo + 1} bytes",
            f'    .section .cartdata_{lo:05x},"a"',
            f"    .global {sym}",
            f"{sym}:",
            f'    .incbin "atari-assets/extent_{lo:05x}.bin"',
            f"    .global {sym}_end",
            f"{sym}_end:",
            "",
        ]
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))


def emit_ld(runs, path):
    """The linker fragment, one output section per run plus its assert.

    The assert is per run now rather than one for the whole extent. It
    is the same check: a section that did not get the bytes it should
    have ends somewhere other than where the next address says, and
    because the runs are absolute that would move tables rather than
    overflow anything.
    """
    lines = [
        "/* Generated by tools/extents.py -- do not edit. */",
        "",
    ]
    for lo, hi in runs:
        lines += [
            f"  .cartdata_{lo:05x} 0x{lo:X} :",
            "  {",
            f"    KEEP(*(.cartdata_{lo:05x}))",
            "  } > CART",
            f"  ASSERT(. == 0x{hi + 1:X},",
            f'         "the ${lo:05X} data run is not {hi - lo + 1} bytes; '
            're-run tools/extents.py")',
            "",
        ]
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))


# Where the flat cartridge image starts, for --verify.
CART_BASE = 0x10000


def verify_image(img, path):
    """The linked image must carry each run at Atari's own address.

    THIS IS WHAT THE WHOLE DERIVATION CLAIMS, checked against the
    bytes rather than argued: a surviving run is byte-identical to the
    staged image at the address it came from, and a hole is not.
    Placing the runs absolutely is what makes that true, so an error in
    the cut, in the generated sections or in sys1.ld shows up here as a
    run that moved.

    NAME THE EDIT THAT MAKES THIS FAIL: give any .cartdata_* section in
    build/extents.ld an address one byte off, or add an .align to the
    generated assembler. Either shifts the run, which is what was
    verified on 2026-12-30: shifting the bytes of the $1D404 run up by
    one in a copy of game.bin reported "$1D404 at +1".
    """
    with open(path, "rb") as fh:
        game = fh.read()
    runs, dead = derive_runs()
    moved = []
    for lo, hi in runs:
        ours = game[lo - CART_BASE : hi + 1 - CART_BASE]
        theirs = img[lo : hi + 1]
        if ours != theirs:
            off = next(
                i for i in range(len(theirs)) if ours[i : i + 1] != theirs[i : i + 1]
            )
            moved.append((lo, hi, off))
    if moved:
        where = ", ".join(f"${lo:05X} at +{off}" for lo, _, off in moved[:4])
        fail(
            f"{len(moved)} of {len(runs)} run(s) are not at Atari's "
            f"address in {os.path.basename(path)}: {where}"
        )
    kept = sum(
        1
        for lo, hi, _ in dead
        if game[lo - CART_BASE : hi + 1 - CART_BASE] == img[lo : hi + 1]
    )
    print(
        f"extents: {os.path.basename(path)} carries all {len(runs)} run(s) "
        f"at Atari's address; {len(dead) - kept} of {len(dead)} hole(s) "
        f"hold our data instead"
    )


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
    ap.add_argument(
        "--ld",
        default=os.path.join(REPO, "build", "extents.ld"),
        help="linker fragment sys1.ld includes",
    )
    ap.add_argument(
        "--verify",
        metavar="GAME_BIN",
        help="check a linked flat image carries each run at its address",
    )
    ap.add_argument(
        "--check-spans",
        action="store_true",
        help="fail on a generated span the cartridge also carries",
    )
    args = ap.parse_args()

    if not os.path.exists(args.image):
        fail(f"{args.image} is missing; run python3 tools/roms.py first")
    with open(args.image, "rb") as fh:
        img = fh.read()
    if len(img) != IMAGE_SIZE:
        fail(f"{args.image} is {len(img)} bytes, want {IMAGE_SIZE}")

    if args.check_spans:
        check_spans(derive_runs()[0])
        return
    if args.verify:
        verify_image(img, args.verify)
        return

    os.makedirs(args.out, exist_ok=True)
    runs, dead = derive_runs()
    verify_runs_cover_reads(runs)
    verify_runs_partition(runs, dead)

    total = 0
    for lo, hi in runs:
        size = hi - lo + 1
        name = os.path.join(args.out, f"extent_{lo:05x}.bin")
        with open(name, "wb") as fh:
            fh.write(img[lo : hi + 1])
        total += size
    freed = EXTENT[1] - EXTENT[0] + 1 - total

    emit_asm(runs, os.path.join(args.out, "extents.S"))
    os.makedirs(os.path.dirname(args.ld), exist_ok=True)
    emit_ld(runs, args.ld)

    print(
        f"extents: ${EXTENT[0]:05X}-${EXTENT[1]:05X} in {len(runs)} run(s), "
        f"{total} bytes kept, {freed} freed in {len(dead)} hole(s) "
        f"({sum(len(names) for _, _, names in dead)} recovered cells)"
    )

    for run in RELOC_RUNS:
        size, relocs, name = emit_reloc(img, run, args.out)
        print(
            f"extents: ${run[0]:05X}-${run[1]:05X}  {size:6d} bytes  "
            f"{relocs:4d} relocs -> {os.path.basename(name)}"
        )


if __name__ == "__main__":
    main()
