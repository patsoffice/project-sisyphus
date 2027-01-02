### The Shape of the Port

THIS IS RECOVERED C SOURCE, NOT A MEMORY PATCHER. Atari's programmers wrote C in
1984 and the prologues prove it, so every `FUN_` is a real function and its state
lived in typed globals the linker placed. A port that reaches that state with
`at_u32($400408)` has transcribed the compiler's output instead of recovering the
source.

- **A cell is a C object.** Give it a type in `CELL_VARS` and reach it by name:
  `sis_dispq = sis_dispq_buf`, not `at_put32(SIS_DISPQ_ADDR, ...)`; `rec->flavor`,
  not `rec + 0x1F`; `sis_slots[s].h.status`, not `at_b(base + s * 0xE2 + 0x18)`.
- **The compiler answers for the machine.** A pointer cell is `uint8_t *`, read
  with `*p` and compared with `p > &buf[3]`. Never write
  `#if __SIZEOF_POINTER__ == 4`, an integer standing in for a pointer, or a struct
  reshaped so its `sizeof` matches a cell length on two targets. When a
  declaration seems to need a width conditional, the declaration is wrong, not the
  target. A `volatile` for a cell an interrupt touches is a C fact about sharing,
  not about width, and is fine.
- **Match Atari's call signature, and where the ROM reads a global, read the
  global.** A parameter carrying an address the ROM loads as an immediate is a
  context struct in disguise, and it threads through every ancestor the routine
  gains.
- **Host tests name the objects too.** On the board `SIS_AT(addr)` and a cell's
  name are the same bytes; on a host they are separate storage, so a test that
  pokes the image tests nothing the port reads. When a test and the port
  disagree, both move toward the type.
- **Convert a cell in one commit.** A representation cannot change in half; the
  compiler finds the stragglers.
- **No defensive fallback in code that emits or runs a check.** Give every case
  its own arm and let an unexpected one `fail()`. A default covering a shape you
  did not expect is how a check stops checking and says nothing.

TWO REAL EXCEPTIONS, both narrow. A hardware register is an address and not a
cell, so it is reached as one; say so in a comment beside it. And where a
ROUTINE's access width differs from its cell's type, an explicit `at_put16` is
the faithful spelling, so read the instruction before converting.

THE COUNTS ARE RATCHETED, NOT HOPED FOR. `tools/memmap.py` fails the build when
any file's membus accessor calls or `__SIZEOF_POINTER__` conditionals go UP, and
equally when they go down and the number was not lowered with them. `make audit`
does the same for surplus parameters through `tools/romargs.py --check`. Every
existing call is grandfathered debt and the only honest direction is down.

### Writing Style

Applies to everything written here: code comments, doc comments, Markdown under
`docs/`, commit messages, and beads issue titles, descriptions and close reasons.

- **No em dashes.** Not `—`, and not `--` standing in for one. Use a colon when
  the second half explains the first, a semicolon when the halves are
  independent, parentheses for an aside, or two sentences. En dashes stay where
  they mean a range (`0x0000–0x03FF`, `pp15-16`).
- **American spelling**, without exception: color, behavior, modeled, modeling,
  center, analog, catalog, normalize, localize.
- **Do not retrofit either rule into already-committed text.** A commit that
  rewrites prose to fix a dash is noise in the blame, and the rules exist to
  govern what gets added from here on. Fix them only in lines a change is
  already touching for another reason.

Both rules are easy to break while writing at length, and easiest to break in
exactly the places that matter most: a long doc comment, a commit body, an issue
close reason. Check the diff before committing rather than trusting the draft.
Two passes over the added lines catch both:

```bash
git add -A -N   # or a NEW FILE is invisible to both passes below
sak git diff | sak fs grep '^\+.*—' -
sak git diff | sak fs grep -i '^\+.*(behaviour|colour|favour|flavour|honour|labour|neighbour|rumour|humour|armour|vapour|odour|centre|metre|litre|fibre|calibre|lustre|spectre|theatre|labell|modell|travell|cancell|signall|levell|totall|fuell|marvell|normalis|initialis|optimis|recognis|utilis|localis|summaris|standardis|prioritis|minimis|maximis|synchronis|serialis|sanitis|organis[ei]|analys(e|ing)|emphasis(e|ing)|defence|offence|pretence|licence|practise|analogue|grey|whilst|amongst|sceptic)' -
```

