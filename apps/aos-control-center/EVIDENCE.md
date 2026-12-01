# AOS Control Center — build & runtime evidence

Recorded 2026-12-01 on the reference machine (i5-7200U, 7.7 GiB RAM,
JDK 17.0.21.1, Android SDK at `/home/mami/android-sdk-local`,
build-tools 34.0.0, platform android-34, emulator AVD `aos_dev` =
Android 11 / API 30 / x86_64 ranchu).

## 1. Build

Command (canonical repo wrapper; it calls
`./gradlew :app:assembleDebug --max-workers=2 --no-daemon
-Dorg.gradle.jvmargs=-Xmx1536m -Dorg.gradle.parallel=false`):

```console
$ scripts/build-app.sh
BUILD SUCCESSFUL in 38s
36 actionable tasks: 4 executed, 32 up-to-date

BUILD OK
  apk:    releases/AOS-Control-Center.apk
  size:   2478028 bytes
  sha256: 386ff32c8f0f40760f1318282fd74c22f92a007767d78910a5c1d06a4b85141b
  source: apps/aos-control-center/app/build/outputs/apk/debug/app-debug.apk
```

A clean build (`scripts/build-app.sh --clean`) also succeeded:
`BUILD SUCCESSFUL in 41s`, 36 tasks executed.

## 2. APK identity (`aapt dump badging`, excerpt)

```console
package: name='dev.aos.controlcenter' versionCode='1' versionName='0.1.0' platformBuildVersionName='14' platformBuildVersionCode='34' compileSdkVersion='34' compileSdkVersionCodename='14'
sdkVersion:'30'
targetSdkVersion:'34'
application-label:'AOS Control Center'
application: label='AOS Control Center' icon='res/drawable/ic_launcher.xml'
application-debuggable
launchable-activity: name='dev.aos.controlcenter.MainActivity'  label='Panel' icon=''
```

`aapt dump xmltree … AndroidManifest.xml` lists all five activities
(`MainActivity` exported=true with MAIN/LAUNCHER; `CpuActivity`,
`MemoryActivity`, `PowerActivity`, `AboutActivity` exported=false).

`dexdump` over `classes*.dex` finds `Ldev/aos/controlcenter/IAosService;`,
`AosServiceClient`, `BaseActivity`, the five screen activities and the
`core` helpers inside the APK.

## 3. Signature

```console
$ apksigner verify --print-certs releases/AOS-Control-Center.apk
Signer #1 certificate DN: C=US, O=Android, CN=Android Debug
Signer #1 certificate SHA-256 digest: 646b7d321f4b9296bd4f31cb67c17a9aab5e0e5d65a9270a0ac4c596be3bdc1c
```

`apksigner verify` → `signature OK` (debug key; expected for a debug APK).

## 4. Runtime test (emulator)

```console
$ adb install -r releases/AOS-Control-Center.apk
Performing Streamed Install
Success

$ adb shell am start -W -n dev.aos.controlcenter/.MainActivity
Status: ok
LaunchState: COLD
Activity: dev.aos.controlcenter/.MainActivity
TotalTime: 1472 (first build), 2673 (earlier build)
```

Each screen was opened and `dumpsys activity activities` confirms it resumed:

```text
mResumedActivity: ActivityRecord{f2cddfa u0 dev.aos.controlcenter/.MainActivity t8}
mResumedActivity: ActivityRecord{34e508d u0 dev.aos.controlcenter/.CpuActivity t8}
mResumedActivity: ActivityRecord{e43aa13 u0 dev.aos.controlcenter/.MemoryActivity t8}
mResumedActivity: ActivityRecord{d5364f u0 dev.aos.controlcenter/.PowerActivity t8}
mResumedActivity: ActivityRecord{15af84b u0 dev.aos.controlcenter/.AboutActivity t8}
```

`adb logcat -b crash` stayed empty for the whole session (no FC).

Values read from the live device (uiautomator dumps):

