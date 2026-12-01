#!/usr/bin/env python3
"""Structural validator for the AOS unified-diff patch set.

This is a *syntax sanity check*, not a compiler and not a replacement for
``git apply --check`` on a real source tree. It verifies that every ``.patch``
file:

  * is UTF-8 without CR/CRLF, NUL bytes or other control characters,
  * has the AOS patch header (Target branch / Apply from),
  * starts with a ``diff --git a/... b/...`` header and has matching paths,
  * carries well-formed ``---`` / ``+++`` and ``@@ -a,b +c,d @@`` headers,
  * has hunk line counts that match the hunk header exactly,
  * has monotonically advancing old/new line counters across hunks,
  * uses spaces (not tabs) for indentation in added/removed/context content,
  * does not add trailing whitespace or empty lines inside a hunk body.

Exit codes:
  0  all patches parsed cleanly (warnings may still be printed)
  1  at least one error
  2  usage error (no patches found)

Usage:
  python3 scripts/check-patches.py                 # checks patches/**/*.patch
  python3 scripts/check-patches.py FILE [FILE...]  # checks explicit files
  python3 scripts/check-patches.py --quiet ...
"""

from __future__ import annotations

import os
import re
import sys

HUNK_RE = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@(?: .*)?$")
DIFF_RE = re.compile(r"^diff --git a/(\S+) b/(\S+)$")
MODE_RE = re.compile(r"^(new file mode|deleted file mode|old mode|new mode|similarity index|"
                     r"rename from|rename to|index|copy from|copy to)\b")
TARGET_RE = re.compile(r"^#\s*Target branch\s*:\s*(\S.*)$")
APPLY_RE = re.compile(r"^#\s*Apply from\s*:\s*(\S.*)$")

CONTENT_PREFIXES = (" ", "+", "-")


class PatchError(Exception):
    pass


class FileSection:
    def __init__(self, old_path: str, new_path: str, line_no: int):
        self.old_path = old_path
        self.new_path = new_path
        self.line_no = line_no
        self.is_new = False
        self.is_deleted = False
        self.hunks = 0
        self.added = 0
        self.removed = 0
        self.context = 0
        self.old_end = 0
        self.new_end = 0


def read_patch(path: str) -> list[str]:
    with open(path, "rb") as handle:
        raw = handle.read()
    if not raw:
        raise PatchError("file is empty")
    if b"\x00" in raw:
        raise PatchError("contains a NUL byte (binary or corrupted patch)")
    if b"\r\n" in raw:
        raise PatchError("contains CRLF line endings; expected LF")
    if b"\r" in raw:
        raise PatchError("contains a bare CR character")
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise PatchError(f"not valid UTF-8: {exc}") from exc
    if not text.endswith("\n"):
        raise PatchError("does not end with a newline")
    # Trailing blank lines after the final hunk are harmless; drop them so the
    # hunk body parser does not see them as empty (invalid) patch lines.
    lines = text.split("\n")
    while len(lines) > 1 and lines[-1] == "":
        lines.pop()
    for index, line in enumerate(lines):
        for char in line:
            if ord(char) < 0x20 and char != "\t":
                raise PatchError(f"line {index + 1}: control character U+{ord(char):04X}")
    return lines


def parse_header(lines: list[str]) -> tuple[list[str], dict[str, str], int]:
    first_diff = None
    for index, line in enumerate(lines):
        if line.startswith("diff --git "):
            first_diff = index
            break
    if first_diff is None:
        raise PatchError("no 'diff --git' header found")
    header = lines[:first_diff]
    meta: dict[str, str] = {}
    for line in header:
        if line and not line.startswith("#"):
            raise PatchError(
                f"unexpected non-comment line before the first diff: {line!r}")
        match = TARGET_RE.match(line)
        if match:
            meta["target"] = match.group(1).strip()
        match = APPLY_RE.match(line)
        if match:
            meta["apply_from"] = match.group(1).strip()
    if "target" not in meta:
        raise PatchError("header is missing '# Target branch : ...'")
    if "apply_from" not in meta:
        raise PatchError("header is missing '# Apply from    : ...'")
    return header, meta, first_diff


