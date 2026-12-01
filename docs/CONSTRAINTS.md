# AOS — Donanım Kısıtları ve Derleme Stratejisi

## Ölçülen donanım (bu makine)

| Bileşen | Değer |
|---|---|
| RAM | 7.7 GiB (8 GB), ~4.5 GiB kullanılabilir |
| Swap | 4 G /swap.img + 6 G zram |
| CPU | Intel i5-7200U, 2 çekirdek / 4 thread |
| Kök disk | 439 G, %94 dolu (27 G boş) |
| Veri diski | /mnt/anka 916 G, ~673 G boş |
| Java | OpenJDK 17 |

## Neden tam ROM derlemesi imkânsız

- AOSP `m` derlemesi Soong + Ninja + javac + kotlinc + dexing zinciri çalıştırır.
- Pratik alt sınır: **16 GB RAM**, önerilen 32 GB; 4 thread'de derleme süresi
  saatler değil, günler olur (`-j4` ile).
- 8 GB'da `ninja` linker/OOM ile ölür; swap'a düşerse derleme pratikte durur.
- Disk: tam derleme ~150–250 GB ara çıktı ister (bizde var) ama RAM yok.

## Strateji (3 katman)

### 1. Taban: prebuilt (derlenmiş) Android
- Yerel: `~/android-sdk-local/system-images/android-30/aosp_atd/x86_64`
  (kernel-ranchu, system.img, vendor.img, ramdisk.img) — emülatörde çalışır.
- Alternatif: resmî LineageOS GSI / Android-x86 imajı (indirilebilir).
- AOS, bu taban üzerine **overlay + uygulama + yama** olarak binilir.

### 2. Kaynak değişiklikleri: patch
- `patches/` altındaki unified diff'ler AOSP/LineageOS ağacına uygulanır.
- Gerçek derleme CI'da: GitHub Actions `ubuntu-latest` (16 GB RAM, 4 vCPU)
  veya self-hosted güçlü makine. `.github/workflows/aos-build.yml`.

### 3. Yerelde derlenebilen: AOS Control Center
- Saf Android uygulaması (Kotlin), Gradle.
- RAM sınırlı derleme: `--max-workers=2`, `-Xmx1536m`, `org.gradle.parallel=false`.
- Çıktı: `releases/AOS-Control-Center.apk` — gerçek, kurulabilir APK.

## Kural
Başarısız/derlenmemiş hiçbir şey "çalışıyor" olarak raporlanmaz.
Her iddia için komut çıktısı (log, `ls`, `df`, `adb`) kanıt olarak saklanır.