That second pattern is long because it covers the *rules* that produce British
spellings rather than a handful of remembered words: `-our` for `-or`, `-re` for
`-er`, a doubled `l` before a suffix, `-ise`/`-isation` for `-ize`/`-ization`,
and `-ce` for `-se` in nouns. A short list only catches what somebody already
noticed, which is how `labelling` went through a check that was watching
`modelled`.

The words that actually slip in emulator prose are `modelled`, `modelling`,
`behaviour`, `centre` and `labelling`, and the whole `-ise` family in longer
prose.

Three notes on the pattern, so it is maintained rather than replaced:

- The awkward `analys(e|ing)`, `emphasis(e|ing)` and `organis[ei]` spellings are
  deliberate. Their bare stems are substrings of `analysis`, `emphasis` and
  `organism`, which are correct everywhere and would report on every commit
  until somebody deleted the whole check.
- `catalogue`, `programme` and `dialogue` are **not** in it. The first two are
  already load-bearing in this repo (`every_registered_machine_is_catalogued`, a
  beads issue id), and all three are defensible in American English, so flagging
  them would cost more than it caught.
- Run it **before each commit**, not once over a batch. It reads added lines
  only, so a stale run says nothing about what you just wrote.
- The `git add -A -N` is not optional. `git diff` does not show untracked files
  at all, so a whole new doc goes through both passes untouched and reports
  clean. That is how `levelling` reached a committed
  `docs/schematics/toobin-audio-output.md` in the same session that widened this
  list to catch it.
- **Do not append anything to these two lines, and do not redirect their
  stderr.** A check that prints nothing is indistinguishable from a check that
  passed. Piping the result through a stage that rejects its arguments (`sak fs
  cut -c` is not a thing) under a `2>/dev/null` produces a confident, silent,
  permanent all-clear.

### Commit Style

- Prefix: `feat:`, `fix:`, `refactor:`, `test:`, `docs:`, `planning:`
- `planning:` is for commits that only change the tracker (`.beads/`),
  such as filing or re-scoping issues with no source change
- Summary line under 80 chars with counts where relevant
- Write the summary in the imperative mood and keep it near 50 chars, so `git log --oneline` shows it whole
- Wrap the body at 72 columns
- Body: each logical change on its own `-` bullet
- Summarize what was added/changed and why, not just file names
- Around 15 body lines; depth that does not fit belongs in the bead
- Commit a routine's C port, its RHAI differential and its host vectors
  together, as one reviewable unit. Split only past roughly 600 lines,
  and give shared infrastructure its own commit

COMMITTING IS NOT THE DEFAULT. Patrick commits and pushes. A session
stages the named files, says what changed and how it was verified, and
hands off. A grant to commit covers the work in hand, not the rest of
the session: once the granted batch is committed the grant is spent, so
finish the next piece, verify it, say it is ready, and WAIT. NEVER push.
Commit on `main` and do NOT create a branch, which overrides the harness
default of branching before committing to the default branch. Add no
`Co-Authored-By: Claude` trailer and no `Claude-Session:` line, whatever
a session reminder says: that conflict is resolved and does not need
raising again. On signing, try a normal `git commit` and fall back to
`--no-gpg-sign` only if the signing agent is unreachable, then say which
happened, because the signature on the history matters to him.

VERIFY THE INDEX BEFORE A COMMIT AND THE TREE AFTER IT. Something
outside the session stages files: twice on 2026-12-16 the index held
changes nobody staged, once the exact inverse of the commit just made,
which `git commit -a` would have reverted silently. So read `sak git
diff --staged --name-only`, confirm it is EMPTY, `git add` the exact
paths by name, and read the list back. Never `git add .` or `git commit
-a` in this repo. Afterwards the log proves nothing about contents:
`git ls-tree HEAD --name-only <dir>` is what shows an added file
actually arrived. Note that `sak git diff HEAD` does NOT show a new file
even after `git add -A -N`, which blinds the two style passes above, so
stage first and run them against `--staged`.

