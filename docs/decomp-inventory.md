# Decomp inventory: first pass

Source: headless Ghidra 12.2 import of `atari-assets/marble_program.bin`
as raw binary, `68000:BE:32:default`, base `0x0`. Import and
auto-analysis succeed (7 s). Image base and language confirm the
recipe; what follows is read off that analyzed program.

**READ THE ADDRESSES, NOT THE PORT DESCRIPTIONS.** The sections from
"yce list and emitter port" onward were a progress log for the port that
now lives in `old-ports/`, written slice by slice as routines landed.
Three things in them have expired and the ROM facts beside them have
not:

- the file names are gone. Each entry used to open with
  "`src/slots.c` gains ...", naming a file that moved; the openings now
  lead with the routine instead. No entry says anything about what is
  substituted TODAY, and `tools/frontier.py` plus `src/rom3.c` are the
  only honest answer to that.
- the vector provenance is unverifiable. Twenty entries credit a
  `/tmp/*_model.py` script, and every one of those is deleted. A model
  written beside a port confirms the port rather than the ROM in any
  case, so treat those claims as history, not evidence.
- **the C shapes described are the ones that must NOT be copied.** Where
  an entry says a block "enters as one base address with `$66A`-relative
  offsets, matching the mem-offset idiom", or an emitter works "over a
  flat byte array", it is describing exactly what `AGENTS.md` now
  forbids: a routine is written from the ROM, reaching named cells
  through a record type, never a base plus an offset. Those sentences
  are a record of how it was done before, and reading them as a
  recommendation is the one way this file can still do harm.

What stays good is everything an address anchors: the table contents,
the bit layouts, the live register dumps, and the gap analysis. Those
were read off the ROM and off a running machine.

## Anchors

| Address | Contents | Ghidra state |
|---|---|---|
| `$10000` | `JMP $100A8` (main entry) | Decoded in GUI; `FUN_000100a8` exists |
| `$10006` | `JMP $10116` (VBLANK) | Confirmed, thunk created |
| `$1000C`, `$10012` | `JMP $1018E` | Decoded in GUI after per-slot clear |
| `$10018` | `JMP $1018E` | Confirmed, thunk created |
| `$1001E` | `JMP $0017E`, resolving to `FUN_00004d1a` in the BIOS | Decoded in GUI; chained handler, open question |
| `$10024` | `JMP $100D8` | Confirmed, thunk created |
| `$10080` | Checksum directory | Data, as expected |
| `$100A8` | Main entry target, `move.b` opcode | Decodes, `FUN_000100a8` created |
| `$10116` | VBLANK target, `movem.l` opcode | Decodes, function exists; see behavior note below |

The three blocked slots resist even clear-then-decode, while their
neighbors decode fine. The script now prints the occupying unit and
raw bytes at each slot so the cause is on record. Diagnosis: the
script's `disassemble()` does not overwrite defined data, and the
analyzer left stray bytes over the three slots. The slot bytes
themselves are verified correct, so this is a project-hygiene fix
(select six bytes, press D), not a data problem.

### What the VBLANK handler does (`FUN_00010116`)

Save registers, write 0 to `$8A0000` (the interrupt ack), bump the
byte counters at `$400014` and `$400016`, call `FUN_00028788` up in
the second cart half, then maintain a stack watermark at `$400440`
(keeps the lowest address SP has reached). Restore registers, `RTE`.

### What the main entry does (`FUN_000100a8`)

Seed work RAM (`$40000E` to `$FF`, `$4003B6` to `$FFFF`,
`$4003AE` to `$80`, word at `$840000` to 0, stack watermark to the
entry SP), then run `FUN_000100e0` (counter and timer init) and
`FUN_000117b2`. It never comes back: the second call is the main
loop.

### What the main loop does (`FUN_000117b2`)

Zero the `$4003F0-$4003F4` block, set the `$400390`/`$400394`
flags through `FUN_0001464a` and `FUN_00011452`, then loop
forever. Each pass resets the frame counters the VBLANK handler
bumps, runs `FUN_0001101e`, ticks down the `$400768` timer (firing
`FUN_000158ac` on expiry), works the `$4003B2`/`$4003B4` countdown
pair (which re-runs the `$100E0` init past 8), calls
`FUN_00013a98`, `FUN_00026f3e`, and `FUN_00028dea`, and sets the
`$40039A` flag. New threads, in call order: `$1464A`, `$11452`,
`$1101E`, `$13A98`, `$26F3E`, `$28DEA`, `$158AC`.

### The master state machine (`FUN_0001101e`, state at `$400390`)

Seven states. 0 runs `FUN_00010FCE`. 1 is attract/demo: `$4003EA`
threshold checks, BIOS thunk `$2678` calls, and a `$400392`
0-1-2 rotation through `$11654`, `$28232`, and `$11452`. 2 is
gameplay: trackball reads at `$4000D4` and `$4001B6` (the smaller is
zeroed), a `$4790` BIOS call with the player coordinates,
`$11B18` checks, then state 1 with the `$40075A` timer at `$96`. 3
is transition and cleanup into 0 or 6. 4 runs `$28DEA` and
`$16A20`. 5 plays `$158AC` sound sequences into 0. 6 runs
`$12174` and `$18A88` into 2.

### The setup machine (`FUN_00011452`, state at `$400392`)

State 2 does the full clear plus `$28DEA`, `$18CD2`, `$11FF8`,
and `$17044` with the timer at 300. State 3 runs `$26B2A` and
`$2572` block copies (`$22D26` length `$3000`, `$22D32` length
`$3400`), timer at 200. Nearly every path ends at `$11654`. The
under-8 loop toggles `$400394`, pulls a pointer table, and after 8
passes fills text RAM with `$41` and forces state 3.

### The loader (`FUN_00011654`)

BIOS-thunk block copies from `$22Axx` ROM data with lengths
shifted by `$2000` when `$400392` is 2, then sets `$4003EE` to 1
or 2 by `$4003EA` range. It is the common tail of the setup
paths. New threads, in call order: `$10FCE`, `$11428`, `$10456`,
`$10504`, `$28232`, `$28DEA`, `$17044`, `$11FF8`, `$18CD2`.

### The dispatchers (`FUN_00010FCE`, `FUN_00011428`)

Both are pure fan-out with no logic of their own: run this list of
subsystems, in order, then return. `$10FCE` runs `$13EE6`,
`$251DE`, `$189E2`, `$158CC`, `$1493C`, `$17230`, `$1912C`,
`$19BAA`, `$1844A`, `$12FD0`, `$28624`, bumping `$4003F0` twice
along the way. `$11428` runs `$28DEA`, `$121A6`, `$12174`,
`$28580`, `$28C7E(0)`, `$28CA6`. Second-half addresses dominate
both lists, and `$121A6`/`$12174` also appear in the state
machine, so they come before the rest.

### The clearers (`FUN_000121a6`, `FUN_00012174`)

Straight loops writing zero word-by-word. `$121A6` clears `$200`
longs at `$B00000` (palette RAM). `$12174` clears `$800` longs at
`$A00000` (playfield RAM base). Both run every frame through the
dispatchers and the state machine.

### The setup pair (`FUN_00010456`, `FUN_00010504`)

`$10456` resets the two player slots at `$400018` (stride `$E2`):
clears, writes `$4003A4`, zeroes the coordinate words, and stores
the option bits `$4003DC & $30` into `$400398`.

`$10504` is round setup plus the continue screen. It clears,
replays the palette clear, runs `$10392`, `$1344c`, `$16f6c`,
`$259b4`, and double `$26f3e`, then DMA-loads level data (`$22B16`,
`$22B22`, plus `$22B2E`/`$22B3A` for two players). The marble
select menu and the `$400394`-indexed level loads follow, with
`$28EB2` text rendering and `$28DB8` pacing delays. The two-player
branch is unmistakable: rom strings reading TO, CONTINUE RACE,
WITH, and sec, a score capped at 99, `$158ac($65/$67)` jingles
picked by a time computation, and a wait loop on the `$4003AC`
flags. Tail resets `$4003A4` and stores `$13A98($100)` at
`$400444`.

### The bounded random helper (`FUN_00013a98`, LFSR at `$4003A6`)

Leaf with no callees and 30 call sites: 20 direct from the main
loop `$117B2`, the setup pair `$10504`, the setup machine `$11452`,
dispatcher members `$1844A` and `$19BAA`, plus `$12DFA`, `$17346`,
`$18FFA`, `$186AC`, `$1881C`, `$26CFA`, `$29CCE` and others, with 10
more computed through the `$1960E` and `$18CD2` tables. Each call
steps the 16-bit LFSR at `$4003A6` once per bit of the argument
(feedback from the XOR of its two bytes, forced through `$40` when
that is zero), masks the stepped state with a rotated `$FFFF0000`
pattern, and reduces mod the argument by repeated subtraction when
the argument is nonzero. So `$13A98(n)` is `rand() % n` with the
generator state in one work-RAM word. Live on the real set,
`$4003A6` reads zero through about frame 300 of attract mode, then a
fresh value every 100-frame window, so early attract states never
call it and later ones do.

### The display-list builder (`FUN_00026f3e`)

Per-frame display-list compiler into the double-buffered playfield
list at `$A02xxx`. It walks the object list at `$4003BC-$4003DA`
(entries index the `$1F0E2` pointer table with a `$1B12A` pre-pass
per entry, plus `$1A7A8(1,2,3)` when `$4003E2` is zero), derives the
page from `$4003AE` bit 3 into `$4003B0`, zeroes 56 index words at
`$A02180` plus the page offset (`$200` on the second page), and arms
the three word cursors `$4003F6`, `$4003FA`, `$4003FE` with the
index base at `$400402` and the entry count at `$400406`. The main
loop caps at 60 entries, dispatching on the record type word through
the `$270D2` switch (cases pull object records from `$1EFF6`,
`$1EFFE`, `$1F016`, `$1F096`, `$1F07A`, `$1F0BA`, while types `$29`,
`$2A`/`$2B`, `$2C` read timer, text, HUD, and marble records from
work RAM), culls off-screen records with range tests, calls the
sprite emitter `$1A8D2` for realized entries, and appends packed
display words through the cursors (`$7FF` pen masks, `<< 5` position
packing, `$8000` flag bits). Callers are the main loop `$117B2`, the
setup pair `$10504` twice, the VBLANK path `$28788`, and the
dispatcher member `$28CA6` twice. Live, the count reads 0 on most
attract frames with bursts in between (7 seen), and the sampled
cursor sat exactly 7 words past the page base, wordwise advance
matching the append loop. The page byte reads 0 throughout.

### The frame pacer (`FUN_00028dea`)

Five instructions that the decompiler misreads as an infinite loop
(it drops the `$28DF8` tail as unreachable): clear the VBLANK tick
byte at `$400016`, spin on it until the VBLANK handler sets it,
bump the `$4003F0` counter, return. So `$28DEA` is wait for next
VBLANK, the frame pacer the whole game blocks on, with 17 call
sites: the main loop `$117B2` twice, the setup pair `$10504` six
times, the dispatchers `$11428` and `$28CA6`, the state machines
`$1101E` twice, `$11452`, `$11B18`, `$1464A` twice, and `$28DB8`.
Live, `$4003F0` reads 0 through frame 150, then 55, 106, 223 per
150-frame window, about one paced wake per one to three frames in
attract mode, while `$400016` reads 0 at every sample. The game
idles inside the spin with the flag cleared between VBLANKs, which
is also why the skeleton's free-running watchdog loop will one day
want this shape instead.

### The sound trigger (`FUN_000158ac`, BIOS `$4C6E`, mute flag `$4003B8`)

Global one-shot sound trigger with 100 call sites: if `$4003B8` is
nonzero return 0 (muted), else tail-jump to BIOS `$4C6E` and return
its result. `$4C6E` masks to `$2500`, tests the sound busy bit
(`$F60001` bit 7), returns -1 when busy, else writes the command
word to `$FE0000` (the `$FE0001` latch) and returns 1. Live on the
real set, the 380 attract-mode `$FE0000` writes never touch `$4C6E`.
All but one come from PC `$4C54`, the store in the sibling BIOS
routine `$4C3E` (an A1 channel-context variant reached through
`$4CA0` from the BIOS `$15A` vector, which the VBLANK second half
`$28788` calls): command 3 reissued 379 times, the attract jingle.
The remaining write is command 0 from `$4DAC` during early init. The
mute flag reads 0, and a full 600-frame capture resolves the rest:
the `$158AC` path completes 24 writes through `$4C8A` (97 once, the
`$1464A` boot call, plus 1, 8, 69, 52, and 7 as one-shot accents
over the bed). The per-frame jingle bed itself (command 3, 355
writes) still bypasses the mute gate through `$28788`, the `$15A`
vector, `$4CA0`, and `$4C3E`, while the 100 `$158AC` sites serve
game-event sounds.

