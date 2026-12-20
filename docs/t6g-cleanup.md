# The t6g cleanup queue

**This file is a work queue. Delete it when the queue is empty.** It
exists so the next session does not re-derive what this one measured;
everything here is read off the ROM or off a gate, and the citations
are given so each claim can be rechecked rather than trusted.

The goal, in the user's words: every routine in `src/t6g.c` moves into
ROM3 where a movie reaches it, `mem` and the slot-offset arguments go,
the leaf contexts go, and the file gets a name that says what it is.

## What "converting" means here

The pattern is the same every time, and the first three are done:
`$15884`, `$15BD0` and `$1BC88`. Read those three commits before
starting a fourth — `git log --oneline -3` from the top of this
queue's history — because each one's message records a mistake worth
not repeating.

1. **Decompile first and count the machine's arguments.** Every one of
   these routines takes fewer than the port does. The surplus are
   always the routine's own instruction literals: absolute reads
   (`_DAT_004006xx`), `movea.l #$...` table bases, and immediates.
2. **Name the cells, do not thread them.** A surplus argument becomes
   a `tools/memmap.py` cell or a `records.h` field. If the address
   falls inside an existing record or block, it is a FIELD of that
   type, not a new cell — `$4006A4` and `$4006A6` fall inside
   `sis_dispblock`, the way `$400690..$400694` turned out to be
   `pub_x`, `pub_y` and `norm`.
3. **Take the record type, never a bare slot.** Chase the walker to
   find which array the record comes from; the field reach can name
   the wrong one. `$1BC88`'s table turned out to hold two player
   records and two marble records, mixed.
4. **Drop `mem`.** ROM3 drops mem. A routine cannot drop it while a
   callee still takes one, so leaves go first — that ordering is why
   `$15884` and `$15BD0` preceded `$1BC88`.
5. **Move the fixture's cells with it.** A fixture that stages beside
   the routine rather than under it will keep passing and prove
   nothing. `test_t6g.c`'s `BASE0`, `CNT396`, `G690`, `G692` and
   `G694` were all fixture offsets; seven assertions failed the moment
   the context went, which is the fixture admitting it.
   **Move them a cell at a time** — fifteen at once hung
   `test_machine` for over 90 seconds.
6. **Census before substituting.** `make census ONLY=<addr>` against
   the longest movie. No movie reach means no substitution: a redirect
   on a path no gate can reach is a change nothing checks.
7. **Measure, then try -O2.** `cycles_planted.rhai` takes a row with a
   frame and literal arguments; `-O2` on the function is the usual fix
   when `-Os` reloads constants inside a loop.
8. **Full gates, then one commit per routine.**

### A flake worth watching

`test_machine`'s **"1464a the drain registers the second descriptor"**
failed once during the `$175C8` run and did not reproduce: the same
gate set passed immediately afterwards, and stashing the change under
test left the failure gone and the pass unchanged, so it was not that
change. `J_DESC1` is `$10720` and nothing in the t6g tree reaches it.

Noted rather than chased, because a gate that fails one run in ten is
worse than one that fails every time - it teaches you to re-run. If it
shows up again, that is the second data point and it is worth the
bisect.

### Two traps this queue has already hit

- `tools/audit.py` rejects pasted decompiler variable names **in
  comments too** (`iVar`, `uVar`, `piVar`). Cite the instruction
  address instead.
- `ab_sub`'s `rd()` folds a witness region into one integer, so an
  `after` window wider than about 4 bytes overflows. Declare several
  narrow windows, not one wide one.

## Reach, measured

`make census MAME_ROMS=...` over attract, run at the head of this
queue. **Attract only** — the default target has no movie, and no
Marble Madness recording is on disk right now (`**/*.inp` finds only
`gyruss.inp`), so the movie half of this table cannot be refreshed
until one is recorded or restored.

| routine | attract reach | substitutable now |
| --- | --- | --- |
| `$25E7C` | >=8 hits, frame 378 | yes |
| `$175C8` | >=8 hits, frame 378 | yes |
| `$1881C` | >=8 hits, frame 378 | yes |
| `$29CCE` | >=8 hits, frame 378 | yes |
| `$1CD00` | **none** | no, see below |
| `$25DF6` | **none** | no, needs a movie census |

