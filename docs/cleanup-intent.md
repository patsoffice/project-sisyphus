# Cleanup intent: what this code is supposed to look like

Atari's ROM was compiled from C. So the reimplementation should read
like the C it came from, not like a disassembly transcribed into C.
Every rule below follows from that one sentence, and the stakes are
concrete: this code has to be PROVABLY equivalent to the ROM, which the
differential gates measure, and READABLE as its source, which nothing
measures and which therefore decays unless somebody insists. Ghidra's
output is a starting point, not a destination, and the artifacts it
leaves behind do not merely look bad. They hide bugs. Section 9 below
is a bug that hid in one of them for ten call sites; section 10 is a
cell with two different homes on a host build and one on the board, so
a port and a test can agree on the cartridge and disagree off it; and
section 11 is three field types that were wrong while 167 compile-time
asserts said nothing, because none of them can see a wrong width.

Sections 1 to 9 were written about artifacts to remove. Sections 10 to
13 go deeper: they are about the ADDRESS-SHAPED VIEW ITSELF, which
survived the removal of `mem` and is what still separates this code
from the C it came from.

The two unnumbered sections after the measurements are about the
INSTRUMENTS rather than the code, and they belong here because the
readability this doc argues for is the only defense against what they
describe. A cost row that measured an early return printed a plausible
ratio for a commit, and the thing that caught it was two numbers in one
table read against each other.

This doc is the standing intent, so a later session does not have to
rediscover it or ask for it again.

## What goes, and why

### 1. Bare addresses passed as integers

`uint32_t slot`, `mem + 0x400A9C`, `#define G684 (SIS_DISPBLOCK_ADDR +
SIS_DISP_AT(save_x))`. A number tells the reader nothing, the
compiler cannot check it, and the offset gets respelled at every use
site. A member name says what the thing IS.

`test_collide.c` had `G696` and `DISP + 0x2C` as two names for one pair
of cells, which `records.h` asserts outright is `pub.tile_x`. Nobody
noticed, because neither name says what it points at.

### 2. The `mem` base

An image pointer threaded through every function. It is a lie on the
board, where there is no base at all; it costs a pushed long per call
and an add per access; and measured on `$1A80A` that was the difference
between 1.17x and 0.88x. ROM3 code reaches memory through `SIS_AT`.

Do NOT pass `SIS_AT(0)` as a base instead: `mem + a` on a literal null
pointer is undefined and GCC acts on it.

### 3. Byte arrays for wide fields

`uint8_t pos_x[4]` forces an accessor at every single use, and the
accessor IS the wrapper. Worse, it hides which half of a long is being
read: `rd_be16` on a 4-byte field silently means "the high word."

### 4. `stride`

A `base + i * N` is a missing struct, every time, in test fixtures as
much as in ported code.

### 5. Register names as variable names

`d6`, `a5`, `s19`, `rc`, `r10`. Those are the decompiler's names for
machine registers, not a programmer's names for quantities. 310 of them
in `collide.c` became `dx`, `entry`, `step_x`, `rec_x` and so on.

Watch for a rename that crosses scopes. `s6` was a computed bound in
one arm of `collide.c` and the raw extent byte at `q+6` in another: one
name, two meanings, and renaming both to `x_lo` made the file read as
though they were the same thing.

### 6. Address-shaped function names

`sis_cd00` says where a routine lives. `sis_planehit` says what it
does. The ROM address belongs in a `(FUN_000xxxxx)` tag, which `make
audit` and `tools/coverage.py` count, not in the identifier. Note that
`coverage.py`'s `NAMED_RE` will happily resolve `sis_bc88` to `$BC88`,
an address that is not a ROM function, so an address-shaped name is
also a quietly wrong claim.

### 7. Undocumented constants

The eleven `$3Fxx` height thresholds, the collision box literals, the
flavor dispatch. A magic number with no comment is a fact that nobody
can check, and checking it means a Ghidra session somebody already did
once.

### 8. Context structs carrying addresses

