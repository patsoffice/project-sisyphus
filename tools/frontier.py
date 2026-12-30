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


# WHERE THE CARTRIDGE STARTS. Below this the motherboard's ROM, which
# this project does not re-port; the frontier lists those entries apart
# from the work for that reason.
MOTHERBOARD_TOP = 0x8000
# The cartridge image starts here; everything below is the motherboard.
# MOTHERBOARD_TOP above partitions the CURRENT inventory identically,
# since it holds nothing in $8000-$FFFF, but the cartridge base is the
# boundary that stays right if a BIOS routine ever turns up in that gap.
CARTRIDGE_BASE = 0x10000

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
# CARTRIDGE ROUTINES OUR C REIMPLEMENTS WITHOUT A THUNK, which is not
# the same exemption as BIOS_MODELED below and needs its own list: these
# are cartridge addresses, so bios_seam() cannot reach them and the BIOS
# comment's reasoning does not apply.
#
# A ROUTINE BELONGS HERE ONLY WHEN NO SHIM CAN EXIST. $2822E is four
# bytes where an entry JMP is six, so substitute.py cannot patch it; and
# it does not have to, because every one of its callers is substituted,
# so Atari's own `jsr`s to it never execute. The ROM's call graph still
# shows those `jsr`s - that is what put it on the frontier - but the
# patched image cannot reach them.
#
# THIS IS NOT A PLACE TO PARK A ROUTINE THAT IS MERELY AWKWARD. The test
# is that a shim is IMPOSSIBLE, not that one is inconvenient: anything
# six bytes or larger takes an entry patch and belongs in romcall.h
# until it is ported properly.
CART_MODELED = {
    0x2822E: "the deadman's hang, ported as sis_deadman in src/sysctl.c",
}

