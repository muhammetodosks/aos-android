# AOS Control Center

Android control panel for the AOS distribution: device identity, CPU governor and
per-core frequencies, memory/zRAM, power/thermal and an AIDL bridge to the future
`aosd` native daemon.

Kotlin, classic Views (no Compose), **zero external dependencies** (no AndroidX;
only framework APIs + Kotlin stdlib). This keeps the build light enough for the
7.7 GB / 4-thread development machine described in `docs/CONSTRAINTS.md`.

## Status

- Package: `dev.aos.controlcenter`
- Version: `0.1.0` (versionCode 1)
- minSdk 30, targetSdk 34, compileSdk 34
- Debug APK verified with `aapt`/`aapt2` and `apksigner` (see Evidence below).

## Requirements

- JDK 17 (`java -version` → 17.x)
- Android SDK with:
  - `platforms/android-34`
  - `build-tools/34.0.0`
  - `platform-tools` (optional, for `adb install`)
- Gradle 8.13 (the wrapper downloads/uses it; it is already in the local cache)
- AGP 8.7.3 + Kotlin 2.0.21 (resolved from the local Gradle cache)

Point Gradle at the SDK with `local.properties` (not committed):

```properties
sdk.dir=/home/mami/android-sdk-local
```

or export `ANDROID_HOME` / `ANDROID_SDK_ROOT`.

## Build (RAM-limited, single JVM)

`gradle.properties` already enforces the safe settings:

```properties
org.gradle.jvmargs=-Xmx1536m -XX:MaxMetaspaceSize=512m -Dfile.encoding=UTF-8
org.gradle.daemon=false
org.gradle.parallel=false
org.gradle.workers.max=2
kotlin.compiler.execution.strategy=in-process
android.useAndroidX=false
```

The Kotlin compiler runs **in-process** on purpose: a separate Kotlin daemon
would start a second JVM and double the memory pressure. Use `--no-daemon`
explicitly as well:

```bash
cd apps/aos-control-center
./gradlew :app:assembleDebug --max-workers=2 --no-daemon --console=plain
```

or use the repository-level wrapper, which also publishes the APK to
`releases/AOS-Control-Center.apk`:

```bash
scripts/build-app.sh            # incremental
scripts/build-app.sh --clean    # clean build
```

Do not run this build while another Gradle/Kotlin build is running on the same
machine — one JVM build at a time.

Expected time on the reference machine: ~2.5 min clean, ~45 s incremental.
Output: `app/build/outputs/apk/debug/app-debug.apk`.

## Install

```bash
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n dev.aos.controlcenter/.MainActivity
```

A copy of the built APK is placed at `releases/AOS-Control-Center.apk` for
delivery. Note that the repository `.gitignore` excludes `*.apk`, so the binary
is not versioned — rebuild it with the command above.

## Screens

| Screen | Data sources |
|---|---|
| **Panel** (Dashboard) | `Build.*`, `/proc/uptime`, `/proc/loadavg`, governor summary, memory summary, aosd link state |
| **CPU** | `/sys/devices/system/cpu/present`, `cpu*/online`, `cpu*/cpufreq/{scaling_governor,scaling_cur_freq,cpuinfo_min_freq,cpuinfo_max_freq,scaling_available_governors}`, `/proc/loadavg` |
| **Bellek** (Memory) | `/proc/meminfo`, `/proc/swaps`, `/sys/block/zram*/comp_algorithm`, `/sys/block/zram*/mm_stat`, `/proc/pressure/memory` |
| **Güç / Termal** | `ACTION_BATTERY_CHANGED`, `/sys/class/thermal/thermal_zone*/{type,temp}`, `/sys/class/power_supply/*/{type,status,capacity,temp,voltage_now}` |
| **Hakkında** (About) | `PackageManager`, `Build.*`, AIDL contract |

Every read is wrapped: missing files, `EACCES` and SELinux denials render as
**"erişim yok"** instead of crashing. Values are re-read on every screen resume
and on the **Yenile** button.

## AIDL bridge to aosd

`app/src/main/aidl/dev/aos/controlcenter/IAosService.aidl`:

