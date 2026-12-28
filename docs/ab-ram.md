# Side-by-side work RAM diff

> **NONE OF THE THREE TARGETS THIS FILE IS BUILT ON STILL EXIST.**
> `check-ab`, `check-writers` and `check-calls` were removed with the
> cartridge build they booted, so every command below dies on "No rule
> to make target", which reads like a broken checkout rather than a
> retired gate. `build/romset` is gone the same way; the sets today are
> `build/romset-stock` and `build/romset-mod`. Checked 2026-12-27.
>
> What is kept is the RAM findings: the cells, the writers and the
> attract-state chains were read off the board and do not depend on
> which target read them. `tests/phosphor/ab_ram.rhai` is still here.
> The port names cited throughout (`sis_hitbox`, `sis_freescan`,
> `sis_ghoststep` and the rest) belong to the port now in `old-ports/`
> and are not in `src/`; two of them name things this game does not
> have.

`make check-ab` runs our cartridge beside the real one and compares
work RAM. It is the only check that drives two machines: `--machine`
binds the real set and `tests/phosphor/ab_ram.rhai` opens
`build/romset` itself, so one invocation holds both.

Recorded 2026-12-13 against `MAME_ROMS=~/ws/mame-runtime/roms`.

## Why work RAM first, and the call trace second

The obvious A/B is "do both machines call the same routines". For most
of this project that was blocked - not by Phosphor, but on a
name-to-address map that did not exist.

Only about half our ports carry their ROM address in the symbol name.
`sis_13ee6` does; `sis_hitbox`, `sis_freescan` and `sis_ghoststep` do
not. A symbol scan found 105 address-named ports against 217 ported
routines, both figures the abandoned port's, and `tools/coverage.py`
cannot supply the remainder: it
scans whole files for cited `$XXXXX` addresses, so it knows THAT an
address is ported, not which C function is its subject.

Work RAM needs no map. Both machines use identical addresses, so a
cell is a cell on both sides, and a difference names its own location.
That is why it came first.

**The map now exists.** `tools/callmap.py` reads each port's address
out of its own documentation - see the README's "ELF symbols" section
for the four shapes and the three self-checks - and `make check-calls`
ran the call trace it unblocked: 216 of 221 cartridge routines mapped,
the three unattributed being the three unported ones. `make callmap`
still builds the map and now reports 183 tagged functions with 39
cartridge entries unattributed, this port being an earlier way along
the same road. The two reports
answer different questions and both are worth running:

| check | question |
| --- | --- |
| `check-ab` | *whether* the two machines differ, by work RAM cell |
| `check-writers` | *which routine* wrote a differing cell |
| `check-calls` | *which routine was called*, and where the two sequences first part |

A call trace sees what RAM cannot: a routine the real ROM enters and
we never do leaves no diverging cell to find if nothing downstream of
it has been wired yet. That is exactly how the `$10054` self-test hook
surfaced - `$1ACE0` at frame 27 on the board and never on ours, with
work RAM agreeing throughout because neither machine had written
anything different yet.

## Reading the report

Two counts matter more than the percentage.

**blank-ours** is a difference where the real machine holds a value and
we hold zero. That is the common case and it is a worklist, not a
fault: our cartridge dispatches two master states and reaches a
fraction of the frame.

**Cells where both are non-zero and disagree** are the interesting
kind. Those mean a wrong value rather than a missing one, and the
script lists them individually because that is what would catch a bad
port. At the recorded baseline there are nine, and several are
expected - `$4003F0` is the pacer heartbeat and `$400014`/`$400016`
the VBLANK pair, which differ because main's loop is not the ROM's.

## Agreement can be vacuous

A region where both sides are all-zero agrees 100% and proves nothing.
This is why the report prints a live byte count per region: at frame
1800 the foe, ghost and `36 x $10` tables agree perfectly and are
almost entirely dead on both machines. Read those lines as "no
evidence" rather than "correct".

`$401C28` upward is excluded from the verdict outright. Our `.bss` and
stack live there, so those bytes answer a different question on each
machine.

## The anchor

Frame 1800 in attract with no inputs, the same anchor
`docs/s2n-baseline.md` establishes as deterministic. Both machines are
asserted to be at the same frame before anything is compared, so a
difference cannot be a timing artifact.

## Baseline

