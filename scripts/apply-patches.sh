#!/usr/bin/env bash
#
# Apply AOS source patches to an AOSP / LineageOS tree.
#
#   scripts/apply-patches.sh <aosp-tree>            # apply (idempotent)
#   scripts/apply-patches.sh <aosp-tree> --dry-run  # check only, no writes
#   scripts/apply-patches.sh --lint-only            # validate diffs, no tree
#
# Patches are read from patches/{systemui,framework,settings,kernel}/*.patch
# and are unified diffs with a/ b/ prefixes (git style). For every patch:
#
#   1. reverse-check  -> if it already applies backwards, the patch is in the
#                        tree; SKIP (this is what makes the script idempotent)
#   2. forward-check  -> try -p1, -p0, -p2; first one that passes is used
#   3. apply          -> git apply (or no-op in --dry-run)
#
# The tree must be a git working tree; AOSP trees initialized with `repo` are.
# A summary is printed and appended to releases/patch-apply.log.
#
# Exit code: 0 = everything applied / already applied / nothing to do,
#            1 = at least one patch failed to apply or is malformed,
#            2 = bad usage.
#
set -uo pipefail

ROOT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
RELEASES_DIR="$ROOT_DIR/releases"
LOG_FILE="$RELEASES_DIR/patch-apply.log"

TREE=""
DRY_RUN=0
LINT_ONLY=0

usage() {
    local code=${1:-2}
    cat <<'EOF'
Usage:
  scripts/apply-patches.sh <aosp-tree>            # apply (idempotent)
  scripts/apply-patches.sh <aosp-tree> --dry-run  # check only, no writes
  scripts/apply-patches.sh --lint-only            # validate diffs, no tree

Patches are read from patches/{systemui,framework,settings,kernel}/*.patch
and applied to a git working tree (AOSP/LineageOS initialized with repo).
Exit: 0 ok, 1 patch failed/invalid, 2 usage error.
EOF
    exit "$code"
}

while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --lint-only) LINT_ONLY=1 ;;
        -h|--help) usage 0 ;;
        -*) echo "apply-patches: unknown option: $1" >&2; usage ;;
        *)
            if [ -n "$TREE" ]; then
                echo "apply-patches: unexpected extra argument: $1" >&2
                usage
            fi
            TREE=$1
            ;;
    esac
    shift
done

mkdir -p "$RELEASES_DIR"

PATCH_DIRS=(systemui framework settings kernel)
mapfile -t PATCHES < <(
    for d in "${PATCH_DIRS[@]}"; do
        [ -d "$ROOT_DIR/patches/$d" ] || continue
        find "$ROOT_DIR/patches/$d" -maxdepth 1 -type f -name '*.patch' -print
    done | sort
)

log() { printf '%s\n' "$*" | tee -a "$LOG_FILE"; }

# ------------------------------------------------------------------ lint ----
if [ "$LINT_ONLY" -eq 1 ]; then
    : > "$LOG_FILE"
    log "AOS patch lint — $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
    log "  repo: $ROOT_DIR"
    if [ "${#PATCHES[@]}" -eq 0 ]; then
        log "  (no *.patch files found under patches/)"
        log "RESULT: nothing to lint (0 patches)"
        exit 0
    fi
    fails=0
    for p in "${PATCHES[@]}"; do
        rel=${p#"$ROOT_DIR"/}
        # --stat only parses the diff; it does not touch a working tree.
        if git apply --stat -- "$p" >/dev/null 2>&1; then
            files=$(git apply --numstat -- "$p" 2>/dev/null | wc -l)
            log "  [ OK ] $rel ($files file(s))"
        else
            log "  [FAIL] $rel — not a parseable unified diff"
            fails=$((fails + 1))
        fi
    done
    log "RESULT: ${#PATCHES[@]} patch(es), $fails invalid"
    [ "$fails" -eq 0 ] || exit 1
    exit 0
fi

# ------------------------------------------------------------- tree mode ----
if [ -z "$TREE" ]; then
    echo "apply-patches: missing <aosp-tree> argument (or use --lint-only)" >&2
    usage
fi
if [ ! -d "$TREE" ]; then
    echo "apply-patches: not a directory: $TREE" >&2
    exit 2
fi
TREE=$(cd "$TREE" && pwd)
if ! git -C "$TREE" rev-parse --git-dir >/dev/null 2>&1; then
    echo "apply-patches: $TREE is not a git working tree; refusing to patch" >&2
    exit 2
fi

: > "$LOG_FILE"
log "AOS patch apply — $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
log "  repo:  $ROOT_DIR"
log "  tree:  $TREE"
log "  mode:  $([ "$DRY_RUN" -eq 1 ] && echo dry-run || echo apply)"
log ""

if [ "${#PATCHES[@]}" -eq 0 ]; then
    log "  (no *.patch files found under patches/)"
    log "RESULT: nothing to do (0 patches)"
    exit 0
fi

applied=0
already=0
would=0
failed=0

try_levels() {
    # try_levels <mode> <patch> ; mode = check | reverse | apply
    local mode=$1 patch=$2 lvl
    for lvl in 1 0 2; do
        case "$mode" in
            check)   git -C "$TREE" apply --check "-p$lvl" -- "$patch" >/dev/null 2>&1 && { echo "$lvl"; return 0; } ;;
            reverse) git -C "$TREE" apply --reverse --check "-p$lvl" -- "$patch" >/dev/null 2>&1 && { echo "$lvl"; return 0; } ;;
            apply)   git -C "$TREE" apply "-p$lvl" -- "$patch" >/dev/null 2>&1 && { echo "$lvl"; return 0; } ;;
        esac
    done
    return 1
}

for p in "${PATCHES[@]}"; do
    rel=${p#"$ROOT_DIR"/}

    if ! git apply --stat -- "$p" >/dev/null 2>&1; then
        log "  [FAIL] $rel — not a parseable unified diff"
        failed=$((failed + 1))
        continue
    fi

    if lvl=$(try_levels reverse "$p"); then
        log "  [SKIP] $rel — already applied (-p$lvl reverse check passed)"
        already=$((already + 1))
        continue
    fi

    if ! lvl=$(try_levels check "$p"); then
        log "  [FAIL] $rel — does not apply (tried -p1/-p0/-p2)"
        # Show the most useful error: the -p1 check, last few lines.
        git -C "$TREE" apply --check -p1 -- "$p" 2>&1 | tail -n 3 | sed 's/^/         /' | tee -a "$LOG_FILE"
        failed=$((failed + 1))
        continue
    fi

    if [ "$DRY_RUN" -eq 1 ]; then
        log "  [ OK ] $rel — would apply with -p$lvl (dry-run, no changes)"
        would=$((would + 1))
        continue
    fi

    if try_levels apply "$p" >/dev/null; then
        log "  [ OK ] $rel — applied with -p$lvl"
        applied=$((applied + 1))
    else
        log "  [FAIL] $rel — apply failed after a successful check"
        failed=$((failed + 1))
    fi
done

log ""
log "RESULT: $applied applied, $already already-applied, $would would-apply, $failed failed (${#PATCHES[@]} total)"
log "        log: $LOG_FILE"

if [ "$failed" -gt 0 ]; then
    exit 1
fi
exit 0
