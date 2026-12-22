# What is left in src/collide.c

The t6g cleanup is done. All nine routines take records instead of
`mem` plus an offset, every leaf context is gone, the file has a name
that says what it holds, and **eight of the nine are substituted** —
97 redirects. `docs/t6g-cleanup.md` was the queue for that work and
has been deleted with it.

This file is what did not finish.

## Where each routine stands

| routine | redirect | planted cost | ab_sub row |
| --- | --- | --- | --- |
| `$29CCE` | yes | **0.77x** | **60 calls agree** |
| `$1CD00` | yes | **0.84x** | none possible — caller migrated |
| `$15BD0` | yes | **0.97x** | no — stand-in latch |
| `$25E7C` | yes | **0.98x** | **60 calls agree** |
| `$1BC88` | yes | **1.01x** | **60 calls agree** |
| `$25DF6` | yes | **1.19x** | no — see below |
| `$175C8` | yes | none possible | no — see below |
| `$1881C` | yes | none possible | no — see below |
| `$2648C` | no | — | — |

`$15884` has no cost row either: its only effect is a BIOS call, and
`$401C48` is our stand-in latch rather than a cell Atari's `$158AC`
writes, so there is nothing both sides touch. `diff_15884.rhai` is its
board instrument.

## $25BAE is the whole remainder

`sis_rspawn` is the last routine in this subtree that still takes
`uint8_t *mem`, a slot offset, and a 49-field `struct sis_respawn`.
Its machine form is `FUN_00025bae(record, sub)` — **two arguments**.

Four routines carry pass-throughs for it. `sis_pairswap` and `sis_acidhit`
take 3 arguments where the machine takes 1; `sis_planehit` takes 5 where
the machine takes 3; `sis_proxwalk` still takes `mem` and a context where
the machine takes 1. Each is otherwise clean — every address it uses
is its own. The casts at their call sites in `w121b8.c`, `respawn.c`
and `collide.c` exist only to build a record pointer from a caller
that still thinks in offsets. All of it goes together.

`struct sis_rsp_fwd` — one field, the respawn pointer — exists only to
carry that forward, and dies with it. It became a **pointer** rather
than an embedded struct because that is what unblocked `$29CCE`'s
shim: a by-value context cannot be filled by a static initialiser, and
a struct assignment lowers to `memcpy`, which `rom3.ld` has no libc to
resolve.

## $2648C cannot usefully be substituted

Its one caller is `$29CCE` at `$29E94`, and `$29CCE` is substituted —
so that call is a C call to `sis_republish` and the ROM's `$2648C` entry
is structurally unreachable. Coverage migrated to the caller. A
redirect would patch an entry nothing can arrive at.

## What planting can and cannot measure

**Planting does not need reach**, which is why `$1CD00` and `$25DF6`
have real cost numbers despite no session on disk entering either.
`cycles_planted` calls the routine directly with chosen arguments.

**It cannot measure a routine that gates on a snapshot cell.** Two do:

- `$175C8` returns unless the level word holds 2 or 5.
- `$1881C` returns unless it holds 3 *and* `sis_ram_760` is non-zero.

`cycles_planted`'s frames are on level 4, so a row for either would
time the early return on both sides and report a meaningless ratio.
The same gate is why neither can carry an `ab_sub` row: measured at
frames 400, 1000 and 3000 the level word reads 0, 0, 1, all seven
type-`$0E` records are dead, and `sis_ram_760` is zero throughout, so
every attract call returns before touching a record.

**The concrete fix is a snapshot poke.** If `cycles_planted` could
write the level word (and `sis_ram_760`) before planting, both become
measurable without any recording at all. That is a harness change, not
a port change, and it is the cheapest remaining win in this file.

## A row dies when its caller migrates, and that is the design

`ab_sub` pairs calls at the ROM entry. Once a CALLER is substituted it
reaches its callees as C calls inside ROM3, so the callee's shim entry
stops being entered and there is nothing left to pair — the control
still enters it, our side does not. **That is coverage migrating to
the caller, not coverage lost**, and a row going to zero calls on a
routine whose callers have landed is the expected outcome rather than
a regression. `docs/board-instruments.md` has the mechanism at length
under "Why ab_sub rows retire"; `$15D10` retiring when `$160D4` landed
is the worked example.

Two routines here are already past that line, and no recording changes
either:

- **`$1CD00`** — its only caller is `$29CCE`, substituted. A tube run
  would let the control enter it and give our side nothing to pair.
  `$29CCE`'s own row covers this code now.
- **`$2648C`** — same caller, same reason, which is why it has no
  redirect at all.

## What a recording would still add

Not a blocker — every routine here is substituted and cost-measured
except where the level gate prevents it — but three routines could
carry an `ab_sub` row once a session reaches them, because their
caller `$121B8` is NOT substituted and still enters them at the ROM
entry:

- **Any run with input** reaches `$25DF6`, behind
  `primary && state390 != 1`.
- **A level 2 or 5 run** reaches `$175C8` doing work; **a level 3 run
  with `sis_ram_760` armed** reaches `$1881C`.

When `$121B8` is itself substituted, those three rows go away too, and
by then its row is the one that matters.

No Marble Madness recording is on disk — `**/*.inp` across `~/ws`
finds only `gyruss.inp`.

## A flake worth watching

`test_machine`'s **"1464a the drain registers the second descriptor"**
failed once during this work and did not reproduce: the same gate set
passed immediately afterwards, and stashing the change under test left
the failure gone and the pass unchanged. `J_DESC1` is `$10720` and
nothing in this subtree reaches it. If it appears again, that is the
second data point and worth the bisect.
