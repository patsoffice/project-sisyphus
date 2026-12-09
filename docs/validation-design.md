# Golden-file validation design

Goal: every correctness claim re-runnable by make. Three
legs: host unit tests (landed, unchanged), a differential
oracle that treats Marble Love as a golden file (new), and
Phosphor RHAI tests (new). Marble Love votes agree or
disagree; it never supplies implementation, and no
TypeScript ships in this repo.

Date: 2026-12-06. Status: design; the 1C014 pilot below
already ran once ad hoc (200 shared inputs, 197 valid,
3 trap-class) and its two findings are folded in.

## 1. Rules of engagement

- The decompile text plus Phosphor behavior adjudicate every
  disagreement. A C-vs-TS mismatch is evidence, never a
  verdict: the Python model is a second transcription of the
  same disassembly, and the ROM (via Ghidra text or Phosphor
  execution) breaks ties. TS bugs stay TS bugs; C bugs get a
  regression test. Reference outputs may prompt a ROM check,
  but reference code and comments are never read for
  implementation guidance, and any C change prompted by a
  mismatch cites its ROM evidence in the inventory note.
- Trap-class inputs (ROM would trap) are out of domain. They
  are excluded from comparison by a checked-in skip list, and
  the C port preserves the trap rather than guarding it into
  silent divergence. Each class gets an inventory note.
- Repeatability means: pinned inputs, byte-exact comparison,
  no network, no eyeballed output. Anything needing node, the
  network, or a human stays a documented manual procedure
  outside the checked-in path.
- The derivation flow runs one way. Ghidra disassembly is
  ground truth; the decompile is read against it and trusted
  only where the disassembly agrees. The Python model under
  `tests/models/` is a second transcription of the
  disassembly plus live Phosphor reads, written by the same
  author, and it prints the
  vectors as C checks. The C port implements the same
  behavior, and the host unit tests pin it to the model
  vectors. The RHAI differentials close the loop by
  executing the ROM itself (poke a fixture, `set_reg`
  pc/a7, `run_until` a trap return, assert registers and
  memory) against the same expectations. A disagreement at
  any step means one transcription is wrong; the ROM, read
  through Ghidra text or Phosphor execution, breaks the
  tie. Nothing flows backward: expected values never move
  from C to model or from C to script. When legs disagree,
  ROM execution outranks the oracle, which outranks
  re-transcription.

## 2. Leg 1: host unit tests (no change)

`make check` stays the first gate: C sources plus table
vectors from the Python cross-models in `tests/models/`. This
leg pins the port against a line-by-line second transcription
of the disassembly. It catches transcription slips, not shared
misreadings, which is what the other two legs are for.

## 3. Leg 2: differential oracle (Marble Love as golden file)

### 3.1 What gets checked in

- `tests/oracle/inputs_1c014.bin`: 200 records of 214 bytes
  (208 slot bytes plus 2 gamemode bytes). Suites A (fully
  random), B (idle flag at +`$58`), C (mode 4 plus nonzero
  velocity), D (edge matrix words), 50 cases each, from an
  LCG seeded `0x1C014` (multiplier 1103515245, increment
  12345, output bits 16..31 scaled to a byte). The suite
  spec in this section is the source of truth; anyone can
  rebuild the inputs from it in any language.
- `tests/oracle/vectors_1c014.bin`: 200 records of 73 bytes
  (mat 48, slots 24, CA counter) produced by the oracle.
- `tests/oracle/skip_1c014.txt`: trap-input record indices
  with one-line reasons (currently 163, 170, 194: normalize
  divisor zero; see 3.4).
- `tests/oracle/dump_c.c`: the C replayer. Full-address-space
  image (ROM blob at 0, slot at workRam offset `0x1200`,
  gamemode at `0x394`), runs `sis_orient`, dumps 73 bytes.
- `make check-oracle`: rebuild the C outputs from the pinned
  inputs, drop skipped records, byte-diff against golden.
  No node, no network, no submodule needed at test time.
  The replayer installs a SIGFPE landing pad so trap-input
  records log and emit a canary instead of aborting the
  sweep; the port itself stays trap-faithful and those
  records are never compared.

### 3.2 What stays out (manual regeneration)

`node_modules`, the TS dump driver, and the ROM staging live
outside the repo or in ignored dirs. Regeneration, only
needed when inputs or the oracle change:

1. Initialize the submodule (`git submodule update --init
   reference/marble-love`); the steps below fail on an empty
   checkout.
2. `npm install` in `reference/marble-love` (deps land in
   its ignored `node_modules`; needs network).
3. Stage a ROM copy at `/tmp/mlrun/ghidra_project/
   marble_program.bin` (the 1C014 runner hardcodes that
   relative path; do not copy it into `reference/`).
4. Run the TS dump driver over the suite spec in 3.1 and
   write `vectors_1c014.bin`. The driver is a documented
   throwaway: replicate the four suites, feed each record
   to the oracle, dump the 73 bytes.

### 3.3 Adjudication protocol

1. Minimize the failing record (suite, case, region).
2. Run the Python model on the exact bytes with full-ROM
   backing at true offsets.
3. Majority of ROM behavior (Phosphor or decompile text)
   wins, and the fix cites that ROM evidence. Concrete
   precedent: the pilot's case 0 showed model == C but !=
   TS; the decompile's `ps += 4` showed triplets use
   non-overlapping pairs, so the C port and the model were
   fixed (overlapping `dd[j], dd[j+1]` became pairs) and
   the next sweep matched on 52 further cases.
