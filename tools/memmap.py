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
import typing

HARD = "HARD"
RAM = "RAM"
ROM = "ROM"

# Where a generated comment line wraps, matching the tree's prose.
WRAP_AT = 70

# (name, address, length, kind, note)
#
# A HARD cell's LENGTH IS ITS SLOT, not what currently sits in it: the
# jump table is 36 bytes of content in the 84 the BIOS leaves before
# the self-test hook, and the useful check is that the content stays
# inside the slot. The four cartridge-contract cells tile exactly -
# $10000 +84 = $10054 +24 = $1006C +20 = $10080 +64 = $100C0 - so each
# one's address IS the bound on the one before it, which is what the
# assertions in sys1.ld now say instead of restating the number.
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
        "sis_cart_entry",
        0x10000,
        84,
        HARD,
        "The jump table the BIOS chains through at the cartridge's "
        "first byte: entry, VBLANK, and spares. The BIOS jumps here "
        "after POST, so this address is the whole reason the cartridge "
        "is reachable. 36 bytes of content in an 84-byte slot. Filled "
        "by src/crt0.S's .cart_entry.",
    ),
    (
        "sis_selftest_hook",
        0x10054,
        24,
        HARD,
        "The BIOS's optional cartridge self-test hook. At $3DEA it "
        "compares this word against $4EF9 - a JMP opcode - and calls "
        "through it when it matches. We answer it; src/crt0.S has the "
        "opcode and the long explanation of why the BNE that declines "
        "lands on the tst.l and inherits D0. Reserved rather than "
        "empty, so nothing drifts into the gap before the directory.",
    ),
    (
        "sis_cartcfg",
        0x1006C,
        20,
        HARD,
        "Cartridge configuration the BIOS and the audit services read "
        "back out of ROM: $1006F is bios_counter's counter $D and "
        "$10072 is bios_vinit's layout byte. Settings, not extracted "
        "data - see src/crt0.S.",
    ),
    (
        "sis_cartdir",
        0x10080,
        64,
        HARD,
        "The checksum directory the BIOS walks: three pass entries and "
        "a terminator, sixteen bytes each. Each entry names a start, "
        "an end and a pair count, and the BIOS will not run a "
        "cartridge whose passes do not sum to $FF. src/crt0.S builds "
        "it and tools/checksum.py solves the fixups it names.",
    ),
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

# THE CHECKSUM PASSES. A SECOND TABLE, because these are a different
# thing from a cell: not a place the board fixes, but a CHOICE, with
# every address around it derived from the choice.
#
# What the BIOS does with the directory, from tools/checksum.py's model
# of its loop: `end` is not a region end, it is the OUTER BOUND, and it
# decides how many passes an entry runs.
#
#     addr = start
#     while addr <= end:        <- how many passes
#         ...sum `pairs` pairs from addr...
#         addr += 2 * pairs     <- the next pass
#
# So an entry is (where the first pass starts, how long a pass is, and
# the bound), and the rest follows:
#
#     repeats     = (end - start) // (2*pairs) + 1   passes it runs
#     fixup(pass) = pass_start + 2*pairs - 2         the last even byte,
#                                                    odd one above it
#
# `end` IS GIVEN, not derived, and that was tested the hard way. The
# three entries spell it three different ways - start + 2*pairs - 1,
# start itself, and start + 4*pairs - 2 - and replacing all three with
# one rule that yields the same pass count still moved the boot:
# handoff 245 to 242, 714 interrupts to 566, final pc $2F498 to $2F460.
# It booted clean either way, so the rule was not wrong about the pass
# count, but something about the real BIOS's walk reads `end` more
# closely than the model does, and a shifted boot timeline churns every
# frame-indexed expectation for no gain. So the number the BIOS reads
# stays exactly as it was, and what hangs off it is computed.
#
# WHY THIS IS NOT FOUR MORE CELLS. $17FFE is not a fact about the
# hardware; it is what you get by starting a pass at $10000 with $4000
# pairs. Recording it as a cell would record a consequence and leave
# the choice unnamed, so the two could disagree. $1D35C makes the point
# twice over: it exists only because pass B was SHORTENED to $29AF
# pairs so its fixup would miss the data run, and the pair count and
# the fixup address were two spellings of that one decision sitting in
# two different files with nothing checking they agreed.
#
# (name, start, pairs, end, note)
PASSES = [
    (
        "cart_pass_a",
        0x10000,
        0x4000,
        0x17FFF,
        "The first 32KB, code from the cartridge entry up. One pass: a "
        "second would start at $18000, past the bound.",
    ),
    (
        "cart_pass_b",
        0x18000,
        0x29AF,
        0x18000,
        "SHORTENED, and the only entry that is. A full $4000-pair pass "
        "from $18000 would put its fixup at $1FFFE, which is inside the "
        "extracted data run at $1D35F-$251DD - and a fixup has to be our "
        "own padding, because the tool solves those two bytes. So the "
        "pass stops at $1D35D instead and the slice from $1D35E to "
        "$1FFFF goes unchecksummed: 11426 bytes of extracted data the "
        "BIOS does not verify. It verifies all of our code.",
    ),
    (
        "cart_pass_c",
        0x20000,
        0x4000,
        0x2FFFE,
        "Two passes, covering the rest of the data run and the last "
        "code hole. The only entry that repeats: the bound admits a "
        "second pass starting at $28000.",
    ),
]

