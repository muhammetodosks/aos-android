#!/usr/bin/env python3
"""Structural checks for IAosService.aidl (no AIDL compiler required).

Verifies the invariants that would otherwise only fail deep inside the Soong
build: package matches the directory, interface name matches the file, every
method the daemon implements is declared with the expected signature, and the
security-sensitive methods are not declared `oneway`.

Exit code 0 = all checks passed. Prints one line per check.
"""
import os
import re
import sys

EXPECTED_METHODS = {
    "getMetrics": "String",
    "getThermal": "String",
    "setGovernor": "boolean",
    "setZramSize": "boolean",
    "applyProfile": "boolean",
}


def fail(message):
    print(f"FAIL: {message}")
    return 1


def main(path):
    failures = 0
    try:
        with open(path, "r", encoding="utf-8") as handle:
            text = handle.read()
    except OSError as exc:
        return fail(f"cannot read {path}: {exc}")

    # Strip block comments so commented-out methods do not count.
    body = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    body = re.sub(r"//[^\n]*", "", body)
    body = re.sub(r"(?m)^\s*\*.*$", "", body)  # javadoc continuation lines

    directory = os.path.dirname(path)
    if not directory.endswith(os.path.join("com", "aos")):
        failures += fail(f"path {path} does not match package com.aos")

    package = re.search(r"^\s*package\s+([\w.]+)\s*;", body, re.M)
    if not package or package.group(1) != "com.aos":
        failures += fail("missing or wrong 'package com.aos;'")
    else:
        print(f"ok: package {package.group(1)}")

    stem = os.path.splitext(os.path.basename(path))[0]
    interface = re.search(r"^\s*interface\s+(\w+)\s*\{", body, re.M)
    if not interface:
        failures += fail("cannot find interface declaration")
        return failures
    if interface.group(1) != stem:
        failures += fail(f"interface {interface.group(1)} != file name {stem}")
    else:
        print(f"ok: interface {stem}")

    # Method signatures: "<type> <name>(...)" possibly prefixed by 'oneway'.
    declarations = re.findall(
        r"(?m)^\s*(oneway\s+)?([A-Za-z_][\w.<>\[\]]*)\s+(\w+)\s*\(([^;]*)\)\s*;",
        body,
    )
    found = {}
    for is_oneway, return_type, name, args in declarations:
        found[name] = (return_type, is_oneway.strip(), args.strip())

    for name, expected_type in EXPECTED_METHODS.items():
        if name not in found:
            failures += fail(f"method {name}() missing")
            continue
        return_type, oneway, _args = found[name]
        if return_type != expected_type:
            failures += fail(
                f"{name}() returns {return_type}, expected {expected_type}"
            )
        if oneway:
            failures += fail(f"{name}() must not be oneway (caller needs a result)")
        print(f"ok: {return_type} {name}()")

    # setGovernor/setZramSize/applyProfile are privileged; they must exist as
    # normal synchronous calls and must take 'in' parameters (no out-only).
    for name in ("setGovernor", "setZramSize", "applyProfile"):
        if name in found and "out " in found[name][2]:
            failures += fail(f"{name}() must not declare out parameters")

    unexpected = sorted(set(found) - set(EXPECTED_METHODS))
    if unexpected:
        failures += fail(f"unexpected methods in AIDL: {', '.join(unexpected)}")
    else:
        print(f"ok: exactly {len(EXPECTED_METHODS)} methods, no extras")

    if failures == 0:
        print("AIDL check OK")
    return 1 if failures else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <IAosService.aidl>", file=sys.stderr)
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
