#!/usr/bin/env python3
"""Emit the drive-record script content as C.

The language lives in src/scriptdata.h and is committed: nineteen
instruction macros, thirteen control-flow shapes, the stream struct and
the six-byte table entry. What this writes is the CONTENT - where each
object stands, how long it waits, which frame list it animates, and
which level arms it - which is Atari's level data and stays untracked
under atari-assets/, the same rule romdata.py follows.

The operand table below is read off src/script.c, one entry per opcode.
It is not guessed: a wrong count desynchronizes the stream and lands on
an opcode outside 0..$12, and the whole region is decoded in one pass
that has to finish exactly on the table that follows it. The emitted
bytes are then checked twice - here against the image, and again by
`make check-scriptdata`, which compiles this output for m68k and
compares all 2740 bytes against the staged ROM.

Needs atari-assets/marble_program.bin, which tools/roms.py writes.
"""

import argparse
import json
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

# THE MAP IS THE AUTHORITY for what a frame-list operand may point at,
# for the reason below frames_cell. Imported, never parsed.
import memmap  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The script region, and the two tables that name its entry points.
# $12E0E and $12E5E read these; $1DEC0 is also where the region ends.
LO = 0x1D40C
HI = 0x1DEC0
TRANS_LVLTAB = 0x1DEC0
TRANS_SUBTAB = 0x1DED8
IMAGE_SIZE = 0x88000

# op -> (operand words, mnemonic). None means the count is computed:
# opcode 0 takes five words, or nine when its flag1e word is 1.
OPS = {
    0x00: (None, "SPAWN"),
    0x01: (2, "ANIM_ALT"),
    0x02: (2, "ANIM"),
    0x03: (1, "WAIT"),
    0x04: (1, "LOOP_A"),
    0x05: (0, "NEXT_A"),
    0x06: (1, "LOOP_B"),
    0x07: (0, "NEXT_B"),
    0x08: (3, "IF_NEAR"),
    0x09: (2, "JUMP"),
    0x0A: (2, "CALL"),
    0x0B: (0, "RET"),
    0x0C: (2, "FRAMES"),
    0x0D: (2, "FRAMES_ALT"),
    0x0E: (2, "VEL"),
    0x0F: (0, "KILL"),
    0x10: (0, "MOVE"),
    0x11: (1, "SLEEP"),
    0x12: (2, "IF_ALONE"),
}
# Operand index that begins a long, and what the long points at. A
# "script" long points back into this region and has to relocate; a
# "frames" long points at a frame list, which is NOT decomposed and
# stays a ROM address.
LONG_AT = {
    0x08: (1, "script"),
    0x09: (0, "script"),
    0x0A: (0, "script"),
    0x0C: (0, "frames"),
    0x0D: (0, "frames"),
    0x12: (0, "script"),
}

# Opcode 0's short form is five words. The long form adds four, and the
# flag1e word selects it: sis_script tests for exactly 1, and the value
# reaches 2 in the shipped data, so a truth test would be wrong.
SPAWN_WORDS = 5
SPAWN_PUB_EXTRA = 4
SPAWN_PUB_FLAG = 1

# A level list ends on a negative first byte; $12E0E tests bmi.
TERMINATOR = 0xFF

LEVELS = 6
SUBTABS = 4
SUBTAB_LEN = 4

# Entry points the PORT names, which following the stream cannot find:
# no table entry reaches them, so the decode has no way to know they
# are entries at all. Each was a bare cartridge address in src/ until
# the stream became an object, and a record's script_pc is a pointer
# the interpreter reads opcodes through, so what belongs in it is a
# pointer into the stream this program carries.
#
# TWO PAIRS FOR THE SAME TWO FLAVORS, and they are not the same two
# scripts. All four sit in the script rooted at $1D70E: $1D752 and
# $1D798 run two frame lists and reach opcode $F, the die arm, while
# $1D766 and $1D7AC loop on IF_ALONE instead. Code that assumes one
# entry per flavor takes the wrong arm.
PORT_ENTRIES = {
    0x1D752: ("kill0b", "region.c and playerstate.c, flavor $0B"),
    0x1D766: ("scr0b", "region.c, flavor $0B"),
    0x1D798: ("kill0d", "region.c and playerstate.c, flavor $0D"),
    0x1D7AC: ("scr0d", "region.c, flavor $0D"),
    0x1D854: ("plant", "drive.c, the $12FD0 planter"),
    0x1DB80: ("goal", "proxwalk.c, the goal's launch"),
}

# Shapes, keyed by opcode sequence, named in src/scriptdata.h. Only
# shapes used by more than one script earn a macro; the one-offs are
# emitted instruction by instruction, and so are the two scripts a
# relocating long cuts in half.
#
# THE KEY TAGS SPAWN'S FORM, because opcode 0 takes five words or nine
# and the two cannot share a macro. "PUB" is the nine-word form, the one
# that plants +$26/+$28 and a head pointer and calls sis_pubreq.
#
# AND THE LAST SHAPE IS GONE WITH THE REST, for the reason the other six
# went: its only instruction is a nine-word SPAWN, whose head pointer is
# now a pointer member, so the WAIT that followed it lands on the far
# side of a cut and no single macro invocation can reach both. All 38 of
# those scripts straddle and are emitted instruction by instruction.
# Keeping the entry would name a macro nothing can use.
SHAPES = {}


