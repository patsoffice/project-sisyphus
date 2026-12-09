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

### Tests (this repo)

Run every gate and watch it pass before staging or
committing: `make` (cross build, warnings are errors),
`make check` (host tests under UBSan+ASan), `make
check-oracle`, `make lint-python`, `make audit`, `make analyze`,
and `make check-phosphor MAME_ROMS=...` (needs a ROM dir
passed explicitly). A green run you did not watch
yourself in this session is not evidence: re-run the
suite after the last edit.

`make lint-c` (cppcheck plus clang-tidy) is not part of
that gate list: it is deliberately non-failing, a backlog
of findings to work from rather than something a commit
has to pass.

### External references

`reference/marble-love` is a pinned submodule, reference only. Read
its docs and parity vectors as the question, never the answer: verify
every behavior in Ghidra and Phosphor first, write all C from that
verification, and never port its TypeScript, quote its comments, or
paste from it. Reference outputs may prompt a ROM check; they never
supply implementation. The same rule covers everything else that may
land under `reference/`.
Bump the pin with `git submodule update --remote` only when a vector
changes under us, and say so in the commit.
