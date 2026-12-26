#!/usr/bin/env python3
"""The ROM-call frontier: what our substituted code still calls, and what
to convert once that is empty.

THE FRONTIER IS DERIVED, NOT MAINTAINED. src/romcall.h declares one
`sis_rom_<addr>` wrapper per ROM routine our C still enters, and that
list is written by hand. It can drift in both directions: a routine that
stops being called keeps its declaration (sis_rom_1cc62 outlived its last
caller and was deleted by hand, noticed by nothing), and a newly
substituted routine whose own callees are unported needs declarations
nobody is reminded to add.

Both are mechanical. The substituted set is build/redirects.txt and the
call graph is in the ROM, so:

    frontier = union of callees(r) for r in redirects  minus redirects

`--check` compares that against romcall.h and fails on either
disagreement. NAME THE EDIT THAT MAKES IT FAIL: delete a sis_rom_*
declaration whose routine is still called, add one for a routine nothing
calls, or substitute a routine without declaring the callees it inherits.

WHERE THE GRAPH COMES FROM. tools/callsites.py already walks the whole
cartridge image recording every JSR/JMP abs.l, every `movea.l #addr,An`
and every bsr against the inventory, WITH the address of each site. The
only thing between that and a forward call graph is asking which routine
contains a site, which is an interval lookup over the sorted entries. So
nothing is disassembled here that was not already being disassembled.

A SITE IS CHARGED TO THE NEAREST ENTRY AT OR BELOW IT, which is exact
only where the inventory names every routine. It does not: Ghidra makes a
function where something references one, so code nothing references is
not in the list and its calls land on whichever named routine precedes
it. $19E42 inherited three that way, $142, $1A236 and $28C7E, all of them
from an unreferenced routine at $19FF4 that begins after a word table
sitting between the two. tools/rom_functions.txt carries a hand-added
entry for $19FF4 for exactly that reason, and a gap of the same shape
elsewhere will read as a substituted routine calling something it does
not: check the disassembly before declaring the call.

WHAT THE GRAPH CANNOT SEE, and it matters for the ranking rather than
the check: a routine reached only through a register. `movea.l #FUN,An`
followed by a `jsr (An)` elsewhere is a call this walk cannot attribute,
so those references are collected and reported separately rather than
counted as edges. Twelve routines in this ROM are reached that way.

ONCE THE FRONTIER IS EMPTY the substituted set is closed under calls and
there is no "called out in our source" signal left. The move then is UP
the call graph, and `--callers` ranks that by BOUNDARY REDUCTION:

    net = |callees(X) & owned| - |callees(X) - owned|

Converting X turns the first group into ordinary C calls and the second
into new sis_rom_* entries. A routine with three owned callees and no
unowned ones closes three boundaries for free; one with one owned and
nine unowned expands the frontier by eight. The metric is sharply
discriminating in this ROM: a handful of candidates at +1, then a cliff.

Reachability is NOT answered here and is still the thing that bites:
`make candidates MAME_ROMS=...` and `make census` own that question.
"""

import argparse
import bisect
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import callsites  # noqa: E402
from romtools import SRC, substituted  # noqa: E402

ROMCALL = os.path.join(SRC, "romcall.h")

# Both spellings in romcall.h: the static inline definitions under
# __m68k__ and the bare declarations under #else. A set dedupes them.
#
# THREE DIGITS, NOT FOUR. The bound was 4 while every declaration named a
# cartridge routine, and the thunk table at $100-$3FF needs three:
# sis_rom_23c was declared, spelled as the ROM spells $23C, and the check
# reported it missing while looking straight at it. A declaration this
# cannot see reads as a routine calling something undeclared, which is
# the one failure mode of this gate that cannot be fixed from romcall.h.
ROMCALL_RE = re.compile(r"sis_rom_([0-9a-f]{3,6})\s*\(")


def declared():
    """The sis_rom_* wrappers src/romcall.h declares."""
    with open(ROMCALL, encoding="utf-8") as handle:
        text = handle.read()
    return {int(m.group(1), 16) for m in ROMCALL_RE.finditer(text)}


BIOSABI = os.path.join(SRC, "biosabi.h")
BIOS_THUNK_RE = re.compile(r"#define\s+BIOS_THUNK_[0-9A-Fa-f]+\s+0x([0-9A-Fa-f]+)u")

