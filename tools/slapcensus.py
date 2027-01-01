#!/usr/bin/env python3
"""Compare our slapstic FSM census against Atari's, transition by transition.

WHY THIS EXISTS WHEN THE GATE IS ALREADY GREEN. Every other check on this
window watches what the program COMPUTES. The slapstic is driven by
ADDRESSES, instruction fetches included, so a build can drive the chip
through the wrong states and still compute the right answers for a while:
the bank it leaves pending is committed by whoever touches the window
next, and in attract that is usually the same bank it would have picked
anyway.

TWO BREAKS GOT PAST A GREEN GATE BEFORE THIS CHECK:

  the frame-327 fault  the four fragments were relinked from $49800 to
                       $2FBAE with no assert, made TWO FSM moves apiece
                       where Atari makes one, and committed selects Atari
                       leaves pending: 41 bank changes against 27. The
                       gate was green; the board faulted at $0818B9 on
                       frame 327.
  the $28040 org       moving the fragments to B2's bottom kept stock's
                       bank sequence EXACTLY and still shifted an
                       ordinary routine onto a matcher-aliasing address,
                       adding two stray alt-valid -> active moves from
                       pc $2F056. A full gate passed it.

So the bank sequence alone is not enough, and neither is a clean boot.
What distinguishes a correct build is the CENSUS: which transitions the
chip makes, at which addresses, how many times.

KEYED ON `addr`, NEVER ON `pc`. Our code is not at Atari's addresses and
is not meant to be, so the `pc` of an ordinary window access differs by
construction: stock reaches $80000 from $2BC68, ours from $102D0. The
ADDRESS is what the chip decodes and is the only part that must agree.
The one place a pc is worth printing is the alt chain, where ours and
Atari's DO coincide because sis_bank_write_at is pinned at $2FF40.

THE ANSWER KEY IS TRACED, NOT STORED. Both legs run on every invocation
so the key cannot go stale against a chip model change or a frame
window that drifts; see the standing rule that an answer key must not
come from our own copy.
"""

import argparse
import collections
import json
import pathlib
import subprocess
import sys

# The slapstic's own window. A transition whose `pc` is inside it was made
# by code already running banked, which is the chip's business and not
# ours; everything this check is about is driven from outside.
WINDOW_LO = 0x080000
WINDOW_HI = 0x087FFF

# Atari's own select routine, where ours is pinned. Named so the report
# can say "the alt chain" rather than making a reader recognize $2FF5A.
ALT_VALID_ADDR = 0x2FF5A
ALT_SRC_ADDR = 0x87A28
SEL_BASE = 0x87A48


def as_int(v):
    """A trace field is a hex string or a number depending on the build."""
    if isinstance(v, int):
        return v
    return int(str(v), 16)


