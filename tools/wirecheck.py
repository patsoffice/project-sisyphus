#!/usr/bin/env python3
"""Cross-check board wiring addresses against the ROM's own literals.

A wiring context in src/board.c and src/board_rsp.c is a list of board
addresses transcribed from the ROM BY HAND, and nothing checks them. A
wrong address that lands on harmless RAM produces no fault, no watchdog
reset and a correct pending count, so "the gates are green" has almost
no power over this class of error. Most wired routines are also gated
off in the states the board dispatches, so their closures never execute
at all: $19BAA takes its early return and not one of its ~49 fields is
read.

THE CHECK THAT HAS POWER IS STATIC. Every address a context declares
should appear as a literal in the instruction stream of the ROM routine
that context serves, or in one of its callees. This walks the routine
closure and reports the addresses that do not.

WHAT IT CANNOT CATCH, so that a green run is not over-read: a field
bound to the wrong struct member when both addresses are real and both
appear in the routine. That residue needs a dynamic A/B run, which the
issue describes and this does not attempt.

Usage:
    python3 tools/wirecheck.py                  # the summary
    python3 tools/wirecheck.py --check          # exit non-zero on a finding
    python3 tools/wirecheck.py --context board_wave
    python3 tools/wirecheck.py --verbose        # every field, every tier
    python3 tools/wirecheck.py --json PATH

THREE TIERS, BECAUSE "REFERENCED" IS NOT ONE QUESTION.

  LITERAL      an instruction in the closure names the address. The
               strongest answer and the common case: 445 of 456.
  DISPLACED    it does not, but `addr - d` is named for a small d, so
               the ROM reaches the cell as `(d,An)` off a base it does
               load.
  RUN-BASE     the other direction: `addr + d` is named, so the field
               is the base of a run whose members the ROM addresses.
               $11654 names $400392 and never $400390, which
               board.c declares as that run's base deliberately.
  OURS         an address WE invented, which no instruction will ever
               name. Adjudicated in OURS_NOT_ATARIS with a reason.
  ABSENT       nothing within the window. --check exits non-zero here.
  DECLINED     not an address at all: a pointer field left NULL, which
               is a branch the port does not take. Carried with the
               DISTANCE from the nearest substituted routine, because
               that is what decides whether it matters.

AND A DECLINED FIELD IS THE ONE FINDING NO VECTOR CAN DUPLICATE. The
routine does what it says, and what it says is to skip, so every
differential and every A/B row passes while the game plays
differently. $14966 was substituted and reverted on 2026-12-17 for
exactly this: sis_foestep's `.d` is NULL in every wiring in the tree,
which declines the $25E7C velocity fold mode 2 runs, and $14E92's
catch scan copies the marble's own velocity into a foe and sets mode 2
- so colliding with a Marble Muncher sent it flying. Six unit
differentials and all nineteen of diff_14966 passed throughout. The
gate that caught it was Patrick playing the game.

THE DISTANCE IS THE WHOLE DESIGN, and a boolean was tried first and
measured useless: the union closure at the default depth reaches 335
of the ROM's 340 routines, so "reachable" was true of all eleven
declines in the tree and distinguished none of them. The address check
WANTS that saturation - a wider closure only makes ABSENT more
conservative, which is why `callees` is pattern-scanned and
over-inclusive - and liveness wants the opposite, since the same
over-inclusion invents paths. One tool, two questions, opposite
depths; --check fails only within LIVE_DEPTH_FAIL hops, where the call
graph is still worth trusting. Teeth-tested by putting $14966 back
into redirects.txt: `.d` goes from 8 hops to 1 and --check fails.

AND A NEAR MISS IS NOT A CLEARANCE, which is the distinction that took
a teeth test to get right. The slip this exists to catch - $401480
declared where the ROM references $401482 - is structurally identical
to a legitimate run base read at +2, and nothing in the instruction
stream separates them. So DISPLACED and RUN-BASE are REVIEW items
carrying the displacement that would explain them, not passes;
--strict fails on them too, and is the goal state once the seven on
the current tree are adjudicated one way or the other.

IT DECODES, AND THE FIRST VERSION DID NOT. This was written to ask
whether four particular bytes occur inside a routine's extent, on the
argument that containment cannot drift the way a variable-length
disassembly can, and that it would err only by over-counting
references. The teeth test killed that: across a 333-routine closure
the needle straddles instruction boundaries and immediate operands
often enough that $024AAA, an address this ROM never names, read as
referenced - and so did $0243F6 planted over a correct $0242F6. A
check that clears a deliberately wrong address is not a check, however
conservative its intent, and "under-reports" turned out to mean
"reports nothing reliably".

So the reference set is now the operands objdump actually decodes, one
pass per routine, cached. The decode is the remaining risk: an
embedded jump table desynchronizes the sweep and the operands after it
are fiction. That is confined to routines carrying inline data rather
than being a property of every lookup, and each sweep starts at a
known-good entry.

THE IMAGE IS BASE ZERO AND THE CARTRIDGE IS A WINDOW IN IT.
atari-assets/marble_program.bin is a dump of the whole space, so
$160AE is at file offset $160AE; the 128K cartridge is the window at
$10000. Indexing it as though the FILE started at $10000 reads
$060AE for $160AE - six bytes of a different routine - which is why
this slices the window explicitly, as substitute.py and callsites.py
both do.
"""

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import types

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM_IMAGE = os.path.join(REPO, "atari-assets", "marble_program.bin")
ROM_FUNCTIONS = os.path.join(REPO, "tools", "rom_functions.txt")
MEMMAP_H = os.path.join(REPO, "build", "memmap.h")
REDIRECTS = os.path.join(REPO, "build", "redirects.txt")
# EVERY FILE THAT HOLDS A WIRED CONTEXT, and the list grows when one
# moves. Pulling the 49-field respawn out of board_rsp.c into its own
# translation unit - so both images could share one object instead of
# writing the addresses twice - took 97 addresses out of this tool's
# view and the proven count fell from 430 to 333 without a single
# finding to show for it. A refactor that silently narrows the check is
# worse than the duplication it removed, so a new board TU belongs here
# in the same commit that creates it.
BOARD_SRCS = [
    os.path.join(REPO, "src", "board.c"),
    os.path.join(REPO, "src", "board_rsp.c"),
    os.path.join(REPO, "src", "boardsight.c"),
    os.path.join(REPO, "src", "boardrespawn.c"),
]

