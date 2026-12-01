# Evidence — AOS patches ported to plain AOSP 13 (`android-13.0.0_r83`)

Date: 2026-12-01
Author: port-eng
Scope: `patches/framework-a13/` (4 patches) and `patches/systemui-a13/` (3 patches)

**Build status: NOT COMPILED.** No `m`, `soong` or `ninja` command was run against
these patches. This document only proves that the patches apply cleanly, with no
fuzz, to real AOSP 13 `frameworks/base` sources fetched from
android.googlesource.com. Applying a patch is not compiling it.

Everything below is a real transcript captured on this host. The Android sources
were fetched with the documented command and decoded from base64:

```sh
curl -sL "https://android.googlesource.com/platform/frameworks/base/+/refs/tags/android-13.0.0_r83/<path>?format=TEXT" | base64 -di > <path>
```

Test trees (plain `git init` + pristine commit, no AOSP checkout needed):

| tree | content |
|---|---|
| `/tmp/opencode/verify-fw` | AOSP 13 files at `frameworks/base/...` (framework patches apply from the source root) |
| `/tmp/opencode/verify-su` | AOSP 13 `frameworks/base` content at the tree root (SystemUI patches apply from `frameworks/base`) |
| `/tmp/opencode/verify-full` | both, laid out as a source root with `frameworks/base` |
| `/tmp/opencode/verify-repo` | `repo`-style tree: `frameworks/base` is its own git repo, source root is not a repo |

---

## 1. Fetch results (HTTP status per file)

```
$ TAG=android-13.0.0_r83; base=https://android.googlesource.com/platform/frameworks/base/+/refs/tags/android-13.0.0_r83
$ for p in <paths>; do curl -sL -o /dev/null -w "%{http_code} %{size_download}B  $p\n" "$base/$p?format=TEXT"; done

200  services/core/java/com/android/server/power/PowerManagerService.java
200  core/java/android/provider/Settings.java
200  services/core/java/com/android/server/am/ActivityManagerService.java
200  services/core/Android.bp
200  core/java/android/app/ActivityManager.java
200  services/core/java/com/android/server/am/ProcessRecord.java
200  packages/SystemUI/src/com/android/systemui/qs/tileimpl/QSFactoryImpl.java
200  packages/SystemUI/src/com/android/systemui/qs/tileimpl/QSTileImpl.java
200  packages/SystemUI/res/values/config.xml
200  packages/SystemUI/res/layout/status_bar.xml
200  packages/SystemUI/src/com/android/systemui/statusbar/phone/fragment/CollapsedStatusBarFragment.java
200  packages/SystemUI/src/com/android/keyguard/KeyguardClockSwitch.java
200  packages/SystemUI/customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt
200  packages/SystemUI/plugin/src/com/android/systemui/plugins/ClockProviderPlugin.kt

$ # paths that were expected to be missing (control checks, not used by the patches)
404  packages/SystemUI/src/com/android/systemui/keyguard/ClockEventController.java
404  packages/SystemUI/src/com/android/systemui/keyguard/ClockEventController.kt
```

Fetched line counts (decoded text, `wc -l`):

```
  6761 services/core/java/com/android/server/power/PowerManagerService.java
 18781 core/java/android/provider/Settings.java
 18615 services/core/java/com/android/server/am/ActivityManagerService.java
   219 services/core/Android.bp
   105 packages/SystemUI/src/com/android/systemui/qs/tileimpl/QSFactoryImpl.java
   836 packages/SystemUI/res/values/config.xml
   152 packages/SystemUI/res/layout/status_bar.xml
   745 packages/SystemUI/src/com/android/systemui/statusbar/phone/fragment/CollapsedStatusBarFragment.java
   304 packages/SystemUI/src/com/android/keyguard/KeyguardClockSwitch.java
   673 packages/SystemUI/customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt
 47191 total
```

### Correction to the task brief

The brief said
`packages/SystemUI/customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt`
does **not** exist in AOSP 13. It does: the fetch above returns **HTTP 200** and
the file is a real AOSP 13 file. The class still lives in
`com.android.systemui.shared.clocks` inside the `SystemUICustomizationLib`
module, exactly where the LineageOS 20 patch expects it. Patch 0003 was
therefore **ported, not dropped**.

