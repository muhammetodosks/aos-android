#!/usr/bin/env bash
#
# AOS apply-a13-patches.sh
#
# Applies (or reverses) the AOS source patches that were ported to plain
# AOSP 13, branch/tag android-13.0.0_r83 (platform/frameworks/base).
#
# Two patch sets, two apply roots:
#   * patches/framework-a13/*.patch  -> apply from the Android SOURCE ROOT
#     (the directory containing frameworks/, build/, device/). Patch paths are
#     "frameworks/base/...".
#   * patches/systemui-a13/*.patch   -> apply from <source root>/frameworks/base.
#     Patch paths are "packages/SystemUI/...".
#
# The script is idempotent: a patch that is already applied is skipped, a patch
# that is neither applicable forward nor backward is reported as an error.
#
# Usage:
#   scripts/apply-a13-patches.sh [--tree <android-source-root>]
#                                [--dry-run] [--reverse] [-v]
#
#   --tree DIR   Android source root. Default: $ANDROID_BUILD_TOP.
#   --dry-run    Do not modify anything. Builds a tiny overlay of only the
#                files touched by the patches and applies the whole chain there,
#                so cumulative dependencies are checked honestly.
#   --reverse    Reverse the patches in reverse order.
#   -v           Verbose (show git apply output).
#
# Exit codes: 0 success, 1 usage/validation error, 2 a patch did not apply.
#
# This script does not compile anything. Applying a patch is not building it.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
FW_DIR="$REPO_ROOT/patches/framework-a13"
SU_DIR="$REPO_ROOT/patches/systemui-a13"

TREE="${ANDROID_BUILD_TOP:-}"
DRY_RUN=0
REVERSE=0
VERBOSE=0

usage() {
    sed -n '3,32p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [ $# -gt 0 ]; do
    case "$1" in
        --tree) TREE="${2:-}"; shift 2 ;;
        --tree=*) TREE="${1#--tree=}"; shift ;;
        --dry-run) DRY_RUN=1; shift ;;
        --reverse) REVERSE=1; shift ;;
        -v|--verbose) VERBOSE=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "error: unknown argument '$1'" >&2; usage >&2; exit 1 ;;
    esac
done

if [ -z "$TREE" ]; then
    echo "error: no tree given; pass --tree <android-source-root> or set ANDROID_BUILD_TOP" >&2
    exit 1
fi
TREE="$(cd "$TREE" 2>/dev/null && pwd)" || { echo "error: tree '$TREE' does not exist" >&2; exit 1; }
if [ ! -d "$TREE/frameworks/base" ]; then
    echo "error: '$TREE' does not look like an Android source root (missing frameworks/base)" >&2
    exit 1
fi

# Map an apply directory to "repo-top [--directory=rel]" so that git apply
# resolves paths relative to the git repository root (a repo checkout has
# frameworks/base as its own git repo, the AOSP monorepo has it as a subtree).
run_git_apply() {
    local dir="$1"; shift
    local top rel
    top="$(git -C "$dir" rev-parse --show-toplevel 2>/dev/null || true)"
    if [ -n "$top" ]; then
        rel="${dir#"$top"}"; rel="${rel#/}"
        if [ -n "$rel" ]; then
            git -C "$top" apply --directory="$rel" "$@"
        else
            git -C "$top" apply "$@"
        fi
    else
        ( cd "$dir" && git apply "$@" )
    fi
}

# Prints the files a patch touches (post-image paths, one per line).
patch_paths() {
    sed -n 's|^+++ b/||p' "$1" | grep -v '^/dev/null$' || true
}

# Copies the touched files of a patch from the real tree into the overlay.
overlay_copy() {
    local patch="$1" ovl="$2" base="$3" p
    while IFS= read -r p; do
        [ -n "$p" ] || continue
        if [ -f "$base/$p" ]; then
            mkdir -p "$ovl/$(dirname "$p")"
            cp -p "$base/$p" "$ovl/$p"
        fi
    done < <(patch_paths "$patch")
}

ordered_patches() {
    # Framework first (Settings keys/constants matter for compilation), then
    # SystemUI 0001 -> 0002 -> 0003. `ls` sorts the 000N prefixes correctly.
    local p
    for p in "$FW_DIR"/[0-9][0-9][0-9][0-9]-*.patch; do [ -e "$p" ] && echo "framework|$p"; done
    for p in "$SU_DIR"/[0-9][0-9][0-9][0-9]-*.patch; do [ -e "$p" ] && echo "systemui|$p"; done
}

apply_root() {
    case "$1" in
        framework) echo "$TREE" ;;
        systemui) echo "$TREE/frameworks/base" ;;
        *) echo "internal error: bad set '$1'" >&2; exit 1 ;;
    esac
}

