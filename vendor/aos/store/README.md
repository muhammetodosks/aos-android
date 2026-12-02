# AOS Store katmanı — F-Droid + Aurora + (opsiyonel) microG

AOS imajı **GMS (Google Mobile Services) içermez**. Varsayılan mağaza modeli:

| Katman | Ne | Neden |
|---|---|---|
| **F-Droid** (gömülü) | Özgür yazılım mağazası, kendi imzalı repo | Tamamen özgür, yasal, hesap yok, APK'lar kaynaktan tekrar üretilebilir |
| **Aurora Store** (gömülü) | Play Store'a hesapsız/anonim erişen açık kaynak istemci | Play'de olup F-Droid'de olmayan uygulamalar için; Google hesabı şart değil |
| **microG** (opsiyonel modül) | Play Services uyumlu açık kaynak yerine koyma | Play Services isteyen uygulamaların bir kısmı çalışsın |
| **GApps** (yalnız kişisel flavor) | Gerçek Play Store + GMS | **Dağıtımı yasal değil** (Google MADA lisansı gerekir); sadece kendi cihazında |

## Neden GApps'i ROM'a gömmüyoruz
- GMS ikili dosyalarını yeniden dağıtmak Google'ın kullanım şartlarına aykırı (MADA/CTS lisansı gerekir).
- Kendi imzaladığın ROM, Play Integrity **BASIC/DEVICE** doğrulamasını geçmez → bankacılık, Netflix HD, bazı oyunlar yine çalışmaz. Yani GApps eklemek sorunu çözmüyor, sadece lisans riski ekliyor.
- Bu yüzden dağıtılan imaj: **F-Droid + Aurora**. Play Integrity isteyen uygulamalar için dürüst cevap: "bu ROM'da çalışmaz".

## Kullanım (AOSP 13 ağacında)
```bash
# 1) APK'ları indir (prebuilt/ içine)
bash vendor/aos/store/fetch-apks.sh

# 2) Ürün yapılandırmasına ekle (device/aos_x86_64/aos_x86_64.mk içinde)
$(call inherit-product-if-exists, vendor/aos/store/aos_store.mk)
```
`fetch-apks.sh` APK'ları `prebuilt/` altına koyar; `prebuilt/Android.bp` bunları
`android_app_import` ile `certificate: "PRESIGNED"` olarak tanımlar (yeniden imzalanmaz,
aksi halde F-Droid/Aurora kendi güncellemelerini kuramaz).

## Doğrulama
```bash
# imajda paketler görünüyor mu
adb shell pm list packages | grep -E 'org.fdroid.fdroid|com.aurora.store'
# F-Droid deposu erişilebilir mi
adb shell am start -n org.fdroid.fdroid/.views.main.MainActivity
```