def frames_cell(v, at):
    """The cell a SCR_FRAMES operand lands in, or a failure.

    WHY THE GENERATOR REFUSES AN UNNAMED ONE. This operand is a
    cartridge address written into data we carry, so an address with no
    cell is an Atari address hiding inside our own ROM: the stream links
    and runs and reads Atari's frames forever, and no gate says a word,
    because the bytes are right. Eighteen of these went in that way.

    The map is the authority rather than a range check, so naming the
    cell is what clears the operand, and a cell that moves or shrinks
    under it fails here rather than silently reading the old place.
    """
    for name, a, n, kind, *_ in memmap.CELLS:
        if kind == memmap.ROM and a <= v < a + n:
            return name
    fail(
        f"the frame list at ${at:05X} points at ${v:05X}, which is in no "
        f"cell. Name it in tools/memmap.py: an operand with no cell is an "
        f"Atari address carried inside our own data"
    )
    return None


def fail(msg):
    sys.exit(f"scriptgen.py: {msg}")


class Image:
    def __init__(self, path):
        with open(path, "rb") as fh:
            self.b = fh.read()
        if len(self.b) != IMAGE_SIZE:
            fail(f"{path} is {len(self.b)} bytes, expected {IMAGE_SIZE}")

    def u8(self, a):
        return self.b[a]

    def u16(self, a):
        return int.from_bytes(self.b[a : a + 2], "big")

    def s16(self, a):
        return int.from_bytes(self.b[a : a + 2], "big", signed=True)

    def u32(self, a):
        return int.from_bytes(self.b[a : a + 4], "big")


def decode(img):
    """Every instruction in the region, in one linear pass."""
    insns = []
    pc = LO
    while pc < HI:
        op = img.s16(pc)
        at = pc
        pc += 2
        if op not in OPS:
            fail(
                f"opcode {op:#06x} at ${at:05X} is outside 0..$12; the "
                f"operand table is wrong or the region moved"
            )
        n = OPS[op][0]
        if op == 0x00:
            pub = img.u8(pc + 7) == SPAWN_PUB_FLAG
            n = SPAWN_WORDS + (SPAWN_PUB_EXTRA if pub else 0)
        words = [img.u16(pc + i * 2) for i in range(n)]
        pc += n * 2
        insns.append((at, op, words))
    if pc != HI:
        fail(
            f"decode ended ${pc:05X}, expected ${HI:05X}: the last "
            f"instruction overruns the region"
        )
    return insns


def read_tables(img):
    """The six per-level lists and the four sub-tables."""
    levels = []
    roots = {}
    for lvl in range(LEVELS):
        e = img.u32(TRANS_LVLTAB + lvl * 4)
        entries = []
        while img.u8(e) != TERMINATOR:
            lo, hi, ptr = img.u8(e), img.u8(e + 1), img.u32(e + 2)
            if ptr and not (LO <= ptr < HI):
                fail(
                    f"level {lvl + 1} entry points at ${ptr:05X}, "
                    f"outside the script region"
                )
            entries.append((lo, hi, ptr))
            if ptr:
                roots.setdefault(ptr, []).append(f"L{lvl + 1}")
            e += 6
        levels.append(entries)
    subs = []
    for t in range(SUBTABS):
        row = []
        for j in range(SUBTAB_LEN):
            p = img.u32(TRANS_SUBTAB + t * 16 + j * 4)
            if p and not (LO <= p < HI):
                fail(
                    f"sub-table {t}[{j}] points at ${p:05X}, outside the script region"
                )
            row.append(p)
            if p:
                roots.setdefault(p, []).append(f"sub{t}")
        subs.append(row)
    return levels, subs, roots


class Emitter:
    """Builds the C text and the bytes it stands for, side by side.

    Every append takes the words it writes, so the byte image is built
    from the emitted arguments rather than from the decode. That is what
    makes the comparison in main() able to fail.
    """

    def __init__(self):
        self.lines = []
        self.buf = bytearray()

    def words(self, ws):
        for w in ws:
            self.buf += (w & 0xFFFF).to_bytes(2, "big")

    def long(self, v):
        self.buf += (v & 0xFFFFFFFF).to_bytes(4, "big")

    def line(self, text):
        self.lines.append(text)


def spawn_args(img, a, w):
    """SPAWN's operands as the macro takes them: three signed words,
    then flag and flavor as low bytes, then the pub tail if present."""
    args = [
        str(img.s16(a + 2)),
        str(img.s16(a + 4)),
        str(img.s16(a + 6)),
        str(w[3] & 0xFF),
        f"0x{w[4] & 0xFF:02X}",
    ]
    words = [
        0x0000,
        img.u16(a + 2),
        img.u16(a + 4),
        img.u16(a + 6),
        w[3] & 0xFF,
        w[4] & 0xFF,
    ]
    if len(w) > SPAWN_WORDS:
        # THE HEAD POINTER IS NOT AMONG THESE ARGUMENTS. It is a frame
        # list, so find_frames_cuts makes it a pointer member and
        # emit_stream writes it; the macro stops at w28, exactly as
        # SCR_FRAMES stops before its own long. Emitting it here as
        # SCR_LONG(0x20C14U) is what carried Atari's address into our own
        # data and made sis_drive_project read $20C14 instead of
        # sis_animempty.
        args += [f"0x{w[5]:04X}", f"0x{w[6]:04X}"]
        words += [w[5], w[6]]
    return args, words


def is_pub(op, w):
    """True for opcode 0's nine-word form.

    One definition for the three places that need it: the shape key, the
    one-off emission and the macro name. They have to agree, because a
    short SPAWN and a long one are separate macros with different
    argument counts.
    """
    return op == 0x00 and len(w) > SPAWN_WORDS


