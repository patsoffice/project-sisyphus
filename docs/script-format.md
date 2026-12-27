# The drive-record script format

Marble Madness drives its non-player objects with a small bytecode. The
interpreter is `$12896` (`sis_script` in `src/script.c`); its programs live in
one contiguous region of the cartridge, `$1D40C`–`$1DEC0`, 2,740 bytes holding
376 instructions across 81 scripts.

## It sequences a state machine, and that is not a quibble

Calling `$12896` a VM is half right and the other half is worth stating,
because the two halves are what the opcode set is divided along.

The VM half is real: there is a program counter (`script_pc`, +$36) that
every operand fetch advances, a return address (`ret_pc`, +$32) with a
`CALL`/`RET` pair, two loop counters each with a saved top, two
conditional branches and an unconditional jump. Fetch, decode, execute,
advance. A plain state machine has none of that.

The state-machine half is where the work happens. The record's `h.mode`
(+$1A) is the state, and the per-frame driver `$13068` dispatches on it:
mode 1 animates one way, mode 2 another, mode 4 sleeps. What the script
mostly does is *set that state and yield*.

`$12896`'s own `cont` flag splits the nineteen opcodes exactly there.
Fourteen set `cont` and keep interpreting within the same frame: the
control flow, the spawn, `VEL`, `MOVE`. Five clear it and return, and
those five are precisely the ones that write `h.mode` or retire the
record:

| | | |
| --- | --- | --- |
| `$01` | `ANIM_ALT` | mode 1 |
| `$02` | `ANIM` | mode 2 |
| `$03` | `WAIT` | mode 0 |
| `$0F` | `KILL` | `sis_recctl(rec, 1, NULL)`: status and mode 0 |
| `$11` | `SLEEP` | mode 4 |

So the accurate description is a coroutine over a state machine: the
bytecode is a sequencer whose instruction set is mostly "become state N
and wake me later", and the frame driver is the machine being sequenced.
Reading it as a general-purpose VM overstates what the programs do;
reading it as a bare state machine loses the call, the loops and the
branches, which the data genuinely uses.

This document describes the format. The instruction set and the stream's shape
are committed C in `src/scriptdata.h`; the programs themselves are generated
into `atari-assets/romdata_script.h` by `tools/scriptgen.py` and are not
tracked. The split and its reasoning are in README.md under "Where a format is
committed and its contents are not".

## The interpreter's state

A script runs out of a drive record (`struct sis_drive_rec`, `src/mobrec.h`).
Four of the record's fields are the virtual machine:

| field | offset | meaning |
| --- | --- | --- |
| `script_src` | `+$3A` | the program, as a pointer |
| `script_pc` | `+$3E` | the next instruction |
| `loop_a` | `+$42` | counter for the `LOOP_A`/`NEXT_A` pair |
| `loop_a_top` | `+$44` | the instruction `LOOP_A` was at |

`loop_b` and `loop_b_top` follow for the second pair. Both pairs are plain
counted loops: `LOOP_A n` stores the count and remembers where it sits,
`NEXT_A` decrements and jumps back while the count is nonzero.

`script_src` is kept as well as `script_pc` because the planter compares it:
`sis_ptrmatch` walks the drive records looking for one already running a given
program, which is what stops a straddling spawn list entry from planting the
same creature twice.

## Instruction encoding

Every instruction is a 16-bit opcode followed by a fixed number of 16-bit
operands. There are 19 opcodes. The operand counts are not stored anywhere in
the data: the interpreter's own switch is the only record of them, which is why
`tools/scriptgen.py` derives its decode table from `src/script.c` rather than
from a table in the ROM.

| opcode | name | words | notes |
| --- | --- | --- | --- |
| `$00` | `SPAWN` | 5 or 9 | see below |
| `$01` | `ANIM_ALT` | 2 | |
| `$02` | `ANIM` | 2 | |
| `$03` | `WAIT` | 1 | |
| `$04` | `LOOP_A` | 1 | |
| `$05` | `NEXT_A` | 0 | |
| `$06` | `LOOP_B` | 1 | |
| `$07` | `NEXT_B` | 0 | |
| `$08` | `IF_NEAR` | 3 | a flag word, then a long: a jump target |
| `$09` | `JUMP` | 2 | operand is a long |
| `$0A` | `CALL` | 2 | operand is a long |
| `$0B` | `RET` | 0 | |
| `$0C` | `FRAMES` | 2 | operand is a long: a frame list |
| `$0D` | `FRAMES_ALT` | 2 | operand is a long |
| `$0E` | `VEL` | 2 | |
| `$0F` | `KILL` | 0 | |
| `$10` | `MOVE` | 0 | |
| `$11` | `SLEEP` | 1 | |
| `$12` | `IF_ALONE` | 2 | operand is a long: a jump target |

These are the counts `tools/scriptgen.py` decodes with and
the spawn host test walked with, each transcribed from `$12896`'s switch
independently; the walk lands on the end of the region only if they
agree with the bytes.

### IF_NEAR resumes inside its own operand

`$08` is the one place the static length above and the interpreter's
advance differ. The instruction is four words, but `$12896`'s not-taken
arm adds 2 rather than 4, leaving the program counter two bytes into the
jump long. The VM's range test (`0 <= op < $13`) then rejects the low
half of that address as an opcode and returns without advancing, so the
script parks there and reads the same word every frame after.

Compare `$12`, whose not-taken arm steps a long pointer and skips all
four bytes. `src/script.c` reproduces both, and nothing about the
difference is visible from the mnemonics.

