# AOS — Durum Panosu

Son güncelleme: 2026-12-01 20:25

## Özet
AOS deposu `/mnt/anka/AOS` üzerinde kuruldu; 6 kişilik ajan ekibi paralel
çalışıyor. Yerelde tam ROM derlenemez (8 GB RAM) → **prebuilt taban + kaynak
yamaları + CI derlemesi** stratejisi uygulanıyor.

## Doğrulanmış (kanıtlı)
| İş | Kanıt |
|---|---|
| Prebuilt taban açılışı (aos_dev, android-30 default) | `docs/evidence/base-image.md` — 63 s, SystemUI pid 740, 163 paket |
| Gerçek SystemUI içeren imaj tespiti | aynı dosya — `aosp_atd` SystemUI'siz, `default` SystemUI'li |
| Emülatör smoke (ATD) | `tests/results/smoke-20261201-201448.log` — PASS=4 FAIL=0 SKIP=1 |
| Ortam kontrolü | `scripts/env-check.sh` — 9 PASS / 2 WARN / 0 FAIL |
| Script sözdizimi | `bash -n` tümü OK |
| Framework yamaları gerçek AOSP 14'e uygulanıyor | `docs/evidence/framework-patches-apply.md` — 3/3 CLEAN + cumulative OK |
| `aosd` derleniyor + 144 test geçiyor + gerçek JSON | `docs/evidence/native-aosd.md` |
| Kernel paketi | `patches/kernel/scripts/selfcheck.sh` — 15/15 PASS |

## Devam eden
- `apps/aos-control-center` — APK derlemesi (app-eng)
- `patches/systemui` — QS tile, durum çubuğu, kilit ekranı (systemui-eng)

## Sıradaki adımlar
1. Ajan çıktılarını merge et, her birini doğrula (script + diff lint).
2. `make app` ile APK üret, `aapt dump badging` kanıtı.
3. `aos_dev` AVD'ye APK kur, ekran görüntüsü al.
4. SystemUI yamalarını CI'da derlenmek üzere paketle.
5. Stabil sürüm notları ve ROM paketi (CI artefaktı).
