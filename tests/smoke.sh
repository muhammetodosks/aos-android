#!/usr/bin/env bash
# AOS headless smoke test.
#
# Boots the dedicated aos_qa AVD (android-30 / aosp_atd / x86_64) headless,
# waits for sys.boot_completed=1 and checks the basic Android runtime surface.
# Every run writes tests/results/smoke-<timestamp>.log and always tries to shut
# the emulator down through an EXIT/INT/TERM trap.
#
# Exit codes: 0 = PASS, 1 = FAIL, 2 = BLOCKED (environment, e.g. low RAM or boot timeout).
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SDK="${ANDROID_SDK_ROOT:-/home/mami/android-sdk-local}"
EMULATOR="${EMULATOR:-$SDK/emulator/emulator}"
ADB="${ADB:-$SDK/platform-tools/adb}"
AVDMANAGER="${AVDMANAGER:-$HOME/android-sdk/cmdline-tools/latest/bin/avdmanager}"
AVD="${AOS_AVD:-aos_qa}"
PORT="${AOS_EMULATOR_PORT:-5556}"
SERIAL="emulator-$PORT"
BOOT_TIMEOUT="${AOS_BOOT_TIMEOUT:-360}"   # seconds (task budget: 6 min)
MEM_MIN_MB="${AOS_MEM_MIN_MB:-2500}"
RESULT_DIR="$ROOT/tests/results"
TS="$(date +%Y%m%d-%H%M%S)"
LOG="$RESULT_DIR/smoke-$TS.log"
EMU_LOG="$RESULT_DIR/smoke-$TS-emulator.log"

mkdir -p "$RESULT_DIR"
# Mirror everything to the console and the result log.
exec > >(tee -a "$LOG") 2>&1

PASS=0
FAIL=0
SKIP=0
EMU_PID=""

log() { echo "[$(date +%H:%M:%S)] $*"; }

pass() { PASS=$((PASS + 1)); log "CHECK $1: PASS - $2"; }
fail() { FAIL=$((FAIL + 1)); log "CHECK $1: FAIL - $2"; }
skip() { SKIP=$((SKIP + 1)); log "CHECK $1: SKIP - $2"; }

adb_s() { "$ADB" -s "$SERIAL" shell "$@" 2>/dev/null | tr -d '\r'; }

shutdown_emulator() {
  # Only touch the dedicated aos_qa serial on our port.
  if "$ADB" -s "$SERIAL" get-state >/dev/null 2>&1; then
    log "Shutting down $SERIAL ..."
    "$ADB" -s "$SERIAL" emu kill >/dev/null 2>&1 || true
    for _ in $(seq 1 30); do
      "$ADB" -s "$SERIAL" get-state >/dev/null 2>&1 || break
      sleep 1
    done
  fi
  if [ -n "$EMU_PID" ] && kill -0 "$EMU_PID" 2>/dev/null; then
    kill "$EMU_PID" 2>/dev/null || true
    wait "$EMU_PID" 2>/dev/null || true
  fi
  log "Emulator shutdown complete."
}

cleanup() {
  local rc=$?
  trap - EXIT INT TERM
  shutdown_emulator
  exit "$rc"
}
trap cleanup EXIT INT TERM

log "AOS smoke test $TS"
log "repo=$ROOT"
log "sdk=$SDK avd=$AVD serial=$SERIAL"

# ---------------------------------------------------------------- RAM guard
mem_available_mb() {
  awk '/^MemAvailable:/ { printf "%d", $2 / 1024 }' /proc/meminfo
}

AVAIL="$(mem_available_mb)"
TRIES=0
while [ "${AVAIL:-0}" -le "$MEM_MIN_MB" ] && [ "$TRIES" -lt 5 ]; do
  TRIES=$((TRIES + 1))
  log "Low RAM: MemAvailable=${AVAIL}MB <= ${MEM_MIN_MB}MB (attempt $TRIES/5), waiting 60s ..."
  sleep 60
  AVAIL="$(mem_available_mb)"
