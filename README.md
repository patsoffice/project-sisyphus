# Sisyphus

A clean-room decompilation and recompilation of Atari's Marble Madness
(1984) for its original Atari System 1 hardware.

The end goals are a relocatable, buildable source tree that produces a
working Marble Madness cartridge, runnable on real System 1 boards, with
support for adding new levels.

## Clean-room policy

No copyrighted code or data lives in this repo. That means no ROM dumps,
no byte-exact reproductions of Atari's binaries, and no pasted
disassembly presented as source. Everything here is written from
observed behavior (gameplay, hardware docs, our own analysis) in our own
words and code. If you own an original board or MAME set, any dumps you
use for private comparison stay on your machine and out of version
control.

## Relationship to marble-love

[marble-love](https://github.com/magno73/marble-love) is an MIT-licensed
TypeScript reimplementation of Marble Madness built from ROM
disassembly, Ghidra analysis, and differential testing against MAME. We
treat it as a behavioral reference: where its structure or findings help
us write our own clean-room C/assembly, we borrow the ideas (never ROM
bytes), with credit. MIT terms are compatible with this repo's GPLv2,
and any adapted code keeps its attribution.

## Target hardware

- CPU: Motorola 68010 at 7.159 MHz. Display 336x240, 256 colors.
- Program ROM `$000000-$07FFFF` (512 KB). Work RAM `$400000-$401FFF`
  (8 KB).
- Never touch the Slapstic window `$080000-$087FFF`; any access arms
  the bank-switching chip.
- Kick the watchdog (`$880001`) regularly or the board resets.

See [project-skyhook](../project-skyhook) for the homebrew System 1
setup this toolchain is borrowed from, including the BIOS/cartridge
contract notes.

## Toolchain

A hermetic Nix flake provides `m68k-none-elf-gcc` 16.2.0 (bare metal, no
libc) on x86_64/aarch64 Linux and macOS. This currently requires an
environment that supports Nix; without it there is no toolchain.

`-m68010` is mandatory on every invocation: GCC's m68k backend defaults
to 68020 code, and 68020-only instructions trap on the 68010.

The shell also provides [Ghidra](https://ghidra-sre.org) for the 68010
disassembly and decompilation work. Anything you load into it (ROM dumps
and the like) stays on your machine and out of version control; only the
clean-room sources you write from its findings get committed.

## Emulation and testing

Emulation is [Phosphor](../phosphor-emulator), the sibling Rust-based
retro CPU emulator framework, which already runs Atari System 1 code
(see its use as the runtime and testbed in
[project-skyhook](../project-skyhook)). Phosphor lives in its own repo
with its own flake, so this flake provides no emulator packages: this
repo builds the cartridge images, Phosphor runs them. No TypeScript
anywhere in this project; host-side tooling is Python (already in the
shell) and C.

Repeatable headless checks live in `tests/phosphor/*.rhai` and run
under `make check-phosphor`. They drive the real Marble Madness ROMs
through `phosphor-script`, assert on memory and registers, and fail
on any nonzero script exit. No network is needed at test time.

Two make variables control the run, both overridable:

- `PHOSPHOR_SCRIPT`: the script runner, default `phosphor-script`
  on `PATH`. Build it once from the sibling checkout with
  `cargo install --path tools/script`.
- `MAME_ROMS`: the directory holding the `marblemadness` set

The runner stays out of this flake on purpose: the sibling repo
owns the emulator, its lockfile, and its binary, so this repo
takes only a path variable. A flake input stays an option for
later, if CI ever needs a pinned binary rather than a local one.

### Before committing

Run the full gates with a ROM dir and watch them pass:

```sh
make                    # cross build, warnings are errors
make check              # host unit tests, UBSan+ASan
make check-oracle       # ROM differential oracle
make lint-python        # ruff
make analyze            # GCC static analyzer
make check-phosphor MAME_ROMS=/path/to/roms

make lint-c             # cppcheck + clang-tidy, non-failing backlog
```

## References

Linked, not copied: these stay in their own repos and we cite them.

- [marble-love](https://github.com/magno73/marble-love): MIT-licensed
  TypeScript reimplementation and its public docs. Most relevant to us:
  [level header format](https://github.com/magno73/marble-love/blob/main/docs/level-header-format.md)
  (level descriptor layout, the basis for adding new levels),
  [hardware map](https://github.com/magno73/marble-love/blob/main/docs/hardware-map.md),
  [ROM layout](https://github.com/magno73/marble-love/blob/main/docs/rom-layout.md),
  and the [Slapstic prefetch side-channel finding](https://github.com/magno73/marble-love/blob/main/docs/findings/slapstic-prefetch-side-channel.md)
  (directly relevant to running on original hardware).
- [project-skyhook](../project-skyhook): sibling System 1 homebrew
  project this toolchain is borrowed from, including the BIOS/cartridge
  contract notes.
- [Phosphor](../phosphor-emulator): sibling emulator framework used as
  the runtime and testbed.

## Quick start

```sh
nix develop
m68k-none-elf-gcc -m68010 -ffreestanding -nostdlib -nostartfiles \
  -c test/smoke.c -o /tmp/smoke.o
m68k-none-elf-objdump -d /tmp/smoke.o
```

With [direnv](https://direnv.net) installed, the shell enters `nix develop`
automatically: run `direnv allow` once in this directory (`.envrc`
contains `use flake`).

```text
.
├── flake.nix   # dev shell + cross toolchain (m68k-none-elf)
├── flake.lock  # pinned nixpkgs (run `nix flake update` to move it)
├── .envrc      # direnv: auto-enter `nix develop`
├── nix/
│   └── toolchain.nix  # bare-metal m68010 GCC/binutils build
└── LICENSE     # GPLv2
```

## Status

Roughly one-third of the way to a working game. The tree
boots in Phosphor, and about 60 of the 344 ROM routines
Ghidra lists are ported to C, with a host-test harness of
about 1,475 checks under `make check`.

| Area | State | Next |
| Boot and cartridge | Done | Keep green |
| Slot update path | Mostly ported | 29CCE dispatcher, 121B8 |
| Display pipeline | Started | Builder chain, list builder |
| Sound | Triggers ported | Real driver delivery |
| Validation | Done | Keep green |
| Machines, levels, hardware | Open | Setup machines, new levels, board run |

Why one-third and not the tenth the function count suggests:
the finished work is the load-bearing kind (bootable image,
checksum pipeline, host-test harness, the whole slot update
path), and reusing existing assets removes the asset side
entirely (level data, graphics, and sound ROMs all come from
the originals). What inflates the remainder is integration
risk, not bulk: the display-list builder and sound driver
touch real hardware behavior the emulator barely exercises,
the master and setup machines are unmapped, and nothing has
run on a physical board, where Slapstic banking, the 6502
sound board, and interrupt timing can each hide a week of
work.

The critical path from here is the 121B8 subtree (unlocking
the per-frame game), then the 158F6/101E/1452
orchestration, then the display and sound seams, then a
full-game boot, then hardware. The T1 layers, the text
path, the respawn chain, and the $29CCE worker leaves are
done; after that the work
gets less predictable, so treat the one-third as a
midpoint with wide error bars rather than a schedule.

## License

Copyright (C) 2026. See [LICENSE](LICENSE).

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation; either version 2 of the License, or (at your option)
any later version. See [LICENSE](LICENSE) for the full text.