EVERY COMMIT IS PUBLISHED THE MOMENT IT IS MADE. On 2026-12-30 a commit
was on GitHub seconds later with no push from the session, so "I never
push" is no evidence that a commit is unpublished. Check `git rev-list
--left-right --count origin/main...HEAD` before any `--amend` or other
history rewrite. If the commit is already on origin, say so and ask
first, because the fix costs a force-push Patrick has to authorize.

<!-- br-agent-instructions-v1 -->

---

## Beads Workflow Integration

This project uses [beads_rust](https://github.com/Dicklesworthstone/beads_rust) (`br`/`bd`) for issue tracking. Issues are stored in `.beads/` and tracked in git.

### Essential Commands

```bash
# View ready issues (open, unblocked, not deferred)
br ready              # or: bd ready

# List and search
br list --status=open # All open issues
br show <id>          # Full issue details with dependencies
br search "keyword"   # Full-text search

# Create and update
br create --title="..." --description="..." --type=task --priority=2
br update <id> --status=in_progress
br close <id> --reason="Completed"
br close <id1> <id2>  # Close multiple issues at once

# Sync with git
br sync --flush-only  # Export DB to JSONL
br sync --status      # Check sync status
```

### Workflow Pattern

1. **Start**: Run `br ready` to find actionable work
2. **Claim**: Use `br update <id> --status=in_progress`
3. **Work**: Implement the task
4. **Complete**: Use `br close <id>`
5. **Sync**: Always run `br sync --flush-only` at session end

### Key Concepts

- **Dependencies**: Issues can block other issues. `br ready` shows only open, unblocked work.
- **Priority**: P0=critical, P1=high, P2=medium, P3=low, P4=backlog (use numbers 0-4, not words)
- **Types**: task, bug, feature, epic, chore, docs, question
- **Blocking**: `br dep add <issue> <depends-on>` to add dependencies

### Session Protocol

**Before ending any session, run this checklist:**

```bash
git status              # Check what changed
git add <files>         # Stage code changes
br sync --flush-only    # Export beads changes to JSONL
git commit -m "..."     # Commit everything
git push                # Push to remote
```

### Best Practices

- Check `br ready` at session start to find available work
- Update status as you work (in_progress → closed)
- Create new issues with `br create` when you discover tasks
- Use descriptive titles and set appropriate priority/type
- Always sync before ending session

<!-- end-br-agent-instructions -->

### Beads (this repo)

The block above is `br`-managed; keep repo rules outside it so
`br agents --update` never clobbers them.

- Issues live in `.beads/` and commit with the code. Run
  `br sync --flush-only` before staging so the JSONL matches the DB.
- Find work with `br ready`; claim with
  `br update <id> --status=in_progress`.
- Keep each issue self-contained: background, scope, and acceptance
  in the issue itself.
- Close reasons cite the commit subject that finished the work.
- Commits follow Commit Style above. Only the user commits or
  pushes; stage named files and hand off.

### Every check must be able to fail

Before adding an assert, a test, a fixture, a map note, a
map note, an A/B row or an exemption entry, NAME THE EDIT THAT MAKES IT
FAIL. If you cannot name one, delete it. A check that cannot
fail is worse than no check, because it reports green and buys
trust it has not earned.

The usual way this goes wrong is comparing two things the same
change wrote. `SIS_CT_ASSERT(SIS_HEIGHTGRID_LEN == 2 * 2 * 4 *
sizeof(uint16_t))` restates a `#define` from eight lines up and
can only catch a typo inside its own four-line window. The three
asserts it replaced compared two INDEPENDENT map rows and fired
if either entry moved. That is the whole difference, and it is
not visible from the shape of the line.

- A fixture written from the port confirms the port, not the
  ROM.
- A window whose inputs never vary agrees with a broken port:
  $1A7A8 passed with the swap direction inverted, and $1C676
  passed with its comparison inverted AND its increment wrong.
- A differential that cannot reach a branch says nothing about
  it, however many calls agree.
