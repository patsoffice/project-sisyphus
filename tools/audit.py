#!/usr/bin/env python3
"""Provenance tripwires for the reimplementation policy.

Fails on pasted decompiler output in shipped sources and models,
on tracked binaries outside the oracle allowlist, and on tracked
files under reference/ beyond the submodule pointer. Run it with
`make audit`; the README policy section states the rules it guards.
"""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Markers that only arrive via pasted Ghidra output. FUN_ addresses
# stay allowed: header comments cite them as provenance pointers.
DECOMPILER_MARKERS = ("uVar", "iVar", "DAT_000", "PTR_", "LAB_000")

# A run of raw hex bytes this long in a shipped text file looks like
# a ROM table excerpt rather than a hand-built value, so it trips.
MIN_HEX_RUN = 8
HEX_RUN = rf"0x[0-9A-Fa-f]{{2}}(?:, *0x[0-9A-Fa-f]{{2}}){{{MIN_HEX_RUN - 1},}}"

TEXT_SCAN_GLOBS = ("src/*.c", "src/*.h", "tests/models/*.py")

# A cartridge address handed to SIS_AT is ROM DATA REACHED BY NUMBER,
# which means the port rebuilt the compiler's output rather than Atari's
# source: those bytes sit at that address only because a C array's
# initializer put them there, so they belong in tools/romdata.py as an
# emitted array that is re-encoded against the image.
#
# A LITERAL IN THE CARTRIDGE RANGE AND NOTHING ELSE, because the wider
# checks are all noise. $40000 in setup.c is a fixed point constant,
# crt0.S's $880001 is the watchdog, bios.h's $401F42 is a RAM cell, and
# romcall.h's literals are call targets, which is that file's whole job.
# Flagging any of those buys one real finding and four to wave through,
# and a check waved through four times is off.
CART_LO = 0x10000
CART_HI = 0x88000
SIS_AT_LITERAL = r"SIS_AT\(\s*0[xX]([0-9A-Fa-f]+)"

# A BARE CARTRIDGE ADDRESS, which the scan above cannot see at all.
# TWENTY-FOUR of these sat in src/ behind a #define or a plain
# assignment while that scan reported clean, which is how fourteen
# animation scripts in mini.c, four in birds.c and mode 8's and mode
# 9's stayed undeclared: nothing counted them, so nothing missed them.
#
# ONLY THE TWO FORMS THAT CARRY AN ADDRESS: a #define of a single
# literal, and an assignment whose whole right-hand side is one. A
# cartridge-range literal inside arithmetic is a fixed point constant
# every time, so flagging those is the noise the note above is right
# about. A SIS_CT_ASSERT is skipped because it pins a cell macro TO
# its address, which is the opposite of reaching ROM by address.
# THE CARTRIDGE PROPER, not CART_HI. The four holes all end at
# $2FFFD, so cartridge data cannot sit above $30000, and every
# five-digit literal that does is a 16.16 fixed point constant - the
# velocity and height words are full of $40000 and $80000. Checking
# to CART_HI reported eight of those as addresses on the first run.
BARE_HI = 0x30000
BARE_DEFINE = re.compile(r"^\s*#define\s+\w+\s+0[xX]([0-9A-Fa-f]+)[uU]?\s*$")
# NOT a compound assignment: "+=" ends in "=", so a plain "=\s*0x"
# matched `rec->ground.all += 0x20000u;` and called it an address.
BARE_ASSIGN = re.compile(r"(?<![-+*/|&^%<>=!])=\s*0[xX]([0-9A-Fa-f]+)[uU]?\s*;")

# The one arithmetic constant whose line is shaped exactly like an
# assignment of an address: 0x10000 is 1.0 in the 16.16 the speed
# words use. Listed rather than pattern-matched, because "round
# values are not addresses" would wave a real $20000 through.
ARITH_OK = {("speed.c", 0x10000)}

