#!/usr/bin/env bash
#
# AOS environment check.
#
# Prints one PASS / WARN / FAIL line per item with the measured numbers.
# Exit code: 0 if no FAIL, 1 if at least one FAIL.
#
# This script never modifies anything; it only reads /proc, df and --version.
#
# Thresholds reflect the AOS strategy (docs/CONSTRAINTS.md):
#   - local machine: prebuilt base + app only  -> 8 GB RAM / 4 threads is WARN
#   - full AOSP/LineageOS build: CI only        -> 16 GB+ RAM / 8+ threads
#
set -uo pipefail

ROOT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
DISK_PATH=${AOS_DISK_PATH:-$ROOT_DIR}

PASS_COUNT=0
WARN_COUNT=0
FAIL_COUNT=0

if [ -t 1 ]; then
    C_PASS=$'\033[32m'; C_WARN=$'\033[33m'; C_FAIL=$'\033[31m'; C_OFF=$'\033[0m'
else
    C_PASS=''; C_WARN=''; C_FAIL=''; C_OFF=''
fi

report() {
    # report <PASS|WARN|FAIL> <item> <detail>
    local status=$1 item=$2 detail=$3 color
    case "$status" in
        PASS) color=$C_PASS; PASS_COUNT=$((PASS_COUNT + 1)) ;;
        WARN) color=$C_WARN; WARN_COUNT=$((WARN_COUNT + 1)) ;;
        FAIL) color=$C_FAIL; FAIL_COUNT=$((FAIL_COUNT + 1)) ;;
        INFO) color='' ;;
    esac
    printf '%s[%-4s]%s %-12s %s\n' "$color" "$status" "$C_OFF" "$item" "$detail"
}

mib() { echo $(( $1 / 1024 )); }
gib() { awk -v k="$1" 'BEGIN { printf "%.1f", k / 1024 / 1024 }'; }

echo "AOS environment check"
echo "  date:    $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
echo "  host:    $(uname -srm)"
echo "  repo:    $ROOT_DIR"
echo

# ---------------------------------------------------------------- memory ----
if [ -r /proc/meminfo ]; then
    mem_total_kb=$(awk '/^MemTotal:/ { print $2 }' /proc/meminfo)
    mem_avail_kb=$(awk '/^MemAvailable:/ { print $2 }' /proc/meminfo)
    mem_total_mib=$(mib "$mem_total_kb")
    mem_avail_mib=$(mib "$mem_avail_kb")
    detail="$mem_total_mib MiB total ($(gib "$mem_total_kb") GiB), $mem_avail_mib MiB available"
    if [ "$mem_total_mib" -ge 15360 ]; then
        report PASS RAM "$detail — enough for a full build"
    elif [ "$mem_total_mib" -ge 7168 ]; then
        report WARN RAM "$detail — full AOSP build impossible here; prebuilt + CI strategy required"
    else
        report FAIL RAM "$detail — below the 7 GiB floor even for the app/emulator workflow"
    fi

    swap_total_kb=$(awk '/^SwapTotal:/ { print $2 }' /proc/meminfo)
    if [ "${swap_total_kb:-0}" -gt 0 ]; then
        report PASS Swap "$(mib "$swap_total_kb") MiB — swap present but not a build substitute"
    else
        report WARN Swap "no swap configured"
    fi
else
    report FAIL RAM "/proc/meminfo not readable"
fi

# ----------------------------------------------------------------- cores ----
if command -v nproc >/dev/null 2>&1; then
    cores=$(nproc)
else
    cores=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 0)
fi
if [ "$cores" -ge 8 ]; then
    report PASS Cores "$cores logical cores — CI-class build parallelism"
elif [ "$cores" -ge 4 ]; then
    report WARN Cores "$cores logical cores — fine for -j2 app builds, too slow for full AOSP"
else
    report FAIL Cores "$cores logical core(s) — not enough to build anything meaningful"
fi

# ------------------------------------------------------------------ disk ----
if [ -d "$DISK_PATH" ]; then
    # df -Pk is POSIX and reported in 1K blocks.
    disk_avail_kb=$(df -Pk "$DISK_PATH" | awk 'NR==2 { print $4 }')
    disk_total_kb=$(df -Pk "$DISK_PATH" | awk 'NR==2 { print $2 }')
    disk_avail_gib=$(gib "$disk_avail_kb")
    disk_total_gib=$(gib "$disk_total_kb")
    detail="$disk_avail_gib GiB free of $disk_total_gib GiB on $(df -P "$DISK_PATH" | awk 'NR==2 { print $6 }')"
    if [ "$disk_avail_kb" -ge $((150 * 1024 * 1024)) ]; then
        report PASS Disk "$detail — enough for a full AOSP out/ tree"
    elif [ "$disk_avail_kb" -ge $((20 * 1024 * 1024)) ]; then
        report WARN Disk "$detail — enough for prebuilt images + APK, not a full build"
    else
        report FAIL Disk "$detail — below 20 GiB, clean up before continuing"
    fi

    # Secondary disk (if it exists) is where large AOSP checkouts should live.
    for alt in /mnt/anka "$HOME"; do
        [ "$alt" = "$DISK_PATH" ] && continue
        [ -d "$alt" ] || continue
        alt_avail_kb=$(df -Pk "$alt" | awk 'NR==2 { print $4 }')
        report INFO "$alt" "$(gib "$alt_avail_kb") GiB free — candidate for AOSP checkout"
        break
    done