| region | agree | differ | blank-ours | live-real |
| --- | --- | --- | --- | --- |
| control words `$400000` | 75% | 6/24 | 4 | 7 |
| player slots `$400018` | 73% | 122/452 | 121 | 133 |
| collision boxes `$4001DC` | 21% | 341/436 | 341 | 341 |
| FSM block `$400390` | 50% | 55/112 | 48 | 57 |
| control `$400400` | 75% | 347/1420 | 345 | 364 |
| text records `$40098C` | 83% | 4/24 | 2 | 2 |
| marbles `$4009A4` | 100% | 0/248 | 0 | 1 |
| 25 x `$56` `$400A9C` | 83% | 351/2150 | 351 | 375 |
| foes `$401302` | 100% | 0/384 | 0 | 3 |
| ghosts `$401482` | 100% | 0/462 | 0 | 6 |
| 36 x `$10` `$401650` | 100% | 0/576 | 0 | 0 |
| 9 x `$28` `$401890` | 100% | 0/360 | 0 | 8 |
| 10 x `$38` `$4019F8` | 100% | 0/560 | 0 | 9 |

5982 of 7208 counted bytes agree (82%), 1306 live on the real machine.

The script's `FLOOR` is 78%. It is a regression guard, not a target:
a drop means our cartridge stopped filling something it used to fill.
Raise it as wiring lands.

## What the baseline points at

`$4001DC` is the weakest region at 21%, and every one of its 341
differing bytes is blank on our side. It holds collision boxes: a
stride-14 record of six bound words, pre-filled with `$7FFF` for "no
box". The filler is `$1B12A`, ported as `sis_hitbox`, caught in the
act by a write watchpoint at `$1B58A` and `$1B592`.

Nothing constructed a `struct sis_hitbox` in either board module, so
that routine is ported, has no board context,
and has no decline counter - which is exactly the class of gap this
tool exists to find. The pending record covers `$10FCE`'s arms and the
decline counters cover the five remaining null sub-contexts; a ported
routine with neither was invisible to every check before this one.

## Targeted: who writes it

`make check-writers` (`tests/phosphor/ab_writers.rhai`) is the sharp
version. It watches a short list of cells on both machines and
reports, per cell, which routine wrote it - resolved to a function
name through `build/marble.elf` on the ROM side and `build/game.elf`
on ours, then canonicalized to the ROM address both names carry so
`FUN_0001464a` and `sis_1464a` compare equal.

A `REAL ... MISSING HERE` line names a routine the ROM runs and we do
not. That is a worklist entry; the percentage in the table above is
not.

### What it found, 2026-12-13

Over 1800 frames on the `$400390` FSM block, every write we are
missing comes from four routines:

| cell | missing writers |
| --- | --- |
| `$400390` | `$117B2` |
| `$400392` | `$1101E` ×2, `$117B2` |
| `$400394` | `$11452`, `$117B2` |
| `$400396` | `$11452` (`$1464A` matches on both sides) |
| `$40039A` | `$10504` ×3, `$117B2` ×707, `$28788` ×712, `$28CA6` ×2 |
| `$4003E2` | `$11452` |

**`$117B2` is the root, and `$40039A` shows why.** That cell is a
per-frame handshake: `$117B2` sets the latch 707 times over the
window and `$28788` clears it 712 times. Our `sis_28788` is a correct
port and guards the work on `if (mem[v->latch] != 0)` at `$2879E` -
so with nothing setting the latch, that block never runs, the frame
counter never advances, `hscroll` never takes `vscroll`, and
**`$4003AE` never picks up `flip`**. The option word not updating is
why the builder renders to one page forever.

So a single missing handshake accounts for a column of symptoms, and
no amount of RAM diffing would have said so. `main()` not running
`$117B2`'s per-frame loop is the thing to fix; `$11452` (arm 1's
`setupm`) is second.

Both have landed since, `$11452` on 2026-12-27 as `sis_attract_step`.
The finding above is kept at its date rather than rewritten: what it
names is the chain, and the chain is what outlived the two ports.

### Following one chain to its root, 2026-12-13

After `$117B2` and `$11452` landed, the FSM block's writer diff came
down to two gaps: `$1101E` writing `$400392` and `$10504` writing
`$40039A`. Chasing the first one found a single unported routine
under it.

Both machines agree exactly at frame 600 - `$4003EA` zero, `$4003E4`
at 1, `$400392` zero - so nothing diverges there. Sampling forward
puts it between frames 1200 and 1500, where the real machine's
`$400392` goes 0 to 2 and `$40075A` starts counting while ours sit
still.

