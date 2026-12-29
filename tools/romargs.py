#!/usr/bin/env python3
"""Every port's parameter list, against the argument list Atari's ROM
declares.

WHY THIS EXISTS. Atari's code reads its state out of globals at fixed
addresses, so its routines take very few arguments: $158CC takes none at
all, and $121B8 takes one, the record it walks. Our ports take those
arguments plus a context struct threaded down from the caller, which
carries the addresses the ROM reaches as immediates. That inversion is
invisible one routine at a time and it compounds, because every routine
added under it has to thread its addresses through every ancestor.

This reports the size of it: for each port, how many arguments the ROM
entry reads off the stack, how many parameters our C declares, and the
difference.

HOW THE ROM SIDE IS READ. From the entry's own instructions, not from a
decompiler's guess. An m68k callee finds its arguments above the return
address, so the first argument sits at SP + (bytes the prologue pushed)
+ 4, and argument k sits four bytes past argument k-1. Reading
`%sp@(32)` after a seven-register `moveml` is therefore a read of
argument 0, and the highest argument index any instruction touches,
plus one, is the count.

WHAT IT REFUSES TO GUESS. A displacement off SP only means what it says
while SP is where the prologue left it, so the scan stops at the first
instruction that moves SP, and a routine whose arguments are not all
read by then is reported `?` rather than counted. A routine that builds
a frame with `link` is scanned whole, because its `%fp@(8)` keeps
meaning argument 0 for the length of the body. A count this prints is
one it read; a routine it could not read prints no count.

NAME THE EDIT THAT MAKES IT FAIL: give a port another parameter and its
delta grows; delete the context parameter from a port whose ROM entry
takes one argument and the delta goes to zero. The ROM side cannot move
without a different ROM, which is what makes the comparison worth
anything.
"""

import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# The stock program image and the address it starts at. substitute.py
# carries the same two numbers for the same region: this is Atari's
# unpatched code, so a port is compared against the ROM and never
# against our own patched image.
STOCK = os.path.join(ROOT, "atari-assets", "marble_stock.bin")
REGION_BASE = 0x10000

# The port's subject, spelled the way coverage.py spells it, so the two
# tools agree on what counts as a tagged port. A bare FUN_ mention is
# not a claim; the parenthesized form is.
SUBJECT_RE = re.compile(r"\(FUN_00([0-9A-Fa-f]{6})\)")