def insn_args(img, a, op, w):
    """One instruction's macro arguments and the words they stand for."""
    if op == 0x00:
        return spawn_args(img, a, w)
    if op in LONG_AT:
        i, kind = LONG_AT[op]
        v = (w[i] << 16) | w[i + 1]
        pre = [str(x) for x in w[:i]]
        # EITHER KIND OF LONG IS A POINTER, and the caller places it:
        # a script target points back into the stream, a frames operand
        # at a frame list. Neither is two words of a word run.
        if kind == "frames":
            frames_cell(v, a)
        return pre, [op] + w[:i]
    return [str(x) for x in w], [op] + w


def script_shape(byaddr, a, end):
    """The script's opcode sequence, with SPAWN's form tagged.

    A five-word SPAWN and a nine-word one are different instructions, so
    the key has to tell them apart or a shape macro is handed the wrong
    argument count.
    """
    seq = []
    p = a
    while p < end:
        op, w = byaddr[p]
        if op == 0x00:
            seq.append(("SPAWN_PUB",) if is_pub(op, w) else ("SPAWN",))
        else:
            seq.append(op)
        p += 2 + len(w) * 2
    return tuple(seq)


class Layout:
    """Where every script and every cut falls in the stream.

    The stream is cut into word runs at the three longs that point back
    into it, so that those become real pointers the linker can resolve.
    This works out the runs, each script's extent, and which scripts a
    cut falls inside.
    """

    def __init__(self, byaddr, roots, relocs, fcuts=()):
        # byaddr belongs here rather than being threaded alongside: it is
        # the same description of the decoded stream that the runs and
        # bounds are, and the emitters all need both.
        self.byaddr = byaddr
        self.roots = roots
        self.relocs = relocs
        self.order = sorted(roots)
        self.bounds = {
            a: (self.order[k + 1] if k + 1 < len(self.order) else HI)
            for k, a in enumerate(self.order)
        }
        self.reloc_by_off = {r[0]: r for r in relocs}
        self.targets = {r[1] for r in relocs}
        self.fcuts = list(fcuts)

        # EVERY CUT, IN STREAM ORDER. Both kinds of long are a pointer
        # member, so both cut the word runs: "t" is a script target,
        # which points back into the stream, and "f" is a frames
        # operand, which points at a frame list outside it. The pair
        # (kind, index) is the member's name.
        self.cuts = sorted(
            [(r[0], "t", i) for i, r in enumerate(relocs)]
            + [(f[0], "f", i) for i, f in enumerate(self.fcuts)]
        )

        # WHICH FRAMES OPERANDS NAME AN ARRAY OF OURS. Those four bytes
        # are the linker's, so they cannot be compared with Atari's and
        # are excluded by position, exactly as a script target is. The
        # list's CONTENTS are what tools/romdata.py checks instead.
        self.carried = {
            f[0] for f in self.fcuts if frames_cell(f[1], f[2]) in memmap.PORTED_ROMDATA
        }

        # The word runs: everything between one pointer member and the
        # next, in stream offsets.
        self.runs, prev = [], 0
        for off, _kind, _i in self.cuts:
            self.runs.append((prev, off))
            prev = off + 4
        self.runs.append((prev, HI - LO))

        # A script STRADDLES when a cut falls strictly inside it, so its
        # words land in more than one struct member and no single macro
        # invocation can emit it. Two did when the only cuts were the
        # three script targets; 41 do now that a frames operand is a
        # pointer member too.
        cut_at = {c[0] for c in self.cuts}
        self.straddles = {
            a
            for a in self.order
            if any(a - LO < c < self.bounds[a] - LO for c in cut_at)
        }

    def frames_ctype(self, i):
        """The member type for frames operand `i`, from its cell's row.

        NOT ALWAYS A FRAME LIST. Fourteen of the nineteen targets are
        arrays of frame pointers; the five drawreq tables are arrays of
        plain byte pointers, read two entries at a time. The map already
        says which by its romdata ctype, so this asks rather than
        assuming, and a target whose cell carries no row fails here
        instead of being declared a frame list that it is not.
        """
        _o, v, a, _op = self.fcuts[i]
        cell = frames_cell(v, a)
        for row in memmap.ROMDATA:
            if row[0] == cell:
                return f"const {row[1]} *"
        fail(f"{cell} is a frames operand target with no romdata row to type it")
        return None

    def entry_expr(self, off):
        """&sis_scripts.sN[k] for a byte offset into the stream."""
        for k, (s, en) in enumerate(self.runs):
            if s <= off < en:
                return f"&sis_scripts.s{k}[{(off - s) // 2}]"
        r = self.reloc_by_off.get(off)
        fail(
            f"offset +{off} is inside a pointer member, not a word run"
            + (f" ({OPS[r[3]][1]} at ${r[2]:05X})" if r else "")
        )
        return ""

    def expr_addr(self, expr):
        """The ROM address an emitted &sis_scripts.sN[k] stands for.

        The inverse of entry_expr, so verify_tables can compare what was
        written with the image rather than with the decode it came from.
        """
        if expr == "NULL":
            return 0
        m = re.fullmatch(r"&sis_scripts\.s(\d+)\[(\d+)\]", expr)
        if not m:
            fail(f"table entry {expr!r} is not a stream reference")
        k, word = int(m.group(1)), int(m.group(2))
        if k >= len(self.runs):
            fail(f"table entry {expr!r} names run s{k}, which does not exist")
        return LO + self.runs[k][0] + word * 2

    def shape_at(self, p, run_end):
        """The shape macro for the script starting at p, or None.

        None for an address that is not a root, for one of the two
        straddling scripts, and for a script that would run past the end
        of this word run: all three have to be emitted instruction by
        instruction.
        """
        if p not in self.bounds or p in self.straddles:
            return None
        if self.bounds[p] > run_end:
            return None
        return SHAPES.get(script_shape(self.byaddr, p, self.bounds[p]))