`$4003EA` is zero on BOTH machines, so arm 1's `ea >= $0C` kick is not
what fires. The writer diff names the other candidate: `$40075A` is
written once by `$1815A`, which our side never does. From there:

    $253EC  calls $17F66 at $2573A, $2575E and $257CC
    $17F66  calls $1815A when the mode word reads 1
    $1815A  writes $40075A
            -> arm 1's countdown rotates $400392
            -> $11452 runs repeatedly, its count passes 7
            -> $400392 reaches 3 and attract advances

`$17F66` and `$1815A` are both substituted. `$17F66`'s only ROM caller
is `$253EC`, which was **not** ported when this was written and still
is not: it sits on the frontier, and at net +8 with 11 boundaries closed
it is one of the better picks left, barred from an `ab_sub` row only
because attract never enters it. Those two figures were +6 and 10 when
this paragraph was written; both moved because the routines below it
landed, which is the same arithmetic the README's frontier row explains.

So the single thing holding attract at state 1 was one unported
routine, reached by following writers rather than by reading flow. That
is still where it stands, which makes this the one chain in this file
whose conclusion outlived the port that found it.

### $16EC6's two contexts, as far as they are mapped

Wiring `$16EC6` is what would put tiles on the playfield: it calls
`$18FD0` and then `$1A444`, and `$1A444` is what calls `$1A9CC`, the
routine the writer diff names as the real machine's playfield painter.

**`sis_level` is complete**, every field cited to the instruction in
`$16EC6` that names it rather than to the field's own name:

| field | address | instruction |
| --- | --- | --- |
| `level` | `$400394` | `$16ECA` |
| `lvlrec` | `$400474` | `$16ED0` |
| `rectab` | `$2BE00` | `$16EDE`, indexed `level x 4` |
| `tab662` | `$239A0` | `$16EEC` |
| `cell662` | `$400662` | `$16EF2` |
| `tab664` | `$239AC` | `$16F1E` |
| `cell664` | `$400664` | `$16F24` |
| `srchbase` | `$40065A` | `$16F34`, from `lvlrec+$26` |
| `total` | `$40097C` | `$16F4A`, from `lvlrec+$10` |

Its `bank` is a `sis_accessreq` staging witness - 12 bytes, which is
inside the 20 `.bss` has left.

**`sis_build` is four of thirteen.** `lvlrec` is `$400474` (`$1A44C`),
`beat` is `$4003F0` (`$1A4F8`), `playfield` is `$A00000`, and `refs`
is **`$400478`** - which `sis_16ec6`'s own comment states, since
`$18FD0` reads `$400474` and writes `$400478`. An earlier guess here
said `refs` was `$400A9C`; that address is the target of the
1056-long clear loop at `$1A4C4`, which is a different field.

The other nine arrive by displacement rather than as operands, so a
static sweep cannot see them and a harvest is the tool. That needs a
level record the routine will accept, and a synthetic one does not
work: `$1A550` walks a word list through `lvlrec+$08` until a word
whose `& $FFFE` is `$FFFE`, `$1A54A` bounds its first loop by
`lvlrec+$1A`, and satisfying those two still left the routine
wandering into BIOS RAM after four million cycles. The next attempt
should lift a REAL record off the running ROM - `$16EC6` writes
`$400474` exactly once, so it can be read there - rather than
inventing one.

Also: `sis_16ec6` dereferences `b->refs` and hands `b` to
`sis_1a444` with neither guarded, so `level` and `build` have to be
wired together. The gate in `sis_11452_pass` tests both now; it
tested only `level` until this was noticed.

#### The level record is in ROM, which is why two fixtures failed

`$16EC6` does not build a level record, it LOOKS ONE UP: `$2BE00 +
level*4` is a pointer to a record in the cartridge. Catching the one
write `$16EC6` makes to `$400474` shows it holding `$2BEE2`, and that
record's own fields explain both dead fixtures - `+$1A` is **66**, so
loop 1 runs sixty-six times, and `+$08` is `$2C1EA`, a real
terminated word list in ROM. Inventing a record was the wrong
instinct: there is nothing to invent.