```aidl
package dev.aos.controlcenter;

interface IAosService {
    String getMetrics();   // JSON: version, uptime_s, cpu, memory, thermal
}
```

The client (`aosd/AosServiceClient.kt`) binds to:

- package: `dev.aos.aosd`
- service: `dev.aos.aosd.AosService`
- action: `dev.aos.aosd.AOS_SERVICE`

Manifest declares `<queries><package android:name="dev.aos.aosd"/></queries>` so
package visibility (API 30+) does not hide the service. When aosd is absent,
`bindService` returns false (or throws `SecurityException`), the UI shows
**"servis yok"** and all screens keep working from `/proc` and `/sys`. The
Dashboard calls `getMetrics()` only while connected.

For the future system-side implementation (native daemon published by
`system_server`/`aosd`), the AIDL package name must match on both sides, or the
interface is moved to a shared AIDL module. aosd will need a `privapp-permissions`
entry plus a narrow SELinux domain (see `docs/ARCHITECTURE.md`).

## Integration with SystemUI (QS tile "AOS Control")

- **applicationId**: `dev.aos.controlcenter`
- **Entry activity**: `dev.aos.controlcenter.MainActivity` (exported, `MAIN`/`LAUNCHER`,
  label "Panel"). There is no `.ui.MainActivity` alias.
- All other screens are **not exported** (`CpuActivity`, `MemoryActivity`,
  `PowerActivity`, `AboutActivity`); they are reached through the entry activity
  using an extra, so SystemUI only needs the launcher intent.

Launch intent:

```java
Intent intent = new Intent(Intent.ACTION_MAIN)
        .addCategory(Intent.CATEGORY_LAUNCHER)
        .setPackage("dev.aos.controlcenter");
// optional deep link for long-press:
intent.putExtra("aos.screen", "cpu");   // panel|cpu|memory|power|about
```

```bash
adb shell am start -a android.intent.action.MAIN \
  -c android.intent.category.LAUNCHER -p dev.aos.controlcenter \
  --es aos.screen cpu
```

Accepted `aos.screen` values (case-insensitive, unknown values are ignored and
the Dashboard opens): `panel`/`dashboard`, `cpu`, `memory`/`bellek`/`ram`,
`power`/`thermal`/`guc`, `about`/`hakkinda`. A `resolveActivity()` /
`getLaunchIntentForPackage()` guard is still recommended: a mismatch must only
disable the tile, not crash SystemUI.

## Verification / evidence

```bash
APK=app/build/outputs/apk/debug/app-debug.apk
ls -l "$APK"
$ANDROID_HOME/build-tools/34.0.0/aapt dump badging "$APK" | head
$ANDROID_HOME/build-tools/34.0.0/apksigner verify --print-certs "$APK"
```

Observed on the reference build (clean build via `scripts/build-app.sh --clean`,
then republished with `scripts/build-app.sh`):

```
releases/AOS-Control-Center.apk  2478028 bytes
sha256 386ff32c8f0f40760f1318282fd74c22f92a007767d78910a5c1d06a4b85141b
package: name='dev.aos.controlcenter' versionCode='1' versionName='0.1.0'
sdkVersion:'30'
targetSdkVersion:'34'
launchable-activity: name='dev.aos.controlcenter.MainActivity'
apksigner verify: signature OK (Android Debug)
```

Runtime verification (install, launch, all five screens, fallbacks) is recorded
in `EVIDENCE.md` with screenshots under `evidence/`.

`dexdump` confirms `Ldev/aos/controlcenter/IAosService;`, the four screen
activities and the `core`/`aosd` packages are inside the APK.

## Limitations

- Runtime-tested on the `aos_dev` API 30 (x86_64, ranchu) emulator only; no
  physical device was attached.
- On stock Android, some `cpufreq`/`thermal`/`power_supply` nodes are blocked by
  SELinux for unprivileged apps; the UI then shows "erişim yok". Making those
  nodes readable is an AOS sepolicy/device-tree task, not an app task.
- Release signing/proguard are intentionally not configured yet.
- The `aosd` binder path has only been exercised in the "service absent" case;
  the daemon itself does not exist yet.