def emit_preamble(e):
    e.line("/* GENERATED by tools/scriptgen.py - do not edit, do not commit:")
    e.line(" * this is ROM data and atari-assets/ is gitignored.")
    e.line(" *")
    e.line(f" * The drive-record script content: 81 scripts over {HI - LO} bytes,")
    e.line(" * as parameters to the shapes in src/scriptdata.h. Atari's")
    e.line(" * level data, so this file is not tracked; see README.md.")
    e.line(" *")
    e.line(" * SPDX-License-Identifier: GPL-2.0-or-later")
    e.line(" */")
    e.line("")
    e.line("/* SELF-CONTAINED, AND THE PATH IS RELATIVE TO THIS FILE. The host")
    e.line(" * rules link $^ and cc compiles any header in there as a")
    e.line(" * precompiled header of its own, so this one has to stand up")
    e.line(" * alone even though src/scriptdata.c includes it. Same reason")
    e.line(" * romdata_respawn.h carries its own include. */")
    e.line('#include "../src/scriptdata.h"')
    # AND romdata.h FOR THE CARRIED FRAME LISTS, which it reaches through
    # memmap.h: a member naming one of our arrays needs its declaration.
    e.line('#include "../src/romdata.h"')
    e.line("")
    e.line("/* Every jump target here is a uint16_t, which the 68010")
    e.line(" * reads at any even address, and every offset the generator")
    e.line(" * emits is even - scriptdata.h asserts the two that sit 2")
    e.line(" * mod 4. The unaligned case this warns about cannot arise. */")
    e.line("#pragma GCC diagnostic push")
    e.line('#pragma GCC diagnostic ignored "-Waddress-of-packed-member"')
    e.line("")


def emit_tags(e, p, lay):
    """A comment naming what reaches this address, when anything does."""
    tags = list(lay.roots.get(p, []))
    if p in PORT_ENTRIES:
        tags.append(PORT_ENTRIES[p][0])
    if p - LO in lay.targets:
        tags.append("jump target")
    if tags:
        e.line(f"        /* ${p:05X}  {' '.join(tags)} */")


def emit_shape(e, img, p, lay, shape):
    """One script as a single shape invocation."""
    args, q = [], p
    while q < lay.bounds[p]:
        op, w = lay.byaddr[q]
        a2, w2 = insn_args(img, q, op, w)
        args += a2
        e.words(w2)
        q += 2 + len(w) * 2
    e.line(f"        {shape}(" + ", ".join(args) + "),")
    return lay.bounds[p]


def emit_insn(e, img, p, lay):
    """One instruction, for a one-off script or a straddling one."""
    op, w = lay.byaddr[p]
    args, w2 = insn_args(img, p, op, w)
    e.words(w2)
    # Same split as the shape key: the nine-word spawn is its own macro,
    # not SCR_SPAWN with extra arguments.
    name = "SPAWN_PUB" if is_pub(op, w) else OPS[op][1]
    if op in LONG_AT:
        # Opcode and any leading operands only: the long that follows is
        # the next struct member, emitted by the caller as a pointer.
        e.line(
            f"        0x{op:04X}"
            + ("".join(f", {x}" for x in args))
            + f",  /* {name}, target below */"
        )
    else:
        e.line(f"        SCR_{name}(" + ", ".join(args) + "),")
    return p + 2 + len(w) * 2


def emit_stream(e, img, lay):
    """The stream object: four word runs around three pointers."""
    e.line("const struct sis_script_stream sis_scripts = {")
    for k, (s, en) in enumerate(lay.runs):
        e.line(f"    .s{k} = {{")
        p = LO + s
        while p < LO + en:
            emit_tags(e, p, lay)
            shape = lay.shape_at(p, LO + en)
            if shape:
                p = emit_shape(e, img, p, lay, shape)
            else:
                p = emit_insn(e, img, p, lay)
        e.line("    },")

        # Between two runs sits the long that cut them apart, emitted as
        # a pointer member.
        if k < len(lay.cuts):
            _off, kind, i = lay.cuts[k]
            if kind == "t":
                # A SCRIPT TARGET: four placeholder bytes keep the byte
                # count in step and the linker supplies the value, which
                # is why verify_emission excludes these by position.
                _o, tgt, a, op = lay.relocs[i]
                e.long(0)
                e.line(
                    f"    .t{i} = {lay.entry_expr(tgt)},"
                    f"  /* ${a:05X} {OPS[op][1]} -> ${LO + tgt:05X} */"
                )
            else:
                # A FRAME LIST: an absolute address, so the value IS
                # known here and goes into the reconstruction. That
                # keeps these four bytes under the ordinary byte
                # comparison rather than an exemption, and it is what
                # changes the day the entry becomes &sis_frames_x.
                _o, v, a, op = lay.fcuts[i]
                name = frames_cell(v, a)
                carrier = memmap.PORTED_ROMDATA.get(name)
                if carrier:
                    # CARRIED: the member names our array, so the four
                    # bytes are the linker's and not Atari's. Excluded
                    # by position below, the way a script target is.
                    e.long(0)
                    e.line(
                        f"    .f{i} = {carrier[0]},"
                        f"  /* ${a:05X} {OPS[op][1]} -> {name}, ours */"
                    )
                else:
                    # STILL ATARI'S: an absolute address, so the value
                    # is known here and stays under the byte comparison.
                    e.long(v)
                    e.line(
                        f"    .f{i} = ({lay.frames_ctype(i)})0x{v:05X}U,"
                        f"  /* ${a:05X} {OPS[op][1]} -> {name} */"
                    )
    e.line("};")
    e.line("")