The keyguard clock API also exists on 13: `com.android.systemui.plugins.ClockController`
is declared in
`packages/SystemUI/plugin/src/com/android/systemui/plugins/ClockProviderPlugin.kt`
(it is not a separate file, which is why a naive file lookup misses it), and it
exposes `val events: ClockEvents` plus `ClockEvents.onTimeFormatChanged(boolean)`.
Java sees `getEvents().onTimeFormatChanged(...)`, which is what the patch calls.

---

## 2. Framework — per-patch and cumulative `git apply --check`

```
$ cd /tmp/opencode/verify-fw   # pristine files fetched from android-13.0.0_r83
$ for p in patches/framework-a13/000*.patch; do git apply --check "$p"; done
0001-power-manager-aos-power-profiles.patch -> clean (exit 0)
0002-settings-aos-keys.patch -> clean (exit 0)
0003-am-dumpsys-aos.patch -> clean (exit 0)
0004-services-core-android-bp.patch -> clean (exit 0)

$ git apply patches/framework-a13/0001-*.patch 0002-*.patch 0003-*.patch 0004-*.patch
exit 0 (cumulative apply OK)

$ git status --short
 M frameworks/base/core/java/android/provider/Settings.java
 M frameworks/base/services/core/Android.bp
 M frameworks/base/services/core/java/com/android/server/am/ActivityManagerService.java
 M frameworks/base/services/core/java/com/android/server/power/PowerManagerService.java
?? frameworks/base/services/core/java/com/android/server/power/AosPowerProfileController.java

$ git apply -R patches/framework-a13/0004-*.patch 0003-*.patch 0002-*.patch 0001-*.patch
exit 0 (reverse OK)
$ git status --short   # back to pristine
(empty)
```

No `-3`, no `--fuzz`, no `patch -p1 -F`. The four patches are regenerated from
the real A13 files, so line numbers and context are A13 line numbers.

## 3. SystemUI — sequential `git apply --check`

0002 edits `res/values/aos_strings.xml`, a file created by 0001, and 0003 uses
the `AosSettings` constant created by 0001. 0002/0003 are therefore checked on
top of their dependencies (the apply script applies them in this order).

```
$ cd /tmp/opencode/verify-su   # pristine frameworks/base content from android-13.0.0_r83
$ git apply --check patches/systemui-a13/0001-*.patch
0001 clean (exit 0)
$ git apply patches/systemui-a13/0001-*.patch
0001 applied
$ git apply --check patches/systemui-a13/0002-*.patch   # 0002 depends on 0001
0002 clean on top of 0001
$ git apply patches/systemui-a13/0002-*.patch
0002 applied
$ git apply --check patches/systemui-a13/0003-*.patch
0003 clean on top of 0001+0002
$ git apply patches/systemui-a13/0003-*.patch
0003 applied (cumulative 0001+0002+0003 OK)

$ git apply -R patches/systemui-a13/0003-*.patch 0002-*.patch 0001-*.patch
exit 0 (reverse OK)
$ git status --short   # back to pristine
(empty)
```

---

## 4. `scripts/apply-a13-patches.sh` — real runs

Tree `/tmp/opencode/verify-full` was reset to pristine before the run.