# HEADERS THAT DEFINE WIRING ADDRESSES WITHOUT HOLDING A CONTEXT.
# Separate from BOARD_SRCS because that list is also walked for context
# objects, and a header has none. machine.h carries the slapstic window
# and table and tile.h the two tile-data addresses, both deliberately
# outside the map - tile.h says why: $800E4 is inside the $80000 access
# window, which the map's cell kinds do not describe. Without these the
# define table cannot resolve SIS_SLAP_WINDOW or SIS_TILE_PENS_ADDR,
# eval_int returns None, and the field is SKIPPED rather than checked:
# spelling those nine initializers with the names they already had cost
# one proven field until this list existed.
DEFINE_SRCS = [
    os.path.join(REPO, "src", "machine.h"),
    os.path.join(REPO, "src", "tile.h"),
]

CART_BASE = 0x10000
CART_SIZE = 0x20000

# WHICH VALUES ARE ADDRESSES AT ALL. A context carries strides, counts
# and flags beside its addresses - B_SLOTSTRIDE is $E2, $11AC2's word
# copy is $42 long - and asking the ROM to reference those as literals
# is meaningless. A value is treated as an address only inside these
# windows; everything else is reported as a scalar and not checked.
#
# The floor at $400 is the one judgment call here. BIOS entries do go
# below it ($466 is one), so a context declaring a BIOS address that
# low would be read as a scalar and skipped. No context does today, and
# the alternative - checking $42 against an instruction stream - costs
# a false finding on every context that carries a count.
ADDR_WINDOWS = ((0x400, 0x30000), (0x400000, 0x410000))

# How far a declared address may sit from a referenced one before
# "reached by displacement" stops being a plausible explanation. The
# 68000's (d16,An) reaches +$7FFF, but a wiring context's folded runs
# are small: the $400390 run spans $1C and the widest in src/ is under
# $20. A wide bound turns every RAM address into "displaced off
# something", which is an explanation for everything and therefore
# none.
#
# AND A NEAR MISS IS NOT A CLEARANCE. The slip this tool exists to
# catch - $401480 declared where the ROM references $401482 - is
# structurally IDENTICAL to a legitimate run base read at +2. Nothing
# in the instruction stream can tell them apart, so neither direction
# is treated as proof: only an exact literal clears a field, and
# everything within the window is a REVIEW item carrying the
# displacement that would explain it. Treating displacement as a pass
# made this report 0 absent on a tree where 18 fields are unproven.
MAX_DISP = 0x20

# Call opcodes, as callsites.py spells them.
JSR_ABS_L = 0x4EB9
JMP_ABS_L = 0x4EF9
BSR_W = 0x6100
BSR_L = 0x61FF
# `movea.l #FUN,An`, which reaches a routine without naming it at a
# call. $11654 loads $28DB8 into A3 and then calls `jsr (A3)` three
# times, so a walk that follows only JSR/JMP/BSR stops at $11654 and
# reports every cell its callee touches as missing - which is how
# `.tick` first read as a finding. callsites.py exists because the same
# shape defeated call-site patching on $158AC.
MOVEA_IMM = {0x207C + 0x200 * n for n in range(8)}

# Contexts whose ROM entry cannot be derived from the struct name or
# the comment above them. A context MUST resolve to a routine or this
# fails: a context silently skipped is a context nothing checks, which
# is the state this tool exists to end.
#
# `None` means "deliberately not bound to one routine", with the reason
# required. Those are reported and excluded from the finding count.
ENTRY_OVERRIDE = {
    # Pure data tables shared by several routines rather than wiring
    # for one: every reader is somewhere else, so there is no single
    # instruction stream to check them against.
    "board_btables": None,
    "board_ext": None,
    # The sight tables, bound rather than excused. They became their
    # own object so two images could share them, which left them
    # without a context to be checked inside - and `None` here would
    # have quietly dropped twenty addresses. $264AA is the kind-3
    # scan that reads them; the binding is not asserted but TESTED,
    # since a wrong one answers ABSENT on every field and a right one
    # answers LITERAL.
    # $19BAA and not $19E42 or $264AA, both of which also read these
    # tables: a pure refactor must not change the verdict, and the
    # sight's fields were checked inside board_19baa before they became
    # their own object. The narrower bindings answer ABSENT on $1EABF
    # and $1ED36 where the wider one does not, which is a fact about
    # closure reach rather than about the addresses.
    "sis_board_sight": 0x19BAA,
    "board_build": None,
    "board_level": None,
    # $1493C's foe walk. src/board.c states the binding at its own
    # `.foe` field and board_rsp.c heads the block "$1493C's foe walk",
    # so this records a binding the source already made rather than
    # choosing one. Reached as a FIELD of struct sis_10fce, which is
    # why nothing takes a struct sis_foetick and callmap could not
    # place it.
    "board_foetick": 0x1493C,
    # The $19BAA ground context, bound for sis_board_sight's reason and
    # by its own argument: board_rsp.c held all 49 of these fields
    # inside board_19baa until they became their own object so two
    # images could share them, and a pure refactor must not change the
    # verdict. `None` here would drop 49 addresses quietly, which is
    # the larger of the two counts this table was written to prevent.
    "sis_board_respawn": 0x19BAA,
}


# ADDRESSES THAT ARE OURS, NOT ATARI'S, so no instruction stream will
# ever name them and ABSENT is the correct answer rather than a finding.
# A reason is required: this list is where a real transcription bug
# would hide if entries could be added without one.
OURS_NOT_ATARIS = {
    0x401C48: "our stand-in sound latch - src/board.c says so at B_SND_LATCH "
    "and tools/memmap.py owns the address; the ROM hands its id to "
    "a sound driver instead",
}


