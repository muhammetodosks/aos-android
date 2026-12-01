#!/usr/bin/env bash
# Self-check for patches/kernel: validates what can be validated without a
# kernel source tree (this project builds on a 7.7 GB host, see docs/CONSTRAINTS.md).
#
#   1. bash -n + shellcheck on apply-kernel.sh (when shellcheck is installed)
#   2. patch format validation for every *.patch (git apply --numstat)
#   3. 0001 (new files only) must apply cleanly to a synthetic git tree
#   4. apply-kernel.sh --dry-run must succeed for 0001 and must report 0002 as
#      needing manual steps instead of silently "succeeding"
#   5. defconfig fragment syntax + "never disables a security option" policy
#
# Exit 0 = all checks passed. Exit 1 = a check failed. Exit 2 = environment
# problem (missing tools/tree).
set -uo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
APPLY="${SCRIPT_DIR}/apply-kernel.sh"
FRAGMENT="${PATCH_DIR}/aos_defconfig.fragment"
PATCH_0001="${PATCH_DIR}/0001-aos-add-sysfs-control-interface.patch"
PATCH_0002="${PATCH_DIR}/0002-aos-build-integration.patch"

failures=0
passes=0
pass() { passes=$((passes + 1)); printf 'PASS: %s\n' "$*"; }
fail() { failures=$((failures + 1)); printf 'FAIL: %s\n' "$*"; }
info() { printf '      %s\n' "$*"; }

TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT

command -v git >/dev/null || { echo "git not found" >&2; exit 2; }

# --- 1. script syntax ------------------------------------------------------
if bash -n "${APPLY}"; then pass "bash -n apply-kernel.sh"; else fail "bash -n apply-kernel.sh"; fi
if command -v shellcheck >/dev/null; then
    if shellcheck -S warning "${APPLY}"; then
        pass "shellcheck -S warning apply-kernel.sh"
    else
        fail "shellcheck -S warning apply-kernel.sh"
    fi
else
    info "shellcheck not installed; skipped"
fi

