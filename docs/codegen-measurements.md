# Codegen and cost measurements

Things measured once so nobody measures them again: what the record
types cost, what a C-to-C call costs, and what to do when a routine
measures slow. Every number here came from the m68k build with the
project's own flags, or from a planted call on a running machine.

These four sections were the durable part of `docs/cleanup-intent.md`, a
file since DELETED. It held them alongside a catalog of artifacts to
clean out of the port that now lives in `old-ports/`, and that port was
abandoned rather than cleaned: starting over from the ROM was cheaper
than fixing it. The catalog went with it, the shapes it listed are named
in `AGENTS.md` under `old-ports/`, and the measurements are here.

---

## The measurements that settle the type question

The objection to real types is always that they cost something. They do
not, and these were measured rather than assumed, on m68k with the
project's own flags:

| form | host offset of a long at `0x5A` | size/align | m68k |
|---|---|---|---|
| plain `uint32_t` | 92 (`0x5C`), pads, assert fires | 96 / 4 | 4 insns |
| member `packed, aligned(2)` | 90 (`0x5A`) | 94 / 2 | 4 insns |
| whole-struct `packed` | 90 | 94 / 1 | 31 insns |

So `scalar_storage_order("big-endian")` goes on the struct and `packed,
aligned(2)` goes on every wide member. The alignment half is NOT
optional and has nothing to do with byte order: a `uint32_t` at an
offset that is 2 mod 4 pads away from the ROM's layout on x86 and the
`offsetof` assert fires. 23 of 52 asserted long fields sit at 2 mod 4.
Whole-struct `packed` fixes the offset and costs 31 instructions for one
long copy.

For the union, the three access forms compile to exactly the
instructions the ROM uses:

```
r->pos_x.w.whole    ->  move.w (%a0),%d0
a->pos_x = b->pos_x ->  move.l (%a1),(%a0)
r->pos_x.all += n   ->  add.l  %d0,(%a0)
```

which is identical to what `rd_be32`/`wr_be32` emitted. There is no
performance argument in either direction, so the honest form is also the
free one.

THE STORAGE ORDER GOES ON BOTH LEVELS of the union. Without it on the
inner struct, GCC warns "type punning toggles scalar storage order" and
reverses the words: tested, `$03206481` read back as 8195 rather than
800.

Two tooling notes that go with it:

- Clang silently ignores `scalar_storage_order`. Nothing but GCC
  compiles this tree. The gate's clang-tidy does not enable
  `clang-diagnostic-*` and `.clangd` suppresses unknown attributes, so
  neither reports it.
- A record's alignment is 2 now, so casting `uint8_t *` straight to one
  trips `-Wcast-align` and has to route through `(void *)`. clang-tidy's
  `bugprone-casting-through-void` forbids exactly that and advises
  `reinterpret_cast`, which C99 has not got. The two tools contradict
  each other; the Makefile excludes that check with the reason written
  down.
- GCC REFUSES THE ADDRESS OF A REVERSE-ORDER ARRAY, which is why
  `sis_player_rec`'s wind rose is one `uint16_t rose[3][8]` rather than
  three named arrays. `uint16_t *b = slot->rose_y` cannot be written
  under the attribute at all. Read that as a hint rather than an
  obstacle: the ROM strides from $74 to $84 to $94, so the 2D array is
  what it was already doing, and the three-way ternary that picked one
  named array per iteration turned into the loop index.
- A field whose BYTES the ROM writes individually should stay a byte
  array. `sis_player_rec`'s `def_cur` is one: $181D0 puts $FF over its
  first byte to terminate a chase in place. The type should say how the
  field is used, and mask arithmetic would say less than `def_cur[0]`.

## A cost measurement can measure an early return

The three shapes under "Every check must be able to fail" in AGENTS.md
are all about a check that compares the wrong things. This is a fourth,
and it hid for a commit in plain sight: a check that compares the right
things about work that NEVER RAN.

`cycles_planted` costed `$259B4` at 379 against Atari's 259 and printed
`1.46x`. The row was green, the ratio was plausible for a port, and the
number was of nothing: the planted call tested its slot loop, found no
live slot, and returned. Nobody had to misread a witness or invert a
comparison. The measurement was simply of a function declining to work.

**THE ARITHMETIC BETWEEN ROWS IS WHAT CATCHES IT.** The same gate costed
`$1BAB2` at 523, and `$259B4`'s first act on a live slot is to call it.
A routine cannot cost less than the first thing it calls, so 379 and 523
cannot both describe a body that ran. No new instrument was needed to
find this, just two numbers from one table read against each other.
A ratio near parity is the easiest kind to accept and the easiest place
for this to sit, because a port that matches the ROM is what the work is
trying to produce.

Arming the row fixed it. The gate can poke bytes in before planting, so
the slot count and slot 0's status go in explicitly rather than being
hoped for, and the measured window went from 259 cycles to 27,249 - a
hundredfold - with our port at 27,283, or 1.00x. The real answer was
that `sis_setup` matches the ROM to a tenth of a percent, which the
green `1.46x` had been hiding in both directions.

