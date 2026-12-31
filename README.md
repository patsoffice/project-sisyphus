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

### Where a format is committed and its contents are not

The rule above draws its line at bulk data, which answers most cases.
One case it does not answer is a small bytecode language, where the
instruction set is behavior and the programs written in it are content.
`src/scriptdata.h` is the first of these: nineteen instructions and
their operand widths, read off what the interpreter does, plus the
control-flow shapes the shipped scripts are built from. That is a
description of how the game behaves, in our words, and it is committed.

The scripts themselves are not. Where each object stands, how long it
waits, and which level arms it is level data, so `tools/scriptgen.py`
writes it into `atari-assets/` with everything else that may never be
committed, and `src/scriptdata.c` is the committed wrapper that
includes it. The same split as `tools/romdata.py`, drawn one layer
higher: there, the record type was ours and the table was Atari's; here,
the language is ours and the programs are Atari's.

Two things keep this from becoming a loophole:

- **The committed half must be a vocabulary, not a transcription.** A
  macro per instruction and a macro per repeated shape is a description
  of the format. A macro per script, or a shape invented to fit one
  script, would be the data wearing the format's clothes. Only shapes
  with more than one user get a name, which is why eight of the fourteen
  sequences have no macro at all.
- **Nothing in the committed half carries content.** It holds no
  positions, no timings and no addresses from the stream. Strip
  `atari-assets/` and what remains compiles to nothing: the header
  declares the layout, and every byte comes from the generated file.

This is a judgment about where behavior ends and expression begins, not
a mechanical test, so it is written down here to be argued with rather
than reapplied by analogy. A new case gets its own paragraph.

## Relationship to marble-love

