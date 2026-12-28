# Cartridge expansion room: empty sockets and what they can hold

Source: Atari schematic packages SP-276 (Marble TTL cartridge
043026-01), SP-276A (Marble LSI cartridge 043061-01), SP-277
(System 1 main PCB), SP-298 (Road Blasters LSI Cartridge 4),
all at `arcarc.xmission.com/PDF_Arcade_Atari_Kee/`, plus the
MAME driver at `~/ws/mame/src/mame/atari/atarisy1.cpp`.
No hardware was touched: continuity testing and the
signature-part test from project-sisyphus-d5wu are still open.
No photo of a Marble cartridge showing the empty sockets
surfaced (listings are bot-walled; forum attachments are
cabinet shots), but the schematics plus MAME population data
answer the wiring question that a photo could not.

## Motherboard decode: only $00-$3Fxxxx and $80xxxx (SP-277 Sheet 5A)

The 74LS138 at 14M enables on read with A23=0 and A22=0 and
selects on C=A19, B=A17, A=A16:

| Output | Select | Window |
|---|---|---|
| ROM0 (Y0) | 000 | `$000000-$00FFFF` (BIOS) |
| ROM1 (Y1, P1-37) | 001 | `$010000-$01FFFF` |
| ROM2 (Y2, P1-38) | 010 | `$020000-$02FFFF` |
| ROM3 (Y3, P1-35) | 011 | `$030000-$03FFFF` |
| SLAP (Y4, P1-36) | 100 | `$080000-$08FFFF` (Slapstic bank) |

A18 is not a decoder input, so every window aliases at
+$40000: ROM1 also fires at $50000, ROM2 at $60000, ROM3 at
$70000. Y5-Y7 ($90000-$B0000) are unconnected. There is no
motherboard select above $3FFFF, so $50000+ can only work
with extra decode on the cartridge itself.

## Program ROM: the ROM3 window is wired and empty

SP-276 Sheet 2B (same scheme on SP-276A Sheet 2B) draws 12
program sockets: odd byte 13D-18D (MD8-15), even byte
13E-18E (MD0-7). ROM1 selects pairs 13/14, ROM2 pairs
15/16, ROM3 pairs 17/18; OP1/OP2/OP3 jumpers route MA15 vs
MA15-bar to pin 27 to split each 64KB window.

Population per MAME set:

| Set | Parts | Stuffed | Empty |
|---|---|---|---|
| marble (set 1) | 8x 16KB (623-628, 229, 630) | pairs 13-16 (`$10000-$2FFFF`) | 17D/18D/17E/18E (ROM3, `$30000-$3FFFF`) |
| marble2/3 | 4x 32KB (401/402, 403/204) | one pair per window | 8 of 12 |
| roadblst | 2x 32KB (11A/11C, 13A/13C) | ROM1/ROM2 windows | ROM3 pair plus upper-half mates |
| indytemp | 11/13 pairs plus 12/14/16 pairs | ROM1/ROM2 plus upper bank | ROM3 pair |

