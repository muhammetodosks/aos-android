# AOS — Yol Haritası

## Faz 0 — Ortam (bu makine)
- [x] Donanım/kısıt analizi (8 GB RAM → tam derleme yok)
- [x] Proje iskeleti, git
- [x] Prebuilt taban tespiti (android-30 aosp_atd x86_64 + emulator)

## Faz 1 — Taban ve test döngüsü
- [ ] Prebuilt imajla emülatör açılışı (kanıt: `adb shell getprop`)
- [ ] Smoke test betiği (`tests/smoke.sh`)
- [ ] AOS device config iskeleti

## Faz 2 — AOS Control Center (yerelde derlenen tek gerçek çıktı)
- [ ] Gradle projesi, RAM sınırlı build
- [ ] Dashboard + CPU/Bellek/Güç ekranları
- [ ] APK üretimi (kanıt: `ls -l releases/*.apk`, `aapt dump badging`)

## Faz 3 — Kaynak yamaları (CI'da derlenir)
- [ ] SystemUI: AosTile, status bar metrikleri
- [ ] Framework: AOS settings anahtarları, `dumpsys aos`
- [ ] Settings: AOS menüsü
- [ ] Kernel: defconfig + governor/zram/thermal

## Faz 4 — Native
- [ ] `aosd` C++ daemon + AIDL
- [ ] init.rc, sepolicy

## Faz 5 — Entegrasyon / CI
- [ ] GitHub Actions 16 GB runner: `m aos_x86_64`
- [ ] İmaj artefaktları

## Faz 6 — Alpha / Stabil
- [ ] Emülatörde tam sistem testi
- [ ] Bilinen hatalar belgesi
- [ ] ROM paketi
