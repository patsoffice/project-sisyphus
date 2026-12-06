# Ghidra MCP evaluation (vzk): stay put

Date: 2026-12-06. Verdict: keep the current LaurieWired-style
read-mostly Ghidra MCP plus Phosphor; do not install
`bethington/ghidra-mcp` yet. Revisit when the write-back
campaign starts or an isolated-emulation check is needed.

## Current surface (observed in session)

Decompile, disassemble, program info, function/data/string
listings, xrefs both directions, call-graph level, memory read,
plus narrow writes: rename function/data/variable, set
prototype, set decompiler and disassembly comments. No batch
rename, no structure definitions, no P-code, no emulation, no
live debugger. This plus Phosphor live reads closed every
analysis issue so far (mbz, q91).

## Candidate surface (verified from the repo page and releases)

`bethington/ghidra-mcp` ships 200+ tools depending on release
(193 at 4.2.0, 209 at 7.0.0, up to 272 at 6.0.0; the 219 figure
matches older release notes). Beyond the current surface it
adds batch rename and retype, structure creation, P-code
data-flow views, P-code emulation, and a TraceRmi live
debugger, with GUI and headless servers, lazy tool loading,
and Docker deployment.

## Compatibility (verified)

- Ghidra: latest builds target 12.2 exactly, which matches the
  nix-provided `ghidra-12.2` in this checkout. The extension
  only loads in the exact version it was built for.
- Java: the candidate needs Java 25. No `java` is on the
  sandbox PATH, so the trial session must confirm the version
  inside the dev shell first.
- `uv`: present at `~/.local` per-user bin.
- Install: release zip through File, Install Extensions, or
  `python -m tools.setup deploy` against the Ghidra path,
  plus the bridge wheel through `uv tool install`.
  Either route writes outside the repo (Ghidra user profile
  or user config) and adds a second MCP server entry, so it
  needs an explicit go-ahead, not a drive-by install.

## Why stay put

Nothing on the ready queue needs the extra surface. The port
phase (yce, y2u) consumes the notes already verified; the
write-back campaign the issue names (labeling functions,
defining gap tables as structures) has not started, and no
open question needs isolated emulation. Adding 200+ tools now
buys context weight without a consumer.

## Trial recipe (when triggered)

1. Confirm Java 25 in the dev shell (`nix develop`, then
   `java -version`).
2. Download the release matching Ghidra 12.2 and install the
   extension zip; keep the current server on 8080, put the new
   bridge on 8089.
3. Trial in a fresh session: batch-rename one function family,
   define one gap table (`$1D8A8` records) as a structure, run
   one P-code emulation check, then record which of the three
   earned its context weight.
