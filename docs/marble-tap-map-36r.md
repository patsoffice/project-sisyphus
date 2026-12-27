# Marble Love tap map (36r)

Surveyed 2026-12-08. Every routine-targeted MAME tap under
`reference/marble-love/oracle/mame_*.lua`, plus the scenario and
sound-tape JSONs, mapped to the covering test in this tree or to
a gap. The reference docs and vectors are the question, never
the answer: each covered claim below was verified live in
Phosphor (68010 execution on the real set) or against the
staged image disassembly. No TypeScript was read or ported;
browser fixtures and third-party CPU JSONs were not opened.

**THE COVERING TEST COLUMN NAMES SIX HOST TESTS THAT NO LONGER EXIST**:
`test_t6g.c`, `test_slots.c`, `test_tile.c`, `test_respawn.c`,
`test_display.c` and `test_build.c` went to `old-ports/tests/` with the
port they checked. A "covered" in a row resting on one of those is a
claim about a test nobody can run, which is the shape of coverage that
reports green and proves nothing, so read the column as a 2026-12-08
survey rather than as today's coverage. The 28 tests in `tests/` are
what `make check` builds. Checked 2026-12-27.

Also gone: `reference/marble-love` was a pinned submodule and is not
vendored any more, so the tap paths this file maps FROM cannot be
listed either. The mapping is kept as the record of what was asked and
answered; see the README's "Relationship to marble-love".

## Routine taps

| Tap | Target | Covering test | Status |
|---|---|---|---|
| `1bc88_collision_tap` | `$1BE22` branch context, slot snapshots | `diff_bc88.rhai`, `test_t6g.c` | covered |
| `1caba_capture`, `1caba_trace`, `1caba_writes_trace`, `1caba_attract_count` | `$1CABA` in/out, `$401C28` struct | `diff_caba.rhai`, host walk tests | covered |
| `struct_1c28_tap` | `$401C28` writers | `diff_caba.rhai` | covered (same struct) |
| `160f6_entry_tap` | `$160F6` entry state | `test_slots.c` (support scan) | covered host-side; no planted diff (gap G3) |
| `261bc_tap` | `$261BC` clamp | `test_slots.c` (rescale) | covered |
| `690_trace` | `$400690` writers | publish ports; writer PC `$1BACA` verified live | covered (see note) |
| `0700_ctrl_dump`, `0700_first_body_tap` | `$7F0FB` decoder stream | `test_tile.c` (model vectors) | covered (live bytes read 0) |
| `slapstic_tap` | `$080000` window, bank FSM | `level_vectors.rhai` (static fields) | partial (see clc) |
| `level_header_tap`, `level_descriptor_tap` | `$2BE00`, headers | `level_vectors.rhai` | covered |
| `tilemap_internal_tap`, `decoder_stream_tap` | tile decode | `test_tile.c` | covered |
| `1801_busy_tap`, `1820_value_tap`, `1820_port_fields`, `ym2151_*` x3, `pokey_write_tap`, `sound_zp_dump`, `sound_audioram_dump`, `sound_dump`, `keyon_stack_tap`, `music_init_trace`, `sound_reset_tap`, `sound_reset_release_tap`, `sound_tap_minimal`, `sound_window_trace`, `sound_cmd_debug`, `sound_cmd_debug2`, `sound_cmd_inject_scan`, `sound_cmd_tap_play`, `sound_cmd_tap_wide`, `sound_dump`, `sound_pc_cycles` | sound CPU internals | none (sound CPU not ported) | boundary by design |
| `sound_cmd_capture`, `sound_cmd_tap` | `$FE0001` command stream | `s2n_*.rhai` sound log | covered (order verified, see below) |
| `cluster_0640_writers`, `cluster_0706_trace`, `cluster_1d73_trace` | TS-drift writer hunts | writer PCs verified live | informational, no test needed |
| `a20_full_tap` | `$400A20` table writes | none (`$18CD2`/`$158CC` unported) | gap G4 |
| `slot_array_writes`, `slot_call_order_tap`, `slot_table_trace`, `obj0_matrix_tap`, `obj38_trace`, `p2_slot0_tap` | slot records | `test_slots.c`, `test_respawn.c`, `test_t6g.c` | covered |
| `sprite_writes_tap`, `spriteproj_return_tap`, `playable_route_sprite_writes_tap`, `playable_obj0_shape_tap`, `playable_surface_tap` | display output | `test_display.c`, `test_build.c`, `sight_1800f.rhai`, `s2n_*.rhai` | covered |
| `state_dump`, `state_multidump`, `main_active_check`, `irq4_tap`, `eventflag_0006_tap`, `live_down_probe`, `demo_input_tap`, `residual_writes`, `dumper`, `gameplay_scenarios`, `body_cycles`, `slot_table_trace`, `speed_trace`, `z_long_tap`, `zp01_tap` | attract/gameplay state | `sight_1800f.rhai`, `s2n_*.rhai` | covered for attract; gameplay gap G1 |

## Live verifications (Phosphor, real set)

- Sound order: the attract `$FE0000` log (0, 97+1 pair, 8,
  ten 7s, 69, 7, 52, 7, 52, 7, 52 x3, 7, 52, all through
  `$4C8A`) matches `sound-cmd-tape-attract.json` entry for
  entry. Same ROM script; only boot timing differs.
- POS_X writers: all 455 attract writes to `$400690` come
  from `$1BACA` (inside `$1BAB2`); the `$1BB08` variant never
  fires in attract. Its live coverage waits on gameplay (G1)
  or a planted call (tnb slice A).
- `$7F0FB` reads 0 live; the decoder takes explicit streams
  in `test_tile.c`.

## Scenarios and sound tapes

- `attract_mode.json` (1800f, no inputs) matches
  `s2n_attract.rhai` exactly (same budget, same signature).
- `level1_no_input.json` (coin 60, start 180) and
  `level1_basic_movement.json` match the *shape* of
  `s2n_coined.rhai` / `s2n_movement.rhai`, but our runs never
  reach level 1: the marble never rolls from our inputs and
  `d4` stays 0. Same for every `gameplay/*`, `playable/*`,
  and `input/*` trace: gap G1.
- The three `sound-cmd-tape-*.json` tapes match the s2n
  command vocabulary through `$4C8A`; the s2n logs pin the
  Phosphor-side order. Covered; no vendoring (tapes stay in
  the submodule, only the verified order ships as pins).

## Gaps (drafted issue bodies in the lane report)

- G1: reach level 1 in Phosphor (gameplay entry).
- G2: `diff_bab2.rhai` planted-call differential for `$1BAB2`.
- G3: `diff_160f6.rhai` planted-call differential for `$160F6`.
- G4: port `$158CC` walker plus `$18CD2` scatter.
