# AOS framework patches (frameworks/base)

> **This directory targets AOSP 14 / LineageOS 21.** For the plain AOSP 13
> (`android-13.0.0_r83`) build use `patches/framework-a13/` instead
> (see `docs/evidence/port-a13.md`). Do not apply both sets to one tree.

Real, reviewable unified diffs for the AOS framework layer. They add:

1. an AOS power-profile controller wired into `PowerManagerService`,
2. the `Settings.System.AOS_*` keys shared by framework/SystemUI/Control Center,
3. an AOS section in the activity-manager dump (`dumpsys activity aos`),
4. a Soong filegroup that lists the AOS sources explicitly (see the note below).

> **Nothing in this directory has been compiled.** This host has 7.7 GiB RAM and
> 4 threads; a Soong/Ninja/system_server build is not possible here (see
> `docs/CONSTRAINTS.md`). These patches have been syntax-checked and dry-run
> applied with `git apply --check` against two clean trees. **They must be built
> in CI** (16 GB+ runner) before any claim that they work. Applying a patch is
> not compiling it, and compiling is not booting.

## Target revision

| | |
|---|---|
| Primary target | **LineageOS 21** — branch `lineage-21.0`, Android 14, API 34, `frameworks/base` |
| Also verified | **AOSP** — tag `android-14.0.0_r1`, `platform/frameworks/base` |
| Patch root | the `frameworks/base` parent (AOSP/LineageOS source root), `-p1` |
| Fallback | LineageOS 20 / AOSP `android-13.0.0_r*` — see “android-13 fallback” |

The diffs are context-minimal on purpose (one trailing context line in
`PowerManagerService`), so the same files apply both to stock AOSP 14 and to
LineageOS 21, which carries extra fields (`mFoldGracePeriodProvider`,
`mFeatureFlags`, `mBatterySaverSupported`) that shift line numbers.

Revision used while writing the patches (fetch these exact tags when
regenerating):

```
frameworks/base/services/core/java/com/android/server/power/PowerManagerService.java
frameworks/base/services/core/java/com/android/server/am/ActivityManagerService.java
frameworks/base/core/java/android/provider/Settings.java
frameworks/base/services/core/Android.bp
```

## Patch set

| # | File | Touches | Purpose |
|---|---|---|---|
| 0001 | `0001-power-manager-aos-power-profiles.patch` | `services/core/java/com/android/server/power/PowerManagerService.java`, new `.../power/AosPowerProfileController.java` | Profile → governor mapping, `Settings.System.AOS_POWER_PROFILE` observer, `dumpsys power` section |
| 0002 | `0002-settings-aos-keys.patch` | `core/java/android/provider/Settings.java` | `AOS_POWER_PROFILE`, `AOS_STATUS_METRICS`, `AOS_LOCK_CLOCK_FORMAT`, `AOS_QS_LAYOUT` + value constants + `PUBLIC_SETTINGS` allowlist |
| 0003 | `0003-am-dumpsys-aos.patch` | `services/core/java/com/android/server/am/ActivityManagerService.java` | `dumpsys activity aos`: AOS settings, background-process visibility, memory pressure |
| 0004 | `0004-services-core-android-bp.patch` | `services/core/Android.bp` | explicit `aos-services-sources` filegroup |

Apply order does not matter for `git apply`; it matters for **compilation**:
0002 must be present before building 0001/0003 (the Java code references the new
constants).

### Note on Android.bp (0004)

On AOSP 14 and LineageOS 21, `services/core/Android.bp` compiles
`java/**/*.java` through the `services.core-sources` filegroup, so
`AosPowerProfileController.java` would be picked up by the glob **without any
build change**. Patch 0004 therefore does **not** add the file to
`services.core-sources` (that would duplicate a globbed source). It adds a
separate, unused, documented `aos-services-sources` filegroup so that:

* the AOS source list is explicit and auditable in `git log`/review,
* trees that pin sources explicitly (vendor forks, older branches) have a
  ready-made target to reference,
* the AOS file list can later be wired into a CI source-manifest check.

If your tree has no glob and lists sources explicitly, move the path from the
new filegroup into your compile target instead of relying on the glob.

## Settings contract (shared with SystemUI and Control Center)

All keys are `Settings.System` (not `Secure`/`Global`), type `int` unless noted.
They are `@hide` constants in `Settings.java`, so an app cannot reference them
through the public SDK; **use the literal key strings** in the Control Center
and in SystemUI if you do not build against the platform stubs.