LAYOUT_BEGIN = "/* BEGIN GENERATED LAYOUT - tools/scriptgen.py --layout */"
LAYOUT_END = "/* END GENERATED LAYOUT */"


def layout_lines(lay):
    """The stream's struct and its offset asserts, as C.

    WHY THIS IS GENERATED AND STILL LIVES IN src/. Three pointer members
    could be spelled out by hand with their offsets asserted by hand;
    ninety-three cannot, because every offset is a sum over everything
    before it and the struct is 94 word runs and 93 pointers. But the
    layout is SOURCE, not data: it is the shape of our own object, so it
    belongs in a committed header rather than in gitignored output.
    Both are had by generating it from the same cut list that places the
    data and checking the header against that, so a drift fails
    `make check-scriptdata` instead of quietly moving a byte.

    THE OFFSETS ARE IN POINTER WIDTHS, NOT BYTES, for the reason
    src/scriptdata.h gives: only the m68k build has 2740 bytes here,
    because a host pointer is eight.
    """
    out = [LAYOUT_BEGIN, "struct __attribute__((packed)) sis_script_stream {"]
    words = 0
    ptrs = 0
    offs = []
    for k, (s, en) in enumerate(lay.runs):
        n = (en - s) // 2
        offs.append((f"s{k}", words, ptrs))
        out.append(f"    uint16_t s{k}[{n}];")
        words += n * 2
        if k < len(lay.cuts):
            _off, kind, i = lay.cuts[k]
            offs.append((f"{kind}{i}", words, ptrs))
            # THE TWO KINDS POINT AT DIFFERENT THINGS. A script target
            # is an opcode word inside this same stream; a frames
            # operand is a FRAME LIST, an array of frame pointers ended
            # by -1. Spelling the second one `const uint16_t *` was
            # true of its width and of nothing else, and it is what a
            # carried list has to assign to.
            ctype = "const uint16_t *" if kind == "t" else lay.frames_ctype(i)
            out.append(f"    {ctype}{kind}{i};")
            ptrs += 1
    out += ["};", ""]
    for name, byts, np in offs:
        term = f"{byts}" if not np else f"{byts} + {np} * SIS_SCRIPT_P"
        out.append(
            f"SIS_CT_ASSERT(offsetof(struct sis_script_stream, {name}) == {term});"
        )
    out.append(
        f"SIS_CT_ASSERT(sizeof(struct sis_script_stream)"
        f" == {words} + {ptrs} * SIS_SCRIPT_P);"
    )
    out.append(LAYOUT_END)
    return out


def verify_layout(lay):
    """src/scriptdata.h's layout block against the one the cut list wants.

    THE HEADER IS WHAT THE COMPILER READS, so a stale block there would
    place the data one way and describe it another. Changing a single
    run length in the header fails this.
    """
    path = os.path.join(REPO, "src", "scriptdata.h")
    with open(path, encoding="utf-8") as fh:
        text = fh.read().splitlines()
    if LAYOUT_BEGIN not in text or LAYOUT_END not in text:
        fail(
            "src/scriptdata.h has no generated layout block: it must carry "
            "the BEGIN and END marker lines around the struct, so this can "
            "check it"
        )
    got = text[text.index(LAYOUT_BEGIN) : text.index(LAYOUT_END) + 1]
    want = layout_lines(lay)
    for k in range(max(len(got), len(want))):
        g = got[k] if k < len(got) else "(nothing)"
        w = want[k] if k < len(want) else "(nothing)"
        if g != w:
            fail(
                f"src/scriptdata.h's layout block differs from the cut list "
                f"at line {k} of the block: the header says {g.strip()!r} "
                f"and the data wants {w.strip()!r}. Run `python3 "
                f"tools/scriptgen.py --layout` and paste it in"
            )
    print(
        f"scriptgen.py: the header's layout matches the cut list, "
        f"{len(lay.runs)} word runs and {len(lay.cuts)} pointers",
        file=sys.stderr,
    )


def emit_tables(e, levels, subs, lay):
    """The six per-level spawn lists and the four random sub-tables."""
    for lvl, entries in enumerate(levels):
        e.line(f"const struct sis_script_entry sis_script_level{lvl + 1}[] = {{")
        for lo, hi, ptr in entries:
            tgt = "NULL" if not ptr else lay.entry_expr(ptr - LO)
            e.line(f"    {{ {lo}, {hi}, {tgt} }},")
        e.line("    { SIS_SCRIPT_END, SIS_SCRIPT_END, NULL },")
        e.line("};")
    e.line("")
    e.line("const struct sis_script_entry *const")
    e.line("    sis_script_levels[SIS_SCRIPT_LEVELS] = {")
    for lvl in range(LEVELS):
        e.line(f"    sis_script_level{lvl + 1},")
    e.line("};")
    e.line("")
    e.line("const uint16_t *const")
    e.line("    sis_script_subtabs[SIS_SCRIPT_SUBTABS][SIS_SCRIPT_SUBTAB_LEN] = {")
    for row in subs:
        cells = ", ".join("NULL" if not p else lay.entry_expr(p - LO) for p in row)
        e.line(f"    {{ {cells} }},")
    e.line("};")
    e.line("")


def emit_entries(e, lay):
    """The entry points only the PORT names.

    Following the tables cannot find these: boardrespawn.c reaches two
    by flavor and board.c the third through sis_plantrec, all three as
    bare ROM addresses. Emitting them as pointers is what lets those
    literals go away.
    """
    for addr, (name, why) in sorted(PORT_ENTRIES.items()):
        if addr not in lay.byaddr:
            fail(f"port entry ${addr:05X} is not an instruction boundary")
        e.line(f"/* ${addr:05X}: {why} */")
        e.line(
            f"const uint16_t *const sis_script_{name} = {lay.entry_expr(addr - LO)};"
        )
    e.line("")
    e.line("#pragma GCC diagnostic pop")
    e.line("")