16KB and 32KB parts share the 28-pin footprint (pin 27 is
/PGM-or-NC on 16KB parts, A14 on 32KB parts; OP jumpers
strap it, with 128 vs 256 settings). A
[KLOV thread](https://forums.arcade-museum.com/threads/marble-madness-jumper-settings.249102/)
confirms OP1-OP3 take 128/256 per group and mis-setting
gives a ROM error.

Bottom line for the 68010: stuffing Marble's four 17/18
sockets yields the full ROM3 window, 64KB with 16KB parts
or 128KB with 32KB parts (OP3 to 256). $50000-$7FFFF is
not available on a Marble cartridge: reads there alias
ROM1/2/3 because neither the motherboard nor the Marble
cartridge decodes A18 (the Marble edge carries MA1-MA15
only). Road Blasters and Indiana Jones reach those
addresses through a different PCB, LSI Cartridge 4
(A043972-01), which carries its own decode (MA18 in,
18A custom, 17C PROM, 128/256/512 jumpers; SP-298 Sheets
12-13). Both games leave ROM3's own sockets empty.

### 64KB or 128KB: parts installed vs addresses reachable

The sentence above packs two different claims into one clause
and they come apart, so they are separated here. The port
read it as a 64KB ceiling and sized `rom3.ld` to match.

**Installed capacity is 128KB and the jumper is what does
it.** Pin 27 is /PGM-or-NC on a 16KB part and A14 on a 32KB
part. With 16KB parts and OP3 at 128, MA15 strapped to pin 27
is what SPLITS the window between the two pairs: pair 17
answers `$030000-$037FFF` and pair 18 answers
`$038000-$03FFFF`, which is the arithmetic in
`tools/cartrom.py`'s `add_rom3`. With 32KB parts and OP3 at
256, MA15 becomes a part address line and ONE pair covers the
whole 64KB window, which is exactly what marble2/3 does with
4x 32KB, one pair per window. Four 32KB parts in 17D/18D/17E/
18E are therefore 128KB of program in the sockets.

**Reachable address space on a stock Marble cartridge is
64KB.** The edge carries MA1-MA15, fifteen lines, which is 32K
words however large the parts are, and the ROM3 select is one
decoder output. Nothing on the cartridge generates a further
select to tell the second pair from the first, so with 32KB
parts in both pairs the upper 64KB is installed rather than
addressable. That is the same limit as the "$50000-$7FFFF is
not available" note above, seen from the socket side instead
of the decoder side, and the fix is the same hardware: LSI
Cartridge 4 (A043972-01) carries MA18 and its own decode,
which is how Road Blasters and Indiana Jones reach those
addresses. Alternatively our own code could drive a bank
select, which is a cartridge modification rather than a
jumper.

**The emulator has no window decode, so the harness is not
bound by either.** phosphor maps `$000000-$07FFFF` as one flat
program ROM (`machines/src/atari/system1/board.rs`), and the
17/18 sockets reach it through `MARBLE_EXT_PROGRAM_ROM` in
`marblemadness.rs`, whose four entries hardcode `size: 0x4000`
inside a region of `0x10000` and are size-checked on load. A
128KB ROM3 therefore works under the gates as soon as three
things agree: `LENGTH` in `rom3.ld`, `ROM3_SIZE` and
`CHIP_SIZE` in `tools/roms.py` together with `add_rom3`'s pair
bases, and that manifest.

**Where the second 64KB goes is not free choice.** `$040000`
aliases ROM0, the BIOS, on the real decode, so a contiguous
`$030000-$04FFFF` is an emulator-only layout that would be
wrong on a board. ROM3's own A18 alias is `$070000-$07FFFF`,
which is where the second pair answers if a cartridge decodes
MA18 at all, so a split window is the faithful shape and a
contiguous one is the convenient shape.


## Graphics ROMs: many empties, but video-hardware only

Tiles and motion objects share one pool of bit-plane ROMs
(the Sheet 3B multiplexer feeds both playfield and MOB
shifters from the same planes), banked by PROM 6A into
GCS1-GCS4 (Road Blasters has six selects, CCS1-6).

| Board | Sockets | Stuffed (set 1) | Empty |
|---|---|---|---|
| TTL planes 0-1 (Sheet 4A: 10E/9E/10D/9D/12E/11E/12D/11D) | 8 | 6 (banks 1-2) | 2 bank-2 mates |
| TTL planes 2-3 (Sheet 4B: 6B/5B/6D/5D/8B/7B/8D/7D) | 8 | 5 (bank 1 both, bank 2 plane 2) | 3 |
| TTL planes 4-5 (Sheet 5A: 2B/1B/2D/1D/4B/3B/4D/3D) | 8 | 2 (bank 1 plane 4: 145/146) | 6 |
| LSI planes 6-7 (SP-276A Sheet 5B) | 8 | 0 | 8, documented: "locations 1E, 2E, 3E, 4E, 6E, 7E, 8E, 9E are not installed" |

The pixel pipeline already supports the unstuffed planes:
Plane 5 shifters exist on the TTL board, and the LSI board
adds a plane 6/7 multiplexer and shifter. Marble's speech
section is likewise wired but unstuffed (SP-276 Sheet 3A
note: 17B/15B/14C not installed; SP-276A Sheet 2B note:
11A/11B/13A/13B/14A/14B/15B not installed), matching the
[ukVac report](http://www.ukvac.com/forum/threads/tech-atari-system-1.4589/)
that non-speech games ship those sockets empty.

The sound program ROM (Sheet 3B: three 23128 sockets on
SROM0/1/2) holds 421/422; the third socket ($4000-$7FFF in
6502 space) is wired and empty, useful to the sound CPU
only.

None of the graphics sockets can relieve the 68010
program-space budget from project-sisyphus-d5wu. Graphics
addresses are driven by the motherboard video generators
(GA lines through one-way LS244s 7A/5A into GBA1-15) and
ROM data flows only into the per-plane shifters; there is
no path back to the MD bus, and MAME maps the $900000
"Cartridge External" window as RAM. Empty tile/MOB
sockets can hold more graphics (new levels' art under the
existing GCS windows; genuinely new banks need reburning
the 6A PROM, no PCB change), not code or tables.

## Emulator caveat

MAME maps all of `$000000-$07FFFF` as ROM
(`main_map_noslapstic`), so readability or executability
probes of $30000/$50000/$60000/$70000 in an emulator
succeed regardless of physical decode. Only the ROM3
window ($30000-$3FFFF) is confirmed wired on a Marble
cartridge. Everything above it needs the hardware checks:
continuity first, then a signature part read from code on
a real board.