BIOS_MODELED = {
    0x13C: "$255A, the three descriptor bytes, modeled by bios_desc",
    0x178: "$4D68, the event-ring pop, modeled by bios_popev",
    # The three credit services, which src/bios.h modeled on both
    # targets and nothing called until $10504's port arrived. They are
    # listed by hand for the reason the comment above gives: a service
    # with no caller has no BIOS_THUNK_ constant to be derived from.
    0x1BA: "$43D6, the play-time accounting, modeled by bios_account",
    0x230: "$4008, spending a continue's credits, modeled by bios_spend",
    0x236: "$3F3E, the credit count and free play, modeled by bios_classify",
    # The two video-addressing services, modeled since src/bios.h was
    # written and likewise called by nothing until $283C2's port arrived.
    # bios.h gives the reason they are modeled rather than staged: each
    # one is an address computation and a store, with no BIOS logic
    # behind it, so a port can reproduce the address and a differential
    # can compare the words written.
    0x218: "$3784, the video word store, modeled by bios_vpoke",
    0x224: "$37E4, the video word address, modeled by bios_vaddr",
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
    # THE DENOMINATOR IS THE CARTRIDGE, NOT THE INVENTORY. Ghidra's list
    # carries the motherboard BIOS too, and those are not work: this
    # printed "341 entries, 93 substituted" for months, dividing by 119
    # routines nobody will ever substitute. The cartridge is what the
    # port owes, so that is the ratio. Same correction as the frontier
    # report below, which used to count BIOS entries as boundary work.
    cart = {a for a in inventory if a >= CARTRIDGE_BASE}
    bios = len(inventory) - len(cart)
    print(
        f"{len(cart)} cartridge routines, {len(owned)} substituted; "
        f"{bios} motherboard BIOS routines are not work\n"
    )
    for a in sorted(owned):
        out = sorted(callees.get(a, ()))
        shown = (
            ", ".join(f"${c:X}{'*' if c in owned else ''}" for c in out) or "(nothing)"
        )
        print(f"  ${a:05X} {inventory[a]:<22} calls {shown}")
    print("\n  * already substituted, so the call is ours and not a boundary\n")

    front = frontier_of(owned, callees)
    seam = bios_seam() & front

    # THE MOTHERBOARD'S ENTRIES ARE NOT WORK AND ARE NOT COUNTED AS WORK.
    # $000000-$007FFF is the motherboard's ROM, which this project does
    # not re-port: those routines stay Atari's however our C reaches
    # them. Counting them in the headline said "5 routines our C still
    # enters" when four of the five could never be anything else, which
    # is the number somebody reads to decide what is left to do.
    #
    # THEY ARE STILL LISTED, because they are real edges and a NEW one
    # appearing is worth seeing: a motherboard call our C did not make
    # before is a change in the seam, not a routine to write.
    #
    # THE SPLIT IS BY ADDRESS AND NOT BY THE BIOS SEAM, which is why
    # $0023C lands below: it is motherboard code reached through a
    # sis_rom_* wrapper rather than through src/bios.h, so the seam does
    # not know it and the address does.
    #
    # THIS GROUPING ADDS NO CHECK AND SHOULD NOT. What would make it
    # unsafe is a motherboard call accounted for by neither src/bios.h
    # nor a sis_rom_* wrapper, listed here as permanent while nothing in
    # the tree says how it is reached; check() already reports exactly
    # that, for every frontier address and not just these. A second
    # check here would restate it from the same two sets.
    #
    # TWO EARLIER ATTEMPTS AT ONE ARE WORTH THE WARNING. A partition
    # check could not fail, `cart` being `front` minus `board` and
    # `board` built from `front`, so the two always summed to it; the
    # accounting check that replaced it duplicated check()'s and called
    # a `fail` this module does not define, so it would have crashed
    # rather than reported had it ever been reached. Both looked like
    # diligence and neither was.
    board = {a for a in front if a < MOTHERBOARD_TOP}
    cart = front - board

    print(f"FRONTIER, {len(cart)} cartridge routine(s) our C still enters:")
    for a in sorted(cart):
        who = sorted(c for c in owned if a in callees.get(c, ()))
        print(
            f"  ${a:05X} {inventory[a]:<22} called by "
            + ", ".join(f"${c:X}" for c in who)
        )
    if not cart:
        print("  (none: the substituted set is closed under cartridge calls)")

    if board:
        print(
            f"\nAND {len(board)} MOTHERBOARD ENTRY(S), which are not work: "
            "the motherboard owns\n$000000-$007FFF and this project does not "
            "re-port it."
        )
        for a in sorted(board):
            who = sorted(c for c in owned if a in callees.get(c, ()))
            print(
                f"  ${a:05X} {inventory[a]:<22} called by "
                + ", ".join(f"${c:X}" for c in who)
                + ("  [BIOS]" if a in seam else "  [sis_rom_*]")
            )
        print(
            "\n  [BIOS] accounted for by src/bios.h, through bios_perform "
            "or a modeled\n  service. [sis_rom_*] called through a wrapper "
            "in src/romcall.h. Both are\n  permanent, and --check passes "
            "them for being accounted for either way."
        )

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
    unowned = reach - owned
    # THE MOTHERBOARD IS NOT A CANDIDATE, the same correction
    # report_frontier above already carries. Ghidra's call graph shows
    # BIOS routines calling into the owned set, and re-porting one is
    # not work this project does, so ranking it by boundaries closed
    # invites porting something that was never ours: $05E00 was offered
    # as the single best candidate, closing 7, while the real count of
    # cartridge callers was zero. Listed below rather than dropped, so
    # a BIOS caller appearing is still visible.
    bios = sorted(a for a in unowned if a < CARTRIDGE_BASE)
    rows = []
    for a in sorted(a for a in unowned if a >= CARTRIDGE_BASE):
        out = callees.get(a, set())
        closes = len(out & owned)
        adds = len(out - owned)
        rows.append((closes - adds, closes, adds, a))
    rows.sort(key=lambda r: (-r[0], -r[1], r[3]))

    print(
        f"\nCALLERS OF THE OWNED SET, {len(rows)} cartridge routine(s), "
        f"by boundary reduction:"
    )
    print("  net = boundaries closed less new sis_rom_* entries created\n")
    for net, closes, adds, a in rows[:limit]:
        print(
            f"  ${a:05X} {inventory[a]:<22} closes {closes}  adds {adds}  net {net:+d}"
        )
    if not rows:
        print("  (none: every cartridge caller of the owned set is ours)")
    if len(rows) > limit:
        print(f"  ... {len(rows) - limit} more")
    if bios:
        shown = ", ".join(f"${a:05X}" for a in bios)
        print(
            f"\n  {len(bios)} motherboard caller(s) are NOT work and are "
            f"not ranked: {shown}"
        )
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
    modeled = set(CART_MODELED) & front
    errors = []
    for a in sorted(front - have - seam - modeled):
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
            f"; {len(modeled)} of them a cartridge routine our C reimplements "
            "with no shim possible ("
            + ", ".join(f"${a:05X}" for a in sorted(modeled))
            + ")"
            if modeled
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