A harvest works from NATURAL ENTRY and not from a plant. Planted on a
fresh machine `$16EC6` has no initialized state and wanders into BIOS
RAM; entered naturally it arrives at frame 311 from `$11550` - which
is `$1154A`'s `jsr $16ec6` - and returns after 7,067,519 cycles over
1777 distinct PCs. That harvest is ISR-polluted, since the routine
spans frame waits, so it is a candidate list and not a field map.

`sis_build` is six of thirteen, each cited:

| field | address | instruction |
| --- | --- | --- |
| `lvlrec` | `$400474` | `$1A44C` |
| `cells` | `$400A9C` | `$1A452`, and the painter's source at `$1A5F4` |
| `refs` | `$400478` | `$1A466`, and sis_16ec6's own note |
| `rowtab` | `$1EB3A` | `$1A60C` |
| `playfield` | `$A00000` | `$1A618`, added just before the painter |
| `beat` | `$4003F0` | `$1A4F8` |

The painter loop is the whole point of the context and now reads
plainly: source `$400A9C` advancing 352 bytes a row, destination
`$A00000 + rowtab[row]`, handed to `$1A9CC`. Our `sis_1a9cc(mem,
b->playfield + off, ...)` is that call.

`cells` is confirmed twice over: the ROM clears 1056 longs from it at
`$1A4C4` and `terrain.c:475` clears `0x420` from `b->cells`.

Still uncited: `cellend`, `armtab`, `armsel`, `armword`, and the
`paint` and `tclass` sub-structs. `cellend` is derivable - `$1A444`'s
tail runs a second clear whose count `terrain.c:541` spells as
`(cellend - cells) / 4`.

#### Why it still does not draw: the level data is not in our image

`sis_level` and `sis_build` are now fully mapped - all thirteen build
fields and all nine level fields, each cited to the instruction that
names it. Attaching them to `board_setupm` faults the board: **40
address errors from frame 509, each reading `$FFFFFFFF`**.

The cause is the image, not the contexts. `rectab` is `$2BE00`, a
table of level-record pointers:

    real ROM  $2BE00:  00 02 be e2  00 02 c5 4c  00 02 cd 9e ...
    our image $2BE00:  ff 60 59 8f  48 e7 30 3e  24 6f 00 24 ...

`48e7303e` is a `movem.l`. That is our own compiled code - `$2BE00`
sits in region B2 and `.text_c` occupies it. So `rectab[0]` reads
`$FF60598F`, which is dereferenced and faults.

This is a genuine data-absent case, unlike the `$1F1CA` ramp that
turned out to be present all along. `tools/extents.py` cuts only
`$1D35F-$251DD`, and the records at `$2BEE2`, `$2C54C`, `$2CD9E` and
`$2D648` are all past it.

#### Carrying it: the blob is an array, its start is a symbol

The first reading of this said we would have to give that space back
from code, and be byte-exact with the original to do it. That is
wrong, and so is the follow-up that said the blob's own pointers fix
its address. Both treat extracted bytes as immovable.

`$2BEE2`'s `+$08` holding `$2C1EA` does not mean "address `$2C1EA`".
It means "blob start plus `$3EA`". So the extractor emits each
in-blob pointer as an expression:

    _level_data + (value - 0x2BE00)

and the linker resolves it wherever the section is placed. `rectab`
becomes `&_level_data`. No absolute survives and nothing is pinned -
the blob goes wherever there is room, in any region.

**The bank-window pointers stay absolute**, which is the one real
distinction. `$2BEE2`'s `+$00` is `$819B4` and its `+$26` is
`$81874`, both in the `$80000` Slapstic window: those are hardware,
not array. Only longs landing inside the blob's own range relocate.

Which fields are pointers is known rather than guessed, because the
port reads them - `+$08`, `+$0C`, `+$1C` and `+$20` are in-blob,
`+$00` and `+$26` are bank-window.

So the work is in `tools/extents.py`: cut the run, and emit it with
the in-blob longs rewritten as symbol-relative. The existing
`$1D35F` run does not need this because nothing addresses into it by
pointer; this one does.

Both contexts are kept and exported rather than deleted. The mapping
is the expensive part and it is done.

#### The extent, and which longs relocate

The shape, without the archaeology: the table at `$2BE00` holds **six**
descriptors, each with a `$2E` header, with pointer fields including
`+$04` (tile-word table) and `+$2A` (extra-byte table), two this
project had not accounted for.

