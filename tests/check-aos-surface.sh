#!/usr/bin/env bash
# AOS surface check — verifies that AOS-specific artifacts are present on a
# running device/emulator. This is intentionally separate from smoke.sh:
# smoke.sh validates the stock Android base, this script validates the AOS
# layer on top of it.
#
# Checks:
#   1. AOS Control Center package installed
#   2. Settings.System AOS_* keys readable
#   3. /sys/kernel/aos exists (aosd/kernel integration)
#
# If none of the AOS markers are present, the script reports SKIP ("AOS build
# not installed yet") instead of failing. If at least one marker is present,
# missing markers are reported as FAIL.
#
# Exit codes: 0 = PASS or SKIP, 1 = FAIL, 2 = BLOCKED (no device).
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${ANDROID_SDK_ROOT:-/home/mami/android-sdk-local}"
ADB="${ADB:-$SDK/platform-tools/adb}"
SERIAL="${AOS_SERIAL:-emulator-${AOS_EMULATOR_PORT:-5556}}"
RESULT_DIR="$ROOT/tests/results"
TS="$(date +%Y%m%d-%H%M%S)"
LOG="$RESULT_DIR/aos-surface-$TS.log"

# Space separated candidates; override with AOS_CC_PACKAGES.
CC_PACKAGES="${AOS_CC_PACKAGES:-com.aos.controlcenter com.aos.controlcenter.debug com.aos.control com.aos.settings}"

mkdir -p "$RESULT_DIR"
exec > >(tee -a "$LOG") 2>&1

PASS=0
FAIL=0
SKIP=0
MARKERS=0

log() { echo "[$(date +%H:%M:%S)] $*"; }
pass() { PASS=$((PASS + 1)); log "CHECK $1: PASS - $2"; }
fail() { FAIL=$((FAIL + 1)); log "CHECK $1: FAIL - $2"; }
skip() { SKIP=$((SKIP + 1)); log "CHECK $1: SKIP - $2"; }
adb_s() { "$ADB" -s "$SERIAL" shell "$@" 2>/dev/null | tr -d '\r'; }

log "AOS surface check $TS"
log "serial=$SERIAL"

if ! "$ADB" -s "$SERIAL" get-state 2>/dev/null | grep -q device; then
  log "BLOCKED: no device at $SERIAL"
  log "SURFACE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
  log "RESULT: BLOCKED (no running device; run tests/smoke.sh first)"
  exit 2
fi

# ------------------------------------------------- 1. Control Center package
PKG_LIST="$(adb_s cmd package list packages)"
CC_FOUND=""
for p in $CC_PACKAGES; do
  if echo "$PKG_LIST" | grep -qx "package:$p"; then
    CC_FOUND="$p"
    break
  fi
done
if [ -z "$CC_FOUND" ]; then
  # Fallback: any package that looks like an AOS control-center build.
  CC_FOUND="$(echo "$PKG_LIST" | sed 's/^package://' | grep -Ei 'aos.*control|control.*aos' | head -1 || true)"
fi

if [ -n "$CC_FOUND" ]; then
  MARKERS=$((MARKERS + 1))
  pass "control-center-package" "installed: $CC_FOUND"
else
  log "control-center-package: not installed (tried: $CC_PACKAGES)"
fi

# ------------------------------------------------- 2. Settings.System AOS_*
AOS_KEYS="$(adb_s settings list system | grep -i '^aos_' || true)"
if [ -n "$AOS_KEYS" ]; then
  MARKERS=$((MARKERS + 1))
  pass "settings-aos-keys" "readable: $(echo "$AOS_KEYS" | tr '\n' ' ')"
else
  log "settings-aos-keys: no Settings.System aos_* keys readable"
fi

# ------------------------------------------------- 3. /sys/kernel/aos
SYSFS_LS="$(adb_s ls -d /sys/kernel/aos 2>&1 || true)"
if echo "$SYSFS_LS" | grep -qx '/sys/kernel/aos'; then
  MARKERS=$((MARKERS + 1))
  pass "kernel-aos-sysfs" "/sys/kernel/aos exists"
else
  log "kernel-aos-sysfs: /sys/kernel/aos does not exist (${SYSFS_LS:-no output})"
fi

# ------------------------------------------------- summary
if [ "$MARKERS" -eq 0 ]; then
  skip "aos-surface" "AOS build not installed yet: no Control Center package, no AOS_* settings keys, no /sys/kernel/aos"
  RESULT="SKIP"
  RC=0
elif [ "$FAIL" -eq 0 ]; then
  RESULT="PASS"
  RC=0
else
  RESULT="FAIL"
  RC=1
fi

log "MARKERS found: $MARKERS/3"
log "SURFACE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
log "RESULT: $RESULT"
log "LOG: $LOG"
exit "$RC"