# ADDRESSES THE ROM COMPUTES RATHER THAN NAMES, as base plus an offset
# an instruction applies at runtime. The port stores the RESOLVED
# pointer because it indexes from it, so no operand will ever carry the
# exact value - but the BASE is Atari's and must still be proven, which
# is what separates this from an excuse. Each entry names the base, the
# instruction that applies the offset, and the port's reader.
#
# A reason is required for OURS_NOT_ATARIS's reason: this is the other
# place a transcription bug would hide. And unlike the displacement
# tiers, an entry here is only honoured when the base comes back
# referenced - a wrong base falls straight through to ABSENT.
DERIVED_FROM = {
    0x1EABF: (
        0x1EABA,
        "$1EABA plus the 5 that $26692's `addq.l #5,(-0x10,A6)` adds - "
        "a BYTE branch table, so the offset is odd by design; phys.c "
        "reads it as the row table at t->eabf",
    ),
    0x1ED36: (
        0x1ED0A,
        "$1ED0A plus the $2C that $1785A folds onto it, which $1CB50 "
        "reaches the same way; phys.c indexes t->ed36 + s3 and "
        "t->hed36 + s3, so the port needs the resolved base",
    ),
    # Three words of the four direction groups at $401C28. $1C68C
    # through $1C69E name every group base as its own flat literal, so
    # each of these hangs off a base the ROM states; only the word
    # within the group is a displacement. $401C38 is NOT here: it is a
    # group base itself and proves as a literal.
    0x401C2C: (
        0x401C28,
        "group 0's +$4. $1C68C names the base into A1 and $1C6BE reads "
        "`(0x4,A1)`; boardrespawn.c wires it as .c2c and $1CC62 uses it "
        "as one of the four corners it interpolates",
    ),
    0x401C36: (
        0x401C30,
        "group 1's +$6. $1C692 names $401C30 into A2 as a literal, and "
        "$1CC7E reaches the same base a second way as `lea (0x8,A1)`; "
        "boardrespawn.c wires it as .c36",
    ),
    0x401C42: (
        0x401C40,
        "group 3's +$2. $1C69E names $401C40 into A0 as a literal and "
        "$1CCB4 reads `(0x2,A2)` off the same base - which is the "
        "displacement this tool reported, correctly; boardrespawn.c "
        "wires it as .c42 and $1CC62 returns its word as the whole part "
        "of the interpolated height",
    ),
    0x24B4C: (
        0x24B3A,
        "$24B3A, which $1CAF4 states as `lea (0x24b3a).l,A6`, plus the "
        "$12 that $1CB00's `lea (0x12,A6),A6` adds on the arm taken "
        "when bit 0 of D4 is set; boardrespawn.c wires the resolved "
        "pointer as .stp1 for that parity arm",
    ),
}


def fail(msg):
    sys.exit(f"wirecheck: {msg}")


def load_image():
    with open(ROM_IMAGE, "rb") as handle:
        img = handle.read()
    if len(img) < CART_BASE + CART_SIZE:
        fail(f"{ROM_IMAGE} is {len(img)} bytes, too small for the cartridge")
    return img


