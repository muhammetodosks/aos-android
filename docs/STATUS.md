# AOS — Durum Panosu

Son güncelleme: 2026-12-01 21:40

## Özet
AOS deposu `/mnt/anka/AOS`. Yerelde tam ROM derlenemez (8 GB RAM) →
**prebuilt taban + kaynak yamaları + CI derlemesi** stratejisi.

## Katmanlar (hepsi merge edildi)
| Katman | Durum | Kanıt |
|---|---|---|
| Kernel | yama paketi + selfcheck | `patches/kernel/scripts/selfcheck.sh` 15/15 PASS |
| Native (`aosd`) | **derlendi**, 144 test | `docs/evidence/native-aosd.md` |
| Framework (Java) | 4 yama gerçek AOSP 14'e uygulanıyor | `docs/evidence/framework-patches-apply.md` |
| SystemUI | 3 yama gerçek LineageOS 20'ye uygulanıyor | `docs/evidence/systemui-patches-apply.md` |
| **Framework — AOSP 13** | `patches/framework-a13/` 4 yama `android-13.0.0_r83`'e temiz uygulanıyor (**derlenmedi**) | `docs/evidence/port-a13.md` |
| **SystemUI — AOSP 13** | `patches/systemui-a13/` 3 yama `android-13.0.0_r83`'e temiz uygulanıyor (**derlenmedi**) | `docs/evidence/port-a13.md` |
| Uygulama | **APK derlendi + emülatörde çalıştı** | `docs/evidence/control-center.md` |
| Cihaz ağacı | `device/aos_x86_64` | `repo`/CI hedefi |
| CI | GitHub Actions 16 GB runner | `ci/aos-full-build.yml` |
| Prebuilt taban | açılıyor (SystemUI pid 740) | `docs/evidence/base-image.md` |
| Smoke (ATD) | PASS=4 FAIL=0 SKIP=1 | `tests/results/smoke-20261201-201448.log` |
| AOS yüzey kontrolü (canlı aos_dev) | PASS=2 FAIL=0, 3 işaretten 2'si (3.'sü `/sys/kernel/aos` = stok kernel) | `tests/results/aos-surface-20261201-205321.log` |

## AOSP 13 hedefi (gerçek imaj)

İmaj düz AOSP üzerinde derlenecek: tag **`android-13.0.0_r83`**, hedef
`aosp_x86_64`. Bu hedef için **sadece yeni port setleri** uygulanır:

- framework: `patches/framework-a13/` (kaynak kökünden, yollar `frameworks/base/...`)
- SystemUI: `patches/systemui-a13/` (`frameworks/base` içinden, yollar `packages/SystemUI/...`)
- betik: `scripts/apply-a13-patches.sh --tree <android-source-root> [--dry-run|--reverse]`
  (idempotent; `repo` düzeninde `frameworks/base` kendi git deposu olsa da çalışır)

`patches/framework/` ve `patches/systemui/` eski hedefler içindir (AOSP 14 /
LineageOS 21 ve LineageOS 20); AOSP 13 imajında **karıştırılmaz**. Port setleri
gerçek r83 dosyalarına karşı üretildi; fuzz/`-3` yok. **Derlenmedi** — kanıt
`git apply --check` + kümülatif apply + reverse; derleme CI'da yapılacak.

## Sözleşme (tek doğru kaynak)
| Anahtar | Tip | Değer |
|---|---|---|
| `aos_power_profile` | int | 0 dengeli (schedutil) / 1 performans / 2 tasarruf |
| `aos_status_metrics` | int bitmask | 1 CPU, 2 RAM, 4 termal, 8 governor (bilinmeyen bitler korunur) |
| `aos_lock_clock_format` | string | `SimpleDateFormat` deseni (≤24 karakter, doğrulanır; geçersiz → sistem) |
| `aos_qs_layout` | string | rezerve, bu yamalar tüketmiyor |

Package: `dev.aos.controlcenter` (SystemUI sabiti, uygulama `applicationId`, tile deep-link `aos.screen=cpu` — üçü aynı).

Yazma yolu: dört anahtar `Settings.System.PUBLIC_SETTINGS`'e eklendi (`patches/framework/0002` ve `patches/framework-a13/0002`, commit `cde972a`) — yoksa `targetSdk>22` uygulamalar yazamıyor (gerçek istisna kaydı `docs/evidence/control-center.md`).

## Dürüstlük notu
- Derleme iddiası yalnızca gerçekten derlenenler için: `aosd` (host), uygulama APK.
- Framework/SystemUI yamaları **derlenmedi**; her yama başlığında "NOT COMPILED" yazıyor. Kanıt = gerçek kaynağa `git apply` + CI tanımı.
- AOSP 13 port setleri (`*-a13/`) de **derlenmedi**: 4+3 yama `android-13.0.0_r83` dosyalarına fuzz'suz uygulanıyor, reverse temiz dönüyor; derleme kanıtı yok.
- Kernel `0002-aos-build-integration.patch` bağlamı doğrulanamadı → `exit 2` + manuel adım.

## Sıradaki adımlar (CI)
1. `ci/aos-full-build.yml` çalıştır (16 GB runner): LineageOS 21 + yamalar + `m -j8`.
   AOSP 13 imajı için: `repo init -b android-13.0.0_r83` + `scripts/apply-a13-patches.sh`
   + `lunch aosp_x86_64-userdebug` + `m` (bu hostta yapılmadı).
2. Üretilen `system.img`/`boot.img`'i `releases/` altına al, imzala.
3. `m SystemUI` çıktısında QS tile'ı ve durum çubuğu göstergesini doğrula.
4. Yazma yolunu (PUBLIC_SETTINGS) derlenmiş imajda test et.
5. Sürüm notları + ROM paketi.