| Key | Type | Values / default | Consumer |
|---|---|---|---|
| `aos_power_profile` | int | `0` balanced (default), `1` performance, `2` powersave | `AosPowerProfileController` (PMS), Control Center — **not** SystemUI |
| `aos_status_metrics` | int bit mask | `0` off (default); `1` CPU freq, `2` RAM, `4` thermal, `8` governor; unknown bits masked; SystemUI shows ≤3 segments, priority thermal > RAM > CPU freq > governor | SystemUI status bar (`com.android.systemui.aos.AosSettings`) |
| `aos_lock_clock_format` | string | `SimpleDateFormat` pattern (e.g. `HH:mm`); empty/null/invalid → system 12/24h. SystemUI validates: ≤24 chars, no control chars, pattern must construct `SimpleDateFormat` | SystemUI lock screen (`com.android.systemui.aos.AosSettings`) |
| `aos_qs_layout` | string (JSON) | empty = AOSP default; e.g. `["wifi","bt","aos_control"]` (AOS tile spec is `aos_control`) | Reserved — **not consumed** by the current SystemUI patch set |

Invalid/unknown values never crash the framework:

* `aos_power_profile` outside `0..2` falls back to balanced and logs a warning.
* unknown `aos_status_metrics` bits and unknown QS tiles are ignored by design; SystemUI caps metrics at 3 segments.
* an unparsable clock pattern is rejected by SystemUI (validation above) and
  falls back to the system format; the framework stores it verbatim.

### Write path (`PUBLIC_SETTINGS`)

`WRITE_SETTINGS` alone is **not** enough for a non-privileged app targeting
API > 22. `SettingsProvider.enforceRestrictedSystemSettingsMutationForCallingPackage()`
rejects mutations of `Settings.System` keys that are not in
`Settings.System.PUBLIC_SETTINGS`:

```
java.lang.IllegalArgumentException: You cannot keep your settings in the secure settings.
  at SettingsProvider.warnOrThrowForUndesiredSecureSettingsMutationForTargetSdk
```

System, root and shell UIDs are exempt, which is why `adb shell settings put …`
appears to work while the Control Center's write does not. Patch 0002 **adds all
four AOS keys to `PUBLIC_SETTINGS`**, so the Control Center can persist them after
the framework image is rebuilt. No app change is needed (the app already uses the
literal key strings). Apply 0002 before testing app writes; a device without it
will read the keys fine but reject every mutation from a normal app UID.

### Governor contract (native helper)

`AosPowerProfileController` does not write `cpufreq` sysfs from `system_server`
(SELinux would deny it). It executes:

```
/system/bin/aosd power-profile balanced|performance|powersave
```

and treats exit code `0` as success. Expected mapping (must match the kernel
patch set):

| Profile | Governor |
|---|---|
| balanced | `schedutil` |
| performance | `performance` |
| powersave | `powersave` |

The helper is owned by the native `aosd` task. **Until `/system/bin/aosd`
exists**, the setting is still persisted, the UI stays consistent, and
`dumpsys power` reports `helper= ... missing` and `failure_count>0`. No boot
failure. Example supervisor-side shim for early bring-up:

```sh
#!/system/bin/sh
# temporary /system/bin/aosd while the daemon is not built
case "$1:$2" in
  power-profile:balanced|power-profile:performance|power-profile:powersave)
    gov=${2}; [ "$gov" = balanced ] && gov=schedutil
    for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
      echo "$gov" > "$g" || exit 1
    done
    exit 0 ;;
esac
exit 2
```

## Apply

From the **AOSP/LineageOS source root** (the directory containing
`frameworks/`, `build/`, `device/`), not from this repository:

```bash
AOS_PATCHES=/path/to/AOS/patches/framework

for p in "$AOS_PATCHES"/*.patch; do
    echo "== $(basename "$p")"
    git apply --check "$p" || { echo "ABORT: $p"; exit 1; }
    git apply "$p"
done
```

`git am` is not supported: these files are pure diffs without mail headers.

To apply without `git` (e.g. inside a `repo` checkout with unrelated local
changes), `patch -p1 -F3 < file.patch` works, but `git apply -R` is the
supported rollback path.

## Verify (diff syntax + dry run)

`scripts/verify-framework-patches.py` is the AOS-owned checker (it does not
overwrite `scripts/check-patches.py`, which belongs to the build/CI task).