def emit(img, levels, subs, lay):
    """Write the content header, and the bytes it stands for."""
    e = Emitter()
    emit_preamble(e)
    emit_stream(e, img, lay)
    emit_tables(e, levels, subs, lay)
    emit_entries(e, lay)
    return "\n".join(e.lines) + "\n", bytes(e.buf)


def verify_binary(img, path, carried=()):
    """Compare a compiled, placed dump of the stream against the ROM.

    THE PROOF, AND THE ONLY CHECK HERE THAT SEES THE COMPILER. Everything
    else in this file reconstructs what the generator MEANT to write;
    this compares what GCC actually emitted. Linking the stream at
    $1D40C makes its three internal pointers resolve to the same
    absolute values Atari's copy holds, so all 2740 bytes are
    comparable, relocations included, and a wrong shape or a dropped
    operand has nowhere to hide. Breaking one shape macro on purpose
    moved 74 bytes, which is how this was confirmed able to fail.
    """
    with open(path, "rb") as fh:
        built = fh.read()
    want = img.b[LO:HI]
    if len(built) != len(want):
        fail(
            f"{path} is {len(built)} bytes, the script region is "
            f"{len(want)}: check that the link placed .scripts at "
            f"${LO:05X} and that objcopy took that section"
        )
    # A CARRIED FRAME LIST'S FOUR BYTES ARE THE LINKER'S, so they cannot
    # match Atari's address and are excluded by position, the same
    # treatment the three script targets get. What replaces the
    # comparison is tools/romdata.py, which reads the list out of the
    # image and fails unless every entry is a frame and the list is
    # terminated.
    skip = set()
    for off in carried:
        skip.update(range(off, off + 4))

    bad = [i for i in range(len(want)) if i not in skip and built[i] != want[i]]
    if bad:
        for i in bad[:16]:
            print(
                f"scriptgen.py: +{i} (${LO + i:05X}): built "
                f"{built[i]:02X}, image has {want[i]:02X}",
                file=sys.stderr,
            )
        fail(f"{len(bad)} of {len(want)} bytes differ from the ROM")
    print(
        f"scriptgen.py: compiled stream matches the image, "
        f"{len(want) - len(skip)} of {len(want)} bytes; the other "
        f"{len(skip)} are {len(carried)} frame lists we carry",
        file=sys.stderr,
    )


def addr_s(a):
    """A script target for a message: $1D932, or NULL for a rolled one."""
    return "NULL" if not a else f"${a:05X}"


def tables_wanted(img):
    """Atari's entries: the six lists then the four sub-tables."""
    want = []
    for lvl in range(LEVELS):
        e = img.u32(TRANS_LVLTAB + lvl * 4)
        while img.u8(e) != TERMINATOR:
            want.append((f"level {lvl + 1}", img.u8(e), img.u8(e + 1), img.u32(e + 2)))
            e += 6
    for t in range(SUBTABS):
        for j in range(SUBTAB_LEN):
            want.append(
                (
                    f"sub-table {t}[{j}]",
                    None,
                    None,
                    img.u32(TRANS_SUBTAB + t * 16 + j * 4),
                )
            )

    return want


def tables_emitted(text, lay):
    """The same, read back out of the generated C."""
    got = []
    for m in re.finditer(r"sis_script_level\d\[\] = \{(.*?)\n\};", text, re.S):
        for lo, hi, tgt in re.findall(r"\{ (\d+), (\d+), ([^}]+) \}", m.group(1)):
            if int(lo) == TERMINATOR:
                continue
            got.append((int(lo), int(hi), lay.expr_addr(tgt.strip())))
    m = re.search(r"sis_script_subtabs\[.*?\] = \{(.*?)\n\};", text, re.S)
    for row in m.group(1).strip().split("\n"):
        for tgt in row.strip().strip("{},").split(", "):
            got.append((None, None, lay.expr_addr(tgt.strip())))

    return got


def verify_port_entries(text, lay):
    """Every port entry's emitted pointer lands where it says it does.

    The six entries in PORT_ENTRIES are the only pointers here that no
    table reaches, so verify_tables never sees them and the differentials
    only pin the ones a case happens to stage. emit_entries already
    refuses an address that is not an instruction boundary; what is
    unchecked is the EXPRESSION it writes, because entry_expr has to
    pick the run an offset falls in and the runs are cut at the three
    relocating longs rather than anywhere obvious.

    NAME THE EDIT THAT MAKES IT FAIL: have entry_expr pick the next run
    along, or the previous one, for any entry past the first long. Hand
    arithmetic gets this wrong easily - $1D798 sits 14 words into s1 and
    s1 starts at $1D77C, not at the first long's $1D74A.
    """
    for addr, (name, _why) in sorted(PORT_ENTRIES.items()):
        m = re.search(
            r"const uint16_t \*const sis_script_" + name + r" = ([^;]+);", text
        )
        if not m:
            fail(f"port entry {name} was not emitted")
        got = lay.expr_addr(m.group(1))
        if got != addr:
            fail(
                f"port entry {name} was emitted as {m.group(1)}, which is "
                f"{addr_s(got)}, but it names {addr_s(addr)}"
            )
    print(
        f"scriptgen.py: {len(PORT_ENTRIES)} port entries land on their addresses",
        file=sys.stderr,
    )


