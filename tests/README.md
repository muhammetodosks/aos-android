# AOS tests

Headless QA scripts for the AOS base image. They use the local Android SDK at
`/home/mami/android-sdk-local` and the dedicated `aos_qa` AVD
(`android-30` / `aosp_atd` / `x86_64`).

## Requirements

- `/dev/kvm` usable by the current user (hardware acceleration).
- Android SDK with `emulator`, `platform-tools`, and the
  `system-images;android-30;aosp_atd;x86_64` package.
- `avdmanager` (from `~/android-sdk/cmdline-tools/latest/bin` by default).
- At least ~2.5 GB `MemAvailable` before booting. The scripts wait and retry
  rather than competing with a Gradle build for RAM.

Override defaults with environment variables:

| Variable | Default | Meaning |
|---|---|---|
| `ANDROID_SDK_ROOT` | `/home/mami/android-sdk-local` | SDK root |
| `EMULATOR` | `$ANDROID_SDK_ROOT/emulator/emulator` | emulator binary |
| `ADB` | `$ANDROID_SDK_ROOT/platform-tools/adb` | adb binary |
| `AVDMANAGER` | `$HOME/android-sdk/cmdline-tools/latest/bin/avdmanager` | avdmanager |
| `AOS_AVD` | `aos_qa` | AVD name |
| `AOS_EMULATOR_PORT` | `5556` | emulator console/adb port |
| `AOS_BOOT_TIMEOUT` | `360` | boot wait, seconds |
| `AOS_MEM_MIN_MB` | `2500` | minimum MemAvailable to start |
| `AOS_SERIAL` | `emulator-$AOS_EMULATOR_PORT` | target serial for surface check |

## smoke.sh

```bash
./tests/smoke.sh
```

- Creates the `aos_qa` AVD if it does not exist (`avdmanager`, Pixel profile,
  `system-images;android-30;aosp_atd;x86_64`). Existing AVDs are never touched.
- Checks RAM, boots headless with `-memory 1024 -no-window -no-audio
  -gpu swiftshader_indirect`, waits up to 6 minutes for
  `sys.boot_completed=1`.
- Checks: build fingerprint/model/release, `/proc/meminfo` head, SurfaceFlinger
  version (informational), package manager (`> 100` packages), SystemUI process,
  `settings get system screen_brightness`.
- Writes `tests/results/smoke-<timestamp>.log` plus the raw emulator console log
  `tests/results/smoke-<timestamp>-emulator.log`.
- A `trap` always shuts down the `aos_qa` emulator it reused or started.
- Exit codes: `0` PASS, `1` FAIL, `2` BLOCKED (environment/boot failure).

Note: the mandated ATD image ships without the real `com.android.systemui`
package (it uses `com.android.fakesystemapp` instead). The smoke script reports
that check as `SKIP` with the evidence, not as a pass. Use a non-ATD system image
if real SystemUI verification is required.

## check-aos-surface.sh

```bash
./tests/check-aos-surface.sh
```

Verifies the AOS layer on a **running** device (start one with `smoke.sh` or the
emulator directly):

1. AOS Control Center package installed (`AOS_CC_PACKAGES`, default
   `com.aos.controlcenter` and common variants; falls back to an `aos.*control`
   package match).
2. `Settings.System.AOS_*` keys readable (`settings list system`).
3. `/sys/kernel/aos` exists.

If no AOS marker is found, it reports `SKIP: AOS build not installed yet` and
exits `0`. If at least one marker exists but another is missing it reports
`FAIL` and exits `1`. No device at the target serial is `BLOCKED` (exit `2`).
The script does not boot or shut down an emulator; it only inspects one.

## Results

All runs append logs under `tests/results/`. See
[`results/README.md`](results/README.md) for the log format.
