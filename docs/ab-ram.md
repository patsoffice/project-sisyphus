# Side-by-side work RAM diff

`make check-ab` runs our cartridge beside the real one and compares
work RAM. It is the only check that drives two machines: `--machine`
binds the real set and `tests/phosphor/ab_ram.rhai` opens
`build/romset` itself, so one invocation holds both.

Recorded 2026-12-13 against `MAME_ROMS=~/ws/mame-runtime/roms`.

## Why work RAM and not a call trace

The obvious A/B is "do both machines call the same routines". That is
blocked, and not by Phosphor - it is blocked on a name-to-address map
that does not exist.

Only about half our ports carry their ROM address in the symbol name.
`sis_13ee6` does; `sis_hitbox`, `sis_freescan` and `sis_ghoststep` do
not. A symbol scan finds 105 address-named ports against 217 ported
routines, and `tools/coverage.py` cannot supply the remainder: it
scans whole files for cited `$XXXXX` addresses, so it knows THAT an
address is ported, not which C function is its subject.

Work RAM needs no map. Both machines use identical addresses, so a
cell is a cell on both sides, and a difference names its own location.

## Reading the report

Two counts matter more than the percentage.

**blank-ours** is a difference where the real machine holds a value and
we hold zero. That is the common case and it is a worklist, not a
fault: our cartridge dispatches two master states and reaches a
fraction of the frame.

**Cells where both are non-zero and disagree** are the interesting
kind. Those mean a wrong value rather than a missing one, and the
script lists them individually because that is what would catch a bad
port. At the recorded baseline there are nine, and several are
expected - `$4003F0` is the pacer heartbeat and `$400014`/`$400016`
the VBLANK pair, which differ because main's loop is not the ROM's.

## Agreement can be vacuous

A region where both sides are all-zero agrees 100% and proves nothing.
This is why the report prints a live byte count per region: at frame
1800 the foe, ghost and `36 x $10` tables agree perfectly and are
almost entirely dead on both machines. Read those lines as "no
evidence" rather than "correct".

`$401C28` upward is excluded from the verdict outright. Our `.bss` and
stack live there, so those bytes answer a different question on each
machine.

## The anchor

Frame 1800 in attract with no inputs, the same anchor
`docs/s2n-baseline.md` establishes as deterministic. Both machines are
asserted to be at the same frame before anything is compared, so a
difference cannot be a timing artifact.

## Baseline

| region | agree | differ | blank-ours | live-real |
| --- | --- | --- | --- | --- |
| control words `$400000` | 75% | 6/24 | 4 | 7 |
| player slots `$400018` | 73% | 122/452 | 121 | 133 |
| collision boxes `$4001DC` | 21% | 341/436 | 341 | 341 |
| FSM block `$400390` | 50% | 55/112 | 48 | 57 |
| control `$400400` | 75% | 347/1420 | 345 | 364 |
| text records `$40098C` | 83% | 4/24 | 2 | 2 |
| marbles `$4009A4` | 100% | 0/248 | 0 | 1 |
| 25 x `$56` `$400A9C` | 83% | 351/2150 | 351 | 375 |
| foes `$401302` | 100% | 0/384 | 0 | 3 |
| ghosts `$401482` | 100% | 0/462 | 0 | 6 |
| 36 x `$10` `$401650` | 100% | 0/576 | 0 | 0 |
| 9 x `$28` `$401890` | 100% | 0/360 | 0 | 8 |
| 10 x `$38` `$4019F8` | 100% | 0/560 | 0 | 9 |

5982 of 7208 counted bytes agree (82%), 1306 live on the real machine.

The script's `FLOOR` is 78%. It is a regression guard, not a target:
a drop means our cartridge stopped filling something it used to fill.
Raise it as wiring lands.

## What the baseline points at

`$4001DC` is the weakest region at 21%, and every one of its 341
differing bytes is blank on our side. It holds collision boxes: a
stride-14 record of six bound words, pre-filled with `$7FFF` for "no
box". The filler is `$1B12A`, ported as `sis_hitbox`, caught in the
act by a write watchpoint at `$1B58A` and `$1B592`.

Nothing constructs a `struct sis_hitbox` anywhere in `src/board.c` or
`src/board_rsp.c`, so that routine is ported, has no board context,
and has no decline counter - which is exactly the class of gap this
tool exists to find. The pending record covers `$10FCE`'s arms and the
decline counters cover the five remaining null sub-contexts; a ported
routine with neither was invisible to every check before this one.