# BIOS SERVICES THE SEAM MODELS RATHER THAN CALLS, so no thunk constant
# names them: the port writes what the routine would have written, and
# src/bios.h says per service which treatment it gets and why.
#
# DERIVED WHERE IT CAN BE. The thunks the seam CALLS come out of
# biosabi.h, so adding a BIOS call cannot quietly widen this exemption -
# it has to add the constant that reaches it. Only the modeled ones are
# listed by hand, because a routine nobody calls has no constant to read.
BIOS_MODELED = {
    0x13C: "$255A, the three descriptor bytes, modeled by bios_desc",
}


def bios_seam():
    """Thunk addresses accounted for by src/bios.h, not src/romcall.h.

    THE SECOND SEAM, AND THE GATE DID NOT KNOW ABOUT IT. A port that
    reaches the BIOS reaches it through bios_perform or through a C
    model of the service, never through a sis_rom_* wrapper, so the
    declaration this check asks for does not exist and should not: a
    `sis_rom_142` would be a direct JSR into the blitter, past the
    witness record every host vector reads.

    $28E3C AND $28F62 ARE THE FIRST PORTS TO HIT IT. $28232 stages blits
    too, but Atari's own $28232 reaches them through $2A24, so the ROM's
    call graph never put a thunk on its frontier.

    NOT A BLANKET PASS FOR $100-$3FF. $23C is in that range and is
    declared in romcall.h, where it belongs: our C calls it as a plain
    routine. What is exempt is the specific thunks the BIOS seam
    accounts for, and the count is printed so the exemption is visible.
    """
    with open(BIOSABI, encoding="utf-8") as handle:
        text = handle.read()
    called = {int(m.group(1), 16) for m in BIOS_THUNK_RE.finditer(text)}
    return called | set(BIOS_MODELED)


def call_graph(inventory=None):
    """(callees, callers, indirect) over the cartridge image.

    callees[a] and callers[a] hold DIRECT edges only: JSR/JMP abs.l and
    bsr, which are calls at a known site. indirect[a] holds the routines
    that take a's address into a register, which may or may not call it.

    A self-edge is dropped: recursion is not a boundary.
    """
    if inventory is None:
        inventory = callsites.load_inventory()
    image = callsites.load_image()
    sites, movea, bsr = callsites.scan(image, inventory)
    entries = sorted(inventory)

    def containing(addr):
        i = bisect.bisect_right(entries, addr) - 1
        return entries[i] if i >= 0 else None

    callees, callers, indirect = {}, {}, {}
    for refs, table in ((sites, callees), (bsr, callees), (movea, indirect)):
        for target, found in refs.items():
            for site, _kind in found:
                src = containing(site)
                if src is None or src == target:
                    continue
                table.setdefault(src, set()).add(target)
                if table is callees:
                    callers.setdefault(target, set()).add(src)
    return callees, callers, indirect


def frontier_of(owned, callees):
    """Routines the substituted set calls that are not substituted."""
    out = set()
    for a in owned:
        out |= {c for c in callees.get(a, ()) if c not in owned}
    return out


def report_frontier(inventory, owned, callees, indirect):
    print(f"{len(inventory)} entries in the inventory, {len(owned)} substituted\n")
    for a in sorted(owned):
        out = sorted(callees.get(a, ()))
        shown = (
            ", ".join(f"${c:X}{'*' if c in owned else ''}" for c in out) or "(nothing)"
        )
        print(f"  ${a:05X} {inventory[a]:<22} calls {shown}")
    print("\n  * already substituted, so the call is ours and not a boundary\n")

    front = frontier_of(owned, callees)
    seam = bios_seam() & front
    print(f"FRONTIER, {len(front)} routine(s) our C still enters:")
    for a in sorted(front):
        who = sorted(c for c in owned if a in callees.get(c, ()))
        print(
            f"  ${a:05X} {inventory[a]:<22} called by "
            + ", ".join(f"${c:X}" for c in who)
            + ("  [BIOS]" if a in seam else "")
        )
    if seam:
        # NOT WORK TO PICK UP, which is the whole reason for the marker:
        # the BIOS is the motherboard's and stays Atari's. src/bios.h
        # accounts for these, by calling them through bios_perform or by
        # modeling the service in C, and --check passes them for that.
        print(
            "\n  [BIOS] reached through src/bios.h rather than a "
            "sis_rom_* wrapper, and\n  not a routine to rewrite: the "
            "motherboard owns $000000-$007FFF."
        )
    if not front:
        print("  (none: the substituted set is closed under calls)")

    extra = set()
    for a in owned:
        extra |= {c for c in indirect.get(a, ()) if c not in owned}
    if extra:
        print(
            f"\n  ADVISORY, {len(extra)} routine(s) a substituted routine takes "
            "the ADDRESS of.\n  Whether the call happens is not visible to this "
            "walk, so they are not\n  counted above and --check ignores them:"
        )
        for a in sorted(extra):
            print(f"    ${a:05X} {inventory[a]}")