# Routines with pinned oracle comparison data, one inputs/vectors
# pair each. Both halves clear the policy in the README:
#
# - inputs_<r>.bin is ours. gen_oracle.py reproduces it byte for
#   byte from the per-routine seed, so it is generated data, not a
#   reproduction of anything.
# - vectors_<r>.bin records the behavioral reference's outputs over
#   those same work-RAM images. The policy allows exactly that use
#   ("its outputs check our work"); no reference code or comment
#   reaches this tree.
#
# Listing a routine is deliberate. The point of the tripwire is that
# a blob cannot ride in unnoticed, so a new oracle leg adds its
# routine here in the same commit that tracks its bins.
ORACLE_ROUTINES = ("1c014", "15bd0", "28608", "262b2")

# Recorded input, which is ours rather than Atari's: a .phmi is the
# control names, the frames their changes land on, and a digest of the
# ROM set it was taken against. No cartridge bytes, so it clears the
# policy the way the oracle inputs do - but it has to be LISTED, or the
# tripwire is a tripwire against one file extension.
MOVIES = (
    "tests/phosphor/movies/marblemadness-1787708076.phmi",
    # The diagnostic screens, 7450 frames. Kept because it is the only
    # recording that drives an A/B row: a menu replays the same on both
    # builds where a played game does not. See ab_sub.rhai.
    "tests/phosphor/movies/marblemadness-diag-7450.phmi",
    # A whole game: every level through to the high-score entry, the
    # played span being frames 20 to about 13320. Cannot drive an A/B
    # row either, but it drives oracle_effects, which plants both calls
    # from one snapshot and so has no second run to drift from. The
    # window for anything behind a coin. See oracle_effects.rhai.
    "tests/phosphor/movies/marblemadness-all-levels-highscore.phmi",
    # A fuller game than the one above: it reaches LEVEL WORD 6, which
    # all-levels-highscore never does, and runs past 20000 frames
    # against its 13320. Added ALONGSIDE that recording rather than over
    # it - oracle_effects.rhai names its movie per row, so repointing
    # one name would have moved every measured warmup frame at once.
    "tests/phosphor/movies/marblemadness-full-playthrough.phmi",
)

# The only binaries the tree may track, relative to the root.
BINARY_ALLOWLIST = (
    tuple(
        f"tests/oracle/{kind}_{routine}.bin"
        for routine in ORACLE_ROUTINES
        for kind in ("inputs", "vectors")
    )
    + MOVIES
)

SUBMODULE_LINK = "reference/marble-love"


def tracked(pattern):
    """List tracked files matching a git pathspec, relative to root."""
    done = subprocess.run(
        ["git", "ls-files", pattern],
        capture_output=True,
        check=True,
        cwd=ROOT,
        text=True,
    )
    return done.stdout.split()


def scan_blit_entries(errors):
    """Flag a BIOS thunk ADDRESS passed where an entry ID belongs.

    bios_stage_blit takes a logical id - BIOS_BLIT_WORDS ($2572) or
    BIOS_BLIT_GLYPH ($3520) - which bios_thunk_for maps to the thunk the
    cartridge calls, BIOS_THUNK_2572 ($142) or BIOS_THUNK_3520 ($200).
    The two are named after the same BIOS routines, so passing the thunk
    reads right and is wrong: no case matches, bios_thunk_for returns 0,
    and the blit is staged but never performed.

    NOTHING ELSE CATCHES IT. The staged record is identical either way,
    so every host vector passes; the board simply draws nothing. $28232
    shipped like that - the attract screen lost "1 COIN PER PLAY" and
    "CREDITS:", 1680 pixels, while its host tests passed and the effects
    oracle reported agreement on 40 probes. Eleven call sites had it.
    """
    bad = ("BIOS_THUNK_2572", "BIOS_THUNK_3520", "BIOS_THUNK_2E18", "BIOS_THUNK_4CA0")
    for path in sorted(ROOT.glob("src/*.c")):
        lines = path.read_text(encoding="utf-8").splitlines()
        for lineno, line in enumerate(lines, start=1):
            if "bios_stage_blit(" not in line and "bios_stage_vbl(" not in line:
                continue
            for marker in bad:
                if marker in line:
                    errors.append(
                        f"{path}:{lineno}: {marker} is a thunk address, not"
                        f" an entry id - the blit will never be performed"
                    )
    return errors