def read_entries():
    """Every routine entry in the inventory, ascending."""
    out = []
    with open(ROM_FUNCTIONS, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if line:
                out.append(int(line.partition(" ")[0], 16))
    if not out:
        fail(f"{ROM_FUNCTIONS} lists no routines")
    return sorted(set(out))


def extent_of(entry, entries):
    """[lo, hi) for a routine, bounded by the next inventory entry."""
    hi = CART_BASE + CART_SIZE
    for addr in entries:
        if addr > entry:
            hi = addr
            break
    return (entry, min(hi, CART_BASE + CART_SIZE))


def parse_defines(paths):
    """`#define NAME <int expr>` across the given headers and sources.

    Two passes, because board.c's B_ macros are defined in terms of the
    memmap's SIS_ ones (`#define B_SND_LATCH SIS_SND_LATCH_ADDR`) and a
    single pass would leave the second unresolved.
    """
    raw = {}
    pat = re.compile(r"^\s*#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)\s+(.+?)\s*$")
    for path in paths:
        if not os.path.exists(path):
            fail(f"{path} is missing; run `make` first so build/memmap.h exists")
        with open(path, encoding="utf-8") as handle:
            for line in handle:
                hit = pat.match(line)
                if hit and "(" not in hit.group(1):
                    raw.setdefault(hit.group(1), hit.group(2))

    out = {}
    for _ in range(3):
        for name, text in raw.items():
            if name in out:
                continue
            val = eval_int(text, out)
            if val is not None:
                out[name] = val
    return out


HEX = re.compile(r"^0[xX][0-9a-fA-F]+[uUlL]*$")
DEC = re.compile(r"^[0-9]+[uUlL]*$")
IDENT = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")


def eval_int(text, defines):
    """A hex/decimal literal, a known macro, or a sum of those.

    Deliberately narrow. Anything with a cast, an address-of or a call
    in it returns None and is classified as a non-address rather than
    guessed at.
    """
    text = text.strip().rstrip("u").rstrip("U")
    text = re.sub(r"/\*.*?\*/", "", text).strip()
    if not text:
        return None
    # A cast to a pointer type, as board.c's `.rng = (uint16_t *)B_RNG`.
    cast = re.match(r"^\(\s*[A-Za-z_][A-Za-z0-9_ ]*\*+\s*\)\s*(.+)$", text)
    if cast:
        text = cast.group(1).strip()
    if text.startswith("&") or "(" in text:
        return None

    total = 0
    for part in text.split("+"):
        part = part.strip().rstrip("uU")
        if HEX.match(part):
            total += int(part.rstrip("uUlL"), 16)
        elif DEC.match(part):
            total += int(part.rstrip("uUlL"), 10)
        elif IDENT.match(part):
            if part not in defines:
                return None
            total += defines[part]
        else:
            return None
    return total


def is_address(val):
    return any(lo <= val < hi for lo, hi in ADDR_WINDOWS)


CTX_RE = re.compile(
    r"^(?:static\s+)?const\s+struct\s+(sis_[A-Za-z0-9_]+)\s+"
    r"([A-Za-z0-9_]+)\s*=\s*",
    re.M,
)


def parse_contexts(path, defines):
    """Every `const struct sis_X board_Y = {...}` with its fields."""
    with open(path, encoding="utf-8") as handle:
        text = handle.read()

    out = []
    for hit in CTX_RE.finditer(text):
        struct_name, ctx_name = hit.group(1), hit.group(2)
        brace = text.find("{", hit.end() - 1)
        if brace < 0:
            fail(f"{ctx_name}: no initializer brace")
        body, end = extract_braced(text, brace)
        if body is None:
            fail(f"{ctx_name}: unterminated initializer")
        line = text.count("\n", 0, hit.start()) + 1
        out.append(
            {
                "name": ctx_name,
                "struct": struct_name,
                "file": os.path.relpath(path, REPO),
                "line": line,
                "comment": comment_above(text, hit.start()),
                "fields": parse_fields(body, defines),
            }
        )
        del end
    return out


def extract_braced(text, start):
    """The text inside the braces at `start`, and the index past them."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return (text[start + 1 : i], i + 1)
    return (None, None)


def comment_above(text, start):
    """The block comment immediately above a definition, if any."""
    head = text[:start].rstrip()
    if not head.endswith("*/"):
        return ""
    open_at = head.rfind("/*")
    if open_at < 0:
        return ""
    return head[open_at:]


FIELD_RE = re.compile(r"\.([A-Za-z0-9_]+)\s*=")


def skip_comment(body, i):
    """Past a /* */ or // comment starting at `i`, or one character on."""
    if body[i : i + 2] == "/*":
        close = body.find("*/", i)
        return len(body) if close < 0 else close + 2
    if body[i : i + 2] == "//":
        close = body.find("\n", i)
        return len(body) if close < 0 else close + 1
    return i + 1


def end_of_value(body, i):
    """Where the value token at `i` ends: the next comma at this depth.

    Parentheses and brackets nest, so a cast or a sizeof does not end
    the token early; a `{` does, because that is a nested initializer
    rather than part of this value.
    """
    depth = 0
    j = i
    while j < len(body):
        if body[j] in "([":
            depth += 1
        elif body[j] in ")]":
            depth -= 1
        elif body[j] in ",{" and depth == 0:
            break
        j += 1
    return j


def parse_fields(body, defines, prefix=""):
    """(path, text, value) for every initializer element, nested ones too.

    Designated initializers only at the top of each level; a bare list
    (`{B_G690, B_G692, B_H97E}`) is indexed instead, which is how
    board_isopack and the `.pub` triples are written.
    """
    out = []
    i = 0
    index = 0
    label = None
    while i < len(body):
        ch = body[i]
        # WHITESPACE FIRST, and it is not cosmetic. Without this the
        # value scanner below starts on the newline before `.mem =` and
        # swallows the whole `.field = value` as one token, so every
        # field came out index-numbered with a null value - which reads
        # exactly like a context of unparseable scalars.
        if ch in " \t\r\n":
            i += 1
            continue
        if ch == "/":
            i = skip_comment(body, i)
            continue
        if ch == "{":
            inner, nxt = extract_braced(body, i)
            if inner is None:
                fail("unterminated nested initializer")
            name = label if label else str(index)
            out.extend(parse_fields(inner, defines, f"{prefix}{name}."))
            if label is None:
                index += 1
            label = None
            i = nxt
            continue
        if ch == ".":
            hit = FIELD_RE.match(body, i)
            if hit:
                label = hit.group(1)
                i = hit.end()
                continue
        if ch == ",":
            label = None
            i += 1
            continue
        j = end_of_value(body, i)
        token = body[i:j].strip()
        if token:
            name = label if label else str(index)
            if label is None:
                index += 1
            out.append((f"{prefix}{name}", token, eval_int(token, defines)))
            label = None
        i = j
    return out


ADDR_IN_TEXT = re.compile(r"\$([0-9A-Fa-f]{4,6})")


PARAM_RE = re.compile(
    r"\b([a-z_][A-Za-z0-9_]*)\s*\([^;{]*?\bstruct\s+(sis_[A-Za-z0-9_]+)\s*\*",
    re.S,
)


def find_consumers():
    """{struct type: {function names that take one}} across src/.

    A CONTEXT TYPE IS NOT ONE ROUTINE, which the issue's wording does
    not anticipate and the code settles: `struct sis_boot` is taken by
    both $100E0 and $10146, and `struct sis_foe` by five of the chase
    routines. So a context's addresses are checked against the UNION of
    its readers' closures rather than against one routine, and a cell
    only one reader touches is still accounted for.
    """
    out = {}
    for name in sorted(os.listdir(os.path.join(REPO, "src"))):
        if not name.endswith((".h", ".c")):
            continue
        with open(os.path.join(REPO, "src", name), encoding="utf-8") as handle:
            text = handle.read()
        for hit in PARAM_RE.finditer(text):
            func, struct_name = hit.group(1), hit.group(2)
            if func in ("struct", "const", "sizeof", "return", "if", "while"):
                continue
            out.setdefault(struct_name, set()).add(func)
    return out


def load_callmap():
    """callmap.py's function-to-routine map, reused rather than redone.

    It already answers "which ROM routine does this C function
    reimplement" for the role-named half of the port, with three
    self-checks behind it. Re-deriving that here would be a second
    heuristic to keep in step with the first.
    """
    sys.path.insert(0, os.path.join(REPO, "tools"))
    try:
        import callmap  # noqa: PLC0415
    except ImportError as exc:  # pragma: no cover
        fail(f"cannot import tools/callmap.py: {exc}")
    named = set()
    pairs = callmap.collect(named)
    inventory = callmap.load_inventory()
    mapping, extra, selfnamed = callmap.by_name(pairs, inventory, named)
    mapping, _extra, _stray, _shared = callmap.dedupe(
        mapping, extra, inventory, selfnamed
    )
    return mapping


def resolve_entries(ctx, entries, consumers, funcmap):
    """The routines this context wires, as a set, with how it was found."""
    name = ctx["name"]
    if name in ENTRY_OVERRIDE:
        # A NON-None VALUE BINDS, which the dict's own error message has
        # promised all along - "with None and a reason if it wires no
        # single routine" only means anything if an address means the
        # other thing. It did not: every entry returned the empty set
        # and was excused, so sis_board_sight's twenty addresses would
        # have gone unchecked under a value that looked like a binding.
        addr = ENTRY_OVERRIDE[name]
        if addr is None:
            return ([], "override")
        if addr not in entries:
            fail(
                f"{name}: ENTRY_OVERRIDE names ${addr:05X}, which is "
                f"not an entry in rom_functions.txt"
            )
        return ([addr], "override")

    found = set()
    how = []

    tail = ctx["struct"][len("sis_") :]
    if re.fullmatch(r"[0-9a-f]{4,6}", tail):
        addr = int(tail, 16)
        if addr not in entries:
            fail(
                f"{name}: struct {ctx['struct']} names ${addr:05X}, "
                f"which is not an entry in rom_functions.txt"
            )
        found.add(addr)
        how.append("struct name")

    readers = consumers.get(ctx["struct"], set())
    hits = {funcmap[f] for f in readers if f in funcmap}
    hits = {a for a in hits if a in entries}
    if hits:
        found |= hits
        how.append(f"{len(hits)} reader(s)")

    if not found:
        for hit in ADDR_IN_TEXT.finditer(ctx["comment"]):
            addr = int(hit.group(1), 16)
            if addr in entries:
                found.add(addr)
                how.append("comment")
                break

    if not found:
        return ([], "unresolved")
    return (sorted(found), " + ".join(how))


def closure(entry, entries, img, depth):
    """Extents of the routine and its callees, to a bounded depth."""
    seen = set()
    frontier = [entry]
    out = []
    for _ in range(depth + 1):
        nxt = []
        for addr in frontier:
            if addr in seen or addr not in entries:
                continue
            seen.add(addr)
            lo, hi = extent_of(addr, entries)
            out.append((lo, hi))
            nxt.extend(callees(lo, hi, img, entries))
        frontier = nxt
        if not frontier:
            break
    return out, seen


def read_redirects():
    """The ROM addresses our shims have taken over, from the build.

    Absent file is not an error and must not be: a clean tree has no
    build/ yet, and a wirecheck that refused to run there would be a
    wirecheck nobody runs. It reports "unknown" instead, which reads as
    the question not having been asked rather than as a clean answer.
    """
    if not os.path.exists(REDIRECTS):
        return None
    out = set()
    with open(REDIRECTS, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line or "=" not in line:
                continue
            rom, _shim = line.split("=", 1)
            try:
                out.add(int(rom, 16))
            except ValueError:
                continue
    return out


def live_depths(subs, entries, img, depth):
    """How many calls deep each routine sits below a substituted one.

    THE ENTRY ALONE IS NOT THE QUESTION. $14966 was the substituted
    address; the declined field that broke the game lives in
    board_foestep, whose entry is $15148 and which appears nowhere in
    redirects.txt. $14966 calls it DIRECTLY, so the shim list alone
    would have missed the one bug this was written for.

    BUT A BOOLEAN IS NOT THE ANSWER EITHER, and measuring said so
    before this shipped. The union closure at the default depth of 12
    reaches 335 of 340 routines - 99% - so "reachable" would have been
    true of everything and the check would have fired on all eleven
    declines in the tree without distinguishing them. The address check
    WANTS that saturation: a wider closure only makes an ABSENT finding
    more conservative, and `callees` is pattern-scanned and
    deliberately over-inclusive for exactly that reason. Liveness wants
    the opposite, because the same over-inclusion manufactures paths.
    One tool, two questions, opposite depths.

    So this returns the DISTANCE rather than a verdict: 0 for a
    substituted routine itself, 1 for one a shim calls directly, and so
    on. Near the shim the call graph is worth trusting; far from it the
    number is an artifact of the scan, and the reader can see which
    they have. The measurements: 52 routines at depth 1, 57 at 2, 89 at
    4, 294 at 8.
    """
    if subs is None:
        return None
    seen = {a: 0 for a in subs if a in entries}
    frontier = list(seen)
    level = 0
    while frontier and level < depth:
        level += 1
        nxt = []
        for addr in frontier:
            lo, hi = extent_of(addr, entries)
            for callee in callees(lo, hi, img, entries):
                if callee not in seen:
                    seen[callee] = level
                    nxt.append(callee)
        frontier = nxt
    return seen


def callees(lo, hi, img, entries):
    """Direct calls inside [lo, hi).

    Pattern-scanned rather than decoded, for the docstring's reason. A
    false callee only WIDENS the referenced set, so it can hide a
    finding but never invent one; validating each target against the
    inventory removes most of the noise anyway.
    """
    out = []
    base = lo - CART_BASE
    span = hi - lo
    for i in range(0, max(0, span - 5), 2):
        at = base + i
        word = struct.unpack(">H", img[CART_BASE + at : CART_BASE + at + 2])[0]
        if word in (JSR_ABS_L, JMP_ABS_L) or word in MOVEA_IMM:
            target = struct.unpack(">I", img[CART_BASE + at + 2 : CART_BASE + at + 6])[
                0
            ]
            if target in entries:
                out.append(target)
        elif word == BSR_L:
            rel = struct.unpack(">i", img[CART_BASE + at + 2 : CART_BASE + at + 6])[0]
            target = lo + i + 2 + rel
            if target in entries:
                out.append(target)
        elif (word & 0xFF00) == BSR_W:
            disp = word & 0xFF
            if disp == 0:
                rel = struct.unpack(">h", img[CART_BASE + at + 2 : CART_BASE + at + 4])[
                    0
                ]
                target = lo + i + 2 + rel
            else:
                target = lo + i + 2 + struct.unpack(">b", bytes([disp]))[0]
            if target in entries:
                out.append(target)
    return out


# WIRECHECK_OBJDUMP, NOT `OBJDUMP`, AND THE NAME IS THE POINT. This
# read the ambient `OBJDUMP` first, which this project's nix-shell sets
# to plain `objdump` - the HOST x86 one. It rejects `-m m68k`, quite
# correctly, so the tool disassembled nothing and called every one of
# the 455 wiring addresses missing. The Makefile has its own
# `OBJDUMP = m68k-none-elf-objdump` and may pass it explicitly; what
# must not happen is the environment choosing a disassembler for a
# different architecture behind the tool's back.
OBJDUMP = os.environ.get("WIRECHECK_OBJDUMP", "m68k-none-elf-objdump")
# `0x400392` for an absolute address, `#4195306` for an immediate: the
# m68k disassembler prints the first in hex and the second in DECIMAL,
# and a wiring address shows up both ways - `cmpw 0x400392,%d0` and
# `moveal #4195306,%a4` name the same kind of cell.
OPERAND_RE = re.compile(r"(?:#(-?\d+)\b)|(?:0x([0-9a-fA-F]+)\b)")
# `   11654:\t48e7 2038 \tmoveml ...`: address, raw bytes, then the
# instruction. Operands are read from field two so that the address and
# the hex bytes cannot be mistaken for them.
DISASM_TABS = 2
_OPERANDS = {}


def operands_of(entry, entries, img, workdir):
    """Every numeric operand the routine's instructions name.

    WHY NOT BYTE CONTAINMENT, which this replaced and which looked
    sufficient: asking whether four particular bytes occur inside a
    routine's extent is not the same question as whether an instruction
    NAMES that address, and across a closure of a few hundred routines
    the two diverge badly. The needle straddles instruction boundaries
    and immediate operands, so it hits by chance - measured, not
    reasoned: $024AAA, an address this ROM never names, read as
    "referenced" in a 333-routine closure, and so did $0243F6 planted
    over a correct $0242F6. A check that clears a deliberately wrong
    address is not a check, however conservative its intent.

    THE DECODE IS THE RISK HERE INSTEAD. m68k is variable length, so an
    embedded jump table desynchronizes the sweep and every operand after
    it is fiction. That direction over-reports references too, but it is
    confined to routines that carry inline data rather than being a
    property of every lookup, and the entry is a known-good start.
    """
    if entry in _OPERANDS:
        return _OPERANDS[entry]
    lo, hi = extent_of(entry, entries)
    path = os.path.join(workdir, f"r{lo:05x}.bin")
    with open(path, "wb") as handle:
        handle.write(img[lo:hi])
    # `m68k`, NOT `m68k:68010`, which is what this was written with
    # first. objdump rejects the second as an unknown machine, prints
    # "can't disassemble for architecture UNKNOWN!" on stderr and
    # disassembles nothing - and an empty operand set makes every field
    # ABSENT, so the tool reported 455 findings and 0 proven with
    # complete confidence. A disassembler that produced no instructions
    # is now an error rather than an answer.
    out = subprocess.run(
        [OBJDUMP, "-D", "-b", "binary", "-m", "m68k", f"--adjust-vma=0x{lo:x}", path],
        capture_output=True,
        text=True,
        check=False,
    )
    body = [ln for ln in out.stdout.splitlines() if ln.count("\t") >= DISASM_TABS]
    if out.returncode != 0 or not body:
        fail(
            f"{OBJDUMP} disassembled nothing at ${lo:05X} "
            f"(exit {out.returncode}): {out.stderr.strip()[:200]}"
        )
    found = set()
    for line in body:
        # `   11654:\t48e7 2038 \tmoveml ...` - the operands are past
        # the second tab, so the address and the raw bytes cannot be
        # mistaken for operands of the instruction.
        parts = line.split("\t")
        for dec, hexa in OPERAND_RE.findall(parts[DISASM_TABS]):
            if dec:
                found.add(int(dec, 10) & 0xFFFFFFFF)
            else:
                found.add(int(hexa, 16))
    os.unlink(path)
    _OPERANDS[entry] = found
    return found


def referenced(val, ops, _img=None):
    return val in ops


def classify(val, ops, img):
    if val in OURS_NOT_ATARIS:
        return ("OURS", 0)
    if referenced(val, ops, img):
        return ("LITERAL", 0)
    # BEFORE the displacement tiers, because it is the richer answer:
    # those say "a nearby address is named and here is the arithmetic
    # that WOULD explain it", while this names the instruction that
    # does. The base still has to be referenced or this falls through.
    if val in DERIVED_FROM:
        base = DERIVED_FROM[val][0]
        if referenced(base, ops, img):
            return ("DERIVED", base - val)
    # BOTH DIRECTIONS, because a declared address plays two roles. As a
    # CELL it is `base + d` off something the ROM loads, so `val - d` is
    # the literal to look for. As the BASE OF A RUN it is the other way
    # round: board.c declares one field for the $400390 run and notes
    # that the rest are +2, +4 and +6 off it, and $11654 names $400392
    # absolutely while never naming $400390 at all. Checking downward
    # only reported that run's base as missing.
    # STEP BY ONE AND NOT TWO. The step of 2 came from word-aligned
    # runs and it meant an ODD displacement could never be tested at
    # all: $1EABF sits 5 above a referenced $1EABA and reported ABSENT,
    # which reads as a wrong address rather than as a question never
    # asked. Byte tables are reached at odd offsets by design. The cost
    # is review noise and not a false clearance, since DISPLACED and
    # RUN-BASE are review items either way.
    for disp in range(1, MAX_DISP + 1):
        if referenced(val - disp, ops, img):
            return ("DISPLACED", -disp)
        if referenced(val + disp, ops, img):
            return ("RUN-BASE", disp)
    return ("ABSENT", 0)


MEMBER_RE = re.compile(
    r"^\s*(?:const\s+|volatile\s+|struct\s+|unsigned\s+)*"
    r"[A-Za-z_][A-Za-z0-9_]*\s+\**\s*"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[[^\]]*\])?\s*;",
    re.M,
)