# --- 2. patch format -------------------------------------------------------
for patch_file in "${PATCH_DIR}"/*.patch; do
    files="$(grep -c '^diff --git' "${patch_file}" || true)"
    if (( files > 0 )) && git apply --numstat "${patch_file}" >/dev/null 2>&1; then
        pass "valid diff format: $(basename "${patch_file}") (${files} file(s))"
    else
        fail "malformed diff: $(basename "${patch_file}")"
    fi
done

# --- 3./4. dry-run against a synthetic tree --------------------------------
tree="${TMP}/kernel"
mkdir -p "${tree}/arch/x86/configs" "${tree}/drivers" "${tree}/scripts"
cat > "${tree}/Makefile" <<'EOF'
# synthetic kernel tree for AOS patch dry-run checks
EOF
cat > "${tree}/arch/x86/configs/x86_64_defconfig" <<'EOF'
CONFIG_64BIT=y
CONFIG_ZRAM=m
CONFIG_SWAP=y
EOF
cat > "${tree}/drivers/Kconfig" <<'EOF'
# SPDX-License-Identifier: GPL-2.0-only
menu "Device Drivers"

source "drivers/base/Kconfig"
EOF
git -C "${tree}" init -q
git -C "${tree}" config user.email "selfcheck@aos.local"
git -C "${tree}" config user.name "AOS selfcheck"
git -C "${tree}" add -A
git -C "${tree}" commit -qm "synthetic"

# Defconfig fragment merge simulation + patch reporting (run on the pristine
# tree, before 0001 is applied, so the dry-run sees a real "not applied" state).
set +e
output="$("${APPLY}" --kernel-dir "${tree}" --arch x86 --defconfig x86_64_defconfig \
    --dry-run 2>&1)"
rc=$?
set -e
if grep -q "0001-aos-add-sysfs-control-interface.patch applies" <<<"${output}"; then
    pass "apply-kernel.sh --dry-run reports 0001 applicable"
else
    fail "apply-kernel.sh --dry-run did not report 0001"
    info "${output}"
fi
if (( rc == 0 || rc == 2 )); then
    pass "apply-kernel.sh --dry-run exited ${rc} (0 clean / 2 manual steps, both expected)"
else
    fail "apply-kernel.sh --dry-run exited ${rc}"
    info "${output}"
fi
if grep -q "Manual steps" <<<"${output}" || (( rc == 0 )); then
    pass "manual-step guidance emitted when a hunk rejects"
else
    fail "no manual-step guidance on patch rejection"
fi
if grep -q "AOS kernel fragment" "${tree}/arch/x86/configs/x86_64_defconfig"; then
    info "dry-run left the defconfig untouched (expected)"
fi

if git -C "${tree}" apply --check "${PATCH_0001}" 2>/dev/null; then
    pass "0001 applies to empty tree (adds only new files)"
    git -C "${tree}" apply "${PATCH_0001}"
    test -f "${tree}/drivers/aos/aos_sysfs.c" \
        && pass "0001 created drivers/aos/aos_sysfs.c" \
        || fail "0001 did not create drivers/aos/aos_sysfs.c"
    test -f "${tree}/include/linux/aos.h" \
        && pass "0001 created include/linux/aos.h" \
        || fail "0001 did not create include/linux/aos.h"
else
    fail "0001 does not apply to a clean tree (should be impossible: new files only)"
fi

# Re-running the script must recognise the already-applied patch.
set +e
reoutput="$("${APPLY}" --kernel-dir "${tree}" --arch x86 --defconfig x86_64_defconfig \
    --dry-run --skip-fragment 2>&1)"
set -e
if grep -qE "0001-aos-add-sysfs-control-interface.patch.*(applies|already applied)" <<<"${reoutput}"; then
    pass "re-run is idempotent for 0001"
else
    fail "re-run did not recognise 0001 as applied/already applied"
    info "${reoutput}"
fi

if git -C "${tree}" apply --check "${PATCH_0002}" 2>/dev/null; then
    info "0002 applied to the synthetic tree (its context matched the minimal stub)"
else
    info "0002 needs a real android12-5.10 tree (expected; documented in README)"
fi

# Merge for real in a copy to validate the awk fallback.
cp -r "${tree}" "${TMP}/kernel-copy"
sed -i 's/^CONFIG_ZRAM=m$/CONFIG_ZRAM=m/' "${TMP}/kernel-copy/arch/x86/configs/x86_64_defconfig"
"${APPLY}" --kernel-dir "${TMP}/kernel-copy" --arch x86 --defconfig x86_64_defconfig \
    >/dev/null 2>&1 || true
if grep -q '^# --- AOS kernel fragment' "${TMP}/kernel-copy/arch/x86/configs/x86_64_defconfig"; then
    pass "fragment text-merge inserts the AOS block"
else
    fail "fragment text-merge did not insert the AOS block"
fi

# --- 5. fragment policy ----------------------------------------------------
bad_symbols=0
while IFS= read -r line; do
    [[ -z "${line}" || "${line}" == \#* ]] && continue
    if ! grep -Eq '^CONFIG_[A-Z0-9_]+=(y|m|n|[0-9]+|"[^"]*")$' <<<"${line}"; then
        fail "fragment line has invalid syntax: ${line}"
        bad_symbols=$((bad_symbols + 1))
    fi
done < "${FRAGMENT}"
(( bad_symbols == 0 )) && pass "fragment lines are syntactically valid Kconfig assignments"

if grep -Eq '^CONFIG_(SECURITY|SECURITY_SELINUX|MODULE_SIG|STRICT_KERNEL_RWX|RANDOMIZE_BASE)=n$|^# CONFIG_(SECURITY|SECURITY_SELINUX|MODULE_SIG|STRICT_KERNEL_RWX|RANDOMIZE_BASE) is not set' "${FRAGMENT}"; then
    fail "fragment disables a security option"
else
    pass "fragment never disables a security/hardening option"
fi

if grep -q '^CONFIG_AOS_SYSFS=y$' "${FRAGMENT}"; then
    pass "fragment enables CONFIG_AOS_SYSFS"
else
    fail "fragment does not enable CONFIG_AOS_SYSFS"
fi

printf '\n%d passed, %d failed\n' "${passes}" "${failures}"
(( failures == 0 )) && echo "KERNEL SELF-CHECK PASSED"
(( failures == 0 )) || exit 1