# Every directory entry carries this as its fourth long. The BIOS only
# tests it for nonzero - a zero second long is what terminates the
# walk - so there is nothing to vary here.
PASS_FLAGS = 1

# ROM tables are not here yet, and the reason is worth stating rather
# than leaving as an omission. A table's address differs per target -
# the genuine cartridge has the steps table at $1ECEA, our build has a
# relocated copy somewhere else - so one absolute assignment cannot
# serve both and this script would have to emit a .ld PER TARGET.
# That is the right design and it is not needed while the cartridge
# build is paused (project-sisyphus-49yw): the only live target is the
# ROM3 window, substituted into the real cartridge, where every table
# is at Atari's own address.


def fail(msg) -> typing.NoReturn:
    print(f"memmap: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def cell(name):
    """One entry by name, for a cross-check between the two tables.

    Also the way another tool reads the map: tools/checksum.py imports
    this to find the cartridge base and the directory, rather than
    spelling $10000 and $10080 a fourth and fifth time.
    """
    for entry in CELLS:
        if entry[0] == name:
            return entry
    fail(f"no cell named {name}")


def addr(name):
    """One cell's address."""
    return cell(name)[1]


def length(name):
    """One cell's length."""
    return cell(name)[2]


def pass_repeats(start, pairs, end):
    """How many passes the BIOS loop runs for one directory entry.

    `addr` starts at `start`, the loop admits a pass while `addr <=
    end`, and each pass advances `addr` by 2*pairs. So the count is how
    many strides of 2*pairs fit from start to end, plus the first.
    """
    return (end - start) // (2 * pairs) + 1


def fixups():
    """Every fixup pair, in image order: (name, even byte, pass).

    One per PASS, not per directory entry - the entry that repeats has
    two. The even byte is where the tool writes the even accumulator's
    answer and the odd byte is the one above it, so the pair is the two
    bytes a .fixup section reserves.
    """
    out = []
    n = 0
    for pname, start, pairs, end, _ in PASSES:
        for i in range(pass_repeats(start, pairs, end)):
            addr = start + 2 * pairs * i
            out.append((f"sis_fixup{n}", addr + 2 * pairs - 2, pname))
            n += 1
    return out


def check_passes():
    """The pass table, before anything derived from it is written."""
    end_of_last = None
    for name, start, pairs, end, _ in PASSES:
        if pairs < 1:
            fail(f"{name} has pairs {pairs}")
        if start % 2:
            fail(f"{name} starts at an odd address ${start:06X}")
        if end < start:
            fail(f"{name} ends ${end:06X} before it starts ${start:06X}")
        repeats = pass_repeats(start, pairs, end)
        span = 2 * pairs * repeats
        if end_of_last is not None and start < end_of_last:
            fail(f"{name} at ${start:06X} overlaps the pass before it")
        end_of_last = start + span

    # A fixup must be EVEN. The tool solves the last even and the last
    # odd byte of a pass, and an odd "even byte" would mean the two
    # accumulators had been swapped - which the BIOS would catch only
    # as a refusal to boot.
    for name, addr, pname in fixups():
        if addr % 2:
            fail(f"{name} for {pname} is odd at ${addr:06X}")

    # The two tables have to agree about the directory: three entries
    # and a terminator at sixteen bytes each have to fit the slot the
    # BIOS reads them out of.
    _, _, dirlen, _, _ = cell("sis_cartdir")
    want = (len(PASSES) + 1) * 16
    if want > dirlen:
        fail(
            f"the directory needs {want} bytes for {len(PASSES)} entries "
            f"and a terminator, but sis_cartdir is {dirlen}"
        )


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
        " * _ADDR macro is an address, which is what the board contexts hold",
        " * - as uint32_t, so the tables carrying them can be const in ROM,",
        " * which a cast from a symbol could not be. The symbol is storage,",
        " * for code that touches the cell: `sis_ram_006[2] = 0` compiles to",
        " * the absolute addressing the ROM itself uses.",
        " *",
        " * ONLY RAM CELLS GET A SYMBOL. A HARD cell is a place on the board",
        " * or in the BIOS image - the cartridge entry, the watchdog - and",
        " * declaring one as storage would be a lie twice over: nothing can",
        " * allocate it, and a host build asked to define it would put the",
        " * name somewhere no board has. Those are addresses only.",
        " *",
        " * INCLUDABLE FROM .S. The addresses come first and the C comes",
        " * after an __ASSEMBLER__ guard, so src/crt0.S can name the entry",
        " * slots it fills instead of spelling them again.",
        " */",
        "#ifndef SISYPHUS_MEMMAP_H",
        "#define SISYPHUS_MEMMAP_H",
        "",
        "/* The u suffix is for C only: the assembler does not take C",
        "   integer suffixes, and $10000 unsuffixed would be a plain int",
        "   where a context field wants uint32_t. */",
        "#ifdef __ASSEMBLER__",
    ]
    for name, addr, _, _, _ in CELLS:
        lines.append(f"#define {name.upper()}_ADDR 0x{addr:X}")
    lines.append("#else")
    for name, addr, _, _, _ in CELLS:
        lines.append(f"#define {name.upper()}_ADDR 0x{addr:X}u")
    lines.extend(["#endif", "", "#ifndef __ASSEMBLER__", "", "#include <stdint.h>", ""])
    for name, addr, length, kind, note in CELLS:
        lines.append(
            f"/* [{kind}] ${addr:06X}, {length} byte{'s' if length != 1 else ''}."
        )
        lines.extend(wrap(note, " * "))
        lines.append(" */")
        if kind == RAM:
            lines.append(f"extern uint8_t {name}[{length}];")
        else:
            lines.append(
                f"/* {name.upper()}_ADDR only: a {kind} cell is not storage. */"
            )
        lines.append("")
    lines.append("#endif /* !__ASSEMBLER__ */")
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
    lines.extend(
        [
            "",
            "/* The checksum fixups, derived from the PASSES table: each is",
            "   the last even byte of one pass, with the odd byte above it.",
            "   A linker script reserves the pair so no code lands there -",
            "   the tool solves those two bytes, and would be overwriting",
            "   an instruction. The ADDRESS comes from the pass; the",
            "   reservation is the script's business. */",
        ]
    )
    for name, addr, pname in fixups():
        lines.append(f"{name} = 0x{addr:06X};  /* {pname} */")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def emit_cartdir(path):
    """The checksum directory, as assembly for src/crt0.S to include.

    The BIOS reads these longs out of ROM at sis_cartdir and walks them;
    tools/checksum.py reads the same bytes back out of the built image
    and solves the fixups they imply. Both sides therefore come from
    the PASSES table, which is the point - the pair count and the fixup
    address used to be two spellings of one decision in two files.
    """
    lines = [
        "| GENERATED by tools/memmap.py. Do not edit.",
        "|",
        "| The PASSES table in that script is the map; this is the",
        "| directory the BIOS walks, and every long here is derived.",
        "| `end` is the outer bound that makes the loop run the right",
        "| number of passes, NOT a region end - see the table's comment.",
        "|",
        "|      start     end       pairs   flags",
    ]
    for name, start, pairs, end, _ in PASSES:
        repeats = pass_repeats(start, pairs, end)
        marks = " ".join(f"${a:05X}" for _, a, p in fixups() if p == name)
        plural = "passes" if repeats != 1 else "pass"
        lines.append(
            f"    .long 0x{start:05X}, 0x{end:05X}, 0x{pairs:04X}, "
            f"{PASS_FLAGS}"
            f"  | {name}: {repeats} {plural}, fixup {marks}"
        )
    lines.append("    .long 0, 0, 0, 0   | terminator: a zero second long")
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
        " *",
        " * RAM cells only. A HARD cell is nowhere near work RAM and the",
        " * check would pass for a reason that says nothing.",
        " */",
    ]
    for name, _, length, kind, _ in CELLS:
        if kind != RAM:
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
        " *",
        " * RAM cells only, matching the header: a HARD cell has no symbol",
        " * to define, because nothing can allocate the cartridge entry or",
        " * the watchdog and a host build pretending otherwise would hand",
        " * the port a name pointing at neither.",
        " */",
        '#include "memmap.h"',
        "",
        "#ifndef __m68k__",
        "",
    ]
    for name, _, length, kind, _ in CELLS:
        if kind != RAM:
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
    check_passes()
    os.makedirs(args.outdir, exist_ok=True)
    emit_header(os.path.join(args.outdir, "memmap.h"))
    emit_ld(os.path.join(args.outdir, "memmap.ld"))
    emit_assert(os.path.join(args.outdir, "memmap_assert.ld"))
    emit_c(os.path.join(args.outdir, "memmap.c"))
    emit_cartdir(os.path.join(args.outdir, "memmap_cartdir.inc"))
    kinds = {}
    for _, _, _, kind, _ in CELLS:
        kinds[kind] = kinds.get(kind, 0) + 1
    tally = ", ".join(f"{n} {k}" for k, n in sorted(kinds.items()))
    print(
        f"memmap: {len(CELLS)} cells ({tally}), {len(PASSES)} pass entries "
        f"with {len(fixups())} fixups"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
