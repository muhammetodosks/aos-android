#!/usr/bin/env bash
#
# Apply (or verify / revert) the AOS SystemUI patches against a synced
# LineageOS/AOSP source tree.
#
# The patches target frameworks/base on branch lineage-20.0 (Android 13),
# so they are applied with frameworks/base as the working directory and
# their paths look like:
#
#     packages/SystemUI/src/com/android/systemui/...
#
# This script is standalone on purpose: scripts/apply-patches.sh is owned by
# the build/CI work and may apply the framework, kernel and native patches
# too. Keep the two in sync by calling this script from there once it exists.
#
# Usage:
#   ./scripts/apply-systemui.sh --tree /path/to/lineage [options]
#
#   --tree PATH     Root of the source checkout (the directory that contains
#                   frameworks/base). Defaults to $ANDROID_BUILD_TOP.
#   --dry-run, -n   Only run `git apply --check`; change nothing.
#   --reverse, -R   Revert the patches, in reverse order.
#   --no-3way       Disable `git apply --3way`, use plain `git apply`.
#   -h, --help      Show this help.
#
# Exit codes: 0 success, 1 a patch failed, 2 usage/environment error.
#
# The script NEVER claims a build result. After applying, build in CI:
#   source build/envsetup.sh && breakfast <device> && m SystemUI
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(dirname "$SCRIPT_DIR")"
PATCH_DIR="$REPO_ROOT/patches/systemui"

TREE=""
DRY_RUN=0
REVERSE=0
THREE_WAY=1

usage() {
    sed -n '2,34p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [ $# -gt 0 ]; do
    case "$1" in
        --tree)
            [ $# -ge 2 ] || { echo "error: --tree needs a value" >&2; exit 2; }
            TREE="$2"; shift 2 ;;
        --tree=*)
            TREE="${1#*=}"; shift ;;
        --dry-run|-n)
            DRY_RUN=1; shift ;;
        --reverse|-R)
            REVERSE=1; shift ;;
        --no-3way)
            THREE_WAY=0; shift ;;
        -h|--help)
            usage; exit 0 ;;
        *)
            echo "error: unknown argument: $1" >&2
            usage >&2
            exit 2 ;;
    esac
done

command -v git >/dev/null 2>&1 || { echo "error: git not found" >&2; exit 2; }

if [ -z "$TREE" ]; then
    TREE="${ANDROID_BUILD_TOP:-}"
fi
if [ -z "$TREE" ]; then
    echo "error: no source tree given; pass --tree PATH or set ANDROID_BUILD_TOP" >&2
    exit 2
fi
if [ ! -d "$TREE/frameworks/base/packages/SystemUI" ]; then
    echo "error: $TREE does not look like a LineageOS/AOSP checkout" >&2
    echo "       (missing frameworks/base/packages/SystemUI)" >&2
    exit 2
fi
if [ ! -d "$PATCH_DIR" ]; then
    echo "error: patch directory not found: $PATCH_DIR" >&2
    exit 2
fi

mapfile -t PATCHES < <(find "$PATCH_DIR" -maxdepth 1 -type f -name '*.patch' | sort)
if [ "${#PATCHES[@]}" -eq 0 ]; then
    echo "error: no .patch files in $PATCH_DIR" >&2
    exit 2
fi

cd "$TREE/frameworks/base"

echo "AOS SystemUI patches"
echo "  tree       : $TREE"
echo "  patch dir  : $PATCH_DIR"
echo "  mode       : $([ "$DRY_RUN" -eq 1 ] && echo 'dry-run' || echo 'apply')$([ "$REVERSE" -eq 1 ] && echo ' (reverse)')"
echo "  patches    : ${#PATCHES[@]}"
echo

# Forward dry-run: the patches are cumulative (0002 edits a file that 0001
# creates), so checking them one by one against the pristine tree would give
# false negatives. Copy only the affected files into a scratch overlay and
# apply the series there, then throw the overlay away.
DRY_TMP=""
if [ "$DRY_RUN" -eq 1 ] && [ "$REVERSE" -eq 0 ]; then
    DRY_TMP="$(mktemp -d "${TMPDIR:-/tmp}/aos-systemui-dryrun.XXXXXX")"
    trap 'cd /; rm -rf "$DRY_TMP"' EXIT
    for patch in "${PATCHES[@]}"; do
        while IFS= read -r rel; do
            [ -n "$rel" ] || continue
            if [ -f "$TREE/frameworks/base/$rel" ]; then
                mkdir -p "$DRY_TMP/$(dirname "$rel")"
                cp "$TREE/frameworks/base/$rel" "$DRY_TMP/$rel"
            fi
        done < <(sed -n -E -e 's@^--- a/@@p' -e 's@^\+\+\+ b/@@p' "$patch" \
                 | grep -v '^/dev/null$' | sort -u)
    done
    cd "$DRY_TMP"
fi

apply_one() {
    local patch="$1"
    local name
    name="$(basename "$patch")"

    if [ "$DRY_RUN" -eq 1 ] && [ "$REVERSE" -eq 0 ]; then
        # Scratch overlay: really apply so the next patch sees its predecessor.
        if ! git apply "$patch"; then
            return 1
        fi
        echo "  [ok]   $name (dry-run, scratch overlay)"
        return 0
    fi

    if [ "$DRY_RUN" -eq 1 ] && [ "$REVERSE" -eq 1 ]; then
        # Reverting a fully patched tree: each reverse check is independent.
        if ! git apply --check -R "$patch"; then
            return 1
        fi
        echo "  [ok]   $name (reverse check only)"
        return 0
    fi

    if [ "$REVERSE" -eq 1 ]; then
        if ! git apply -R "$patch"; then
            return 1
        fi
        echo "  [ok]   $name (reverted)"
        return 0
    fi

    if [ "$THREE_WAY" -eq 1 ] && git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
        if git apply --3way "$patch"; then
            echo "  [ok]   $name"
            return 0
        fi
        echo "  [warn] $name: --3way failed, retrying with plain git apply" >&2
    fi

    if ! git apply "$patch"; then
        return 1
    fi
    echo "  [ok]   $name"
}

status=0
if [ "$REVERSE" -eq 1 ]; then
    for (( i=${#PATCHES[@]}-1; i>=0; i-- )); do
        if ! apply_one "${PATCHES[$i]}"; then
            echo "  [FAIL] $(basename "${PATCHES[$i]}")" >&2
            status=1
            break
        fi
    done
else
    for patch in "${PATCHES[@]}"; do
        if ! apply_one "$patch"; then
            echo "  [FAIL] $(basename "$patch")" >&2
            status=1
            break
        fi
    done
fi

echo
if [ "$status" -ne 0 ]; then
    echo "RESULT: FAIL - no further patches were applied. Inspect with:"
    echo "  cd $TREE/frameworks/base && git status && git diff"
    exit 1
fi

if [ "$DRY_RUN" -eq 1 ]; then
    echo "RESULT: OK - all patches would apply. Nothing was modified."
    exit 0
fi

echo "RESULT: OK - patches applied (or reverted)."
echo "Nothing has been compiled. Build SystemUI in CI, then verify on device/emulator:"
echo "  adb shell settings put system aos_lock_clock_format '\"HH:mm\"'   # clock pattern"
echo "  adb shell settings put system aos_status_metrics 4    # bit2 = CPU temperature"
echo "  adb shell settings put system aos_status_metrics 6    # bit1+bit2 = RAM% + temp"
echo "  adb shell cmd statusbar expand-settings               # tile: AOS Control"
exit 0
