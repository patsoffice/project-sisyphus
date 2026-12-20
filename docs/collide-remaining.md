# What is left in src/collide.c

The t6g cleanup is done: all nine routines take records instead of
`mem` plus an offset, every leaf context is gone, and the file has a
name that says what it holds. `docs/t6g-cleanup.md` was the queue for
that work and has been deleted with it.

**This file is what did NOT finish, and all of it is one thing.**

## $25BAE is the whole remainder

`sis_rspawn` is the last routine in this subtree that still takes
`uint8_t *mem`, a slot offset, and a 49-field `struct sis_respawn`.
Its machine form is `FUN_00025bae(record, sub)` — **two arguments**.
Everything below is a consequence of that one gap.

### Three routines carry pass-through arguments for it

| routine | machine takes | port takes | the surplus |
| --- | --- | --- | --- |
| `sis_bc88` | 1 | 3 | `mem`, `rsp` |
| `sis_175c8` | 1 | 3 | `mem`, `rsp` |
| `sis_cd00` | 3 | 5 | `mem`, `rsp` |

Each is otherwise clean — every address it uses is its own. The two
extra arguments exist only to reach `sis_rspawn`, and the casts at
their call sites in `w121b8.c`, `respawn.c` and `collide.c` exist only
to build the record pointer from a caller that still thinks in
offsets. All of it goes together.

### $29CCE cannot be substituted until it is fixed

`$29CCE` is the most reachable routine in the family — the census puts
it at ≥8 hits from frame 378 and every session runs it — so unlike
`$1CD00` and `$25DF6` a redirect here *would* be checked by a gate.
Two things block it, both `$25BAE`'s:

1. `sis_29cce` still takes `mem`, because it forwards to `sis_rbab2`,
   `sis_rground`, `sis_ranim`, `s29_spawn4` and `$1CD00`.
2. The ROM3 context would hold a `struct sis_respawn` **by value**, and
   no static initialiser can copy `sis_board_respawn` into it. A
   struct assignment is not a way out: it lowers to `memcpy`, which
   `rom3.ld` has no libc to resolve. The fix is a `BOARD_RESPAWN`
   initialiser macro, exactly the way `$13068` got `BOARD_DRIVE`.

`struct sis_rsp_fwd` — one field, the respawn pointer — exists only to
carry that forward, and dies with it. The name says what it is.

## Two routines are converted but not substituted, and reach is why

Neither is blocked by `$25BAE`; both are waiting on a recording.

- **`$1CD00`** is tube-gated. Its only caller is `$29CCE`, which runs
  in every session, but all eight call sites sit behind a marble going
  through a TUBE — a plane group of its own. The census reports zero
  attract entries, and `docs/reachability-census.md` records that none
  of the four recordings on disk leaves level 1. **A recording that
  goes through a tube is the prerequisite**, and it is also the next
  recording that doc says is worth making.
- **`$25DF6`** is the trackball impulse, behind
  `primary && state390 != 1`. Attract enters `$121B8` 113 times by
  frame 662 and this routine zero times, because attract has nobody at
  the controls. Any recording with input reaches it.

No Marble Madness recording is on disk — `**/*.inp` across `~/ws`
finds only `gyruss.inp` — so neither can be re-measured today.

## Two substituted routines have no board row, and it was measured

Both are substituted and both return on their opening gate under
attract, so a row would compare the gate sixty times and look like
coverage. `tests/phosphor/routines.rhai` carries the full note at each.

- **`$175C8`** opens on `level == 2 || level == 5`. Measured at frames
  400, 1000 and 3000 the level word reads 0, 0, 1 and all seven
  type-`$0E` records are dead at every one.
- **`$1881C`** opens on `level == 3 && sis_ram_760 != 0`. Same frames:
  the level never reaches 3 and the byte is zero throughout.

The host vectors are the instrument for both until a recording reaches
those levels. A planted cost row is no better — `cycles_planted`'s
frames are on level 4, so it would time the early return on both sides
and report a meaningless ratio.

## A flake worth watching

`test_machine`'s **"1464a the drain registers the second descriptor"**
failed once during this work and did not reproduce: the same gate set
passed immediately afterwards, and stashing the change under test left
the failure gone and the pass unchanged. `J_DESC1` is `$10720` and
nothing in this subtree reaches it. If it appears again, that is the
second data point and worth the bisect.