```
$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/verify-full --dry-run
...
  CHECK OK   [framework] 0001-power-manager-aos-power-profiles.patch
  CHECK OK   [framework] 0002-settings-aos-keys.patch
  CHECK OK   [framework] 0003-am-dumpsys-aos.patch
  CHECK OK   [framework] 0004-services-core-android-bp.patch
  CHECK OK   [systemui] 0001-systemui-aos-tile-and-metrics-provider.patch
  CHECK OK   [systemui] 0002-systemui-status-bar-metrics-indicator.patch
  CHECK OK   [systemui] 0003-systemui-keyguard-clock-format.patch

DRY-RUN: cumulative chain applies cleanly (no files were modified).
exit=0

$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/verify-full
  APPLIED    [framework] 0001-power-manager-aos-power-profiles.patch
  APPLIED    [framework] 0002-settings-aos-keys.patch
  APPLIED    [framework] 0003-am-dumpsys-aos.patch
  APPLIED    [framework] 0004-services-core-android-bp.patch
  APPLIED    [systemui] 0001-systemui-aos-tile-and-metrics-provider.patch
  APPLIED    [systemui] 0002-systemui-status-bar-metrics-indicator.patch
  APPLIED    [systemui] 0003-systemui-keyguard-clock-format.patch

Done. AOS AOSP 13 patches applied.

$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/verify-full   # second run (idempotent)
  SKIP       [framework] 0001-power-manager-aos-power-profiles.patch (already applied)
  SKIP       [framework] 0002-settings-aos-keys.patch (already applied)
  SKIP       [framework] 0003-am-dumpsys-aos.patch (already applied)
  SKIP       [framework] 0004-services-core-android-bp.patch (already applied)
  SKIP       [systemui] 0001-systemui-aos-tile-and-metrics-provider.patch (already applied)
  SKIP       [systemui] 0002-systemui-status-bar-metrics-indicator.patch (already applied)
  SKIP       [systemui] 0003-systemui-keyguard-clock-format.patch (already applied)

Done. AOS AOSP 13 patches applied.

$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/verify-full --dry-run   # on patched tree
All patches are already applied to this tree; nothing would change.

$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/verify-full --reverse
  REVERSED   [systemui] 0003-systemui-keyguard-clock-format.patch
  REVERSED   [systemui] 0002-systemui-status-bar-metrics-indicator.patch
  REVERSED   [systemui] 0001-systemui-aos-tile-and-metrics-provider.patch
  REVERSED   [framework] 0004-services-core-android-bp.patch
  REVERSED   [framework] 0003-am-dumpsys-aos.patch
  REVERSED   [framework] 0002-settings-aos-keys.patch
  REVERSED   [framework] 0001-power-manager-aos-power-profiles.patch

Done. AOS AOSP 13 patches reversed.

$ cd /tmp/opencode/verify-full && git status --short   # pristine again
(empty)
```

`repo`-style layout (source root is not a git repo, `frameworks/base` is its own
repo — the normal `repo sync` layout) was tested too:

```
$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/verify-repo
  APPLIED    [framework] 0001-power-manager-aos-power-profiles.patch
  ... (all 7 applied) ...
Done. AOS AOSP 13 patches applied.
exit=0
$ cd /tmp/opencode/verify-repo/frameworks/base && git status --short | wc -l
16
```

---

## 4b. Structural validators

Two repo tools were updated so they accept a patch header block (leading `#`
comment lines) and absolute patch paths. Both changes are real fixes, not
workarounds: `git apply` itself ignores the header comments.

```
$ python3 scripts/check-patches.py patches/framework-a13/*.patch patches/systemui-a13/*.patch
[ OK ] patches/framework-a13/0001-power-manager-aos-power-profiles.patch
       target='android-13.0.0_r83   (AOSP 13, platform/frameworks/base)' apply-from='Android source root (the directory that contains frameworks/)'
       files=2 hunks=5 added=255 removed=0 context=24
...
checked 7 patch file(s): 7 ok, 0 failed
totals: files=19 hunks=38 added=1550 removed=3
RESULT: PASS (structural diff check only; run `git apply --check` and a real build in CI)
exit=0

$ python3 scripts/verify-framework-patches.py --dir patches/framework-a13 --tree /tmp/opencode/verify-fw --cumulative
AOS framework patch syntax check: 4 patch(es) in patches/framework-a13
  [OK  ] 0001-power-manager-aos-power-profiles.patch: files=2 hunks=5 +255/-0
  [OK  ] 0002-settings-aos-keys.patch: files=1 hunks=2 +126/-0
  [OK  ] 0003-am-dumpsys-aos.patch: files=1 hunks=2 +74/-0
  [OK  ] 0004-services-core-android-bp.patch: files=1 hunks=1 +17/-0
Dry-run git apply --check against /tmp/opencode/verify-fw
  [OK  ] 0001-power-manager-aos-power-profiles.patch
  [OK  ] 0002-settings-aos-keys.patch
  [OK  ] 0003-am-dumpsys-aos.patch
  [OK  ] 0004-services-core-android-bp.patch
  [OK  ] cumulative apply in order
RESULT: OK (diff syntax valid; this is NOT a compilation check)
exit=0
```

The legacy `patches/framework/` set still passes the same verifier after the
change.

