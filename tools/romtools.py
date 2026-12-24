#!/usr/bin/env python3
"""Shared primitives for the tools that read the ROM.

WHAT WAS DUPLICATED, counted before this file existed: `load_inventory`
defined four times, `substituted` three, the cartridge base and size
under THREE different pairs of names (BASE/SIZE in callsites,
CART_BASE/CART_SIZE in four tools, REGION_BASE/REGION_SIZE in
substitute), the JSR and JMP opcodes four times, and the path to
rom_functions.txt six. None of it was hard to keep in step, which is
exactly why it drifted: nothing ever forced the copies together.

THE RISK THIS REMOVES IS LATENT, NOT LIVE, and saying so is the point.
The four inventory loaders agreed on the current file and would have
disagreed on a different one: `sizediff` split on whitespace and took
field 1, where the others partition on the FIRST space and keep the
rest, so a name containing a space parsed differently; `callmap` let a
malformed line through where `coverage` exited on it. rom_functions.txt
holds exactly two fields per line today and no name has a space in it,
so every copy returned the same dict. A trap that has not sprung is
still a trap, and the one thing worse than four parsers is four parsers
that agree on the data you have.

TWO LOADERS, DELIBERATELY NAMED APART. `load_image` ALSO existed twice
and the copies returned DIFFERENT THINGS: callsites returned the
cartridge slice and indexed it from zero, wirecheck returned the whole
file and indexed it by absolute address. Both are wanted, so both are
here, but a reader can no longer mistake one for the other:

    load_rom()        the file as it sits, indexed by absolute address
    load_cartridge()  just the cartridge, indexed from zero

`fail` IS NOT HERE, and that is a decision rather than an oversight.
Twelve tools define one, and all twelve print a DIFFERENT prefix: some
say `FAIL:`, some do not, some carry the `.py`. Hoisting it would mean
either twelve call sites passing their own prefix, which saves nothing,
or rewriting twelve tools' output, which other things grep. Three lines
of a well-understood idiom are not the duplication worth paying for.
"""

import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOLS = os.path.join(REPO, "tools")
SRC = os.path.join(REPO, "src")
ROM_FUNCTIONS = os.path.join(TOOLS, "rom_functions.txt")
ROM_IMAGE = os.path.join(REPO, "atari-assets", "marble_program.bin")
REDIRECTS = os.path.join(REPO, "build", "redirects.txt")

# The cartridge window inside the program image. One pair of names.
CART_BASE = 0x10000
CART_SIZE = 0x20000

# The call and jump forms substitute.py patches, and the two it cannot.
JSR_ABS_L = 0x4EB9
JMP_ABS_L = 0x4EF9
# `movea.l #imm,An`, one opcode per address register.
MOVEA_IMM = {0x207C + 0x200 * n: f"a{n}" for n in range(8)}
# bsr, whose displacement is in the opcode's low byte: zero means a
# word follows, $FF a long, anything else is the byte itself.
BSR_OP = 0x61
BSR_DISP_WORD = 0x00
BSR_DISP_LONG = 0xFF
# Six bytes: the JMP abs.l that entry patching writes.
JMP_BYTES = 6


def load_inventory(path=ROM_FUNCTIONS):
    """{address: name} for every entry Ghidra found.

    The strict reading of the four that existed: partition on the FIRST
    space, so a name keeps any spaces of its own, and exit naming the
    line rather than raising a bare ValueError.
    """
    funcs = {}
    with open(path, encoding="utf-8") as handle:
        for lineno, line in enumerate(handle, 1):
            line = line.strip()
            if not line:
                continue
            addr, _, name = line.partition(" ")
            try:
                funcs[int(addr, 16)] = name.strip()
            except ValueError:
                sys.exit(f"{path}:{lineno}: bad entry {line!r}")
    return funcs


def substituted(path=REDIRECTS):
    """Addresses actually redirected, which is the authority on `owned`.

    build/redirects.txt is derived from the rom3_<addr> symbols in the
    linked image, so it cannot disagree with what the romset patches.
    Reading anything else to answer this is how movie_census.py came to
    report four unconverted routines as done: it read routines.rhai,
    whose table keeps a row for every routine ever substituted.
    """
    if not os.path.isfile(path):
        sys.exit(f"romtools: no {path}; run `make` first")
    done = set()
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            line = line.split("#", 1)[0].strip()
            if line:
                done.add(int(line.split("=")[0], 16))
    return done


def load_rom(path=ROM_IMAGE):
    """The program image whole, indexed by absolute address."""
    with open(path, "rb") as handle:
        img = handle.read()
    if len(img) < CART_BASE + CART_SIZE:
        sys.exit(f"{path} is {len(img)} bytes, too small for the cartridge")
    return img


def load_cartridge(path=ROM_IMAGE):
    """Just the cartridge window, indexed from zero.

    A caller adds CART_BASE to turn an offset here into an address.
    """
    return load_rom(path)[CART_BASE : CART_BASE + CART_SIZE]
