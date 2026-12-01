# Kanıt — SystemUI yamaları gerçek LineageOS 20 kaynağına uygulanıyor

Tarih: 2026-12-01 21:00 — lead tarafından bağımsız doğrulama.

Yöntem: `github.com/LineageOS/android_frameworks_base@lineage-20.0` dalından
yamaların dokunduğu **mevcut** dosyalar indirildi (yeni dosyalar yamayla geliyor),
temiz bir git ağacında `git apply` denendi.

```
$ curl .../lineage-20.0/<yol>   → 6/6 dosya HTTP 200
  packages/SystemUI/res/values/config.xml                                       836 satır
  packages/SystemUI/src/com/android/systemui/qs/tileimpl/QSFactoryImpl.java      106
  packages/SystemUI/res/layout/status_bar.xml                                    227
  packages/SystemUI/src/com/android/systemui/statusbar/phone/fragment/CollapsedStatusBarFragment.java 789
  packages/SystemUI/customization/src/.../AnimatableClockView.kt                 673
  packages/SystemUI/src/com/android/keyguard/KeyguardClockSwitch.java            322

$ git apply --check 0001-systemui-aos-tile-and-metrics-provider.patch
APPLIES CLEAN
$ git apply --check 0002-systemui-status-bar-metrics-indicator.patch
error: packages/SystemUI/res/values/aos_strings.xml: No such file or directory   <-- beklenen: 0002, 0001'in oluşturduğu dosyayı düzenliyor
$ git apply --check 0003-systemui-keyguard-clock-format.patch
APPLIES CLEAN
$ git apply 0001 0002 0003 && echo CUMULATIVE OK
CUMULATIVE OK
```

## 2. tur — sözleşme hizalaması sonrası (commit 2f97e92)

SystemUI ajanı `aos_status_metrics`'i bitmask'e, `aos_lock_clock_format`'ı
`SimpleDateFormat` desenine çevirdi ve uygulama paketini `dev.aos.controlcenter`
yaptı. Aynı test temiz ağaçta tekrarlandı:

```
$ curl .../lineage-20.0/<6 dosya>            → 6/6 HTTP 200
$ git apply --check 0001                     → APPLIES CLEAN
$ git apply --check 0003                     → APPLIES CLEAN
$ git apply --check 0002                     → error: aos_strings.xml (0001 bağımlılığı, beklenen)
$ git apply 0001 0002 0003                   → CUMULATIVE OK
$ grep AOS_CONTROL_CENTER_PACKAGE  → "dev.aos.controlcenter"
```

Uygulama tarafı (`app/control-center` dalı) `applicationId = dev.aos.controlcenter`,
`MainActivity` `singleTop` + `exported=true` → tile'ın tıklama/deep-link sözleşmesi
(`aos.screen=cpu`) ile birebir uyuşuyor.

## Sonuç
- 0001 ve 0003 tek başına gerçek LineageOS 20 kaynağına **temiz** uygulanıyor.
- 0002'nin bağımlılığı (0001) doğrulandı; seri hâlde üçü birlikte sorunsuz uygulanıyor.
- Bu **derleme değildir**; `m SystemUI` CI'da yapılacak.

## Not
`scripts/check-patches.py` yalnızca SystemUI formatını (başlık bloğu) doğrular;
framework/kernel yamaları farklı başlık biçimi kullandığı için onlarda "FAIL"
gösterir — gerçek bir hata değil. CI'daki `git apply` hepsini destekler.