`.g690 = 0x400690u`. These are how an address drifts out of sync with
the code that uses it, and `boardrespawn.c` wiring `.state = 0x400394`
against a `CNT394` that named the same level word is exactly that: a
fixture staged one and read the other, so a case that set the level did
not move the respawn table index at all.

They are also why `test_collide.c` still carries thirteen `G6xx` macros.
Three of them no longer have a reader, but the rest are filled into
those very fields by the fixtures, so they go when the fields do.

### 9. Shifts standing in for structure

`(int16_t)(save_x >> 16)` asks the reader to already know that the high
word of a 16.16 position is the pixel coordinate and the low word a
fraction. A union says it:

```c
union sis_fixed {
    uint32_t all SIS_BE;
    struct {
        int16_t whole;      /* the pixel coordinate */
        uint16_t frac;      /* the fraction below it */
    } SIS_BE_STRUCT w;
} SIS_BE_STRUCT;
```

### 10. `SIS_AT`, and the host image behind it

Section 2 dropped the `mem` parameter and routed every reach through
`SIS_AT`. That was the right first step and it is not the destination.
`SIS_AT(a)` is a cast of an integer constant on the board and
`sis_host_image + (a)` on a host, so a port that uses it is still
reaching memory BY ADDRESS. Atari's routines did not. `$259B4`'s second
instruction is `movea.l #$400018,A2` because `sis_slots` was a variable
the linker placed, not because anything handed it a base.

The target is a real C variable in both builds: an absolute symbol from
`build/memmap.ld` on the cartridge, where `sis_slots = 0x400018` already
puts it at the hardware address, and an ordinary object on a host. Then
`sis_slots[s].h.status = 1` is the source, `SIS_AT` is gone from ports
entirely, and only hardware registers and ROM tables keep an
address-shaped view.

**THIS IS ALSO A LIVE BUG AND NOT ONLY AN AESTHETIC.** `build/memmap.h`
declares a RAM cell as `extern uint8_t sis_slots[452]` and
`build/memmap.c` DEFINES that object for host builds, while `SIS_AT` on
the same host yields `sis_host_image + 0x400018`. The two spellings are
the same bytes on the board and TWO DIFFERENT PLACES on a host, so a
port writing one and a test reading the other agree on the cartridge and
silently disagree off it. That is why the byte spelling has almost no
users: using it on a host writes somewhere nothing reads.

**AND IT IS WHY BYTE ORDER APPEARS AT ALL.** `SIS_BE` and
`SIS_BE_STRUCT` exist because a host overlays types on a big-endian byte
image. They are harness machinery, not program semantics: Atari wrote
`short nslots;` and the 68010 made it big-endian. Real variables on a
host hold whatever a test assigned them, in the host's own order, and
the annotation has nothing left to do. Byte order and the image are one
problem, not two.

A cell cannot cross over alone, which is the thing to know before
starting: a variable and an `at_u16(SIS_x_ADDR)` are different storage
on a host, so every reader moves in one commit. For `sis_nslots` that is
~15 call sites, SEVEN wiring-table fields that pass its address, and ~12
fixtures that stage it.

### 11. Wide fields for byte-sized cells

Section 3 is about byte arrays standing in for wide fields. The inverse
is equally wrong and much better hidden. `$25AF4` is
`move.b #0x9,(0x6c,A2)`, a BYTE store, so `uint16_t unk_6C` forced the
port to reach past its own type to write what the ROM writes.

Width comes from the accessing instruction, every time. A lone `char`
before a word-aligned field is a byte plus the pad the compiler
inserted, and naming it `pad_` says so where a second `unk_` would
invite somebody to use it. A run of bytes the ROM clears as two aligned
longs, leaving the rest alone, is two long FIELDS: a compiler clearing a
twelve-byte array clears twelve bytes, and `$25AA4`/`$25AA8` clear
eight.

**`offsetof` AND `sizeof` ASSERTS CANNOT CATCH THIS.** `records.h`
carries 167 `SIS_CT_ASSERT`s. Retyping `unk_6C` and `unk_D0` from words
to bytes and `unk_22` from a twelve-byte blob to two longs fired NOT ONE
of them, because the struct's total size and every following offset
stayed identical. Those asserts catch a reordered field and are blind to
a wrong width, which is the error that costs. Read them as what they
are, and do not take their number for coverage.