def struct_members():
    """{struct type: [member names, in order]} from the headers.

    POSITIONAL INITIALIZERS NEED THIS TO BE READABLE. board_loader is
    written as a bare list, so a finding against it reported `.4` and
    left the reader counting commas to find `B_MASTER`. The order here
    turns that back into `.master`.
    """
    out = {}
    for name in sorted(os.listdir(os.path.join(REPO, "src"))):
        if not name.endswith(".h"):
            continue
        with open(os.path.join(REPO, "src", name), encoding="utf-8") as handle:
            text = handle.read()
        for hit in re.finditer(r"\bstruct\s+(sis_[A-Za-z0-9_]+)\s*\{", text):
            body, _ = extract_braced(text, text.find("{", hit.end() - 1))
            if body is None:
                continue
            body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
            out.setdefault(hit.group(1), [m.group(1) for m in MEMBER_RE.finditer(body)])
    return out


def name_path(path, struct_name, members):
    """Turn a leading numeric index into the member it names."""
    head, _, tail = path.partition(".")
    if not head.isdigit():
        return path
    names = members.get(struct_name, [])
    idx = int(head)
    if idx >= len(names):
        return path
    return names[idx] + (("." + tail) if tail else "")


def check_context(ctx, env):
    entries, img, members = env.entries, env.img, env.members
    depth, workdir = env.depth, env.workdir
    found, how = resolve_entries(ctx, entries, env.consumers, env.funcmap)
    ctx["entries"] = found
    ctx["entry_from"] = how
    ctx["rows"] = []

    if how == "unresolved":
        return
    if not found:
        ctx["note"] = "not bound to a routine by ENTRY_OVERRIDE"
        return

    reached = set()
    for entry in found:
        _ext, got = closure(entry, entries, img, depth)
        reached |= got
    ctx["closure"] = sorted(reached)
    # Whether anything substituted can reach this context's routine, so
    # a declined field below is a thing that HAPPENS rather than a thing
    # that would happen if the routine ever ran.
    if env.live is None:
        ctx["live_depth"] = None
    else:
        hops = [env.live[a] for a in found if a in env.live]
        ctx["live_depth"] = min(hops) if hops else -1
    ops = set()
    for addr in reached:
        ops |= operands_of(addr, entries, img, workdir)
    for path, text, val in ctx["fields"]:
        shown = name_path(path, ctx["struct"], members)
        if val is None:
            # A DECLINED FIELD IS NOT A MISSING ADDRESS, it is a branch
            # the port does not take, and it used to report as
            # NON-ADDRESS beside every honest `&foo` - which is to say
            # it did not report at all, NON-ADDRESS being quiet.
            tier = "DECLINED" if text.strip() == "NULL" else "NON-ADDRESS"
            ctx["rows"].append((shown, text, None, tier, 0))
            continue
        if not is_address(val):
            ctx["rows"].append((shown, text, val, "SCALAR", 0))
            continue
        tier, disp = classify(val, ops, img)
        ctx["rows"].append((shown, text, val, tier, disp))