## 4c. Final reproduction from a brand-new fetch

A clean directory (`/tmp/opencode/final-check`) was populated from scratch with
the documented `curl | base64 -di` pipeline for every file the patches touch,
committed as pristine, then driven end-to-end by the script:

```
$ # fresh fetches of every file the patches touch (HTTP code per file)
200 services/core/java/com/android/server/power/PowerManagerService.java
200 core/java/android/provider/Settings.java
200 services/core/java/com/android/server/am/ActivityManagerService.java
200 services/core/Android.bp
200 packages/SystemUI/customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt
200 packages/SystemUI/res/layout/status_bar.xml
200 packages/SystemUI/res/values/config.xml
200 packages/SystemUI/src/com/android/keyguard/KeyguardClockSwitch.java
200 packages/SystemUI/src/com/android/systemui/qs/tileimpl/QSFactoryImpl.java
200 packages/SystemUI/src/com/android/systemui/statusbar/phone/fragment/CollapsedStatusBarFragment.java

$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/final-check --dry-run
  CHECK OK   [framework] 0001-power-manager-aos-power-profiles.patch
  CHECK OK   [framework] 0002-settings-aos-keys.patch
  CHECK OK   [framework] 0003-am-dumpsys-aos.patch
  CHECK OK   [framework] 0004-services-core-android-bp.patch
  CHECK OK   [systemui] 0001-systemui-aos-tile-and-metrics-provider.patch
  CHECK OK   [systemui] 0002-systemui-status-bar-metrics-indicator.patch
  CHECK OK   [systemui] 0003-systemui-keyguard-clock-format.patch

DRY-RUN: cumulative chain applies cleanly (no files were modified).

$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/final-check
  APPLIED    [framework] 0001-power-manager-aos-power-profiles.patch
  APPLIED    [framework] 0002-settings-aos-keys.patch
  APPLIED    [framework] 0003-am-dumpsys-aos.patch
  APPLIED    [framework] 0004-services-core-android-bp.patch
  APPLIED    [systemui] 0001-systemui-aos-tile-and-metrics-provider.patch
  APPLIED    [systemui] 0002-systemui-status-bar-metrics-indicator.patch
  APPLIED    [systemui] 0003-systemui-keyguard-clock-format.patch

Done. AOS AOSP 13 patches applied.

$ git -C /tmp/opencode/final-check status --short | wc -l
16

$ ./scripts/apply-a13-patches.sh --tree /tmp/opencode/final-check --reverse
  ... all 7 reversed ...
$ git -C /tmp/opencode/final-check status --short | wc -l
0
```

## 5. Patch inventory

```
$ sha256sum patches/framework-a13/*.patch patches/systemui-a13/*.patch
bbcb30a34a9a4053cfa0b86396d6823c5694d84be58a5fbe25b903a515b6de32  patches/framework-a13/0001-power-manager-aos-power-profiles.patch
6dd13e540391437d2d4ed5a63b2e5a024de2f547895efb72be4b34f2f62dd8a7  patches/framework-a13/0002-settings-aos-keys.patch
8bef5134a840710882f71b1527d902f15d2f61a45d3b82c0379abbfb54129fdd  patches/framework-a13/0003-am-dumpsys-aos.patch
d6a6f7ce3567e0a4f2b5784dce304c2c1e350b633299fe6d04d1e420a596ada7  patches/framework-a13/0004-services-core-android-bp.patch
bb858d71af5c7ae30e752c73c216fa0a2afbc557843d270a76f03a9a1118d304  patches/systemui-a13/0001-systemui-aos-tile-and-metrics-provider.patch
baa7038d58d93b8738fc98a3205cd1854d8f56b29fc0545ecc7188c9aad98558  patches/systemui-a13/0002-systemui-status-bar-metrics-indicator.patch
6ab46fb898b941c4cd9e471c5216b824549fd6aac35ce5cb545b5b76a1b04cad  patches/systemui-a13/0003-systemui-keyguard-clock-format.patch
```

`git apply --numstat` (added/removed per file):

