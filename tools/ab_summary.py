#!/usr/bin/env python3
"""Collect the per-routine logs of check-sub or check-cycles.

The two gates run one phosphor process per routine so they can run in
parallel, which costs the single-process summary those scripts print at
the end. This rebuilds it from the logs, in the table's own order, and
IT IS ALSO THE COMPLETENESS CHECK: every name make was asked for has to
appear in the collected output, or this fails.

That check is the point, not decoration. `make check-sub ONLY=typo`
used to print "ab_sub ok: 0 routines" and exit 0, because a filter that
matches nothing skips every row and the script cannot tell that from a
table with nothing in it. Here the expected names come from the table
itself, so a routine that did not report is a failure with a name
attached.

For `cycles` the per-call arrays stay in the logs rather than the
summary: every routine runs under `only=` now, which is what makes
those arrays print, and twenty-three of them would bury the table. The
body/wrapper split is the exception and is collected here, being one
line per routine and the line that says whether a bad ratio is our C or
the shim's argument shuffling. It carries its own aggregate: the worst
TOTAL ratio and the worst BODY ratio are different routines, and only
the second one names a port worth optimizing.
"""

import argparse
import re
import sys

# A ROUTINE NAME AS THE LOGS PRINT IT: an address in hex, optionally
# with a `_SUFFIX` naming which driver the row used. ONE ROUTINE CAN WANT
# TWO ROWS in oracle_effects, which plants its call and can therefore
# check one entry from attract and from a recorded game.
#
# IT IS ONE CONSTANT because it was seven copies, and a widened name has
# to reach all of them at once: a copy left on hex-only does not mangle a
# suffixed name, it DROPS the line, and a dropped `ok:` reads as a
# routine that never reported. tools/routine_names.py holds the matching
# pattern for the table itself.
NAME = r"[0-9A-Fa-f]+(?:_[0-9A-Za-z]+)?"

SUB_RE = re.compile(rf"^\s*\$({NAME}) ok: (\d+) calls agree")
EFFECT_RE = re.compile(rf"^\s*\$({NAME}) ok: (\d+) probes agree")
CYC_RE = re.compile(rf"^\s*\$({NAME}): ROM .* -- ([0-9.]+)x")
SPREAD_RE = re.compile(r"^\s*spread: ")
# The body/wrapper split, which belongs in the summary rather than the
# logs: it is one line per routine and it is the line that says whether
# a bad ratio is our C or the shim's argument shuffling.
BODY_RE = re.compile(r"^\s*body (\d+) cycles -- ([0-9.]+)x")
BODY_NOTE_RE = re.compile(r"^\s*body is the whole window: ")
NOTE_RE = re.compile(r"^\s*note: ")
# A row the drift has made uncomparable: reported, but not a result.
RETIRED_RE = re.compile(rf"^\s*\$({NAME}) retired: ")
# A row NOTHING ENTERS, which both gates skip rather than only check-sub:
# a retired routine is still costed, an unreachable one cannot be.
UNREACH_RE = re.compile(rf"^\s*\$({NAME}) unreachable: ")
# A THIRD REASON A ROW CARRIES NO RATIO, and the distinction is the
# point: `unreachable` says nothing enters the routine, and $10116 is
# entered every frame. It is entered by the CPU rather than by a call,
# and leaves through `rte`, so a paired call never returns. Folding it
# into `unreachable` would have silenced check-cycles with a reason that
# is false, which is why it gets its own pattern here and its own line
# in the gate.
UNCALLABLE_RE = re.compile(rf"^\s*\$({NAME}) uncallable: ")
# A FOURTH, AND IT IS ABOUT THE CALL RATHER THAN THE ROUTINE: $1464A is
# entered, and it returns, so neither pattern above fits. Its call holds
# for 60 frames and waits for more, so a cycle count of it would be a
# measurement of the frame period dressed up as a port's cost. The gate's
# own answer was to spend its ceiling waiting and then fail.
FRAMEPACED_RE = re.compile(rf"^\s*\$({NAME}) frame-paced: ")

