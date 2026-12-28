# Hardware seams: checksum, Slapstic, watchdog

Three places where the board's hardware constrains what the port may
do. The hardware facts are stable; what has changed since this file was
first written is which of them still bind.

**The audit this file used to hold surveyed the CARTRIDGE build, and
that build is not built.** It walked every site in a standalone image
that linked into `$10000-$2FFFE` and carried its own reset vector. The
port now substitutes C into Atari's own image instead, so the files that
audit was keyed to are either in `old-ports/` or orphaned: `src/crt0.S`,
`sys1.ld` and `tools/checksum.py` are all still on disk and none of them
is named by the Makefile. `crt0.S` calls `sis_board_vblank`, which is
defined nowhere, and only links because nothing links it.

## The BIOS checksum, which still binds

The BIOS walks a directory at `$10080` in 32KB passes and rejects the
cartridge on a mismatch. Each pass must sum so that the total ends
`$FF`, which is what the two fixup bytes per pass are for.

This is the seam the current build actually touches, because every
substitution rewrites bytes inside a region the BIOS sums.
`tools/substitute.py` maintains the sums, and **its guarantee is
narrower than it looks**: it checks only that the sums still end `$FF`,
not where the fixup landed. A fixup once landed on a live `BNE` at
`$17FFE` and sat there for months with `make check-sub` and every other
gate green, because a gate that compares substituted routines cannot see
a byte written outside one. `AGENTS.md` has the recovery under "When a
green suite and a broken game disagree": diff the patched image against
the stock one and read every changed run as a patch site. Anything that
is not a 4-byte call operand or a 6-byte entry JMP is the suspect.

## Slapstic: settled, and not a constraint

The bank window at `$080000-$087FFF` follows a bank FSM, and this file
once carried a table of which ported module might read it.

**That question is closed: the Slapstic is TRANSPARENT to the C.** A
banked read is an ordinary read, the emulator's mapper resolves it, and
no port has ever been blocked by it. It does not need auditing per
module and it should not be raised as a risk on a new routine.

**THE SELECTOR ITSELF IS NOW C**, which is the strongest form that claim
can take: `$2BC5C` was substituted on 2026-12-27 as `sis_bank_select` in
`src/sysctl.c`, and it is the routine whose whole body is reads into the
window. Each one is an `at_rd16_io`, a volatile access so the compiler
cannot drop or reorder a read whose only purpose is its side effect on
the mapper, and `diff_2bc5c` pins the exact sequence of addresses with
read-watches on a fresh machine per vector. 60 paired live calls agree
and the row is in `make check-sub`. If the FSM were going to need
modeling, this is the routine that would have needed it, and it did
not.

## The watchdog

A missed pet resets the machine. Two addresses:

| address | effect |
|---|---|
| `$880001` | any write pets the watchdog |
| `$8A0000` | any access acks the VBLANK latch |

On the real board `$10116` bumps the frame tick every VBLANK. In the
orphaned cartridge start-up the pets sit in `src/crt0.S` at `_reset`,
`halt`, `_vblank` and `trap_loop`, with `_vblank` acking `$8A0000` by
`clr.w` and bumping `$400016` so that a port using the board's pacer
cells can complete a frame wait. None of that runs today, since the
substituted C is entered from Atari's own code.

**THE HANDLER IS OURS NOW, AND NEITHER HANDLER EVER PETTED.** This
paragraph used to end "and Atari's own handler pets", which was wrong
about Atari's code before `$10116` was substituted on 2026-12-27:
disassembled, `$10116` acks `$8A0000`, bumps `$400016` and `$400014`,
calls `$28788` and stores SP. There is no write to `$880001` in it. The
pet is inside `$28788`, which is `sis_frame_service` in `src/pace.c`
and calls `sis_watchdog_pet` once a frame. So the whole chain from the
interrupt to the pet is C today, `sis_vblank_isr` into
`sis_frame_service`, and the thing to keep intact is that one call and
not anything in the handler.

It is recorded because it is the shape a standalone image needs if one
is ever built again, and because `$400016` being the cell `$28DEA`
spins on is a ROM fact either way.