**AND THE VERIFICATION THAT PRECEDED IT WAS OF THE WRONG MACHINE.** The
note this replaced said the body did run, citing `sis_nslots == 1` and
slot 0's status read at frame 370. Those were read off the STOCK machine
free-running at that frame. The gate restores its own base snapshot and
arms state gates before planting; it was never the same machine, and no
amount of care reading the first one says anything about the second.
This is the cousin of "a fixture written from the port confirms the
port": a state read from the wrong machine confirms nothing about the
one under test, and it reads as diligence while doing it.

## What calling our own functions costs, which is nothing

Worth recording so it is not investigated twice. As routines come back,
C-to-C calls replace calls into Atari's ROM, and the worry is that
leaving the ROM's world costs something per call. Measured, it does not:

| call form | what GCC emits | cost |
|---|---|---|
| our function, once | `jsr sym` | 6 bytes, same as the ROM |
| our function, in a loop | `lea sym,%a3` once, then `jsr (%a3)` | cheaper per call |
| our function, tail position | `jra sym`, which GAS relaxes | cheapest |
| absolute ROM literal | `jsr xxx.l` | 6 bytes |

`jsr sym` IS WHAT ATARI'S COMPILER EMITTED. `$1BAE4` is `4eb9 0001
bb50`, a `jsr` with a 6-byte absolute operand, so our calls are the
ROM's calls instruction for instruction and there is no penalty to
recover. In a loop GCC does better than the ROM by hoisting the address
and using the register-indirect form, and in tail position better again.
`-mpcrel` was tried and is WORSE: it spends `lea sym(%pc),%a0` and then
calls through the register, for more instructions than it saves.

Substituting `sis_setup`'s call to the ROM with a call to our own
`sis_query_point` cost exactly one instruction, a `lea`, measured by
compiling the same file both ways: 107 against 106. The 28-cycle
difference that prompted the search was prologue, in a row that was
measuring an early return, which is the section above.

## Readable first, and let the compiler optimize

The port is meant to read like the C the ROM came from. When a routine
measures slow, the first move is a compiler flag, not a rewrite:
reaching for the shape of the object code gives up the whole point of
the exercise to buy something the compiler usually buys for free.

So the order is: write it the way a person would read it, measure, and
if it is slow try `-O2` on that function. Only if the compiler cannot or
will not do it is hand-optimizing on the table. "Cannot or will not" is
a measurement, not a guess.

`$1CABA` is the case that taught this, over six wrong guesses and three
right ones, and the order they came in is the lesson.

The first draft measured 1.43x. The routine has four arms that each
write four corners and the ROM writes all of them unrolled, so loop
overhead looked like the obvious cost: a variable `0x1000 << k` per
corner where Atari has `btst #12` through `#15`. Hand unrolling both
arms made it **worse**, 1.52x. So did `-O2` at that point, 1.52x. So did
flattening the `[2][22]` shift tables to match Atari's single
`addi.w #$16`, 1.48x, because GCC turns that conditional add back into
`mulu.w #22`. Holding the table bases in locals: 1.44x. Every one of the
six was a story about the listing that the listing did not tell.

What actually worked, in order:

- **Reading `old-ports/` first.** The previous transcription already
  reached `sis_refs`, the step table and the two shift tables through
  advancing cursors and one shared base, which is what the ROM does.
  Converting to cursors took 1.43x to 1.26x in one change - 404 cycles,
  more than every other change combined. AGENTS.md says to read that
  directory first rather than last; this is what that is worth.

  **The durable half of this outlives `old-ports/`, which is bound for
  deletion.** It is not "read that directory": it is that ATARI'S OWN
  SHAPE was cursors and one shared base, and reaching a table through an
  advancing cursor beat indexing a named array by a recomputed row. That
  is a fact about the ROM and about what GCC does with an index scale,
  and it holds whatever is or is not on disk to read.
- **`-O2`, re-asked.** It lost before the restructure and won after,
  2893 to 2833, for the same reason `old-ports` records for
  `sis_rscroll` winning and `sis_rbab2` losing. A flag that lost once
  has not lost forever; the structure it was judging changed.
- **Finding out which arm runs.** Planting the call at frame 370 and
  breaking on each arm's entry showed all four corners taking the same
  path: one link hop, then the flat arm, never the profile, bit-select
  or zero arms. Three changes before that had been aimed at arms that
  never execute, which is why they read as noise. Reordering the
  dispatch to test the hot case first - one compare where it had been
  four, against Atari's two - was worth 176 cycles on its own.

The method that falls out of it: read the previous port, measure, find
out which code actually runs, and only then change something. A cost
hypothesis checked against the disassembly is better than one checked
against nothing, but a disassembly does not say which branch is taken -
the machine does. "This loop must be the problem" survives any number of
readings and dies to one breakpoint.