fw_list=(); su_list=()
while IFS='|' read -r set p; do
    if [ "$set" = framework ]; then fw_list+=("$p"); else su_list+=("$p"); fi
done < <(ordered_patches)

# Emits "path|post-image-blob-prefix" for every file section of a patch.
# git diff records the post-image blob hash in the `index old..new` line, which
# lets us detect "already applied" exactly, even when a later patch (e.g. 0002)
# edits a file created by an earlier one (0001).
patch_post_hashes() {
    awk '
        /^diff --git / { pending = "" }
        /^index / { d = index($2, ".."); pending = substr($2, d + 2) }
        /^\+\+\+ b\// { if (pending != "") { print substr($0, 7) "|" pending; pending = "" } }
    ' "$1"
}

# True when patches i..end of a set have already been applied: every file they
# touch has the post-image content of the last patch in the suffix touching it.
suffix_already_applied() { # set, array-name, i
    local set="$1" aname="$2" i="$3"
    local -n arr="$aname"
    local j path h actual file base
    declare -A want=()
    for (( j=i; j<${#arr[@]}; j++ )); do
        while IFS='|' read -r path h; do
            [ -n "$path" ] && want["$path"]="$h"
        done < <(patch_post_hashes "${arr[$j]}")
    done
    for path in "${!want[@]}"; do
        if [ "$set" = framework ]; then base="$TREE"; else base="$TREE/frameworks/base"; fi
        file="$base/$path"
        [ -f "$file" ] || return 1
        actual="$(git hash-object "$file")"
        case "$actual" in
            "${want[$path]}"*) ;;
            *) return 1 ;;
        esac
    done
    return 0
}

echo "AOS patches for AOSP 13 (android-13.0.0_r83)"
echo "  tree        : $TREE"
echo "  framework   : $FW_DIR (apply from source root)"
echo "  systemui    : $SU_DIR (apply from \$TREE/frameworks/base)"
echo "  mode        : $( [ "$DRY_RUN" = 1 ] && echo 'dry-run' || ( [ "$REVERSE" = 1 ] && echo 'reverse' || echo 'apply' ) )"
echo

# ---------------------------------------------------------------------------
# Dry-run: simulate the complete chain on an overlay of the touched files.
# ---------------------------------------------------------------------------
if [ "$DRY_RUN" = 1 ]; then
    if suffix_already_applied framework fw_list 0 && suffix_already_applied systemui su_list 0; then
        echo "All patches are already applied to this tree; nothing would change."
        exit 0
    fi
    OVL="$(mktemp -d "${TMPDIR:-/tmp}/aos-a13-overlay.XXXXXX")"
    trap 'rm -rf "$OVL"' EXIT
    mkdir -p "$OVL/frameworks/base"
    # Copy the union of files touched by all patches, framework and systemui.
    while IFS='|' read -r set p; do
        if [ "$set" = framework ]; then
            overlay_copy "$p" "$OVL" "$TREE"
        else
            overlay_copy "$p" "$OVL/frameworks/base" "$TREE/frameworks/base"
        fi
    done < <(ordered_patches)
    git -C "$OVL" init -q
    git -C "$OVL" config user.email aos@example.invalid
    git -C "$OVL" config user.name aos-dry-run
    git -C "$OVL" add -A
    git -C "$OVL" commit -qm overlay

    rc=0
    while IFS='|' read -r set p; do
        name="$(basename "$p")"
        root="$OVL"
        [ "$set" = systemui ] && root="$OVL/frameworks/base"
        if run_git_apply "$root" --check "$p" 2>"$OVL/.err"; then
            echo "  CHECK OK   [$set] $name"
            run_git_apply "$root" "$p" >/dev/null 2>&1 || { echo "  SIM FAIL  $name"; rc=2; break; }
        else
            echo "  CHECK FAIL [$set] $name"
            sed 's/^/               /' "$OVL/.err" | head -8
            rc=2
            break
        fi
    done < <(ordered_patches)
    echo
    [ "$rc" = 0 ] && echo "DRY-RUN: cumulative chain applies cleanly (no files were modified)." \
                  || echo "DRY-RUN: chain does NOT apply cleanly on this tree."
    exit "$rc"
fi

# ---------------------------------------------------------------------------
# Apply / reverse
# ---------------------------------------------------------------------------
rc=0

do_apply() { # set, patch
    local set="$1" p="$2" root
    root="$(apply_root "$set")"
    if [ "$VERBOSE" = 1 ]; then run_git_apply "$root" "$p"; else run_git_apply "$root" "$p" >/dev/null 2>&1; fi
}

do_reverse() { # set, patch
    local set="$1" p="$2" root
    root="$(apply_root "$set")"
    if [ "$VERBOSE" = 1 ]; then run_git_apply "$root" -R "$p"; else run_git_apply "$root" -R "$p" >/dev/null 2>&1; fi
}

# Emits "path|pre-image-blob-prefix" for modified files of a patch.
patch_pre_hashes() {
    awk '
        /^index / { d = index($2, ".."); pending = substr($2, 1, d - 1) }
        /^--- a\// { if (pending != "") { print substr($0, 7) "|" pending; pending = "" } }
    ' "$1"
}

# True when the *first* patch of a set is not applied: its modified files still
# have their pre-image content and the files it creates do not exist yet.
first_patch_not_applied() { # set, array-name
    local set="$1" aname="$2"
    local -n arr="$aname"
    local p="${arr[0]}" path h actual file base
    [ -n "$p" ] || return 1
    if [ "$set" = framework ]; then base="$TREE"; else base="$TREE/frameworks/base"; fi
    while IFS='|' read -r path h; do
        [ -n "$path" ] || continue
        file="$base/$path"
        [ -f "$file" ] || return 1
        actual="$(git hash-object "$file")"
        case "$actual" in
            "$h"*) ;;
            *) return 1 ;;
        esac
    done < <(patch_pre_hashes "$p")
    # Files created by the patch must not exist.
    while IFS= read -r path; do
        [ -n "$path" ] || continue
        [ -e "$base/$path" ] && return 1
    done < <(patch_new_paths "$p")
    return 0
}

