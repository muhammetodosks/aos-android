# AOS SystemUI patches — AOSP 13 (`android-13.0.0_r83`)

Source-level patches for `platform/frameworks/base` on **plain AOSP 13**,
tag **`android-13.0.0_r83`**. This is the SystemUI patch set the build script
must apply for the AOSP 13 image. It is separate from `patches/systemui/`
(LineageOS 20); do not apply both.

**Build status: NOT COMPILED.** These are source patches verified with
`git apply --check` on the real A13 files. No `m SystemUI`, no Soong, no
emulator run.

## Apply

From `<android source root>/frameworks/base` (patch paths start at
`packages/SystemUI/...`):

```sh
cd $ANDROID_BUILD_TOP/frameworks/base
for p in /path/to/AOS/patches/systemui-a13/[0-9][0-9][0-9][0-9]-*.patch; do
    git apply --check "$p" || { echo "ABORT: $p"; exit 1; }
    git apply "$p"
done
```

Or, jointly with the framework set:

```sh
/path/to/AOS/scripts/apply-a13-patches.sh --tree $ANDROID_BUILD_TOP --dry-run
/path/to/AOS/scripts/apply-a13-patches.sh --tree $ANDROID_BUILD_TOP
/path/to/AOS/scripts/apply-a13-patches.sh --tree $ANDROID_BUILD_TOP --reverse
```

Order is **0001 → 0002 → 0003**:

```
0001 (AosTile + AosMetricsProvider + AosSettings + QSFactoryImpl + config.xml)
  ├── 0002 (status bar metric TextView; appends to aos_strings.xml from 0001)
  └── 0003 (keyguard clock format; uses AosSettings from 0001)
```

0002/0003 are clean on top of their dependencies; 0002 cannot apply on a
pristine tree because it edits `res/values/aos_strings.xml`, which 0001 creates.
The apply script handles this ordering.

## Patch set

| # | Files | Purpose |
|---|---|---|
| 0001 | 5 new (`AosTile.java`, `AosMetricsProvider.java`, `AosSettings.java`, `aos_strings.xml`, `ic_qs_aos_control.xml`), 2 modified (`QSFactoryImpl.java`, `res/values/config.xml`) | `aos_control` QS tile, metrics provider, settings mirror, injection, default tile lists |
| 0002 | 2 new (`AosStatusMetricsController.java`, `aos_dimens.xml`), 3 modified (`status_bar.xml`, `CollapsedStatusBarFragment.java`, `aos_strings.xml`) | optional status-bar metrics indicator |
| 0003 | 2 modified (`KeyguardClockSwitch.java`, `AnimatableClockView.kt`) | AOS lock-screen clock format |

No `Android.bp` change: `SystemUI-core` globs `src/**/*.java`, and the
customization module already compiles `AnimatableClockView.kt`.

## Contract (unchanged)

* Tile spec `aos_control`; package constant `dev.aos.controlcenter`; the tile is
  a status tile, not a toggle; click opens the Control Center, long-press adds
  `aos.screen=cpu`; refreshes every 5 s while visible; degrades to
  `Tile.STATE_UNAVAILABLE` when no kernel nodes are readable.
* `aos_status_metrics` int bitmask: `1` CPU frequency, `2` RAM %, `4` thermal,
  `8` governor. Unknown bits are masked with `0xF`. At most 3 segments, priority
  thermal > RAM > frequency > governor. `0` = off, indicator `GONE` by default.
* `aos_lock_clock_format` string: `SimpleDateFormat` pattern, `<= 24` chars, no
  control characters, must construct a `SimpleDateFormat`; otherwise the system
  12/24-hour format is used. Applied in `AnimatableClockView.refreshFormat()`;
  re-triggered by `KeyguardClockSwitch` through
  `ClockController.getEvents().onTimeFormatChanged(...)`.

## AOSP 13 vs LineageOS 20

* 0001: `QSFactoryImpl` differs only by context (AOSP has one import fewer and
  the stock-tile comment says "not Debuggable" instead of "not Eng"). The
  `config.xml` tile lists are AOSP 13's (no `wifi,cell,nfc`; SafetyCenter
  `custom(...)` entry), with `aos_control` prepended to both. `QSTileImpl`'s
  constructor, `mHandler`/`mUiHandler`, `BooleanState.secondaryLabel`,
  `handlesLongClick` and `MetricsEvent.QS_CUSTOM` (268) all exist on 13.
* 0002: same fragment lifecycle entry points and status-bar container; only
  offsets changed.
* 0003: **ported, not dropped.** Contrary to the earlier assumption,
  `packages/SystemUI/customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt`
  exists in AOSP 13 (HTTP 200 on `android-13.0.0_r83`). `ClockController` is
  declared in
  `packages/SystemUI/plugin/src/com/android/systemui/plugins/ClockProviderPlugin.kt`
  and exposes `val events` → Java `getEvents()`, with
  `ClockEvents.onTimeFormatChanged(boolean)`. The A13
  `KeyguardClockSwitch` has no `onAttachedToWindow` override yet; the patch adds
  it and registers the settings observer there.

## Verification

`docs/evidence/port-a13.md` records the real transcripts: fetch HTTP codes,
`git apply --check`, cumulative apply and reverse, plus the apply-script runs.
Nothing was compiled.