def trace(romset, out, from_frame, frames, verbose):
    """Run `disasm slapstic-trace` and return the events as dicts."""
    cmd = [
        "disasm",
        "slapstic-trace",
        str(romset),
        "--no-verify",
        "--from-frame",
        str(from_frame),
        "--frames",
        str(frames),
        "-o",
        str(out),
    ]
    if verbose:
        print("  " + " ".join(cmd), file=sys.stderr)
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        sys.exit(
            f"slapcensus: slapstic-trace failed on {romset}\n{res.stdout}\n{res.stderr}"
        )
    events = []
    with open(out, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if line:
                events.append(json.loads(line))
    if not events:
        sys.exit(
            f"slapcensus: slapstic-trace produced no events for "
            f"{romset}. A check that sees nothing is not a check "
            f"that passed: widen --frames or fix the romset."
        )
    return events


def census(events):
    """(addr, from, to) -> count, for transitions driven from outside."""
    out = collections.Counter()
    for ev in events:
        if ev.get("state_before") == ev.get("state_after"):
            continue
        if WINDOW_LO <= as_int(ev["pc"]) <= WINDOW_HI:
            continue
        out[(as_int(ev["addr"]), ev["state_before"], ev["state_after"])] += 1
    return out


def bank_sequence(events):
    return "".join(
        str(ev["bank_after"])
        for ev in events
        if ev.get("bank_before") != ev.get("bank_after")
    )


def describe(key):
    addr, before, after = key
    note = ""
    if addr == ALT_VALID_ADDR:
        note = "  <- the prefetch of sis_bank_write_at's own $2FF5A"
    elif addr == ALT_SRC_ADDR:
        note = "  <- the read through A1"
    elif SEL_BASE <= addr <= SEL_BASE + 6:
        note = f"  <- the write through A2, bank {(addr - SEL_BASE) // 2}"
    return f"${addr:05X}  {before} -> {after}{note}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--stock",
        required=True,
        help="Atari's image: the answer key, traced not stored",
    )
    ap.add_argument("--ours", required=True, help="the cartridge romset")
    ap.add_argument("--from-frame", type=int, default=300)
    ap.add_argument("--frames", type=int, default=30)
    ap.add_argument(
        "--out", default="build/slapcensus", help="where the two traces are written"
    )
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()

    outdir = pathlib.Path(args.out)
    outdir.mkdir(parents=True, exist_ok=True)

    print(
        f"slapcensus: frames {args.from_frame}-"
        f"{args.from_frame + args.frames}, tracing both images"
    )
    stock = trace(
        args.stock, outdir / "stock.jsonl", args.from_frame, args.frames, args.verbose
    )
    ours = trace(
        args.ours, outdir / "ours.jsonl", args.from_frame, args.frames, args.verbose
    )

    key = census(stock)
    got = census(ours)
    key_seq = bank_sequence(stock)
    got_seq = bank_sequence(ours)

    # THE ALT CHAIN IS REPORTED WHETHER OR NOT IT DIFFERS, because its
    # absence is the failure mode that reads as "nothing happened". A
    # build with no alt chain at all still selects the banks its caller
    # had pending, so a silent pass here would be the $2ECD4 result.
    alt = sum(
        n
        for k, n in key.items()
        if k[0] in (ALT_VALID_ADDR, ALT_SRC_ADDR) or SEL_BASE <= k[0] <= SEL_BASE + 6
    )
    mine = sum(
        n
        for k, n in got.items()
        if k[0] in (ALT_VALID_ADDR, ALT_SRC_ADDR) or SEL_BASE <= k[0] <= SEL_BASE + 6
    )
    print(f"slapcensus: alt chain {mine} move(s), Atari {alt}")

    bad = False
    if alt == 0:
        sys.exit(
            "slapcensus: ATARI'S OWN IMAGE made no alt-chain moves in "
            "this window. The frame range is wrong, not the port."
        )

    missing = sorted((k for k in key if got[k] != key[k]), key=lambda k: k[0])
    extra = sorted((k for k in got if k not in key), key=lambda k: k[0])

    if missing:
        bad = True
        print("\nslapcensus: TRANSITIONS THAT DO NOT MATCH ATARI'S COUNT")
        for k in missing:
            print(f"  {describe(k)}\n      Atari {key[k]}, ours {got[k]}")
    if extra:
        bad = True
        print("\nslapcensus: TRANSITIONS ATARI NEVER MAKES")
        print("  Each is an address of ours the chip's matchers can see.")
        for k in extra:
            print(f"  {describe(k)}\n      ours {got[k]}, Atari 0")
    if got_seq != key_seq:
        bad = True
        print("\nslapcensus: THE BANK SEQUENCE DIFFERS")
        print(f"  Atari {key_seq}")
        print(f"  ours  {got_seq}")

    if bad:
        sys.exit(
            "\nslapcensus: FAILED. The chip is being driven through "
            "different states than Atari drives it through. This is "
            "not a cosmetic difference: a committed select Atari "
            "leaves pending reads a banked table through the wrong "
            "bank, which is what faulted at $0818B9 on frame 327."
        )

    print(
        f"slapcensus: ok - {sum(got.values())} transition(s) over "
        f"{len(got)} address/state pair(s) match Atari exactly, "
        f"bank sequence {got_seq}"
    )


if __name__ == "__main__":
    main()
