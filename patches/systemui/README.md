# AOS SystemUI patches

> **This directory targets LineageOS 20/21.** For the plain AOSP 13
> (`android-13.0.0_r83`) build use `patches/systemui-a13/` instead
> (see `docs/evidence/port-a13.md`). Do not apply both sets to one tree.

Bu dizin AOS'un SystemUI katmanı için **kaynak-düzeyi yamaları** içerir. Yamalar
gerçek LineageOS/AOSP `frameworks/base` dosyalarına karşı yazılmıştır; bu makinede
**derlenmemiştir** (7.7 GB RAM ile AOSP derlemesi imkânsız — `docs/CONSTRAINTS.md`).
Derleme CI'da (16 GB runner) yapılır.

This directory contains source-level patches for the AOS SystemUI layer. They are
written against real LineageOS 20 (Android 13) `frameworks/base` files. **Nothing
here has been compiled** — build happens in CI. See `docs/CONSTRAINTS.md`.

---

## 1. Hedef sürüm / Target

| Alan | Değer |
|---|---|
| Branch | `lineage-20.0` (Android 13 QPR3, LineageOS 20) |
| Upstream base | `frameworks/base` @ `lineage-20.0` (blob SHA not pinned; context generated from the branch head on 2026-12-01) |
| Apply location | `$ANDROID_BUILD_TOP/frameworks/base` (patch paths are `packages/SystemUI/...`) |
| Changed Android.bp | **none** — `SystemUI-core` globs `src/**/*.java`, `res`/`res-keyguard` are resource dirs, and `customization/` is globbed by `SystemUICustomizationLib` |

### lineage-21 / Android 14 uyumluluğu

| Patch | lineage-21 durumu |
|---|---|
| `0001` (AosTile + QSFactoryImpl) | **Uygulanmaz.** Android 14'te QS tile hattı `NewQSTileFactory` + `QSTileViewModel`/`QSTileConfig` modeline taşındı; eski `QSTileImpl` tabanlı `QSFactoryImpl` yalnızca yeni hat kapalıyken kullanılıyor ve `Map<String, Provider<QSTileImpl<?>>>` enjeksiyonu kaldırıldı. `AosTile`'ın `QSTileViewModel` olarak yeniden yazılması gerekir. |
| `0002` (status bar ikonu) | Büyük olasılıkla `git apply -3` / `--fuzz` ile uygulanır; `CollapsedStatusBarFragment` ve `status_bar.xml` hunk'ları yakın. |
| `0003` (kilit saati) | `AnimatableClockView.kt` ve `KeyguardClockSwitch.java` hâlâ mevcut; bağlam kayması olabilir, `-3` ile çözülür. |

Bu yüzden yama başlıklarında hedef **lineage-20.0** olarak açıkça yazılıdır.

---

## 2. Yama listesi ve bağımlılıklar

```
0001-systemui-aos-tile-and-metrics-provider.patch      (bağımsız)
  ├── 0002-systemui-status-bar-metrics-indicator.patch (0001'e bağımlı)
  └── 0003-systemui-keyguard-clock-format.patch        (0001'e bağımlı: AosSettings)
```

Sıra **1 → 2 → 3** olmalıdır. `0002`, `0001`'in oluşturduğu
`res/values/aos_strings.xml` dosyasına satır ekler; `0003` yalnızca
`com.android.systemui.aos.AosSettings` sınıfını kullanır.

### 0001 — AosTile (Quicksilver tarzı QS kutucuğu) + AosMetricsProvider

| Dosya | Değişiklik |
|---|---|
| `src/com/android/systemui/qs/tiles/AosTile.java` | **yeni** — `QSTileImpl<BooleanState>`, `TILE_SPEC = "aos_control"` |
| `src/com/android/systemui/aos/AosMetricsProvider.java` | **yeni** — cpufreq, zram0, `/proc/meminfo`, thermal zone okuyucu |
| `src/com/android/systemui/aos/AosSettings.java` | **yeni** — `Settings.System.AOS_*` anahtarlarının SystemUI aynası |
| `src/com/android/systemui/qs/tileimpl/QSFactoryImpl.java` | `Provider<AosTile>` enjeksiyonu + `aos_control` çözümü |
| `res/values/config.xml` | `aos_control` → `quick_settings_tiles_default` ve `quick_settings_tiles_stock` başına |
| `res/values/aos_strings.xml` | **yeni** — kutu metinleri |
| `res/drawable/ic_qs_aos_control.xml` | **yeni** — 48dp vektör ikon (gauge) |

