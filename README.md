# AOS — Android Operating System

AOS, mevcut Android (AOSP/LineageOS) altyapısı üzerine kurulan, kullanıcıya
maksimum sistem kontrolü ve özelleştirme özgürlüğü veren bir Android dağıtımıdır.

**Bu depo** kaynak-kod düzeyindeki değişiklikleri, derleme hattını, AOS'a özel
uygulamaları ve test altyapısını içerir.

## Donanım gerçeği (önemli)

Bu makine: **8 GB RAM (7.7 GiB), 4 thread (i5-7200U)**.
Tam AOSP/LineageOS derlemesi (Soong + Ninja) gerçekçi olarak 16 GB+ RAM ve
8+ thread ister; bu makinede **imkânsızdır**. Bu yüzden strateji:

1. **Taban = derlenmiş (prebuilt) Android.** Yerel SDK'daki
   `android-30 aosp_atd x86_64` sistemi ve/veya resmî LineageOS/AOSP imajı
   emülatörde çalıştırılır. Sıfırdan ROM derlenmez.
2. **Değişiklikler kaynak düzeyinde** patch olarak yazılır (`patches/`) ve
   gerçek derleme **CI'da (16 GB runner)** yapılır.
3. **Yerelde derlenebilen tek şey** AOS Control Center uygulamasıdır (APK,
   Gradle, RAM sınırlı ayarlarla). Bu, gerçek ve çalışan bir çıktıdır.

## Dizin yapısı

```
docs/        AOS master spec, mimari, kısıtlar, yol haritası
patches/     AOSP/LineageOS kaynak yamaları (systemui, framework, settings, kernel)
apps/        AOS Control Center (Kotlin, yerelde derlenebilir APK)
device/      aos_x86_64 hedef yapılandırması
scripts/     sync / apply-patches / build / emülatör test betikleri
ci/          GitHub Actions tam derleme hattı (16 GB runner)
releases/    derlenmiş çıktılar (APK, imaj)
tests/       emülatör smoke testleri
```

## Hızlı başlangıç

```bash
./scripts/env-check.sh          # RAM/disk/araç kontrolü
./scripts/fetch-prebuilt.sh     # prebuilt taban imajı hazırla
./scripts/apply-patches.sh      # yamaları kaynak ağacına uygula (CI/sunucu)
./scripts/build-app.sh          # AOS Control Center APK (yerel, 8 GB uyumlu)
./scripts/run-emulator.sh       # emülatörde aç ve smoke test
```

## Durum

- [x] Proje iskeleti, kısıt analizi, mimari
- [ ] SystemUI yamaları
- [ ] Framework yamaları
- [ ] Kernel yapılandırma yamaları
- [ ] AOS Control Center APK
- [ ] Emülatör smoke testi
- [ ] CI tam derleme
