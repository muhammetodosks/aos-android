# AOS QA Report — base image smoke test

Date: 2026-12-01 (local)
Scope: task `task_mx54rtyd_0008_kxskuw` — dedicated `aos_qa` AVD, headless
boot evidence, `tests/smoke.sh`, `tests/check-aos-surface.sh`.

All numbers below are taken from the committed logs under `tests/results/`.
Nothing in this report is estimated. Where a check could not run, it says so.

## Verdict

| Suite | Command | Result |
|---|---|---|
| Base smoke | `./tests/smoke.sh` | **PASS** — 4 pass, 0 fail, 1 skip |
| AOS surface | `./tests/check-aos-surface.sh` | **SKIP** — AOS build not installed yet (0/3 markers) |

Smoke log: `tests/results/smoke-20261201-201448.log`
Emulator console log: `tests/results/smoke-20261201-201448-emulator.log`
Surface log: `tests/results/aos-surface-20261201-201626.log`

## Environment

| Item | Value |
|---|---|
| Host kernel | `7.0.0-44-generic` (x86_64) |
| Host RAM | 7837 MB total, `MemAvailable` 5059 MB at smoke start |
| KVM | `/dev/kvm` present (`crw-rw----+ root kvm`) |
| Emulator | 36.6.11.0 (build_id 15507667) |
| adb | 1.0.41 / 37.0.0-14910828 |
| SDK root | `/home/mami/android-sdk-local` |
| System image | `system-images;android-30;aosp_atd;x86_64` |
| AVD | `aos_qa` (created with `avdmanager`, device profile `pixel`) |

RAM guard: the script requires `MemAvailable > 2500 MB`, waits 60 s and retries
up to 5 times. It started on the first check (5059 MB).

Emulator command (exactly as used by `smoke.sh`):

```
emulator -avd aos_qa -no-window -no-audio -gpu swiftshader_indirect \
         -memory 1024 -no-snapshot -no-boot-anim -port 5556
```

**Observed platform behavior:** although `-memory 1024` was passed, the emulator
logged `INFO | Increasing RAM size to 2048MB` and the guest reports
`MemTotal: 2028644 kB` (~1.93 GiB). This is the emulator's own minimum for this
image; the flag itself was not silently changed by the script. Report this if
the 1 GB budget is a hard requirement — the current image cannot honor it.

## Boot evidence

`adb -s emulator-5556` after `sys.boot_completed=1` (16 s after adb connect):

```
ro.build.fingerprint: Android/sdk_slim_x86_64/generic_x86_64:11/RSR1.210722.030/10147527:userdebug/test-keys
ro.product.model:     Android ATD built for x86_64
ro.build.version.release: 11
```

`adb shell cat /proc/meminfo | head -3`:

```
MemTotal:        2028644 kB
MemFree:          427224 kB
MemAvailable:    1415124 kB
```

`adb shell dumpsys SurfaceFlinger --version` (informational, exited non-zero on
some images; here it responded):

```
Build configuration: [sf PRESENT_TIME_OFFSET=0 FORCE_HWC_FOR_RBG_TO_YUV=0 MAX_VIRT_DISPLAY_DIM=0 RUNNING_WITHOUT_SYNC_FRAMEWORK=0 NUM_FRAMEBUFFER_SURFACE_BUFFERS=2] [libui] [libgui]

Display identification data:
Display 8141241408256768 (HWC display 0): port=0 pnpId=GGL displayName="EMU_display_0"
```

## Check results

| Check | Result | Measured evidence |
|---|---|---|
| `build-identity` | PASS | fingerprint/model/release non-empty (above) |
| `meminfo` | PASS | `MemTotal: 2028644 kB` |
| `surfaceflinger` | INFO | `dumpsys SurfaceFlinger --version` responded |
| `package-manager` | PASS | `cmd package list packages \| wc -l` = **103** (> 100) |
| `systemui` | **SKIP** | `com.android.systemui` is not installed on the ATD image; `com.android.fakesystemapp` pid=779 |
| `settings-brightness` | PASS | `settings get system screen_brightness` = **102** |

Smoke summary line:

```
SMOKE SUMMARY PASS=4 FAIL=0 SKIP=1
RESULT: PASS
```

## Findings

1. **ATD has no SystemUI.** The mandated `aosp_atd` image replaces SystemUI with
   `com.android.fakesystemapp`; `pm list packages` contains only
   `com.android.systemui.emulation.*` overlay packages, not the base
   `com.android.systemui`. The smoke script detects this and reports `SKIP` with
   the fakesystemapp PID instead of faking a PASS. Real SystemUI/QS tile
   verification needs a non-ATD image (e.g. `system-images;android-30;default;x86_64`
   or a GSI/LineageOS base).
2. **AOS layer is not installed on the base image.** `check-aos-surface.sh`
   found 0/3 markers: no Control Center package among
   `com.aos.controlcenter`, `com.aos.controlcenter.debug`, `com.aos.control`,
   `com.aos.settings` (and no `aos.*control` match); no `Settings.System`
   `aos_*` keys; no `/sys/kernel/aos`. Result `SKIP`, exit 0, as designed.
   This is expected until the AOS apps/framework/kernel artifacts from the other
   workstreams are installed.
3. **Emulator RAM floor** described above: 2 GB guest despite `-memory 1024`.
4. Emulator shut down cleanly (`adb emu kill`) after both runs. A separate
   `emulator-5554` belonging to another workstream was left untouched; the QA
   scripts are pinned to port 5556.

## Reproduce

```bash
cd tests
./smoke.sh                      # boots, checks, writes log, always shuts down
./check-aos-surface.sh          # run while a device is up; SKIP on stock base
```

Exit codes: smoke `0` PASS / `1` FAIL / `2` BLOCKED; surface `0` PASS or SKIP,
`1` FAIL, `2` BLOCKED (no device). Log format is documented in
`tests/results/README.md`.