[marble-love](https://github.com/magno73/marble-love) is an MIT-licensed
TypeScript reimplementation of Marble Madness built from ROM
disassembly, Ghidra analysis, and differential testing against MAME.

**It WAS a pinned submodule at `reference/marble-love` and it is gone.**
Over the life of the port it prompted a handful of ROM checks and
supplied nothing that Ghidra and Phosphor did not have to confirm
anyway, so it was not carrying its keep. Notes under `docs/` that credit
it for a lead stand on the ROM verification done at the time, not on the
citation.

**No reference code has ever been adapted into this tree**, and the rule
outlives the checkout: read such a project's docs and vectors as the
QUESTION, never the answer. Verify in Ghidra and Phosphor, write all C
from that verification, and never port its code, quote its comments or
paste from it. If that ever changes, the adapted code keeps its MIT
attribution; MIT terms are compatible with this repo's GPLv2.

## Target hardware

- CPU: Motorola 68010 at 7.159 MHz. Display 336x240, 256 colors.
- Program ROM `$000000-$07FFFF` (512 KB). Work RAM `$400000-$401FFF`
  (8 KB).
- The Slapstic window is `$080000-$087FFF`, where an access drives the
  bank-switching FSM. This is a fact about the board and NOT a
  constraint on the C: the chip is transparent to us, a banked read is
  an ordinary read, and no port has been blocked by it. See
  `docs/hw-seam-audits.md`.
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
  on `PATH`. Build it once from inside the sibling phosphor checkout
  with `cargo install --path tools/script`, a path in THAT repo and not
  in this one, which has no `tools/script`.
- `MAME_ROMS`: the directory holding the `marblemadness` set

The runner stays out of this flake on purpose: the sibling repo
owns the emulator, its lockfile, and its binary, so this repo
takes only a path variable. A flake input stays an option for
later, if CI ever needs a pinned binary rather than a local one.

## Booting the cartridge

Everything above tests routines in isolation. This section is about
the other question: does the cartridge actually *run* on a board,
and how do we know?

### What a boot consists of

Our cartridge is not a standalone program. It is a daughterboard in
a real Atari System 1, and the motherboard BIOS is in charge first.
A cartridge set is the real `marble.zip` with only
the eight program chips replaced by ours; the BIOS, the Slapstic,
the graphics and colour PROMs are copied over untouched, and
`atarisy1.zip` goes along for the BIOS image. Every copied entry
is size- and CRC-checked against the driver's entry list first,
so a wrong or tampered set aborts naming the entry and both
CRCs. `make check-roms` runs that check alone, and the boot
gates run it first, because they open our set with `--no-verify`.
So a boot is:

1. The BIOS powers on and runs its own self test, which takes about
   245 frames. It checksums our cartridge against the directory at
   `$10080` and refuses to run a cartridge that fails.
2. It looks for a `JMP` opcode (`$4EF9`) at `$10054` and calls what
   it finds as a cartridge self-test hook. We supply one: `$1ACE0`,
   the banked ROM checksum, through `sis_board_selftest`. The BIOS
   calls it at frame 27 and reads its answer at `$3DFC` - see
   `src/crt0.S` and bead `v12o` for why declining was not the
   neutral position it looked like.
3. It hands off to our entry in the cartridge's own jump table at
   `$10000`, which leads to `crt0`: stack at `$401F00`, watchdog
   petted, `.data` copied, `.bss` zeroed, interrupts unmasked,
   `main`.
4. `main` runs the cold-boot init `$1464A` once through
   `sis_board_boot`, then paces on the VBLANK tick forever.

**There are two jump tables and they point opposite ways.** The one
at `$10000-$10053` is ours: it is how the BIOS chains *into* the
cartridge for the entry point and the VBLANK handler. The one at
`$100-$257` is the BIOS's: 28 dense `JMP xxx.L` trampolines in BIOS
ROM, the published ABI a cartridge calls *out* through. Atari could
move `$2572` between BIOS revisions because every cartridge called
`$142`. We do the same - see `src/biosabi.h`.

### Calling the BIOS instead of reimplementing it

The port models or stages the BIOS services in portable C so the
host tests can run on x86 with no 68k BIOS. That is right for the
host and wrong for the cartridge, where the real BIOS is sitting in
ROM: a staged blit that nobody performs draws nothing.

So the staging functions keep their record on both targets - every
host vector and board differential still asserts the same thing -
and under `#ifdef __m68k__` they also call the real service through
`bios_perform` in `src/biosabi.S`. Every argument layout that shim
uses was pinned by a board differential first.

One asymmetry worth knowing: `$2A24` does both of its halves
itself, so on the cartridge `bios_register` must *not* also model
the slot registration or the descriptor would take two slots. The
`#ifdef` there replaces the model rather than adding to it.

### Data the cartridge carries verbatim

Some of the cartridge is not code. Pointer tables, record blobs and
string tables are reached by computed base-plus-index, so there is
nothing to port - the bytes *are* the behaviour - and they must sit
at the address the ROM put them.

`tools/dualrun.py` measures which runs those are; seven of them,
54713 bytes. `tools/extents.py` cuts the ones we need out of the
staged image into `atari-assets/` (gitignored, so no dump enters the
repo), `src/cartdata.S` includes them, and `sys1.ld` places each at
its own absolute address.

Only the runs the port actually reads are reserved, and that is not
frugality for its own sake: our code is 82 KB against the ROM's 72,
so reserving all seven leaves 76 KB for 83 KB of code and does not
fit. Reserving the one the cold boot needs leaves 98 KB and fits
with about 15 KB spare. **Watch that slack** - when it runs out the
answer is ROM3 at `$30000-$3FFFF`, which needs sockets stuffed and
emulator support, so it is a real decision and not a free one.

Two consequences for the memory map:

- `.data`/`.bss` live at `$401C48`, not `$400000`. Work RAM is 8 KB
  shared with the BIOS and the game's own cells fill it from the
  bottom; the record block `$1A444` clears runs to `$401C47`. A
  linker default of `$400000` put `vblank_count` on the first
  scroll word, which both `$1464A` and `$1101E` clear.
- The checksum directory is three entries, not one 32 KB sweep. A
  pass may *cover* extracted data, but the two fixup bytes it
  solves must be our own padding, and `$1FFFE` is inside a run.

### Measuring success

**The cartridge build has been removed from the Makefile, so this
section describes a gate that no longer runs.** Replacing Atari's
cartridge is still the goal; linking one on every build was not.
Correctness is judged routine by routine by the real game instead -
see "Judged by the real game" below.

Two things blocked the link, and neither was reachable from the work
that kept tripping over it. `.text_b2` is pinned at `$28000` with its
checksum fixup at `$2FFFE`, so it has `$7FFE` and wants `$8356`, 856
bytes over, and ROM3 starts at `$30000`, so there is no room above to
grow into. The object list also never carried `romdata.o`, so the
link died on `sis_respawntab` regardless of size. Both surfaced as a
broken build whenever an unrelated routine grew, which is why the
build came out rather than staying dormant (`project-sisyphus-d5wu`).

Every source file the link used is still in `src/` and still checked
by `make analyze` and `make lint-c`, `sys1.ld` is still here, and the
boot scripts are still in `tests/phosphor/`, so bringing it back is a
link rule, an object list and the six targets that booted it.

`make check-ourboot` was the gate. It built the romset, booted it,
and asserted the handoff at `$10000`, the vblank slot live the next
frame, 600 frames with no non-interrupt exception, the PC still
inside the cartridge, and the BIOS's self-test hook at `$10054`
holding `$4EF9`, pointing at `sis_board_selftest`, and answering
non-zero when the BIOS tests it at `$3DFC`:

```
self-test hook answered $1 at frame 47, BIOS reads it as a pass
ourboot ok: handoff 245, vblank 246, 604 frames, 714 interrupts,
            0 faults, trap_marker clear, pc $2f4d0
```

The handoff is at 245 rather than the 224 this gate used to report
because supplying the hook costs the same twenty-odd frames of
bank checksumming the real cartridge spends - 245 is the board's
own number.

Read those numbers, because several of them are diagnostic rather
than decorative:

- **interrupts** should be roughly one per frame after the vblank
  slot goes live. A much lower count means the machine spent time
  with interrupts masked or kept resetting.
- **pc** must be in `$1xxxx`/`$2xxxx`. A PC in the BIOS means
  control left our code - a fault handler, or a reset.
- **0 faults** is necessary but not sufficient. A watchdog reset is
  not an exception, so a cartridge stuck in a reset loop still
  reports zero faults and a PC inside the cartridge. That is
  exactly what a half-wired cold boot looked like, and the way to
  tell them apart is to sample cells over time and watch them flick
  back to zero.

The watchdog deserves its own note: `crt0`'s VBLANK handler pets it
every frame. It has to. Anything that waits on frames - `$28DB8`'s
paced delay, `$28DEA`'s spin, the two drains in `$1464A` - runs
with `main`'s loop parked, and the dog fires in about eight frames.
`$1464A` alone paces sixty. The BIOS pets constantly while it is
running, but nothing in the chain does once the cartridge has
control.

### Judged by the real game

The cartridge's four empty program sockets, 17D/18D/17E/18E, fill a
window at `$30000-$3FFFF` that the motherboard decodes and MAME maps
as ROM outright (`docs/cartridge-expansion.md`). Atari never stuffed
them on Marble; Indiana Jones stuffs its own pair the same way.

`rom3.ld` links our code there, built from the same objects with
`-ffunction-sections` and `--gc-sections` so the image holds one
routine's transitive closure and nothing else - which makes its size a
measurement rather than a budget. `tools/substitute.py` then rewrites
that routine's call sites in the **genuine** cartridge to reach
`$30000` instead, so the real Marble Madness drives our port with its
real inputs in its real order.

**One routine at a time, from the leaves up.** A leaf can be
substituted alone because it calls nothing: whatever it gets wrong is
its own. Once a leaf is proven against the real game, its callers
become leaves in turn, so the frontier moves inward and every step is
judged by the same oracle. `make rom3` reports both halves of where
that frontier is:

```
rom3: 2 substituted, 2 in the closure
  substituted: 00030002 T rom3_1abd4
  substituted: 0003001a T rom3_1a9cc
```

The closure is what `--gc-sections` had to keep. Equal to the shim
count means every substituted routine is still a true leaf; the two
numbers diverge once a substituted routine calls a ported one, which
is the normal state now that the frontier has moved inward. That
example is from when there were two shims. There are 161 now, with
170 in the closure: the gap is the ported routines a substituted one
calls, which is the normal state once the frontier has moved inward.

No assembly is needed for the hand-off: the ROM passes arguments as
longs on the stack, which is already the m68k C convention, and the
callee-saved set is a superset of what the ROM's own routines keep.
`$1A9CC` reads its two at `$4(A7)` and `$8(A7)` - exactly where a C
caller puts them.

A shim supplies whatever the ROM spells as instruction literals and our
port takes as a parameter, which may be nothing at all: `$1ABD4` needs
its two table bounds, while `$1A9CC`'s whole input is two scalars.
Prefer the latter when choosing what to take next - a shim that
duplicates a context is duplicating addresses, which is the problem
`tools/memmap.py` exists to end.

**Adding a routine is a shim in `src/rom3.c` and nothing else.** Its
address in the window is a linker output, so the build derives the
redirect list from the ELF rather than keeping one: `nm` turns
`0003001a T rom3_1a9cc` into `1A9CC=3001A`, the name carrying the ROM
address it stands in for. `tests/phosphor/ab_sub.rhai` resolves the
same symbols, so neither file spells an address the other has to match.

The checksum is the part that bites. The BIOS sums the cartridge
against the directory at `$10080` and silently refuses one that fails,
so `substitute.py` verifies against the BIOS's own loop before and
after, and compensates the two fixup bytes of the affected pass rather
than re-solving - Atari's fixups are already solved, so the only safe
move is to shift them by exactly what the patch changed.

`make check-sub` then runs two cartridges that differ by four bytes per
substituted routine plus those fixups, and compares every call:

```
  $1ABD4 control     $1abd4
    60 calls, frame 316
  $1ABD4 substituted $30002
    60 calls, frame 316
  $1ABD4 ok: 60 calls agree
  $1A9CC control     $1a9cc
    60 calls, frame 363
  $1A9CC substituted $3001a
    60 calls, frame 369
  $1A9CC ok: 60 calls agree
ab_sub ok: 2 routines, 120 calls, agreeing on arguments, reads, writes
and answer
```

That block is a two-routine run kept for its shape. The current summary
reads 37 routines and 1,413 calls, plus three tallies the example
predates: rows whose port is still in `old-ports/`, rows retired as not
ab-testable with the reason in the row, and rows whose routine stopped
being reachable once its caller landed.

What counts as the answer depends on the routine. `$1ABD4` returns a
value, so `D0` is compared. `$1A9CC` returns nothing and writes 54
bytes to the playfield, so the **written region** is compared instead -
and `D0` deliberately is not, because our C and the ROM leave different
scratch there when nothing is returned, and comparing it would fail a
routine that is perfectly correct.

The frame numbers drifting apart - 363 against 369 - is our code being
slower, and is why records are indexed by call. It is a performance
question, not a correctness one, until a routine's behaviour starts to
depend on how far attract mode has got.

**This is a better oracle than anything else here.** Every other
comparison in this tree asks two *different* programs whether they
agree, and needs an oracle built by hand - canonicalised PCs, aligned
events, matched frames. Here the two runs are the same program but for
one routine, so a difference is attributable by construction, and
records are indexed by call rather than by frame, so the cycle drift
our code introduces cannot mislead.

What it cannot see: only what a run reaches, so coverage follows the
attract path; and only a routine's interface, so a wrong
implementation that happens to answer correctly for every input the
game supplies passes.

### ELF symbols: naming both machines

Phosphor's `--elf` makes a trace readable instead of a list of bare
PCs. Our build gets this for free from `build/rom3.elf`, so every
tool prints `$0102CF36 <sis_1464a>`, and a script can use a symbol
*as an address*:

```rhai
m.run_until(0, ["sis_1464a"], 400);
```

The Atari ROM had no ELF, so a trace of the real machine came back
as raw addresses to be matched against `tools/rom_functions.txt` by
hand. `make romelf` writes the other half: `tools/romelf.py` turns
all 340 inventoried routines into a symbols-only ELF, one absolute
symbol each. It reads no ROM image and carries no Atari bytes - it
is the name list the repo already keeps.

**Data addresses are named too, in a namespace of their own.**
`tools/memmap.py` emits every cell in the map as an absolute symbol,
and a ROM cell is spelled `atari_` where ours keep `sis_`: the map's
`sis_sinetab` at `$1EDA2` resolves as `atari_sinetab`. The prefix is
the whole point, because the two can be the same table. Our typed
copy of the respawn lists is `sis_respawntab` and Atari's original
is `atari_respawntab` at `$1EF1A`; under one spelling a linker
cannot hold both, and a trace cannot tell you which one a read
touched. An absolute symbol allocates nothing, so none of this can
move an image - `rom3.bin` is byte-identical across the commit that
added all 62.

With both, the two machines are comparable by name:

```sh
# the real machine
phosphor-script run <script> --machine marblemadness $MAME_ROMS \
    --elf build/marble.elf          # FUN_0001464a, FUN_0001101e, ...

# ours, substituted into the genuine cartridge
phosphor-script run <script> --machine marblemadness \
    --no-verify build/romset-mod --elf build/rom3.elf   # sis_1464a, ...
```

`--no-verify` is required for our sets and only for ours: both
`romset-mod` and `romset-stock` carry our four ROM3 chips, whose
CRCs are deliberately not the driver's, and `romset-mod` carries the
redirected call operands besides. Everything else in them verifies,
and the gates check that with `make check-roms` first.

Two ELFs still do not make the two machines comparable, because the
names do not line up. The ROM's routines are `FUN_` tags at ROM
addresses; ours are symbols at *our* link addresses, and only about
half carry their ROM address in the name - `sis_13ee6` does,
`sis_hitbox` and `sis_freescan` do not. `tools/coverage.py` cannot
close that: it scans whole files for cited addresses, so it knows
*that* an address is ported, not which C function is its subject.

`make callmap` builds the missing map. `tools/callmap.py` reads the
address out of each port's own documentation, in the four shapes
this codebase actually uses - the doc block above a declaration, the
one above its *context struct* (the dominant idiom, since the struct
and the function share a name), a tag in the file header, and the
`sis_<hex>` name itself. It then checks itself three ways: every
mapped address must be a real entry in `tools/rom_functions.txt`,
one routine gets one function, and every port named for its own
address must agree with its own tag. That last one USED TO BE the
strong check at 108 of 108, and it is down to 2 agreeing and 0
differing, which is not a regression: a port named `sis_1464a` is one
whose subject nobody has read yet, and the cross-check can only speak
about those. Two are left.

```
callmap: 183 ported functions tagged, 183 distinct ROM addresses,
         0 shared entries
callmap: 208 dropped - a second name for the same routine
callmap: 60 dropped - the tagged address is not a ROM function entry
callmap: self-named cross-check 2 agree, 0 differ
callmap: 39 cartridge entries unattributed
```

It scans `src/*.[ch]` only, so the tally is this port's and not the
abandoned one's: 183 tagged functions across 161 substituted routines,
the surplus being helpers that carry a `FUN_` tag of their own. The 39
unattributed are cartridge entries nothing in `src/` claims yet.

**This block used to read 216 tagged with 3 unattributed, and said the
three matched `coverage`'s 218/221 exactly.** Both halves are stale and
the second is worse than stale: `coverage` is one of the legacy targets
that fails by design, named as corroboration a hundred lines before this
file explains it cannot be run.

`check-calls` used it: both machines run, every mapped port is
a breakpoint, each side's sequence reduces to ROM addresses, and the
report names the first entry where they part plus the routines only
one side ever enters. It is how the frame-27 self-test divergence
was found. That target went with the cartridge build, since it booted
our own set; `tests/phosphor/ab_calls.rhai` is still here and
`make callmap` still builds the map it reads.

Two cautions learned by getting them wrong: a block
citing several `FUN_` tags may be describing a *family* rather than
declaring one function answering for several entries - an address
with a port of its own is never an alias - and the report prints the
real machine's raw PC but our side's canonical key, because a raw PC
on our machine is a link address and names nothing.

### What Phosphor gives us for this

The facilities these checks are built on, roughly in order of how
much they are worth here:

- **`run_until` with a list of addresses or symbols.** Arms many
  breakpoints at once and reports which fired, with the frame. It
  throws on a budget expiry, so a quiet stretch has to be caught
  and stepped over. This is what `probe_boot.rhai` uses to answer
  a question the static call graph cannot: the cartridge reaches
  `$1101E` and `$1464A` through a `jsr (a4)`, so a static closure
  puts them nowhere, but the board knows. The figure this bullet
  carried, 54 of 76 unported routines executing before attract in
  four clear phases, was measured against the abandoned port's
  inventory and is not today's; the technique is what the bullet is
  here for.
- **Break, read the stack, and return by hand.** Stop at a
  callee's entry, read its arguments at `(a7)+4` upward, then set
  `a7 += 4` and `pc` to the long at `(a7)`. The callee never runs.
  This is what makes a differential possible for routines whose
  callees need a booted machine, and it turns *control flow itself*
  into the observable: asserting the return addresses in order
  proves which calls happened, in what order, with nothing between.
- **Setting `d0` at a break.** Hand a callee's answer back without
  the callee existing. This is how the board pins arms that branch
  on a routine nobody has ported yet - `$1101E` state 4 on what
  `$16A20` did to the master word, state 2 on `$11B18`'s answers.
- **Write watchpoints.** `m.watch(addr, "write")` then `m.hits()`,
  each hit carrying `pc`, `value` and `width`, and a watch on a
  byte fires for a wider access covering it. This is how a staging
  decision gets *checked* rather than argued: `$4790` is witnessed
  rather than modelled because a watch on all four credit bytes
  across a two-player fold sees no hit.
- **`m.poke` versus `h::poke*`.** The `mach` helpers refuse ROM
  with a clear error, which is what a fixture wants; `m.poke`
  patches ROM silently, so it stays for ROM-resident tables and
  for stubbing a routine to an `rts`.
- **Deterministic replay.** Inputs and pokes are logged against the
  frame and cycle they arrive at, `run_to_frame` rebuilds the
  machine and replays the log, and `mark` names a place to come
  back to. That is the way back in time when a failure is 300
  frames deep.
- **The watchdog is visible.** `run_frames` can stop at the fire
  and report the last kick with the per-frame PCs in between,
  which is the only sane way to find a reset loop.

A standing caution: nothing pets the watchdog while the CPU is
parked in a planted call, so a script gets roughly eight frames per
run. `h::budget(m, limit)` recycles it by resetting the machine -
which clears work RAM, so call it *before* staging, never after. A
limit of 0 resets unconditionally, which long scripts need.

### Before committing

Two hooks keep the gates blocking; install both once per
checkout with

```sh
ln -s ../../tools/githooks/pre-commit .git/hooks/pre-commit
ln -s ../../tools/githooks/pre-push .git/hooks/pre-push
```

The pre-commit hook runs the fast hermetic gates
(`lint-python`, `audit`, `analyze`), so a commit with ruff
findings cannot land. The pre-push hook runs the cross build,
`check` and `check-editor`, then `check-phosphor` and
`check-sub` with `MAME_ROMS` or the default ROM dir, so a red
suite cannot leave the machine. A leg whose tooling or ROMs are
missing skips itself with a warning.

It is NOT the whole pre-commit set: `audit`, `analyze`, `lint-c`
and the oracle gates are not in it, and the three names it used
to carry (`check-oracle`, `check-ourboot`, `check-ourbios`) were
all deleted targets, so every push failed on the first of them
until 2026-12-24. Check that a target exists before adding it
here, because `|| fail=1` turns a missing target into a blocked
push that reads like a failing test.

Run the full gates with a ROM dir and watch them pass:

```sh
make all check audit analyze lint-c lint-python \
     check-snapshot check-effects check-grid check-sub \
     check-phosphor check-cycles check-cycles-planted \
     MAME_ROMS=/path/to/roms
```

That one line is what actually runs before a commit. The Makefile
defaults to `-j8`, so no flag is needed, and `-j1` serializes a
parallel failure for reading. No runtime is quoted: the set gets
slower with every routine substituted, so a figure written here
is wrong by the next commit.

Three names that used to be in that line are not, and each for a
different reason. `check-oracle` **does not exist**: the Makefile
retired it rather than stubbing it, because a target that prints
and passes is worse than no target. `coverage` and `wirecheck`
were removed on 2026-12-31 for the mirror of that reason: both
failed by design once the ports moved to `old-ports/`, and
`wirecheck.py` went with its target, having audited four
`src/board*.c` files that no longer exist. `tools/coverage.py`
stays: `audit` runs it with `--ports-only`. Keeping dead names
in a documented command is how a reader learns to ignore a
failure, which is the habit every gate here exists to prevent.

The legs individually are:

```sh
make                    # cross build, warnings are errors
make check              # host unit tests, UBSan+ASan
make lint-python        # ruff
make audit              # provenance tripwires, the libcall ban, the frontier
make analyze            # GCC static analyzer
make lint-c             # cppcheck + clang-tidy, fail on new findings
make rom3               # the ROM3 image, and what it substitutes
make check-phosphor MAME_ROMS=/path/to/roms
make check-snapshot MAME_ROMS=/path/to/roms  # snapshots round-trip and replay
make check-sub MAME_ROMS=/path/to/roms   # judged by the real game
make check-effects MAME_ROMS=/path/to/roms       # snapshot-call oracle
make check-grid MAME_ROMS=/path/to/roms          # the height grid, arm by arm
make check-cycles MAME_ROMS=/path/to/roms        # cost, two live machines
make check-cycles-planted MAME_ROMS=/path/to/roms # cost, movie-safe
```

Not gates, and not in the line above: `make frontier` and `make
candidates` ask what to convert next, `make census` and `make
timeline` ask what a recording reaches, and `make probe
SCRIPT=<path>` runs one scratch Rhai script against a rebuilt
romset. The last of those exists so a one-off question never gets
asked by hand against a STALE romset, which is how two sessions'
worth of teeth tests came to report a result for code that was
never in the machine.

`audit` is worth singling out: it bans libcalls in the cartridge,
so a 32-bit `/` that GCC lowers to `__udivsi3` fails the build.
The 68010 has `divu.w` and `divs.w` and `src/cpuops.h` wraps both
with their overflow contract -- the instruction leaves the
destination unchanged when the quotient will not fit a word,
where C truncates. Two routines in this tree were 1.5x slower
than the ROM until that was used instead of `/`.

It also checks the ROM-call frontier: every routine our
substituted code still enters Atari's ROM for has to be declared
in `src/romcall.h`, and every such declaration has to name a
routine something substituted actually calls. Both directions
fail, and both have happened. See "Choosing what to substitute
next" for what that set is for; `make frontier` prints it, and is
a question rather than a gate, so it is not in the line above.

That is the set to watch before a commit. During an edit it is
the wrong set: run `make run-test_<name>` for one host binary,
`make check-sub ONLY=<name>` for one row, and while something is
FAILING run only the failing thing. Before reaching for
`check-sub` or `check-cycles` at all, ask whether the change can
reach the substituted image:

```sh
m68k-none-elf-nm build/rom3.elf | grep <symbol>
```

Both comparisons run one phosphor process per routine, and the
Makefile defaults to `-j8`, so they parallelize with no flag.
Nothing is shared between routines: each opens its own two machines
and warms each to its own frame, which is why the table was always a
set of independent jobs that happened to run end to end.

```sh
make check-sub MAME_ROMS=/path/to/roms
make check-cycles MAME_ROMS=/path/to/roms
```

A pre-commit set nobody will wait for is a pre-commit set nobody
runs, which is what the parallelism is for. No figure is quoted here
either, and this paragraph used to quote 54 seconds while the rule
eighty lines above said not to: the set gets slower with every routine
substituted, so the two disagreed by more than an order of magnitude
before anybody noticed they were both in the same file. Pass `-j1` to
serialize when a parallel failure needs reading in order.

Each routine's own output stays in `build/sub/<NAME>.log` and
`build/cycles/<NAME>.log`; the summary prints the table and a
failing routine's log is dumped where it failed. Two of these can
run at once - one under an agent and one in a terminal - because
they only read the romsets, and the scratch files they write carry
a pid so neither renames the other's.

A symbol outside the ROM3 closure cannot change that image, so
those gates have nothing to say about it.

### Choosing what to substitute next

```sh
make frontier                                     # what our C still calls
make frontier LIMIT=40                            # + where to go next
make candidates                                   # static, instant
make candidates MAME_ROMS=/path/to/roms           # + reachability
make candidates MAME_ROMS=/path/to/roms LIMIT=40
```

**Start with the frontier.** Every routine our substituted code
still enters Atari's ROM for is declared in `src/romcall.h` as a
`sis_rom_<addr>` wrapper, and those are the leaves: the argument
is already known, the call site is already there, and converting
one removes a boundary instead of moving it. That list is
hand-written, so `make frontier` derives the same thing from the
ROM's own call graph and `build/redirects.txt`:

    frontier = union of callees(r) for r in redirects, minus redirects

`make audit` runs the `--check` leg of that and fails on either
disagreement, which is a real failure mode in both directions: a
declaration outlives the last caller that needed it (`sis_rom_1cc62`
did, and was deleted by hand, noticed by nothing), and a newly
substituted routine inherits callees nobody is reminded to declare.

**Once the frontier is empty** the substituted set is closed under
calls and the "called out in our own source" signal is gone. The
move then is UP the call graph, ranked by **boundary reduction**:

    net = |callees(X) & owned| - |callees(X) - owned|

Converting `X` turns the first group into ordinary C calls and the
second into new `sis_rom_*` entries. A routine with three owned
callees and no unowned ones closes three boundaries for free; one
with one owned and nine unowned expands the frontier by eight.

**The metric has flattened as the frontier moved inward**, and that is
worth knowing before leaning on it. It used to run from a handful at +1
down to -23, which made it sharply discriminating. Of the 72 candidates
left it now runs from +17 to -2, with 13 above zero, 36 at exactly zero
and 23 below: most of what remains neither closes boundaries nor opens
them, so the ranking separates the top few and then says little. The
ordering is by reachability FIRST and net second, so the best number in
the list is not the first row printed.

Three things then decide whether the pick is worth the next
commit, and only one is visible in the source: whether a direct
call site exists with room for the 6-byte entry patch; what the
shim will cost; and **whether the game enters it at all**. That
last one is the one that bites. `$160D4` is a two-line shim with
five call sites that attract never enters and the recorded game
never enters, so a differential has nothing to compare, and
nothing in the disassembly says so. `tests/phosphor/census.rhai`
answers it by stopping on whichever candidate comes next, and
reports the first-fire frame a row's `warmup` needs as well.

It bites immediately and not as a hypothetical. The best structural
pick in the list is `$121B8` at net +17, closing 22 boundaries and
opening 5, and **attract never enters it**: only the recorded game
does, which bars an `ab_sub` row and leaves `check-effects`. The same
holds for the four behind it, `$29CCE`, `$253EC`, `$1101E` and `$16A20`.
The best pick attract DOES enter is `$11452` at +3, and ten of the
seventy-two are entered by neither attract nor any recording on hand.

This paragraph named `$1BB08`, `$17934` and `$1BB28` as the three at
net +1, two of them unreachable. All three have since been substituted,
which is the argument for citing the command rather than its output: the
lesson survived, every example in it did not.

The candidate ranking is **over the ROM, not over our source
tree**, and that is a correction rather than a widening. It used
to start from addresses a port in `src/` already claimed and
require a prototype for the name it found, which was right while
every routine was pre-converted and waiting to be wired in. Both
sets emptied when the ports moved to `old-ports/`, so the tool
reported "0 substitutable candidates" for a whole session: not
"nothing is worth doing" but "this is measuring the wrong thing
now". It reports 72 today, 13 of them closing more boundaries
than they open.

A row also retires once its CALLER is substituted, and that is
by design rather than a loss. `ab_sub` pairs at the ROM entry,
so when a caller lands it reaches its callees as C calls inside
ROM3 and the callee's entry stops being entered -- the control
still enters it, we do not. Coverage migrates to the caller.
`docs/board-instruments.md` works the mechanism through at length.
Its worked example names `$160D4` as what took `$15D10`'s entries, and
that is the abandoned port's history: `$160D4` is not substituted here
and sits on the frontier today. In this port `$15D10` retired when
`$158F6` landed, which reaches the same search as a C call on two
paths.

### What a passing differential does not prove

A row can agree on every call and witness nothing. The written
region may be unchanged on the compared path, the cleared region
may already be zero, or the routine's interesting branch may
never be taken - `$1A7A8` swaps on 4 calls out of 2158, and a
window without one of those agrees with the swap direction
inverted. So **break the port on purpose and watch the row
fail**; a teeth test that passes has condemned the window, not
blessed the code.

Warm early, too. Attract is free-running and our cycle counts
differ from Atari's, so a few thousand frames in, the two runs
hold different state and a correct port fails on phase. Reading
the record on the way in re-pairs a routine that is HANDED its
state and cannot re-pair one that CHASES it through a table.

### When the gates are green and the game is broken

Diff the patched image against the stock one and read every
changed run as a patch site: anything that is not a 4-byte call
operand or a 6-byte entry JMP is the suspect. `make check-sub`
compares only the routines it substitutes, and `substitute.py`
only checks that each checksum pass still ends `$FF`, so neither
can see a byte written *outside* a compared routine. A checksum
fixup sat on a live `BNE` at `$17FFE` for months with both
green; what landed there was whatever the sums needed, which is
why one routine more or less decided between a harmless `asl.w`
and a wrecked instruction stream.

Replaying a `.phmi` recording and reading
`exceptions(0, true, N)` for anything whose kind is not
`"interrupt"` names the faulting PC directly.

### One routine, one port

`make audit` fails on a routine that two functions name as their
subject, and on an exported function whose subject is nowhere
written. Both halves matter: `$1B12A` carried two ports for
months, each right where the other was wrong, and the reason
nothing noticed is that one of them was **untagged** - counted by
nothing and colliding with nothing. Tag a port `(FUN_000xxxxx)`
in its doc comment or name it for its address.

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

**Editors: run `make compdb` once.** `src/memmap.h` does not exist —
`tools/memmap.py` generates `build/memmap.h` — so without a compilation
database clangd cannot resolve it and reports one error per `SIS_*_ADDR`,
dozens per file. `make compdb` writes `build/compile_commands.json` with
the gate's own flags, and `.clangd` points at it. Re-run it after adding
a source file.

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

**The game runs on Atari's ROM with 161 routines replaced by ours.**
Every number below is printed by a command, named beside it, because a
count written into a document is wrong by the next commit. These were
read on 2026-12-28.

| what | now | command |
|---|---|---|
| cartridge routines | 222, of which 161 substituted | `make frontier` |
| ROM3 closure | 170 routines | `make rom3` |
| frontier | 34 cartridge routines our C still enters, plus 16 motherboard entries | `make frontier` |
| substitutable, not done | 58 | `make candidates MAME_ROMS=...` |
| ROM3 image | 54,896 bytes of text, 162 of bss | `m68k-none-elf-size build/rom3.elf` |
| host tests | 28 binaries | `make check` |
| ROM differentials | 224 scripts, 217 of them differentials | `make check-phosphor MAME_ROMS=...` |
| snapshot-call oracle | 86 routines, 2,004 probes | `make check-effects MAME_ROMS=...` |
| paired live calls | 37 routines, 1,413 calls | `make check-sub MAME_ROMS=...` |
| planted cost rows | 119 routines | `make check-cycles-planted MAME_ROMS=...` |

The frontier row is the one that moved in a direction worth reading.
It was 6 routines when 93 were substituted, 31 at 146 and is 34 at 161,
because substituting a routine inherits its callees: closing a boundary
and opening several at once is the normal shape of a commit here, and a
growing frontier alongside a growing substituted count is the metric
working rather than failing.

THE DIFFERENTIAL COUNT DID NOT MOVE while fifteen routines landed, and
that is worth reading too. Most of those commits ACTIVATED a differential
that already existed and had never run against our code: a `diff_<addr>`
file bound by `--machine` opens the stock set, so its vectors compared
Atari's routine with a reading of Atari's routine and would have passed
whatever a port did. THIRTEEN of the last fifteen were that shape, by
`git log --grep='stock set'`, which is how this number was read rather
than remembered. The scripts were counted all along; what changed is
that they now test something.

**It plays through to the final level, on a human playthrough and not
on a gate.** 2026-12-27, at 146 substituted routines: played to the
last level, no issues reported. That is the whole of the evidence and
the reason it is dated.

No target establishes it and none can. The suite boots the machine,
replays recordings and compares routines; nothing in it plays the game
to the end, so this one line is testimony where every figure above is a
command's output. It was briefly dropped from this file for exactly
that reason, which was the wrong call: a dated observation from someone
who played it is weaker than a gate and much stronger than silence. Read
it as what it is, and expect it to go stale, a playthrough saying
nothing about the commits that follow it.

**THIS REPLACED A COUNT OF "219 of 221 ROM routines ported (99.1%)".**
That was true of a different port, the one now in `old-ports/`, which
was abandoned rather than finished: it had accumulated context structs
of addresses, `mem` bases and byte blobs where fields belonged, and
writing each routine again from the ROM turned out cheaper than
cleaning that up. The current port started from zero substituted
routines and the count above is its own. Treat any figure in `docs/`
that implies near-completion as belonging to the old one.

There is also no longer a gap between "ported" and "substituted". A
routine now arrives as one change: the C, its shim in `src/rom3.c`, its
differential, and its row in the board tables, gated together. The old
port could port a routine and leave it unsubstituted for months, which
is what that 219-against-97 gap was.

**THE DENOMINATOR IS THE CARTRIDGE AND NOTHING ELSE.** Ghidra's list
holds 341 functions, but 119 of them are the motherboard BIOS below
`$10000`, which the cartridge does not owe: `src/bios.h` declares the 22
the port calls and the rest are the board's. (This file said "fifteen"
until 2026-12-26; `grep -c 'bios_[a-z_]*(' src/bios.h` says otherwise.) `make frontier`
reported "341 entries, N substituted" until 2026-12-26, dividing by 119
routines nobody will ever substitute, and now prints the split. The one
count still unreconciled is small and recorded in
`docs/decomp-inventory.md`: Ghidra's MCP reports 344 functions against
that file's 348, and nobody has found which pass differs.

