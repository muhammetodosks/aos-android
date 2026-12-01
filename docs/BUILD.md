# AOS — Build Guide (local vs CI)

AOS is built in **two places**, on purpose:

| Where | What | Why |
|---|---|---|
| This machine (7.7 GiB RAM, 4 threads) | prebuilt emulator image, AOS Control Center APK, patch lint/apply | full AOSP cannot run here (docs/CONSTRAINTS.md) |
| GitHub Actions / big runner (16 GiB+, 8+ cores, 200 GiB disk) | full LineageOS 21 tree + AOS patches → boot/system/vendor images | only place a real ROM build happens |

Nothing in this document was produced by a full local ROM build.
See [Evidence](#evidence) for exactly what has and has not been executed.

---

## 1. Hardware reality (measured, not assumed)

`scripts/env-check.sh` on the development machine:

- RAM: **7837 MiB** total (~4.3–5.0 GiB available) + 10 GiB swap
- CPU: **4** logical cores (i5-7200U, 2C/4T), KVM available
- Root disk: **438 GiB**, ~29 GiB free at check time
- `/mnt/anka`: **672 GiB** free (AOSP checkout belongs here, not on `/`)
- Java: OpenJDK **17.0.21.1**, git 2.43.0, repo 2.71, adb 1.0.41
- Prebuilt: `~/android-sdk-local/system-images/android-30/aosp_atd/x86_64`
  (system.img 3083 MiB, vendor.img 67 MiB, ramdisk.img 2 MiB, kernel-ranchu 15 MiB)

AOSP `m` at `-j8` peaks well above 12 GiB RSS (Soong + javac + kotlinc + dex +
ninja linkers, each linker can take 1–2 GiB). On 7.7 GiB the OOM killer ends the
build; swap only makes it slower. That is why the local path never invokes `m`.

---

## 2. Local commands

All commands run from the repository root. Scripts are location-independent.

### 2.1 Environment check

```bash
make env            # or: ./scripts/env-check.sh
```

Prints one `PASS` / `WARN` / `FAIL` line per item with real numbers
(RAM, swap, cores, disk, java, git, repo, adb, emulator, prebuilt, KVM).
Exit code 1 only when an item is `FAIL`; `WARN` is expected here.

### 2.2 Prebuilt base

```bash
make prebuilt       # or: ./scripts/fetch-prebuilt.sh
```

- Finds `$AOS_PREBUILT_DIR` (default `~/android-sdk-local/system-images/android-30/aosp_atd/x86_64`).
- Verifies `system.img`, `vendor.img`, `ramdisk.img`, `kernel-ranchu` exist and
  are not truncated; writes `releases/prebuilt-manifest.txt` with sizes and sha256.
- If `AOS_PREBUILT_URL` is set, downloads an official Android-x86/LineageOS GSI
  into `releases/`. A failed download or missing local image is a **WARN and
  exit 0** (offline-safe). Use `--strict` to make it fatal, `--no-hash` to skip hashing.

```bash
# optional: fetch an official GSI
AOS_PREBUILT_URL=https://example.invalid/lineage-21-gsi.img ./scripts/fetch-prebuilt.sh
```

### 2.3 Control Center APK (the only locally built artifact)

```bash
make app            # or: ./scripts/build-app.sh [--clean] [-- <gradle args>]
```

Gradle is RAM-capped exactly as required:

```
--max-workers=2 --no-daemon -Dorg.gradle.jvmargs=-Xmx1536m -Dorg.gradle.parallel=false
```

Requires `apps/aos-control-center` with a Gradle wrapper (or `gradle` in PATH)
and JDK 17. Output is validated with `unzip -t` and copied to
`releases/AOS-Control-Center.apk`, with size and sha256 printed.

Expected: first build 2–5 min (dependency downloads), incremental 1–2 min,
RSS ~1.5–2.5 GiB. No AOSP source tree is touched.

### 2.4 Emulator (prebuilt ATD image)

```bash
make run-emulator   # or: ./scripts/run-emulator.sh
```

- AVD: `$AOS_AVD` (default `MusicKingATD` when present, else first AVD).
- Flags: `-memory 1536 -no-window -no-audio -no-boot-anim -gpu swiftshader_indirect -no-snapshot`.
- Waits up to `$AOS_BOOT_TIMEOUT` (default 300 s) for `sys.boot_completed=1`,
  prints `ro.build.fingerprint`, release, SDK, product, ABI.
- `trap` shuts the emulator down on exit/timeout; reuses an already-booted
  `emulator-5554` instead of starting a second one.
- Log: `releases/emulator-5554.log` (gitignored).

Expected with KVM: boot in ~35–90 s. `AOS_KEEP_RUNNING=1` leaves it up.

### 2.5 Patches — lint locally, apply on CI/server

```bash
make patches-check                 # lint every patches/*/*.patch
make patches-check AOSP_TREE=/path/to/aosp   # lint + dry-run against a tree
./scripts/apply-patches.sh /path/to/aosp     # real apply (idempotent)
```

Patch sources: `patches/{systemui,framework,settings,kernel}/*.patch`
(git-style unified diffs with `a/` `b/` prefixes).

Per patch the script:
1. reverse-check (`git apply --reverse --check`) → already applied → `SKIP`;
2. forward-check `-p1`, then `-p0`, then `-p2`;
3. apply, or in `--dry-run` report `would-apply`.

The target must be a git working tree. Summary is printed and written to
`releases/patch-apply.log`; exit 1 if any patch fails or is malformed.
`--lint-only` validates diffs without a tree.

---

## 3. CI full build (the only real ROM build)

Workflow: [`ci/aos-full-build.yml`](../ci/aos-full-build.yml).

**Enablement:** GitHub only runs workflows from `.github/workflows/`, so copy it
once and commit that copy (or symlink it) before the first run:

```bash
mkdir -p .github/workflows
cp ci/aos-full-build.yml .github/workflows/aos-full-build.yml
```

**Runner requirements**

| Resource | Minimum | Notes |
|---|---|---|
| RAM | 16 GiB | 32 GiB recommended; 7 GiB stock runner OOMs |
| Cores | 4+ | build uses `m -j8` |
| Disk | 200 GiB free | sync + out/ + ccache; stock runner has ~65 GiB |

`workflow_dispatch` inputs: `runner` (label, default `ubuntu-22.04`),
`target` (default `aos_x86_64`), `repo_branch` (default `lineage-21.0`),
`allow_tight_disk` (default `false`).

**Pipeline**

1. checkout AOS, print cores/RAM/disk.
2. free disk (best effort, ~20–30 GiB) — cannot replace a large runner.
3. **disk guard**: abort unless ≥140 GiB free (override: `allow_tight_disk=true`,
   documented as expected-to-fail).
4. install LineageOS build deps + ccache (`CCACHE_MAXSIZE=20G`), JDK 17.
5. restore ccache (`actions/cache@v4`).
6. `repo init -u https://github.com/LineageOS/android.git -b lineage-21.0 --depth=1`.
7. `repo sync -c -j$(nproc) --force-sync --no-clone-bundle --no-tags`
   with a **12 GiB free-disk guard** checked every 60 s.
8. copy `device/aos_x86_64` into the tree (if present).
9. `./scripts/apply-patches.sh aosp` (same idempotent logic as locally).
10. `source build/envsetup.sh`, `breakfast aos_x86_64`, `m -j8`.
11. copy `boot.img system.img vendor.img ramdisk.img` to `artifacts/`,
    upload as `aos-images-<target>-<sha>` (14-day retention).

**Placeholder-target honesty:** `aos_x86_64` only exists once
`device/aos_x86_64` (product makefile + BoardConfig) is in the repo. Without it
the workflow logs a warning and falls back to `aosp_x86_64` so the toolchain and
patches are still exercised. **A fallback build is an AOSP emulator image, not
an AOS ROM**, and the job summary says so.

**Expected CI times** (cold, 8-core/32 GiB): sync 20–45 min, build 3–6 h,
ccache-warm rebuild 1–2 h. On 4 vCPU/16 GiB expect the upper bound or worse.
**Expected CI disk:** checkout 40–60 GiB, `out/` 80–150 GiB, ccache ≤20 GiB
→ plan for 200 GiB.

---

## 4. Disk / RAM math

| Item | Size |
|---|---|
| ATD prebuilt image (4 files) | ~3.2 GiB |
| Control Center APK + build dir | < 100 MiB |
| Patch log / manifests | < 1 MiB |
| **Local total** | **~3.5 GiB** (29 GiB free is fine) |
| LineageOS 21 checkout | 40–60 GiB |
| Full `out/` tree | 80–150 GiB |
| ccache | ≤ 20 GiB |
| **CI total** | **150–250 GiB** |

RAM: local Gradle is capped at 1.5 GiB heap + 2 workers; a full build needs
16 GiB (32 recommended). The local machine has 7.7 GiB → CI or nothing.

---

## 5. Makefile targets

```
make env            # RAM/cores/disk/java/git/repo/adb/emulator checks
make prebuilt       # verify + optional download of prebuilt base
make app            # RAM-limited APK build
make patches-check  # patch lint; dry-run when AOSP_TREE is set
make ci-lint        # bash -n, shellcheck, YAML parse, Makefile dry-run
make run-emulator   # boot ATD headless, print fingerprint, shut down
```

---

## 6. Evidence

Environment: Linux x86_64, OpenJDK 17.0.21.1, shellcheck 0.9.0,
bash 5.x, captured 2026-12-01 (UTC) on the development machine.
No CI workflow has been executed.

### 6.1 env-check (executed)

```
$ bash scripts/env-check.sh
AOS environment check
  date:    2026-12-01T20:17:39Z
  host:    Linux 7.0.0-44-generic x86_64
  repo:    .../ensemble-steady-orbit-aos-team#ng07uo-build-ci-eng

[WARN] RAM          7837 MiB total (7.7 GiB), 4444 MiB available — full AOSP build impossible here; prebuilt + CI strategy required
[PASS] Swap         10239 MiB — swap present but not a build substitute
[WARN] Cores        4 logical cores — fine for -j2 app builds, too slow for full AOSP
[WARN] Disk         28.9 GiB free of 438.0 GiB on / — enough for prebuilt images + APK, not a full build
[INFO] /mnt/anka    672.4 GiB free — candidate for AOSP checkout
[PASS] Java         OpenJDK 17.0.21.1 — LineageOS 21 expects JDK 17
[PASS] Git          2.43.0
[PASS] Repo         2.71 at /home/mami/bin/repo — used on CI / AOSP sync
[PASS] Adb          1.0.41 (platform-tools 35.0.0-11411520) at /usr/bin/adb
[PASS] Emulator     36.6.11.0 — 4 AVD(s) available
[PASS] Prebuilt     ATD images found in /home/mami/android-sdk-local/system-images/android-30/aosp_atd/x86_64
[PASS] KVM          /dev/kvm accessible — emulator can use hardware acceleration

RESULT: 8 PASS, 3 WARN, 0 FAIL
env-check: OK with warnings — WARN is expected on the 8 GB local machine.
```

Exit code 0. WARN on RAM/cores/disk is the correct outcome for this machine.

### 6.2 Syntax and lint (executed)

```
$ for f in scripts/*.sh; do bash -n "$f"; done          # rc=0
$ shellcheck -x scripts/*.sh                            # rc=0, no findings
$ make ci-lint
== bash -n ==
  OK scripts/apply-patches.sh
  OK scripts/build-app.sh
  OK scripts/env-check.sh
  OK scripts/fetch-prebuilt.sh
  OK scripts/run-emulator.sh
== shellcheck ==
  OK shellcheck
== YAML ==
  OK ci/aos-full-build.yml
== Makefile ==
  OK Makefile targets parse
```

### 6.3 Prebuilt verification (executed)

```
$ bash scripts/fetch-prebuilt.sh
[ OK ] system.img       3083 MiB  6cf6030637491e94…
[ OK ] vendor.img         67 MiB  0225634e40393fac…
[ OK ] ramdisk.img         2 MiB  150546702f81ac9d…
[ OK ] kernel-ranchu      15 MiB   e9583f18313882e0…
AOS_PREBUILT_URL not set — skipping optional GSI download (offline-safe).
RESULT: prebuilt base READY
```

`releases/prebuilt-manifest.txt` written (gitignored with the images).

### 6.4 Patch apply + idempotency (executed on a synthetic tree)

The repo currently contains no AOS patches in this worktree, so the script was
tested on a throw-away git tree in `/tmp/opencode/aos-patchtest`:

```
$ ./scripts/apply-patches.sh <tree> --dry-run
  [ OK ] patches/systemui/0001-aos-tile.patch — would apply with -p1 (dry-run, no changes)

$ ./scripts/apply-patches.sh <tree>
  [ OK ] patches/systemui/0001-aos-tile.patch — applied with -p1
RESULT: 1 applied, 0 already-applied, 0 would-apply, 0 failed

$ ./scripts/apply-patches.sh <tree>          # second run
  [SKIP] patches/systemui/0001-aos-tile.patch — already applied (-p1 reverse check passed)

$ ./scripts/apply-patches.sh <tree>          # patch with wrong context
  [FAIL] patches/framework/0002-broken.patch — does not apply (tried -p1/-p0/-p2)
RESULT: 0 applied, 1 already-applied, 0 would-apply, 1 failed   # exit 1

$ ./scripts/apply-patches.sh --lint-only     # garbage file present
  [FAIL] patches/kernel/0003-garbage.patch — not a parseable unified diff
RESULT: 3 patch(es), 1 invalid                                  # exit 1
```

Dry-run wrote nothing; second run proved idempotency; failures exit 1.

### 6.5 Emulator boot (executed)

```
$ AOS_BOOT_TIMEOUT=240 bash scripts/run-emulator.sh
starting: ... -avd MusicKingATD -port 5554 -no-window -no-audio -no-boot-anim \
          -gpu swiftshader_indirect -memory 1536 -no-snapshot
waiting up to 240s for sys.boot_completed ...
  ... still booting (15s, state='offline')
  ... still booting (30s, state='offline')
boot_completed after 36s
device state: device
fingerprint:  Android/sdk_slim_x86_64/generic_x86_64:11/RSR1.210722.030/10147527:userdebug/test-keys
release:      11 (SDK 30)
product:      sdk_slim_x86_64
abi:          x86_64
EMULATOR OK — emulator-5554
shutting down emulator-5554 ...
```

Exit code 0; `adb devices` was empty afterwards (trap shutdown worked).

### 6.6 What is NOT verified

- **No full AOSP/LineageOS build was run** — not locally (impossible) and not
  in CI (workflow has never been executed). Do not treat `ci/aos-full-build.yml`
  as proven until a run is green.
- `repo sync`, `breakfast aos_x86_64`, `m -j8`, artifact upload: untested here.
- `scripts/build-app.sh`: the failure path (missing `apps/aos-control-center`)
  was tested and exits 1 with a clear message; the successful Gradle path is
  untested until the app project exists.
- `apply-patches.sh` has not been run against a real LineageOS 21 tree or the
  real AOS patches; only the synthetic tree above.
- The `aos_x86_64` device tree and its product makefile do not exist yet, so
  CI would currently fall back to `aosp_x86_64` (an AOSP emulator image).