### 12. A byte-order helper left in a port

`wr_be32` or `rd_be16` surviving in a routine marks a field the map has
not named. Everywhere a field exists, plain assignment is correct and
the declaration carries the order. So the helper is not a style
question: it is a pointer at the exact bytes still untyped. In a fully
recovered routine there are none.

### 13. Fixtures that stage an image

The rule for ports applies to their tests. A fixture should ASSIGN
VARIABLES, not write bytes into an image at addresses it chose.

`memset` is the tell. Clearing a record by length invites the length to
be wrong, by a record and a half or by stopping short, and either reads
back as a cleared slot. A `static const struct sis_player_rec blank` is
zero without anybody clearing it, and `rec = blank` is one typed store
the compiler sizes.

An invented address is worse than a wasted line, because a fixture that
picks its own base can contradict the memory map and pass. `test_setup.c`
staged FOUR slot records at `$100` and asserted on all four; the real
cell holds TWO, and `$4001DC` is `sis_olist`, so slots 2 and 3 were
assertions about the object list. Nothing could tell, because at `$100`
there was room for as many as the fixture cared to write. The same
fixture asserted a tile pair at `$604` and `$606` while the routine
published to `$400696` and `$400698`, so the marker it guarded was never
overwritten and the check could not see the republish it stood for.

A staged value chosen to make existing expectations hold is the same
fault in a smaller place. `$40097E` was staged at `$200` because a
retired `scroll_ref` field had carried `$200`, which is a number this
project invented; the ROM reads that cell live.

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

## The discipline around the work

- Targeted tests while iterating, the full gate before a commit. One
  binary per edit; the gate set is about five minutes and belongs at the
  end, not in the loop.
- Measure the cycle ratio as part of adding a routine, not afterwards.
- Prove the witness before writing a differential row, then teeth-test
  it. A row whose compared calls all take a path with no effect agrees
  with a broken port.
- Small reviewable commits, roughly one routine's worth each.
- **Pick the next routine off the frontier, and derive the frontier.**
  `src/romcall.h` declares every ROM routine our substituted code still
  calls, and those are the leaves worth taking first: the argument is
  known, the call site exists, and converting one removes a boundary
  rather than moving it. That file is hand-written, so `make frontier`
  computes the same set from the ROM's call graph against
  `build/redirects.txt`, and `make audit` fails on a disagreement.
  Once the frontier empties, rank callers by how many boundaries a
  conversion closes against how many it opens. `README.md`'s "Choosing
  what to substitute next" has the formula and the current numbers.
- **A TOOL THAT RANKS OUR SOURCE TREE MEASURES THE WRONG THING NOW, and
  it fails silently.** `make candidates` ranked addresses a port in
  `src/` already claimed, which was right while every routine was
  pre-converted and waiting to be wired in. When the ports moved to
  `old-ports/` both of its input sets emptied, so it reported "0
  substitutable candidates" and went on reporting it: a tool measuring
  nothing reads exactly like a tool reporting nothing to do. The same
  shape bit `tools/movie_census.py`, which read `routines.rhai` to
  decide what was substituted and so counted retired rows, labeling four
  unconverted routines as done. Both now read `build/redirects.txt`,
  which is derived from the linked image and cannot disagree with what
  the romset patches. **When a tool's answer stops changing, ask what it
  is reading before believing it.**
- Verify, never trust a map. Any outside description of the ROM is the
  question; Ghidra and Phosphor are the answer. This was written about
  `reference/marble-love`, which has since been dropped for paying too
  little to be worth the rule, but the rule outlives it and covers
  anything that lands under `reference/` next.
- **A ROUTINE IS WRITTEN FROM THE ROM, NEVER BY EDITING THE PORT BESIDE
  IT.** This is the rule the rest of the doc depends on, because every
  antipattern above arrived by someone improving a transcription instead
  of replacing it. Open Ghidra and the map, write the routine as its
  source, and use the existing port only to find the citations somebody
  already earned. Carrying its shape forward is how `pu[0x18]` outlived
  the context struct that justified it, and how a fixture's invented
  `$100` outlived the field that read it.
