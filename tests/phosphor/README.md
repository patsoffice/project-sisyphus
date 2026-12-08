# Phosphor RHAI differentials

ROM-vs-C checks: each script plants a call to one ROM routine
(poke a fixture, lay a trap return plus arguments, set
registers, run to the trap) and asserts registers and RAM.
Sound latch effects stay host-tested in the C tests; scripts
assert registers and RAM only.

## Planted-call recipe

- The trap cell holds `ILLEGAL` (`$4AFC`). `run_until`
  stops before executing it, so a normal return involves
  no exception.
- Set registers in this order: `sr` first (`0x2700`,
  masks interrupts so handlers cannot change RAM around
  the fixture), then `a7` to scratch, then `pc` to the
  entry.
- The bound counts frames and returns frame boundaries
  crossed. Size it as the longest the call may honestly
  take; a leaf call ends inside its first frame.
- After each call, assert a clean board with
  `m.exceptions(-1, false, 32).len() == 0`. A fault
  mid-call throws out of `run_until` naming the exception.
- The machine is left mid-game after a call. Cases that
  run back-to-back must re-poke every fixture byte they
  read, including bytes that are zero in a fresh boot.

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
`diff_*` lines. A script is done only when the full
`make check-phosphor` suite (with `MAME_ROMS` passed
explicitly) is green.