done
if [ "${AVAIL:-0}" -le "$MEM_MIN_MB" ]; then
  log "BLOCKED: MemAvailable=${AVAIL}MB still <= ${MEM_MIN_MB}MB after 5 waits"
  log "SMOKE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
  log "RESULT: BLOCKED (insufficient RAM, no emulator started)"
  exit 2
fi
log "RAM OK: MemAvailable=${AVAIL}MB (> ${MEM_MIN_MB}MB)"

# ---------------------------------------------------------------- AVD
if "$EMULATOR" -list-avds 2>/dev/null | grep -qx "$AVD"; then
  log "AVD $AVD already exists, reusing (not modifying other AVDs)."
else
  log "Creating AVD $AVD from system-images;android-30;aosp_atd;x86_64 ..."
  if ! echo no | ANDROID_SDK_ROOT="$SDK" ANDROID_HOME="$SDK" \
      "$AVDMANAGER" create avd -n "$AVD" \
      -k "system-images;android-30;aosp_atd;x86_64" -d pixel >/dev/null 2>&1; then
    log "BLOCKED: avdmanager failed to create AVD $AVD"
    log "SMOKE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
    log "RESULT: BLOCKED (AVD creation failed)"
    exit 2
  fi
  log "AVD $AVD created."
fi

# ---------------------------------------------------------------- boot
if "$ADB" -s "$SERIAL" get-state 2>/dev/null | grep -q device; then
  log "$SERIAL already online, reusing it (it will still be shut down at exit)."
else
  log "Starting emulator: -memory 1024 -no-window -no-audio -gpu swiftshader_indirect"
  ANDROID_SDK_ROOT="$SDK" ANDROID_HOME="$SDK" \
    "$EMULATOR" -avd "$AVD" \
      -no-window -no-audio -gpu swiftshader_indirect \
      -memory 1024 -no-snapshot -no-boot-anim -port "$PORT" \
      >"$EMU_LOG" 2>&1 &
  EMU_PID=$!
  log "emulator pid=$EMU_PID log=$EMU_LOG"
fi

log "Waiting for adb device (timeout 60s) ..."
if ! timeout 60 "$ADB" -s "$SERIAL" wait-for-device >/dev/null 2>&1; then
  log "BLOCKED: device $SERIAL did not appear within 60s"
  [ -f "$EMU_LOG" ] && tail -20 "$EMU_LOG"
  log "SMOKE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
  log "RESULT: BLOCKED (emulator did not register with adb)"
  exit 2
fi

log "Waiting for sys.boot_completed=1 (timeout ${BOOT_TIMEOUT}s) ..."
BOOT_START=$SECONDS
BOOT_OK=0
while [ $((SECONDS - BOOT_START)) -lt "$BOOT_TIMEOUT" ]; do
  if [ "$(adb_s getprop sys.boot_completed)" = "1" ]; then
    BOOT_OK=1
    break
  fi
  if [ -n "$EMU_PID" ] && ! kill -0 "$EMU_PID" 2>/dev/null; then
    log "BLOCKED: emulator process exited during boot"
    [ -f "$EMU_LOG" ] && tail -30 "$EMU_LOG"
    log "SMOKE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
    log "RESULT: BLOCKED (emulator died during boot)"
    exit 2
  fi
  sleep 5
done

if [ "$BOOT_OK" -ne 1 ]; then
  log "BLOCKED: sys.boot_completed not 1 after ${BOOT_TIMEOUT}s"
  [ -f "$EMU_LOG" ] && tail -30 "$EMU_LOG"
  log "SMOKE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
  log "RESULT: BLOCKED (boot timeout)"
  exit 2
fi

BOOT_SECONDS=$((SECONDS - BOOT_START))
log "Boot completed in ${BOOT_SECONDS}s (sys.boot_completed=1)."

