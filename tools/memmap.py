#!/usr/bin/env python3
"""The memory map, and the one place it is written down.

Every address this port touches used to be spelled where it was used:
169 of them across 26 context structs in src/board.c, 38 cells named
by more than one context, and `make ramaudit` to find out how bad it
was. The repair is a name per address, but a name needs a value, and a
value written in three files is the same disease one layer up - which
is exactly what happened when sis_ram_65a arrived in two linker
scripts and a comment. So the map lives HERE and everything else is
generated from it.

This is also how Atari would have had it. The original 68000 source
carried an EQU per address; the disassembly is what lost them, and
naming them back is restoration rather than invention.

THREE KINDS, because they resolve differently and conflating them is
what made the old scheme confusing:

  HARD  Fixed by the board or the BIOS. $880000 the watchdog,
        $A00000 the playfield, $401F00-$401FFF the BIOS slice. Nobody
        can move these; a name buys legibility, not freedom.

  RAM   Work RAM the GAME owns, $400000-$401EFF. Atari's choices, not
        the hardware's - so ours to place, eventually. Not yet: a
        substituted routine shares work RAM with the genuine code
        calling it, so a grid written anywhere but $400A9C is a grid
        the real classifier cannot read. Pinned by interoperation
        until nothing genuine is left in the loop.

  ROM   Data tables, immutable, whose address is incidental to their
        content. These are the ones that genuinely differ per target:
        $1ECEA in the real cartridge, somewhere else entirely in our
        relocated copy. NOT EMITTED YET - see the note at the foot.

WHAT IS GENERATED, and consumed where:

  build/memmap.h   declarations; the C that uses a cell includes this
  build/memmap.ld  absolute assignments, INCLUDEd by the linker
                   scripts, so an address appears once rather than
                   once per script
  build/memmap.c   real objects for host builds, where there is no
                   linker placing anything and a test needs storage

Usage:
    python3 tools/memmap.py --outdir build
"""

import argparse
import os
import sys

HARD = "HARD"
RAM = "RAM"
ROM = "ROM"

# Where a generated comment line wraps, matching the tree's prose.
WRAP_AT = 70

# (name, address, length, kind, note)
#
# A RUN is one entry, not one per cell: adjacent cells share a symbol
# and are reached by constant index. Two fields meant two spellings of
# one place, and an 8-bit displacement off a base already in a
# register costs nothing on this CPU - the m68k (d8,An,Xn) mode is the
# same four bytes as (An,Xn).
#
# ONLY WHAT IS MIGRATED IS LISTED. The rest still lives as literals in
# src/board.c, and `make ramaudit` ratchets that count downward. A
# name here with no user is worse than no name: it reads as done.
CELLS = [
    (
        "sis_ram_006",
        0x400006,
        6,
        RAM,
        "$400006, $400008 - the byte $1101E's state 4 saves - and "
        "$40000A, at 0, 2 and 4. Migrated across both owners, "
        "sis_1101e and sis_1464a.",
    ),
    (
        "sis_snd_latch",
        0x401C48,
        1,
        RAM,
        "The stand-in sound latch. $158AC hands the sound id to the "
        "driver through $23C on the real board, so there is no cell of "
        "Atari's to borrow and this byte is ours - which makes it the "
        "one RAM entry here that is not pinned by interoperation. It "
        "is pinned anyway, and by us: every board context carrying its "
        "address stays const in ROM only if the address is a "
        "compile-time constant, and work RAM cannot afford those "
        "tables. $401C48 is the first byte above the record block the "
        "terrain builder clears. Replaced a variable reserved by a "
        "section of its own, a macro in src/board.c, a bare literal in "
        "src/board_rsp.c that only a comment tied to it, and a "
        "hand-written ASSERT in sys1.ld.",
    ),
]

# ROM tables are not here yet, and the reason is worth stating rather
# than leaving as an omission. A table's address differs per target -
# the genuine cartridge has the steps table at $1ECEA, our build has a
# relocated copy somewhere else - so one absolute assignment cannot
# serve both and this script would have to emit a .ld PER TARGET.
# That is the right design and it is not needed while the cartridge
# build is paused (project-sisyphus-49yw): the only live target is the
# ROM3 window, substituted into the real cartridge, where every table
# is at Atari's own address.