def scan_text(errors):
    """Flag decompiler markers and long hex runs in shipped text."""
    for pattern in TEXT_SCAN_GLOBS:
        for path in sorted(ROOT.glob(pattern)):
            lines = path.read_text(encoding="utf-8").splitlines()
            for lineno, line in enumerate(lines, start=1):
                for marker in DECOMPILER_MARKERS:
                    if marker in line:
                        errors.append(f"{path}:{lineno}: pasted {marker}")
                if re.search(HEX_RUN, line):
                    errors.append(f"{path}:{lineno}: hex run")
    return errors


def scan_rom_literals(errors):
    """Flag ROM data reached by a literal address instead of romdata.py."""
    for pattern in ("src/*.c", "src/*.h"):
        for path in sorted(ROOT.glob(pattern)):
            lines = path.read_text(encoding="utf-8").splitlines()
            for lineno, line in enumerate(lines, start=1):
                for hit in re.finditer(SIS_AT_LITERAL, line):
                    value = int(hit.group(1), 16)
                    if CART_LO <= value < CART_HI:
                        errors.append(
                            f"{path}:{lineno}: SIS_AT(${value:05X}) reads "
                            "cartridge data by address; emit the table with "
                            "tools/romdata.py"
                        )
                if path.name == "romcall.h" or "SIS_CT_ASSERT" in line:
                    continue
                for rx in (BARE_DEFINE, BARE_ASSIGN):
                    m = rx.search(line)
                    if m is None:
                        continue
                    value = int(m.group(1), 16)
                    if not CART_LO <= value < BARE_HI:
                        continue
                    if (path.name, value) in ARITH_OK:
                        continue
                    errors.append(
                        f"{path}:{lineno}: bare cartridge address "
                        f"${value:05X}; give it a cell in tools/memmap.py "
                        "and use the generated SIS_<NAME>_ADDR"
                    )
    return errors


def scan_binaries(errors):
    """Flag tracked binaries outside the oracle allowlist.

    EVERY BINARY EXTENSION THE TREE USES, not just .bin: a check that
    globs one suffix passes a blob with another by accident rather than
    by rule, and the first recorded movie landed in the tree with
    nothing to stop a ROM dump following it under the same name.
    """
    for suffix in ("*.bin", "*.phmi"):
        for path in tracked(suffix):
            if path not in BINARY_ALLOWLIST:
                errors.append(f"{path}: unlisted binary")
    return errors


def scan_test_rules(errors):
    """Flag a host-test rule naming a source that is not there.

    A DEAD RULE IS SILENT UNTIL SOMEBODY REUSES ITS NAME. Nothing asks
    for its target, because TESTS lists only the live tests, so it
    neither builds nor breaks; adding a tests/<name>.c with the same name
    wakes it, and make reports "overriding recipe", picks the STALE
    recipe over the new one, and dies on a source in old-ports/. That
    happened twice, to test_orient and to test_script, which is why this
    is a check and not a comment.
    """
    path = ROOT / "Makefile"
    lines = path.read_text(encoding="utf-8").splitlines()
    lineno = 0
    while lineno < len(lines):
        match = re.match(r"\$\(BUILD\)/(test_[A-Za-z0-9_]+):", lines[lineno])
        if not match:
            lineno += 1
            continue
        start = lineno + 1
        text = lines[lineno]
        while lines[lineno].endswith("\\"):
            lineno += 1
            text += lines[lineno]
        lineno += 1
        for source in re.findall(r"(?:src|tests)/[A-Za-z0-9_]+\.c", text):
            if not (ROOT / source).exists():
                errors.append(
                    f"{path}:{start}: {match.group(1)} names {source}, "
                    "which is not there; delete the rule or fix the list"
                )
    return errors


