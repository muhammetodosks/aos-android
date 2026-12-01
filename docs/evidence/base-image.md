# Kanıt — Prebuilt taban imaj doğrulaması (lead)

Tarih: 2026-12-01 20:19–20:20
AVD: `aos_dev` (aosp `android-30/default/x86_64`, Pixel profili, port 5558)
Komut: `emulator -avd aos_dev -port 5558 -no-window -no-audio -gpu swiftshader_indirect -memory 1024 -no-snapshot -no-boot-anim`

## Çıktı

```
BOOTED after 63s
ro.build.fingerprint: Android/sdk_phone_x86_64/generic_x86_64:11/RSR1.210722.013.A2/10067904:userdebug/test-keys
ro.build.version.release: 11
pidof com.android.systemui: 740
mResumedActivity: com.android.settings/.FallbackHome
mCurrentFocus=Window{63115b3 u0 com.android.settings/com.android.settings.FallbackHome}
packages: 163
```

Ekran görüntüsü: `docs/evidence/base-image-boot.png` (12504 bayt)

## Sonuç

- `android-30/default/x86_64` **gerçek SystemUI içerir** (pid 740) → AOS SystemUI
  yamalarının emülatörde görsel doğrulaması bu imajla yapılabilir.
- `aosp_atd` imajı SystemUI içermez (qa-eng bulgusu) → ATD yalnızca hafif smoke için.
- Emülatör `-memory 1024` isteğine rağmen imaj 2 GB taban uyguluyor (bilinen davranış).