### The cold-boot init (`FUN_0001464a`, single caller `$117B2`)

One-shot startup, called once from the main entry. It clears the
work-RAM words at `$400000`/`$400002`, writes 0 to the window mirrors
`$800000`/`$820000` and the watchdog `$880000`, resets both player
slots (`$400018` stride `$E2`: status 0, `$6E`/`$70`/`$71` to `$FF`,
`$C0`-`$C2` to `$41`) and the `$4009BC` table, then sets the boot
flags (`$400396` to 1, `$4003A2`/`$4003A8`/`$4003AA`/`$400460` to
`$FF`, page pointer `$400408` to `$40040C`, the rest 0), unmasks
through `$1010A`, bumps `$4003F0`, and runs `$10392`. When the option
byte at `$40000E` is non-negative it takes the state-0 path:
`$400390` to 0, `$26B2A(0)`, a BIOS `$2A24` block copy from `$22A1A`
(length `$3400`) when the byte is 0, a `$28DEA`-paced wait on
`$4003AC`/`$40039E`, a BIOS `$2678` call, and the palette clear
`$121A6`. Then `$28580`, `$28DB8($3C)`, and a second paced block
that drains `$4003B8` through `$28DEA` (re-running the `$100E0`
counter init when it hits 0) around the `$228E2` copies. Coin and
credit state come from BIOS `$40D8($B)` into `$4003DE` (masked to 3
when under `$E0`, else `$4003EA` set) and `$40D8($C)` into `$4003DC`
(with `$4420`/`$428E` display updates on the high bit), trackball
presence from BIOS `$41C8(0)`/`(4)` into `$11AD8`, and the routine
ends bumping `$4003F0` and firing `$158AC($61)`. Live: command 97
appears exactly once in the 600-frame capture, through `$4C8A`,
matching the one-shot boot call.

### The counter/timer re-init (`FUN_000100e0`, BIOS `$4D98`)

Ten instructions with four entry points: the main loop `$117B2`
twice (the `$4003B2`/`$4003B4` countdown pair past 8), the cold init
`$1464A` (the mute-drain timeout), the fault gate `$100D8`, and the
main entry `$100A8` fall-through. It calls BIOS `$4D98` (thunk
`$254`) with (`$4003AE`, 0), bumps the word counter `$4003B6`,
clears the byte flag `$4003B2`, and stores the word 300 (`$12C`) to
`$4003B8`. `$4D98` clears the sound latch (`$FE0000` to 0), programs
the audio/video latch at `$860000` from `$4003AE` with the sound-run
bit forced (bit 7 runs the sound CPU, bit 2 picks the playfield
bank, bits 5-3 the motion-object bank, per Phosphor's
`bankselect_w`), mirrors it to `$401F44`/`$401F45`, and parks the
response pump in ring mode (`$401F5A` to 0). Disassembly fixed the
word sizes the decompiler blurred: `$4003B6` is a word, `$4003B2` a
byte, `$4003B8` a word (the `move.w #300` is definitive).

The same bytes closed the boot-wait question from the `$1464A`
note. `$4003B8` drains one SUBQ per `$28DEA`-paced pass in both the
boot wait and the main-loop pair, re-arming through `$100E0` at
zero, while VBLANK-side `$10146` (via `$28788`) drains pump
responses through BIOS `$4D68` beside it. One arm in `$10146` is
dead: it clears `$4003B8` when `$4D68` returns exactly `$00FF`, but
`$4D68` returns only -1 (empty) or a sign-extended response byte,
never `$00FF`, so the word in practice drains through the
game-thread loops. The fault gate `$100D8` records D0 to `$40000E`
and rejoins the entry at `$100B0`: watermark the stack to `$400440`,
ack `$840000`, `$4003B6` to -1, `$4003AE` to `$80`, re-init, jump to
the main loop. The main entry seeds `$40000E` to -1 (so `$1464A`
skips its state-0 path at cold boot) and `$4003B6` to -1 (so the
`$100E0` bump lands on 0). Live: count, flag, and mute all read 0
through frame 600 of attract mode, so neither the main-loop
countdown nor any timeout re-arms there.

### The object-list reset (`FUN_00028580`, BIOS `$31D0`)

Four callers (`$1464A` twice, `$11428`, `$1101E`). It calls BIOS
`$31D0` through vector `$14E`, then points four work-RAM table
pointers at fixed 36-byte blocks: `$400412` to `$4006AC`,
`$40041E` to `$4006D0`, `$40042A` to `$4006E2`, `$400436` to
`$4006F4`. `$31D0` sets the cart-present word `$401F42` from the
cart header byte `$10072` (forced to 0 when `$10000` is not a `JMP`,
i.e. no valid cart), zeroes the object-list state words
(`$401F00`, `$401F3A`, `$401F02`, `$401F3C`, `$401F3E`, four words
at `$401F1C`, four longs at `$401F04`), and clears the
motion-object RAM `$A03000`-`$A03EFF` word by word. Live on the real
set, `$10072` reads 0 so `$401F42` reads 0, and all four pointers
hold exactly the four constants after 600 frames.

### The list rebuild and the motion-object clear (`FUN_00028ca6`, `FUN_00028c7e`)

`$28CA6` has two callers (the dispatcher `$11428` and state `$1101E`
near its tail). It zeroes 31 fourteen-byte records at `$4001DC`
with a `$1B12A` pre-pass per entry (the same pre-pass the display
builder uses), fills the whole 32-byte `$4003BC` object list with
`$FF` terminators, runs the display builder `$26F3E` twice with a
`$4003F0` bump each time (one per page), sets the `$40039A` handoff
to 1, and paces one frame through `$28DEA`. `$40039A` is a per-frame
producer/consumer bit: `$28CA6` sets it, the main loop `$117B2`,
the state machine `$1101E` twice, and the setup pair `$10504` four
times write it, and the VBLANK second half `$28788` reads and
rewrites it every frame. `$28C7E(param)` loops `p` from `param<<6`
to `$77F` calling BIOS `$383A(p, 0)`, a one-word store to
`$A03000+p*2`; with the dispatcher's 0 it re-clears exactly the
`$A03000`-`$A03EFF` motion-object RAM the BIOS `$31D0` clear in
`$28580` already zeroed, one word store per entry instead of a block
clear. Its other callers are `$18A88`, `$1A236`, `$1A286`, and state
`$1101E`. Live after 600 attract frames, `$40039A` and `$4003BC[0]`
both read 0: the `$28CA6` path does not own the frame in attract
mode (the flag is consumed, the list holds live objects), which
fits its callers sitting on the setup and gameplay states.

### The interruptible frame delay (`FUN_00028db8`)

Nineteen call sites (15 direct, 4 computed through the `$11654`
loader table), heaviest in the setup pair `$10504` with six. It
snapshots the sub-state byte `$400391`, then paces up to `n` frames
through `$28DEA`, aborting the moment the master state `$400390`
differs from the entry snapshot. So `$28DB8(n)` is wait-n-frames
unless the master state machine moves on, which is how setup and
transition paths sleep without overshooting a coin or timer driven
change. The `$1464A` boot call uses 60. Live, the master state reads
a constant 0 through 600 attract frames while the sub-state walks 0
to 1, so attract-mode delays run their full count and the abort arm
only matters on real transitions.

### The extent pre-pass (`FUN_0001b12a`)

Leaf with three callers: the display builder `$26F3E`, the list
rebuild `$28CA6`, and `$18E6C`. It takes an object record and writes
six shorts at offsets 2 through 12: the minimum corner, then the
maximum corner as minimum plus size. The type byte dispatches
through the same tables the display builder uses: 0 means infinite
bounds (`$7FFF` throughout, always visible), 1 and 2 pull `$1EFF6`
and `$1EFFE`, 4 and `$E` pull `$1F006` and `$1F07A`, `$29` pulls the
timer table near `$401658`, `$2A` the HUD table at `$40098C`, `$2C`
zeroes everything (the marble), 7 through 9 pull `$1F096`, `$F`
pulls `$1F0BA`, and the rest default through `$1F016` with per-type
cases for 3, 5, 6, `$A`, `$B`, `$C`, and `$D`, adding the
`+$C`/`+$10`/`+$14` base offsets in every path. The records it
fills are transient work-RAM, so there is no stable live signature
beyond the builder already confirmed consuming them.

### Gap edges and the function count (closed)

Sampling both ends shows the data gap runs exactly `$1D360`
through `$251DD`: `$1D242` code ends at `$1D35F`, structured tables
open at `$1D360` (an eight-byte-stride pattern distinct from the
`$1D8A8` records, so at least two table layouts live in the gap),
and the RLE-textured byte tables run through `$251DD` with code
resuming at `$251DE`. The 348-versus-344 function count is most
likely the three blocked cart slots (`$1000C`, `$10012`, `$10018`,
all `JMP $1018E`) plus their common `$1018E` target: `$1018E` is in
the census but has no function in the MCP-connected program, and
the slot thunks are absent there too. One caveat favors a recount
over certainty: the MCP program imported as `68000:BE:32:CPU32`
while the headless recipe says `68000:BE:32:default`, so the two
counts come from different analyzer passes and the GUI project may
already hold all four.

### The object spawner and the extent test (`FUN_00018e6c`, `FUN_0001a80a`)

`$18E6C(type, index)` spawns one object, with 13 callers across
`$14C46`, `$15A12`, `$17346`, `$18FFA`, `$259B4`, `$18CD2`,
`$121B8`, `$1844A`, `$19A40`, and `$12896`. It builds a stack
record, runs the `$1B12A` extents on it, scans the `$4003BC` list
with the `$1A80A` test to the first record that does not sort
before it, claims a free 14-byte slot in the `$4001DC` region
(first zero byte before `$40038E`), writes type and index there,
then splices the list by shifting entries right and storing the new
position. `$1A80A(a, b)` compares the six `$1B12A` extent shorts: a
summed corner reject first (`a.max <= b.min` yields 0, then
`b.max <= a.min` yields 1), then per-axis tests on y, x, and z
that yield 0 on each b-side separation and 1 on each a-side one
or on full containment, so the spawner splices in sorted order
for painter's algorithm. The hand-decoded branch order caught one
transcription with the sum arms swapped; the disjab/disjba host
vectors now pin them. Its only other caller is `$1A7A8`. Live, three spawner slots read
populated after 600 attract frames (type 1 at slot 0, `$7F` marks at
slots 4 and 8) with record 0 at the list head, so the demo spawns
through exactly this path; the scan itself leaves no stable RAM
signature beyond the slots it fills.

### The list sort and the sprite emitter (`FUN_0001a7a8`, `FUN_0001a8d2`)

`$1A7A8(k)` is a single bubble pass over the `$4003BC` object
list, called only from `$26F3E` with 1, 2, and 3 when `$4003E2` is
0. Two pointers walk from the head and from head+`k`; while neither
hits the `$FF` terminator or `$4003DC`, records that fail the
`$1A80A` test swap bytes, so three passes with widening offsets
restore painter's order each frame as objects move. The spawner
splices in sorted order on insert; this re-sorts after motion.

`$1A8D2(sprite, dx, dy, flags)` is the display-list sprite blitter
every `$26F3E` object path funnels through (about 20 computed call
sites, no direct callers elsewhere). A -1 pointer skips. The low bit
of the word at sprite+8 picks the direction: no-flip emits
left-to-right stepping the packed x word by `+$100` (8 pixels) per
row with flag 0, flipped emits right-to-left stepping `-$100` with
`$8000`. Two script formats follow the count byte: the `$FF` form
packs y from byte 2 and x from byte 3 plus the base and `dx`, the
plain form packs x from bytes 1 and 4 plus the base with y from
bytes 3 and 5 plus `dy`. Each row appends one triplet through the
three cursors (pen and caller flags at `$4003FA`, y pack at
`$4003FE`, x pack at `$4003F6`) plus the `$400402` index and the
`$400406` count. The live count burst of 7 with the cursor exactly 7
words past the page base already confirmed this emitter running in
attract mode.

### The slot index stamper (`FUN_00010392`)

Leaf with two callers, the setup pair `$10504` and the cold init
`$1464A`. It stamps six work-RAM object tables, writing the slot
index at offset `$19` and zeroing the status byte at `$18` (plus a
few long and byte fields in the marble table): 10 entries at
`$4019F8` stride `$38`, 9 at `$401890` stride `$28`, 7 at `$401482`
stride `$42`, 4 at `$401302` stride `$60`, 2 at `$4009A4` stride
`$7C`, and 25 marble records at `$400A9C` stride `$56`. The
sampled index bytes still read 0 after 600 attract frames,
consistent with write-once stamps, while the status bytes go live
as objects activate: table-0 status reads 0 (idle) and marble
status reads 1 (demo marble active).

### The playfield tile uploader (`FUN_0001344c`)