| Area | State | Next |
|---|---|---|
| Runs on the board's ROM | Yes, through the gate set | Keep green |
| Substitution | 146 of the inventory | The 72 candidates |
| Board oracles | Four gates, all armed | Rows for new routines |
| Display pipeline | `$26F3E` is ours | `$26D8A` and `$18DCA` still Atari's |
| Sound | Triggers only | Real driver delivery |
| Hardware | Open | Nothing has run on a board |

What is left is not bulk on the asset side: level data, graphics and
sound ROMs all come from the originals, and the game boots and plays.
What remains is routine-by-routine substitution plus integration risk,
where the 6502 sound board and interrupt timing on real hardware can
each hide a week.

**The cartridge link is excluded and out of space, deliberately.** An
earlier architecture built a standalone 128K image, and the four
checksum fixups plus the data run at `$1D35F-$251DD` split it into four
holes that `ld` fills one at a time rather than spilling between. That
build is not in the Makefile now, because substituting into Atari's own
image does not need it. `src/crt0.S`, `sys1.ld` and `tools/checksum.py`
are the leftovers; `docs/hw-seam-audits.md` records what still binds
from that era, which is the BIOS checksum that `tools/substitute.py`
maintains on every patch.

## License

Copyright (C) 2026. See [LICENSE](LICENSE).

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation; either version 2 of the License, or (at your option)
any later version. See [LICENSE](LICENSE) for the full text.