def parse_hunk_header(line: str, line_no: int):
    match = HUNK_RE.match(line)
    if not match:
        raise PatchError(f"line {line_no}: malformed hunk header: {line!r}")
    old_start = int(match.group(1))
    old_count = 1 if match.group(2) is None else int(match.group(2))
    new_start = int(match.group(3))
    new_count = 1 if match.group(4) is None else int(match.group(4))
    return old_start, old_count, new_start, new_count


def check_content_line(line: str, line_no: int, section: FileSection, stats: dict) -> None:
    body = line[1:]
    kind = line[0]
    if kind == "+":
        section.added += 1
        stats["added"] += 1
    elif kind == "-":
        section.removed += 1
        stats["removed"] += 1
    elif kind == " ":
        section.context += 1
        stats["context"] += 1
    if body.startswith("\t"):
        raise PatchError(
            f"line {line_no}: indentation uses a tab (AOSP uses 4 spaces): {line!r}")
    if "\t" in body:
        stats["tab_in_content"] += 1
    if kind in ("+", "-") and body != body.rstrip():
        stats["trailing_ws"] += 1


def parse_patch(path: str, quiet: bool) -> dict:
    lines = read_patch(path)
    _, meta, first_diff = parse_header(lines)
    stats = {
        "files": 0,
        "hunks": 0,
        "added": 0,
        "removed": 0,
        "context": 0,
        "tab_in_content": 0,
        "trailing_ws": 0,
    }
    sections: list[FileSection] = []
    section: FileSection | None = None
    index = first_diff
    total = len(lines)

    while index < total:
        line = lines[index]
        line_no = index + 1

        diff = DIFF_RE.match(line)
        if diff:
            old_path, new_path = diff.group(1), diff.group(2)
            if old_path != new_path:
                raise PatchError(
                    f"line {line_no}: 'diff --git' paths differ: {old_path!r} vs {new_path!r}")
            section = FileSection(old_path, new_path, line_no)
            sections.append(section)
            stats["files"] += 1
            index += 1
            # File metadata block (index/new file mode/---/+++).
            seen_old = seen_new = False
            while index < total and not lines[index].startswith("@@ "):
                meta_line = lines[index]
                if meta_line.startswith("diff --git "):
                    raise PatchError(
                        f"line {index + 1}: new diff header before any hunk "
                        f"(file section with no hunks: {old_path})")
                if meta_line.startswith("new file mode"):
                    section.is_new = True
                elif meta_line.startswith("deleted file mode"):
                    section.is_deleted = True
                elif meta_line.startswith("--- "):
                    seen_old = True
                    old_header = meta_line[4:]
                    if section.is_new and old_header != "/dev/null":
                        raise PatchError(
                            f"line {index + 1}: new file must use '--- /dev/null'")
                    if not section.is_new and old_header in ("", "/dev/null"):
                        raise PatchError(
                            f"line {index + 1}: unexpected old path {old_header!r}")
                elif meta_line.startswith("+++ "):
                    seen_new = True
                    new_header = meta_line[4:]
                    if section.is_deleted:
                        if new_header != "/dev/null":
                            raise PatchError(
                                f"line {index + 1}: deleted file must use '+++ /dev/null'")
                    elif new_header != f"b/{new_path}":
                        raise PatchError(
                            f"line {line_no}: '+++ {new_header}' does not match b/{new_path}")
                elif MODE_RE.match(meta_line):
                    pass
                elif meta_line == "":
                    raise PatchError(f"line {index + 1}: blank line inside a file header")
                else:
                    raise PatchError(
                        f"line {index + 1}: unexpected file header line: {meta_line!r}")
                index += 1
            if not (seen_old and seen_new):
                raise PatchError(
                    f"file section for {old_path} lacks '---'/'+++' header lines")
            continue

        if line.startswith("@@ "):
            if section is None:
                raise PatchError(f"line {line_no}: hunk before any 'diff --git' header")
            old_start, old_count, new_start, new_count = parse_hunk_header(line, line_no)
            if old_count and old_start < 1:
                raise PatchError(f"line {line_no}: invalid old start {old_start}")
            if new_count and new_start < 1:
                raise PatchError(f"line {line_no}: invalid new start {new_start}")
            if section.hunks and old_start < section.old_end:
                raise PatchError(
                    f"line {line_no}: hunk starts at {old_start} but previous hunk ended "
                    f"at {section.old_end}")
            if section.hunks and new_start < section.new_end:
                raise PatchError(
                    f"line {line_no}: hunk starts at new {new_start} but previous hunk "
                    f"ended at {section.new_end}")
            section.hunks += 1
            stats["hunks"] += 1

            body_lines: list[str] = []
            index += 1
            while index < total:
                body = lines[index]
                if body.startswith("@@ ") or body.startswith("diff --git "):
                    break
                if body == "":
                    raise PatchError(
                        f"line {index + 1}: empty line inside hunk (context lines must "
                        f"start with a space)")
                prefix = body[0]
                if prefix == "\\":
                    if not body_lines:
                        raise PatchError(
                            f"line {index + 1}: '\\' marker without a preceding line")
                    index += 1
                    continue
                if prefix not in CONTENT_PREFIXES:
                    raise PatchError(
                        f"line {index + 1}: hunk body line does not start with "
                        f"' ', '+' or '-': {body!r}")
                check_content_line(body, index + 1, section, stats)
                body_lines.append(body)
                index += 1

            old_used = sum(1 for entry in body_lines if entry[0] in (" ", "-"))
            new_used = sum(1 for entry in body_lines if entry[0] in (" ", "+"))
            if old_used != old_count:
                raise PatchError(
                    f"line {line_no}: hunk header says -{old_count} lines but body has "
                    f"{old_used}")
            if new_used != new_count:
                raise PatchError(
                    f"line {line_no}: hunk header says +{new_count} lines but body has "
                    f"{new_used}")
            section.old_end = old_start + old_count
            section.new_end = new_start + new_count
            continue

        raise PatchError(f"line {line_no}: unexpected content outside a hunk: {line!r}")

    if not sections:
        raise PatchError("no file sections found")
    for section in sections:
        if section.hunks == 0:
            raise PatchError(
                f"file section {section.old_path} has no hunks (empty diff)")

    if not quiet:
        print(f"[ OK ] {path}")
        print(f"       target={meta['target']!r} apply-from={meta['apply_from']!r}")
        print(f"       files={stats['files']} hunks={stats['hunks']} "
              f"added={stats['added']} removed={stats['removed']} "
              f"context={stats['context']}")
        for section in sections:
            kind = "new" if section.is_new else ("deleted" if section.is_deleted else "mod")
            print(f"       - {kind:<7} {section.old_path} "
                  f"(+{section.added}/-{section.removed}, {section.hunks} hunk(s))")
        if stats["tab_in_content"]:
            print(f"       WARN: {stats['tab_in_content']} content line(s) contain a TAB "
                  f"character (alignment risk)")
        if stats["trailing_ws"]:
            print(f"       WARN: {stats['trailing_ws']} added line(s) have trailing "
                  f"whitespace")
    stats["meta"] = meta
    return stats