Two callers: the setup pair `$10504` and the dispatcher member
`$13EE6`. It runs only when the request pointer `$400970` is
nonzero, bracketed by two Slapstic window reads through `$2FFB8`
(bank in from `$400664`, bank back out to `$400662`): this is one of
the static window call sites confirmed live earlier. When the
record flag at `$400974+$1E` is 1, it clips a row window from the
scroll positions (start row plus up to `$21` rows), aims a
destination pointer into playfield RAM from `$A00006` with the
`$400000>>3` page offset (wrapping up `$1000` below `$A00000`), then
takes one of two paths by the flag at `$400974+$1F`: the `$19` path
walks tile and pen tables through the `$2BE14` pointer table and
emits via `$1A668` from `$800E4`, while the other path raw-blits
words with a `$40`-word row stride. The tail copies a shorts list
into `$40076E`, clears the request to 0, and restores the bank. Live
after 600 attract frames, the request reads 0 and both bank words
read 0: uploads set and clear synchronously inside a frame, leaving
no boundary residue.

### The row painter and the tile decoder (`FUN_00016f6c`, `FUN_0001a668`)

Two callers for the painter: the setup pair `$10504` and `$1A236`.
`$16F6C` paints 32 playfield rows (`$20` count) from `$A00006`, or 33
(`$21`) from `$A01F86` with a scroll offset when `$400394` is 4,
reading tile and pen streams at `$400474+4` and `$400474+$2A`. The
whole pass sits inside a Slapstic bank switch: `$2FFB8` in from
`$400664`, `$2FF40` to the `$400662` bank, `$2FFB8` back out to
`$400662`. Each row emits through `$1A668` and steps the destination
`$80` bytes with a wrap back of `$1F80` past `$A01FFF`.

`$1A668(dest, bits, pen)` is the shared bitstream tile-row decoder
both upload paths use (fourth caller: the dispatcher member `$13EE6`
twice). It walks a bitstream in an 18-bit window, 13-bit codes plus
flags per step, and always writes `$24` words: literal pens, runs
from the pen stream, singles and runs through the `$2499A` and
`$249DA` tables, or the alternating `$4D`/`$4E` dither pair, with the
pen stream carried as count and pen-high byte pairs. The pen base
comes from the caller (`$800E4` tile data, pen plus `$2BE18`). No
live boundary signature: it only ever writes transient playfield
words inside a frame.

### The player-slot initializer (`FUN_000259b4`)

Two callers, both in the setup pair `$10504`. It walks the player
slots at `$400018` (stride `$E2`, count `$400396`): a slot whose
status is not 3 is zeroed and skipped, while a status-3 slot gets
the full init and lands at status 1. The block zeroes a long field
list, builds the fixed-point positions from the option bytes at
`$400474+$14` (byte times `$80000` plus `$40000`), sets
`$400696`/`$400698` to `$FFFF`, runs `$1BAB2`, stores `$1CC62(0)`,
runs `$25B40`, `$1B9CC`, `$1C014`, and `$1281C`, spawns the marble
through `$18E6C(1, slot-index)`, then sets mode flags from
`$400394` (under 2 zeroes the `$6A` timer; exactly 3 picks the
`$16`/`$59` continue-screen flavors). Those seven callees are the
next threads; each is currently known only by address. Live after
600 attract frames, player 0 status reads 76 with a nonzero
fixed-point x, player 1 status reads 0: the demo drives player 0
while player 1 never joins.

### The position sync and height walker (`FUN_0001bab2`, `FUN_0001bb50`, `FUN_0001caba`)

`$1BAB2(slot)` publishes a slot's coordinates to the shared words
`$400690`/`$400692`/`$400694` (from slot offsets `$C`/`$10`/`$14`),
runs `$1BB50`, and when the tile indices `$400696`/`$400698`
moved, rebuilds through `$1CABA`. Nineteen call sites (10 direct
including `$259B4`, `$251DE`, and five in `$29CCE`; 9 computed
through `$121B8`). `$1BB50` quantizes: sub-tile fractions to
`$40069E`/`$4006A0` (low 3 bits), tile indices to `$400696`/`$400698`
(shift right 3), and a slope flag `$4006A2` comparing the
fractions. `$1CABA` walks four height samples around that tile into
the `$401C28` cache: scroll sums pick the `$24B3A`/`$24B4C` table by
parity, a linked chain under `$1000` resolves tile bytes with
`$1ED62` height lookups (flat fill past `$F000`), and each sample
lands as four words. Live, the tile index and cache head read zero
at frame 300 and nonzero at frame 600 (index low byte 40, heights
63 and 220): the sync runs as the demo marble starts moving, and
the walker fills heights behind it.

### The ground-height query (`FUN_0001cc62`)

Twenty callers, no callees except a conditional `$1CABA`. With a
nonzero argument it rebuilds the height cache first, then
interpolates over the `$401C28` samples using the sub-tile
fractions (`$40069E`, `$4006A0`) and the slope flag (`$4006A2`):
height differences along one diagonal or the other, weighted by
the fractions, scaled by `$2000`, plus the base height at
`$401C42` shifted to the high halfword. The result is a 16.16
fixed-point ground height under the marble, and the `$259B4` slot
init stores it at slot offset `$14` (slot word 5). The inputs were
already confirmed live (tile index and cache fill as the demo
moves); the query itself is pure arithmetic over that cache.

### The direction tables and the scroll tracker (`FUN_00025b40`, `FUN_0001b9cc`)

`$25B40(slot)` zeroes slot offset `$CA`, then copies eight
direction pairs from the ROM tables at `$1D3F4`/`$1D3FC` (deep in
the data gap, more evidence the gap holds physics tables):
slot+`$74` gets each `$1D3F4` byte shifted left 11, slot+`$84`
each `$1D3FC` byte the same way, slot+`$94` gets zeroes. The ROM
bytes read `02 02 00 FE FC FE 00 04` and `02 FE FC FE 00 02 04 00`,
an 8-way sine/cosine-ish set scaled to `<<11` fixed point. Two
callers: `$259B4` and `$2591A`. Live, slot 0 shows nonzero vectors
where the copy landed, already steered by play.

`$1B9CC(slot, flag)` tracks scrolling. A nonzero flag invalidates
the cached tiles (`$400696`/`$400698` to `$FFFF`), then `$1BAB2`
re-syncs the position, with a speed bonus of 2 when the mode byte
at slot+`$16` is `/`, `0`, or `1`, the shared x is odd, and
`|slot[0]|` tops `$4000`. It folds the shared coords, the slot
speed, and `$40097E` into one scroll value and keeps a two-deep
history at slot+`$1E`/`$22`: shift on change, skip when both match.
Thirteen callers (6 direct including `$259B4`, `$251DE`,
`$121B8`, `$158F6`; 7 computed through `$253EC`); its only callee
is `$1BAB2`. Live, the slot-0 history longs read all zero at frame
300 and nonzero second bytes (77, 75) at frame 600: the tracker
fills them as the demo starts scrolling.

### The marble orientation and frames (`FUN_0001c014`, `FUN_0001c61e`)

Six callers: `$259B4`, `$121B8`, and four computed sites in
`$253EC`; its only callees are two `$1C61E` calls. `$1C014(slot)`
builds the marble's orientation basis and picks its animation
frames. Velocity from slot words 0/1 (shifted right 4, with a
zero-velocity and mode-4 `$400394` fast path) is normalized through
`$1C61E`, then crossed with the `$1EDA2` height lookups into a
rotation basis. The slot direction vectors rotate into the marble
frame with length normalization on the rotating `$CA`-selected
pair (index wraps at 8), all three pairs get mirrored, and eight
screen-space descriptors go through a 7-pass bubble sort by high
word. The best four become frame triplets (pen, x, y) at slot
`+$A4`, stride 6, picked from the `$24ADE` table with `$24B2C`
offsets by slope class, with a negative-slope `$8000` pen bit and
per-flavor z scaling when slot+`$1A` is `$0B` (magic `$215C6`
scales z by 0.75, `$215EA` by 1.5). `$1C61E(x)` is the normalization
primitive and nothing else: an interpolated table lookup in
`$1EE6E`, index `(x>>10)-12`, linear blend on the low 10 bits,
called only from the two `$1C014` sites. Live, slot-0 frame bytes
read 0 at frame 300 and nonzero at frame 600 (24; 136, 40): the
emitter starts filling triplets once the demo marble rolls.

### The visibility gate and the sight scan (`FUN_0001281c`, `FUN_000264aa`)

`$1281C(slot)` clears slot+`$1C`, then sets it to 1 when the
slot's y at +`$20` falls in [-`$10`, `$100`): the on-screen gate.
Only a visible slot reaches `$264AA(slot, not-primary)`, where the
flag is 0 for the player slots at `$400018`/`$4000FA` and 1
otherwise. Seven callers (`$259B4`, `$121B8`, `$158F6`, four `$253EC`
sites). `$264AA(slot, kind)` walks the rows
the slot can see and emits triplets (pen, row-shifted, height)
through the shared `$40074E` cursor, with a `$6CE0` fallback entry
when the row-table scan finds no blocking run. Kind 0 (primary)
skips special modes outright; kind 2 reads from a referenced
record instead of the slot; any other kind uses the passed
registers. The scan itself consults the `$1EA2A` row tables and
`$EA6A` mask bitmap per row, heights from `$177F8`, and slope
shaping from `$1EAD2`/`$1EAF4`, recording one parity bit to
`$400988`. Three callers: `$150D0`, `$1281C`, `$19E42`. Live,
slot-0 visibility reads 0 at frame 600 with the triplet cursor
parked at `$400060`: a genuine off-frame state, not a stall, and
the cursor moves with the scan.

## Function census

348 functions total: 120 in the BIOS region, 228 in the cart. The
28 thunks at `$100-$254` serve the BIOS vector table; the BIOS body
runs `$E24-$5E00`. The cart runs `$10006-$28580` and beyond, found by
the analyzer through string and subroutine references plus the slot
targets. Full list so far (200 shown; 28 more past `$28580` pending
the raised display cap):

`$100D8` `$100E0` `$1010A` `$10110` `$10116` `$10146` `$1018E`
`$10392` `$10456` `$10504` `$10FCE` `$1101E` `$11428` `$11452`
`$11654` `$117B2` `$118D2` `$11AC2` `$11AD8` `$11B18` `$11FF8`
`$1216A` `$12174` `$12186` `$121A6` `$121B8` `$1281C` `$1286E`
`$12886` `$12896` `$12D46` `$12D6E` `$12DAE` `$12DFA` `$12F44`
`$12FD0` `$13068` `$132E0` `$13334` `$1344C` `$1365C` `$13966`
`$13A98` `$13ADE` `$13D38` `$13EE6` `$144E4` `$1464A` `$1493C`
`$14966` `$14BCE` `$14C0C` `$14C46` `$14DEC` `$14E92` `$150D0`
`$15148` `$15460` `$15670` `$15884` `$158AC` `$158CC` `$158F6`
`$1599A` `$159D8` `$15A12` `$15BD0` `$15C46` `$15D10` `$15DB6`
`$15E24` `$15FE6` `$1605C` `$160AE` `$160D4` `$160F6` `$16A20`
`$16E8E` `$16EC6` `$16F6C` `$17044`
`$1706C` `$17230` `$1725A` `$172C2` `$1730C` `$17346` `$175C8`
`$176D2` `$1778E` `$177F8` `$17934` `$17CB8` `$17F66` `$180BE`
`$1815A` `$182BA` `$1844A` `$186AC` `$1881C` `$18972` `$189E2`
`$18A1E` `$18A88` `$18CD2` `$18DCA` `$18E6C` `$18F46` `$18FD0`
`$18FFA` `$190EE` `$1912C` `$1924E` `$1937C` `$193D8` `$19460`
`$194BA` `$1953E` `$1960E` `$19692` `$1973C` `$198BC` `$19976`
`$199D6` `$19A40` `$19BAA` `$19D94` `$19E42` `$1A236` `$1A286`
`$1A41E` `$1A444` `$1A668` `$1A7A8` `$1A80A` `$1A8D2` `$1A9CC`
`$1AA38` `$1ABD4` `$1AC18` `$1ACE0` `$1AD54` `$1B12A` `$1B5A6`
`$1B5B4` `$1B5C2` `$1B9CC` `$1BAB2` `$1BB08` `$1BB28` `$1BB50`
`$1BBAA` `$1BC88` `$1C014` `$1C61E` `$1C676` `$1CABA` `$1CC62`
`$1CD00` `$1D06A` `$1D1EC` `$1D242` `$251DE` `$253BC` `$253EC`
`$2591A` `$259B4` `$25B40` `$25BAE` `$25C74` `$25DF6` `$25E7C`
`$25FC2` `$26196` `$261BC` `$262B2` `$2637A` `$2648C` `$264AA`
`$26B10` `$26B2A` `$26B66` `$26B88` `$26BEE` `$26C78` `$26CFA`
`$26D4E` `$26D8A` `$26E14` `$26F3E` `$2822E` `$28232` `$283C2`
`$28468` `$28580`

