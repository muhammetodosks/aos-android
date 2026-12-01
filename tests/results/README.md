# Test results

Logs produced by `tests/smoke.sh` and `tests/check-aos-surface.sh`. They are
real command output; nothing here is hand-written.

## Naming

| File | Produced by |
|---|---|
| `smoke-<YYYYMMDD-HHMMSS>.log` | `tests/smoke.sh` (checks + summary) |
| `smoke-<YYYYMMDD-HHMMSS>-emulator.log` | emulator stdout/stderr for that run |
| `aos-surface-<YYYYMMDD-HHMMSS>.log` | `tests/check-aos-surface.sh` |

Timestamps are local time (`date +%Y%m%d-%H%M%S`).

## smoke log format

```
[HH:MM:SS] AOS smoke test <timestamp>
[HH:MM:SS] RAM OK: MemAvailable=5059MB (> 2500MB)
[HH:MM:SS] Boot completed in 16s (sys.boot_completed=1).
[HH:MM:SS] ro.build.fingerprint: <value>
[HH:MM:SS] CHECK <name>: PASS|FAIL|SKIP - <detail>
...
[HH:MM:SS] SMOKE SUMMARY PASS=<n> FAIL=<n> SKIP=<n>
[HH:MM:SS] RESULT: PASS|FAIL|BLOCKED
[HH:MM:SS] LOG: <absolute path>
```

- `CHECK` lines are one per assertion. `PASS`/`FAIL` are counted in the summary;
  `SKIP` documents checks that cannot run on the current image (for example
  SystemUI on an ATD image).
- `RESULT: BLOCKED` means the environment prevented a verdict (RAM below
  threshold after 5 waits, emulator did not register, boot timeout, emulator
  died). Exit code `2`.
- Summary counts plus `RESULT` are the machine-readable outcome; exit code is
  `0` (PASS), `1` (FAIL), `2` (BLOCKED).

## aos-surface log format

```
[HH:MM:SS] CHECK control-center-package: PASS|FAIL - <detail>
[HH:MM:SS] CHECK settings-aos-keys: PASS|FAIL - <detail>
[HH:MM:SS] CHECK kernel-aos-sysfs: PASS|FAIL - <detail>
[HH:MM:SS] MARKERS found: <n>/3
[HH:MM:SS] SURFACE SUMMARY PASS=<n> FAIL=<n> SKIP=<n>
[HH:MM:SS] RESULT: PASS|SKIP|FAIL|BLOCKED
```

`RESULT: SKIP` means no AOS marker was found at all (AOS build not installed
yet); that is expected on the stock ATD base image.
