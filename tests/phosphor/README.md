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