Note the gap between `$1D242` and `$251DE`: almost no functions
there, which marks it as the prime data suspect: the level blobs live
somewhere, and an outside level-header description pointed at this
range before the layout was read out of the ROM directly. The cluster
from `$251DE` on sits in the second cart half.

## Data regions spotted (GUI confirmed)

- `$10070-$1007F`: pointer table into string/data space
  (`s_PLAYER_1_START`, `s_PLAYER_2_START`, `s_TRAMBALL_*`,
  `DAT_0002ffe` reference).
- `$10080-$1008F`: checksum directory bytes, matching the
  documented entry covering `$10000-$2FFFE`.
- `$10090-$1009F`: zero fill between the directory and the entry code.
- `$100A0` onward: main entry code, opening with a byte write to
  `$40000E`, then `JSR`s (one marked non-returning) and a tight
  store-and-branch loop.

## The `$1001E` slot chain (closed)

Cart `$1001E` holds `JMP $00017E` (bytes `4E F9 00 00 01 7E`), and
BIOS `$17E` holds `JMP $00004D1A`. `FUN_00004d1a` is the BIOS sound
response pump: it reads the byte at `$FC0001` and files it into work
RAM, either the ring at `$401F46` indexed by `$401F57` (wraps past
14) when the latch at `$401F5A` is zero, or the latched pointer at
`($401F5A)+1` with the countdown at `$401F58`. `$FC0001` is the sound
response read: Phosphor's `atari_system1.rs` maps `$FC0000-$FC0001`
reads to `sound.read_response`. An outside hardware map agreed, which
is why this was looked at, but the emulator's own decode is what
settles it.

The CPU vector table confirms the slot's role. IRQ1 lands at `$314`
and chains `$1000C`, IRQ2 at `$326` chains `$10018`, IRQ3 at `$338`
chains `$10012`, IRQ4 at `$34A` chains `$10006` unless `$401F40` is
nonzero (then it branches into the BIOS body), IRQ5 and IRQ7 land at
`$300` which chains `$10024`, and IRQ6 lands at `$36C`: `BTST #6`
on `$F60001`, chain `$1001E` when the sound bit is set, else ack the
latch with `TST ($FC0000)` and `RTE`. Each stub is `TST` the slot,
`BEQ` past the chain, `JMP` the slot, then ack and `RTE`. The `$17E`
thunk is the only xref to `$4D1A` anywhere in the program.

Live check on the real set (phosphor-script, 600 attract frames):
the `$401F57` index reads 15, ring byte 0 reads `0xFF` with the rest
zero, latch and countdown read zero. The pump fires rarely in attract
mode and the latch path stays unused there. So `$1001E` is the IRQ6
sound response slot, and the game reuses the BIOS default pump
instead of installing its own handler.

## The `$1D242-$251DE` gap (data, structure confirmed)

`$1D242` is code: a comparator that writes `±8` direction bytes and
references the `$20EA4-$20F24` tables and the `$400018` player slots
(stride `$E2`, matching the `$10456` setup pair). Its body ends at
`$1D35F`. `$251DE` is code: a player slot loop with the same `$E2`
stride, calling `$1BBAA`, `$253EC`, `$17934`, `$1BAB2`, `$1CC62`,
`$1B9CC`, `$285B0` plus sound `$158AC($3C)`.

Between them is data. `$1D8A8` opens a record array with stride `$1C`
(28 bytes): the first long of each record points at `$20000`,
verified at `$1D8A8` and `$1D8C4`. `$20000` carries 24 DATA xrefs
from the `$1D8xx` records, from `$2418C`, from second half code
(`$2C27C`, `$2C330`, `$2D36C`), and from the `$1006A` header pointer.
The `$ABCD` words are sentinel fill inside these tables: a solid run
runs `$1FFF0-$201E0`, with scattered pairs elsewhere (for example
`$1FF96`, `$2042x`). `$22A00` holds structured table data with no
direct xrefs, which fits the loader `$11654` reaching its `$22Axx`
sources through the tables. `$24000` holds numeric records with ASCII
pairs. So the gap is data tables from about `$1D360` to `$251DD`
with a shared table at `$20000`. Exact table boundaries stay GUI
work.

## Slapstic window call sites (closed statically, confirmed live)

Two readers and two switchers touch the `$080000-$087FFF` window,
and every one fires in attract mode:

- `$2FFB8`: self guarded window reader. Saves SR, masks to `$2700`,
  reads `($80000)` and discards it (pure FSM feed), reads the indexed
  word at `($80080+(param<<5))`, restores SR. Ten call sites across
  `$1344C`, `$16F6C`, `$16EC6`, `$1A444`, `$13EE6`, `$1ACE0`.
- `$2BC5C`: guarded multi access. Masks through `$10110`
  (`MOVE #$2700,SR`), reads `($80000)` at `$2BC68`, `($86984)` at
  `$2BC74` when bit 0 is set, `($80000)` at `$2BC80` when bit 1 is
  set, bank switches through `$2FF40` with bank `(param>>2)&3` when
  bit 4 is set, reads `($80000)` at `$2BCA6` when bit 7 is set, reads
  `($80080+(param&$60))` at `$2BCBC`, unmasks through `$1010A`
  (`MOVE #$2000,SR`). One caller: `$1AD54`. The mask pair keeps IRQs
  from interleaving stray accesses mid sequence, which is the same
  hazard the prefetch side channel finding describes.
- `$2FF40`: banked switch, `($87A48+bank*2) = ($87A28)` with
  `A2` saved and restored. Callers `$16F6C` and `$2BC5C`.
- `$2FF28`: fixed switch, `($87A48) = ($87A28)`. One caller:
  `$16EC6`.
- Address constants also appear in `$15E24` and in the tables at
  `$2C538` and `$2D5A8`.

Live run (phosphor-script watch on `$80000`, `$80080`, `$86984`,
`$87A28`, `$87A48` over 600 attract frames): 1411 hits, zero
dropped, all on CPU 0. Every static site fired: `$2BC68`,
`$2BC80`, `$2BCA6` reading `$80000`; `$2BC74` reading `$86984` with
nonzero values; `$2BCBC` reading `$80080` plus index; `$2FF58` with
the `$87A28` read and `$87A48` banked write; `$2FF3A` with the fixed
pair; `$2FFBE` reading `$80000`; `$2FFD0` with the indexed `$80080`
read. These PCs are the starting set for the open FSM trace tool,
which needs the bank and FSM state around each one.

## Boot verification (reproduced in this session)

A scratch harness in `/tmp` (`MarbleSystem::new`,
`load_program(build/sisyphus-test.bin)`, `reset`, 600 `run_frame`)
reports: reset PC `$466`, PC after 600 frames `$1012A`,
`vblank_count` long `0x01D30000` (high word `0x01D3` is 467
post-handoff frames; the handler bumps the high word with
`addq.w`), trap marker `0x0000`. This matches the committed numbers
exactly. The run needs the nix shell for a host `cc`, which the
sandbox blocks without escalation.

### The level pointer table and the six headers (`$2BE00`, `$2BEE2`-`$2E790`)

The six-entry pointer table at `$2BE00` holds `$02BEE2`,
`$02C54C`, `$02CD9E`, `$02D648`, `$02DE1E`, `$02E790`, identical
in Ghidra and live, which is the evidence: two independent reads of
the same six longs. An outside set of constants named the same table
base (`$2BE00`), count (6) and header size (`$2E`), and agreeing with
it is what prompted the check rather than what proves it. All six
headers parse against the field map below, with level 1 read live
byte-identical to the Ghidra bytes:

| Offset | Level 1 value | Shape |
|---|---|---|
| `+0x00` | `$0819B4` | Terrain record base, Slapstic-banked ROM |
| `+0x04` | `$08079C` | Tile-word table, Slapstic-banked ROM |
| `+0x08` | `$02C1EA` | Row-build bit-list source |
| `+0x0C` | `$02C26E` | RLE scroll-row source |
| `+0x10` | `$C0F0` | Y scroll base (level 3: `$C0D0`, level 4: `$C0E8`, level 5: `$C114`, level 6: `$C0D8`, level 2: `$C0E8`) |
| `+0x12` | `$0168` | Y scroll range (level 2: `$0398`, level 6: `$0270`) |
| `+0x14`/`+0x16` | `$1111`/`$1012` | Player initial packed positions |
| `+0x18` | `$00A0` | Max tile bound |
| `+0x1A` | `$0042` | Row-build entry count |
| `+0x1C` | `$02BFD2` | Tile-line descriptor table |
| `+0x20` | `$02BFA2` | Sub-pattern pointer table |
| `+0x24` | `$00A0` | Binary-search end index |
| `+0x26` | `$081874` | Binary-search base, Slapstic-banked ROM |
| `+0x2A` | `$080832` | Extra-byte table, Slapstic-banked ROM |

The `$08xxxx` fields live in Slapstic ROM and are reachable only
through the bank window (`$2FFB8`/`$2FF40`/`$2FF28` sites mapped
above); flat reads there show the boot bank and prove nothing, so
no flat claim is made about them. `FUN_0001a236` binds the table
entry for the current level at `$400474` (`PTR_PTR_0002be00`),
and live `$400474` reads `$0002BEE2` after 600 attract frames.
Consumers read through that binding: `$1344C` takes the scroll
base from `($400474+$10)` and the row window from the `$400970`
request record (`+$1E` gate, `+$1F` path select, `+$26`/`+$28`
column/row offsets) against the `$40097C` scroll word, while
`$16F6C` paints from
the `$400474+4` tile/pen streams and `$1A668` decodes them. One
caveat stays open: the `$1344C` `$19` path reads its tile and pen
tables through the level-6 header pointer stored at `$2BE14`
(offsets `+4`/`+$2A`, pen base `+$2BE18`) instead of the bound
`$400474`, exactly as decompiled; the instruction form behind
that absolute address still wants a GUI check before the port
relies on it.

### The loader blob map (`$11654` sources and `$10504` siblings)

Both upload helpers take 12-byte records of (kind byte, sub
byte, source long at +2, link-condition byte at +6, next long at
+8). `$2572` streams the source bytes to motion-object RAM
(`$A03000` region, XOR masks from `$7294`); `$2A24` runs `$2572`
and files the record in a 4-deep register at `$401F04`
(pointer, length, tag `$1E`, flags), returning 0 when full.

`$11654` names, with `sVar1` = `$2000` when `$400392` is 2 else
0:

- `$2572(&22A26, $1800)`: kind `$0C` sub `$1C`, source `$22EF0`
  (`_` fill plus `@ 1984 ATARI`, live confirmed).
- `$2572(&22A32, $3000-sVar1)`: kind `$0C` sub `$1D`, source
  `$22F04` (`@ 1984 ATARI GAMES` plus `6502 NOT RES...`, live
  confirmed).
- Flavor A (`$4003EA` -1 or above `$17`): `$2A24` of
  `$22A7A`/`$22A86`/`$22A92` with lengths
  `$3800`/`$3000`/`$3C00` minus `sVar1`, tag `$1E`, then
  `$4003EE` = 2. Kind `$09` records pointing at `$23040`,
  `$2305A`, `$23074` (`PUSH 1 OR 2 PLAYER START`, live
  confirmed).
- Flavor B (`$0B < $4003EA < $18`): `$2A24` of
  `$22A56`/`$22A62`/`$22A6E` with the same lengths, then
  `$4003EE` = 1. Kind `$0B` records pointing at `$23004`,
  `$23018`, `$2302C` (`PUSH 1 PLAYER START`, live confirmed).

Live after 600 attract frames `$4003EA` reads 0 and `$4003EE`
reads 0, so neither flavor branch runs in attract mode; the
unconditional `$22A26`/`$22A32` pair owns the title text there.
The `$10504` level loads use the same record shape: `$22B16`
(kind `$03` to `$2314C`, `_____SCORE...`) and `$22B22` (kind
`$03` to `$23152`) for player 1, plus `$22B2E`/`$22B3A` (kind
`$20` to `$23158`/`$2315E`) for player 2, with `$2572` lengths
`$1C00`/`$2000`/`$1C00`/`$2400`. Chained variants link through
+8 (for example `$22B46` kind `$03` to `$23366`, `WON LAST ...
RACE`, chaining to `$22B52`; `$2291E` kind `$08` to `$2317C`,
chaining to `$2292A`). Per-level text and code pointers come
from the `$1F15E`/`$1F176` tables indexed by `$400394`, the
`$22DF2` plus `$22E16`-`$22E82` continue strings, the `$1D362`
level-select letters, the `$1EFF6` slot records, and the
`$1EF7A` jingle table.