`$1CD00` IS THE INTERESTING ONE and `docs/reachability-census.md`
already explains why: its only caller is `$29CCE`, which runs in every
session from frame 378, but all eight call sites sit behind a
condition, and the condition is a marble going through a TUBE — a
plane group of its own. None of the four recordings that doc lists
leaves level 1, so none dispatches into it. A recording that goes
through a tube is the prerequisite, and one was made (the tube-bug
movie) but lived in `/tmp` and is gone.

So two entries here can be cleaned up but not yet substituted. That is
a real distinction: the cleanup is worth doing anyway — it is what
deletes `struct sis_t6g` — and the host fixture plus a planted
`cycles_planted` row still cover it, because planting does not need
reach. What needs reach is the redirect and an `ab_sub` row.

## The queue

Ordered by dependency first and reach second. Each entry's "machine"
line is the decompiled signature; the "port" line is what
`src/t6g.c` has today.

### 1. `$25E7C` — the speed curve

- machine: `FUN_00025e7c(uint *param_1, char param_2)` — **two**:
  a record and a mode.
- port: `sis_25e7c(uint8_t *mem, uint32_t slot, int mode, const struct sis_121b8 *d)`
- cells: `$1EEF8`, the 16-entry interpolation table — **already a map
  cell**, carried as `d->eef8`.
- callees: none.
- note: the mode arm for 3 computes two different scale factors and
  the others share one. A fixture that only drives one mode cannot
  see that; drive 2, 3, 4 and the default.
- arithmetic: there is a `/` by `(uVar6 >> 8 & 0xffff)` here. Check
  `make audit`'s narrowing rule — a 32-bit divide becomes a software
  divide on the 68010, and the ROM uses `divu.w`.

### 2. `$175C8` — the row-record sweep

- machine: `FUN_000175c8(int param_1)` — **one** argument, returns a
  word.
- port: `sis_175c8(uint8_t *mem, uint32_t slot, const struct sis_121b8 *d)`
- cells: `$400394`, `$400690`/`$400692` (two of the published triple,
  already named `pub_x`/`pub_y`), and the record array at **`$401482`
  on a `$42` stride, 7 entries** — carried as `d->tab175c`/`d->n175c`.
  The count 7 is a loop bound, not an address.
- callees: `$25BAE` (sis_rspawn, still takes `mem`), `$158AC`.
- **hazard, and it is the reason this is third rather than first:**
  `$401482` reads as all zeros in attract at frames 400 and 3000. If
  that holds on the census movie too, every row over this array is
  vacuous and the host fixture is the only real instrument. Confirm
  the array is non-empty at the chosen frame BEFORE writing a row, or
  the row will pass by comparing nothing.

### 3. `$1881C` — the level-3 tile match

- machine: `FUN_0001881c(int *param_1)` — **one** argument, returns a
  byte.
- port: `sis_1881c(uint8_t *mem, uint32_t slot, const struct sis_121b8 *d)`
- cells: `$400394`, `$400760`, `$400697`, `$400699`, `$400684`/
  `$400688` (the save pair), and the table at **`$401650` on a `$10`
  stride, `$24` entries** — `d->tab1881`/`d->n1881`. `$400697`,
  `$400699` and `$400760` are **not named yet**; `$401650` sits where
  `sis_rowrec`'s records end, so check whether it is the next named
  array rather than inventing a cell for it.
- callees: `$13A98` (sis_rand — twice, and both calls take bound 2),
  `$158AC`.
- note: gated on `$400394 == 3`, so a census row needs a level-3
  frame. `cycles_planted` reports the level word per row; use it to
  confirm the snapshot is on 3 and not elsewhere.

### 4. `$25DF6` — the trackball impulse

- machine: `FUN_00025df6(int *param_1)` — **one** argument. The
  smallest routine left; it is fourth only because attract never
  enters it, so it cannot be substituted until a movie census says
  otherwise.
- port: `sis_25df6(uint8_t *mem, uint32_t slot, const struct sis_121b8 *d)`
- cells: `$4006A4` and `$4006A6` (the two accumulators it doubles in
  place), `$400394`. The first two are **inside `sis_dispblock`** —
  give them `records.h` field names, do not add map cells.
- callees: none.
- note: it WRITES `$4006A4`/`$4006A6` back, so the witness is those
  two cells plus the record's velocity pair.
- note: the level test picks the SIGN of the impulse - level 4 adds,
  everything else subtracts. A fixture on one level cannot see that.

### 5. `$1CD00` — the plane collision

- machine: `FUN_0001cd00(int *param_1, int param_2, char param_3)` —
  **three**: the record, a drive record, and a plane-table index.