Davranış:

- Kutu **toggle değildir**: `state.value = false`, `state.state = Tile.STATE_ACTIVE`
  (metrik okunabiliyorsa) veya `STATE_UNAVAILABLE` (hiçbir düğüm okunamıyorsa).
- Etiket: `AOS Control`; alt etiket: `schedutil · 1.2G/3.0G` biçiminde governor + zRAM.
- Kısa basış → AOS Control Center (`dev.aos.controlcenter`, `ACTION_MAIN` +
  `CATEGORY_LAUNCHER` + `setPackage`); uygulama yoksa toast.
- Uzun basış → aynı uygulama, `aos.screen=cpu` extra'sı ile CPU ekranı
  (`MainActivity` singleTop; onCreate + onNewIntent yönlendirir).
- Görünürken 5 s'de bir `refreshState()`; `handleDestroy()` callback'leri temizler.
- Tüm dosya okumaları tile'ın background looper'ında yapılır.

`AOS_CONTROL_CENTER_PACKAGE = "dev.aos.controlcenter"` (app-eng ile teyit edildi).
`aos.screen` değerleri: `panel|dashboard|main`, `cpu`, `memory|bellek|ram`,
`power|thermal|guc`, `about|hakkinda`; bilinmeyen değer dashboard'a düşer.

Neden `Android.bp` yok: `SystemUI-core` modülü `src/**/*.java` glob'u kullanıyor
(`packages/SystemUI/Android.bp`), yeni `.java` dosyaları otomatik girer.

`QuickQSPanel` **kod değişikliği gerektirmez**: QQS, `quick_settings_tiles_default`
listesinin ilk N spec'ini (`quick_qs_panel_max_tiles`, varsayılan 6) render eder.
`aos_control` listenin başına eklendiği için kutu ilk QQS satırında görünür.

### 0002 — Durum çubuğu AOS metrik göstergesi (opsiyonel)

| Dosya | Değişiklik |
|---|---|
| `res/layout/status_bar.xml` | `status_bar_end_side_content` içine `TextView#aos_status_metrics` (`visibility=gone`) |
| `src/com/android/systemui/statusbar/phone/fragment/CollapsedStatusBarFragment.java` | view lookup + controller `start()/stop()` |
| `src/com/android/systemui/aos/AosStatusMetricsController.java` | **yeni** — `ContentObserver` + 10 s poll, kendi `HandlerThread`'i |
| `res/values/aos_strings.xml` | CPU/RAM biçimleri + içerik açıklaması |
| `res/values/aos_dimens.xml` | **yeni** — `aos_status_metrics_text_size` (10sp) |

- `Settings.System.AOS_STATUS_METRICS` **bitmask**: bit0 (`1`) CPU frekansı,
  bit1 (`2`) RAM yüzdesi, bit2 (`4`) CPU sıcaklığı, bit3 (`8`) governor.
  `0` = kapalı (varsayılan). Bilinmeyen bitler yok sayılır (ileriye dönük uyum).
- Aynı anda en fazla `MAX_SEGMENTS = 3` segment gösterilir; öncelik sırası
  termal → RAM → CPU frekansı → governor. Böylece dar durum çubuğu tüm alanı kaplamaz.
  Örnek: `52°C RAM 63% 1.8GHz`.
- Monospace font (değer değişirken genişlik zıplamasın), `@color/status_bar_clock_color`.
- Dosya I/O `HandlerThread`'de; `TextView` yalnızca main thread'de güncellenir.
- Seçili bitlerin hiçbiri okunamıyorsa gösterge kendini gizler ("n/a" göstermez).
- `PhoneStatusBarView` **değişmedi**: layout'u fragment inflate ediyor, kontrol fragment'te.

### 0003 — Kilit ekranı saat formatı

| Dosya | Değişiklik |
|---|---|
| `src/com/android/keyguard/KeyguardClockSwitch.java` | `ContentObserver` (attach/detach) + `ClockController.getEvents().onTimeFormatChanged(...)` |
| `customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt` | `refreshFormat(boolean)` içinde AOS override |

- `Settings.System.AOS_LOCK_CLOCK_FORMAT` (string): bir `SimpleDateFormat` deseni
  (`"HH:mm"`, `"hh:mm a"`, `"H:mm"` …). Boş/null → sistem 12/24h ayarı izlenir.