```
== 0001-power-manager-aos-power-profiles.patch
250  0  frameworks/base/services/core/java/com/android/server/power/AosPowerProfileController.java
5    0  frameworks/base/services/core/java/com/android/server/power/PowerManagerService.java
== 0002-settings-aos-keys.patch
126  0  frameworks/base/core/java/android/provider/Settings.java
== 0003-am-dumpsys-aos.patch
74   0  frameworks/base/services/core/java/com/android/server/am/ActivityManagerService.java
== 0004-services-core-android-bp.patch
17   0  frameworks/base/services/core/Android.bp
== 0001-systemui-aos-tile-and-metrics-provider.patch
32   0  packages/SystemUI/res/drawable/ic_qs_aos_control.xml
25   0  packages/SystemUI/res/values/aos_strings.xml
2    2  packages/SystemUI/res/values/config.xml
334  0  packages/SystemUI/src/com/android/systemui/aos/AosMetricsProvider.java
98   0  packages/SystemUI/src/com/android/systemui/aos/AosSettings.java
11   1  packages/SystemUI/src/com/android/systemui/qs/tileimpl/QSFactoryImpl.java
209  0  packages/SystemUI/src/com/android/systemui/qs/tiles/AosTile.java
== 0002-systemui-status-bar-metrics-indicator.patch
16   0  packages/SystemUI/res/layout/status_bar.xml
22   0  packages/SystemUI/res/values/aos_dimens.xml
5    0  packages/SystemUI/res/values/aos_strings.xml
195  0  packages/SystemUI/src/com/android/systemui/aos/AosStatusMetricsController.java
12   0  packages/SystemUI/src/com/android/systemui/statusbar/phone/fragment/CollapsedStatusBarFragment.java
== 0003-systemui-keyguard-clock-format.patch
55   0  packages/SystemUI/customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt
62   0  packages/SystemUI/src/com/android/keyguard/KeyguardClockSwitch.java
```

---

## 6. Semantics spot-check on the patched A13 tree

```
$ grep -n "public static final String AOS_" frameworks/base/core/java/android/provider/Settings.java
4633:        public static final String AOS_POWER_PROFILE = "aos_power_profile";
4667:        public static final String AOS_STATUS_METRICS = "aos_status_metrics";
4699:        public static final String AOS_LOCK_CLOCK_FORMAT = "aos_lock_clock_format";
4715:        public static final String AOS_QS_LAYOUT = "aos_qs_layout";

$ grep -n "PUBLIC_SETTINGS.add(AOS_" frameworks/base/core/java/android/provider/Settings.java
5709:            PUBLIC_SETTINGS.add(AOS_POWER_PROFILE);
5710:            PUBLIC_SETTINGS.add(AOS_STATUS_METRICS);
5711:            PUBLIC_SETTINGS.add(AOS_LOCK_CLOCK_FORMAT);
5712:            PUBLIC_SETTINGS.add(AOS_QS_LAYOUT);

$ grep -n "mAosPowerProfileController" frameworks/base/services/core/java/com/android/server/power/PowerManagerService.java
300:    private final AosPowerProfileController mAosPowerProfileController;
1061:        mAosPowerProfileController = new AosPowerProfileController(mContext);
1316:        mAosPowerProfileController.systemReady();
4632:        mAosPowerProfileController.dump(pw);

$ grep -n "dumpAos\|\"aos\".equals" frameworks/base/services/core/java/com/android/server/am/ActivityManagerService.java
9419:                dumpAos(pw);
9430:    private void dumpAos(PrintWriter pw) {
9839:            } else if ("aos".equals(cmd)) {
9841:                    dumpAos(pw);

$ grep -rn "TILE_SPEC =\|AOS_CONTROL_CENTER_PACKAGE =\|STATUS_METRICS_KNOWN_MASK =\|MAX_SEGMENTS =\|AOS_CLOCK_PATTERN_MAX_LENGTH =" ...
AosTile.java:65:    public static final String TILE_SPEC = "aos_control";
AosTile.java:73:    public static final String AOS_CONTROL_CENTER_PACKAGE = "dev.aos.controlcenter";
AosSettings.java:70:    public static final int STATUS_METRICS_KNOWN_MASK = 0xF;
AosStatusMetricsController.java:60:    public static final int MAX_SEGMENTS = 3;
AnimatableClockView.kt:687:        private const val AOS_CLOCK_PATTERN_MAX_LENGTH = 24
```