else
    report FAIL Disk "path does not exist: $DISK_PATH"
fi

# ------------------------------------------------------------------ java ----
java_out=$(java -version 2>&1 || true)
if command -v java >/dev/null 2>&1; then
    java_ver=$(printf '%s\n' "$java_out" | awk -F'"' '/version/ { print $2; exit }')
    java_major=$(printf '%s' "$java_ver" | awk -F. '{ if ($1 == 1) print $2; else print $1 }')
    if [ "${java_major:-0}" -ge 17 ]; then
        report PASS Java "OpenJDK $java_ver — LineageOS 21 expects JDK 17"
    elif [ "${java_major:-0}" -ge 11 ]; then
        report WARN Java "Java $java_ver — JDK 17 required for LineageOS 21"
    else
        report FAIL Java "Java ${java_ver:-unknown} — JDK 17 required"
    fi
else
    report FAIL Java "java not found in PATH"
fi

# ------------------------------------------------------------------- git ----
if command -v git >/dev/null 2>&1; then
    git_ver=$(git --version | awk '{ print $3 }')
    report PASS Git "$git_ver"
else
    report FAIL Git "git not found in PATH"
fi

# ------------------------------------------------------------------ repo ----
if command -v repo >/dev/null 2>&1; then
    repo_ver=$(repo --version 2>/dev/null | awk '/repo launcher version/ { print $4; exit }')
    report PASS Repo "${repo_ver:-unknown} at $(command -v repo) — used on CI / AOSP sync"
else
    report WARN Repo "not found — only needed for the CI full-build path"
fi

# ------------------------------------------------------------------- adb ----
if command -v adb >/dev/null 2>&1; then
    adb_ver=$(adb version 2>/dev/null | awk '/Android Debug Bridge version/ { print $5; exit }')
    adb_pt=$(adb version 2>/dev/null | awk '/^Version / { print $2; exit }')
    report PASS Adb "${adb_ver:-unknown} (platform-tools ${adb_pt:-?}) at $(command -v adb)"
else
    report FAIL Adb "adb not found in PATH"
fi

# -------------------------------------------------------------- emulator ----
EMU_BIN=${AOS_EMULATOR:-}
if [ -z "$EMU_BIN" ]; then
    if [ -x "${ANDROID_HOME:-$HOME/android-sdk-local}/emulator/emulator" ]; then
        EMU_BIN="${ANDROID_HOME:-$HOME/android-sdk-local}/emulator/emulator"
    else
        EMU_BIN=$(command -v emulator || true)
    fi
fi
if [ -n "$EMU_BIN" ] && [ -x "$EMU_BIN" ]; then
    emu_ver=$("$EMU_BIN" -version 2>/dev/null | awk 'NR==1 { print $4; exit }')
    avds=$("$EMU_BIN" -list-avds 2>/dev/null | grep -c . || true)
    if [ "${avds:-0}" -ge 1 ]; then
        report PASS Emulator "${emu_ver:-unknown} — $avds AVD(s) available"
    else
        report WARN Emulator "${emu_ver:-unknown} — binary present but no AVD defined"
    fi
else
    report FAIL Emulator "emulator binary not found"
fi

# ------------------------------------------------------- prebuilt images ----
PREBUILT_DIR=${AOS_PREBUILT_DIR:-$HOME/android-sdk-local/system-images/android-30/aosp_atd/x86_64}
missing=""
for f in system.img vendor.img ramdisk.img kernel-ranchu; do
    [ -f "$PREBUILT_DIR/$f" ] || missing="$missing $f"
done
if [ -z "$missing" ]; then
    report PASS Prebuilt "ATD images found in $PREBUILT_DIR"
else
    report WARN Prebuilt "missing in $PREBUILT_DIR:$missing — run scripts/fetch-prebuilt.sh"
fi

# ------------------------------------------------------------------ KVM ----
if [ -e /dev/kvm ]; then
    if [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
        report PASS KVM "/dev/kvm accessible — emulator can use hardware acceleration"
    else
        report WARN KVM "/dev/kvm exists but is not RW for $(id -un) — add user to kvm group"
    fi
else
    report WARN KVM "/dev/kvm missing — emulator will be extremely slow or refuse to boot"
fi

# ---------------------------------------------------------------- summary ----
echo
echo "RESULT: $PASS_COUNT PASS, $WARN_COUNT WARN, $FAIL_COUNT FAIL"
if [ "$FAIL_COUNT" -gt 0 ]; then
    echo "env-check: FAIL — fix the items above before building."
    exit 1
fi
if [ "$WARN_COUNT" -gt 0 ]; then
    echo "env-check: OK with warnings — WARN is expected on the 8 GB local machine."
else
    echo "env-check: OK — all checks passed."
fi
exit 0
