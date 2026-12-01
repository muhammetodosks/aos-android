#!/usr/bin/env bash
#
# Boot the AOS emulator target headless and verify it comes up.
#
# Uses the prebuilt android-30 aosp_atd x86_64 image (no local AOSP build),
# with memory capped so it runs alongside the rest of the tooling:
#
#   -memory 1536  -no-window  -gpu swiftshader_indirect
#
# Waits for sys.boot_completed=1 over adb, prints ro.build.fingerprint, then
# shuts the emulator down on exit (trap). Reuses an already-booted emulator on
# the same port instead of starting a second one.
#
# Env:
#   AOS_AVD          AVD name (default: MusicKingATD if present, else first AVD)
#   AOS_EMU_PORT     emulator port (default 5554)
#   AOS_EMU_MEMORY   RAM in MiB (default 1536)
#   AOS_BOOT_TIMEOUT seconds to wait for boot_completed (default 300)
#   AOS_KEEP_RUNNING 1 = leave the emulator running after the check
#
# Usage: scripts/run-emulator.sh
#
set -uo pipefail

ROOT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
RELEASES_DIR="$ROOT_DIR/releases"
PORT=${AOS_EMU_PORT:-5554}
MEMORY=${AOS_EMU_MEMORY:-1536}
TIMEOUT=${AOS_BOOT_TIMEOUT:-300}
KEEP=${AOS_KEEP_RUNNING:-0}
SERIAL="emulator-$PORT"
LOG_FILE="$RELEASES_DIR/emulator-$PORT.log"

say() { printf '%s\n' "$*"; }
die() { printf 'run-emulator: ERROR: %s\n' "$*" >&2; exit 1; }

mkdir -p "$RELEASES_DIR"

ADB=${ADB:-adb}
command -v "$ADB" >/dev/null 2>&1 || die "adb not found in PATH"

EMU_BIN=${AOS_EMULATOR:-}
if [ -z "$EMU_BIN" ]; then
    if [ -x "${ANDROID_HOME:-$HOME/android-sdk-local}/emulator/emulator" ]; then
        EMU_BIN="${ANDROID_HOME:-$HOME/android-sdk-local}/emulator/emulator"
    else
        EMU_BIN=$(command -v emulator || true)
    fi
fi
[ -n "$EMU_BIN" ] || die "emulator binary not found (set AOS_EMULATOR)"
if [ ! -x "$EMU_BIN" ]; then
    die "emulator binary is not executable: $EMU_BIN"
fi

# ---- choose an AVD ---------------------------------------------------------
avds=$("$EMU_BIN" -list-avds 2>/dev/null)
[ -n "$avds" ] || die "no AVDs defined (create one or set AOS_AVD)"
AVD=${AOS_AVD:-}
if [ -z "$AVD" ]; then
    if printf '%s\n' "$avds" | grep -qx 'MusicKingATD'; then
        AVD=MusicKingATD
    else
        AVD=$(printf '%s\n' "$avds" | head -n 1)
    fi
fi
printf '%s\n' "$avds" | grep -qx "$AVD" \
    || die "AVD '$AVD' not found (available: $(printf '%s' "$avds" | tr '\n' ' '))"

say "AOS emulator boot"
say "  avd:    $AVD"
say "  serial: $SERIAL"
say "  memory: ${MEMORY} MiB"
say "  log:    $LOG_FILE"

# ---- reuse an already-booted instance -------------------------------------
if [ "$("$ADB" -s "$SERIAL" get-state 2>/dev/null | tr -d '\r\n')" = "device" ] \
   && [ "$("$ADB" -s "$SERIAL" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r\n')" = "1" ]; then
    say "  reusing running emulator (not started by this script; will not stop it)"
    STARTED=0
else
    # ---- start ------------------------------------------------------------
    : > "$LOG_FILE"
    say
    say "starting: $EMU_BIN -avd $AVD -port $PORT -no-window -no-audio -no-boot-anim \\"
    say "          -gpu swiftshader_indirect -memory $MEMORY -no-snapshot"
    "$EMU_BIN" -avd "$AVD" -port "$PORT" \
        -no-window -no-audio -no-boot-anim \
        -gpu swiftshader_indirect \
        -memory "$MEMORY" \
        -no-snapshot -no-snapshot-save \
        >>"$LOG_FILE" 2>&1 &
    EMU_PID=$!
    STARTED=1
fi

# Invoked indirectly via trap.
# shellcheck disable=SC2317
cleanup() {
    [ "${STARTED:-0}" -eq 1 ] || return 0
    [ "${KEEP:-0}" = "1" ] && { say "AOS_KEEP_RUNNING=1 — leaving $SERIAL up"; return 0; }
    say "shutting down $SERIAL ..."
    "$ADB" -s "$SERIAL" emu kill >/dev/null 2>&1 || true
    for _ in $(seq 1 20); do
        kill -0 "$EMU_PID" 2>/dev/null || break
        sleep 1
    done
    if kill -0 "$EMU_PID" 2>/dev/null; then
        kill "$EMU_PID" 2>/dev/null || true
        sleep 1
        kill -9 "$EMU_PID" 2>/dev/null || true
    fi
    wait "$EMU_PID" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

# ---- wait for boot --------------------------------------------------------
if [ "$STARTED" -eq 1 ]; then
    say
    say "waiting up to ${TIMEOUT}s for sys.boot_completed ..."
    booted=0
    for i in $(seq 1 "$TIMEOUT"); do
        if ! kill -0 "$EMU_PID" 2>/dev/null; then
            say "emulator process exited early; log tail:"
            tail -n 40 "$LOG_FILE" | sed 's/^/  | /'
            exit 1
        fi
        state=$("$ADB" -s "$SERIAL" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r\n')
        if [ "$state" = "1" ]; then
            booted=1
            say "boot_completed after ${i}s"
            break
        fi
        if [ $((i % 15)) -eq 0 ]; then
            say "  ... still booting (${i}s, state='${state:-offline}')"
        fi
        sleep 1
    done
    if [ "$booted" -ne 1 ]; then
        say "boot timed out after ${TIMEOUT}s; log tail:"
        tail -n 40 "$LOG_FILE" | sed 's/^/  | /'
        exit 1
    fi
fi

# ---- report ---------------------------------------------------------------
say
say "device state: $("$ADB" -s "$SERIAL" get-state 2>/dev/null | tr -d '\r\n')"
say "fingerprint:  $("$ADB" -s "$SERIAL" shell getprop ro.build.fingerprint 2>/dev/null | tr -d '\r\n')"
say "release:      $("$ADB" -s "$SERIAL" shell getprop ro.build.version.release 2>/dev/null | tr -d '\r\n') (SDK $("$ADB" -s "$SERIAL" shell getprop ro.build.version.sdk 2>/dev/null | tr -d '\r\n'))"
say "product:      $("$ADB" -s "$SERIAL" shell getprop ro.product.name 2>/dev/null | tr -d '\r\n')"
say "abi:          $("$ADB" -s "$SERIAL" shell getprop ro.product.cpu.abi 2>/dev/null | tr -d '\r\n')"
say
say "EMULATOR OK — $SERIAL"
exit 0