# A function declaration or definition: a return type, a name, and a
# parameter list opening on the same line. Deliberately loose about the
# return type and strict about the name, because the name is what ties
# the declaration to the tag above it.
DECL_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_ \t\*]*?\b([a-z_][a-z0-9_]*)\s*\(", re.M)

# SURPLUS A READING OF THE ROM SHOWS TO BE CORRECT, as a count per port
# and the reason for it.
#
# AN ENTRY HERE MUST BE A READING, not a note that the parameter is
# inconvenient to remove, and the bar is that C cannot express what the
# machine does. "The caller already has it" is not that bar: a port can
# derive a value where it needs it.
#
# EMPTY, AND THAT IS THE POINT OF A RATCHET, the way libcalls.py's
# ALLOWED is empty.
#
# THE CASE THAT LOOKED LIKE ONE AND WAS NOT, written down so it is not
# re-argued: $158F6 and $158CC thread a `flag` that models real machine
# behavior. $1B9CC reads TWO stack slots, `%sp@(24)` as a pointer and
# `%sp@(31)` as a byte, while $158F6 pushes the record once per call and
# reclaims three pushes together with `lea %sp@(12),%sp`, so the byte it
# reads is the previous call's un-popped argument: the same record
# pointer, low byte $A4 or $20, never zero.
#
# That is a genuine ROM artifact, but it does NOT justify a parameter.
# $1B9CC really does take two arguments, so a two-parameter port of it
# matches the ROM already. And $158F6 has exactly ONE caller, so the
# residue is always the record's own low byte and $158F6 can derive it
# where it calls the scroll rather than $158CC handing it down. Both
# entries are debt, and counting them as justified would have frozen
# the one thing the audit exists to find.
# THE ONE ENTRY, AND IT IS NOT A SURPLUS PARAMETER AT ALL: it is this
# scan reading five arguments where the entry reads six. $28E3C takes
# (value, flags, col, row, width, mode) and the row is the one the
# prologue cannot see, because the ROM reads it THROUGH A SHIFTED FRAME:
#
#   $28E8C  move.w (0x22,SP),D0w   the mode, at the frame's own offset
#   $28E92  move.l D0,-(SP)        and now every offset is four lower
#   $28E94  move.w (0x1e,SP),D0w   $1E+4 = $22-8: the ROW, not the width
#
# rom_arg_count stops at the first SP move on purpose, and says so where
# nothing at all was read before one. Here four arguments ARE read in the
# prologue, so the scan reports a count rather than a `?`, and that count
# is a lower bound: the gap it leaves is argument 4 exactly.
#
# WHICH IS WHY THE PARAMETER NAMED IS `mode` AND THE ARGUMENT MISSED IS
# `row`. The scan has no way to say which index it failed to see, so it
# attributes the shortfall to the last parameter. Reading the entry is
# what settles it, and project-sisyphus-ij0e is the tool fix: tracking
# SP across the body would make the count exact and empty this table
# again.
JUSTIFIED = {
    "sis_num_print": (
        1,
        "$28E94 reads the row through a frame $28E92's push had just "
        "shifted, so the entry reads six arguments where a scan that "
        "stops at the first push sees five",
    ),
    "sis_glyph_print": (
        1,
        "$28F0A reads the row through a frame $28F08's push had just "
        "shifted, exactly as $28E94 does in sis_num_print above: the two "
        "entries are byte-identical but for the placer they call, so "
        "they are miscounted identically and for the same reason",
    ),
    "sis_hex_place": (
        1,
        "$28E20 reads the row as `move.w (0x22,SP),D0w` - $22 rather "
        "than $12 because THREE longs went on the stack between the "
        "prologue and that read, two of them arguments to the $10C "
        "call at $28E1A. The scan stops at the first of those pushes "
        "at $28E10, so it sees the three read before it; the fourth "
        "is read after, and diff_28e00's J0 and J1 assert all four "
        "arriving at the two callees",
    ),
}

# THE DEBT, as it stood when this audit was written.
#
# Surplus parameters, less the justified ones above. A RATCHET, NOT A
# GATE: it may fall and must not rise. Adding a routine that threads a
# context raises it and fails the build, which is the whole reason this
# number exists - the inversion it measures is invisible one routine at
# a time and compounds, because each routine added under it has to
# thread its addresses through every ancestor.
#
# NAME THE EDIT THAT MAKES IT FAIL: give any port another parameter its
# ROM entry does not read. Lowering it is the work; when a dissolution
# lands, this number comes down with it in the same commit.
#
# IT FELL TO ZERO BECAUSE THE DEBTORS LEFT, not because the debt was
# paid. All 79 surplus parameters moved to old-ports/ with the ports
# that carried them, and a count of nothing is zero for free. Nobody
# should read this number as an achievement.
#
# It stays at zero anyway, and that is the point: a rewritten routine
# takes the ROM's arguments and no others, so the first one to thread a
# context fails this gate instead of setting a new baseline. The debt
# was never repayable one routine at a time, which is what 79 recorded
# over the life of the port. Zero is the only baseline that cannot
# accumulate the same way twice.
SURPLUS_BASELINE = 0

# A 68010 C routine taking more than eight stack arguments would be
# remarkable, and this ROM holds none. A count above it means the scan
# read something that is not an argument: the three routines whose
# extent ran into a neighbor reported 210, 851 and 762, each of which
# read as a port MISSING hundreds of parameters.
ARG_SANITY_MAX = 8

# A tabled neighbor further off than this is not a bound, because
# rom_functions.txt lists 221 routines for a 128KB region and misses
# many: $160F6's next tabled address is $16300, several routines away.
MAX_TABLED_EXTENT = 0x2000

# How far to disassemble when the table gives no usable bound. The
# routine's own rts ends the scan, so this only has to be long enough to
# reach it.
SCAN_WINDOW = 0x400

# A rom_functions.txt line is an address and a name.
FUNCTION_FIELDS = 2

# One disassembled line: address, bytes, mnemonic, operands.
INSN_RE = re.compile(r"^\s*([0-9a-f]+):\t([0-9a-f ]+)\t\s*(\S+)\s*(.*)$")

# A displacement off the stack pointer or the frame pointer, as objdump
# prints MIT syntax. The displacement is decimal.
SP_DISP_RE = re.compile(r"%sp@\((-?\d+)\)")
FP_DISP_RE = re.compile(r"%fp@\((-?\d+)\)")

# Anything that moves SP out from under a displacement: a push, a pop,
# an explicit adjustment, or a frame being torn down.
SP_MOVES = ("%sp@-", "%sp@+")
SP_DEST_RE = re.compile(r",\s*%sp$")


# objdump spells A6 and A7 by their role, so a register range can end in
# %fp or %sp and a digit is not always there to subtract.
REG_INDEX = {f"%d{i}": i for i in range(8)}
REG_INDEX.update({f"%a{i}": 8 + i for i in range(8)})
REG_INDEX["%fp"] = 14
REG_INDEX["%sp"] = 15


def registers_pushed(mnemonic, operands):
    """Bytes this instruction pushes, if it is saving registers."""
    if "%sp@-" not in operands:
        return 0
    if mnemonic.startswith("movem"):
        regs = operands.split(",")[0]
        count = 0
        for piece in regs.split("/"):
            piece = piece.strip()
            if "-" in piece:
                lo, hi = piece.split("-")
                if lo not in REG_INDEX or hi not in REG_INDEX:
                    return 0
                count += REG_INDEX[hi] - REG_INDEX[lo] + 1
            elif piece in REG_INDEX:
                count += 1
            else:
                return 0
        return 4 * count
    if mnemonic in ("movel", "move.l"):
        return 4
    if mnemonic in ("movew", "move.w"):
        return 2
    return 0


def rom_functions():
    """Every ROM routine's address, so one routine's extent is bounded
    by the next one's start rather than by a guess."""
    path = os.path.join(HERE, "rom_functions.txt")
    addrs = []
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            parts = line.split()
            if len(parts) >= FUNCTION_FIELDS:
                addrs.append(int(parts[0], 16))
    return sorted(set(addrs))


def disassemble(start, stop):
    """Atari's own instructions for one routine."""
    out = subprocess.run(
        [
            "m68k-none-elf-objdump",
            "-D",
            "-b",
            "binary",
            "-m",
            "m68k:68010",
            f"--adjust-vma={REGION_BASE:#x}",
            f"--start-address={start:#x}",
            f"--stop-address={stop:#x}",
            STOCK,
        ],
        capture_output=True,
        text=True,
        check=True,
    )
    insns = []
    for line in out.stdout.splitlines():
        m = INSN_RE.match(line)
        if m:
            mnemonic = m.group(3)
            insns.append((int(m.group(1), 16), mnemonic, m.group(4)))
            # STOP AT THE ROUTINE'S OWN RETURN. rom_functions.txt holds
            # 221 entries for this whole region and does not list every
            # routine, so the next tabled address can be several
            # unlisted routines away: $160F6's is $16300. Reading to
            # there counted a NEIGHBOR's frame displacements and
            # reported 210 arguments. A return is the routine's own
            # boundary and needs no table.
            #
            # An early return truncates the scan, which can only lose
            # an argument read that happens after it. Every entry read
            # here loads its arguments in the prologue, before any
            # branch, so that risk is small and it errs toward
            # reporting FEWER surplus parameters rather than more.
            if mnemonic in ("rts", "rte"):
                break
    return insns


def prologue(insns):
    """Where this routine's arguments start, and what it is measured
    from.

    Returns (base, framed, index): the displacement argument 0 sits at,
    whether that displacement is off the frame pointer rather than SP,
    and the instruction the prologue ends at.

    A callee finds its arguments above the return address, so SP-relative
    they begin at (bytes the prologue pushed) + 4. With a frame they are
    at a fixed 8 off FP: the saved FP and the return address.

    ORDER IS NOT FIXED. $160F6 links BEFORE it saves registers and
    $121B8 only saves, so the saves are counted first and the link is
    taken wherever it falls: counting them in one fixed order read
    $160F6's frame as seven arguments.
    """
    saved = 0
    i = 0
    while i < len(insns):
        _, mnemonic, operands = insns[i]
        pushed = registers_pushed(mnemonic, operands)
        if not pushed:
            break
        saved += pushed
        i += 1

    framed = False
    if i < len(insns) and insns[i][1].startswith("link"):
        framed = True
        i += 1
        # A link before the saves: take the saves after it too, so the
        # prologue ends past both however they were ordered.
        while i < len(insns) and registers_pushed(*insns[i][1:]):
            i += 1

    return (8 if framed else saved + 4), framed, i


def rom_arg_count(insns):
    """How many arguments this entry reads, and whether it could be
    read at all.

    Returns (count, note). A count of None means the scan stopped
    before it could account for the arguments, which is reported rather
    than guessed at.
    """
    if not insns:
        return None, "no instructions"

    base, framed, i = prologue(insns)

    if framed:
        # A frame pointer keeps its meaning for the whole body, so the
        # whole body is fair to read.
        disps = []
        for _, _, operands in insns:
            disps += [int(d) for d in FP_DISP_RE.findall(operands)]
        body = "link frame"
    else:
        disps = []
        body = "prologue only"
        for _, mnemonic, operands in insns[i:]:
            # Once SP moves, a displacement off it means something else.
            if any(tok in operands for tok in SP_MOVES):
                break
            if SP_DEST_RE.search(operands) or mnemonic.startswith("link"):
                break
            disps += [int(d) for d in SP_DISP_RE.findall(operands)]

    args = [d for d in disps if d >= base and d - base < 4 * ARG_SANITY_MAX]
    # IMPLAUSIBLE IS NOT A FINDING. Anything past the sanity bound is
    # not an argument, it is the scan having read something else, and a
    # displacement that large with nothing below it means the whole read
    # is untrustworthy rather than merely long.
    if [d for d in disps if d >= base] and not args:
        return None, "displacement past the argument window"
    if not args:
        if framed:
            return 0, body
        # Nothing was read before SP moved. A routine with no arguments
        # and one that reads them after a push look identical from the
        # prologue alone, but they differ over the whole body: an
        # argument has to be reached by SOME displacement off SP or FP,
        # wherever SP happens to be when it is read. A routine whose
        # whole body contains no such displacement is therefore reading
        # no arguments at all, which is $158CC, and is the case this
        # audit most wants to name.
        #
        # The gap this leaves: a routine that copies SP into an address
        # register and reads through that. None is known here, and it
        # would show up as a zero with an `lea %sp@(n),%aN` in the body,
        # so the count is reported with that caveat rather than hedged
        # into a `?` that hides every genuine zero.
        for _, _, operands in insns:
            if SP_DISP_RE.search(operands) or FP_DISP_RE.search(operands):
                return None, "args read after SP moves"
        return 0, "no stack reads in body"
    return max((d - base) // 4 for d in args) + 1, body


def split_params(text):
    """One parameter list, split on commas that are not inside
    parentheses, so a function-pointer parameter stays one
    parameter."""
    depth = 0
    out = []
    cur = ""
    for ch in text:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def ports():
    """Every tagged port, as (name, rom address, parameter list)."""
    found = {}
    for name in sorted(os.listdir(os.path.join(ROOT, "src"))):
        if not name.endswith((".c", ".h")):
            continue
        path = os.path.join(ROOT, "src", name)
        with open(path, encoding="utf-8") as fh:
            text = fh.read()
        for tag in SUBJECT_RE.finditer(text):
            addr = int(tag.group(1), 16)
            decl = DECL_RE.search(text, tag.end())
            if not decl:
                continue
            fn = decl.group(1)
            # The parameter list, up to the balancing paren.
            depth = 0
            start = decl.end() - 1
            for pos in range(start, min(len(text), start + 4000)):
                if text[pos] == "(":
                    depth += 1
                elif text[pos] == ")":
                    depth -= 1
                    if depth == 0:
                        params = split_params(text[start + 1 : pos])
                        break
            else:
                continue
            if params == ["void"]:
                params = []
            # A port declared in a header and defined in a .c is one
            # port: keep the first spelling and let coverage.py be the
            # authority on duplicates.
            found.setdefault(fn, (addr, params, name))
    return found


def scan(table, bounds, limit):
    """Every port read against its ROM entry, as one row each."""
    rows = []
    for fn, (addr, params, where) in sorted(table.items(), key=lambda kv: kv[1][0]):
        stop = next((b for b in bounds if b > addr), None)
        # A tabled neighbor further off than this is no bound at all:
        # rom_functions.txt does not list every routine, so fall back to
        # a window and let the routine's own rts end the scan.
        if stop is None or stop - addr > MAX_TABLED_EXTENT:
            stop = addr + SCAN_WINDOW
        try:
            insns = disassemble(addr, stop)
        except subprocess.CalledProcessError:
            rows.append((fn, addr, None, len(params), params, "objdump failed", where))
            continue
        count, note = rom_arg_count(insns)
        rows.append((fn, addr, count, len(params), params, note, where))
        if limit and len(rows) >= limit:
            break
    return rows


def print_table(rows, show_all):
    """One line per port, showing what the ROM takes against what we
    declare. Ports that already match are listed only with --all, so the
    default output is the work remaining."""
    print(
        f"{'port':<28} {'rom':>8} {'rom':>5} {'port':>5} {'delta':>6}  extra parameters"
    )
    print(f"{'':<28} {'':>8} {'args':>5} {'parm':>5} {'':>6}")
    for fn, addr, count, nparams, params, note, _ in rows:
        if count is None:
            if show_all:
                print(f"{fn:<28} ${addr:06X} {'?':>5} {nparams:>5} {'':>6}  ({note})")
            continue
        delta = nparams - count
        if delta == 0 and not show_all:
            continue
        extra = ", ".join(params[count:]) if delta > 0 else ""
        print(f"{fn:<28} ${addr:06X} {count:>5} {nparams:>5} {delta:>+6}  {extra}")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--all",
        action="store_true",
        help="list every port, not just the ones that differ",
    )
    ap.add_argument("--limit", type=int, default=0, help="stop after this many ports")
    ap.add_argument(
        "--check",
        action="store_true",
        help="fail if the debt has moved from SURPLUS_BASELINE in either "
        "direction, or if a JUSTIFIED entry is stale",
    )
    args = ap.parse_args()

    if not os.path.exists(STOCK):
        print(f"romargs: no stock image at {STOCK}", file=sys.stderr)
        return 1

    bounds = rom_functions()
    table = ports()

    rows = scan(table, bounds, args.limit)

    read = [r for r in rows if r[2] is not None]
    unread = [r for r in rows if r[2] is None]
    excess = [r for r in read if r[3] > r[2]]
    match = [r for r in read if r[3] == r[2]]
    fewer = [r for r in read if r[3] < r[2]]

    print_table(rows, args.all)

    total_excess = sum(r[3] - r[2] for r in excess)
    justified = 0
    for fn, _, count, nparams, _, _, _ in excess:
        allowed, _reason = JUSTIFIED.get(fn, (0, ""))
        justified += min(allowed, nparams - count)
    debt = total_excess - justified

    print()
    print(f"ports tagged with a ROM subject : {len(rows)}")
    print(f"  rom entry read                : {len(read)}")
    print(f"  rom entry not readable        : {len(unread)}")
    print(f"  port matches the ROM          : {len(match)}")
    print(f"  port takes MORE than the ROM  : {len(excess)}")
    print(f"  port takes FEWER than the ROM : {len(fewer)}")
    print(f"  surplus parameters in total   : {total_excess}")
    print(f"  of those, justified           : {justified}")
    print(f"  debt against the ROM          : {debt} (baseline {SURPLUS_BASELINE})")

    # A JUSTIFIED ENTRY THAT IS NO LONGER NEEDED is reported, so it goes
    # rather than rotting: libcalls.py's ratchet works the same way, and
    # that is how its last entry came out.
    stale = []
    for fn, (allowed, reason) in sorted(JUSTIFIED.items()):
        row = next((r for r in rows if r[0] == fn), None)
        if row is None:
            stale.append(f"{fn}: no longer a tagged port ({reason})")
        elif row[2] is not None and row[3] - row[2] < allowed:
            stale.append(
                f"{fn}: allows {allowed} surplus, has "
                f"{max(row[3] - row[2], 0)} ({reason})"
            )
    for line in stale:
        print(f"  STALE JUSTIFIED: {line}")

    if not args.check:
        return 0

    rc = 0
    if debt > SURPLUS_BASELINE:
        print(
            f"\nromargs: debt rose to {debt}, baseline {SURPLUS_BASELINE}. A "
            f"port takes parameters its ROM entry does not read. Match the "
            f"ROM's signature and reach the data as the global it is, or "
            f"justify the parameter in JUSTIFIED with the reading that "
            f"settles it.",
            file=sys.stderr,
        )
        rc = 1
    elif debt < SURPLUS_BASELINE:
        print(
            f"\nromargs: debt fell to {debt}. Lower SURPLUS_BASELINE to "
            f"{debt} in tools/romargs.py, in the commit that earned it.",
            file=sys.stderr,
        )
        rc = 1
    if stale:
        print(
            "\nromargs: a JUSTIFIED entry no longer earns its place; delete it.",
            file=sys.stderr,
        )
        rc = 1
    return rc


if __name__ == "__main__":
    sys.exit(main())