### SPAWN has two lengths

`SPAWN` takes x, y, z, a flag word and a flavor word: five words in all. When
the flag word is exactly 1 it takes four more, a pair of words and a long. The
long is the head of a publish list.

The flag reaches 2 in the shipped data and only the value 1 takes the long
form, so a decoder that treats the field as a boolean gets 43 of the 83 spawns
right and then desynchronizes. Of the 83, **43 are extended and 40 are short**.

This is the one place the format is genuinely ambiguous without the
interpreter: nothing in the stream marks an instruction's length, so a decode
that guesses wrong about one `SPAWN` mis-parses everything after it. It is also
why the shape macros in `src/scriptdata.h` distinguish `SCR_SPAWN` from
`SCR_SPAWN_PUB` rather than taking a variadic tail.

## Entry points

There are 87 places something enters the stream. 81 are script roots named by
the spawn tables; the other 6 are interior.

### The spawn tables

`$1DEC0` is a directory of six longs, one per level. Each points at a list of
6-byte entries:

```c
struct sis_script_entry {
    uint8_t lo;                 /* +$0  trigger span, low  */
    uint8_t hi;                 /* +$1  trigger span, high */
    const uint16_t *script;     /* +$2  the program, or NULL */
};
```

A list ends at an entry whose `lo` byte is `$FF`. The counts per level:

| level | list | entries |
| --- | --- | --- |
| 1 | `$1DF26` | 13 |
| 2 | `$1DF7A` | 9 |
| 3 | `$1DFB6` | 4 |
| 4 | `$1DFD4` | 12 (one with a null script) |
| 5 | `$1E022` | 5 |
| 6 | `$1E046` | 23 |

`$12E0E` reads `$1DEC0 + level * 4` and dereferences it, which is what a
compiler emits for indexing an array of pointers. Both are declared that way
now: `sis_script_levels[level]`, with the multiply gone.

A **null script** takes the random arm. `$1DED8` holds four sub-tables of four
longs each; the planter picks one sub-table with the LFSR and plants all four
of its scripts, so a single list entry can arm four creatures at once. Only one
shipped entry does this, on level 4.

### The six interior entries

Three are branch targets inside a script: `$1D744` and `$1D78A` are `IF_ALONE`
targets within `$1D70E`, and `$1DE7C` is an `IF_NEAR` target within `$1DE64` --
the only cross-script jump in the data.

Those three are also the **only relocating longs in the stream**, at byte
offsets +876, +946 and +2734, pointing at +824, +894 and +2672. Two of the
three sit at an offset 2 mod 4. That is why `struct sis_script_stream` is cut
into word runs with a real pointer member at each: the linker resolves them, so
nothing has to know the stream's address, and `packed` keeps the odd-aligned
ones where they are.

The remaining three interior entries come from the port rather than the data.
`$1D766` and `$1D7AC` are named by flavor values `$0B` and `$0D`, and `$1D854`
is the program `sis_plantrec` plants, 22 bytes into the script at `$1D83E` and
landing on a `SPAWN`.

### Two scripts straddle a cut

`$1D70E` and `$1DE9E` each contain a relocating long strictly inside them, so
their words land in more than one struct member and no single shape macro can
emit them. The generator emits those two instruction by instruction.

## Shapes

Of the 81 scripts, 73 fall into six recurring sequences and 8 are one-offs.
Only the six have macros, because a name for a one-off would be a
transcription rather than a vocabulary:

| count | sequence |
| --- | --- |
| 38 | `SPAWN_PUB WAIT` |
| 10 | `SPAWN FRAMES SLEEP LOOP_A FRAMES ANIM FRAMES WAIT NEXT_A` |
| 9 | `SPAWN WAIT FRAMES ANIM` |
| 6 | `SPAWN FRAMES ANIM` |
| 5 | `SPAWN FRAMES SLEEP WAIT LOOP_A FRAMES ANIM FRAMES WAIT NEXT_A` |
| 5 | `SPAWN FRAMES SLEEP` |

The macros are named for the opcodes they contain, not for what the sequence
does, because naming a behavior is a claim this project has not verified. The
one exception is `CYCLE`, which stands for the `LOOP_A ... NEXT_A` tail: the
interpreter's `if (loop_a == 0) script_pc = loop_a_top` makes that a loop by
construction.

## Long operands that are not jumps

19 of the 22 distinct long operands point outside the region, at frame lists.
Those stay literal addresses in the emitted C: the frame data has not been
decomposed, because nothing yet reads those lists as C. (This cited
`sis_build` in `src/display.c` as what was outside the ROM3 closure;
both that function and that file went with the abandoned port, and the
builder at `$26F3E` is substituted now as `sis_display_build` in
`src/display_list.c`. The frame lists are still literal addresses.) The three that point back into the
region are the relocations above.

## Checking it

`make check-scriptdata` compiles `src/scriptdata.c` for the 68010, links it at
`$1D40C` with `tools/scriptplace.ld`, extracts the section and compares all
2,740 bytes against `atari-assets/marble_program.bin`, relocations included. It
is the only thing that proves the committed macros and the generated arguments
together reproduce Atari's data, and it fails on a single wrong byte: swapping
two operands in one shape macro moved 74 bytes and reported every one.

The link script is needed because `--section-start` is not enough. The default
link script merges `.rodata.*` into `.rodata` before the placement applies,
landing the stream `0x214` bytes late with every internal pointer wrong.
