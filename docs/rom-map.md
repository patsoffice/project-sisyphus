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