The lead came from a `marble-love` doc, which is no longer vendored
here. The layout above is not held on that citation: it was confirmed
against the ROM in Ghidra when it was written, and `+$14`'s
`start[2][2]` has since been read back out of `$259B4` itself, which
indexes it per player at `$259E2`.

**The extent is `$2BE00` to `$2FF27`, 16680 bytes.** It is bounded
above by code, not by guesswork: `tools/rom_functions.txt` lists
nothing between `$2BC5C` and `$2FF28`, and `$2FF28`, `$2FF40` and
`$2FFB8` - the bank switchers - sit at the very top of the cartridge
above the data.

Every pointer field classifies cleanly, measured across all six
descriptors on the real ROM:

| fields | all six | treatment |
| --- | --- | --- |
| `+$08` `+$0C` `+$1C` `+$20` | in-blob | relocate to `_level_data + delta` |
| `+$00` `+$04` `+$26` `+$2A` | `$80000` bank window | leave absolute |

The `$80000` column needs no thought at all: those are the Slapstic
window, Phosphor emulates the banking, and to our C they are ordinary
reads. Marble Love has to model it because it has no emulated
hardware; we do not.

**THE DESCRIPTORS ARE A SMALL FRACTION OF THE WORK.** Scanning every
2-aligned position in the blob for a long that lands back inside it
finds **354**, against the 24 the six descriptors' four fields
account for. The hits from `$2BF10` run `$2C27C`, `$2C290`,
`$2C2A4`, `$2C2B8` at a regular stride of `$14` - a genuine pointer
table, not coincidence.

So the range rule is not a convenience that happens to cover the
field list, it is the mechanism: rewrite any long whose value falls
in `[$2BE00, $2FF28)`. Reasoning field-by-field was the wrong
granularity, and the sub-pattern tables that looked like the next
problem are not one - their entries all point at the bank window.

The 354 figure is a scan of every 2-aligned offset, so it is an
upper bound: a non-pointer long that happens to land in range is
counted too, and at stride 2 some hits are the tail of one pointer
overlapping the head of the next. A 4-aligned scan from each table's
own base is what would tighten it.

Placement is free once the longs are symbol-relative, so this does
not need `$2BE00` back from code. It needs 16680 contiguous bytes
anywhere - and `docs/cartridge-expansion.md` says Marble leaves
ROM3's four sockets empty, a 64KB window at `$030000-$03FFFF` that
the motherboard already decodes and MAME already maps
(`map(0x000000, 0x07ffff).rom()`). A stock romset declares no chips
there, so that part is a phosphor-side ROM-set question.

#### It does not fit in 128KB, and here is the arithmetic

`tools/extents.py` now emits the blob relocatable - `make` produces
`atari-assets/level_2be00.S` with 354 symbol-relative longs - so
placement is free. It is still blocked, and the reason is capacity
rather than addressing.

Free space per region, from `build/game.map` against the bounds in
`sys1.ld`:

| region | capacity | used | free |
| --- | ---: | ---: | ---: |
| A1 `$100A0-$17FFD` | 32606 | 22578 | 10028 |
| A2 `$18000-$1D35B` | 21340 | 19544 | 1796 |
| B1 `$251DE-$27FFD` | 11808 | 11052 | 756 |
| B2 `$28000-$2FFFD` | 32766 | 29910 | 2856 |
| | | **total** | **15436** |

The blob is 16680 bytes. So even with every section repacked to
remove all internal padding, the image is **1244 bytes short** - and
that is before contiguity, which rules it out anyway: the largest
single hole today is 6306 bytes, between `.text_e` and `$17FFE`.

So ROM3 is not a preference. `docs/cartridge-expansion.md` has the
hardware: Marble leaves sockets 17D/18D/17E/18E empty, the
motherboard decodes `$030000-$03FFFF`, and MAME maps the range
already (`map(0x000000, 0x07ffff).rom()`).

What stops it being done here is the romset, not the build.
`tools/cartrom.py` splits `build/game.bin` into the eight program
chips the `marble` driver declares and **refuses any entry outside
that set**, so a 192KB image has nowhere to put chips 9-12. Phosphor
would need a `marble` ROM-set variant with those four sockets
stuffed; until then `sys1.ld` cannot place the section, `_level_data`
cannot be linked, and `rectab` cannot become `&_level_data`.

Everything upstream of that is done: both contexts mapped and
exported, the extractor emitting relocatable data with a self-check,
and the extent proven against the function inventory.