4. Fixes land with a regression test in `tests/`; the
   golden files only change when the oracle (not our C)
   changes, and then with a stated reason.

### 3.4 Known trap classes (excluded, never guarded)

- Normalize divisor zero: `(len >> 14) & 0xFFFF == 0`
  reaches `0x2000000 / 0`. On the 68010 that is a DIVU
  zero-divide trap; on the host it is SIGFPE. Seen on
  near-zero vectors with a CA match (Suite D edges).
- Ade index outside the blob: would be a bus error or
  garbage; none observed in 200 cases (all indices fell
  in `[0, 38]`).
- Odd-address word reads: address error on hardware; none
  observed (all table bases are even and every index is
  integral, and no mode-8 indirect appeared in the sweep).
- A new class means a new skip entry plus an inventory
  note, never a silent guard in `src/`.

## 4. Leg 3: Phosphor RHAI tests

`phosphor-script run <script.rhai> --machine <name> <roms>`
drives a booted machine headless. Rhai fits because it is
deterministic by construction (pure Rust, sandboxed, no
ambient time or RNG, operation limits), scripts print to
stdout and exit non-zero on `throw`, and the API covers the
whole live-check surface: `run_frames`, `poke`/`read`,
`pc`/`regs`, `disasm`, inputs by stable name, `screenshot`,
watchpoints, event trace, hang detection, save/load state.
One script can open several machines, so A/B comparison
lives in-repo when needed.

### 4.1 Test layout

- `tests/phosphor/*.rhai`, one per behavior: boot the flat
  image, run a fixed frame count, assert on memory and PC,
  `throw` on mismatch, print one summary line.
- First scripts port the existing live checks: 600-frame
  boot (PC advance, frame count), slot triplets at the
  sight cursor, parity word, player status.
- `make check-phosphor` runs every script and fails if any
  exits non-zero. Assertions read memory and registers,
  never screenshots; screenshots are artifacts only.

### 4.2 Determinism rules

Pinned ROMs, fixed frame counts, explicit input timelines
as frame counts, `.phmi` movies via `load_movie` wherever
timing is tight, and warmup overshoots past self-test
instead of boundary-sitting (a coin during self-test is
silently discarded, which reads exactly like a broken
machine). Marblemadness uses `input_relative` for the
trackball; `input_axis` is ignored by trackball games.

### 4.3 Boot stanza (spiked under mlm)

The flat test image is not a ROM set. The spike ruled out
the alternatives with evidence: a poke loop cannot source
the bytes (no file-read API, and 557k single-byte pokes),
the script runner has no `--bare` (only the MCP server
does), and `open()` enforces manifest CRCs with no lenient
flag, so a fixture ROM dir carrying our cartridge is
rejected at boot. The sibling API already has
`load_skip_checksums` "for modified/hacked ROMs or
development builds"; the ask is to expose it (flag or
binding), optionally plus `--bare` and a bulk load.
`tests/phosphor/boot_600f.rhai` is the shared header every
script reuses: open, run a fixed frame budget, assert on
PC, `throw` on mismatch. Proven green against the real ROM
set; our-build coverage starts when the upstream
affordance lands. Faults have no direct script accessor
(the full binding list was surveyed), so assertions use
watchpoints, hang detection, and PC checks until one
exists.

### 4.4 Dependency story

`phosphor-script` is built from the sibling
`phosphor-emulator` checkout (its own repo and flake), so
no emulator packages enter this flake; the existing rule
stands. The Makefile takes `PHOSPHOR_SCRIPT ?= <path>`
with a documented prerequisite, and a flake input is a
later option only if the binary proves stable.
Decision (v5q, 2026-12-06): path variable. `make
check-phosphor` takes `PHOSPHOR_SCRIPT ?=
phosphor-script` and a user-supplied `MAME_ROMS` with no
baked-in default, both overridable and documented in the
README. No network at test time; no
flake input while a local build serves. Revisit if CI
needs a pinned binary. Nothing
about the RHAI tests may require network at run time.

## 5. Work breakdown

Tracked under the validation epic; mapping:

- 3.1 (freeze goldens, replayer, target): oracle freeze.
- 3.3 (adjudication backlog): the case-53-onward gaps from
  the pilot sweep stay open until the frozen harness can
  judge each fix.
- 3.4 (trap classes): inventory notes per class.
- 4.3 is spiked (stanza checked in, upstream ask scoped);
  4.1 (first suite plus `check-phosphor`) builds on it.
- 4.4 (dependency story): decided while building the
  first suite.

Deliberately deferred: extending the oracle to 259B4
integrated setup. Their runner stubs six of seven callees,
so it only checks zeroing, which `test_setup.c` already
covers through the real pipeline; revisit once per-function
oracles exist for the callees.

## 6. Open questions

- Poke-loop versus bulk load for the flat image in the
  boot stanza, and fault observability from scripts.
- `PHOSPHOR_SCRIPT` path versus flake input, decided by
  how stable the sibling binary proves.
- Whether goldens should version alongside the oracle pin
  (bump note in the commit when the pin moves).
- Negative-index table reads stay comparable only while
  both sides read the same backing bytes; the replayer
  guarantees this with a full-address-space image, and
  any new table must follow the same layout.