### Gap table boundaries (refined)

- `$1D360`: 8-byte-stride rows through about `$1D3F3`; the
  `$1D3F4`/`$1D3FC` direction byte pairs already recorded sit at
  its tail.
- `$1D8A8`: `$1C`-stride records, head long to the shared
  `$20000` table (live confirmed), verified at `$1D8A8` and
  `$1D8C4`.
- `$20000`: `$ABCD` sentinel fill, then the numeric table (live
  confirmed).
- `$22A00`: `$2572` 12-byte records in the chained variant
  (for example `$22A3E` kind `$0C` to `$238D0` chaining to
  `$22A4A` to `$238E0`).
- `$24000`: numeric records with ASCII pairs (`JG`, `IG`,
  `IF`, `CF`, `CE`, ...).
- `$2BE14` is the sixth entry of the level pointer table
  (level-6 header `$02E790`), not a separate table; the bytes
  after it at `$2BE18` are byte data, which the `$1344C` pen
  argument uses as a constant base.
- Live session backing all of this: `marblemadness` open on
  `marble.zip`, 600 frames, 0 faults, 726 interrupts. Live
  reads confirming Ghidra bytes: `$2BE00` table, level-1
  header, `$23004`, `$23040`, `$22EF0`, `$22F04`, `$1D8A8`
  head, `$20000` fill, `$400474` = `$02BEE2`, `$400970` = 0,
  `$4003EA`/`$4003EE` = 0.

### The slot update (`FUN_000121b8`, six sound sites, HUD spawn)

Per-slot physics and state, called directly from `$158F6` and
from four computed `$253EC` switch sites (cases 0, 1, 5, 6).
It snapshots velocity to `$400684`/`$400688`/`$40068C`, syncs
through `$1BAB2`, and reads ground with `$1CC62(0)`. Inside
`$100001` of ground it integrates position by velocity,
re-syncs, runs `$1C676`, and takes the `$12886` anti-tunnel path
when the averaged crossing test trips. It clears the `$400666`
and `$400668` collision flags around `$29CCE`, skips the rest
when slot+`$16` is `$0A` or slot+`$1A` is 4, and otherwise runs
`$1BC88` plus, for the two player slots only, `$14E92`,
`$175C8`, `$1881C`, `$1924E`, `$19D94`, and `$1365C` (mode
`$0B` returns before `$1365C`). A second `$1CC62(0)` query feeds
`$160F6`; a fall past `$80000` with mode 0 and downward velocity
latches slot+`$36` to 2, stores the tile indices, forces
velocity to -$6000, and fires `$158AC($45)`. The latched path
either destroys (off the fall: `$15884`, `$158AC($46)`,
`$25BAE(4)`) or lands (snap to ground, `$25C74`,
`$158AC($46)` plus `$158AC($5D)`, with `$158AC($10)` on the
level-3 flavor gate). Landing on a scored tile spawns HUD text
through the `$40098C` records plus `$18A1E` and
`$18E6C($2A)`, masked per player by the `$4003BA` bits for
slot+`$1B` values 1, 2, and 3, then arms `$285B0`. The tail runs
`$1B9CC(slot,0)`, `$1C014` (primary slots only, except modes
1 and 5), `$1281C`, `$1706C`, and the mode-character
`$25E7C` plus `$25DF6` outside demo state. Despite the
issue shorthand, this routine is the per-frame marble
worker, not a text engine; where the text overlay itself
renders is still open (candidates `$1365C` and the
`$18A1E`-record path, or a real low `$21B8`). The six `$158AC` sites are `$45`, three `$46`
variants, `$5D`, and `$10`. Live at attract frame 600, player-0
status reads 1 (slot live) while the HUD table at `$40098C`
reads idle zeros.

### The slot dispatcher (`FUN_000158f6`) and its walker (`FUN_000158cc`)

`$158CC` walks exactly the 2-entry marble table at `$4009A4`
(stride `$7C`, matching the slots note) through `$158F6`, and
`$158F6` has no other caller. `$158F6(slot)` skips status-0
slots; counts down type `!`/`"` slots at +`$6C` and type `$`
slots at +`$56` into `$160D4`; runs status-2 slots through
`$25FC2`, `$1B9CC`, and `$1281C` and returns (skipping the
trio below); and sends every other live slot through
`$253BC`, `$182BA`, and `$121B8`. Both `$1B9CC` and `$1281C`
are called with the slot alone: the gate derives primary
from the slot address (same reading as the `$259B4` port),
but the scroll flag arrives in whatever the caller left in
the register, so the intended flag value for the status-2
path is still open.

### The marble scatter (`FUN_00018cd2`)

`$18CD2(n, flavor)` fills `n` records at `$400A9C` (stride 10
bytes) with PRNG-scattered spawns: x from `$13A98($100)` scaled
by `$10` off `$24`, y from `$13A98($80)` off `$30`, two more
from `$13A98($60)` off -$30 with sign-side `$10` nudges, and the
direction word from the flavor (negative picks
`$13A98(8)` for -1 or `$13A98(2)` otherwise, else the flavor
itself) shifted left 11. Each record spawns through
`$18E6C($2C, i)`, and the count lands in `$4003E2`. A -1 flavor
first rebuilds through `$26CFA`. Direct callers are `$11B18`,
`$18A88`, and `$11452`. Live at attract frame 600, `$4003E2`
reads 0: no scatter runs in this window.

Ported (atl, host-checked): `$158F6` lands as `sis_158f6`
plus the `$158CC` walker,
threading the ported retarget, stepper, scroll, gate,
mover, and `$121B8` leaves through one context struct;
`$18CD2`, with a
file-static `$26CFA` palette fill. The census left the
scroll flag open: the residue is the pushed slot low byte
(`$A4`/`$20` on the marble path), always nonzero, so the
port takes the flag as an argument and the walker passes
nonzero. Host vectors come from
`tests/models/atl_model.py`: the skip, countdown trio,
status-2 stepper, dollar countdown, and mover arms, plus
the explicit, -1, negative, and zero scatters with both
drop arms. The dispatch pair fills chunk B, so `sys1.ld`
sections it into chunk G from the first-pass slack. Live
boot still runs 600 frames with 0 faults and the
established signature.

### The mode switch (`FUN_000253ec`, four computed `$121B8` sites)

Per-slot mode machine on slot+`$1A` (0 through `$0B`), with a
pre-step for modes outside {2, 4, `$0A`, `$0B`, 7} that advances
the mode by slot+`$69` (clamping below -$16 to `$EA` and at or
above 3 to 2) and counts odd-mode `$1C` past `(` into `$FF`
with slot+`$36` cleared. Cases: 0 runs `$253BC`, `$17F66`,
`$121B8`, or arms mode 8 through the `$216AA` stream with
`$158AC($53)`; 1 and 5 add `$25FC2` and countdowns around the
same trio; 2 runs `$25FC2`, `$1B9CC(1)`, `$1281C`; 3 runs
`$1B9CC(1)`, `$1C014`, `$1281C` with timed `$285B0` or
`$158AC($45)` exits; 4 aims through `$13ADE`/`$17CB8`; 6 runs
`$121B8` (plus `$1815A` in state 1) down to zero velocity; 7
runs `$253BC` only; 8 counts down through `$1B9CC(1)`,
`$1C014`, `$1281C`; 9 runs `$176D2`, `$25FC2`, `$1B9CC(1)`,
`$1281C`; `$0A` files a `$1F016`-indexed record with `$1D752`
or `$1D798` by its +`$1F` byte, plays the `$1EF5A` jingle and
`$158AC($3C)`, and drops to mode 4; `$0B` destroys through
`$13ADE` and `$25BAE(4)`. The four `COMPUTED_CALL` xrefs into
`$121B8` from cases 0, 1, 5, and 6 are the switch dispatch this
issue names. `$1960E` beside it is only a PRNG stagger (two or
three `$13A98` draws into slot+`$26`, then `$19692`), with a
single caller in `$194BA`.

### Gap-record consumers without direct xrefs (GUI-pass head start)

`$1D8A8` carries no DATA xrefs: it is reached by computed
address math, so the GUI pass still owns drawing its fields.
Consumers found statically: `$253EC` case `$0A` files the gap
templates `$1D752`/`$1D798` into `$1F016` records, and `$1D752`
holds upload-style 12-byte records (kind 0, sub `$0C`,
sources `$21FE6` and `$20C14`); the `$1D362` level-select
letters feed `$28EB2`; the `$22E16`-`$22E82` continue strings
were mapped under the loader note above. Live backing: the same
`marblemadness` session at frame 600, 0 faults, PC `$25FC`.

### yce list and emitter port (live-checked)

The pure list core: 28CA6 reset (type-0
extents plus 0xFF fill), 28C7E clear (`[param<<6, 0x780)`),
18E6C sorted spawn (entry 31 never written, full-list insert
drops entry 30), and the 1A7A8 pass. The
1A8D2 emitter over a flat byte array with explicit big-endian
reads; sprite `0xFFFFFFFF` skips. Host tests pin both against
an independent Python model (`/tmp/emit_model.py`), which
caught one stale script pointer in the counted-form vectors
before they were pinned. `make check` passes all nine suites
and the m68k cartridge build links clean with the checksum
patched. Live on `marblemadness` at frame 900 with 0 faults:
the ROM builder sits on page 1 with count 7 at `$400406`,
all three word cursors plus the index cursor exactly 7 words
past their page bases, last indexed triplet FA `$0007`, FE
`$0DC0`, F6 `$0B00`. The full 26F3E builder switch follows the
same pattern, with vectors from
`/tmp/build_model.py`, which caught a swapped timer field and
a misordered list before pinning.

The 1A668 decoder, the 16F6C painter, and
the 1344C uploader. The decoder reads the flag bit above the
13-bit window (the decompile's `uVar2 & 0x2000` on the shifted
word, not on the masked code) with a flag-prefixed bitstream,
threading the low-pen accumulator across calls exactly like
the ROM data register; the host pins 0 at start. The painter
wraps to current minus `0xFC0` words and the uploader wraps
back a full `0x1000`, both mirrored from the decompile after
a first draft got them wrong; tile offsets are byte valued
and pen bytes are stream offsets, also caught by the vectors
(`/tmp/tile_model.py`, DFS-built chain covering every path
with pen reloads). Live on `marblemadness` at frame 1200 with
0 faults: upload request `$400970` idle at 0, decoded pen
words present in playfield RAM (`$2173` runs at `$A00006`),
and all three builder cursors exactly 11 words past their
page-1 bases. That completes the yce display pipeline port.

### y2u physics core port (live-checked)

The publish (1BAB2), quantize (1BB50),
ground query (1CC62), height walker (1CABA), direction init
(25B40), and scroll tracker (1B9CC) over explicit big-endian
slot bytes. The walker threads step rows, scroll sums, and the
byte-granular cache exactly like the ROM, with the chain walk,
the 1ED62 select, and the flat fill all covered; vectors come
from `/tmp/walk_model.py` over a fixture hitting flat-fill,
tile-record, out-of-bounds, and ed62 paths. The port caught no
model disagreements once the tile-table offsets were read as
bytes. `make check` passes all twelve suites and the m68k
cartridge links clean with the checksum patched. Live on
`marblemadness` at frame 1500 with 0 faults: tile indices
`$400696`/`$400698` read `$49`/`$42` (demo well into the
level), the `$401C28` cache head holds live heights (`$3FD6`
repeated), and player-0 status reads 1. The follow-up ports
sis_height, sis_sight (kinds 0 through 2), and sis_gate into
the same module, with kind-0 normal, fallback, and slope
triplets, the kind-1 count-3 cut, the kind-2 referenced
record, both gate polarities plus the full-record and mode-4
early-outs, and direct height pair and chain/ed62 vectors, all
cross-checked against `/tmp/sight_model.py` (which caught a
double-deref in the kind-2 fixture and a byte-address slip in
the pair test). Live on `marblemadness` at frame 1800 with 0
faults: slot triplets present at the sight cursor, parity 0,
player-0 status 1.

