#!/usr/bin/env bash
# AOS kernel integration helper.
#
# Merges patches/kernel/aos_defconfig.fragment into a kernel defconfig and
# applies the AOS kernel patches to a kernel source tree.
#
# Usage:
#   scripts/apply-kernel.sh --kernel-dir ~/aosp/kernel/msm [options]
#
# Options:
#   -k, --kernel-dir DIR    kernel tree (must contain a Makefile and scripts/)
#   -a, --arch ARCH         architecture (default: arm64, x86 for emulator)
#   -d, --defconfig NAME    defconfig file name under arch/$ARCH/configs/
#                           (default: gki_defconfig; use x86_64_defconfig for
#                           the ranchu emulator kernel)
#   -f, --fragment FILE     config fragment (default: ../aos_defconfig.fragment)
#   -p, --patch-dir DIR     patch directory (default: directory above scripts/)
#       --mode MODE         in-tree (default) | external
#                           external: apply 0001 only and build drivers/aos as
#                           an out-of-tree module against the prepared tree
#       --skip-fragment     do not touch the defconfig
#       --dry-run           check everything, change nothing
#   -v, --verbose           echo every command
#   -h, --help              this text
#
# Exit codes:
#   0  everything applied (or dry-run checks passed)
#   1  usage or environment error
#   2  one or more patches did not apply (see the manual steps printed)
#   3  defconfig merge failed
#
# Notes:
#   * 0001 adds new files only; it applies to any 5.4+ tree.
#   * 0002 touches drivers/Kconfig and drivers/Makefile. Its context was taken
#     from android12-5.10 and is NOT verified against your tree. A failure is
#     reported with the exact two lines to add manually; it is not fatal for
#     the rest of the pipeline.
#   * Nothing in this script enables permissive SELinux, changes kernel
#     hardening options, or disables a security feature.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH_DIR_DEFAULT="$(cd "${SCRIPT_DIR}/.." && pwd)"

KERNEL_DIR=""
ARCH="arm64"
DEFCONFIG="gki_defconfig"
FRAGMENT="${PATCH_DIR_DEFAULT}/aos_defconfig.fragment"
PATCH_DIR="${PATCH_DIR_DEFAULT}"
MODE="in-tree"
DRY_RUN=0
SKIP_FRAGMENT=0
VERBOSE=0
RC=0

log() { printf '[aos-kernel] %s\n' "$*"; }
warn() { printf '[aos-kernel] WARNING: %s\n' "$*" >&2; }
die() { printf '[aos-kernel] ERROR: %s\n' "$*" >&2; exit 1; }
run() {
    if (( VERBOSE )); then printf '+ %s\n' "$*"; fi
    "$@"
}

usage() {
    sed -n '3,40p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while (( $# )); do
    case "$1" in
        -k|--kernel-dir) KERNEL_DIR="${2:-}"; shift 2 ;;
        -a|--arch) ARCH="${2:-}"; shift 2 ;;
        -d|--defconfig) DEFCONFIG="${2:-}"; shift 2 ;;
        -f|--fragment) FRAGMENT="${2:-}"; shift 2 ;;
        -p|--patch-dir) PATCH_DIR="${2:-}"; shift 2 ;;
        --mode) MODE="${2:-}"; shift 2 ;;
        --skip-fragment) SKIP_FRAGMENT=1; shift ;;
        --dry-run) DRY_RUN=1; shift ;;
        -v|--verbose) VERBOSE=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown argument '$1' (try --help)" ;;
    esac
done

[[ -n "${KERNEL_DIR}" ]] || die "--kernel-dir is required"
[[ -d "${KERNEL_DIR}" ]] || die "kernel directory not found: ${KERNEL_DIR}"
[[ -f "${KERNEL_DIR}/Makefile" ]] || die "${KERNEL_DIR} does not look like a kernel tree (no Makefile)"
[[ "${MODE}" == "in-tree" || "${MODE}" == "external" ]] || die "--mode must be in-tree or external"
[[ -f "${FRAGMENT}" ]] || die "fragment not found: ${FRAGMENT}"
[[ -d "${PATCH_DIR}" ]] || die "patch directory not found: ${PATCH_DIR}"