def scan_diff_romsets(errors):
    """Flag a differential that plants into a SUBSTITUTED routine on the
    stock set, where it can only compare Atari with Atari.

    WHAT WENT WRONG. check-phosphor runs every diff_*.rhai as
    `--machine marblemadness $(MAME_ROMS)`, which is the stock ROM
    directory; the entry patches that point a ROM address at our C live
    in build/romset-mod. So a differential for a routine we have
    substituted plants its call into Atari's routine. It still reports
    every vector ok, and what it checked was the ROM against
    expectations derived from the ROM.

    That is not hypothetical either. diff_193d8 was given a vector
    asserting its walk reaches the ninth record, the port's loop was cut
    to eight, the break was confirmed in build/rom3.elf, and the gate
    passed. Opening the patched set made the same break fail it.

    A diff for a routine that is NOT substituted must keep the stock
    set, which is why this is per-file rather than a change to the
    recipe: the two kinds look identical and only redirects.txt tells
    them apart.

    NAME THE EDIT THAT MAKES IT FAIL: substitute a routine that has a
    differential and leave the file alone, which is the exact mistake
    this exists to catch; or delete the open_lenient line from one of
    the fifty-six that carry it.

    THE EXEMPTION IS NARROW AND HAS ITS OWN TEETH. A file may say

        // STOCK SET ON PURPOSE (project-sisyphus-xxxx): reason

    when its vectors assert something the port does not carry, which is
    the six in that issue. The marker must name an issue, a file may not
    carry both the marker and romset-mod, and a marker on a routine that
    is NOT substituted is itself reported: each of those three is an
    edit that makes this fail, so the escape hatch cannot quietly become
    the rule.
    """
    redirects = ROOT / "build" / "redirects.txt"
    if not redirects.exists():
        # Nothing is substituted yet, or this ran before a build. A
        # check that cannot read its input says so rather than passing.
        errors.append(
            f"{redirects}: missing, so no differential can be checked "
            "against the substituted set; build it first"
        )
        return errors

    subs = set()
    for line in redirects.read_text(encoding="utf-8").splitlines():
        if "=" in line:
            subs.add(line.split("=")[0].strip().lower())

    marker = re.compile(r"STOCK SET ON PURPOSE \((project-sisyphus-[a-z0-9]+)\)")
    for path in sorted((ROOT / "tests" / "phosphor").glob("diff_*.rhai")):
        stem = path.stem[len("diff_") :]
        text = path.read_text(encoding="utf-8")
        exempt = marker.search(text)
        patched = "romset-mod" in text

        if exempt and patched:
            errors.append(
                f"{path}: claims the stock set on purpose and also opens "
                "build/romset-mod; one of the two is wrong"
            )
            continue
        if "STOCK SET ON PURPOSE" in text and not exempt:
            errors.append(
                f"{path}: a stock-set exemption must name the issue that "
                "holds its reason, as (project-sisyphus-xxxx)"
            )
            continue
        if stem not in subs:
            if exempt:
                errors.append(
                    f"{path}: ${stem.upper()} is not substituted, so the "
                    "stock set is simply right and the exemption says "
                    "nothing; drop it"
                )
            continue
        if not patched and not exempt:
            errors.append(
                f"{path}: ${stem.upper()} is substituted, but this runs "
                "on the stock set, so it compares Atari with Atari; open "
                "build/romset-mod with open_lenient"
            )
    return errors


def scan_reference(errors):
    """Flag tracked files under reference/ beyond the submodule link."""
    for path in tracked("reference"):
        if path != SUBMODULE_LINK:
            errors.append(f"{path}: reference copy")
    return errors


def main():
    """Run every tripwire and report."""
    errors = []
    scan_text(errors)
    scan_blit_entries(errors)
    scan_rom_literals(errors)
    scan_binaries(errors)
    scan_test_rules(errors)
    scan_diff_romsets(errors)
    scan_reference(errors)
    for error in errors:
        print(error)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