`sis_orient` ports 1C014 over the same layout. Velocity comes
from the longs at +`$0`/`+$4` shifted right 4 (not the words
at +`$2`/`+$4` an early draft used), with a zero-velocity
fast path through a `$58` mode-`$0A` gate. One zero axis
takes fixed 0x4000 sines; two nonzero axes normalize through
1C61E on the squared ratio plus 0x4000, with the reciprocal
split by which axis is smaller. Tilt indexes 1EDA2 at
`(u14/7)>>6` and `(0x1922-u14/7)>>6` with signed two-word
lerps; 1EDA2 descends from 0x4000, so the signed diff is
load-bearing and the shared 1C61E lookup stays unsigned.
The 3x3-style basis folds sines, tilt, and the cross terms,
normalizes the `$CA`-selected pair through 1C61E when its
length leaves [`$1F80000`, `$2080000`], mirrors all three
pairs, and bumps the byte at +`$CA` with wrap at 8. Eight
descriptors pack two screen-space values per 32-bit word
and selection-sort ascending by the signed high word; the
best four become triplets at +`$A4` (stride 6) with the pen
from 24ADE indexed by slope class, the `$8000` bit and
x/y shifts on negative slope, and the 24B2C byte on y.
The zero-velocity skip leaves the ROM's basis words as
uninitialized stack garbage, so the port zeroes them and
stays deterministic; primary for the gate is the first two
slots (`$400018`/`$4000FA`). Vectors come from
`/tmp/orient_model.py` over live 1EDA2/1EE6E/24ADE/24B2C
bytes: single axis, dual axis, the CA normalize pass,
zero skip, state-4 fill, and both z-scale flavors.

259B4: per live slot the
level word at `$400474`+`$14`+2s seeds the position longs,
`$400696`/`$400698` go `$FFFF`, then publish, ground into
+`$14`, field clearing, windrose from the 1D3F4/1D3FC bytes,
scroll, orient, gate, spawn of (1, +`$19`), the under-2
timer clear, mode 9 plus `$6E` `$FF`, and the state-3
+`$58` flavor (`$17` when +`$19` is 0, else `$18`) with
+`$59` `$FF`. Only +`$18` == 3 enters; anything else is
cleared to 0 and skipped. `tests/test_setup.c` pins two
states against `/tmp/setup_model.py`. Two readings stay
open: the committed scroll port takes its mode char from
slot+`$16` while the 1B9CC decompile reads the int at
+`$16` (byte +`$58`), and the spawn index truncates the
ROM's negative int to a byte; the setup fixtures keep both
mode offsets zero and use nonnegative indices, so neither
reading is pinned. Live on `marblemadness` at frame 600
with 0 faults: PC `$01019A`, 467 interrupts, watchdog
count 1 with 0 fires. That completes the y2u port.

ROM-trap input classes stay out of every comparison. The
normalize divisor `(len>>14)&0xFFFF` reaches 0 on near-zero
vectors with a CA match (Suite D edges), which is a DIVU
zero-divide trap on hardware and SIGFPE on the host; three
such records (163, 170, 194) are excluded by skip list and
the port keeps the trap rather than guarding it. Two more
classes were surveyed and never observed in 200 records:
ade indices outside the blob (all fell in `[0, 38]`) and
odd-address word reads (all bases even, every index
integral). New classes get a skip entry plus a note here,
never a silent guard in `src/`.

### 7u8 slot workers port (first slice, live-checked)

Three leaves of the `$158F6` dispatch:
the position snapshot (`$253BC`: tile coords from the
position longs, ground from +`$14`, mode from +`$1B` when
+`$36` is clear), the nearest-record search (`$15D10`:
6-byte stride, either leading byte `-1` ends the scan,
weighted pick into +`$6E`), and the re-target (`$160D4`:
mode `$23`, refresh, +`$68` to `$70000`). The `$15D10`
table address rides as a mem offset like the other table
bases; an empty table stays 0 where the ROM leaves stack
garbage. Vectors are hand-computed (both lerp branches,
tie-keeps-earliest, signed record bytes, guarded and
unguarded sync). The status-2 single-arg `$1B9CC` flag and
the `$121B8` call chain stay open.

### 7u8 mover leaves port (second slice, live-checked)

Seven more slot workers, closing the
`$182BA` dependency cone except the `$15E24` chase and the
`$121B8` tail call: pair comparison (`$15FE6`, signed
`+0x1B` order and tile-sum tie-break), flag accumulation
(`$28608`, +`$BC` sum plus a bit from slot+`$19`), the
`$1EEF8` rescale with the 0xA0 wrap and threshold clamp
(`$261BC`, primary-gated), its mode-selected entry
(`$26196`, 0x40000 vs 0x50000), the indexed waypoint pick
(`$15C46`, pointer table confirmed by disassembly to
scale X by four), record stepping (`$160AE`), and the
mode dispatcher (`$1605C`). The disassembly check mattered:
`(&DAT_0001eff6)[X]` scales X by four (long-pointer
table), where the decompiler text alone suggests bytes.
`$25FC2`, `$15E24`, `$15DB6`, `$182BA` proper, and
`$158F6` itself wait on the sound trigger and the marble
worker; the `$261BC` threshold divisor is another trap
class (zero only when the shifted speed aliases to 0).

### 7u8 mover core port (third slice, live-checked)

The chase (`$15E24`: work-RAM scan
with the two-player tiebreak, weighted pick, 0x21/0x22
mode folding with the s5 slot write), the match
dispatcher (`$15DB6`: position match clears 0x23, then
nearest or chase), and the mover itself (`$182BA`: fall
clamp, two record paths, divide-by-speed steering, and
dampen). The single-arg `$1B9CC`/`$26196` calls in
`$158F6`/`$182BA` carry the caller's leftover stack slot,
which always holds the nonzero slot address here, so the
port passes an explicit nonzero flag. The `$24` mode
branch in the mover is unreachable through match and
stays for fidelity. Vectors come from the independent
`/tmp/mover_model.py`: 2-player pick, mode-0x21 and
0x22 paths, fall clamp, both record paths, and the
full mover pipeline.

### 7u8 sound and death cluster (fourth slice, live-checked)

The sound trigger (`$158AC`: flag at
`$4003B8` suppresses, else the id is staged at a caller
latch and 1 is reported; the ROM hands the id to the
driver through the `$4C6E` thunk, which polls `$F60001`
and writes `$FE....`, unobservable in the test image, so
the latch is the codebase seam idiom and no caller reads
the return), the death jingle (`$15884`: `$3A` then `$3B`
unless the level byte holds 2), the queue delete
(`$18F46`: drop the (bank, id) entry addressed through
the `$1F0E2` long table from the `$4003BC` `-1`
terminated queue, zeroing the entry head), the award
(`$285B0`: accum delta from the `$23CD4` shorts with the
flag bit in `$40039C`, `$D4` from the `$23CF6` longs, and
the status bytes), and the slot kill (`$15BD0`: clear the
mode with a (2, id) unqueue, then award index 3 to every
live non-mode-2 slot). Vectors come from the independent
`/tmp/snd_model.py`: on/off staging, both levels, queue
hit/miss/full, two award indices, and clear plus grant.
`$121B8` calls `$1B9CC` with an explicit 0 while `$158F6`
relies on the leftover stack slot, confirming the flag
is a real parameter with 0/1 values. `$15BD0` compares
its byte counter against the word count, so counts of
128 or more hang the ROM; the port iterates the byte
count and terminates instead. No new trap classes: no
division in this cluster, and queue bytes stay table
indices or `-1` by construction. Live boot of the
rebuilt image runs 600 frames with 0 faults and the
established signature (trap marker zero,
`vblank_count` `0x01D3`); the sound region reads zeroed
because the game never runs in the test image, so full
behavior proof waits on game integration. Next closable
piece is `$160F6` (needs only the trigger); `$25FC2`
still waits on the `$2591A` chain behind `$25BAE`.

### 7u8 support scan (fifth slice, live-checked)

The support scan (`$160F6`: the 8-bit
support mask from the display globals, the +0x36 state
settle with the tile anchor, and the mask ride toward the
support height with a fall back to 2). The display block
enters as one base address with `$66A`-relative offsets,
matching the mem-offset idiom; the class gate, the order
table at `$2398C` (`00 00 01 02 04 00 60 00`), and the
`$1CC62(0)` height enter as data. Two readings from the
port: the marble branch re-anchors at the current tile,
so the ride always starts at zero delta, and the
`+0x37` byte compare is signed, so mask `$80` re-anchors
every frame exactly like the ROM. Vectors come from the
independent `/tmp/sup_model.py`: all eight bits through
anchor and ride, the two-bit minimum, the `$00` class
edge, the non-marble no-op, tall and short falls, the
untouched state 2, and the near and far anchors. The
model corrected two hand predictions: diagonal bits
qualify after the anchor reset (no fall), and `$2398C`
index 3 holds 2, so bit 7 rides for `$10000`, not
`$20000`. No new trap classes: no division, and the
order-table indices stay 0..7 from the `$69E`/`$6A0`
sub-tiles. Live boot of the rebuilt image runs 600
frames with 0 faults and the established signature.
`$25FC2` still waits on the `$2591A` chain; `$121B8`
keeps the remaining marble behaviors.

`tests/phosphor/diff_160f6.rhai` plants the support
scan entry over a scratch slot plus staged display
globals (silent `$12` class throughout, so neither
`$158AC` arm fires): a mask plant settling to state 1
with the tile anchor, a tall fall to state 2, a short
settle to state 0, a grounded fall proving the ground
long is read, a ride lifting z by `$20000`, and an
untouched state-2 shape, all wired into
`check-phosphor`. Live boot stays green
(`boot_600f` unchanged).

### 7u8 presupport scan (sixth slice, live-checked)

The presupport scan (`$1C676`: the
four directional flag blocks with per-direction
interpolation off the extent table, the eight diagonal
comparisons, and the unconditional height normalization
against `$694`), plus the velocity swap (`$12886`:
exchange the first two slot longs). The display block
and `$401C28` enter as two bases. **`$401C28` IS NOT AN EXTENT
TABLE**, which this entry called it: it is `sis_heightgrid`, sixteen
words holding four cells of four corner heights, and
`docs/level-format.md` has the layout. Two
readings, both since confirmed: unfired blocks still lose `$694`
every call, and the diagonal strict inequalities force
the neighboring cardinal blocks along, so bit 4 never
stands alone. Vectors come from the independent
`/tmp/pre_model.py`: flag 1/2/3 with interpolation, the
all-equal normalization, three diagonal shapes, and an
end-to-end check running presupport into the support
scan (`/tmp/integ_check.py`), which anchors exactly as
predicted. No new trap classes: one signed shift with
a static divisor of 8, and table indices stay in range
from the extent words. The slice grew `.text` past the
`$17FFE` checksum fixup, so `sys1.ld` now chunks code
around all four fixup pairs (see its header); the
rebuilt image boots 600 frames with 0 faults and the
established signature. Next closable pieces are the
`$1B5A6`/`$1B5B4`/`$1B5C2` bounce cluster and the
`$15460`/`$14E92` enemy pair; `$25FC2` and `$1BC88`
still wait on the `$2591A` chain behind `$25BAE`.

### 7u8 bounce response (seventh slice, live-checked)

