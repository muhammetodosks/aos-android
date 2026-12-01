#!/usr/bin/env bash
#
# Build the AOS Control Center APK on the 8 GB local machine.
#
# The APK is the only artifact that can be built locally (see
# docs/CONSTRAINTS.md). Gradle is constrained so it cannot OOM the box:
#
#   --max-workers=2                 two worker threads, not four
#   --no-daemon                     no background Gradle daemon holding RAM
#   -Dorg.gradle.jvmargs=-Xmx1536m  JVM heap cap
#   -Dorg.gradle.parallel=false     no parallel project execution
#
# Usage:
#   scripts/build-app.sh                 # assembleDebug
#   scripts/build-app.sh --clean         # clean, then assembleDebug
#   AOS_GRADLE_TASK=assembleRelease scripts/build-app.sh
#   scripts/build-app.sh -- --stacktrace # args after -- go to Gradle
#
# Output: apps/aos-control-center/build/outputs/apk/**/*.apk
#         copied to releases/AOS-Control-Center.apk
#
set -uo pipefail

ROOT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
APP_DIR="$ROOT_DIR/apps/aos-control-center"
RELEASES_DIR="$ROOT_DIR/releases"
TASK=${AOS_GRADLE_TASK:-assembleDebug}
CLEAN=0
GRADLE_EXTRA=()

while [ $# -gt 0 ]; do
    case "$1" in
        --clean) CLEAN=1 ;;
        --) shift; GRADLE_EXTRA=("$@"); break ;;
        -h|--help) sed -n '2,23p' "$0"; exit 0 ;;
        *) echo "build-app: unknown argument: $1 (use -- before Gradle args)" >&2; exit 2 ;;
    esac
    shift
done

say() { printf '%s\n' "$*"; }
die() { printf 'build-app: ERROR: %s\n' "$*" >&2; exit 1; }

say "AOS Control Center build"
say "  project: $APP_DIR"
say "  task:    $TASK"

[ -d "$APP_DIR" ] || die "apps/aos-control-center not found — the app project must exist first"
[ -f "$APP_DIR/build.gradle.kts" ] || [ -f "$APP_DIR/build.gradle" ] || die "no build.gradle(.kts) in $APP_DIR"

command -v java >/dev/null 2>&1 || die "java not found in PATH (JDK 17 required)"
java_major=$(java -version 2>&1 | awk -F'"' '/version/ { print $2; exit }' | awk -F. '{ if ($1 == 1) print $2; else print $1 }')
[ "${java_major:-0}" -ge 17 ] || die "JDK ${java_major:-?} found; JDK 17 required"

# Keep Gradle away from the system SDK unless already configured.
if [ -z "${ANDROID_HOME:-}" ] && [ -z "${ANDROID_SDK_ROOT:-}" ]; then
    if [ -d "$HOME/android-sdk-local" ]; then
        export ANDROID_HOME="$HOME/android-sdk-local"
        say "  sdk:     $ANDROID_HOME (auto-detected)"
    fi
fi

# ---- pick the Gradle entry point -------------------------------------------
GRADLE_CMD=()
if [ -x "$APP_DIR/gradlew" ]; then
    GRADLE_CMD=("$APP_DIR/gradlew")
elif [ -f "$APP_DIR/gradlew" ]; then
    GRADLE_CMD=(bash "$APP_DIR/gradlew")
elif command -v gradle >/dev/null 2>&1; then
    GRADLE_CMD=(gradle)
else
    die "no Gradle wrapper in $APP_DIR and no 'gradle' in PATH"
fi

LIMIT_ARGS=(
    --max-workers=2
    --no-daemon
    -Dorg.gradle.jvmargs=-Xmx1536m
    -Dorg.gradle.parallel=false
)
export GRADLE_OPTS="${GRADLE_OPTS:-} -Dorg.gradle.jvmargs=-Xmx1536m -Dfile.encoding=UTF-8"
export JAVA_TOOL_OPTIONS="${JAVA_TOOL_OPTIONS:-} -Dfile.encoding=UTF-8"

mkdir -p "$RELEASES_DIR"
rm -f "$RELEASES_DIR/AOS-Control-Center.apk"

cd "$APP_DIR" || die "cannot cd to $APP_DIR"

if [ "$CLEAN" -eq 1 ]; then
    say
    say "==> ${GRADLE_CMD[*]} clean ${LIMIT_ARGS[*]}"
    "${GRADLE_CMD[@]}" clean "${LIMIT_ARGS[@]}" || die "gradle clean failed"
fi

say
say "==> ${GRADLE_CMD[*]} $TASK ${LIMIT_ARGS[*]}"
if ! "${GRADLE_CMD[@]}" "$TASK" "${LIMIT_ARGS[@]}" "${GRADLE_EXTRA[@]}"; then
    die "gradle $TASK failed (no APK produced)"
fi

# ---- locate and publish the APK -------------------------------------------
apk=$(find "$APP_DIR" -path '*/build/outputs/apk/*' -type f -name '*.apk' -printf '%T@ %p\n' 2>/dev/null \
        | sort -nr | head -n 1 | cut -d' ' -f2-)
if [ -z "$apk" ] || [ ! -f "$apk" ]; then
    die "gradle succeeded but no .apk found under $APP_DIR/build/outputs/apk"
fi

if command -v unzip >/dev/null 2>&1; then
    unzip -tq "$apk" >/dev/null 2>&1 || die "APK is corrupt (unzip -t failed): $apk"
fi

cp -f "$apk" "$RELEASES_DIR/AOS-Control-Center.apk"
size=$(stat -c %s "$apk" 2>/dev/null || wc -c < "$apk")
hash=$(sha256sum "$apk" 2>/dev/null | awk '{ print $1 }')

say
say "BUILD OK"
say "  apk:    $RELEASES_DIR/AOS-Control-Center.apk"
say "  size:   $size bytes"
say "  sha256: ${hash:-unavailable}"
say "  source: $apk"
exit 0