```bash
# syntax only
./scripts/verify-framework-patches.py

# syntax + per-patch and cumulative git apply dry-run against a clean tree
./scripts/verify-framework-patches.py --tree /path/to/aosp-or-lineage --cumulative
```

It validates: git headers, `a/`+`b/` prefixes, hunk header arithmetic,
`/dev/null` new-file declarations, paths confined to `frameworks/base/`, no
CRLF, and (with `--tree`) that every patch and the cumulative sequence apply.
It is **not** a compiler. Recorded output is in `VERIFICATION.txt`.

## Regenerate

Regenerate on the tree you actually target; line numbers in a patch are only
meaningful for that revision.

```bash
cd /path/to/lineage-21            # source root
for p in /path/to/AOS/patches/framework/*.patch; do git apply "$p"; done

# edit the files, then dump a single patch at a time:
git diff --no-color -- \
  frameworks/base/services/core/java/com/android/server/power/PowerManagerService.java \
  > /path/to/AOS/patches/framework/0001-power-manager-aos-power-profiles.patch

# a new file must be intent-to-add, otherwise it is missing from git diff:
git add -N frameworks/base/services/core/java/com/android/server/power/AosPowerProfileController.java
git diff --no-color -- \
  frameworks/base/services/core/java/com/android/server/power/AosPowerProfileController.java \
  >> /path/to/AOS/patches/framework/0001-power-manager-aos-power-profiles.patch
```

Rules:

* keep `git config diff.noprefix false` (default); the patches require `a/` `b/`.
* keep paths relative to the source root (`frameworks/base/...`), so `-p1` works.
* do not “normalize” the context width of 0001: the one-line trailing context in
  `PowerManagerService` is what lets the same patch apply to AOSP 14 and
  LineageOS 21.
* after regenerating, run `verify-framework-patches.py --tree ... --cumulative`.

## Build order (CI; cannot be done on this host)

```bash
source build/envsetup.sh
lunch aos_x86_64-userdebug            # or the Lineage target for the device
m framework                            # framework.jar: Settings.System.AOS_*
m services                             # services.jar: PowerManagerService + ActivityManagerService
m SystemUI                             # consumes AOS_STATUS_METRICS / AOS_LOCK_CLOCK_FORMAT
m                                      # full systemimage
```

Soong derives this order automatically; the sequence is for bisecting a failure
(core → services → SystemUI → image). A failure in `m framework` usually means a
Settings constant is missing (patch 0002 not applied). A failure in `m services`
usually means the patches were applied to a different revision than expected.

Install/emulator check after CI produced images:

```bash
adb shell settings put system aos_power_profile 1
adb shell settings get system aos_power_profile
adb shell dumpsys activity aos
adb shell dumpsys power | sed -n '/AOS Power Profile/,$p'
adb logcat -s AosPowerProfile
```

`dumpsys aos` (as a bare service name) is **not** provided — `dumpsys` resolves
service names, and AOS does not register a service called `aos`. Use
`dumpsys activity aos` (dedicated command) or look for the `AOS FRAMEWORK STATE`
section in the full `dumpsys activity`. `dumpsys power` contains the
`AOS Power Profile` section.

## Rollback

Reverse order, from the source root:

```bash
cd /path/to/lineage-21
for p in 0004-services-core-android-bp.patch \
         0003-am-dumpsys-aos.patch \
         0002-settings-aos-keys.patch \
         0001-power-manager-aos-power-profiles.patch; do
    git apply -R "/path/to/AOS/patches/framework/$p"
done
rm -f frameworks/base/services/core/java/com/android/server/power/AosPowerProfileController.java
```

If the patches were committed, `git revert <commit>` is cleaner. If the tree is
otherwise clean, `git checkout -- frameworks/base && git clean -fd
frameworks/base/services/core/java/com/android/server/power` also works — but it
deletes *all* local framework changes, so prefer `git apply -R`.

For a device already flashed with a broken build, roll back by flashing the
previous known-good `system.img` (and `boot.img` if the kernel patch set is
also in the build); framework patches alone do not change the kernel.

## Risk table — what can break boot

Severity assumes the patches are applied to the revision in “Target revision”
and built in CI. “Boot-critical” means the device may not reach the launcher.

