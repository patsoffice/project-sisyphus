# Hardware-seam audits: checksum dir, Slapstic window, watchdog

Surveyed 2026-12-08. Each audit covers ported modules only:
every site in `src/` or `tools/` that touches the seam, with
the evidence watched for it. Unported ROM paths are out of
scope and noted where they bound a claim.

## Checksum directory (cpp)

The BIOS walks the directory at `$10080` in 32KB passes and
rejects the cartridge on mismatch, so every ported object
must link inside the covered region with zeroed fixup bytes.

| Site | Claim | Evidence |
|---|---|---|
| `src/crt0.S` `_cart_dir` | one entry `$10000-$2FFFE`, 32KB passes, flags 1, zero terminator | `.cartdir` section dump: `00010000 0002FFFE 00004000 00000001` plus zeros |
| `tools/checksum.py` | solves both fixup bytes per pass, refuses nonzero fixups, re-verifies with the BIOS loop | `make` log: `checksum: patched build/game.bin (131072 bytes), all passes verify`; `ruff` green |
| `sys1.ld` chunking | code chunked around fixup pairs `$17FFE`, `$1FFFE`, `$27FFE`, `$2FFFE`; overflow fails the link | link succeeds; `build/game.map` places every object in `CART $10000-$2FFFF` |
| ported C modules | no module touches the directory; placement is linker-enforced | `src/` search: no `$10080`/cartdir reference outside `crt0.S` |
| `src/main.c` pet, `sissyphus-test.bin` | the test image carries the same patched dir | `make test-image` path reuses `$(BIN)`; flat-image boot evidence stays with the inventory note |

## Slapstic window (clc)

Live reads at `$080000-$087FFF` follow the bank FSM, so no
ported module may read the window: every banked input enters
as explicit table bytes pinned from live ROM reads.

| Site | Banked input | How it enters | Evidence |
|---|---|---|---|
| `src/tile.c` decoder `$1A668` | control stream, tile data | caller-supplied bytes | `test_tile.c` green (model vectors); live `$A00006` pen words per inventory |
| `src/tile.c` painter `$16F6C` | tile/pen streams | caller-supplied bytes | `test_tile.c` green |
| `src/tile.c` uploader `$1344C` | level-6 header `+4`/`+$2A`, pen base `$2BE18` | header bytes as data | `test_tile.c` green; absolute addressing confirmed in disassembly |
| `src/display.c` builder `$26F3E`, emitter `$1A8D2` | object records, sprite scripts | work-RAM/playfield params | `test_display.c`, `test_build.c` green |
| `src/phys.c` walk/sight `$1CABA`/`$264AA` | `$24B3A`/`$24B4C`, `$1ED62`, row tables | table bases as params | host tests green; `diff_caba.rhai` green |
| `src/slots.c`, `src/respawn.c`, `src/t6g.c` | extent, award, pen tables | table bases as params | host suites green; `diff_bc88`, `diff_cd00`, `diff_t6g_leaves` green |
| whole `src/` | no window read | - | search: no `$08xxxx`/`$80000` address in C; only `main.c` watchdog pet and data masks |

The full bank-FSM proof (which bank each live read saw)
waits on the open FSM trace tool; `level_vectors.rhai`
pins the static fields that sit outside the window.

## Watchdog (188)

A missed pet resets the machine, so the audit lists every
pet site and the evidence each one fires.

| Site | Claim | Evidence |
|---|---|---|
| `src/crt0.S` `_reset` | pets `$880001` before `.data` copy | disassembly: `moveb #0,$880001` at `$100AA` |
| `src/crt0.S` `halt` | pets in a loop if `main` ever returns | disassembly at `$100F4` |
| `src/crt0.S` `_trap` | `$DEAD` marker, then fed park loop | disassembly at `$10116`; marker readable by name |
| `src/main.c` loop | pets once per paced frame | source plus `make`/`make analyze` green |
| `src/frame.c`, `src/delay.c` | pacer spins on the VBLANK tick (host threads stand in) | `make check` green under ASan+UBSan |
| test image boot | 600 frames with marker 0 and no fire | inventory live-boot note (prior session harness) |

No ported C module besides `main.c` writes `$880001` (see
the Slapstic search above); the tick producer is the
`_vblank` handler (`addq` count, set tick, ack `$8A0000`,
`RTE`, verified in disassembly at `$10100`).
