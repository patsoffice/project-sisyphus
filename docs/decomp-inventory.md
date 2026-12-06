# Decomp inventory: first pass

Source: headless Ghidra 12.2 import of `atari-assets/marble_program.bin`
as raw binary, `68000:BE:32:default`, base `0x0`. Import and
auto-analysis succeed (7 s). Image base and language confirm the
recipe; what follows is read off that analyzed program.

## Anchors

| Address | Contents | Ghidra state |
|---|---|---|
| `$10000` | `JMP $100A8` (main entry) | Bytes verified `4EF9000100A8`; decode blocked |
| `$10006` | `JMP $10116` (VBLANK) | Confirmed, thunk created |
| `$1000C`, `$10012` | `JMP $1018E` (bytes verified, same target as `$10018`) | Decode blocked; units hold stray data bytes |
| `$10018` | `JMP $1018E` | Confirmed, thunk created |
| `$1001E` | `JMP $0017E`, resolving to `FUN_00004d1a` in the BIOS | Confirmed; chained handler, open question |
| `$10024` | `JMP $100D8` | Confirmed, thunk created |
| `$10080` | Checksum directory | Data, as expected |
| `$100A8` | Main entry target, `move.b` opcode | Decodes, `FUN_000100a8` created |
| `$10116` | VBLANK target, `movem.l` opcode | Decodes, function exists |

The three blocked slots resist even clear-then-decode, while their
neighbors decode fine. The script now prints the occupying unit and
raw bytes at each slot so the cause is on record. Diagnosis: the
script's `disassemble()` does not overwrite defined data, and the
analyzer left stray bytes over the three slots. The slot bytes
themselves are verified correct, so this is a project-hygiene fix
(select six bytes, press D), not a data problem.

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

## Next

- GUI fix for the three blocked slots: select six bytes at each,
  press D. Then re-run the script without `-deleteProject` so the
  project persists; the script only touches empty slots now.
- Remaining unknowns: what the `$1001E` slot chains into in the BIOS
  past `$0017E`, and confirming the `$1D242-$251DE` gap is data.