- **`records.h` IS A HYPOTHESIS WITH A TYPE ATTACHED, not a reference.**
  Of its 217 field declarations, 60 are named `unk_` or `pad_`, which is
  28% admitted unknown; some of the named ones are wrong, and the names
  mislead in both directions. `state_addr` was read as a game state for
  months when `$400394` is the LEVEL, zero based. A field offset that
  carries the instruction which proves it is evidence. A field with a
  confident name and no citation is a guess, and it reads exactly the
  same. Re-derive a record's fields when you rewrite a routine that
  touches it, and do not treat the file's authority as settled.

## Outstanding

**THIS WORKLIST WAS THE PRECEDING PORT'S.** The rules above still
govern and are why `make audit` exists; the items below counted
artifacts in files that now live in `old-ports/`, so a count here says
nothing about the current tree. The current port writes each routine
from the ROM, which is how these artifacts are avoided rather than
cleaned up. Read this section as the catalog of SHAPES to watch for.

- **THE ANIMATION DATA SHOULD BE C, NOT BYTES.** The frame scripts at
  `$20FAA`, `$20FB6`, `$20FD2` and `$20FDE` are arrays of
  `struct sis_frame *` ended by `-1`, and every reader walks them as
  ROM bytes: `at_u32(cursor)` for the pointer, then `SIS_AT` on the
  result for the frame. That is decoding a pointer at runtime that a
  compiler should have emitted.

  The precedent is already in the tree. `tools/romdata.py` emits
  `atari-assets/romdata_respawn.h` as declared arrays with a real
  `const struct sis_respawn_pt *const sis_respawntab[6]`, and its own
  note is the argument: the compiler emits the pointers for whichever
  target, so nothing needs decoding or rebasing. Frames want the same
  treatment, after which `frame_cur` is a
  `const struct sis_frame *const *` and reaching a frame is `*cursor`
  on both targets.

  **The condition is that every reader is in ROM3.** Emitted C arrays
  do not live where Atari's code expects them, so the data can only
  move once no genuine ROM routine reads it: substitute the whole
  reader closure and the question disappears. That is what the respawn
  table did, by a shortcut - it had one reader and the port replaced
  it. The other two ways out are special cases of the same test: data
  nothing in the ROM reaches, or data left byte-identical at its
  original address.

  So this is a CLOSURE to enumerate, not a per-script judgement. The
  readers found so far are `sis_132e0` (advances the cursor, reloads
  from `+$46`/`+$4A`), `sis_pubreq` (the `-1` test and the publish),
  `sis_13068` (the flavor-`$19` gap), `sis_script` (opcodes 0, `$0C`,
  `$0D`), `collide.c`'s type-`$0C` arm (the collision box), and
  `display.c`'s builder (seven reads of `+$42`). `sis_rstep` walks the
  player record's own frame script at `+$5A`, which is the same data
  through a different field. Check each against `nm build/rom3.elf`
  before trusting that list to be complete.

  `struct sis_frame`'s `+$00` and `+$08` are also still unidentified,
  so the type cannot be emitted faithfully yet regardless.

  Until then `sis_ptr` is the honest spelling: it says pointer without
  claiming the data has been decomposed.
- THE RECORD SET IS DONE. Every wide field of `sis_rec_head`,
  `sis_disp_pub`, `sis_dispblock`, `sis_plane_rec`, `sis_sight_entry`,
  `sis_marble_rec`, `sis_player_rec`, `sis_acid_rec`, `sis_drive_rec`,
  `sis_enemy_rec` and `sis_desc` carries a real type. The one deliberate
  exception is `sis_player_rec`'s `def_cur`, for the reason above.
- Routines that still take a record as a `uint32_t` ADDRESS rather
  than a pointer. Two in `slots.c` reach `sight` and `desc` by
  `base + offset + index * size`; the offsets and the stride are named
  now, but they cannot be member access until the routines take a
  pointer. The entry below lists the eleven that still do this; the
  two in `slots.c` are the same disease reached through a sub-array
  rather than the record head.
