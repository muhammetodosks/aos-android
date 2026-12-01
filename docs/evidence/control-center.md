# Kanıt — AOS Control Center APK (lead tarafından derlendi + emülatörde çalıştırıldı)

Tarih: 2026-12-01 20:52 — lead bağımsız doğrulaması (ajan raporuna güvenilmedi).

## Derleme (bu makinede, 8 GB RAM)
```
$ cd apps/aos-control-center
$ ANDROID_HOME=/home/mami/android-sdk-local \
  ./gradlew --offline --no-daemon --max-workers=2 assembleDebug
BUILD SUCCESSFUL in 45s
36 actionable tasks: 36 executed
```

## APK kimliği
```
$ ls -l app/build/outputs/apk/debug/app-debug.apk
-rw-rw-r-- 1 mami mami 2454115 app-debug.apk
$ sha256sum  → cfdcd525c54b9af24f7dfe37defcf531a12ed60e1c9ff0a9382214a5346663d6

$ aapt2 dump badging app-debug.apk
package: name='dev.aos.controlcenter' versionCode='2' versionName='0.2.0'
  compileSdkVersion='34'
sdkVersion:'30'
targetSdkVersion:'34'
application-label:'AOS Control Center'
launchable-activity: name='dev.aos.controlcenter.MainActivity'
```
`dev.aos.controlcenter` = SystemUI yamasındaki `AOS_CONTROL_CENTER_PACKAGE` sabitiyle **birebir aynı**.

## Emülatör (aos_dev, android-30 `default` = gerçek SystemUI'li imaj)
```
$ emulator -avd aos_dev -no-window -memory 2048 -gpu swiftshader_indirect
BOOTED after ~18s
ro.build.fingerprint = Android/sdk_phone_x86_64/generic_x86_64:11/RSR1.210722.013.A2/10067904:userdebug/test-keys
ro.build.version.release = 11

$ adb install -r -g app-debug.apk     → Success
$ pm list packages | grep controlcenter → package:dev.aos.controlcenter
$ dumpsys package dev.aos.controlcenter → versionCode=2 versionName=0.2.0
```

## Uçtan uca okuma testi (gerçek ayar → gerçek UI)
```
$ adb shell settings put system aos_power_profile 1
$ adb shell settings put system aos_status_metrics 5
$ adb shell settings put system aos_lock_clock_format "HH:mm"
$ adb shell am start -n dev.aos.controlcenter/.MainActivity --es aos.screen power
$ adb shell uiautomator dump → ...
   text="Güç / Termal"
   text="AOS GÜÇ PROFİLİ"   text="Geçerli"  text="performans"
   text="Anahtar"  text="aos_power_profile"
```
`aos_power_profile=1` → uygulama "performans" gösteriyor. Ekranlar:
`docs/evidence/cc-panel.png`, `cc-cpu-deeplink.png`, `cc-power.png`.
Deep-link (`aos.screen=cpu`) çalışıyor: `mResumedActivity = dev.aos.controlcenter/.CpuActivity`.

## Bilinen sınır (dürüst kayıt)
Yazma yolu stok `SettingsProvider`'da reddediliyor:
`IllegalArgumentException: You cannot keep your settings in the secure settings`.
Sebep: `Settings.System` anahtarları `PUBLIC_SETTINGS`'te değilse `targetSdk>22`
uygulamalar yazamaz (sadece shell/system/root ve privileged muaf).
Düzeltme `patches/framework/0002` içinde: dört AOS anahtarı `PUBLIC_SETTINGS.add(...)`
ile ekleniyor (commit `cde972a`); yazma ancak CI'da yeniden derlenmiş `system.img` ile çalışır.
Stock emülatörde uygulama çökmüyor, değer değişmiyor, kullanıcıya neden gösteriliyor.