def rank_callers(inventory, owned, callees, callers, limit):
    """Unowned callers of the owned set, by boundary reduction."""
    reach = set()
    for a in owned:
        reach |= callers.get(a, set())
    rows = []
    for a in sorted(reach - owned):
        out = callees.get(a, set())
        closes = len(out & owned)
        adds = len(out - owned)
        rows.append((closes - adds, closes, adds, a))
    rows.sort(key=lambda r: (-r[0], -r[1], r[3]))

    print(f"\nCALLERS OF THE OWNED SET, {len(rows)} of them, by boundary reduction:")
    print("  net = boundaries closed less new sis_rom_* entries created\n")
    for net, closes, adds, a in rows[:limit]:
        print(
            f"  ${a:05X} {inventory[a]:<22} closes {closes}  adds {adds}  net {net:+d}"
        )
    if len(rows) > limit:
        print(f"  ... {len(rows) - limit} more")
    print("\n  Patchability and reachability are NOT checked here: run")
    print("  `python3 tools/callsites.py <addr>` and `make candidates`.")


def check(inventory, owned, callees, indirect):
    """Fail if romcall.h and the ROM disagree about the frontier.

    AN ADDRESS A SUBSTITUTED ROUTINE TAKES IS NOT A STALE DECLARATION.
    $18CD2 reaches $13A98 through `movea.l #$13A98,A3` and four
    `jsr (A3)`, which the direct-call walk cannot see at all, so the
    declaration it needs looked like a leftover. Counting those targets
    as accounted for is what lets a routine that calls through a
    register be substituted without the gate objecting.

    THE CHECK STILL FAILS ON A REAL LEFTOVER. A declaration whose
    address is neither called directly nor taken anywhere is still
    reported: delete the `movea.l` from the port's reach and this comes
    back. What it stops doing is reporting a declaration the ROM's own
    instruction asks for.
    """
    front = frontier_of(owned, callees)
    reached = set()
    for a in owned:
        reached |= indirect.get(a, set())
    have = declared()
    seam = bios_seam() & front
    errors = []
    for a in sorted(front - have - seam):
        who = sorted(c for c in owned if a in callees.get(c, ()))
        errors.append(
            f"${a:05X} {inventory.get(a, '?')} is called by "
            + ", ".join(f"${c:X}" for c in who)
            + " but src/romcall.h declares no sis_rom_"
            + f"{a:x}"
        )
    for a in sorted(have - front - reached):
        errors.append(
            f"src/romcall.h declares sis_rom_{a:x} but no substituted "
            f"routine calls ${a:05X}; the declaration is stale"
        )
    for line in errors:
        print(f"frontier: {line}")
    if errors:
        print(
            f"frontier: {len(errors)} disagreement(s) between the ROM's call "
            "graph and src/romcall.h"
        )
        return 1
    taken = sorted((have & reached) - front)
    print(
        f"frontier ok: {len(front)} routine(s) on the boundary, each declared "
        "in src/romcall.h and no declaration stale"
        + (
            f"; {len(seam)} of them a BIOS thunk src/bios.h accounts for "
            "instead (" + ", ".join(f"${a:05X}" for a in sorted(seam)) + ")"
            if seam
            else ""
        )
        + (
            f"; {len(taken)} more declared for an address a port TAKES rather "
            "than calls directly (" + ", ".join(f"${a:05X}" for a in taken) + ")"
            if taken
            else ""
        )
    )
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if src/romcall.h and the ROM's call graph disagree",
    )
    parser.add_argument(
        "--callers",
        action="store_true",
        help="also rank unowned callers of the owned set by boundary reduction",
    )
    parser.add_argument(
        "--limit", type=int, default=15, help="how many callers to print (default 15)"
    )
    args = parser.parse_args()

    inventory = callsites.load_inventory()
    owned = substituted()
    callees, callers, indirect = call_graph(inventory)

    if args.check:
        return check(inventory, owned, callees, indirect)

    report_frontier(inventory, owned, callees, indirect)
    if args.callers:
        rank_callers(inventory, owned, callees, callers, args.limit)
    return 0


if __name__ == "__main__":
    sys.exit(main())