- port: `sis_cd00(uint8_t *mem, uint32_t slot, uint32_t rec, uint32_t flag, const struct sis_t6g *t)`
- cells: the published triple `$400690`/`$400692`/`$400694`, the save
  triple `$400684`/`$400688`/`$40068C` (all six already named as
  `sis_dispblock` fields — the `T6G_*` macros in `t6g.c` have them),
  `$24C5E` the plane table (**already a map cell**, `sis_planetab`),
  and `$400018`/`$4000FA` for the player identity test — the same
  `t6g_isplayer` helper `$1BC88` now has.
- callees: `$1216A`, `$15884`, `$158AC`, `$25BAE`, `$15BD0`. Three of
  those five are already substituted.
- note: `param_3 == -1` returns 0 immediately, and the loop termination
  is the `0x800 < local_6` test on the table word rather than a count —
  the table is self-terminating. Do not convert that to a trip count.
- note: this is the entry that makes `struct sis_t6g` deletable; it is
  the last routine holding a `const struct sis_t6g *`.
- note: **clean it up before `$29CCE` even though it cannot be
  substituted yet.** `$29CCE` calls it from six cases, so converting
  `$29CCE` first would leave `$29CCE` carrying `mem` purely to forward
  here - the same bridge `sis_bc88` now carries for `sis_rspawn`, and
  one bridge of that kind is enough.
- reach: see the table above. The redirect and an `ab_sub` row wait on
  a tube recording; the host vector and a planted cost row do not.

### 6. `$29CCE` — the collision dispatch, last

- machine: `FUN_00029cce(int *param_1)` — **one** argument.
- port: `sis_29cce(uint8_t *mem, uint32_t slot, const struct sis_29cce *d)`
- cells: `$400690`/`$692`/`$694`/`$696`/`$698` and `$40068C` (display
  block), the **25 drive records at `$400A9C` on a `$56` stride**,
  `$400666` and `$400668` (the two bounce flags `w121b8.c` clears
  around every call — `$400668` is at a named boundary, `$400666` is
  not named), `$400396`, `$1EFF6` (**already a map cell**), and
  `$400684`/`$400688`.
- callees: `$1CD00`, `$17CB8`, `$1BAB2`, `$1CC62`, `$13A98`, `$15884`,
  `$158AC`, `$15BD0`, `$25BAE`, `$2648C`, `$25C74`, `$12896`.
- why last: it is roughly forty cases over the drive-record type byte
  at `+$1F`, and it calls `$1CD00` from six of them. Converting it
  before `$1CD00` would mean converting both at once.
- note: the two bounce flags are read at the very end and negate the
  velocity. They are the routine's real output and the obvious witness.

## The one thing that needs the user

**A recording that goes through a tube**, for entry 5, and a movie
census for entry 4. `docs/reachability-census.md` says the next
recording worth making is "whatever reaches a state none of these do"
- all four existing ones stay on level 1 - so a tube run is exactly
that. Pass it as `MOVIE=<path> FRAMES=<span>`; `disasm replay --movie
M --no-verify <roms>` prints the span, and do not guess it.

Nothing else in this queue is blocked.

## Prerequisite naming work

These fall out of the entries above and can be done ahead of them:

- `records.h`: field names for `$4006A4` and `$4006A6` inside
  `struct sis_disp_pub` (entry 1).
- `tools/memmap.py`: cells for `$400697`, `$400699`, `$400760`
  (entry 4) and `$400666` (entry 6) — each needs an xref check first,
  because a map cell's base can be fiction.
- `$401650` (entry 4) and `$401482` (entry 3): check whether each is
  the start of an already-named array before adding anything.

## After the queue

- **`struct sis_t6g` dies with entry 5**, `struct sis_121b8` loses
  eleven of its fields across entries 1–4, and `struct sis_29cce`
  loses most of the rest with entry 6.
- **`sis_bc88` still takes `mem` and a `const struct sis_respawn *`**,
  purely to forward to `sis_rspawn`, whose machine form is
  `FUN_00025bae(record, sub)` — two arguments. Converting `$25BAE` is
  the board-wiring track, not this one, but it is what finally removes
  those two and the last casts in `w121b8.c` and `respawn.c`.
- **Rename the file last.** `src/proximity.c` was the working
  candidate, but confirm it against what the file actually holds once
  the queue is empty: by then it is a collision dispatch, a plane
  solver, a speed curve and two tile sweeps, and "proximity" may not
  be the honest name for that set.