Power-profile mapping (`balanced=schedutil`, `performance`, `powersave`), the
`/system/bin/aosd power-profile` exec with a 2 s timeout, the `ContentObserver`,
and the PUBLIC_SETTINGS allowlist are unchanged from the AOSP 14 patch.

---

## 7. What actually changed for AOSP 13

Framework: the four AOSP 14 hunks applied unchanged in substance. They were
regenerated on the real A13 files so the hunk headers match A13 line numbers.
API checks done against the fetched A13 sources:

* `PowerManagerService` has `mScreenUndimDetector`, the same constructor tail,
  `systemReady()` and `dumpInternal()` insertion points.
* `ActivityManagerService` has `mProcessList.getLruProcessesLOSP()`,
  `ActivityManager.isProcStateBackground()`/`isProcStateCached()`,
  `ProcessRecord.getCurProcState()`/`isPersistent()`/`hasActivities()` and
  `mProcessList.getMemoryInfo()`.
* `Settings.java` has the `SCREEN_BRIGHTNESS_MODE_AUTOMATIC` insertion point,
  `@Readable`, and the `PUBLIC_SETTINGS` block ending at `APPLY_RAMPING_RINGER`.
* `services/core/Android.bp` still globs `java/**/*.java`; the new
  `aos-services-sources` filegroup is standalone and not wired into a target
  (avoids a duplicate-source rule).

SystemUI:

* 0001: only `QSFactoryImpl.java` context differed (one import line fewer; the
  stock-tile guard comment in AOSP 13 says "not Debuggable", LineageOS says
  "not Eng"). `res/values/config.xml` has a different tile list (AOSP 13 has no
  `wifi,cell,nfc`, and ends the default list with a SafetyCenter `custom(...)`
  entry); `aos_control` is prepended to both lists. `QSTileImpl` constructor
  signature, `mHandler`/`mUiHandler`, `BooleanState.secondaryLabel` /
  `handlesLongClick` and `MetricsProto.MetricsEvent.QS_CUSTOM` (value 268) all
  exist on 13.
* 0002: `CollapsedStatusBarFragment` has the same `onDestroy`/`onViewCreated`
  entry points and `status_bar.xml` has the same `status_bar_end_side_content`
  container; only line offsets changed.
* 0003: **kept and ported** (see correction above). `AnimatableClockView.kt`
  exists on 13 and its `refreshFormat(boolean)` + `LogBuffer` lambda shape are
  identical; the AOS override sits before the stock `when` block.
  `KeyguardClockSwitch.java` on 13 lacks the `onAttachedToWindow` override, so
  the patch adds it; the format refresh goes through
  `mClock.getEvents().onTimeFormatChanged(...)`, which is the A13 API (verified
  in `ClockProviderPlugin.kt`, `interface ClockController { val events }`,
  `ClockEvents.onTimeFormatChanged`).

Known non-code limits (unchanged from earlier work): SystemUI may be denied
sysfs reads by SELinux, in which case the tile shows `STATE_UNAVAILABLE` and the
status metric hides; `/system/bin/aosd` may be absent, in which case the power
profile is persisted but the governor is unchanged and `dumpsys power` reports
`helper= missing`.

---

## 8. Commands to reproduce

```sh
# 1) fresh test tree
mkdir -p /tmp/opencode/a13/frameworks/base
cd /tmp/opencode/a13
base=https://android.googlesource.com/platform/frameworks/base/+/refs/tags/android-13.0.0_r83
for p in \
  services/core/java/com/android/server/power/PowerManagerService.java \
  core/java/android/provider/Settings.java \
  services/core/java/com/android/server/am/ActivityManagerService.java \
  services/core/Android.bp ; do
  mkdir -p "frameworks/base/$(dirname "$p")"
  curl -sL "$base/$p?format=TEXT" | base64 -di > "frameworks/base/$p"
done
git init -q && git add -A && git commit -qm pristine

# 2) apply all
/path/to/AOS/scripts/apply-a13-patches.sh --tree /tmp/opencode/a13 --dry-run
/path/to/AOS/scripts/apply-a13-patches.sh --tree /tmp/opencode/a13

# 3) compile (NOT done here) on a real AOSP 13 tree
source build/envsetup.sh
lunch aosp_x86_64-userdebug
m framework services SystemUI
```