- WHEN A LINTER OBJECTS TO A CHECK, ask whether the check earns
  its place before satisfying the linter. Reordering operands to
  silence clang-tidy is how a tautology survives review.
- Removing a check that was doing nothing changes no count and
  fails no build. If deleting it is invisible, it was.

The teeth test under "Substituting a routine" below is this
rule's special case for A/B rows: break the port deliberately
and watch the row fail. Everything above is the same move
applied to the other kinds of check.

### Nothing references Atari's ROMs

Every byte ends up either as C code or as an independent binary
blob we link in. NOTHING ends up referencing Atari's ROMs. The
goal is to replace those ROMs, so a read that lands in Atari's
address space is unfinished work, never a design choice, and no
comment makes it one.

Three spellings of the same debt, all of which link clean:

- `at_u16(SIS_X_ADDR + off)`, which is the obvious one.
- A bare `extern uint8_t sis_x[N];` that NOTHING DEFINES. The
  linker resolves it from an assignment and every read goes to
  the cartridge. `nm` shows class `A` with no size, beside the
  genuine arrays. **Presence in the ELF proves nothing; size is
  the question.**
- A hand-written `sis_x = 0x2BE18;` in `rom3.ld`. Note that
  `build/memmap.ld` CANNOT do this - its ROM cells are
  `atari_`-prefixed and will not satisfy a `sis_` extern - so the
  hand-written script is where to look.

This is not hypothetical. `sis_tile_pens`, 202 bytes, sat in the
second and third states together: declared in `src/level.h`,
defined nowhere, assigned Atari's address on the line after
`sis_level_data`'s with no comment of its own, and read out of
the cartridge on every frame. The comment beside it conceded a
host test "would need real storage here first". `romcells.py`
called it "declared in C" the whole time, because
`scan_declared()` greps for `extern` and cannot tell a
declaration from a definition.

`make check-invariants` is what holds this now - it asks the
linked image for a size and reads `rom3.ld` for assignments below
`$30000`. Writing the rule down did not hold it; the check does.
`rom3.ld`'s `sis_level_data = 0x2BE00` is the last such
assignment and is debt too, waiting on the `$2BEE2-$2FF27` blob.
Do not cite it as precedent: anything added beside it needs its
own written reason in `LD_ATARI_OK`.

### Tests (this repo)

Run every gate and watch it pass before staging or
committing: `make` (cross build, warnings are errors),
`make check` (host tests under UBSan+ASan),
`make lint-python`, `make audit`, `make analyze`,
`make lint-c` (cppcheck plus clang-tidy, both legs fail on
new findings), and `make check-phosphor check-effects
MAME_ROMS=...` (needs a ROM dir passed explicitly). A green run you did not
watch yourself in this session is not evidence: re-run the
suite after the last edit.

`check-oracle` USED TO BE IN THAT LIST AND DOES NOT EXIST. The
Makefile retired the target rather than stubbing it, because a
target that prints and passes is worse than none, so a command
copied from here with that name in it dies on "No rule to make
target". The `coverage` and `wirecheck` targets are gone for
the same reason, removed on 2026-12-31: both failed by design
once the ports were retired, and a target that fails by design
teaches a reader to ignore a failure.
`tools/coverage.py` itself stays, because `audit` runs it with
`--ports-only` for the duplicate-port check and
`tools/candidates.py` imports it.

THAT IS THE PRE-COMMIT SET, NOT THE EDIT LOOP. While
iterating, run only what the change can reach, and while
something is FAILING run only the failing thing:

- `make run-test_<name>` runs one host binary; `make check`
  runs every group, which is the slow way to learn one failed.
- `make check-sub ONLY=<name>`, `make check-cycles ONLY=<name>`
  and `make check-effects ONLY=<name>` run one routine's row.
