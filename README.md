# Sisyphus

A decompilation-derived reimplementation of Atari's Marble Madness
(1984) for its original Atari System 1 hardware, written from
disassembly analysis and live emulator observation in our own code.

The end goals are a relocatable, buildable source tree that produces a
working Marble Madness cartridge, runnable on real System 1 boards, with
support for adding new levels.

## Reimplementation policy

No copyrighted code or data lives in this repo. That means no ROM dumps,
no bulk reproductions of Atari's binaries, and no pasted disassembly or
decompiler output presented as source. Everything here is our own code
and prose, written from disassembly analysis, hardware docs, and live
emulator observation. The same contributors read the disassembly and
write the port, so the project claims no clean-room separation in the
legal sense of that term.

Short factual excerpts are findings, not reproductions: ROM addresses,
isolated byte values quoted for identification, and behavior
descriptions in our own words. Bulk table data, ROM text strings, and
verbatim code or data sequences stay out. If you own an original board
or MAME set, any dumps you use for private comparison stay on your
machine and out of version control.

The working theory is the standard one for such projects, stated as
intent rather than legal advice: behavior, facts, and hardware
interfaces are not protectable expression, and studying lawfully held
copies to write an interoperating reimplementation is fair use. The
`make audit` tripwire enforces the mechanical half: no pasted tool
output, no unlisted binaries, no reference code.

## Relationship to marble-love

[marble-love](https://github.com/magno73/marble-love) is an MIT-licensed
TypeScript reimplementation of Marble Madness built from ROM
disassembly, Ghidra analysis, and differential testing against MAME. We
treat it as a behavioral reference: its outputs check our work, while
its code and comments are never ported, quoted, or pasted here. No
reference code has been adapted into this tree; if that ever changes,
the adapted code keeps its MIT attribution. MIT terms are compatible
with this repo's GPLv2.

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
sources you write from its findings get committed.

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

Two hooks keep the gates blocking; install both once per
checkout with

```sh
ln -s ../../tools/githooks/pre-commit .git/hooks/pre-commit
ln -s ../../tools/githooks/pre-push .git/hooks/pre-push
```

The pre-commit hook runs the fast hermetic gates
(`lint-python`, `audit`, `analyze`), so a commit with ruff
findings cannot land. The pre-push hook runs the full suite
(cross build, `check`, `check-oracle`, `check-phosphor` with
`MAME_ROMS` or the default ROM dir), so a red suite cannot
leave the machine. A leg whose tooling or ROMs are missing
skips itself with a warning.

Run the full gates with a ROM dir and watch them pass:

```sh
make                    # cross build, warnings are errors
make check              # host unit tests, UBSan+ASan
make check-oracle       # ROM differential oracle
make lint-python        # ruff
make audit              # provenance tripwires
make analyze            # GCC static analyzer
make lint-c             # cppcheck + clang-tidy, fail on new findings
make check-phosphor MAME_ROMS=/path/to/roms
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

Two thirds of the way by routine count. The tree boots in
Phosphor, and 146 of the cartridge's 221 ROM routines are
ported to C, 138 of them ROM-verified against the board, with
a host-test harness of about 3,817 checks under `make check`
and 134 ROM differentials under `make check-phosphor`.
Ghidra's inventory also lists 119 motherboard BIOS routines
below `$10000`; eleven are modelled in `src/bios.c` and none
are counted here, since that seam is not work the cartridge
owes.

Nothing in that count is partial: `$10504`, the round-setup
driver and the largest routine ported so far at 768
instructions, is complete across all five of its phases.

By code volume the remainder is smaller than the routine
count suggests: 47,325 of the cartridge's 72,744 bytes of ROM
code are ported, leaving 25,419. The C runs about 1.59x the
ROM it replaces, so the rest should compile to roughly 40K
against 56K free -- which fits, but the free space is
fragmented into eleven gaps by the checksum layout and the
largest is 16K, so placement will get tighter than the total
implies.

The cartridge is compiled at `-Os`. At `-O2` the expansion was
about 2.6x and the image had filled 122K of 128K with 40% of
the routines ported, which would not have left room for the
rest. Frame timing on a real 68010 is unmeasured either way.

| Area | State | Next |
|---|---|---|
| Boot and cartridge | Done | Keep green |
| Slot update path | Mostly ported | Gameplay integration |
| Display pipeline | Builder and seeder verified | Board behaviour |
| Sound | Triggers ported | Real driver delivery |
| Validation | Done | Keep green |
| Machines, levels, hardware | Open | Setup machine, master FSM, cold boot |

Why two fifths and not the tenth the function
count suggests:
the finished work covers the foundations (bootable image,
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

The critical path from here is the 11452/11654 setup machine, then the 1101E master FSM
and the 1464A cold boot, then the sound driver, then a
full-game boot, then hardware. The 121B8 subtree, the
158F6 dispatch, the display-list builder and cursor seeder,
the setup pair, the T1 layers, the text path, the respawn chain, and the
$29CCE worker leaves are done; after that the work gets
less predictable, so treat the two fifths as a midpoint
with wide error bars rather than a schedule.

The image constraint that forced the `-Os` move is worth
knowing about: `sys1.ld` places each object in a chunk sized
to fit between the four checksum fixup words, so free space
is fragmented rather than contiguous, and a new translation
unit needs a chunk dealt to it. `round.o` moved once and
`$10504` is split across two objects from when space was
tight; with 56K free that pressure is off for now.

## License

Copyright (C) 2026. See [LICENSE](LICENSE).

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation; either version 2 of the License, or (at your option)
any later version. See [LICENSE](LICENSE) for the full text.
