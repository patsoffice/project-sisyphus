# Marble Madness ROM map (MAME `marble` set)

Findings only. Nothing ROM-derived is committed. Regenerate the
working images any time with `python3 tools/roms.py`, which
CRC-checks the chips before interleaving them into `atari-assets/`:
`program.bin` and `slapstic.bin` slices, plus the unified
`marble_program.bin` (`0x88000` bytes: BIOS at `0x00000`, cart at
`0x10000`, Slapstic ROM at `0x80000`, gaps zero-filled, same layout
as marble-love's prep script). Import the unified image in Ghidra
as raw binary, `68000:BE:32:default`, base address `0x0`.

## 68010 program: `$10000-$2FFFF` (128KB)

Four even/odd 16KB chip pairs, even chip high byte, odd chip low
byte. One checksum directory entry covers the whole range
(`$10000-$2FFFE`, `$4000` pairs, flags `1`).

| Range | Even (high) | Odd (low) |
|---|---|---|
| `$10000-$17FFF` | `136033.623` | `136033.624` |
| `$18000-$1FFFF` | `136033.625` | `136033.626` |
| `$20000-$27FFF` | `136033.627` | `136033.628` |
| `$28000-$2FFFF` | `136033.229` | `136033.630` |

`$10000` holds `JMP $100A8` (main entry); `$10006` holds the VBLANK
jump. Handler slots, checksum format, and the cartridge contract are
in [project-skyhook](../project-skyhook)'s `docs/system1-bios.md`,
traced from this same set.

### Tables inside the program ROM

`tools/memmap.py` is the authority and the generated `build/memmap.h`
is what the C reads; this table is the human index, and it was BEHIND -
these five went into the map while routines were being substituted and
none of them reached this file until someone asked.

Each was found the same way: the routine loads it with `movea.l #imm`,
so the address is the ROM's own operand rather than anything inferred.
A length given as an indexing reach is the furthest index any caller
passes, not a measured extent.

| Cell | Address | Len | Read by | What |
|---|---|---|---|---|
| `sis_awarddelta` | `$23CD4` | `$22` | `$285C2` | score deltas, one word per award index; bounded by `sis_awardlong` starting `$22` later |
| `sis_awardlong` | `$23CF6` | `$40` | `$285DE` | award longs copied to a player's `+$D4`; sixteen, the indexing reaching 15 |
| `sis_solidmap` | `$24496` | `$20` | `$1949C` | the 16-word collision grid, one bit per column; both coordinates range-checked to `0..$F` first |
| `sis_stepx` | `$244B6` | `$20` | `$19984` | x deltas indexed by a t789 record's `facing`, shifted left 8 before use |
| `sis_stepy` | `$244D6` | `$20` | `$1999C` | y deltas for the same index; `sis_stepx` ends exactly where this begins |

`sis_olist` at `$4001DC` went in at the same time and is work RAM, not
ROM: 31 records on a `$0E` stride, which is `struct sis_extent_head`.
Its pointer table `sis_idmap` is ROM at `$1F0E2`.

A base that turns out to be INSIDE an existing cell is not a new entry.
`$401890`, the nine t789 records, was `sis_cells + $DF4`; the overlap
check refused it as a cell of its own, which is how that was settled.

THAT HELD UNTIL THE CELL WAS SPLIT. `sis_cells` was one 4492-byte entry
covering SIX record arrays at once, so every one of them was an offset
off it. Naming them meant replacing that entry with the six rather than
nesting inside it, and `$401890` is `sis_t789rec` now. The rule is
unchanged and so is the remedy: shrink or split the span, never nest.

## Rest of the set

- Audio CPU (6502): `136033.421` at `$8000`, `136033.422` at `$C000`.

## Slapstic-banked ROM: `$080000-$087FFF` (32KB in 4 banks)

The window `$080000-$081FFF` mirrors one 8KB bank across
`$080000-$087FFF`. Chip 103 boots to bank 3; game code swaps banks
through the Slapstic FSM. `tools/roms.py` interleaves `136033.107`
(high) and `136033.108` (low) into `atari-assets/slapstic.bin`
without banking, so each bank sits at image offset bank * `$2000`.
Bank 3 is the reset view. The [prefetch side
channel](https://github.com/magno73/marble-love/blob/main/docs/findings/slapstic-prefetch-side-channel.md)
is why static reads and live reads can disagree here: trust the FSM
trace over the flat image when they differ.
- Gfx planes: `136033.137` through `136033.146` (bank 1),
  `136033.149`, `136033.151`, `136033.153` (bank 2, no plane 3 chip).
- PROMs: `136033.118` (remap), `136033.119` (color).
- Motherboard (from `atarisy1.zip`, not the game set): BIOS
  `136032.205/.206` (TTL rev 2; rev 1 is `.105/.106`), alpha ROM
  `136032.104/.107`, PROMs `136032.101/.102/.103`.
