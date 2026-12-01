#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Validate the AOS framework patch set.

This script does NOT compile anything. It validates that every patch in
patches/framework/ is a well-formed, self-consistent git unified diff that
targets frameworks/base/:

  * git-style ``diff --git a/... b/...`` header
  * matching ``---`` / ``+++`` paths with a/ and b/ prefixes
  * parseable ``@@ -old,+new @@`` hunk headers
  * hunk body line counts that match the declared hunk sizes
  * new files declared against /dev/null
  * paths confined to frameworks/base/ (no absolute paths, no ``..``)
  * no CRLF line endings

With ``--tree DIR`` it additionally runs ``git apply --check`` for every patch
against DIR (which must be an AOSP/LineageOS checkout or an equivalent tree
created from the same revision). That is a dry run only; the real proof is a
CI build, see patches/framework/README.md.

Exit code 0 = all checks passed, 1 = at least one error.
"""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

HUNK_RE = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@(?: .*)?$")
DIFF_RE = re.compile(r"^diff --git a/(\S+) b/(\S+)$")
ALLOWED_PREFIX = "frameworks/base/"

# Lines that are diff metadata, never counted as hunk body.
META_PREFIXES = (
    "diff --git ",
    "index ",
    "new file mode ",
    "deleted file mode ",
    "similarity index ",
    "rename from ",
    "rename to ",
    "old mode ",
    "new mode ",
    "Binary files ",
    "GIT binary patch",
)


@dataclass
class PatchReport:
    path: Path
    files: int = 0
    hunks: int = 0
    added: int = 0
    removed: int = 0
    errors: list[str] = field(default_factory=list)


def fail(rep: PatchReport, msg: str) -> None:
    rep.errors.append(msg)


def validate_patch(path: Path) -> PatchReport:
    rep = PatchReport(path=path)
    raw = path.read_bytes()
    if b"\r\n" in raw:
        fail(rep, "contains CRLF line endings")
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as exc:
        fail(rep, f"not valid UTF-8: {exc}")
        return rep

    lines = text.splitlines()
    if not lines:
        fail(rep, "file is empty")
        return rep
    if not text.endswith("\n"):
        fail(rep, "diff does not end with a newline")

    in_hunk = False
    old_left = new_left = 0
    old_path: str | None = None
    new_path: str | None = None
    current_new_file = False
    last_old_start = -1
    last_new_start = -1

    for lineno, line in enumerate(lines, start=1):
        if line.startswith(META_PREFIXES):
            if line.startswith("diff --git "):
                if in_hunk and (old_left > 0 or new_left > 0):
                    fail(rep, f"line {lineno}: previous hunk ended early")
                in_hunk = False
                m = DIFF_RE.match(line)
                if not m:
                    fail(rep, f"line {lineno}: malformed diff --git header: {line!r}")
                    continue
                old_path, new_path = m.group(1), m.group(2)
                rep.files += 1
                current_new_file = False
                last_old_start = last_new_start = -1
                if old_path != new_path:
                    fail(rep, f"line {lineno}: a/ and b/ paths differ: {old_path} != {new_path}")
                for p in (old_path, new_path):
                    if p.startswith("/") or ".." in Path(p).parts:
                        fail(rep, f"line {lineno}: unsafe path: {p}")
                    elif not p.startswith(ALLOWED_PREFIX):
                        fail(rep, f"line {lineno}: path outside {ALLOWED_PREFIX}: {p}")
            continue

        if line.startswith("--- "):
            if old_path is None:
                fail(rep, f"line {lineno}: '---' before 'diff --git'")
            cur = line[4:]
            if cur == "/dev/null":
                current_new_file = True
            elif not cur.startswith("a/" + (old_path or "")):
                fail(rep, f"line {lineno}: '---' path does not match header: {cur!r}")
            in_hunk = False
            continue

        if line.startswith("+++ "):
            cur = line[4:]
            if not cur.startswith("b/" + (new_path or "")):
                fail(rep, f"line {lineno}: '+++' path does not match header: {cur!r}")
            continue

        m = HUNK_RE.match(line)
        if m:
            if in_hunk and (old_left > 0 or new_left > 0):
                fail(rep, f"line {lineno}: previous hunk ended early")
            old_start = int(m.group(1))
            old_left = int(m.group(2)) if m.group(2) is not None else 1
            new_start = int(m.group(3))
            new_left = int(m.group(4)) if m.group(4) is not None else 1
            if old_left == 0 and new_left == 0:
                fail(rep, f"line {lineno}: empty hunk")
            if old_start < last_old_start:
                fail(rep, f"line {lineno}: old start {old_start} < previous {last_old_start}")
            if new_start < last_new_start:
                fail(rep, f"line {lineno}: new start {new_start} < previous {last_new_start}")
            last_old_start, last_new_start = old_start, new_start
            rep.hunks += 1
            in_hunk = True
            continue

        if not in_hunk:
            # Leading '#' comment blocks are the AOS patch header
            # (Target branch / Apply from / Build status). git apply ignores
            # them; the structural checker must too.
            if line.startswith("#"):
                continue
            if line.strip():
                fail(rep, f"line {lineno}: unexpected content outside a hunk: {line!r}")
            continue

        if line.startswith("\\"):
            # "\ No newline at end of file" is not counted by git.
            continue

        if line.startswith("+"):
            rep.added += 1
            new_left -= 1
        elif line.startswith("-"):
            rep.removed += 1
            old_left -= 1
        elif line.startswith(" ") or line == "":
            # A completely empty line inside a hunk is a context line whose
            # leading space was stripped by some editors; tolerate it but count it.
            old_left -= 1
            new_left -= 1
        else:
            fail(rep, f"line {lineno}: invalid hunk line: {line[:60]!r}")
            in_hunk = False
            continue

        if old_left < 0 or new_left < 0:
            fail(rep, f"line {lineno}: hunk has more lines than declared")
            in_hunk = False

    if in_hunk and (old_left > 0 or new_left > 0):
        fail(rep, f"end of file: hunk truncated (old_left={old_left}, new_left={new_left})")
    if rep.files == 0:
        fail(rep, "no diff --git header found")

    if current_new_file and rep.hunks == 0:
        fail(rep, "new file declaration without a hunk")

    return rep


def git_apply_check(patch: Path, tree: Path) -> str | None:
    """Return an error string, or None when git apply --check succeeds."""
    try:
        proc = subprocess.run(
            ["git", "apply", "--check", "--whitespace=error-all", str(patch.resolve())],
            cwd=tree,
            capture_output=True,
            text=True,
            timeout=120,
        )
    except (OSError, subprocess.TimeoutExpired) as exc:
        return f"git apply --check could not run: {exc}"
    if proc.returncode != 0:
        return (proc.stderr or proc.stdout).strip().replace("\n", "; ")
    return None


def cumulative_check(patches: list[Path], tree: Path) -> str | None:
    """Copy tree, apply all patches in order, report first failure."""
    with tempfile.TemporaryDirectory(prefix="aos-patch-check-") as tmp:
        work = Path(tmp) / "tree"
        try:
            shutil.copytree(tree, work, symlinks=True)
        except OSError as exc:
            return f"cannot copy tree for cumulative check: {exc}"
        for patch in patches:
            try:
                proc = subprocess.run(
                    ["git", "apply", "--whitespace=error-all", str(patch.resolve())],
                    cwd=work,
                    capture_output=True,
                    text=True,
                    timeout=120,
                )
            except (OSError, subprocess.TimeoutExpired) as exc:
                return f"{patch.name}: git apply could not run: {exc}"
            if proc.returncode != 0:
                detail = (proc.stderr or proc.stdout).strip().replace("\n", "; ")
                return f"{patch.name}: cumulative apply failed: {detail}"
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    default_dir = Path(__file__).resolve().parent.parent / "patches" / "framework"
    parser.add_argument("--dir", type=Path, default=default_dir,
                        help=f"patch directory (default: {default_dir})")
    parser.add_argument("--tree", type=Path, default=None,
                        help="AOSP/LineageOS tree to dry-run git apply --check against")
    parser.add_argument("--cumulative", action="store_true",
                        help="apply all patches in order to a copy of --tree")
    args = parser.parse_args()

    patches = sorted(args.dir.glob("*.patch"))
    if not patches:
        print(f"FAIL: no *.patch files in {args.dir}", file=sys.stderr)
        return 1

    reports = [validate_patch(p) for p in patches]
    errors = 0
    print(f"AOS framework patch syntax check: {len(patches)} patch(es) in {args.dir}")
    for rep in reports:
        status = "OK  " if not rep.errors else "FAIL"
        print(f"  [{status}] {rep.path.name}: files={rep.files} hunks={rep.hunks} "
              f"+{rep.added}/-{rep.removed}")
        for err in rep.errors:
            print(f"         error: {err}")
        errors += len(rep.errors)

    tree_error = None
    if args.tree is not None:
        tree = args.tree.resolve()
        if not tree.is_dir():
            print(f"FAIL: --tree is not a directory: {tree}", file=sys.stderr)
            errors += 1
        else:
            print(f"Dry-run git apply --check against {tree}")
            for patch in patches:
                err = git_apply_check(patch, tree)
                if err is not None:
                    print(f"  [FAIL] {patch.name}: {err}")
                    errors += 1
                else:
                    print(f"  [OK  ] {patch.name}")
            if args.cumulative:
                err = cumulative_check(patches, tree)
                if err is not None:
                    print(f"  [FAIL] cumulative apply: {err}")
                    errors += 1
                else:
                    print("  [OK  ] cumulative apply in order")

    if errors:
        print(f"RESULT: FAIL ({errors} error(s))", file=sys.stderr)
        return 1
    print("RESULT: OK (diff syntax valid; this is NOT a compilation check)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
