# Display-builder chain behind $1BAB2: enumeration and port diff

Surveyed 2026-12-08 for the tnb slice planning. Every call edge
below was verified against live disassembly of the staged
`atari-assets/marble_program.bin` image
(`m68k-none-elf-objdump -b binary -m m68k`), not taken on trust
from the decompile text. Static `jsr`/`bsr` only; computed calls
(`jsr (a0)`, jump tables) are noted where the inventory already
documents them.

## Core chain (transitive callees of $1BAB2)

THE PORT COLUMN WAS REWRITTEN ON 2026-12-21 FOR THE FIRST FIVE ROWS.
Each of them named a routine in `src/phys.c`, and each of those was a
SECOND port of its address - written against the same disassembly as the
substituted one, onto a `struct sis_pstate` and a `struct sis_wtables`
instead of the display block and `sis_cells`. All five are retired;
`src/phys.c` and `src/phys.h` carry the citations. The addresses and the
verified call edges are unchanged, which is the point: the survey below
was right about the chain and wrong only about which C was living it.

| Function | Callees (verified) | Port | Notes |
|---|---|---|---|
| `$1BAB2` | `$1BB50`, `$1CABA` (cond) | `sis_rbab2` (respawn.c) | root |
| `$1BB50` | none (leaf) | `sis_pubsplit` (slots.c) | - |
| `$1CABA` | none (leaf) | `sis_rcaba` (respawn.c) | table reads only, no calls |
| `$1CC62` | `$1CABA` (cond) | `sis_rground` (respawn.c) | ground sibling |
| `$1B9CC` | `$1BAB2` | `sis_rscroll` (respawn.c) | scroll sibling |
| `$1BB08` | `$1BB50` | UNPORTED (slice A) | X/Y publish only, no Z, no rebuild |
| `$1BB28` | `$1BB50` | `sis_pubrec` (slots.c, T1a) | - |
| `$13334` | `$1D06A`, `$26B66` | `sis_pubreq` (T1a) | - |
| `$1D06A` | none (leaf) | `sis_emitpen` (T1a) | - |
| `$26B66` | none (leaf) | `sis_qpush` (T1a) | - |
| `$1C014` | `$1C61E` x2 | `sis_orient` | - |
| `$1C61E` | none (leaf) | folded into `sis_orient` | etable interpolation inline |
| `$1281C` | `$264AA` | `sis_gate` | - |
| `$264AA` | `$177F8` x2 | `sis_sight` | - |
| `$177F8` | none (leaf) | `sis_177f8` | - |
| `$1B12A` | - | ported (T1a, extent box) | - |
| `$1A80A` | - | ported (T1a, overlap) | - |
| `$12F44` | - | ported (T1a, record control) | - |
| `$25B40` | - | `sis_windrose` | - |
| `$1C676` | - | ported (slots.c presupport) | support sibling |
| `$12886` | - | ported (slots.c velocity swap) | anti-tunnel sibling |
| `$1B5A6`/`$1B5B4`/`$1B5C2` | - | ported (slots.c bounce) | - |
| `$26F3E` | builder switch | `sis_build` (display.c) | the builder itself |
| `$1A8D2` | - | `sis_emit_sprite` | - |
| `$1A7A8` | - | ported (olist.c) | list sort pass |
| `$1A668` | - | ported (tile.c decoder) | - |
| `$16F6C` | - | ported (tile.c painter) | - |
| `$1344C` | - | ported (tile.c uploader) | `$19`-path GUI check stays open |
| `$253BC` | none (leaf) | ported (slots.c snapshot) | - |
| `$2648C` | - | ported (t6g.c publish) | - |
| `$1BC88` | - | ported (t6g.c slot swap) | - |
| `$1CD00` | - | ported (t6g.c projection) | - |
| `$15D10` | - | ported (slots.c nearest) | - |
| `$160D4` | - | `sis_retarget` | - |

## Unported feeders (callers and siblings that drive the chain)

| Function | Verified callees | Known static callers | Slice |
|---|---|---|---|
| `$1BBAA` | none (leaf) | `$251DE` | B: slot-loop guard leaf |
| `$17934` | `$1BB50` x2, `$1CC62` x2, `$17CB8` x2 | `$251DE` | C: publish-ground-proximity worker |
| `$13068` | `$13334` x3, `$132E0` x2, computed tails | `$12FD0` | D: publish-request driver |
| `$132E0` | none (leaf) | `$13068` x2 | D: request cursor leaf (in-slice) |
| `$150D0` | `$264AA` | `$14BCE`, `$14C46` | E: sight drivers |
| `$19E42` | `$264AA` (plus an unlisted tail past `$19F02`, confirm in-slice) | `$19BAA`, `$19A40` | E: sight drivers |
| `$19A40` | `$19E42`, `$18E6C`, `$158AC` | `$19BAA` | E: spawner-sight worker (in-slice) |
| `$19BAA` | `$19A40`, `$13A98`, `$18F46`, `$1BB08`, `$1CC62`, `$19E42`, `$158AC` | `$10FCE` | F: per-frame display worker, after A and E |

`$1BB08` static caller sites: `$14966`, `$14BCE`, `$14C46`,
`$15148`, `$17346`, `$19BAA` (six sites, so the leaf vectors
should cover the shared-word shapes each caller relies on).

## Deliberately out of scope

- `$121B8` (the per-frame marble worker), `$29CCE`, `$253EC`
  (mode switch), `$251DE` (player loop), `$25E7C`/`$25DF6`
  (mode-character tail): upstream drivers or separate workers,
  tracked by their own slices.
- `$1A444`/`$1A9CC`/`$1AA38`/`$1AD54`/`$1ACE0` (bank-window
  upload path): display-adjacent but not publish-chain; needs
  its own survey before slicing.
- `$150D0`/`$19E42` sit upstream of `$264AA`, not behind
  `$1BAB2`; they land in slice E only because the ported
  `$1281C` is their only covered sibling and the slice keeps
  every `$264AA` driver in one place.