- RUN THE WHOLE GATE SET AS `make gate MAME_ROMS=...`, which
  carries the list in GATE_TARGETS. The Makefile defaults to
  `-j8`, so no flag is needed; pass `-j1` to serialize a parallel
  failure for reading.

  IT ALSO PINS THE TREE, and that is not housekeeping. A file sync
  runs over this checkout and is staying: on 2026-12-30 it rewrote
  eight tracked files 56 seconds after a commit, putting back
  content older than the commit before it. The suites all read the
  working tree rather than the index, so a rewrite part way through
  leaves a green result describing a tree that is no longer here.
  `gate` snapshots every tracked file first and verifies them after,
  so that result either means something or says why it does not.

  SPELLING THE LIST OUT BY HAND IS HOW IT ROTS. The version this
  bullet carried for months was missing check-desc and
  check-scriptdata, so anyone following it ran a gate two checks
  short and had no way to tell.

  NO RUNTIME IS QUOTED HERE ON PURPOSE. This bullet used to claim
  the set was "under a minute" and "about four minutes" in the
  same sentence, which is what a number in a doc does once the
  thing it measures keeps growing. The set gets slower with every
  routine substituted, so the figure was wrong by the next commit
  and arguing with itself by the tenth. Time it if you need to
  know; do not write it down.
- check-cycles-planted COSTS WHAT check-cycles CANNOT REACH. A
  routine gated on the level word - $1912C at 4, $1844A at 3 -
  runs in neither attract nor the diagnostic menu, and driving two
  machines from the all-levels recording puts them on DIFFERENT
  LEVELS, so their costs are of different work: $1912C first read
  0.03x that way, our gate check against Atari's full walk. This
  plants both calls from one snapshot of the stock set, which
  carries Atari's unpatched entry and the ROM3 chips at once.
  Unlike check-cycles it can FAIL, because a planted call that
  misses its sentinel is a broken measurement and a broken
  measurement that prints a number is worse than none.
- check-effects is the SNAPSHOT-CALL ORACLE: it plants the call
  from the ROM's own snapshot so both runs see identical input,
  and compares EVERY write below the stack floor rather than the
  regions a row declared. It is what gives the drift-retired rows
  a board oracle again. Its table is its own, in
  tests/phosphor/oracle_effects.rhai, with a MEASURED warmup per
  row - an ab_sub warmup only had to reach the routine, this has
  to reach a call that does something.
- check-sub, check-cycles and check-effects run one phosphor
  process per routine: 25 seconds where the serial run was two
  and a half
  minutes. Per-routine output lands in `build/sub/<NAME>.log` and
  `build/cycles/<NAME>.log`, which is where a failing routine's
  backtrace and the cycle gate's per-call arrays are.
- An `ONLY=` that matches no row USED TO PASS, reporting "0
  routines". The name list now comes from the table and the
  summary fails on any routine that did not report.
- Before either of those, ask whether the change reaches the
  substituted image at all: `m68k-none-elf-nm build/rom3.elf |
  grep <symbol>`. A symbol outside the ROM3 closure cannot
  change that image, and those two gates then have nothing to
  report - four minutes each.
- A comment-only or test-only change does not imply
  `check-phosphor`.

### Substituting a routine (this repo)

`make candidates` ranks what is worth doing next and
`MAME_ROMS=<romdir>` adds the question that actually decides it.
Three things gate a candidate and only one is visible in the
source: whether a direct call site exists with room for the
entry patch; what the shim costs, which the port's prototype
says; and WHETHER THE GAME ENTERS IT. $160D4 is a two-line
shim with five call sites that nothing ever calls.

`make census MOVIE=<path> FRAMES=<span>` asks the same
question of a RECORDED session rather than attract, which is
how to tell a routine that is unreachable in the game from one
that is only unreachable in the demo. See
docs/reachability-census.md for what the sessions on hand
reach and the 38 cartridge routines none of them do.

Then, in order:

- PROVE THE WITNESS BEFORE WRITING THE ROW. It must vary and
  both sides must write it. A routine whose compared calls all
  take a path with no effect agrees with a broken port: $1A7A8
  swaps on 4 calls in 2158, and a window without one passes
  with the swap direction inverted.
- A TEETH TEST CAN CONDEMN THE WINDOW, not just the code.
  Break the port deliberately and watch the row fail. If it
  passes, the window is vacuous however many calls agree.
- WARM EARLY. Attract is free-running and our cycle counts
  differ, so by a few thousand frames the two runs hold
  different state and a right port fails on phase. `before`
  re-pairs a routine handed its state ($28C38) and cannot
  re-pair one that chases it ($1B12A, $1A7A8).
