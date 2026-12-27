# Level-gated routines, and what the board gates can see of them

Three routines in the collision and hazard subtree return before
touching anything unless the level word holds a particular value. That
makes them invisible to a gate driven by attract, and it is why two of
the three have no `ab_sub` row and never will have one from a
free-running machine.

**This file used to be a cleanup queue for the port that now lives in
`old-ports/`.** Its table of redirects and costs described that port's
state and is gone: the current port was started over, so a "yes" in a
redirect column from then says nothing about today, and the costs it
recorded disagree with measurement (`$1BC88` was listed at 1.01x and
measures 0.97x, `$25DF6` at 1.19x and measures 1.07x). What is kept
below is what did not depend on that port: the ROM's own gates,
re-verified against the current C on 2026-12-26, and the instrument
behavior they drove.

## The gates

| routine | returns unless | where it is now |
|---|---|---|
| `$175C8`, the acid overlap test | the level word is 2 or 5 | `sis_acid_touch` in `src/acid.c`, from `$175D4` and `$175DE` |
| `$1881C`, what the marble stands on | the level word is 3 AND `sis_ram_760` is set | `sis_enemy_land` in `src/enemy.c` |
| `$1844A`, the type `$29` ticker | the same two | `sis_enemy_tick` in `src/enemy.c` |

Named rather than given as `file.c:line`, which is how all three read
until 2026-12-27 and how all three were wrong by then: the ports had
moved 7 to 10 lines without changing, and a reader checking one would
have landed in a neighbor. `make audit` binds the function name to the
address in its doc comment, so that pair is maintained by a gate and a
line number is maintained by nothing.

The last two share their gates because **both are the arm's**: `$186AC`
owns the latch and the level test, and an unarmed level answers without
reading a record. That is one fact and not two, which is worth saying
because the two routines are otherwise unrelated and an audit that
treats the pair as independent evidence is counting one gate twice.

## Planting does not need reach, but it does need the gate satisfied

`cycles_planted` calls a routine directly with chosen arguments, so a
routine no session enters can still be costed. What it could not do was
cost a routine that reads a gate out of the snapshot: its frames sit on
a level that fails all three tests above, so a row for any of them timed
the early return on both sides and reported a ratio of nothing against
nothing.

**That is fixed, and this file used to propose it as future work.** A
row can carry an `arm`, a list of cells written into the snapshot before
the call. `$259B4`'s row is the worked example, arming a slot count of 1
at `$400397` and status 3 at `$400030` so the status test at `$259D2`
falls through instead of skipping the body. Its comment carries the
teeth check that matters: removing either poke must drop the cost back
to about 379, because an arm that changes no cost is an arm that is not
arming anything.

So the three routines above are measurable without any recording, and a
missing row for one of them is now a row nobody has written rather than
a row nobody can write.

## When a row retires

`ab_sub` pairs calls at the ROM entry, so substituting a CALLER takes
its callees' entries with it: control still enters the callee, our side
reaches it as a C call inside ROM3, and there is nothing left to pair.
A row going to zero calls on a routine whose callers have landed is the
expected outcome and not a regression.

`docs/board-instruments.md` has the mechanism at length under "Why
ab_sub rows retire", including which instrument covers the code once the
row stops, and it is the place to read before concluding a quiet row is
a broken one.

## A flake worth watching

`test_machine`'s "1464a the drain registers the second descriptor"
failed once and did not reproduce: the same gate set passed immediately
afterward, and stashing the change under test left the failure gone and
the pass unchanged. `J_DESC1` is `$10720`.

**`test_machine.c` is no longer in `tests/`**, so there is nothing left
to watch for a second data point; the flake went with the port it
tested. Kept because the cell address is still good and a one-off
failure that was never explained is worth knowing about if the drain is
rebuilt.