The bounce cluster: the abs helper
(`$1B5A6`, two's-complement wrap matching `NEG`), the
negative-abs helper (`$1B5B4`), and the bounce itself
(`$1B5C2`: eight directional folds of the two velocity
longs, publishing changed components with the `$684`
and `$688` snapshots and requesting `$34` when anything
changed). The disassembly confirms the decompile's
second-disjunct shape: `cmpi.b #2` with a signed branch,
so flag values above 2 take the alternate path, and the
diagonal pairs test the tile deltas for nonzero rather
than comparing coarse against fine. Vectors come from
the independent `/tmp/bnc_model.py`: all sixteen
direction halves, the quiet floor, and the sign noop
that sets no flags. The model caught one hand slip: the
negative-abs of an already-negative `vx` is identity,
so the `$66A` bit-7 case sets only the `$668` flag. No
new trap classes: no division, and the helpers wrap
exactly like the hardware negate. Live boot of the
rebuilt image runs 600 frames with 0 faults and the
established signature. Next is the `$15460`/`$14E92`
enemy pair; `$25FC2` and `$1BC88` still wait on the
`$2591A` chain behind `$25BAE`.

### 7u8 sequence stepper (eighth slice, live-checked)

The sequence stepper (`$15460`: the
mode 0/3 direction pick from the movement direction and
waypoint target, the mode 1/5/6 pointer plants, the mode
2 chase latch, the mode 4 spin-direction pick, and the
shared mirror-to-`$58` epilogue with the step flags). It
is a shared helper, not enemy-only: callers are the
`$14E92` enemy scan, the `$15670` helper, and seven
computed calls from the `$15148` dispatch. Vectors come
from the independent `/tmp/seq_model.py`: all six mode
0/3 directions plus the moving case, mode 1, all four
mode 2 outcomes, all four mode 4 spins, and modes 5, 6,
and the unhandled 7. The model caught two hand slips: a
tile-versus-sub-tile position scale, and a mode 2
fixture that missed the catch path. The `$14E92` scan
itself stays unported: it fans out to eleven unported
callees (`$2648C`, `$13A98`, `$12896`, `$1CD00`,
`$17CB8`, `$1BAB2`, `$1CC62`, `$15884`, `$25BAE`,
`$25C74`, `$15BD0`, plus the ported trigger), so it
waits with `$25FC2` and `$1BC88` on the `$2591A` chain.
No new trap classes: arithmetic shifts only, in the
established pattern. Live boot of the rebuilt image
runs 600 frames with 0 faults and the established
signature. What remains closable is the display-builder
chain behind `$1BAB2` and the long `$121B8` worker.

### 7u8 holes and tilt (ninth slice, live-checked)

The hole trigger (`$19D94`: level 4
scan of ten `$38`-stride records, capturing the marble
in the first live untriggered record whose box holds
the fine position) and the tilt adder (`$1706C`: slope
velocity from the support flags through the `$23D40`
order table keyed by the `$69F`/`$6A1` sub-tiles). Both
are closed: the trigger needs only the ported sound,
and the tilt reads tables and globals only. Vectors
come from the independent `/tmp/hole_model.py`: all
eight tilt directions plus the quiet floor and the flat
height gate, and the capture plus its four misses. No
new trap classes: no division, and the order-table
indices stay 0..7 from the sub-tile bytes. Live boot of
the rebuilt image runs 600 frames with 0 faults and
the established signature. What remains is the
`$194BA` dispatcher and its three callees, the
display-builder chain behind `$1BAB2`, and the long
`$121B8` worker.

### 7u8 foe engine (tenth slice, live-checked)

The enemy facing and capture cluster
(`$1953E` animation choice by subtype and velocity sign;
`$193D8` 12-unit record overlap skipping dead, caught,
and self records; `$19460` 16 by 16 bitmap solid test
with out-of-range reading solid; `$1937C` combined block
test; `$19976` table step with quarter speed for subtype
7; `$19692` twelve-try and `$198BC` nine-try placement
searches with restore and facing rotation, giving up at
facing `$10`; `$1960E` mode 0 wander with the subtype 7
narrow turn and the subtype 9 full-stop roll; `$1973C`
nearest-slot chase with the subtype 7 quadrant ladder;
`$194BA` mode dispatch; `$1924E` level 4 marble capture
awarding index `$E` plus 500). The record overlap is
named `sis_foe_overlap` because `sis_overlap` already
means the extent box test. Vectors come from the
independent `/tmp/foe_model.py`: 13 animation picks, 6
overlap cases, 4 bitmap cells, 3 block tests, 3 steps, 3
plus 3 search outcomes including the revisit skip, 4
wander walks with pinned RNG seeds, 3 chases, 7
dispatches, and 6 captures including the second-record
catch. The model caught one hand slip: the subtype 4
capture writes `$21EFE` through the mode 2 dispatch path,
not through the subtype branches. The RNG reuses
`sis_rand` for `$13A98` after the live proof that the
high half reads zero. No new trap classes: no division,
and all table indices stay in range by construction or
by the give-up. Live boot of the rebuilt image runs 600
frames with 0 faults, trap marker zero, and the
`vblank_count` high word `$01D3`. What remains is the
`$14E92` scan, the `$25FC2` chain, the display-builder
chain behind `$1BAB2`, and the long `$121B8` worker.

### 7u8 catch scan (eleventh slice, live-checked)

The caught-by-enemy scan (`$14E92`: on
levels 1, 2, and 5, test the marble against four
stride-`$60` records with the box pointer or the default
8x8 box, copying the marble velocity into the record and
parking the marble on a catch). Other levels return 5. A
fully dead table returns 0 in the port; the ROM returns
whatever the stack holds there, which no caller can use
deterministically, so the port zeroes the accumulator and
notes it here. The `$39` catch sound stages through the
same caller-latch seam as the other engine sounds.
Vectors come from the independent `/tmp/snare_model.py`:
level guard, dead table, z miss, mode-0 catch with the
full marble park, mode-1 ride-through, mode-1 steal,
sound branch, mode-5 keep, and default box. No new trap
classes: no division, and all reads stay inside the
record and box tables. Live boot of the rebuilt image
runs 600 frames with 0 faults, trap marker zero, and the
`vblank_count` high word `$01D3`. What remains is the
`$121B8` worker (blocked on this slice and `$25FC2`),
the display-builder chain, and the `$25FC2` chain.

### 7u8 T1a bottom layer (twelfth slice, live-checked)

Ten bottom-layer functions: `$1B12A`
record-box computer, `$1A80A` box overlap, `$12F44` record
control, `$1D06A` pen triplet emitter, `$26B66` queue push,
`$1BB50` publish quantize, `$1BB28` publish record,
`$13334` publish request, `$186AC` level-3 spawner, and
`$18E6C` spawn insert. The box pointer is doubly indirect
(the record holds a cell address and the cell holds the box
address), confirmed twice against the decompile; the flat
reading would chase garbage. A `-1` intermediate address
would trap on hardware and stays out of the vectors. The
level-3 tables, pen tables, and award bytes are live ROM
bytes; the pointer tables are remapped to fixture cells
(the ROM holds absolute pointers). Edge cases pinned: the unknown box type keeps the
index-times-4 width, the `$0F` type and fully dead scan
return zero where the ROM reads stack garbage, and the
negative award index reads below the table from live bytes.
Slots.o outgrew chunk B, so `extents.o` moves to chunk C
in `sys1.ld`; about 440 bytes remain in B, so the T1b
interpreter will likely force the slots.o split. Live boot of the rebuilt image runs 600
frames with 0 faults, trap marker zero, and the
`vblank_count` high word `$01D3`. What remains is the T1b
interpreter, the text path, the respawn chain, the `$29CCE`
worker, and the `$121B8` worker.

### fsk T1b script interpreter (thirteenth slice, live-checked)

New `src/script.c` gains the `$12896` slot script
interpreter (opcodes `$00` through `$12`, looping while the
opcode says continue) and the `$13966` requester (state-gated
entry sounds, the `$186AC` level-3 spawn, then the
25-record `$400A9C` loop planting `$1D766` or `$1D7AC` by
flavor with a class sound from `$1EF42` before each run).
Opcodes `$00`, `$01`, `$02`, `$03`, `$0F`, and `$11` stop;
the rest continue. The `$08` and `$12` slot scans range-check
the tile gap at 0..2 and match on class; a missed `$08`
skips two bytes into the jump target, whose low word
decodes above `$12` and ends the run, which is what the ROM
does. The D0 the ROM returns is not consumed by any caller
in the linked set, so both entry points return void. The
new object lands in chunk C through the catch-all at
`$24B20` (5,544 bytes; chunk C holds about 24.8KB of 32KB
and chunk B is untouched), so the feared slots.o split is
not needed. Vectors come from the independent
`/tmp/script_model.py`: all 19 opcode paths, the counter
loops, the jump and bookmark pair, both scans hit and
missed, the requester gating in states 4, 3, and other, and
the real `$1D766` head bytes. Live Phosphor bytes match
Ghidra at the entry, `$1D766`, and `$1EF42`; the live game
reaches `$12896` at frame 676 on record `$400A9C` with
opcode `$08`, script `$1DEB6`, and jump target `$1DE7C`,
exactly the modeled layout. Live boot runs past 676 frames
with 0 faults. What remains is the text path, the respawn
chain, the `$29CCE` worker, and the `$121B8` worker.

### k74 cartridge text path (fourteenth slice, live-checked)

The `$1365C` class transition
engine and the `$18A1E` text position packer. The engine
walks the state-indexed table at `$1EB16` when the scroll
pair moves, firing only when a record range covers the new
pair but not the current one; a `-1` class runs the
attrition path (queue push at `$400408`, award index
`state*2+3` from `$23CD4`/`$23CF6`, death jingle, table
velocities or a zero park, class sound from `$1EF72`), and
class 4 in state 3 runs the 25-record loop (record control
for mode 4, flavor `$1D752`/`$1D798` script plants with a
`$1EF5A` class sound for mode 2). A changed class then runs
the `$13966` requester. The packer folds a triplet record
into the display word unless its guard byte holds -1. The
new object lands in chunk C through the catch-all at
`$260C8` (1,946 bytes; chunk C holds about 26.9KB of 32KB).
Vectors come from the independent `/tmp/text_model.py`:
the packer, the early return, the attrition path with the
state-0 zero park, the class-4 loop, the same-class return,
the walk-off, both negative-byte branches with real table
bytes, and the take-[3] tail that sounds `$12`. Live
Phosphor bytes match Ghidra at `$1EB16` and `$239B8`, and
the live game reaches `$1365C` at frame 700. Live boot runs
600 frames with 0 faults. What remains is the `$25FC2`
chain, the `$29CCE` worker, the display-builder chain, and
the `$121B8` worker.

### ghw respawn chain (fifteenth slice, live-checked)

The `$25FC2` stepper, the
`$25BAE` spawn planter, the `$25C74` animation worker, the
`$2591A` level entry, the `$262B2` reverse spawn search,
the `$2637A` nearest-entry search, the `$1B9CC` scroll
tracker, the `$1CC62` ground query, the `$1CABA` extent
rebuild, the `$17CB8` proximity scan, and the `$1BAB2`
publish entry; `$25B40` is the existing windrose with the
`$1D3F4`/`$1D3FC` tables. The publish entry lands here
rather than in the display-builder slice because its whole
tree (the T1a publish split plus the in-slice rebuild) is
available, keeping the slice link-closed; the builder chain
behind it stays with `cxh`. Two disassembly passes
corrected the decompile: the proximity metric is max + 3
times the shifted min, and `$1B9CC` reads the record at
`+0x14`/`+0x58`, not scaled `int` offsets. respawn.o filled
chunk C past `$27FFE`, so the link now deals chunks as the
script always planned: `.text_d` at `$28000` holds the new
object (6,740 bytes) with an `EXCLUDE_FILE` guard keeping
it out of `.text_c`. Vectors come from the independent
`/tmp/respawn_model.py`: all three proximity tables and
the miss, the sub-op plants, the full level entry, the
player and kill anim paths, the step counter and frame-9
plant, every end-of-script branch, the backward search
plant, both extent fills, the publish with and without the
scroll move, the scroll pack and bump, the windrose, and
the ground query both ways plus through a rebuild. Live
Phosphor bytes match Ghidra at `$1EF1A`, `$1D3F4`, and
`$20FDE`; `$25FC2` does not fire in attract or after a
coin plus start within the budgets tried, so its live path
waits on integration play. Live boot runs 600 frames with
0 faults. What remains is the `$29CCE` worker, the
display-builder chain, and the `$121B8` worker.

### st0 ROM-vs-C differentials (Phosphor suite)

`tests/phosphor/diff_prox.rhai` calls `$17CB8`
directly (stack frame plus trap return, `set_reg` pc/a7,
`run_until` the trap) and asserts D0 plus the `$40046A`
plant across table-1 exact and offset hits, table-2 and
table-3 hits, and a miss. `diff_caba.rhai` covers the
`$1CABA` zero, constant-fill, mid, and struct paths over
the live globals with ROM step tables. `diff_scroll.rhai`
covers the `$1B9CC` plain pack and the velocity bump,
asserting the pack and history shift through
write-watch hits. All three are wired into
`check-phosphor`. Two runner facts are load-bearing for
every future differential: CPU writes land only below
`$40200`, so stack, trap, and slot fixtures sit there;
and CPU reads observe pre-run state, so pushed returns
and republished globals are pre-poked exactly while
post-run `m.read` and `hits()` observe the results.

### t6g worker leaves (sixteenth slice, live-checked)

The `$2648C` publish, the `$13A98`
bounded RNG, the `$1BC88` proximity slot swap, and the
`$1CD00` plane projection. The RNG steps the `$4003A6`
word, reduces with a signed greater-than compare,
returns the stepped state on a zero bound, and leaves
the D0 high word untouched (zero at every in-tree call
site). `$1BC88` publishes, swaps the position longs,
exchanges velocity through the `$24AD6` table (a slot
velocity at or below the candidate keeps the slot
velocity, above takes the negated impulse, both halves
comparing slot against candidate), then runs the
retarget, sound, and kill-tail calls. `$1CD00` covers
flag -1, the bounds miss, negate with publish, the
project fold with 16-bit multiply factors, and the kill
branch (death jingle, sound `$46`, award or the
player-slot `$25BAE` sub-4 plant). The spawn-4 plant
stays with the dispatcher slice.

Three disassembly passes corrected the decompile again:
`$15BD0` is a three-argument (slot, grant, clear)
function with the grant loop inside, not a bare grant
call; its count is a word compare against a wrapping
byte counter, so counts are words; and `$160D4` is a
one-argument slot function (`0x1A` to `0x23`, nearest
scan, `0x68` to `0x70000`), which is exactly the
committed `sis_retarget`. The `$1BC88`/`$1CD00` award
sites push longs (`pea` pushes the address), so both
calls are 12-byte frames. Two shipped leaves had the
same word-width bug and are fixed here: `sis_killslot`
reads the count word and `sis_diesound` compares the
level word, with their fixtures converted to `put16`.

Vectors came from a model script since deleted (66 host
checks: publish, abs, six RNG cases, nearest, the miss,
both player hits, the keep-velocity case, both kill-tail
plants, flag -1, the miss, negate, project, the fold,
and the quiet, splice, and award killspawns). Live ROM
reads confirm the model tables: `$24AD6` bytes match,
`$23CD4`[3] is 1000, `$23CF6`[3] is 140202. Live boot
runs 600 frames with 0 faults. `tests/phosphor`
gains `diff_t6g_leaves.rhai` (publish, abs, RNG with a
high-word passthrough case) and the `diff_cd00.rhai`
flag -1 exit, both wired into `check-phosphor`;
`diff_bc88.rhai` is written but blocked and unwired
(the runner gives a hijacked call about eight frames
before the watchdog fires, and `$1BC88` needs more).
`t6g.o` fills chunk C past `$27FFE`, so the link deals
chunk E at `$29C00` with a combined `EXCLUDE_FILE`
guard (separate lines re-catch each other's files).
What remains is the `$29CCE` dispatcher itself with
its arms, the spawn-4 sub-branch, the display-builder
chain, and the `$121B8` worker.

## Lane 2 notes (surveys, all verified live in Phosphor)

- `$1344C` `$19` path: disassembly confirms absolute
  addressing (`movea.l $2BE14` at `$1353E`; tile table +4,
  extra table +$2A, pen base +$2BE18), exactly as
  decompiled; the tile.c port stands. Remaining GUI work is
  field drawing only (`$1D360` rows, `$1D8A8` records).
- Function count: `$1000C`/`$10012`/`$10018` verified
  `JMP $1018E`, and `$1018E` is a bare `RTE`. The
  344-vs-348 delta is the three thunks plus this target;
  the CPU32-vs-default recount caveat stands.
- `LAB_0001000c+4` sits at thunk+4 (jump-target operand
  bytes), safe to delete in the GUI pass.
- POS_X writers: all 455 attract writes to `$400690` come
  from `$1BACA` (inside `$1BAB2`); `$1BB08` never fires in
  attract, so its live coverage waits on gameplay or a
  planted call.
- Survey docs: `docs/display-chain-tnb.md` (the `$1BAB2`
  chain enumerated against disassembly with six port
  slices), `docs/marble-tap-map-36r.md` (every reference
  oracle tap mapped to a covering test or a gap),
  `docs/hw-seam-audits.md` (checksum, Slapstic window, and
  watchdog audits over ported modules), and
  `docs/s2n-baseline.md` (the s2n parity pins).

## Lane 1 notes (ports, all verified live in Phosphor)

- `$29CCE`: marble proximity worker dispatcher, 0x19
  records at `$400A9C` stride `$56`, `+0x1F` 40-arm switch;
  C `sis_proxwalk`, RHAI `diff_29cce.rhai`
  (project/player/break).
- `$1CD00`: plane projection with killspawn/spawn-4
  sub-branch; C `sis_planehit` plus f6 player-spawn case in
  the wired `diff_cd00.rhai`.
- `$1881C`: marble gate leaf over `$401650`, match plants
  response plus sound `$45`, near-miss folds; C
  `sis_gatehit`, RHAI `diff_1881c.rhai` (miss/fold/plant).
- `$175C8`: ghost-home leaf over `$401482`; no-hit path
  returns scratch low byte (all-dead returns entry byte,
  live-miss returns window byte, port reports 0 when none
  live); C `sis_acidhit`, RHAI `diff_175c8.rhai` with
  D2-marker leak pins.
- `$25E7C`: velocity fold through `$1EEF8` (live words
  pinned, index 17 is an unread 1); `mulu.w` keeps the
  full blend product; divu overflow keeps the dividend low
  word; mode byte from slot `+0x58` (2/4/3/else, -1
  skips); C `sis_velfold`, RHAI `diff_25e7c.rhai`.
- `$25DF6`: slope push; cells past 11 quadruple (word
  shift), level word 4 adds `cell*$800` else subtracts; C
  `sis_slopepush`, RHAI `diff_25df6.rhai`.
- `$121B8`: per-frame marble worker shell over the
  `$29CCE` dispatcher and the `$1881C`/`$25E7C`/`$25DF6`/
  `$175C8`/`$1B9CC` leaves. Scope is the shell and its
  dispatch; leaf behavior stays covered by the leaf
  tests. `$121B8` (split out of
  `t6g.o`: the shell outgrew chunk E, so it lands in
  `.text_c` through the catch-all), RHAI
  `diff_121b8.rhai` (skip/kill/mark/destroy/land). Model
  `tests/models/shell121b8_model.py` with eleven vectors.
  Tile mapping note: the live `$1BAB2` overwrites the
  `$400696`/`$400698` shell init with tile indices, while
  the host fixtures keep the split cells the C port
  reads; every vector that reads the tile words parks
  negative-high x/y so both read `$FFFF`. Live boot:
  1800-frame attract run, no faults; player-0 positions
  integrate while live and `$400696` tracks tile
  indices; `+0x58` stays 0 on the mark-free stretch
  (marks pinned by the planted call).

### cxh display chain (slices A+B, live-checked)

The first two unported feeders
from `docs/display-chain-tnb.md`: the X/Y publish leaf
(`$1BB08`: slot `+0x0C`/`+0x10` into `$400690`/`$400692`,
then `$1BB50` through the existing `sis_pubsplit`; no Z
publish, no `$1CABA` rebuild) and the slot-loop guard
(`$1BBAA`: armed flag, unsigned threshold gate, empty
list exit, signed 2 < word < 7 window with a class scan
to the `-1` terminator, then disarm plus a +0xCB sweep
over every live slot). The ROM walks a wrapping byte
counter against the count word, so counts past a byte
wrap hang it the way the `$15BD0` count does; the port
iterates the count and terminates instead. Nothing in
this chain touches the Slapstic window or playfield RAM:
every read hits flat ROM tables or work RAM, and every
write lands in work RAM. Trap classes: `$1BB08` needs
none (slot words plus shifts and compares; no division,
no table reads). Vectors come from the
independent `tests/models/dchain_model.py`: three
publish shapes and seven guard cases. The model input
caught one fixture slip (the quantize cells sit at
`disp+0x1E` and friends, not beside the publish words).
The planted-call scripts tripped on the state indexing:
state 4 reads the fifth long (`$24AA8`, list `14`), and
every fixture byte was re-verified live before
theorizing. `tests/phosphor` gains `diff_1bb08.rhai`
(three publish shapes) and `diff_1bbaa.rhai` (fire over
the live state-4 list, class miss, window-edge miss),
both wired into `check-phosphor`. Live boot of the
rebuilt image runs 600 frames with 0 faults and 467
interrupts.

### cxh display chain (slice C, live-checked)

The ground-proximity worker
(`$17934`: record select off `$1EFF6`, clamp, three
state windows, class-list scan, then loop-1 plant and
loop-2 anchor plus plant with the zero fallback). The
quantize, the extent fold over the zeroed block, and
the proximity miss are fixture properties covered by
the respawn suite; the port pins the record select,
the clamp, every window arm, and the plant decisions.
Vectors come from the extended
`tests/models/dchain_model.py` (six workers: loop-1
double plant, anchor plus fallback, loop-2 table plant,
and the state-1, state-0, and state-2 arms).
`tests/phosphor/diff_17934.rhai` plants the same shapes
over the live tables with expectations from a
fresh-machine harness running the C port, which the ROM
run confirms. Debugging that differential caught a
real planted-call hazard: the nested `$1CABA`
register save reaches about `$80` below the call SP,
so the usual `$400190` stack lands inside the live
player slot and clobbers the record class mid-walk;
the script plants its stack at `$401280` instead, and
later differentials with deep frames follow it. Next
are slices E and F (`$150D0`/`$19E42`/`$19A40`,
`$19BAA`).

### cxh display chain (slice D, live-checked)

The cursor leaf (`$132E0`: +4
advance doubled by a nonzero flag, reload from +0x46
or +0x4A at a -1 entry, countdown to zero) and the
publish-request driver (`$13068`: flavor-3 countdown
trio, the case 0 through 4 switch with the request,
cursor, and script calls, the mode-1 re-loop, and the
tail request). The driver reuses the existing
`sis_pubreq` and `sis_script`; the emit and award arms
stay covered by the T1a suite, and the request ids,
script ops 1 and 3, and countdown tables in the
fixtures keep every callee on its deterministic path.
Vectors come from the extended
`tests/models/dchain_model.py` (five cursor shapes and
ten driver shapes: countdown trio, both request arms,
cursor hit with script, case-2 fold and flag arms,
case 4 with tail, re-loop, and the dead record).
`tests/phosphor` gains `diff_132e0.rhai` (five cursor
shapes) and `diff_13068.rhai` (nine driver shapes over
the live countdown tables), both wired into
`check-phosphor`. The model caught one transcription
slip (script op 1 consumes its operand and two low
bytes, not just the opcode) and one fixture slip
(word pokes into byte countdown cells). Slice D grew
`dchain.o` past the `$27FFE` fixup, so the link deals
chunk F at `$12000` for it in `sys1.ld`, the same
pattern as chunks D and E. Next are slices E and F
(`$150D0`/`$19E42`/`$19A40`, `$19BAA`).

### cxh display chain (slice E, live-checked)

The sight publish pack plus
kind-2 walk (`$150D0`: pack the slot words into the
shared cells and fold the scroll long, then run the
`$264AA` walk with the record script), the row gate
plus kind-3 walk (`$19E42`: pack to the slot, check
the class pair, run the walk on the slot or clear the
three triplet heads), and the spawner planter
(`$19A40`: two passes over five pairs against ten
records, planting the first unclaimed match with a
sight scan, a spawn insert, and a class sound). The
pack writes the shared words before reading the
scroll cell, matching the ROM order exactly. The
gate-fail path clears the heads at `+0x26`, `+0x2C`,
`+0x32` (stride 6), not three contiguous words:
the differential caught the port zeroing the wrong
cells. The walk shares the proven `$264AA` core;
the model had its two branch targets swapped (small-h
default and the s7-both case), and the disassembly
arbitrated for the port on both. Vectors come from
the extended `tests/models/dchain_model.py` (kind-2
count 3 and 5, the local pin, the gate shapes, and
one plant with spawn and sound shut). `tests/phosphor`
gains `diff_150d0.rhai` (pack plus three next-path
rows over live ROM tables), `diff_19e42.rhai` (walk
plus gate shapes), and `diff_19a40.rhai` (one plant
with fixed pairs), all wired into `check-phosphor`.
The fresh-machine harness stages the live ROM bytes
the walk reads, and the differentials redirect the
level binding at `$400474` to a scratch row table so
the walk stays on controlled bits. The unlisted tail
past `$19F02` is table words read through that same
core. A live read at `$19F04` returns ascending
halfwords (`0F84`, `0F85`, and onward), so no unported
code hides there.

### cxh display chain (slice F, live-checked)

The per-frame record worker
(`$19BAA`: when the flag word is 4, optionally run the
planter, then walk the ten records ticking the
countdown, advancing the link past -1 entries with
reset and rand re-arm, and running the publish, ground,
and sight calls on mode-0 records). The gate-fail path
was already correct; the worker reuses the proven
`$19A40`, `$19E42`, `$1BB08`, `$1CC62`, `$18F46`, and
`$13A98` leaves, omitting only the `$158AC` sound call
which writes sound hardware rather than work RAM.
Vectors come from the extended
`tests/models/dchain_model.py` (countdown tick and
reset past -1 with re-arm). `tests/phosphor` gains
`diff_19baa.rhai` (tick plus reset shapes), wired into
`check-phosphor`. The chain behind `$1BAB2` is now
fully ported with the Slapstic discipline intact.

### $1BAB2 planted-call differential (live-checked)

`tests/phosphor/diff_bab2.rhai` plants the position sync
entry over a scratch slot plus scratch walk tables: a
no-motion shape (slot `$80`/`$80` quantizes to the seeded
16/16, so the call publishes plus quantizes and leaves
the `$401C28` cache zeroed) and two motion shapes (slot
4/`$A4` quantizes to 0/`$14` against re-seeded 16/16, so
the call rebuilds: const fill `$E3` x4, then mid fill
`$C0`/`$BF` x3), all wired into `check-phosphor`. The
stack sits at `$401280` for the nested `$1CABA` frame,
matching `diff_17934.rhai`. Live boot stays green
(`boot_600f` unchanged).

## Next

- Delete the stale `LAB_0001000c+4` label if it is still there.
- GUI-verify the `$1344C` `$19`-path absolute addressing through
  `$2BE14`, then draw the `$1D360` row fields and the `$1D8A8`
  `$1C`-record fields in the GUI.
- The MCP connected program reports 344 functions against this
  file's 348; find which pass differs before citing counts.
- Feed the window PCs above into the open FSM trace tool spec.
