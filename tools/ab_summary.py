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
those arrays print, and twenty-three of them would bury the table.
"""

import argparse
import re
import sys

SUB_RE = re.compile(r"^\s*\$([0-9A-Fa-f]+) ok: (\d+) calls agree")
CYC_RE = re.compile(r"^\s*\$([0-9A-Fa-f]+): ROM .* -- ([0-9.]+)x")
SPREAD_RE = re.compile(r"^\s*spread: ")
NOTE_RE = re.compile(r"^\s*note: ")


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
    return seen, (
        f"ab_sub ok: {len(seen)} routines ({shown(seen)}), {total} "
        "calls, agreeing on arguments, reads, writes and answer"
    )


def report_cycles(expect, logs):
    seen = []
    worst = 0.0
    worst_name = ""
    for name in expect:
        for line in logs.get(name, []):
            m = CYC_RE.match(line)
            if m and m.group(1).upper() == name:
                seen.append("$" + name)
                print(line)
                if float(m.group(2)) > worst:
                    worst = float(m.group(2))
                    worst_name = "$" + name
            elif SPREAD_RE.match(line):
                print(line)
    return seen, f"ab_cycles: worst ratio {worst:.2f}x at {worst_name}"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--kind", choices=("sub", "cycles"), required=True)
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