REVIEW_TIERS = ("DISPLACED", "RUN-BASE")
ADDR_TIERS = ("ABSENT", "DISPLACED", "RUN-BASE", "LITERAL", "OURS", "DERIVED")
QUIET_TIERS = ("NON-ADDRESS", "SCALAR", "LITERAL")


def explain(val, tier, dsp):
    """The reading that would account for a field not being a literal."""
    if tier == "DISPLACED":
        return f" (base ${val + dsp:06X} + ${-dsp:X} is referenced)"
    if tier == "RUN-BASE":
        return f" (${val + dsp:06X}, +${dsp:X} into the run, is referenced)"
    if tier == "OURS":
        return f" ({OURS_NOT_ATARIS[val]})"
    if tier == "DERIVED":
        return f" ({DERIVED_FROM[val][1]})"
    return ""


# How close to a shim a decline has to sit before --check calls it a
# finding. Two, because the call graph is worth trusting that far and
# the saturation measured in live_depths is not.
LIVE_DEPTH_FAIL = 2


def decline_note(ctx):
    """What a declined field means for THIS context, which is the whole
    question: the same NULL is a documented non-event in a routine no
    board reaches and a behavior change in one a shim calls."""
    depth = ctx.get("live_depth")
    if depth is None:
        return "no build/redirects.txt - run make rom3 to answer this"
    if depth < 0:
        return "nothing substituted reaches this routine"
    if depth == 0:
        return (
            "THE ROUTINE IS ITSELF SUBSTITUTED - the port takes the skip "
            "on a board, and no differential or row can see it"
        )
    if depth <= LIVE_DEPTH_FAIL:
        return (
            f"{depth} call(s) under a substituted routine - the port "
            f"takes the skip on a board, and no differential or row can "
            f"see it"
        )
    return (
        f"{depth} calls under a substituted routine, which is far enough "
        f"out that the pattern-scanned call graph may be inventing the "
        f"path - confirm it before trusting it either way"
    )


