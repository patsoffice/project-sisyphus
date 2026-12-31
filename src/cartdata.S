| Sisyphus cartridge data runs.
| Copyright (C) 2026.
| SPDX-License-Identifier: GPL-2.0-or-later
|
| The parts of the cartridge that are DATA rather than code: pointer
| tables, record blobs and string tables that routines reach by
| computed base-plus-index. Those bytes have to sit at the address the
| ROM put them, because the code computes that address rather than
| following a symbol.
|
| WHICH BYTES THOSE ARE IS DERIVED. tools/extents.py subtracts from the
| extent every cell a C array already holds and no src/ line still
| reads, cuts what is left into atari-assets/ as one file per surviving
| run, and writes the sections below. Carrying one more table shrinks
| the extent with no edit here. atari-assets/ is gitignored, so no dump
| enters the repo.
|
| A RUN KEEPS ITS ABSOLUTE ADDRESS, which is why cutting holes in the
| extent moves nothing: sys1.ld places each section at its own address,
| so every table our code still reaches by SIS_*_ADDR is exactly where
| it was, and a hole is simply bytes the image no longer carries. The
| generated file carries no .align and flags its sections "a" rather
| than "ax" -- a run can begin on an ODD address, $1D35F being the
| first, and an alignment directive would push it a byte up and
| silently shift every table inside it.

    .include "atari-assets/extents.S"