def verify_tables(img, text, lay):
    """Compare the EMITTED tables against Atari's, entry by entry.

    The stream is checked byte for byte by verify_emission and again by
    `make check-scriptdata`. The tables are not: they hold pointers, so
    ours and the ROM's differ by construction and no byte compare can
    run. What CAN be compared is where each pointer lands, and that is
    what this does - the emitted C is read back and every target mapped
    to the address it stands for.

    WHY IT MATTERS THAT THIS IS SEPARATE. read_tables derives the
    entries from the image in the same pass that emits them, so a bug
    there produces a table and an expectation that agree. The
    differentials cannot catch it either: diff_12dfa.rhai reads its
    answer key from our own array, for the good reason that the port
    plants our pointer and not $1D932. Nothing else compares these 82
    entries with Atari's bytes.

    NAME THE EDIT THAT MAKES IT FAIL: swap two entries in a level's
    list, change a band byte, or point an entry one script along.
    """
    want = tables_wanted(img)
    got = tables_emitted(text, lay)
    if len(got) != len(want):
        fail(f"emitted {len(got)} table entries, the image has {len(want)}")
    for (where, lo, hi, ptr), (glo, ghi, gptr) in zip(want, got):
        if (lo, hi) != (glo, ghi):
            fail(f"{where} band is ({glo}, {ghi}), the image has ({lo}, {hi})")
        if ptr != gptr:
            fail(f"{where} points at {addr_s(gptr)}, the image has {addr_s(ptr)}")
    print(
        f"scriptgen.py: {len(want)} table entries match the image",
        file=sys.stderr,
    )


def check_spawn_high_bytes(insns):
    """Opcode 0's flag and flavor are emitted as low bytes.

    Nothing in the shipped data sets the high byte, but that is a fact
    about the data rather than about the format, so it is checked: a
    high byte here would be dropped without a word.
    """
    for a, op, w in insns:
        if op == 0x00 and ((w[3] >> 8) or (w[4] >> 8)):
            fail(
                f"SPAWN at ${a:05X} has a non-zero high byte in its "
                f"flag/flavor words ({w[3]:04X}/{w[4]:04X}); the "
                f"emission would drop it"
            )


def find_frames_cuts(insns):
    """Every frames operand, as a cut in the word runs.

    THE SAME TREATMENT THE THREE SCRIPT TARGETS GET, and for the same
    reason: a frame list's address is a POINTER, so it belongs in a
    pointer member and not in two words of a uint16_t run. While it sat
    in the run, no frame list could ever become a C array, because the
    only way to write one there is SCR_LONG, which splits its argument
    with a shift, and the address of a C object is not a constant
    expression. A pointer member takes `&sis_frames_x` the moment the
    array exists; until then it holds Atari's address, which is a
    constant and so compiles to the same four bytes the run used to.

    AN INDEX WAS TRIED FIRST AND WAS WRONG. It made the interpreter
    resolve the operand through a table, which diff_12896 rejects on
    the board's own evidence: $0C and $0D take the long AT FACE VALUE.
    A pointer member keeps that true.
    """
    cuts = []
    for a, op, w in insns:
        # OPCODE 0'S HEAD POINTER IS A FRAME LIST TOO, and was the last
        # place one hid. The nine-word form plants it straight into the
        # record's +$3E, which is the member SCR_FRAMES writes, so it is
        # the same kind of pointer at the same destination and earns the
        # same treatment. It is keyed off the form rather than LONG_AT
        # because opcode 0 has two forms and only the long one carries it.
        if is_pub(op, w):
            i = SPAWN_WORDS + 2
            v = (w[i] << 16) | w[i + 1]
            frames_cell(v, a)
            cuts.append((a + 2 + i * 2 - LO, v, a, op))
            continue
        if op not in LONG_AT or LONG_AT[op][1] != "frames":
            continue
        i = LONG_AT[op][0]
        v = (w[i] << 16) | w[i + 1]
        frames_cell(v, a)
        cuts.append((a + 2 + i * 2 - LO, v, a, op))
    return cuts


def find_relocs(insns, byaddr):
    """The longs that point back into the region, as stream offsets.

    These become real pointers, so the stream is cut into word runs at
    each one. A target outside the region, or one that is not an
    instruction boundary, means the decode is wrong.
    """
    relocs = []
    for a, op, w in insns:
        if op not in LONG_AT or LONG_AT[op][1] != "script":
            continue
        i = LONG_AT[op][0]
        tgt = (w[i] << 16) | w[i + 1]
        if not LO <= tgt < HI:
            fail(f"{OPS[op][1]} at ${a:05X} jumps to ${tgt:05X}, outside the region")
        if tgt not in byaddr:
            fail(
                f"{OPS[op][1]} at ${a:05X} jumps to ${tgt:05X}, "
                f"which is not an instruction boundary"
            )
        relocs.append((a + 2 + i * 2 - LO, tgt - LO, a, op))
    relocs.sort()
    return relocs


