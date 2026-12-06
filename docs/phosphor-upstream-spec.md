# Upstream spec: script-runner support for dev cartridges

Status: proposal to phosphor-emulator, not yet implemented.
Date: 2026-12-06. Motivating use case: Sisyphus boots its
own cartridge build under `phosphor-script` and asserts
on it in checked-in RHAI tests.

## What we proved (spike mlm)

- A poke loop cannot load our image: the script API has no
  file read, so 544KB of bytes have no way in.
- A fixture ROM dir (real board ROMs plus our cartridge
  chips split even/odd) is rejected at boot: `open()`
  enforces manifest CRCs with no lenient path.
- `phosphor-script run` has no `--bare`, and no
  `exceptions` binding exists (full binding list surveyed);
  fault assertions must use watchpoints and PC checks.
- The stanza itself is proven: `tests/phosphor/boot_600f.rhai`
  boots real ROMs, runs 600 frames, asserts PC movement,
  exits 0; `throw` exits 1.

## Change 1: lenient ROM open

Thread the existing `load_skip_checksums` ("for
modified/hacked ROMs or development builds") out to the
script runner:

- `machines/src/rom_loader.rs`: add a `lenient` flag to
  `RomSet` (constructor or setter; default off). Honor it
  in `load_inner` next to the blank-set exemption, so
  `load()` and `load_erased()` skip CRC checks on a
  lenient set while sizes are still enforced.
- Harness: add a lenient open mirroring
  `DebugSession::open` (and the `_set` variant), so the
  strict path is untouched.
- Script: a `--no-verify` flag on `run` covering the
  pre-bound machine, plus an `open_lenient()` binding for
  in-script opens (or one run-wide mode covering both;
  either is acceptable as long as both open sites can be
  lenient).
- No changes to cartridges, traits, manifests, or default
  verification. Strict stays default everywhere.
- Tests: a `rom_loader` unit test loading modified bytes
  through a lenient set (synthesized via `from_slices`,
  no ROMs needed), plus a script-level boot of a modified
  fixture dir if the crate's test harness allows it.
- Acceptance: the Sisyphus fixture dir (real marble
  files, replaced 136033.623/624, 625/626, 627/628,
  229/630) boots under `phosphor-script run` and the
  pre-existing strict behavior is unchanged.

## Change 2: `exceptions` script binding

- `tools/script/src/rhai_api.rs`: bind the debugger
  engine's existing `exceptions` accessor
  (`engine.rs`, same surface as the MCP tool: per-CPU
  filter, interrupts opt-in, count cap). Return an array
  of maps in the `hits()`/`events()` style: `frame`,
  `cpu`, `kind` (`"fault"`, `"trap"`, `"halt"`,
  `"interrupt"`), and the rendered line the engine
  already formats.
- Tests: per the script crate's `test_support`
  conventions; at minimum an empty-on-clean-boot case
  and a field-mapping case.
- Acceptance: `m.exceptions(-1, false, 32)` in a script
  returns `[]` after the 600-frame boot, and a non-empty
  array after forcing a fault.

## Explicitly out of scope

- `--bare` for the script runner, bulk-load or file-read
  bindings, poke-loop scaling: all moot once the fixture
  dir boots.
- Any change to verification defaults or the MCP server.
- Sisyphus-side wiring (`check-phosphor`, fixture
  staging): tracked in our repo under the validation
  epic, not here.