# ---------------------------------------------------------------- checks
log "---- boot evidence ----"
FINGERPRINT="$(adb_s getprop ro.build.fingerprint)"
MODEL="$(adb_s getprop ro.product.model)"
RELEASE="$(adb_s getprop ro.build.version.release)"
log "ro.build.fingerprint: ${FINGERPRINT:-<empty>}"
log "ro.product.model:     ${MODEL:-<empty>}"
log "ro.build.version.release: ${RELEASE:-<empty>}"

if [ -n "$FINGERPRINT" ] && [ -n "$MODEL" ] && [ -n "$RELEASE" ]; then
  pass "build-identity" "fingerprint/model/release non-empty"
else
  fail "build-identity" "one of fingerprint/model/release is empty"
fi

log "---- /proc/meminfo (head -3) ----"
MEMINFO="$(adb_s cat /proc/meminfo | head -3)"
echo "$MEMINFO"
if echo "$MEMINFO" | grep -q '^MemTotal:'; then
  pass "meminfo" "MemTotal present: $(echo "$MEMINFO" | awk '/^MemTotal:/ {print $2" "$3}')"
else
  fail "meminfo" "MemTotal not readable"
fi

log "---- SurfaceFlinger version (informational, may fail) ----"
SF_VERSION="$(adb_s dumpsys SurfaceFlinger --version | head -5)"
if [ -n "$SF_VERSION" ]; then
  echo "$SF_VERSION"
  log "CHECK surfaceflinger: INFO - SurfaceFlinger responded"
else
  log "CHECK surfaceflinger: INFO - dumpsys SurfaceFlinger --version returned nothing (allowed)"
fi

log "---- package manager ----"
PKG_COUNT="$(adb_s cmd package list packages | sed '/^$/d' | wc -l)"
log "package count: $PKG_COUNT"
if [ "${PKG_COUNT:-0}" -gt 100 ]; then
  pass "package-manager" "cmd package list packages returned $PKG_COUNT packages (> 100)"
else
  fail "package-manager" "package count $PKG_COUNT is not > 100"
fi

log "---- SystemUI ----"
SYSUI_PID="$(adb_s pidof com.android.systemui)"
SYSUI_PKG="$(adb_s cmd package list packages | grep -x 'package:com.android.systemui' || true)"
if [ -n "$SYSUI_PID" ]; then
  pass "systemui" "com.android.systemui running, pid=$SYSUI_PID"
elif [ -z "$SYSUI_PKG" ]; then
  # The mandatory AOSP ATD (Automated Test Device) image ships without the
  # real SystemUI package; it uses com.android.fakesystemapp instead. Report
  # this explicitly instead of pretending the check passed.
  FAKE_UI="$(adb_s pidof com.android.fakesystemapp)"
  skip "systemui" "com.android.systemui is not installed on this ATD image (fakesystemapp pid=${FAKE_UI:-none}); use a non-ATD image for real SystemUI verification"
else
  fail "systemui" "com.android.systemui package present but process not running"
fi

log "---- screen brightness ----"
BRIGHTNESS="$(adb_s settings get system screen_brightness)"
log "screen_brightness: ${BRIGHTNESS:-<empty>}"
if [ -n "$BRIGHTNESS" ] && [ "$BRIGHTNESS" != "null" ]; then
  pass "settings-brightness" "screen_brightness=$BRIGHTNESS"
else
  fail "settings-brightness" "screen_brightness is '${BRIGHTNESS:-<empty>}'"
fi

# ---------------------------------------------------------------- summary
if [ "$FAIL" -eq 0 ]; then
  RESULT="PASS"
  RC=0
else
  RESULT="FAIL"
  RC=1
fi

log "---- summary ----"
log "boot: ${BOOT_SECONDS}s  packages: ${PKG_COUNT}  fingerprint: ${FINGERPRINT}"
log "SMOKE SUMMARY PASS=$PASS FAIL=$FAIL SKIP=$SKIP"
log "RESULT: $RESULT"
log "LOG: $LOG"
exit "$RC"
