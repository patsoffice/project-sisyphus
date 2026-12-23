#!/usr/bin/env python3
"""Which ROM3 routines call a compiler helper, and which may.

THE 68010 HAS NARROWER INSTRUCTIONS THAN C HAS OPERATORS. divu.w
divides a long by a WORD and muls.w multiplies two WORDS, and GCC will
not emit either from a 32-bit expression - it cannot prove the result
fits, so it calls __udivsi3 or __mulsi3 instead. Those are software
loops. $261BC measured 1.50x against the ROM with two of them in it
and 1.21x with neither, which is 196 cycles on one small routine.

They are easy to introduce and invisible in the source: the C reads
the same either way. This reports them, so the next one is noticed
when it is written rather than when somebody profiles.

A RATCHET, NOT A GATE. ALLOWED below is EMPTY now: no routine in the
image calls a divide helper, and none is linked. A routine not in that
list is a build failure; a routine in it that has been cleaned up is
reported too, so the entry goes rather than rotting - which is how the
last one went. Narrowing one is src/cpuops.h's job.
"""

import argparse
import re
import subprocess
import sys

CALL_RE = re.compile(r"^\s*([0-9a-f]+):.*\bjsr\b.*<(__[a-z0-9_]+)>")
SYM_RE = re.compile(r"^([0-9a-f]+)\s+([0-9a-f]+)\s+[Tt]\s+(\S+)$")

# WHAT IS ALLOWED TO CALL A HELPER TODAY, and why each is still here
# rather than fixed: none of these routines has been substituted, so
# none has a cycle measurement that would justify the change. Narrow
# one when its row arrives, and delete its line.
# EMPTY, AND THAT IS THE POINT OF A RATCHET. sis_orient was the last
# entry; narrowing phys.c's seven divides to divu_w cleaned it, and
# the same pass took slots.c and bios.c, so the image now links NO
# divide helper at all. An addition here needs a reason in its line.
ALLOWED = {}


def symbols(elf, nm):
    """Text symbols as (start, end, name), sorted by address."""
    out = subprocess.run(
        [nm, "--print-size", elf], capture_output=True, text=True, check=True
    ).stdout
    syms = []
    for line in out.splitlines():
        m = SYM_RE.match(line.strip())
        if m:
            start = int(m.group(1), 16)
            size = int(m.group(2), 16)
            syms.append((start, start + size, m.group(3)))
    syms.sort()
    return syms


def owner(syms, addr):
    for start, end, name in syms:
        if start <= addr < end:
            return name
    return f"${addr:06X}"


# THE libc NAMES A FREESTANDING TARGET MAY STILL BE ASKED FOR. The C
# standard lets a freestanding implementation require memcpy, memmove,
# memset and memcmp, and GCC emits calls to them from code that never
# names them: the loop-distribution pass rewrites a hand-written byte
# loop as one, and the front end lowers struct assignment to memcpy.
# There is no libc in this image and nothing provides them.
LIBC = ("memcpy", "memmove", "memset", "memcmp", "strlen", "strcpy")


def undefined_libc(objs, nm):
    """Objects asking for a libc symbol, as {object: {symbol, ...}}.

    CHECKED ON THE OBJECTS, NOT THE ELF, because the link is what fails
    first: a synthesised memmove is an undefined reference and
    build/rom3.elf never gets written, so the disassembly pass below
    cannot report it. That is how one reached a developer as a raw
    linker error rather than as a finding.
    """
    out = {}
    for obj in objs:
        got = subprocess.run(
            [nm, "-u", obj], capture_output=True, text=True, check=True
        ).stdout
        want = {
            line.split()[-1]
            for line in got.splitlines()
            if line.strip() and line.split()[-1] in LIBC
        }
        if want:
            out[obj] = want
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("elf", nargs="?", default="build/rom3.elf")
    ap.add_argument("--objdump", default="m68k-none-elf-objdump")
    ap.add_argument("--nm", default="m68k-none-elf-nm")
    ap.add_argument(
        "--objects",
        nargs="*",
        default=(),
        help="the ROM3 objects, checked for undefined libc symbols "
        "before the link gets a chance to fail on them",
    )
    args = ap.parse_args()

    libc = undefined_libc(args.objects, args.nm)
    for obj, want in sorted(libc.items()):
        print(
            f"libcalls: {obj} wants {', '.join(sorted(want))} - there is "
            "no libc in this image. A hand-written loop became one of "
            "these (the loop-distribution pass; see CFLAGS) or a struct "
            "was assigned (the front end; assign the fields instead).",
            file=sys.stderr,
        )

    syms = symbols(args.elf, args.nm)
    dis = subprocess.run(
        [args.objdump, "-d", args.elf], capture_output=True, text=True, check=True
    ).stdout

    found = {}
    for line in dis.splitlines():
        m = CALL_RE.match(line)
        if not m:
            continue
        who = owner(syms, int(m.group(1), 16))
        found.setdefault(who, set()).add(m.group(2))

    # A helper calling a helper is the helper's own business.
    found = {k: v for k, v in found.items() if not k.startswith("__")}

    bad = []
    for who, helpers in sorted(found.items()):
        extra = helpers - ALLOWED.get(who, set())
        if extra:
            bad.append((who, sorted(extra)))

    for who, helpers in bad:
        print(
            f"libcalls: {who} calls {', '.join(helpers)} - the 68010 "
            f"has divu.w and muls.w; see src/cpuops.h",
            file=sys.stderr,
        )

    stale = sorted(set(ALLOWED) - set(found))
    for who in stale:
        print(f"libcalls: {who} is clean now - drop it from ALLOWED")

    total = sum(len(v) for v in found.values())
    print(
        f"libcalls: {total} helper call(s) in {len(found)} routine(s), "
        f"{len(bad)} not allowed; {len(libc)} object(s) want libc"
    )
    return 1 if bad or stale or libc else 0


if __name__ == "__main__":
    sys.exit(main())