- DROP `mem`. A routine entering ROM3 reads through `SIS_AT`
  rather than taking a base the shim fills with null: that base
  costs a pushed long per call and an add per access, worth
  1.17x to 0.88x on $1A80A. Do NOT pass `SIS_AT(0)` as a base
  instead - `mem + a` on a literal null pointer is undefined
  and GCC acts on it.
- MEASURE THE RATIO as part of adding the routine, with
  `check-cycles ONLY=`, not as a follow-up. The reported ratio is
  the MEDIAN of the twelve calls paired by index; an interrupt
  costs about 5,850 cycles and spoils whichever pair the phase
  puts it in, so read a surprising median against the pairs
  `ONLY=` prints rather than believing it.
- ONE ROUTINE, ONE PORT. `make audit` fails on a routine two
  functions claim and on an exported function whose subject is
  nowhere written; tag the port `(FUN_000xxxxx)` or name it for
  its address. An untagged port is counted by nothing and
  collides with nothing, which is how $1B12A kept two.

### When a green suite and a broken game disagree

Diff the patched image against the stock one and read every
changed run as a patch site; anything that is not a 4-byte call
operand or a 6-byte entry JMP is the suspect. `make check-sub`
compares only the routines it substitutes and `substitute.py`
only checks that the sums still end $FF, so neither can see a
byte written OUTSIDE a compared routine - a checksum fixup
landed on a live BNE at $17FFE for months with both green.
Replaying a `.phmi` recording and reading
`exceptions(0, true, N)` for anything whose kind is not
"interrupt" names the faulting PC directly.

### old-ports (this repo's own transcription, removed)

`old-ports/` held the 28 ports, 25 headers and 30 host tests that used
to be `src/` and `tests/`, with the 111 shims that entered them. Nothing
there built, and it was removed on 2027-01-01, once its last reader was
gone: `tools/memmap.py` read it for address citations and no longer
needs to, every BIOS address it sourced being cited under `src/` as
well. THE TREE IS STILL IN HISTORY. `git log --diff-filter=D --
old-ports/` names the commit that removed it, and `git show
<sha>^:old-ports/board.c` reads a file out of it, which is what to do
when a note in `src/` cites one by name.

**A CITED FACT IS RE-VERIFIED AGAINST THE ROM**, never trusted because a
note repeats it. Some names in there were wrong: `state_addr` was read
as a game state for months when `$400394` is the level, zero based.

NEVER CARRY THE SHAPE OVER. A ROUTINE IS WRITTEN FROM THE ROM, NEVER BY
EDITING AN OLD TRANSCRIPTION, whether it is read out of history or
quoted in a note. Improving a
transcription is how these arrive: a bare address passed as an integer,
a `mem` base plus an offset, a byte blob where a wide field belongs, a
context struct carrying addresses, a shift standing in for structure, a
register name as a variable name, and a fixture staging an image at an
address it chose. Each looks locally reasonable, which is why only
replacing the whole body gets rid of it.

That list was a document of its own, and it is gone with the port it
described: cleaning that port up was abandoned because starting over
from the ROM was cheaper than fixing it. The measurements it carried are
in `docs/codegen-measurements.md`.

Its own `README.md` went with it, and said what is now two paragraphs up:
read a cited fact as a lead, and confirm it against the ROM.

### External references

There are none vendored. `reference/marble-love` was a pinned submodule
and is gone: over the life of the port it prompted a handful of ROM
checks and supplied nothing that Ghidra and Phosphor did not have to
confirm anyway, so it was not carrying its keep. Older notes under
`docs/` still credit it for a lead; those facts were verified against
the ROM when they were written and stand on that verification, not on
the citation.

THE RULE STILL APPLIES TO ANYTHING THAT LANDS UNDER `reference/` LATER.
Read its docs and vectors as the question, never the answer: verify
every behavior in Ghidra and Phosphor first, write all C from that
verification, and never port its code, quote its comments, or paste
from it. Reference outputs may prompt a ROM check; they never supply
implementation.