def report_rows(ctx, verbose):
    served = ", ".join(f"${a:05X}" for a in ctx["entries"])
    addrs = [r for r in ctx["rows"] if r[3] in ADDR_TIERS]
    print(
        f"\n{ctx['name']}  ->  {served} "
        f"(from {ctx['entry_from']}), {len(addrs)} addresses, "
        f"closure of {len(ctx['closure'])}"
    )
    for path, text, val, tier, dsp in ctx["rows"]:
        if tier in QUIET_TIERS and not verbose:
            continue
        shown = f"${val:06X}" if val is not None else text
        note = explain(val, tier, dsp)
        if tier == "DECLINED":
            note = f" ({decline_note(ctx)})"
        print(f"  {tier:<12} .{path:<22} {shown}{note}")


def report(contexts, verbose):
    """Print every context's findings and tally them."""
    tally = {
        "absent": 0,
        "review": 0,
        "literal": 0,
        "checked": 0,
        "declined": 0,
        "live_declined": 0,
    }
    for ctx in contexts:
        rows = ctx.get("rows", [])
        bad = [r for r in rows if r[3] == "ABSENT"]
        disp = [r for r in rows if r[3] in REVIEW_TIERS]
        dec = [r for r in rows if r[3] == "DECLINED"]
        tally["absent"] += len(bad)
        tally["review"] += len(disp)
        tally["declined"] += len(dec)
        near = ctx.get("live_depth")
        if near is not None and 0 <= near <= LIVE_DEPTH_FAIL:
            tally["live_declined"] += len(dec)
        tally["literal"] += len([r for r in rows if r[3] == "LITERAL"])
        if ctx.get("entries"):
            tally["checked"] += 1

        if ctx["entry_from"] == "unresolved":
            print(
                f"{ctx['name']} ({ctx['file']}:{ctx['line']}): "
                f"NO ROM ENTRY - nothing in src/ takes a "
                f"struct {ctx['struct']} that callmap can place, and no "
                f"address appears in the comment above it. Add it to "
                f"ENTRY_OVERRIDE, with None and a reason if it wires no "
                f"single routine."
            )
            continue
        if not ctx["entries"]:
            if verbose:
                print(f"{ctx['name']}: skipped, {ctx['note']}")
            continue
        near = ctx.get("live_depth")
        loud = near is not None and 0 <= near <= LIVE_DEPTH_FAIL
        if bad or disp or verbose or (dec and loud):
            report_rows(ctx, verbose)
    return tally