| Screen | Observed |
|---|---|
| Panel | Model `Android SDK built for x86_64`, hardware `ranchu`, Android `11 (API 30)`, kernel `5.4.86-android11-…`, uptime `0d 00h 04m 01s`, 2 cores, governor `schedutil` |
| CPU | 2 cores, governor `schedutil`, per-core `cpu0/cpu1` rows, available governors `conservative powersave performance schedutil` |
| Bellek | MemTotal `1.93 GiB`, MemAvailable `1.13 GiB`, Cached `1.11 GiB`, usage `41.5 %`, SwapTotal/Free `1.45 GiB` |
| Güç / Termal | battery `100 %`, `şarj oluyor`, health `iyi`, `25.0 °C`, `5.000 V`, AC |
| Hakkında | package `dev.aos.controlcenter`, version `0.1.0`, min/target `30 / 34`, debug, AIDL contract |

Screenshots: `evidence/panel.png`, `evidence/cpu.png`, `evidence/memory.png`,
`evidence/power.png`, `evidence/about.png`.

### 4b. QS tile / deep-link contract (verified)

```console
$ adb shell cmd package resolve-activity --brief -a android.intent.action.MAIN \
      -c android.intent.category.LAUNCHER dev.aos.controlcenter
dev.aos.controlcenter/.MainActivity

$ adb shell monkey -p dev.aos.controlcenter -c android.intent.category.LAUNCHER 1
  -> mResumedActivity: dev.aos.controlcenter/.MainActivity

$ adb shell am start -W -n dev.aos.controlcenter/.MainActivity --es aos.screen cpu
Status: ok
  -> mResumedActivity: dev.aos.controlcenter/.CpuActivity   (Panel stays in the back stack)

$ adb shell am start -W -n dev.aos.controlcenter/.MainActivity --es aos.screen memory
  -> mResumedActivity: dev.aos.controlcenter/.MemoryActivity

$ adb shell am start -W -n dev.aos.controlcenter/.MainActivity --es aos.screen nope
Status: ok
  -> mResumedActivity: dev.aos.controlcenter/.MainActivity   (unknown value ignored)
```

No crash in any case. `am start … -p <package>` (package-only targeting on the
shell) failed to resolve on this emulator, but the platform path used by an app
(`setPackage` + `PackageManager` resolution) is proven by `resolve-activity` and
by the `monkey` launcher start. For SystemUI, an explicit `ComponentName`
(`dev.aos.controlcenter`, `dev.aos.controlcenter.MainActivity`) is the most
deterministic option; `getLaunchIntentForPackage()` is the safe guard.

## 5. Graceful-degradation checks

- **aosd absent** (normal on the base image): Panel shows
  `Bağlantı: servis yok`, `Ayrıntı: bindService false (aosd kurulu değil)` and the
  explanatory note; the app keeps working on /proc//sys. No exception, no FC.
- **`/proc/loadavg`** is denied to untrusted apps on this image (shell can read
  it): Panel/CPU render `erişim yok`.
- **`/sys/class/thermal/thermal_zone0/temp`** and `/sys/class/power_supply/*`
  are denied even to `shell` on the emulator: Power screen renders
  `erişim yok`; battery data still comes from `ACTION_BATTERY_CHANGED`.
- **`/proc/swaps`** is denied to the app: Memory screen shows
  `/proc/swaps: erişim yok` instead of a false "no zram".
- The emulator's cpufreq nodes contain placeholder values (`1`, `2`), which are
  displayed as `1 kHz / 2 kHz` rather than being rounded down to `0 MHz`.
  On real hardware these are normal kHz values (e.g. `1800000` → `1800 MHz`).

## 6. Not done

- No physical-device test (no device attached); testing was on the `aos_dev`
  API 30 emulator only.
- Release signing / minification not configured.
- `aosd` binder path is exercised only in the "service absent" case; the daemon
  itself does not exist yet.