- Desen `AnimatableClockView#aosClockFormatPattern()` içinde doğrulanır: en fazla 24
  karakter, kontrol karakteri yok, `SimpleDateFormat` kurucusu hata vermemeli. Geçersiz
  desen sessizce yok sayılır; aksi hâlde `DateFormat.format` her tick'te exception
  fırlatıp SystemUI'ı düşürebilirdi.
- Özel desen büyük saatte tek satır olarak render edilir (stock çift satır `HH\nmm`
  geometrisi yerine); bu görsel bir tercih, derleme davranışını etkilemez.
- `AnimatableClockView`, `SystemUICustomizationLib` içinde derlendiği için ana
  SystemUI modülüne bağımlı olamaz; bu yüzden anahtar string'i orada **bilinçli olarak
  tekrarlanır** (yorumda belirtildi). `AosSettings` ile senkron tutulmalı.
- Üçüncü parti clock plugin'leri `onTimeFormatChanged`'i yok sayabilir (desen uygulanmaz).
- "Saati tamamen gizle" modu **bilinçli olarak yok**: görünürlük
  `KeyguardClockSwitch`'in animasyon state machine'inin kontrolünde.

---

## 3. Ayar anahtarları (sözleşme)

| Anahtar | Tip | Değerler | Varsayılan | Tüketici |
|---|---|---|---|---|
| `aos_status_metrics` | int bitmask | bit0=1 CPU frekansı, bit1=2 RAM %, bit2=4 CPU °C, bit3=8 governor; `0`=kapalı; bilinmeyen bitler yok sayılır | 0 | `AosStatusMetricsController` |
| `aos_lock_clock_format` | string | `SimpleDateFormat` deseni (`HH:mm`, `hh:mm a` …), ≤24 karakter | boş → sistem 12/24h | `KeyguardClockSwitch` (tetik), `AnimatableClockView` (uygular/doğrular) |

Bu adlar `patches/framework/` tarafındaki `Settings.System.AOS_*` sabitleriyle
**birebir aynı** olmalıdır (framework yamasıyla aynı sözleşme). SystemUI tarafı
literal string kullanır ki framework yaması olmadan da derlenebilsin.

Framework sözleşmesindeki diğer iki anahtar bu yama setinde **tüketilmez**:

- `aos_qs_layout` (String JSON array) — **rezerve**; framework yamasında örnek
  `["wifi","bt","aos_control"]` olarak güncellendi ve "şu anki SystemUI yama seti
  tarafından okunmuyor" diye işaretlendi. Buradaki tile spec'i `aos_control` ile
  uyumludur, ancak bu yamalar anahtarı okumaz; QS düzeni ayrı bir iştir.
- `aos_power_profile` (int) — güç profili; tüketiciler framework + AOS Control Center
  (`aosd`), **SystemUI değil**.

`AosSettings` sınıfı bilinmeyen bitleri `STATUS_METRICS_KNOWN_MASK` ile temizler;
ileride yeni segment eklenirse eski SystemUI çökmez, yeni biti yok sayar.

`AosSettings` sınıfı bilinmeyen bitleri `STATUS_METRICS_KNOWN_MASK` ile temizler;
ileride yeni segment eklenirse eski SystemUI çökmez, yeni biti yok sayar.

---

## 4. Yamaları uygulama

### Betikle (önerilen)

```bash
# sadece kontrol et, hiçbir şey yazma
./scripts/apply-systemui.sh --tree ~/lineage --dry-run

# uygula (git deposunda --3way, değilse düz git apply)
./scripts/apply-systemui.sh --tree ~/lineage

# geri al
./scripts/apply-systemui.sh --tree ~/lineage --reverse
```

`--dry-run` yamalar kümülatif olduğu için geçici bir overlay kopyasında sırayla
uygular; gerçek ağaca dokunmaz.

### Elle

```bash
cd $ANDROID_BUILD_TOP/frameworks/base
for p in "$AOS_REPO"/patches/systemui/000*.patch; do
    git apply --3way "$p" || { echo "FAILED: $p"; break; }
done
```

`git apply` başlıktaki `#` yorumlarını yok sayar; `patch -p1 --fuzz=3` de çalışır
ama `git apply -3` tercih edilir (bağlam kaymasını 3-way merge ile çözer).

---

## 5. Gerçek diff'i senkron ağaçtan yeniden üretmek

Bu yamalar, `lineage-20.0` dalındaki gerçek dosyalar bir scratch git deposuna
kopyalanıp değiştirilerek `git diff` ile üretildi. Kendi ağacınızda yeniden
üretmek için:

```bash
# 1) kaynağı indir
repo init -u https://github.com/LineageOS/android.git -b lineage-20.0
repo sync -j4 --no-clone-bundle frameworks/base

# 2) dal aç
cd frameworks/base
git checkout -b aos/systemui

# 3) yamaları uygula (veya elle düzenle)
git apply --3way /path/to/patches/systemui/0001-*.patch
git apply --3way /path/to/patches/systemui/0002-*.patch
git apply --3way /path/to/patches/systemui/0003-*.patch

# 4) derlemeden önce gerçek diff'i dışa aktar
git add -A
git commit -m "systemui: AOS SystemUI changes"
git format-patch -1 --stdout > /tmp/aos-systemui.patch     # tek dosya, mail formatı
# veya ayrı ayrı:
git format-patch -3 --no-numbered --output-directory /tmp/aos-patches
```

Yama üretirken `-U3` (varsayılan) yeterli; `git diff --no-ext-diff --no-color`
kullanın. `git format-patch` çıktısı `git am` ile de uygulanabilir.

---

## 6. Doğrulama (bu depoda yapılanlar)

1. **Yapısal diff kontrolü** (hunk sayıları, başlıklar, tab/CRLF bozulması):

   ```bash
   python3 scripts/check-patches.py
   ```

   Sonuç: `3 ok, 0 failed`, `files=14 hunks=28 added=1078 removed=3`.
   Tam çıktı: `patches/systemui/CHECK-OUTPUT.txt`.

2. **Gerçek ağaçta uygulama testi**: `lineage-20.0` dosyalarının pristine kopyası
   üzerinde `git apply --check` + `git apply` ile 0001→0002→0003 sırayla uygulandı;
   sonuç, elle düzenlenmiş referans ağaçla **birebir aynı** çıktı, ardından
   `--reverse` ile **pristine hâle** döndü.

3. **Negatif testler**: bozuk hunk sayısı, CRLF ve tab girintisi enjekte edilen
   kopyalar `check-patches.py` tarafından reddedildi.

4. **Derleme yapılmadı.** Bu bir kaynak yamasıdır; `m SystemUI` CI'da çalıştırılır.
   Aşağıdaki komutların hiçbiri bu makinede koşmadı: `m`, `soong`, `ninja`.

---

## 7. Bilinen riskler