def verdict(contexts, tally, args):
    """Print the summary and answer with the exit code.

    Split out of main because the decline tier took it past ruff's
    branch and statement limits, and a summary is a separable thing
    from the run that produced it.
    """
    absent, review, literal, checked = (
        tally["absent"],
        tally["review"],
        tally["literal"],
        tally["checked"],
    )
    unresolved = [c for c in contexts if c["entry_from"] == "unresolved"]

    declined, live_declined = tally["declined"], tally["live_declined"]
    print(
        f"\nwirecheck: {len(contexts)} contexts, {checked} bound to a "
        f"routine, {literal} proven by a literal, {review} to review, "
        f"{absent} absent, {len(unresolved)} unresolved, "
        f"{declined} declined ({live_declined} reachable)"
    )
    if live_declined:
        print(
            "wirecheck: a REACHABLE decline is the one finding no vector "
            "can duplicate - the routine does what it says and what it "
            "says is to skip, so every differential passes while the "
            "game plays differently. $14966 was reverted for one"
        )
    if review:
        print(
            "wirecheck: a review item is NOT a clearance - the "
            "displacement shown is the reading that WOULD explain it, "
            "and the wrong-by-a-word slip looks exactly the same"
        )

    if args.json:
        with open(args.json, "w", encoding="utf-8") as handle:
            json.dump(contexts, handle, indent=2, default=str)

    if args.check and live_declined:
        print(
            f"wirecheck: FAIL - {live_declined} declined field(s) sit in "
            f"a closure something substituted reaches. Wire the field or "
            f"show the skip cannot be reached before shimming into it"
        )
        return 1
    if args.check and (absent or unresolved):
        print(
            "wirecheck: FAIL - an absent address is probably a wrong one, "
            "and an unresolved context is one nothing checks"
        )
        return 1
    if args.strict and review:
        print(
            f"wirecheck: FAIL (strict) - {review} fields rest on a "
            f"displacement rather than a literal"
        )
        return 1
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--check",
        action="store_true",
        help="exit non-zero on an ABSENT address or an unresolved context",
    )
    ap.add_argument(
        "--strict",
        action="store_true",
        help="also exit non-zero on a field that rests on a "
        "displacement rather than an exact literal",
    )
    ap.add_argument(
        "--context", action="append", default=[], help="only this context (repeatable)"
    )
    # PAST SATURATION ON PURPOSE. The finding count is strongly depth
    # dependent - 73 absent at depth 1, 39 at 2, 16 at 6, and 3 from
    # depth 10 on - because a closure short of the real call graph
    # reports every address a deeper callee reads as missing. Measured
    # on the current tree, it stops moving at 10; the default sits past
    # that so the number means "not referenced anywhere reachable"
    # rather than "not referenced within an arbitrary radius". A
    # SHALLOWER RUN MANUFACTURES FINDINGS and must not be read as a
    # stricter one.
    ap.add_argument(
        "--depth",
        type=int,
        default=12,
        help="how many levels of callee to walk (default 12, "
        "past where the finding count saturates)",
    )
    ap.add_argument(
        "--verbose",
        action="store_true",
        help="print every field, not only the findings",
    )
    ap.add_argument("--json", help="write the full result here")
    args = ap.parse_args()

    img = load_image()
    entries = set(read_entries())
    ordered = sorted(entries)
    defines = parse_defines([MEMMAP_H] + BOARD_SRCS + DEFINE_SRCS)

    contexts = []
    for path in BOARD_SRCS:
        contexts.extend(parse_contexts(path, defines))
    if not contexts:
        fail("no board contexts found; has src/board.c moved?")
    if args.context:
        contexts = [c for c in contexts if c["name"] in args.context]
        if not contexts:
            fail(f"no context matches {args.context}")

    consumers = find_consumers()
    funcmap = load_callmap()
    members = struct_members()
    if not shutil.which(OBJDUMP):
        fail(
            f"{OBJDUMP} is not on PATH; it is the disassembler this reads "
            f"operands from (set OBJDUMP= to override)"
        )
    workdir = tempfile.mkdtemp(prefix="wirecheck-")
    # A namespace rather than seven parameters threaded through
    # check_context: the list was long enough that transposing two
    # would still typecheck and quietly answer the wrong question.
    subs = read_redirects()
    env = types.SimpleNamespace(
        entries=ordered,
        img=img,
        depth=args.depth,
        live=live_depths(subs, ordered, img, args.depth),
        consumers=consumers,
        funcmap=funcmap,
        members=members,
        workdir=workdir,
    )
    try:
        for ctx in contexts:
            check_context(ctx, env)
    finally:
        shutil.rmtree(workdir, ignore_errors=True)

    tally = report(contexts, args.verbose)
    return verdict(contexts, tally, args)


if __name__ == "__main__":
    sys.exit(main())