- ~~`sis_script(uint32_t slot, ...)`, the last bare slot.~~ **Done
  2026-12-23**: it takes `struct sis_drive_rec *`. What unblocked it
  was naming the five fields that used to sit inside one
  `unk_26[0x10]`, since a member with no name has to stay an offset.
  Two `base + i * $56` walks went with it, in `sis_scriptereq` and
  `text.c`'s `text_loop4`, and `sis_13068` now hoists one cast for
  the seven call sites that had three inline copies of it.

  **"The last" was wrong**, which is worth recording rather than
  quietly fixing. `sis_script` was the last one this list had been
  TRACKING, and the entry read as though it were the last one that
  existed. The `drv_`/`rec_` accessor families in `records.h` are what
  let the others stay that way: they take a `uint32_t rec` and name
  the field, which is halfway and comfortable enough to stop at.
- ~~`sis_recctl(uint32_t rec, ...)`~~ **Done 2026-12-23**: it takes
  `struct sis_drive_rec *`. It was the only address `script.c` still
  handed out, and both callers held a typed pointer and spelled
  `SIS_OFF` to reach it, which was the seam `sis_script` had just
  lost. The kind needed no guessing: +$3A, +$1E and +$1F are
  `script_src`, `flag1e` and `flavor`, declared on no other record.

  `rom3_12f44` keeps the raw long and casts, since the ROM pushes a
  number there; that is the one boundary where it is really a number.
  `SIS_OFF(rec)` in the sub-1 arm is the other, and it is symmetric
  with `sis_pubreq` writing `SIS_OFF(slot)` into the same cell.

  Three more `base + i * stride` walks went with it, in the transition
  planter's two plant sites and its 25-record sweep.
- **TEN routines still take a record as a `uint32_t`**: `sis_121b8`,
  `sis_17934`, `sis_132e0`, `sis_13068`, `sis_150d0`, `sis_253ec`,
  `sis_176d2`, `sis_foestep`, `sis_foetick` and `sis_text`. Nothing
  forces the next one, so pick by what else it unlocks rather than by
  position in this list.
- the collision host test: `mem` 985 times, `SLOT` and `BASE0`
  arithmetic, the `G69x` macros. Deliberately parked until the structs
  land, because the conversion is much smaller afterwards.
- The address-carrying context fields in `respawn.h` and
  `board_rsp.c`, which block the last of those macros.
- 176 address-named fields across nine headers.

## Two rules for mechanical conversion

Both of these are written down because a script broke them in the
session that migrated the first three structs, and in both cases the
code still compiled.

**The scope of a conversion is a TYPE, not a field name.** Converting
every `->pos_x` on the strength of `sis_rec_head` having a `pos_x` also
converted `sis_hud_rec`'s own `uint8_t pos_x[2]` in `text.c`, which is a
different field of a different width in a different record.

**A converter must know each field's WIDTH and refuse a mismatch
rather than guess.** `rd_be16` on a `uint8_t[4]` reads bytes 0 and 1,
the HIGH word. A cast of the migrated `uint32_t` takes the LOW word.
Ten sites changed meaning that way and the build stayed clean; one host
fixture, `f6`, is the only thing that caught it. The correct mapping is
by accessor AND field:

```
field 4 bytes, rd_be32  ->  X.all
field 4 bytes, rd_be16  ->  X.w.whole      (the word rd_be16 read)
field 4 bytes, wr_be32  ->  X.all = V
field 4 bytes, wr_be16  ->  X.w.whole = V  (the low word is untouched)
field 2 bytes, rd_be16  ->  X
field 2 bytes, wr_be16  ->  X = V
```

Anything else is a width mismatch and should raise.

One more, cheaper to learn here than again: a converter that resumes
scanning PAST its own replacement never visits an accessor nested in the
value it just wrote, so `wr_be32(v, rd_be32(v) - n)` leaves the inner
read behind. Resume at the start of the replacement, or iterate to a
fixed point.
