| Sisyphus cartridge data runs.
| Copyright (C) 2026.
| SPDX-License-Identifier: GPL-2.0-or-later
|
| The parts of the cartridge that are DATA rather than code: pointer
| tables, record blobs and string tables that routines reach by
| computed base-plus-index. There is nothing to port - the bytes are
| the behaviour - and they have to sit at the address the ROM put
| them, because the code computes that address rather than following
| a symbol.
|
| tools/extents.py cuts each run out of the staged image into
| atari-assets/, which is gitignored, so no dump enters the repo.
| sys1.ld places each section below at its own absolute address.
|
| NO .align HERE, and the section flags are "a" not "ax": $1D35F is
| an ODD address and an alignment directive would push the run a byte
| up, which would silently shift every table inside it.

    .section .cartdata_1d35f,"a"
    .global _cartdata_1d35f
_cartdata_1d35f:
    .incbin "atari-assets/extent_1d35f.bin"
    .global _cartdata_1d35f_end
_cartdata_1d35f_end:

| The level data, relocated. Unlike the run above this one does NOT
| sit at its ROM address: tools/extents.py rewrote every long that
| points back into the blob as `_level_data + delta`, so the linker
| places it wherever there is room and fixes the pointers. sys1.ld
| puts it at the end of region A1.
|
| .include and not .incbin, because the file is assembler now rather
| than bytes - that is the whole point of it. It still lives under
| atari-assets/, which is gitignored, so no ROM data enters the repo.
|
| Level 6 is not in it. See tools/extents.py.
    .section .level_data,"a"
    .include "atari-assets/level_2be00.S"

| A non-reserved alias for the run's base. A leading underscore at
| file scope is reserved, so C cannot declare `_cartdata_1d35f`
| without clang-tidy objecting; board.c names this one instead.
    .global sis_cartdata_1d35f
    .set sis_cartdata_1d35f, _cartdata_1d35f
