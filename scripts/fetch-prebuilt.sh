#!/usr/bin/env bash
#
# AOS prebuilt base preparation.
#
# The local machine cannot build AOSP (docs/CONSTRAINTS.md), so the emulator
# runs an official prebuilt image instead:
#
#   ~/android-sdk-local/system-images/android-30/aosp_atd/x86_64
#       system.img  vendor.img  ramdisk.img  kernel-ranchu
#
# This script:
#   1. locates that directory (AOS_PREBUILT_DIR overrides the default),
#   2. verifies the required files exist and have sane sizes,
#   3. writes releases/prebuilt-manifest.txt (sizes + sha256, unless --no-hash),
#   4. optionally downloads an official Android-x86 / LineageOS GSI to
#      releases/ when AOS_PREBUILT_URL is set.
#
# It is offline-safe: a missing image or a failed download is a WARN and
# exits 0, so CI/scripts can continue. Use --strict to turn that into exit 1.
#
# Usage:
#   scripts/fetch-prebuilt.sh [--strict] [--no-hash]
#   AOS_PREBUILT_URL=https://... scripts/fetch-prebuilt.sh
#
set -uo pipefail

ROOT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
RELEASES_DIR="$ROOT_DIR/releases"
PREBUILT_DIR=${AOS_PREBUILT_DIR:-$HOME/android-sdk-local/system-images/android-30/aosp_atd/x86_64}
STRICT=0
DO_HASH=1

for arg in "$@"; do
    case "$arg" in
        --strict) STRICT=1 ;;
        --no-hash) DO_HASH=0 ;;
        -h|--help) sed -n '2,28p' "$0"; exit 0 ;;
        *) echo "fetch-prebuilt: unknown argument: $arg" >&2; exit 2 ;;
    esac
done

mkdir -p "$RELEASES_DIR"

FAIL=0
WARN=0
say()  { printf '%s\n' "$*"; }
ok()   { printf '[ OK ] %s\n' "$*"; }
warn() { printf '[WARN] %s\n' "$*"; WARN=$((WARN + 1)); }
bad()  { printf '[FAIL] %s\n' "$*"; FAIL=$((FAIL + 1)); }

# Required file -> minimum acceptable size in MiB (guards truncated downloads).
required_files=(system.img vendor.img ramdisk.img kernel-ranchu)
min_size_system=500
min_size_vendor=20
min_size_ramdisk=1
min_size_kernel=1

size_mib() {
    # GNU stat; fall back to wc on non-GNU systems.
    local bytes
    bytes=$(stat -c %s "$1" 2>/dev/null || wc -c < "$1")
    echo $(( bytes / 1024 / 1024 ))
}

min_for() {
    case "$1" in
        system.img) echo "$min_size_system" ;;
        vendor.img) echo "$min_size_vendor" ;;
        ramdisk.img) echo "$min_size_ramdisk" ;;
        kernel-ranchu) echo "$min_size_kernel" ;;
        *) echo 1 ;;
    esac
}

say "AOS prebuilt base"
say "  source: $PREBUILT_DIR"
say

base_ready=1
manifest="$RELEASES_DIR/prebuilt-manifest.txt"

if [ ! -d "$PREBUILT_DIR" ]; then
    warn "prebuilt directory not found: $PREBUILT_DIR"
    base_ready=0
else
    : > "$manifest"
    {
        echo "# AOS prebuilt manifest"
        echo "# generated: $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
        echo "# source:    $PREBUILT_DIR"
        echo "# format: <sha256|unhashed> <bytes> <name>"
    } >> "$manifest"

    for f in "${required_files[@]}"; do
        path="$PREBUILT_DIR/$f"
        if [ ! -f "$path" ]; then
            bad "missing: $f"
            base_ready=0
            continue
        fi
        size=$(size_mib "$path")
        min=$(min_for "$f")
        if [ "$size" -lt "$min" ]; then
            bad "$f is only ${size} MiB (expected >= ${min} MiB) — truncated?"
            base_ready=0
            continue
        fi
        if [ "$DO_HASH" -eq 1 ]; then
            hash=$(sha256sum "$path" 2>/dev/null | awk '{ print $1 }')
        else
            hash="unhashed"
        fi
        bytes=$(stat -c %s "$path" 2>/dev/null || wc -c < "$path")
        printf '%s %s %s\n' "${hash:-unhashed}" "$bytes" "$f" >> "$manifest"
        ok "$(printf '%-14s %6s MiB  %s' "$f" "$size" "${hash:0:16}…")"
    done

    # Extra, informative files shipped with the ATD image.
    for extra in build.prop encryptionkey.img userdata.img; do
        [ -f "$PREBUILT_DIR/$extra" ] && ok "$(printf '%-14s %6s MiB (optional)' "$extra" "$(size_mib "$PREBUILT_DIR/$extra")")"
    done
fi

# ------------------------------------------------------------- download ----
URL=${AOS_PREBUILT_URL:-}
if [ -n "$URL" ]; then
    say
    say "Optional GSI download requested: $URL"
    name=${AOS_PREBUILT_NAME:-$(basename "${URL%%\?*}")}
    case "$name" in
        ""|"/"|".") name="aos-prebuilt-gsi.img" ;;
    esac
    dest="$RELEASES_DIR/$name"

    avail_kb=$(df -Pk "$RELEASES_DIR" | awk 'NR==2 { print $4 }')
    if [ "$avail_kb" -lt $((3 * 1024 * 1024)) ]; then
        warn "only $((avail_kb / 1024 / 1024)) GiB free in releases/ — skipping download"
    elif [ -f "$dest" ] && [ -s "$dest" ]; then
        ok "already present: $dest ($(size_mib "$dest") MiB) — not re-downloading"
    elif ! command -v curl >/dev/null 2>&1; then
        warn "curl not available — cannot download $URL"
    else
        tmp="$dest.part"
        say "downloading to $dest ..."
        if curl -fL --retry 3 --retry-delay 2 --connect-timeout 20 \
                --progress-bar -o "$tmp" "$URL"; then
            mv -f "$tmp" "$dest"
            ok "downloaded $(size_mib "$dest") MiB -> $dest"
            say "note: this is a raw GSI/ISO image; it is NOT flashed by this script."
        else
            rm -f "$tmp"
            warn "download failed (offline?) — continuing without $name"
        fi
    fi
else
    say
    say "AOS_PREBUILT_URL not set — skipping optional GSI download (offline-safe)."
fi

# --------------------------------------------------------------- summary ----
say
if [ "$base_ready" -eq 1 ]; then
    say "RESULT: prebuilt base READY — $PREBUILT_DIR"
    say "        manifest: $manifest"
    exit 0
fi

say "RESULT: prebuilt base INCOMPLETE (WARN) — set AOS_PREBUILT_DIR to a valid"
say "        android-30/aosp_atd/x86_64 image dir, or install it via sdkmanager:"
say "        sdkmanager 'system-images;android-30;aosp_atd;x86_64'"
if [ "$STRICT" -eq 1 ]; then
    exit 1
fi
# Offline-safe by default: an unusable base is a warning, not a hard failure.
exit 0