| Risk | Etki | Azaltma |
|---|---|---|
| **SELinux**: `systemui` domain'i `/sys/devices/system/cpu/.../scaling_governor`, `/sys/block/zram0/mm_stat`, thermal zone'ları okuyamayabilir | Metrikler `n/a`, kutu `STATE_UNAVAILABLE`, gösterge gizli | Cihaz/sepolicy tarafında `r_dir_file(systemui, sysfs_cpufreq)` benzeri allow; kalıcı çözüm `aosd` + `IAosService` üzerinden okumak (provider'ın `Snapshot` arayüzü bunun için sabit tutuldu) |
| **lineage-21 uyumsuzluğu** (0001) | Yama uygulanmaz | Android 14 için `QSTileViewModel` tabanlı port gerekir; README'de işaretli |
| **Bağlam kayması** (upstream değişiklikleri) | `git apply` fail | `git apply -3`, `patch --fuzz=3`, gerekirse elle rebase; `check-patches.py` yalnızca yapıyı doğrular, içeriği değil |
| **Açık tema durum çubuğu** | Beyaz metin açık arka planda okunmaz | Saat ile aynı `@color/status_bar_clock_color` kullanıldı; dinamik tint için `StatusBarIconController` entegrasyonu ayrı iş (bilinçli olarak kapsam dışı) |
| **QS varsayılanları** | `aos_control` ilk 6 QQS slotuna girer, `cameratoggle` düşer; mevcut kullanıcılarda `sysui_qs_tiles` kalıcı olduğu için kutu görünmez | `adb shell settings delete secure sysui_qs_tiles` ile sıfırla; cihaz overlay'inde `quick_settings_tiles_default` özelleştirilebilir |
| **`QSFactoryImpl` constructor değişikliği** | Lineage'ın kendi yamalarıyla çakışabilir | Değişiklik tek ek parametre; `-3` ile çözülür |
| **Kotlin'de anahtar tekrarı** | `AosSettings` ile senkron kayması | İki dosyada da "keep in sync" yorumu; CI'da grep tabanlı kontrol eklenebilir |
| **Saat deseni kötü/çok uzun** | Layout bozulması veya `DateFormat.format` exception'ı | Desen ≤24 karakter, kontrol karakteri yasak, `SimpleDateFormat` ile doğrulanır; geçersizse yok sayılır (stock format) |
| **Özel saat deseni büyük saatte** | Çift satırlı stock geometri yerine tek satır | Görsel tercih; istenirse desende `\n` kullanılabilir (kontrol karakteri olduğu için reddedilir — bilinçli sınır) |
| **Bitmask'te birden çok segment** | Dar ekranda gösterge genişler | `MAX_SEGMENTS=3` ve öncelik sırası (termal → RAM → CPU → governor); yeni bilinmeyen bitler yok sayılır |
| **Control Center paketi/adı değişirse** | Kutu uygulamayı açamaz | `AOS_CONTROL_CENTER_PACKAGE = dev.aos.controlcenter`; `resolveActivity()` başarısızsa toast, çökme yok |
| **Üçüncü parti saat plugin'i** | Format override uygulanmaz | `ClockEvents#onTimeFormatChanged` sözleşmesine uyan plugin'lerde tetiklenir; desen yalnızca `AnimatableClockView`'da uygulanır |
| **Emülatör (x86_64)** | cpufreq/zram/thermal düğümleri yok | Tüm okumalar best-effort; kutu yine açılır, gösterge gizlenir. Smoke test bunu doğrular |
| **Derlenmemiş kod** | API/derleme hatası olabilir | CI'da `m SystemUI`; hiçbir yerde "derlendi/çalışıyor" iddiası yok |

---

## 8. Geri alma (rollback)

```bash
# betikle
./scripts/apply-systemui.sh --tree ~/lineage --reverse

# veya elle
cd $ANDROID_BUILD_TOP/frameworks/base
git apply -R patches/systemui/0003-*.patch
git apply -R patches/systemui/0002-*.patch
git apply -R patches/systemui/0001-*.patch
```

Yeni dosyalar `0001`/`0002` tarafından oluşturulduğu için `git apply -R` onları da
siler. Yalnızca izlenen dosyaları geri almak isterseniz:

```bash
git checkout -- packages/SystemUI/src/com/android/systemui/qs/tileimpl/QSFactoryImpl.java \
                packages/SystemUI/res/values/config.xml \
                packages/SystemUI/res/layout/status_bar.xml \
                packages/SystemUI/src/com/android/systemui/statusbar/phone/fragment/CollapsedStatusBarFragment.java \
                packages/SystemUI/src/com/android/keyguard/KeyguardClockSwitch.java \
                packages/SystemUI/customization/src/com/android/systemui/shared/clocks/AnimatableClockView.kt
rm -rf packages/SystemUI/src/com/android/systemui/aos \
       packages/SystemUI/src/com/android/systemui/qs/tiles/AosTile.java \
       packages/SystemUI/res/values/aos_strings.xml \
       packages/SystemUI/res/values/aos_dimens.xml \
       packages/SystemUI/res/drawable/ic_qs_aos_control.xml
```

Tam ağaç geri dönüşü: `repo forall frameworks/base -c 'git checkout -- . && git clean -fd'`
(dikkat: ağaçtaki diğer değişiklikleri de siler).

---

## 9. CI'da derleme

```bash
source build/envsetup.sh
breakfast aos_x86_64          # veya hedef cihaz
m SystemUI
```

Beklenen: `out/target/product/*/system_ext/priv-app/SystemUI/SystemUI.apk`.
**SystemUI.apk oluşması tam OS derlemesi değildir** (`docs/SPEC.md` §13).

Smoke test (emülatör):

```bash
adb shell settings put system aos_lock_clock_format '"HH:mm"'  # kilit saati 24h deseni
adb shell settings put system aos_status_metrics 4             # bit2 = sıcaklık (°C)
adb shell settings put system aos_status_metrics 6             # bit1+bit2 = RAM % + °C
adb shell cmd statusbar expand-settings                        # AOS Control kutusu
adb shell dumpsys activity service com.android.systemui/.SystemUIService | grep -i aos
logcat -s AosMetrics AosStatusMetrics Tile.AosTile
```

---

## 10. Dosya envanteri

```
patches/systemui/
├── README.md
├── CHECK-OUTPUT.txt
├── 0001-systemui-aos-tile-and-metrics-provider.patch
├── 0002-systemui-status-bar-metrics-indicator.patch
└── 0003-systemui-keyguard-clock-format.patch
scripts/
├── apply-systemui.sh
└── check-patches.py
```

Toplam: 14 dosya bölümü, 28 hunk, +1078/−3 satır. Doğrulama çıktısı:
`CHECK-OUTPUT.txt`.