# A ROW WHOSE ROUTINE IS NOT IN THE IMAGE. Distinct from retired and
# unreachable, which are statements about the routine; this is a
# statement about the BUILD. Most rows are in this state while the ports
# sit in old-ports/, and each leaves it when its routine is rewritten.
#
# It is counted and named rather than passed over, so "did not run" never
# reads as "agreed". A routine that stops being substituted without its
# row coming out of the table shows up in this count going the wrong way.
NOTSUB_RE = re.compile(rf"^\s*\$({NAME}) SKIPPED: no \S+ in the image")


def read_logs(paths):
    """Every log's lines, keyed by the routine name in its filename."""
    out = {}
    for p in paths:
        name = p.rsplit("/", 1)[-1].removesuffix(".log").upper()
        with open(p, encoding="utf-8") as fh:
            out[name] = fh.read().splitlines()
    return out


def shown(seen):
    """The rhai scripts' own spelling of the checked list."""
    return "[" + ", ".join(f'"{s}"' for s in seen) + "]"


def report_sub(expect, logs):
    total = 0
    seen = []
    for name in expect:
        for line in logs.get(name, []):
            m = SUB_RE.match(line)
            if m and m.group(1).upper() == name:
                total += int(m.group(2))
                seen.append("$" + name)
                print(f"  ${name} ok: {m.group(2)} calls agree")
            elif NOTE_RE.match(line):
                print(line)
    retired = []
    unreach = []
    notsub = []
    for name in expect:
        for line in logs.get(name, []):
            m = RETIRED_RE.match(line)
            if m and m.group(1).upper() == name:
                retired.append("$" + name)
                print(line)
            u = UNREACH_RE.match(line)
            if u and u.group(1).upper() == name:
                unreach.append("$" + name)
                print(line)
            s = NOTSUB_RE.match(line)
            if s and s.group(1).upper() == name:
                notsub.append("$" + name)
    tail = ""
    if notsub:
        tail += (
            f"; {len(notsub)} not substituted, their ports being in "
            "old-ports/ until each is rewritten"
        )
    if retired:
        tail += (
            # NOT "under drift" ANY MORE. Drift was every retirement's
            # cause until $11AD8, whose two machines agree and whose
            # table has no fixed address to put in a window. The cause
            # is in each row; this line counts them.
            f"; {len(retired)} retired as not ab-testable, each row "
            "saying why "
            f"({shown(retired)}), checked by their host differentials "
            "and, where a live window was found, by make check-effects"
        )
    if unreach:
        tail += (
            f"; {len(unreach)} unreachable once their caller was "
            f"substituted ({shown(unreach)}), checked by their host "
            "differentials"
        )
    return seen + retired + unreach + notsub, (
        f"ab_sub ok: {len(seen)} routines ({shown(seen)}), {total} "
        "calls, agreeing on arguments, reads, writes and answer" + tail
    )


def report_effects(expect, logs):
    """The snapshot oracle's per-routine logs.

    Shaped like report_sub because the question is the same - did every
    routine asked for actually report a result - and the completeness
    check in main() is the point of both. What differs is the unit: a
    PROBE is one planted call compared against Atari's own, where a
    check-sub `call` is one pairing of two machines.
    """
    total = 0
    seen = []
    notsub = []
    for name in expect:
        for line in logs.get(name, []):
            m = EFFECT_RE.match(line)
            s = NOTSUB_RE.match(line)
            if m and m.group(1).upper() == name:
                total += int(m.group(2))
                seen.append("$" + name)
                print(f"  ${name} ok: {m.group(2)} probes agree")
            elif s and s.group(1).upper() == name:
                # The routine is in old-ports/ and nothing substitutes
                # it, so there is nothing to compare. Counted as
                # reported, contributing no probes.
                notsub.append("$" + name)
            elif NOTE_RE.match(line):
                print(line)
    tail = ""
    if notsub:
        tail = (
            f"; {len(notsub)} not substituted, their ports being in "
            "old-ports/ until each is rewritten"
        )
    return seen + notsub, (
        f"effect oracle ok: {len(seen)} routines ({shown(seen)}), {total} "
        "probes, agreeing on every write to RAM below the stack, to cart "
        "RAM, and to the playfield, motion objects, alpha and palette, "
        "from byte-identical input" + tail
    )