def verify_emission(img, text, emitted, lay):
    """Compare the emitted bytes against the ROM, by position.

    The emission is built from the VALUES WRITTEN OUT, not from the
    decode, so that an argument the generator drops or widens fails
    here. Checking the decode against the image would only compare two
    things the same pass produced.

    THE THREE RELOCATING LONGS ARE EXCLUDED BY POSITION, because those
    twelve bytes are the ones that cannot match: the ROM holds an
    absolute address into its own copy, and ours holds whatever the
    linker resolves. They are checked by TARGET instead. Excluding them
    by position rather than by "wrote a zero" keeps this able to fail: a
    wrong byte inside a long slot still has to be a correct target.
    """
    if len(emitted) != HI - LO:
        fail(f"emission is {len(emitted)} bytes, image has {HI - LO}")
    skip = set()
    for off, _tgt, _a, _op in lay.relocs:
        skip.update(range(off, off + 4))
    for off in lay.carried:
        skip.update(range(off, off + 4))
    for i, (x, y) in enumerate(zip(emitted, img.b[LO:HI])):
        if i not in skip and x != y:
            fail(
                f"emission differs from the ROM at +{i} "
                f"(${LO + i:05X}): wrote {x:02X}, image has {y:02X}"
            )
    print(
        f"scriptgen.py: emission reconstructs "
        f"{len(emitted) - len(skip)} of {len(emitted)} bytes "
        f"byte identical; the other {len(skip)} are "
        f"{len(lay.relocs)} relocating longs and {len(lay.carried)} frames "
        f"operands naming an array of ours",
        file=sys.stderr,
    )

    # Each excluded long must still name an instruction boundary, and
    # the text must carry a pointer member for it. The ROM's own value
    # is the reference: a mis-sited pointer fails here.
    for k, (off, tgt, _a, _op) in enumerate(lay.relocs):
        rom = int.from_bytes(img.b[LO + off : LO + off + 4], "big")
        if rom - LO != tgt:
            fail(
                f"long at +{off} holds ${rom:05X} but the emitted "
                f"pointer targets +{tgt} (${LO + tgt:05X})"
            )
        if LO + tgt not in lay.byaddr:
            fail(f"long at +{off} targets ${LO + tgt:05X}, not an instruction boundary")
        if f".t{k} = " not in text:
            fail(f"the long at +{off} emitted no pointer member")
    print(
        f"scriptgen.py: {len(lay.relocs)} relocations target instruction "
        f"boundaries ${', $'.join(f'{LO + r[1]:05X}' for r in lay.relocs)}",
        file=sys.stderr,
    )


def parse_args():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--image", default=os.path.join(REPO, "atari-assets", "marble_program.bin")
    )
    ap.add_argument(
        "--out", default=os.path.join(REPO, "atari-assets", "romdata_script.h")
    )
    ap.add_argument(
        "--spans",
        default=os.path.join(REPO, "build", "spans_scriptgen.json"),
        help="where to record the ROM bytes this recovers",
    )
    ap.add_argument("--check", action="store_true", help="verify only; write nothing")
    ap.add_argument(
        "--carried-syms",
        action="store_true",
        help="print a --defsym for every frame list we carry, so "
        "check-scriptdata can link the stream alone: those four bytes "
        "are excluded from its comparison, so the value is irrelevant "
        "and only the link needs satisfying",
    )
    ap.add_argument(
        "--layout",
        action="store_true",
        help="print the stream's struct and offset asserts, to paste "
        "into src/scriptdata.h between its two marker lines",
    )
    ap.add_argument(
        "--verify-binary",
        metavar="FILE",
        help="compare FILE, a raw dump of the compiled stream linked at "
        "its ROM address, against the staged image and exit nonzero on "
        "any difference",
    )
    return ap.parse_args()


def main():
    args = parse_args()
    img = Image(args.image)

    insns = decode(img)
    levels, subs, roots = read_tables(img)
    byaddr = {a: (op, w) for a, op, w in insns}

    check_spawn_high_bytes(insns)
    relocs = find_relocs(insns, byaddr)
    print(
        f"scriptgen.py: {len(insns)} instructions, {HI - LO} bytes, "
        f"{len(roots)} roots, {len(relocs)} relocating longs",
        file=sys.stderr,
    )

    fcuts = find_frames_cuts(insns)
    print(
        f"scriptgen.py: {len(fcuts)} frames operands become pointer "
        f"members, over {len({f[1] for f in fcuts})} frame lists",
        file=sys.stderr,
    )
    lay = Layout(byaddr, roots, relocs, fcuts)

    if args.carried_syms:
        names = sorted(
            {
                memmap.PORTED_ROMDATA[frames_cell(f[1], f[2])][0]
                for f in fcuts
                if frames_cell(f[1], f[2]) in memmap.PORTED_ROMDATA
            }
        )
        print(" ".join(f"-Wl,--defsym={n}=0" for n in names))
        return 0

    if args.layout:
        print("\n".join(layout_lines(lay)))
        return 0

    # THE HEADER IS WHAT THE COMPILER SEES, so a stale block there would
    # place the data one way and describe it another. Checked before the
    # bytes, since every offset below depends on the same cut list.
    verify_layout(lay)

    if args.verify_binary:
        verify_binary(img, args.verify_binary, lay.carried)
        return 0

    text, emitted = emit(img, levels, subs, lay)
    verify_emission(img, text, emitted, lay)
    verify_tables(img, text, lay)
    verify_port_entries(text, lay)

    if args.check:
        return 0
    with open(args.out, "w") as fh:
        fh.write(text)
    print(f"scriptgen.py: wrote {args.out}", file=sys.stderr)
    # WHICH OF ATARI'S BYTES THIS REPLACES, for tools/extents.py. The
    # region has no cell row naming it, so without this the cartridge
    # carried the stream twice: once as sis_scripts and once as the
    # 2740 bytes of $1D40C..$1DEBF that verify_emission just proved our
    # C reproduces. The tables above $1DEC0 are left out on purpose;
    # this claims the stream and nothing else.
    spans = {
        "by": "tools/scriptgen.py",
        "spans": [{"name": "sis_scripts", "lo": LO, "hi": HI - 1}],
    }
    with open(args.spans, "w", encoding="utf-8") as fh:
        json.dump(spans, fh, indent=1)
        fh.write("\n")
    print(f"scriptgen.py: wrote {args.spans}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