| # | Risk | Impact | Trigger | Mitigation | Boot-critical |
|---|---|---|---|---|---|
| 1 | `PowerManagerService` constructor throws | system_server crash loop, bootloop | controller constructor doing I/O or throwing | constructor only stores a `ContentResolver`; thread start is deferred to `systemReady()` | **Yes** |
| 2 | `mAosPowerProfileController.systemReady()` throws | PMS boot phase aborts, stuck at boot animation | `HandlerThread.start()` OOM; settings observer registration failure | no other throwing calls; helper execution is posted, never inline | **Yes** (low likelihood) |
| 3 | Missing `Settings.System.AOS_*` constants | build error, no image produced | patch 0002 not applied / applied to wrong revision | apply all 4 patches; CI compiles `m framework` first | No (build only) |
| 4 | Duplicate source in Soong | build error “multiple rules generate …” | a vendor tree lists the file explicitly *and* globs it, or 0004 is wired into `services.core-sources` | 0004 only adds a standalone filegroup; do not add `:aos-services-sources` to a globbed target | No (build only) |
| 5 | Helper exec denied by SELinux | governor unchanged, profile still persisted, warning logged | no `aos` domain rule for `aosd` yet | native `aosd` task adds sepolicy; failure is non-fatal by design | No |
| 6 | Helper hangs | 2 s worker-thread blocking only | broken `aosd` | `Process.waitFor(2000ms)` + `destroyForcibly()`; main looper untouched | No |
| 7 | `dumpsys activity aos` throws | dumpsys call fails; in the worst case an uncaught exception in a system_server binder thread | malformed settings / unexpected process state | all reads use null-safe `Settings` accessors and `MemoryInfo`; no parsing, no casts | No (dumpsys only) |
| 8 | Lock inversion `AMS lock → mProcLock` | system_server deadlock | new code taking `mProcLock` while AMS lock held in a non-standard order | uses the same order as the surrounding dump code (`synchronized (this)` then `mProcLock`) | **Yes** (low likelihood) |
| 9 | `AOS_POWER_PROFILE` writable by any app with `WRITE_SETTINGS` (the keys are in `PUBLIC_SETTINGS`) | battery drain / thermal load from performance governor; settings tampering | third-party app writing the key | intended for the Control Center; framework validates the range; use a signature permission instead of `PUBLIC_SETTINGS` only if AOS ships to untrusted users (would also require a SettingsProvider change) | No |
| 12 | AOS keys missing from `PUBLIC_SETTINGS` | Control Center reads work, all writes rejected (`IllegalArgumentException`), no crash | patch 0002 not applied, or applied while another Settings.java change reverted the allowlist | apply all of 0002; verify with `adb shell settings get system aos_power_profile` after an app write; the app degrades gracefully with a Toast | No |
| 10 | Multi-user profile confusion | profile read from the current user, another user sees a different profile | `UserHandle.USER_CURRENT` read | documented; single-user emulator/phone is unaffected; make it a global key if per-device behaviour is required | No |
| 11 | Context drift on OS upgrade | patch fails to apply in the build pipeline | Lineage rebase changes surrounding lines | `verify-framework-patches.py --tree ... --cumulative` in CI; regenerate on the new revision | No (build only) |

### android-13 fallback (LineageOS 20 / AOSP 13)

Not verified here. Expected adjustments when regenerating on `lineage-20.0`:

* The Settings insertion point (`SCREEN_BRIGHTNESS_MODE_AUTOMATIC`) exists in 13;
  constants and `@Readable` annotation are unchanged.
* `PowerManagerService` in 13 has `mScreenUndimDetector`,
  `mLowPowerStandbyController` and the same `systemReady()`/`dumpInternal()`
  structure; apply with `patch -p1 -F3` or regenerate.
* `ActivityManagerService` in 13 has `mProcessList.getLruProcessesLOSP()`,
  `ProcessRecord.getCurProcState()/isPersistent()/hasActivities()` and
  `ActivityManager.isProcStateBackground/isProcStateCached`; regenerate if the
  dump dispatch changed.
* `services/core/Android.bp` has the same `java/**/*.java` glob in 13.
  `ProcessBuilder.Redirect.DISCARD` and `Process.waitFor(long, TimeUnit)` are
  available (API 26+), so the controller needs no API-level guard.
* Do not change `-U`/context width when porting; re-run the verifier.

## Files added/changed by this directory

```
patches/framework/
├── README.md
├── VERIFICATION.txt
├── 0001-power-manager-aos-power-profiles.patch
├── 0002-settings-aos-keys.patch
├── 0003-am-dumpsys-aos.patch
└── 0004-services-core-android-bp.patch
scripts/verify-framework-patches.py
```
