# AOS — Mimari

## Katmanlar

```
+-------------------------------------------------------------+
|  AOS Control Center (Kotlin APK)  +  SystemUI (yamalı)      |
+-------------------------------------------------------------+
|  Android Framework (frameworks/base)  — yamalar             |
|    PowerManager / PermissionManager / ActivityManager       |
+-------------------------------------------------------------+
|  System Services (system_server, AIDL, binder)              |
+-------------------------------------------------------------+
|  Native (C/C++/Rust): aosd, libaosinfo, HAL köprüleri       |
+-------------------------------------------------------------+
|  Linux Kernel (defconfig + governor/zram/thermal yamaları)  |
+-------------------------------------------------------------+
|  Donanım / Emülatör (ranchu) veya hedef cihaz               |
+-------------------------------------------------------------+
```

## Bileşenler ve sorumluluklar

### aosd (native daemon)
- `/system/bin/aosd`, init.rc servisi, `aos` SELinux domain.
- Görev: izinli sistem metriklerini toplamak (CPU, bellek, termal, güç),
  `/data/system/aos/config.json` içindeki kullanıcı yapılandırmasını uygulamak.
- Binder AIDL: `IAosService` (getMetrics, applyProfile, setGovernor…).
- Yetki: yalnızca `sysfs` okuma + sınırlı yazma; SELinux `neverallow` ihlali yok.

### Framework yamaları
- `PowerManagerService`: kullanıcı tanımlı güç profilleri (`aos_power_profile`).
- `PermissionManagerService`: "izin kullanım geçmişi" zenginleştirme.
- `ActivityManagerService`: arka plan süreç görünürlüğü (`dumpsys aos`).
- Ayarlar: `Settings.System.AOS_*` anahtarları.

### SystemUI yamaları
- QS: `AosTile` (CPU governor, zRAM, güç profili).
- Status bar: `AosStatusBarIconController` ile sistem metrikleri.
- Lock screen: saat formatı + AOS kısayolları.
- Tema: `AosThemeOverlay` (RRO) — kullanıcı seçimi.

### AOS Control Center
- Kotlin, minSdk 30, targetSdk 34, AGP 8.x.
- AIDL ile `aosd`'ye bağlanır; bağlanamazsa `Runtime.exec` fallback (root).
- Ekranlar: Dashboard, CPU, Bellek, Güç/Termal, Uygulamalar, İzinler, Hakkında.

### Device config (aos_x86_64)
- Emülatör hedefi: `aos_x86_64` (ATD tabanlı), `device/aos_x86_64/`.
- `aos_x86_64.mk`, `BoardConfig.mk`, `init.aos.rc`, `system.prop`, `sepolicy/`.

## Veri akışı
`aosd` → AIDL → Control Center / SystemUI → kullanıcı. Kullanıcı ayarı →
`/data/system/aos/config.json` → `aosd` → kernel sysfs.

## Güvenlik
- SELinux enforcing; `aosd` için dar domain.
- Control Center normal uygulama; sistem yetkisi yalnızca `signature|privileged`
  ve `privapp-permissions` ile.
