# Display-builder chain behind $1BAB2: enumeration and port diff

Surveyed 2026-12-08 for the tnb slice planning. Every call edge
below was verified against live disassembly of the staged
`atari-assets/marble_program.bin` image
(`m68k-none-elf-objdump -b binary -m m68k`), not taken on trust
from the decompile text. Static `jsr`/`bsr` only; computed calls
(`jsr (a0)`, jump tables) are noted where the inventory already
documents them.

## Core chain (transitive callees of $1BAB2)

**THE PORT COLUMN IS GONE, AS OF 2026-12-27.** It named a function and
a file for each address, and every file it named - `slots.c`,
`display.c`, `olist.c`, `tile.c`, `t6g.c`, `respawn.c`, `phys.c` - has
since been deleted with the port that held them. A column of paths that
do not exist is worse than no column, because each cell reads like
somewhere to go and look. For what is substituted today, read
`build/redirects.txt` or `make frontier`; both are generated, so neither
can drift from the tree the way this table did.

The addresses and the verified call edges are unchanged, which is the
point: the survey was right about the chain and wrong only about which C
was living it, twice now.

| Function | Callees (verified) | Notes |
|---|---|---|
| `$1BAB2` | `$1BB50`, `$1CABA` (cond) | root |
| `$1BB50` | none (leaf) | - |
| `$1CABA` | none (leaf) | table reads only, no calls |
| `$1CC62` | `$1CABA` (cond) | ground sibling |
| `$1B9CC` | `$1BAB2` | scroll sibling |
| `$1BB08` | `$1BB50` | X/Y publish only, no Z, no rebuild |
| `$1BB28` | `$1BB50` | - |
| `$13334` | `$1D06A`, `$26B66` | - |
| `$1D06A` | none (leaf) | - |
| `$26B66` | none (leaf) | - |
| `$1C014` | `$1C61E` x2 | - |
| `$1C61E` | none (leaf) | etable interpolation inline |
| `$1281C` | `$264AA` | - |
| `$264AA` | `$177F8` x2 | - |
| `$177F8` | none (leaf) | - |
| `$1B12A` | - | - |
| `$1A80A` | - | - |
| `$12F44` | - | - |
| `$25B40` | - | - |
| `$1C676` | - | support sibling |
| `$12886` | - | anti-tunnel sibling |
| `$1B5A6`/`$1B5B4`/`$1B5C2` | - | - |
| `$26F3E` | builder switch | the builder itself |
| `$1A8D2` | - | - |
| `$1A7A8` | - | list sort pass |
| `$1A668` | - | leaf; A/B agrees on all 32 live calls |
| `$16F6C` | `$1A668`, `$2FFB8`, `$2FF40` | tile-stream walk stays open: open bus |
| `$1344C` | - | `$19`-path GUI check stays open |
| `$253BC` | none (leaf) | - |
| `$2648C` | - | - |
| `$1BC88` | - | - |
| `$1CD00` | - | - |
| `$15D10` | - | - |
| `$160D4` | - | - |

## Feeders (callers and siblings that drive the chain)

**Seven of these eight are substituted now**, which is why the heading
no longer says "unported": `$17934`, `$13068`, `$150D0`, `$19E42`,
`$19A40`, `$19BAA` and `$132E0` have all landed, and only `$1BBAA` is
still Atari's, sitting on the frontier as a routine our C enters. The
slice letters are kept as the planning record they were; they do not
describe work outstanding.

| Function | Verified callees | Known static callers | Slice |
|---|---|---|---|
| `$1BBAA` | none (leaf) | B: slot-loop guard leaf |
| `$17934` | `$1BB50` x2, `$1CC62` x2, `$17CB8` x2 | C: publish-ground-proximity worker |
| `$13068` | `$13334` x3, `$132E0` x2, computed tails | D: publish-request driver |
| `$132E0` | none (leaf) | D: request cursor leaf (in-slice) |
| `$150D0` | `$264AA` | E: sight drivers |
| `$19E42` | `$264AA` (plus an unlisted tail past `$19F02`, confirm in-slice) | E: sight drivers |
| `$19A40` | `$19E42`, `$18E6C`, `$158AC` | E: spawner-sight worker (in-slice) |
| `$19BAA` | `$19A40`, `$13A98`, `$18F46`, `$1BB08`, `$1CC62`, `$19E42`, `$158AC` | F: per-frame display worker, after A and E |

`$1BB08` static caller sites: `$14966`, `$14BCE`, `$14C46`,
`$15148`, `$17346`, `$19BAA` (six sites, so the leaf vectors
should cover the shared-word shapes each caller relies on).

## Deliberately out of scope

- `$121B8` (the per-frame marble worker), `$29CCE`, `$253EC`
  (mode switch), `$251DE` (player loop), `$25E7C`/`$25DF6`
  (mode-character tail): upstream drivers or separate workers,
  tracked by their own slices. FOUR OF THESE SIX HAVE SINCE LANDED
  from those other slices, `$121B8`, `$251DE`, `$25E7C` and `$25DF6`,
  which is what "tracked by their own slices" was for. `$29CCE` and
  `$253EC` are Atari's, `$29CCE` on the frontier below `$121B8`.
- `$1A444`/`$1A9CC`/`$1AA38`/`$1AD54`/`$1ACE0` (bank-window
  upload path): display-adjacent but not publish-chain; needs
  its own survey before slicing. Three are substituted now
  (`$1A444`, `$1A9CC`, `$1AA38`); `$1AD54` and `$1ACE0` are not, and
  `$1AD54` is the top-ranked candidate `make candidates` prints.
- `$150D0`/`$19E42` sit upstream of `$264AA`, not behind
  `$1BAB2`; they land in slice E only because the ported
  `$1281C` is their only covered sibling and the slice keeps
  every `$264AA` driver in one place.
