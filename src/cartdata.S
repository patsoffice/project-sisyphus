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
