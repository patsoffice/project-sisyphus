# Decomp inventory: first pass

Source: headless Ghidra 12.2 import of `atari-assets/marble_program.bin`
as raw binary, `68000:BE:32:default`, base `0x0`. Import and
auto-analysis succeed (7 s). Image base and language confirm the
recipe; what follows is read off that analyzed program.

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
there, which marks it as the prime data suspect (level blobs live
somewhere, and marble-love's level-header doc says what they look
like). The cluster from `$251DE` on sits in the second cart half.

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

## Next

- Delete the stale `LAB_0001000c+4` label if it is still there.
- Remaining unknowns: what the `$1001E` slot chains into in the BIOS
  past `$0017E`, and confirming the `$1D242-$251DE` gap is data.