def report_cycles(expect, logs):
    seen = []
    worst = 0.0
    worst_name = ""
    worst_body = 0.0
    worst_body_name = ""
    for name in expect:
        ratio = None
        for line in logs.get(name, []):
            m = CYC_RE.match(line)
            b = BODY_RE.match(line)
            # THREE REASONS A ROW CARRIES NO RATIO, matched together
            # because they are handled identically: each is reported and
            # each prints the line the script wrote. They are separate
            # PATTERNS because they are separate claims - nothing enters
            # it, nothing can call it and come back, or its call spends
            # frames - which is the whole point of adding the second and
            # the third; they are one BRANCH because the handling has
            # never differed.
            u = (
                UNREACH_RE.match(line)
                or UNCALLABLE_RE.match(line)
                or FRAMEPACED_RE.match(line)
            )
            s = NOTSUB_RE.match(line)
            if m and m.group(1).upper() == name:
                seen.append("$" + name)
                ratio = float(m.group(2))
                print(line)
                if ratio > worst:
                    worst = ratio
                    worst_name = "$" + name
            elif u and u.group(1).upper() == name:
                # Counted as reported so the completeness check passes,
                # but it contributes no ratio: nothing enters the
                # routine, nothing can CALL it and come back, or its
                # call is mostly the display waiting.
                seen.append("$" + name)
                print(line)
            elif s and s.group(1).upper() == name:
                # Same treatment, different reason: the routine is in
                # old-ports/ and nothing substitutes it, so there is no
                # port to cost. Counted as reported, contributes no
                # ratio, and the skip line it printed is already on
                # stdout from the script itself.
                seen.append("$" + name)
            elif SPREAD_RE.match(line):
                print(line)
            elif b:
                print(line)
                if float(b.group(2)) > worst_body:
                    worst_body = float(b.group(2))
                    worst_body_name = "$" + name
            elif NOTE_RE.match(line):
                print(line)
            elif BODY_NOTE_RE.match(line):
                print(line)
                # A watched row is all body, so its total IS its body
                # ratio and it belongs in the same ranking.
                if ratio is not None and ratio > worst_body:
                    worst_body = ratio
                    worst_body_name = "$" + name
    return seen, (
        f"ab_cycles: worst ratio {worst:.2f}x at {worst_name}\n"
        f"ab_cycles: worst body ratio {worst_body:.2f}x at {worst_body_name}"
    )


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--kind", choices=("sub", "cycles", "effects"), required=True)
    ap.add_argument(
        "--expect", required=True, help="space-separated routine names make asked for"
    )
    ap.add_argument("logs", nargs="*")
    args = ap.parse_args()

    expect = [n.upper() for n in args.expect.split()]
    if not expect:
        print("ab_summary: no routines asked for", file=sys.stderr)
        return 1

    logs = read_logs(args.logs)
    if args.kind == "sub":
        seen, aggregate = report_sub(expect, logs)
    elif args.kind == "effects":
        seen, aggregate = report_effects(expect, logs)
    else:
        seen, aggregate = report_cycles(expect, logs)

    # THE COMPLETENESS CHECK BEFORE THE AGGREGATE LINE, so a run that
    # is about to fail never prints an "ok" above its own failure.
    missing = [n for n in expect if "$" + n not in seen]
    if missing:
        print(
            f"ab_summary: {len(missing)} routine(s) asked for but not "
            f"reported: {missing}. A log is missing or holds no result "
            "line, so those routines were NOT checked.",
            file=sys.stderr,
        )
        return 1
    print(aggregate)
    return 0


if __name__ == "__main__":
    sys.exit(main())