# Normalise to an absolute path so that `make -C` and git -C behave.
KERNEL_DIR="$(cd "${KERNEL_DIR}" && pwd)"

mapfile -t PATCHES < <(find "${PATCH_DIR}" -maxdepth 1 -type f -name '[0-9]*.patch' | sort)
(( ${#PATCHES[@]} > 0 )) || die "no patches found in ${PATCH_DIR}"

log "kernel tree : ${KERNEL_DIR}"
log "arch/defconfig: ${ARCH}/${DEFCONFIG}"
log "mode        : ${MODE}$( (( DRY_RUN )) && printf ' (dry-run)' || true )"

# --- 1. defconfig fragment -------------------------------------------------
merge_fragment() {
    local defconfig_path="${KERNEL_DIR}/arch/${ARCH}/configs/${DEFCONFIG}"
    [[ -f "${defconfig_path}" ]] || die "defconfig not found: ${defconfig_path}"

    if [[ -x "${KERNEL_DIR}/scripts/kconfig/merge_config.sh" ]]; then
        log "merging fragment with scripts/kconfig/merge_config.sh"
        if (( DRY_RUN )); then
            local tmp
            tmp="$(mktemp -d)"
            cp "${defconfig_path}" "${tmp}/${DEFCONFIG}"
            ( cd "${KERNEL_DIR}" && ARCH="${ARCH}" ./scripts/kconfig/merge_config.sh \
                -m -O "${tmp}" "${tmp}/${DEFCONFIG}" "${FRAGMENT}" >/dev/null 2>&1 ) || {
                rm -rf "${tmp}"
                warn "fragment merge simulation failed"
                return 1
            }
            log "dry-run: fragment merges cleanly ($(grep -c '^CONFIG_' "${FRAGMENT}") CONFIG lines)"
            rm -rf "${tmp}"
        else
            ( cd "${KERNEL_DIR}" && export ARCH && ./scripts/kconfig/merge_config.sh \
                -m -O . "arch/${ARCH}/configs/${DEFCONFIG}" "${FRAGMENT}" )
            log "run 'make ARCH=${ARCH} olddefconfig' in ${KERNEL_DIR} to resolve new symbols"
        fi
        return 0
    fi

    # Fallback: text merge. Symbol-by-symbol replacement keeps merge_config
    # semantics for the keys we set and leaves everything else untouched.
    log "merge_config.sh not found; using text merge into ${DEFCONFIG}"
    local tmp
    tmp="$(mktemp)"
    awk -v frag="${FRAGMENT}" '
        BEGIN {
            while ((getline line < frag) > 0) {
                if (line ~ /^CONFIG_[A-Za-z0-9_]+=/) {
                    split(line, kv, "=");
                    wanted[kv[1]] = line;
                    order[++n] = kv[1];
                } else if (line ~ /^# CONFIG_[A-Za-z0-9_]+ is not set/) {
                    match(line, /CONFIG_[A-Za-z0-9_]+/);
                    wanted[substr(line, RSTART, RLENGTH)] = line;
                    order[++n] = substr(line, RSTART, RLENGTH);
                }
            }
        }
        {
            for (sym in wanted) {
                if (index($0, sym "=") == 1 ||
                    index($0, "# " sym " is not set") == 1) next;
            }
            print;
        }
        END {
            print "";
            print "# --- AOS kernel fragment (patches/kernel/aos_defconfig.fragment) ---";
            for (i = 1; i <= n; i++) print wanted[order[i]];
        }
    ' "${KERNEL_DIR}/arch/${ARCH}/configs/${DEFCONFIG}" > "${tmp}"

    if (( DRY_RUN )); then
        log "dry-run: would add $(grep -c '^CONFIG_' "${FRAGMENT}") CONFIG lines to ${DEFCONFIG}"
        rm -f "${tmp}"
        return 0
    fi
    cp "${tmp}" "${KERNEL_DIR}/arch/${ARCH}/configs/${DEFCONFIG}"
    rm -f "${tmp}"
    log "fragment merged; run 'make ARCH=${ARCH} olddefconfig'"
}

if (( SKIP_FRAGMENT )); then
    log "skipping defconfig merge (--skip-fragment)"
elif [[ "${MODE}" == "external" ]]; then
    log "external mode: defconfig untouched (module is built out of tree)"
else
    merge_fragment || RC=3
fi

# --- 2. patches ------------------------------------------------------------
apply_one() {
    local patch_file="$1"
    local name
    name="$(basename "${patch_file}")"

    if [[ -d "${KERNEL_DIR}/.git" ]]; then
        if git -C "${KERNEL_DIR}" apply --check -C1 "${patch_file}" 2>/dev/null; then
            if (( DRY_RUN )); then
                log "dry-run: ${name} applies (git apply)"
                return 0
            fi
            run git -C "${KERNEL_DIR}" apply -C1 "${patch_file}"
            log "${name}: applied (git apply)"
            return 0
        fi
        # Already applied? Reverse-checking is the cheap, reliable test.
        if git -C "${KERNEL_DIR}" apply --check -R -C1 "${patch_file}" 2>/dev/null; then
            log "${name}: already applied, skipping"
            return 0
        fi
    fi

    if patch -p1 --dry-run --fuzz=3 -d "${KERNEL_DIR}" < "${patch_file}" >/dev/null 2>&1; then
        if (( DRY_RUN )); then
            log "dry-run: ${name} applies (patch -p1, fuzz 3)"
            return 0
        fi
        run patch -p1 --fuzz=3 -d "${KERNEL_DIR}" < "${patch_file}"
        log "${name}: applied (patch -p1, fuzz 3)"
        return 0
    fi

    if patch -p1 -R --dry-run --fuzz=3 -d "${KERNEL_DIR}" < "${patch_file}" >/dev/null 2>&1; then
        log "${name}: already applied, skipping"
        return 0
    fi

    warn "${name}: does not apply cleanly to this tree"
    return 1
}

for patch_file in "${PATCHES[@]}"; do
    if [[ "${MODE}" == "external" ]] && \
       [[ "$(basename "${patch_file}")" != 0001-* ]]; then
        log "external mode: skipping $(basename "${patch_file}") (in-tree only)"
        continue
    fi
    if ! apply_one "${patch_file}"; then
        RC=2
    fi
done

if (( RC == 2 )); then
    cat >&2 <<'EOF'
[aos-kernel] Manual steps for patches that failed:
  1. drivers/Kconfig      : add   source "drivers/aos/Kconfig"
                            after   source "drivers/base/Kconfig"
  2. drivers/Makefile     : add   obj-$(CONFIG_AOS_SYSFS)		+= aos/
                            next to the other obj-y subdirectory lines
  3. Re-run with --dry-run to confirm 0001 (new files) still applies; it is
     independent of the two edits above.
  4. cpufreq clamping is intentionally not patched here: see
     patches/kernel/README.md ("cpufreq integration plan"). Today aosd
     applies frequency limits through the standard
     /sys/devices/system/cpu/cpufreq/policyN/scaling_{min,max}_freq nodes.
EOF
fi

# --- 3. optional external module build ------------------------------------
if [[ "${MODE}" == "external" ]] && (( ! DRY_RUN )); then
    if [[ -d "${KERNEL_DIR}/drivers/aos" ]]; then
        log "building drivers/aos as an out-of-tree module"
        if run make -s -C "${KERNEL_DIR}" M="${KERNEL_DIR}/drivers/aos" modules; then
            log "module built: ${KERNEL_DIR}/drivers/aos/aos_sysfs.ko"
        else
            warn "module build failed; check that the tree is fully prepared (make modules_prepare)"
            RC=1
        fi
    else
        warn "drivers/aos missing: apply 0001 before --mode external"
        RC=1
    fi
fi

if (( DRY_RUN )); then
    log "dry-run complete (nothing written)"
elif (( RC == 0 )); then
    log "done"
fi
exit "${RC}"
