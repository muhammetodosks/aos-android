# AOS framework patches — AOSP 13 (`android-13.0.0_r83`)

Source-level patches for `platform/frameworks/base` on **plain AOSP 13**,
tag **`android-13.0.0_r83`**. This directory is the framework patch set the
build script must apply for the AOSP 13 image. It is separate from
`patches/framework/` (which targets AOSP 14 / LineageOS 21); do not apply both.

**Build status: NOT COMPILED.** These patches have been generated from and
verified against the real A13 files, but no Soong/Ninja/system_server build was
run. Build them in CI or on a 16 GB+ machine before claiming they work.

## Apply

From the **Android source root** (the directory containing `frameworks/`):

```sh
AOS=/path/to/AOS
for p in "$AOS"/patches/framework-a13/[0-9][0-9][0-9][0-9]-*.patch; do
    git apply --check "$p" || { echo "ABORT: $p"; exit 1; }
    git apply "$p"
done
```

Or use the unified, idempotent script (also handles `patches/systemui-a13`):

```sh
"$AOS"/scripts/apply-a13-patches.sh --tree /path/to/aosp --dry-run
"$AOS"/scripts/apply-a13-patches.sh --tree /path/to/aosp
"$AOS"/scripts/apply-a13-patches.sh --tree /path/to/aosp --reverse
```

`git am` is not supported (plain diffs, no mail headers). `-p1`, no `-3`, no
fuzz. The patches apply independently and cumulatively; for **compilation**
0002 must be present before 0001/0003 (they reference the new
`Settings.System.AOS_*` constants).

## Patch set

| # | File | Touches |
|---|---|---|
| 0001 | `0001-power-manager-aos-power-profiles.patch` | new `AosPowerProfileController.java`, `PowerManagerService.java` |
| 0002 | `0002-settings-aos-keys.patch` | `Settings.java` (keys + `PUBLIC_SETTINGS`) |
| 0003 | `0003-am-dumpsys-aos.patch` | `ActivityManagerService.java` (`dumpsys activity aos`) |
| 0004 | `0004-services-core-android-bp.patch` | `services/core/Android.bp` (documented filegroup) |

## Preserved semantics

* `aos_power_profile` int: `0` balanced (`schedutil`), `1` performance
  (`performance`), `2` powersave (`powersave`). Persisted in `Settings.System`,
  observed with a `ContentObserver`, applied by executing
  `/system/bin/aosd power-profile <name>` (2 s timeout, missing helper is
  non-fatal). `dumpsys power` gets an `AOS Power Profile` section.
* Four keys — `aos_power_profile`, `aos_status_metrics`,
  `aos_lock_clock_format`, `aos_qs_layout` — plus their value constants.
  **All four are added to `Settings.System.PUBLIC_SETTINGS`.** Without that a
  non-privileged app targeting API > 22 cannot persist them even with
  `WRITE_SETTINGS`; this was a real bug fixed earlier and is carried over.
* `dumpsys activity aos` prints the AOS keys, background/LRU/cached/persistent
  process counters and a `MemoryInfo` summary. It registers no binder service
  named `aos`, so `dumpsys aos` alone is not a thing.
* 0004 only adds a standalone `aos-services-sources` filegroup. On A13,
  `services.core-sources` globs `java/**/*.java`, so the new controller is
  compiled without this patch; the filegroup is documentation/for explicit
  source lists and must not be added to a globbed target.

## AOSP 13 vs the AOSP 14 set

The four hunks are semantically the same. They were regenerated on the actual
`android-13.0.0_r83` files, so hunk headers are A13 line numbers:

* `PowerManagerService` on 13 already has `mScreenUndimDetector`, the same
  constructor tail, `systemReady()` and `dumpInternal()` insertion points.
* `ActivityManagerService` on 13 has `mProcessList.getLruProcessesLOSP()`,
  `ActivityManager.isProcStateBackground()`/`isProcStateCached()`,
  `ProcessRecord.getCurProcState()`/`isPersistent()`/`hasActivities()` and
  `mProcessList.getMemoryInfo()`.
* `Settings.java` on 13 has `@Readable`, the
  `SCREEN_BRIGHTNESS_MODE_AUTOMATIC` insertion point and the
  `PUBLIC_SETTINGS` block ending at `APPLY_RAMPING_RINGER`.

## Verification

See `docs/evidence/port-a13.md` for real command output (fetch HTTP codes,
per-patch and cumulative `git apply --check`, reverse round-trip, script runs,
`sha256sum`, `--numstat`).

Reproduce in two minutes:

```sh
mkdir -p /tmp/a13/frameworks/base && cd /tmp/a13
base=https://android.googlesource.com/platform/frameworks/base/+/refs/tags/android-13.0.0_r83
for p in services/core/java/com/android/server/power/PowerManagerService.java \
         core/java/android/provider/Settings.java \
         services/core/java/com/android/server/am/ActivityManagerService.java \
         services/core/Android.bp; do
  mkdir -p "frameworks/base/$(dirname "$p")"
  curl -sL "$base/$p?format=TEXT" | base64 -di > "frameworks/base/$p"
done
git init -q && git add -A && git commit -qm pristine
for p in /path/to/AOS/patches/framework-a13/*.patch; do git apply --check "$p"; done
```

## Not compiled

No `m`, `soong` or `ninja` was run. A successful `git apply` is not a
successful build, and a build is not a boot.