# Emits paths that a patch creates (--- /dev/null sections).
patch_new_paths() {
    awk '
        /^--- \/dev\/null/ { is_new = 1; next }
        /^\+\+\+ b\// { if (is_new) { print substr($0, 7); is_new = 0 } }
        /^diff --git / { is_new = 0 }
    ' "$1"
}

process_group() { # set, array-name
    local set="$1" aname="$2"
    local -n arr="$aname"
    local i p name skipped
    for (( i=0; i<${#arr[@]}; i++ )); do
        p="${arr[$i]}"; name="$(basename "$p")"
        local root; root="$(apply_root "$set")"
        if [ "$REVERSE" = 1 ]; then
            if run_git_apply "$root" --check -R "$p" 2>/dev/null; then
                do_reverse "$set" "$p"; echo "  REVERSED   [$set] $name"
            elif run_git_apply "$root" --check "$p" 2>/dev/null; then
                echo "  SKIP       [$set] $name (not applied)"
            elif first_patch_not_applied "$set" "$aname"; then
                for (( skipped=i; skipped<${#arr[@]}; skipped++ )); do
                    echo "  SKIP       [$set] $(basename "${arr[$skipped]}") (not applied)"
                done
                break
            else
                echo "  ERROR      [$set] $name (neither applied nor reversible)" >&2
                rc=2
            fi
        else
            if run_git_apply "$root" --check -R "$p" 2>/dev/null; then
                echo "  SKIP       [$set] $name (already applied)"
            elif run_git_apply "$root" --check "$p" 2>/dev/null; then
                do_apply "$set" "$p"; echo "  APPLIED    [$set] $name"
            elif suffix_already_applied "$set" "$aname" "$i"; then
                for (( skipped=i; skipped<${#arr[@]}; skipped++ )); do
                    echo "  SKIP       [$set] $(basename "${arr[$skipped]}") (already applied)"
                done
                break
            else
                echo "  ERROR      [$set] $name (does not apply; context changed or wrong tree)" >&2
                rc=2
            fi
        fi
    done
}

if [ "$REVERSE" = 1 ]; then
    # Reverse set order (SystemUI last-applied first) and reverse each list.
    rev_su=(); for (( k=${#su_list[@]}-1; k>=0; k-- )); do rev_su+=("${su_list[$k]}"); done
    su_list=("${rev_su[@]}")
    rev_fw=(); for (( k=${#fw_list[@]}-1; k>=0; k-- )); do rev_fw+=("${fw_list[$k]}"); done
    fw_list=("${rev_fw[@]}")
    process_group systemui su_list
    process_group framework fw_list
else
    process_group framework fw_list
    process_group systemui su_list
fi

echo
if [ "$rc" = 0 ]; then
    if [ "$REVERSE" = 1 ]; then echo "Done. AOS AOSP 13 patches reversed."; else echo "Done. AOS AOSP 13 patches applied."; fi
else
    echo "One or more patches failed; tree is partially modified. Use --reverse or git to roll back." >&2
fi
exit "$rc"
