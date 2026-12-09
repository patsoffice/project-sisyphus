# s2n parity checklist baseline

Recorded 2026-12-08 against the real marble set over
`MAME_ROMS=~/ws/mame-runtime/roms`, one fresh boot per scenario.
Each scenario reran at least twice byte-identical before pinning,
so every value below is determinism-checked, not single-sampled.

The checklist scripts live in `tests/phosphor/s2n_*.rhai`. Each
checks the same four items: frame counters (script frame count,
the `$400014`/`$400016` VBLANK pair, the `$4003F0` pacer pass
counter), frame triplets (sight cursor `$40074E`, live triplet
count, parity word `$400988`, player-0 status), the sound command
log (`$FE0000` latch writes as count plus order hash), and a clean
trap word (no exceptions).

## Attract (`s2n_attract.rhai`, 1800 frames, no inputs)

| Check | Value |
|---|---|
| frames | 1800 |
| `$400014` / `$400016` | 1 / 1 (pair agrees) |
| `$4003F0` | 162 |
| cursor | `$400050`, 4 live triplets |
| parity `$400988` | 0 |
| player 0 status | 1 |
| sound log | 1663 writes, hash 822828744 |
| exceptions | 0 |

## Coined no-input roll (`s2n_coined.rhai`, coin at 700, start at 823, hands off to 1403)

| Check | Value |
|---|---|
| frames | 1403 |
| `$400014` / `$400016` | 0 / 0 (pair agrees) |
| `$4003F0` | 128 |
| cursor | `$400050`, 4 live triplets |
| parity `$400988` | 0 |
| player 0 status | 1 |
| sub-state `$400391` | 0 (start arc closed) |
| marble x | 140 (spawn) |
| trackball mirror `$4000D4` | 0 |
| sound log (post-start window) | 596 writes, hash 857050229 |
| exceptions | 0 |

## Scripted movement (`s2n_movement.rhai`, coin, start, +X/-Y drive over frames 900-1020, release to 1477)

| Check | Value |
|---|---|
| frames | 1477 |
| `$400014` / `$400016` | 0 / 0 (pair agrees) |
| `$4003F0` | 57 |
| cursor | `$400050`, 4 live triplets |
| parity `$400988` | 0 |
| player 0 status | 1 |
| marble x | 141 (one pixel off spawn) |
| marble velocity long | 44891 |
| trackball mirror `$4000D4` | 0 (game never polls in this state) |
| sound log (release window) | 479 writes, hash 49441095 |
| exceptions | 0 |

## Notes

- `reset` between phases is banned: a reset machine skips
  self-test, so later timing shifts against fresh-boot pins.
  Each script boots its own machine instead.
- The attract sound log at 600 frames is 380 writes with hash
  678103577; the 1800-frame pin above supersedes it.
- Gameplay entry stays an open question: the coin plus start arc
  parks the marble at spawn and rejoins attract, and scripted
  trackball input never reaches the marble. The movement pins
  record that behavior; they do not bless it.
