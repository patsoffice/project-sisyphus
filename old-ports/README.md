# old-ports: the transcription, kept for its citations

80 files: 28 ports (24,060 lines), 25 headers (6,990) and 30 host tests
(31,802). Between them they carried the 111 routines that used to be
substituted into the ROM3 window, and `rom3.c` carried the 111 shims
that entered them.

Nothing here builds. `src/` and `tests/` are what the Makefile, the
linters, `tools/audit.py` and `tools/coverage.py` look at, so this
directory left every gate the moment it moved, with no exclusion list
to maintain. The include paths between these files no longer resolve
and an editor will say so; that is expected and not worth fixing.

## Why it is here rather than deleted

Because the facts in it were expensive and most of them are still
true. A comment here that cites `$25AF4` as `move.b #0x9,(0x6c,A2)` is
somebody having read the instruction, and reading it again costs a
Ghidra round trip. The addresses, the offsets, the record layouts, the
notes on what a routine does and when the game enters it: all of that
was earned and none of it is invalidated by the decision to rewrite.

What was wrong with this code was never its facts. It was the SHAPE: a
transcription of object code rather than the C the object code came
from. Context structs of addresses, `pu[0x18]` where a field belongs,
`at_u16(SIS_NSLOTS_ADDR)` where a variable belongs, a `mem` base that
is a lie on the board, fixtures that stage a byte image at addresses
they chose. `docs/cleanup-intent.md` describes all of it, and sections
10 to 13 are the ones this move is the answer to.

## The rule

**Cite freely, re-verify cheaply, never carry the shape over.**

- **Cite freely.** Reading these files to find which address a routine
  works from, what a field meant, which call sites exist or what broke
  last time is exactly what they are for. Start here rather than at
  Ghidra's front door.
- **Re-verify cheaply.** A citation tells you where to look, not what
  is true. Confirm the instruction in Ghidra and the behavior in
  Phosphor before the fact enters new code. Some names here are simply
  wrong: `state_addr` was read as a game state for months when
  `$400394` is the level, zero based.
- **Never carry the shape over.** A ROUTINE IS WRITTEN FROM THE ROM,
  NOT BY EDITING THE COPY IN HERE. Copying a body and improving it
  reproduces the context struct, the byte blob and the staged fixture,
  because each of those looks locally reasonable and only the whole
  shape is wrong. Every antipattern in `cleanup-intent.md` arrived
  that way: somebody improved a transcription instead of replacing it.

That last rule is the one the others depend on. It is cheap to break
by accident and the result compiles, passes, and reads fine.

## What a routine coming back looks like

It is written in `src/` from Ghidra and the map, with the ROM's own
arity and named globals; its shim goes in `src/rom3.c`; its row goes in
the oracle table; and its test is written against variables rather than
an image. `tools/romargs.py` holds `SURPLUS_BASELINE = 0` now, so a
routine that threads a context through parameters its ROM entry does
not read fails the build rather than setting a new baseline.

The file in here is where to look when any of that is unclear. It is
not where to copy from.
