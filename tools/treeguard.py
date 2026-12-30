#!/usr/bin/env python3
"""Guard the working tree against writes from outside this session.

WHY THIS EXISTS. A file sync runs over this checkout and stays. On
2026-12-30 it rewrote eight tracked files 56 seconds after a commit, all
with the same mtime, putting back content older than the previous
commit: tools/memmap.py lost 50 cells it had regained, and src/rom3.c
went back to naming struct sis_spawn_rec, a type that no longer exists.
That one announced itself as a build error. The dangerous version does
not.

THE TWO FAILURES WORTH TOOLING FOR, neither of which is loud:

  - A GATE PROVES NOTHING IF THE TREE MOVED UNDER IT. The suites read
    the working tree, not the index, so a rewrite mid-run leaves a green
    result describing a tree that no longer exists. --snapshot before
    and --verify after is what makes that result mean something.

  - A REVERT READS EXACTLY LIKE AN EDIT to `git status`, and staging one
    commits stale work as though it were new. --reverts separates them:
    a sync writes content that some ancestor commit already held, and an
    edit written here matches no commit at all.

`git commit` reads the INDEX, so a rewrite between `git add` and the
commit cannot reach history. The exposure is a rewrite before staging,
which --reverts covers.
"""

import argparse
import hashlib
import json
import os
import subprocess
import sys

DEPTH = 60


def toplevel():
    """The checkout this was invoked inside, not the one it lives in.

    Asking git rather than walking up from __file__ so the tool works
    from any subdirectory, and so a copy of it outside the repo still
    reports on the repo the caller is standing in.
    """
    r = subprocess.run(
        ("git", "rev-parse", "--show-toplevel"),
        capture_output=True,
        text=True,
        check=False,
    )
    if r.returncode != 0:
        sys.exit("treeguard: not inside a git checkout")
    return r.stdout.strip()


def git(*args):
    r = subprocess.run(
        ("git",) + args, capture_output=True, text=True, cwd=REPO, check=False
    )
    return r.returncode, r.stdout


def tracked():
    """Every file HEAD carries, plus whatever the index adds.

    NOT `git ls-files` ALONE, AND THAT IS NOT A DETAIL. ls-files reads
    the INDEX, which is the very thing the sync corrupts: on 2026-12-30
    a stale index arrived mid-run, tools/treeguard.py vanished from the
    listing, and the snapshot taken four seconds later simply did not
    contain it. The verify at the end of that gate then reported the
    file as "new" and failed a run whose suites had all passed.

    Reading HEAD's tree cannot be fooled that way, because a commit is
    immutable; the union with ls-files keeps files staged but not yet
    committed. A corrupt index can then only ADD to the set, never take
    something out of it, which is the direction that cannot produce a
    false alarm.
    """
    _, committed = git("ls-tree", "-r", "-z", "--name-only", "HEAD")
    _, staged = git("ls-files", "-z")
    seen = {p for p in committed.split("\0") if p}
    seen |= {p for p in staged.split("\0") if p}
    return sorted(seen)


def modified():
    _, out = git("diff", "--name-only", "HEAD", "-z")
    return [p for p in out.split("\0") if p]


def digest(path):
    full = os.path.join(REPO, path)
    if not os.path.isfile(full):
        return None
    h = hashlib.sha256()
    with open(full, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def blob_of(path):
    """The git object id of the file as it sits in the working tree."""
    code, out = git("hash-object", "--", path)
    return out.strip() if code == 0 else None


def history_blobs(path):
    """Every blob this path has held in the last DEPTH commits touching it."""
    code, out = git("rev-list", f"-n{DEPTH}", "HEAD", "--", path)
    if code != 0:
        return {}
    seen = {}
    for commit in out.split():
        code, oid = git("rev-parse", f"{commit}:{path}")
        if code == 0:
            seen.setdefault(oid.strip(), commit)
    return seen


def cmd_snapshot(args):
    rows = {p: digest(p) for p in tracked()}
    with open(args.file, "w", encoding="utf-8") as fh:
        json.dump(rows, fh, indent=1, sort_keys=True)
    print(f"treeguard: snapshot of {len(rows)} tracked files -> {args.file}")
    return 0


def cmd_verify(args):
    with open(args.file, encoding="utf-8") as fh:
        was = json.load(fh)
    now = {p: digest(p) for p in tracked()}
    bad = []
    for path in sorted(set(was) | set(now)):
        a, b = was.get(path), now.get(path)
        if a != b:
            kind = "gone" if b is None else ("new" if a is None else "changed")
            bad.append((path, kind))
    for path, kind in bad:
        print(f"treeguard: {path} {kind} since the snapshot", file=sys.stderr)
    if bad:
        print(
            f"treeguard: FAIL: {len(bad)} file(s) moved under the run, so "
            f"its result describes a tree that is no longer here",
            file=sys.stderr,
        )
        return 1
    print(f"treeguard: {len(now)} tracked files unchanged since the snapshot")
    return 0


def cmd_reverts(_args):
    rows = []
    for path in modified():
        oid = blob_of(path)
        if oid is None:
            continue
        hist = history_blobs(path)
        # HEAD's own blob is not a revert: that is an unmodified file,
        # and `git diff --name-only HEAD` would not have named it.
        code, head = git("rev-parse", f"HEAD:{path}")
        head = head.strip() if code == 0 else ""
        if oid in hist and oid != head:
            rows.append((path, hist[oid][:9]))
    for path, commit in rows:
        print(
            f"treeguard: {path} holds the content it had at {commit}, "
            f"which is not an edit made here but a REVERT",
            file=sys.stderr,
        )
    if rows:
        print(
            f"treeguard: FAIL: {len(rows)} file(s) were rewritten from "
            f"history; staging one commits stale work as new",
            file=sys.stderr,
        )
        return 1
    print(f"treeguard: {len(modified())} modified file(s), none a revert")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="mode", required=True)
    s = sub.add_parser("snapshot")
    s.add_argument("file")
    s.set_defaults(fn=cmd_snapshot)
    v = sub.add_parser("verify")
    v.add_argument("file")
    v.set_defaults(fn=cmd_verify)
    r = sub.add_parser("reverts")
    r.set_defaults(fn=cmd_reverts)
    args = ap.parse_args()
    return args.fn(args)


REPO = toplevel()

if __name__ == "__main__":
    sys.exit(main())
