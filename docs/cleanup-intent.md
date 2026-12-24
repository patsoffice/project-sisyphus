# Cleanup intent: what this code is supposed to look like

Atari's ROM was compiled from C. So the reimplementation should read
like the C it came from, not like a disassembly transcribed into C.
Every rule below follows from that one sentence, and the stakes are
concrete: this code has to be PROVABLY equivalent to the ROM, which the
differential gates measure, and READABLE as its source, which nothing
measures and which therefore decays unless somebody insists. Ghidra's
output is a starting point, not a destination, and the artifacts it
leaves behind do not merely look bad. They hide bugs. Section 9 below
is a bug that hid in one of them for ten call sites.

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

## The discipline around the work

- Targeted tests while iterating, the full gate before a commit. One
  binary per edit; the gate set is about five minutes and belongs at the
  end, not in the loop.
- Measure the cycle ratio as part of adding a routine, not afterwards.
- Prove the witness before writing a differential row, then teeth-test
  it. A row whose compared calls all take a path with no effect agrees
  with a broken port.
- Small reviewable commits, roughly one routine's worth each.
- Verify, never trust a map. Any outside description of the ROM is the
  question; Ghidra and Phosphor are the answer. This was written about
  `reference/marble-love`, which has since been dropped for paying too
  little to be worth the rule, but the rule outlives it and covers
  anything that lands under `reference/` next.

## Outstanding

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
  `sis_row_rec` and `sis_desc` carries a real type. The one deliberate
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
- `tests/test_collide.c`: `mem` 985 times, `SLOT` and `BASE0`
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
