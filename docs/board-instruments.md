# Board instruments: what each one can see

Four things check a substituted routine against the ROM on real
hardware, and they fail in different directions. This records what each
compares, where each is blind, and one technique that is deliberately
NOT a gate.

Date: 2026-12-20, with the counts and the worked example brought
forward on 2026-12-27. **Every routine this file names as substituted
was substituted in the port that now lives in `old-ports/`**, which was
abandoned three days after it was written: the mechanisms below are the
lasting part and the examples are not. Where one is wrong today it is
corrected in place rather than deleted, because the wrong version is
how the mechanism was learned.

## The instruments

| gate | runs | compares | blind to |
|---|---|---|---|
| `check-sub` (`ab_sub`) | two machines, stock vs mod | arguments, reads, writes, **answer** | anything once the timelines drift |
| `check-effects` (`oracle_effects`) | one machine, stock, ours planted | every write in the compared ranges | the answer; states only our build reaches |
| `check-cycles` / `check-cycles-planted` | cost only | cycles | correctness |
| host differentials (`make check`) | no machine | whatever the vector asserts | whatever the fixture stages wrongly |

`check-sub` is the only one that compares the **answer** in `d0`, and
the only one that proves the call-site redirect actually fired - it is
the one gate that runs the substituted image.

`check-effects` is the only one that cannot drift: it snapshots, runs
Atari's routine, restores the same bytes and plants ours, so there is no
second timeline to diverge from.

## Why ab_sub rows retire, and why that is mostly fine

`ab_sub` pairs calls **by index** across two machines. Our cycle costs
differ, so the two runs separate and call N in one stops being call N in
the other.

Of 75 rows today, 37 pair and agree, 15 have no port in `src/` yet, 16
are retired as not ab-testable with the reason written into the row, and
7 stopped being reachable once a caller landed. `make check-sub` prints
that split, which is the number to read rather than this sentence.

Drift looks like this: a control run has 24 calls in a window and the
substituted run 22, and the READINGS ARE IDENTICAL ONE CALL APART -
substituted call 1 reads what control call 2 read, and so on down the
window. The values agree; only the phase differs.

**`$15D10` was this file's worked example for two ports running and is
no longer one.** It was retired for drift, with the row first blaming
`$160D4`'s substitution and then `$158F6`'s; when `$15D10` was ported
again the `abtest: false` came off and the row passed unchanged, 24
calls agreeing on arguments, reads, writes and answer. Nothing was fixed
to make that happen - the caller that caused the drift is simply a ROM
call again. Twice now this example named the wrong caller, and the third
time it stopped describing the routine at all, which is the trap a
worked example sets when the ports underneath it move. Read a row's
retirement note against the tree before believing it, and retest a
retirement rather than inheriting one.

Two distinct causes, worth telling apart:

- **drift** - our build is faster, so a window lands elsewhere. The
  reading sequences still match, offset by a call or two.
- **entry theft** - a substituted CALLER reaches its callee as a direct
  C call inside ROM3, so the callee's ROM entry is never executed. The
  call COUNT drops.

Entry theft comes in two strengths, and the weaker one is the trap:

- **total** - every caller is substituted, so the shim is never entered
  and `ab_sub` says so outright ("the substituted set never reached
  rom3_X"). `$1BB50` and `$1CABA` went this way when `$1BAB2` migrated.
  Nothing to diagnose; the row is simply gone.
- **partial** - SOME callers are substituted. The shim is still entered,
  the row still RUNS, and both sides reach the full window - but they no
  longer see the same calls, because one side counts the substituted
  caller's invocations and the other does not. `$1BAB2` lasted exactly
  one commit this way: 60 calls on both sides, control complete at frame
  406 and substituted at 415, agreeing on call 0 and 1 and then reading
  one call out of step for the rest. It looks like a divergence and is
  not.

So the condition for a row to survive is not "some caller is still
Atari's" but **"every substituted caller contributes no calls in the
window"**. Check the call/frame header before reading the diff.

**Coverage migrates upward.** When a caller is substituted its callee's
invocations do not vanish; they move inside the caller's shim, whose
`check-effects` row compares every write below the stack floor - the
callee's stores included. A callee's row is redundant once its caller
has one, so the thing to guard is that the CALLER gets a row, not that
the callee keeps its old one.

**This paragraph has now named `$160D4` and `$15D10` through three
different arrangements**, and the churn is the more useful lesson. It
first cited a `rom3_160d4` row reading `def_cur`; then `$160D4` was a
ROM call with no such shim and the field was `path`; now `$160D4` is
ported again and the shim is back, dead on arrival because all five of
its call sites are C. The rule survived all three. Every particular
attached to it did not, including the correction written the same day
as the port that undid it. **Do not name a routine in this file to
illustrate a rule** - state the rule and let `make check-sub` and
`make check-effects` name the routines, because they are regenerated
and this sentence is not.

Most rows retired to drift have a `check-effects` row; `$1A80A` cannot
have one and does not need one, for the reason below. The current
tallies are in `make check-sub`'s summary, which names each bucket's
routines, rather than counted here where the count goes stale.

## $1A80A, the routine no board gate can reach

`$1A80A` is the display-list sort COMPARE. Its entire effect is its
return value - 2 of 300 scanned calls recorded writes and both were the
VBLANK handler's - so a write-trace oracle is structurally the wrong
instrument.

It is also unreachable on the substituted image: **both** its callers,
`$1A7A8` and `$18E6C`, are themselves substituted, so the compare only
ever runs as a C call inside our code and its ROM entry is never
entered. No board instrument can trigger on it.

Its coverage is its two callers' rows, which witness the ORDER the
compare produces, plus its host differential. That is the correct
answer, not a gap.

## The mirrored planting technique (not a gate)

`check-effects` runs the STOCK image and plants ours. The reverse - run
OUR image and plant ATARI'S - is possible and occasionally the only way
to answer a question:

```sh
python3 tools/substitute.py --image atari-assets/marble_program.bin \
    --out /tmp/noentry.bin --redirects-from build/redirects.txt \
    --no-entry-patch
python3 tools/cartrom.py --mame-roms "$MAME_ROMS" \
    --out /tmp/romset-noentry/marble.zip \
    --program /tmp/noentry.bin --rom3 build/rom3.bin
```

`--no-entry-patch` rewrites every call site to ROM3 but leaves Atari's
ENTRIES intact. The game runs our code - it replays a recording to the
same frame hash as the mod set - while `$160D4` and the rest stay
callable at their own addresses. A probe then:

1. `m.trace(true)` - **mandatory**, or `run_until_observed` returns an
   outcome whose `writes()` is empty and every routine reads as silent;
2. `m.run_until(0, [shim], n)` - the trigger is OUR shim being called,
   so the real arguments and return address are already on the stack;
3. snapshot, run ours to the return address, record the writes;
4. restore, `m.set_reg(0, "PC", rom_entry)` - same stack, same memory,
   only the PC changes - run again, compare.

Nothing is rebuilt onto a scratch stack, so there is no `nargs` to get
wrong. This found a write divergence in `$12FD0` that `ab_sub` cannot
see, and it works on a recording made against the substituted cartridge,
which will not replay on the stock set at all.

**Why it is not a gate.** It was built as one, measured, and withdrawn:

- **It is `check-effects` in reverse.** Same one-machine snapshot
  mechanism, roles swapped - not a new kind of evidence.
- **Shared callees cancel.** Every call site inside Atari's own bodies
  is rewritten too (`JSR at $0160E2 operand rewritten` is the
  `jsr $15D10` inside `$160D4`), so planting Atari's routine still runs
  OUR callees. It compares a routine; `check-effects` compares a
  subtree.
- **Comparing `d0` needs per-routine metadata.** Most substituted
  routines return void, where `d0` is scratch: a blanket comparison
  reported `$12FD0`, `$15A12` and `$17346` as "answer differs" purely
  from register residue. `ab_sub` carries an explicit `"answer":`
  flag per row for exactly this reason - which is a hand-kept table,
  the rot the automatic version was meant to avoid.
- **The numbers did not justify it.** 36 of 88 routines probed, 18 of
  those silent, 52 never called in any window, 5m08s - against
  `check-effects` at the time, 25 routines and 937 probes. That gate
  now covers 84 routines and 1,944 probes, so the gap the comparison
  turned on has widened rather than closed.

Keep it as a debugging recipe. Reach for it when a routine's state is
only reachable on our own build, or when a planted argument is in doubt.