def collect_patches(args: list[str]) -> list[str]:
    if args:
        return [arg for arg in args if not arg.startswith("-")]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    base = os.path.join(root, "patches")
    found: list[str] = []
    for directory, _, names in os.walk(base):
        for name in names:
            if name.endswith(".patch"):
                found.append(os.path.join(directory, name))
    return sorted(found)


def main(argv: list[str]) -> int:
    quiet = "-q" in argv or "--quiet" in argv
    paths = collect_patches([arg for arg in argv[1:] if not arg.startswith("-")])
    if not paths:
        print("check-patches: no .patch files found", file=sys.stderr)
        return 2

    failures = 0
    totals = {"files": 0, "hunks": 0, "added": 0, "removed": 0}
    for path in paths:
        try:
            stats = parse_patch(path, quiet)
        except PatchError as exc:
            failures += 1
            print(f"[FAIL] {path}: {exc}", file=sys.stderr)
            continue
        except OSError as exc:
            failures += 1
            print(f"[FAIL] {path}: cannot read: {exc}", file=sys.stderr)
            continue
        for key in totals:
            totals[key] += stats[key]

    print()
    print(f"checked {len(paths)} patch file(s): {len(paths) - failures} ok, {failures} failed")
    print(f"totals: files={totals['files']} hunks={totals['hunks']} "
          f"added={totals['added']} removed={totals['removed']}")
    if failures:
        print("RESULT: FAIL", file=sys.stderr)
        return 1
    print("RESULT: PASS (structural diff check only; run `git apply --check` and a "
          "real build in CI)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
