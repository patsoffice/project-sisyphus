# Phosphor RHAI differentials

ROM-vs-C checks: each script plants a call to one ROM routine
(poke a fixture, lay a trap return plus arguments, set
registers, run to the trap) and asserts registers and RAM.
Sound latch effects stay host-tested in the C tests; scripts
assert registers and RAM only.

## Planted-call recipe

`mach.rhai` implements all of this. A script imports it as
a sibling (`import "mach" as h;`) and calls
`h::plant(m, sp, entry, label, bound, args)`; the recipe is
written out here rather than in sixty script headers, which
describe the routine under test instead.

- The trap cell holds `ILLEGAL` (`$4AFC`). `run_until`
  stops before executing it, so a normal return involves
  no exception. `h::arm_trap(m)` lays it.
- Set registers in this order: `sr` first (`0x2700`,
  masks interrupts so handlers cannot change RAM around
  the fixture), then `a7` to scratch, then `pc` to the
  entry. A call that needs another register staged sets it
  before `h::plant`, which touches only those three.
- The bound counts frames and returns frame boundaries
  crossed. Size it as the longest the call may honestly
  take; a leaf call ends inside its first frame.
- After each call, assert a clean board with
  `m.exceptions(-1, false, 32).len() == 0`. A fault
  mid-call throws out of `run_until` naming the exception.
- The machine is left mid-game after a call. Cases that
  run back-to-back must re-poke every fixture byte they
  read, including bytes that are zero in a fresh boot.
- Two stack bases are in use, `$401280` and `$400190`. A
  script keeps whichever one its fixture was built around:
  the routine under test may read the surrounding RAM.

## Scratch must live in work RAM

Five digit `$040xxx` addresses are program ROM
(`$000000-$07FFFF`); work RAM starts at `$400000`.
Debugger writes patch ROM silently, so a ROM fixture
reads back fine, but the routine's own CPU writes to ROM
are dropped: the stack, the trap cell, and every table
the routine writes must use six digit `$400xxx`
addresses. `write_bytes` refuses ROM with an error naming
the address; use it for every RAM fixture (it also
throws, writing nothing, on unbacked addresses, which is
what a fixture wants). Plain `poke` still patches ROM,
so keep it only for ROM-resident read-only tables.

## Writing a differential

Conventions that came out of the `og4` backfill, written down
because each one cost a failed run to learn.

- **Start from the host vectors.** Mirror them byte for byte and
  in their order, then add the edges they miss. That is where
  the divergences have been: a fixture written from the same
  reading as the port cannot disagree with it, which is how
  `project-sisyphus-y30z` and `-r8ic` both survived a green
  suite.
- **Read ROM tables live, never copy them.** Build the
  expectation in the script from `h::rd16` on the real table.
  A copied value pins the copy, not the ROM, and silently rots
  when the pin moves.
- **`D0` comes back unsigned.** `h::plant` returns a 32-bit
  unsigned value, so write `0x80000000`, not its signed name.
- **Sentinel every cell the routine may write**, including the
  ones it should leave alone, and assert the untouched ones.
  An arm that writes nothing is otherwise indistinguishable
  from one that writes zeros.
- **Check the fixture does not overlap itself.** Two of these
  failed first time that way: a data block that ran over the
  level header, and queue cells placed where the cursor long
  lives, so the routine overwrote its own pointer.
- **Mutation-check before committing.** Break one expectation,
  watch it fail, put it back. An assertion nobody has seen fail
  is not yet evidence.

### Scope honestly, and say so in the header

Not every routine is fully reachable, and a script that implies
more than it checks is worse than a narrow one. Three recurring
limits, each with a worked example in the tree:

- **Write-only hardware.** The sound latch at `$FE0000` reads
  back `$FFFF`. Use a write-watch (`m.watch(addr, "write")`,
  then `m.hits()`) to see the value instead. See
  `diff_15884.rhai`.
- **Timing-dependent answers.** `$158AC`'s result depends on the
  sound processor's busy bit, and the same call measured 1 then
  0. Pin the deterministic half and record why the rest is left
  out. Writing the latch also makes the next call fail, so case
  order can matter.
- **Arms that hand off.** When an entry dispatches into another
  ported routine, assert its own arm and leave the others to
  that routine's differential, rather than asserting it twice.
  `diff_194ba.rhai` and `diff_1b5c2.rhai` both do this.

Where a port deliberately differs from the ROM, the C says so
already (`sis_sound`'s unconditional 1). Do not assert against
those; cite the comment.

But check whether it has to stay unasserted. `sis_nearest` stood
in that list because `$15D10` stores the caller's D6 when no node
wins, which C cannot read. The arm became comparable the moment
the fixture PINNED D6 to zero, which is what the port writes:
`diff_15d10.rhai` asserts both routes into it now. A divergence
the fixture controls one side of is a divergence you can test.

### The Slapstic window reads open bus

`$080000-$087FFF` is unmapped in this machine and reads `$FF` at
every address, so a routine whose inputs come from there can only
have its wrapper pinned, with the streams staged to match on both
sides. That is a COVERAGE limit of the emulator and nothing more.

This section used to say `docs/hw-seam-audits.md` forbids any
ported module from reading the window. It says the opposite: the
Slapstic is transparent to the C, a banked read is an ordinary
read, and no port has ever been blocked by it. The sentence was
copied into `diff_16f6c.rhai` before it was checked.
See `diff_16f6c.rhai`.

## Wiring

Each `diff_*.rhai` gets one line in the `check-phosphor`
target in the top-level `Makefile`, next to the other
`diff_*` lines. `mach.rhai` is a module, not a check: it
declares no top-level statements and stays out of
`PHOSPHOR_CHECKS`. A script is done only when the full
`make check-phosphor` suite (with `MAME_ROMS` passed
explicitly) is green.

### Phosphor version floor

`import "mach"` resolves relative to the script file rather
than the working directory, which landed in phosphor
`fcbbee4`. Every script here imports the module, so an
older `phosphor-script` fails all of them with
`Module not found: mach`. The error does not point at the
version, so check that first if a whole green suite goes
red at once.