def fail(msg):
    print(f"memmap: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def check():
    """Overlaps and duplicates, before anything is written."""
    seen = {}
    for name, addr, length, kind, _ in CELLS:
        if name in seen:
            fail(f"{name} is listed twice")
        seen[name] = (addr, length)
        if kind not in (HARD, RAM, ROM):
            fail(f"{name} has unknown kind {kind!r}")
        if length < 1:
            fail(f"{name} has length {length}")
    ordered = sorted(CELLS, key=lambda e: e[1])
    for a, b in zip(ordered, ordered[1:]):
        if a[1] + a[2] > b[1]:
            fail(f"{a[0]} (${a[1]:06X}+{a[2]}) overlaps {b[0]} (${b[1]:06X})")


def wrap(note, prefix):
    """The note as comment lines, wrapped near 70 columns."""
    out = []
    line = prefix
    for word in note.split():
        if len(line) + 1 + len(word) > WRAP_AT and line != prefix:
            out.append(line)
            line = prefix + word
        else:
            line = line + (" " if line != prefix else "") + word
    if line != prefix:
        out.append(line)
    return out


def emit_header(path):
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * The map itself is the CELLS table in that script; this is one",
        " * of its outputs, beside build/memmap.ld for the linker and",
        " * build/memmap.c for host builds. Change an address there.",
        " *",
        " * TWO SPELLINGS PER CELL, because two kinds of code want it. The",
        " * symbol is for code that touches the storage: `sis_ram_006[2] = 0`",
        " * compiles to the absolute addressing the ROM itself uses. The",
        " * _ADDR macro is for the board contexts, which carry addresses as",
        " * uint32_t so the tables holding them can be const in ROM - a cast",
        " * from the symbol would not be a constant expression. Both come",
        " * from the one table entry, which is the point.",
        " */",
        "#ifndef SISYPHUS_MEMMAP_H",
        "#define SISYPHUS_MEMMAP_H",
        "",
        "#include <stdint.h>",
        "",
    ]
    for name, addr, length, kind, note in CELLS:
        lines.append(
            f"/* [{kind}] ${addr:06X}, {length} byte{'s' if length != 1 else ''}."
        )
        lines.extend(wrap(note, " * "))
        lines.append(" */")
        lines.append(f"extern uint8_t {name}[{length}];")
        lines.append(f"#define {name.upper()}_ADDR 0x{addr:X}u")
        lines.append("")
    lines.append("#endif /* SISYPHUS_MEMMAP_H */")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_ld(path):
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * Absolute symbols: an address, allocating nothing, which is the",
        " * idiom sys1.ld already uses for _stack_top. INCLUDE this from a",
        " * linker script rather than restating the addresses - two scripts",
        " * each spelling $40065A is what this file exists to prevent.",
        " */",
    ]
    for name, addr, _, kind, _ in CELLS:
        if kind == ROM:
            continue
        lines.append(f"{name} = 0x{addr:06X};  /* {kind} */")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_assert(path):
    """Bound checks, for a script that allocates below the cells.

    A SEPARATE fragment because this one is target-specific: sys1.ld
    puts .bss in the same work RAM and a cell drifting under it would
    be silent, while rom3.ld allocates nothing there and asserts its
    own .bss is empty instead. The including script says what the
    limit is by defining _memmap_limit; the lengths come from the
    table, which is the point - adding a cell should not mean
    hand-editing an assertion into a linker script.
    """
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * Define _memmap_limit to the lowest address this script",
        " * allocates before including these, and a cell that drifts",
        " * underneath it fails the link instead of being overwritten",
        " * at runtime.",
        " */",
    ]
    for name, _, length, kind, _ in CELLS:
        if kind == ROM:
            continue
        lines.append(
            f"ASSERT({name} + {length} <= _memmap_limit,\n"
            f'       "memmap: the {name} run overlaps what this script '
            f'allocates")'
        )
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_c(path):
    lines = [
        "/* GENERATED by tools/memmap.py. Do not edit.",
        " *",
        " * Real objects, for a host build where no linker places anything",
        " * and a test needs somewhere to write. Empty on the cartridge and",
        " * in the ROM3 window: there the linker script assigns each name an",
        " * absolute address, and a definition here would be a SECOND one at",
        " * a different place - the link would take whichever it saw first",
        " * and the port would write to a cell no board has.",
        " */",
        '#include "memmap.h"',
        "",
        "#ifndef __m68k__",
        "",
    ]
    for name, _, length, kind, _ in CELLS:
        if kind == ROM:
            continue
        lines.append(f"uint8_t {name}[{length}];")
    lines.extend(["", "#endif"])
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--outdir", default="build")
    args = ap.parse_args()
    check()
    os.makedirs(args.outdir, exist_ok=True)
    emit_header(os.path.join(args.outdir, "memmap.h"))
    emit_ld(os.path.join(args.outdir, "memmap.ld"))
    emit_assert(os.path.join(args.outdir, "memmap_assert.ld"))
    emit_c(os.path.join(args.outdir, "memmap.c"))
    kinds = {}
    for _, _, _, kind, _ in CELLS:
        kinds[kind] = kinds.get(kind, 0) + 1
    tally = ", ".join(f"{n} {k}" for k, n in sorted(kinds.items()))
    print(f"memmap: {len(CELLS)} entries ({tally}) -> memmap.h, .ld, _assert.ld, .c")
    return 0


if __name__ == "__main__":
    sys.exit(main())
