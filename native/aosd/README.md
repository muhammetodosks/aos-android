# aosd — AOS native sistem servisi

`/system/bin/aosd`, AOS'un native katmanındaki tek yetkili yapılandırma
servisidir. `/proc` ve `/sys` üzerinden sistem metriklerini **okur**, kullanıcı
ayarlarını (`/data/system/aos/config.json`) **uygular** ve `IAosService` AIDL
arayüzü ile Control Center / SystemUI'ye **sunar**.

Tasarım ilkesi: **çekirdek mekanizma, kullanıcı alanı politika.** aosd yalnızca
açıkça izin verilen (allowlist) düğümlere yazar; yazamadığı bir düğüm için
yetki yükseltmeye çalışmaz, hatayı raporlar.

---

## 1. Durum: doğrulanmış / doğrulanmamış

| Ne | Durum | Kanıt |
|---|---|---|
| C++17 kaynak sözdizimi (7 çeviri birimi, `-Wall -Wextra -Werror -Wpedantic -Wshadow`) | **DOĞRULANDI** | §5.1 `make check` |
| Host birim + entegrasyon testleri (144 kontrol) | **DOĞRULANDI** | §5.2 `make test` |
| AIDL yapısal doğrulama (5 metot, imzalar, paket yolu) | **DOĞRULANDI** | §5.3 `make check-aidl` |
| Host binary ile gerçek `/proc` + `/sys` okuma, JSON geçerliliği | **DOĞRULANDI** | §5.4 |
| sysfs allowlist, governor/frekans/zram guard rail'leri | **DOĞRULANDI** (fixture ağacı) | `make test` |
| Soong/`m aosd` derlemesi | **DOĞRULANMADI** — AOSP ağacı ve 16 GB CI gerekir | — |
| Binder IPC'nin cihazda çalışması | **DOĞRULANMADI** — libbinder_ndk host'ta stub | — |
| SELinux politikasının derlenmesi | **DOĞRULANMADI** — `m selinux_policy` gerekir | `sepolicy/aosd.te` risk notu |
| zram swap yeniden oluşturma (mkswap/swapon) | **DOĞRULANMADI** — root/CAP_SYS_ADMIN + cihaz gerekir | §7 |

> Kural: bu tabloda "DOĞRULANMADI" yazan hiçbir satır çalışıyor kabul edilmez.
> Host testleri gerçek kod çalıştırır (stub yalnızca binder başlıklarıdır).

---

## 2. Dosya haritası

```
native/aosd/
├── Android.bp                  cc_binary "aosd" + aidl_interface "com.aos.IAosService"
├── init.aos.rc                 service aosd (user/group system) + opsiyonel aosd-root
├── aidl/com/aos/IAosService.aidl   getMetrics, getThermal, setGovernor,
│                                   setZramSize, applyProfile
├── main.cpp                    CLI, sinyal yönetimi, politika döngüsü
├── controller.{h,cpp}          config + metrics + writer orkestrasyonu (mutex'li)
├── metrics.{h,cpp}             /proc, cpufreq, thermal, zram okuyucuları + JSON
├── config.{h,cpp}              sıfır bağımlılıklı JSON ayrıştırıcı + şema doğrulama
├── system_io.{h,cpp}           tek yazma noktası: allowlist + guard rail'ler
├── binder_service.{h,cpp}      libbinder_ndk servisi, UID kapısı
├── log.{h,cpp}                 liblog (cihaz) / stderr (host) facade
├── sepolicy/
│   ├── aosd.te                 domain, okuma/yazma kuralları, neverallow risk analizi
│   ├── file_contexts           /system/bin/aosd, /data/system/aos(/.*)?
│   └── genfs_contexts          /sys/kernel/aos -> sysfs_aos
├── stubs/                      SADECE HOST: binder_ndk.h, AIDL başlığı, stub .cpp
├── tests/host/                 144 assertion + check_aidl.py
└── Makefile                    check / test / check-aidl / host / clean
```

Yaklaşık 3.7 bin satır (yorumlar ve sepolicy dahil).

---

## 3. AIDL arayüzü

`aidl/com/aos/IAosService.aidl` — sistem-içi (unstable, VINTF değil):

```aidl
String  getMetrics();                                  // JSON, şema §4
String  getThermal();                                  // JSON, sadece sıcaklık
boolean setGovernor(in String target, in String governor); // "all" | "policy0" | "cpu3"
boolean setZramSize(int sizeMb);                       // 64..16384 MiB
boolean applyProfile(in String profile);               // config.json profilleri
```

`getMetrics()` örneği (host'ta gerçek makineden üretildi, kısaltılmış):

```json
{"schema":1,
 "mem":{"total_kb":8025188,"available_kb":5187072,"swap_total_kb":10485752,
        "swap_free_kb":9144932,"zram_swap_used_kb":1324316},
 "cpu":{"busy_pct":null,"total_jiffies":909918,"policies":[
        {"policy":0,"governor":"powersave","cur_khz":3100010,
         "min_khz":400000,"max_khz":3100000,
         "available_governors":"performance powersave"}]},
 "zram":{"present":true,"disksize_bytes":6442450944,"ratio":0.0},
 "thermal":{"zones":[{"zone":0,"type":"acpitz","temp_mc":72000}],"max_c_mc":72000},
 "load":{"one":1.25,"five":0.80,"fifteen":0.42},"uptime_s":12345.7}
```

JSON seçilmesinin nedeni: `config.json` ile aynı biçim, Parcelable sürüm
uyumsuzluğu yok, Kotlin tarafı yeni alanları yok sayarak ileri uyumlu kalır.
Tüm dizeler kaçışlanır (`JsonEscape`), belge boyutu sınırlıdır.

---

## 4. Yapılandırma (`/data/system/aos/config.json`)

Şema (tüm alanlar opsiyonel; örnek `aosd --write-default`):

```json
{
  "version": 1,
  "cpu":     { "governor": "schedutil", "min_freq_khz": 0, "max_freq_khz": 0 },
  "zram":    { "size_mb": 2048, "swapon": false },
  "thermal": { "warn_mc": 75000, "critical_mc": 95000 },
  "applied_profile": "balanced",
  "profiles": {
    "powersave":   { "cpu": { "governor": "powersave", "max_freq_khz": 1200000 },
                     "zram": { "size_mb": 3072 } },
    "balanced":    { "cpu": { "governor": "schedutil" }, "zram": { "size_mb": 2048 } },
    "performance": { "cpu": { "governor": "performance" }, "zram": { "size_mb": 1024 } }
  }
}
```

Kurallar:
- `version` 1 olmalı; bilinmeyen anahtarlar **uyarı** üretir, hata değil.
- JSON ayrıştırıcı sınırlıdır: 256 KiB üstü reddedilir, 16 seviyeden derin
  yuvalama reddedilir, kontrol karakterleri/kaçış hataları reddedilir.
- Bozuk dosya **önceki iyi yapılandırmayı bozmaz** (test edilir).
- `zram.swapon=true` yalnızca zram0 aktif swap taşıyorsa gerekir; `swapoff` +
  `reset` + `disksize` + `mkswap` + `swapon` sırası uygulanır (§7).
- `swapon` varsayılan **false**: veri kaybı riski taşıyan işlem opt-in'dir.

---

## 5. Derleme ve doğrulama

### 5.1 Sözdizimi (host, bu makinede çalıştırıldı)

```console
$ cd native/aosd && make check
g++ -std=c++17 -Wall -Wextra -Werror -Wpedantic -Wshadow -DAOS_HOST_BUILD \
    -Istubs -I. -fsyntax-only main.cpp metrics.cpp config.cpp controller.cpp \
    system_io.cpp binder_service.cpp log.cpp
== syntax check OK
```

Stub'lar (`stubs/`) yalnızca libbinder_ndk API'lerini ve AIDL'in ürettiği
başlık biçimini taklit eder; cihaz derlemesinde kullanılmaz (`Android.bp`
onları listelemez).

### 5.2 Testler

```console
$ make test
== running host tests
144 checks, 0 failures
ALL TESTS PASSED
```

Kapsam: config/JSON (derin yuvalama, boyut, tip hataları, aralık), `/proc`
ayrıştırıcıları, delta tabanlı CPU yüzdesi, allowlist (pozitif/negatif
yollar), governor seçimi (kernel listesine karşı doğrulama), frekans
kelepçeleme ve yazma sırası, zram meşgul reddi, dry-run, uçtan uca
`Controller` (reload + applyProfile + bozuk config dayanıklılığı), JSON
dengesi.

### 5.3 AIDL

```console
$ make check-aidl
ok: package com.aos
ok: interface IAosService
ok: String getMetrics()   ok: String getThermal()
ok: boolean setGovernor() ok: boolean setZramSize() ok: boolean applyProfile()
ok: exactly 5 methods, no extras
AIDL check OK
```

### 5.4 Çalışan host binary (gerçek `/proc` + `/sys`)

```console
$ make host && ./out/aosd-host --version
aosd 0.1.0 (AOS)

$ ./out/aosd-host --once --proc-root /proc --sys-root /sys | python3 -m json.tool >/dev/null && echo valid
valid
# 8.0 GB RAM, 4 cpufreq policy, 3 thermal zone, zram0 present — hepsi gerçek.

$ ./out/aosd-host --print-thermal
{"zones":[{"zone":0,"type":"acpitz","temp_mc":72000},
          {"zone":1,"type":"pch_skylake","temp_mc":55500},
          {"zone":2,"type":"x86_pkg_temp","temp_mc":74000}],"max_c_mc":74000}

$ ./out/aosd-host --no-binder --dry-run --config=/tmp/aosd-demo-config.json
[aosd/i] config: loaded ... (version 1, 3 profiles)
[aosd/w] governor: governor 'schedutil' not available on policy0
         (have: performance powersave)                      # gerçek host çekirdeği
[aosd/w] zram: zram0 carries 1324300 KiB of active swap; set zram.swapon=true ...
[aosd/i] thermal: normal (62.0 C)
```

Bu çıktı, daemon'ın "yazamıyorsa uydurmuyor" davranışını da kanıtlar: host
çekirdeğinde `schedutil` yok, aosd bunu reddediyor ve sahte başarı
döndürmüyor.

### 5.5 Cihaz/CI derlemesi (bu makinede ÇALIŞTIRILMADI)

```bash
# 16 GB runner, AOSP/LineageOS ağacı:
source build/envsetup.sh && lunch aos_x86_64-userdebug
m aosd com.aos.IAosService
# beklenen çıktı: out/target/product/aos_x86_64/system/bin/aosd
#                out/target/product/aos_x86_64/system/etc/init/init.aos.rc
```

Doğrulama (cihazda):
```bash
adb shell getprop | grep aos
adb shell service list | grep com.aos.IAosService
adb shell dumpsys -l | grep -i aos
adb shell cat /sys/kernel/aos/abi_version     # patches/kernel uygulandıysa "1"
```

---

## 6. Yetki ve güvenlik modeli

### 6.1 Süreç
`init.aos.rc`: `user system`, `group system`, yetenek (capability) yok,
`seclabel` varsayılan olarak `init_daemon_domain(aosd)` üzerinden `aosd`.
`/data/system/aos` dizini `0770 system system` olarak `on post-fs-data`'da
oluşturulur.

**DAC gerçeği:** bazı çekirdeklerde `scaling_governor` ve `zram0/reset`
`root:root 0644`'tür; `system` yazamaz. aosd bu durumda `EACCES` loglar,
çökmez, yetki yükseltmez. Yazma gerekiyorsa `init.aos.rc` içindeki
`aosd-root` servisi bilinçli olarak açılır:

```bash
adb shell setprop persist.aos.privileged 1   # stop aosd; start aosd-root
```

Bu, DAC sınırlamasını gevşetir; SELinux domain'i **aynı** kalır, permissive
mod asla kullanılmaz.

### 6.2 Yazma allowlist'i (`system_io.cpp`)
Yol hiçbir zaman kullanıcı girdisinden oluşmaz. Derleme zamanında sabit
`(önek, indeks, sonek)` üçlüleri:

| Yol | İşlem |
|---|---|
| `/sys/devices/system/cpu/cpufreq/policyN/scaling_governor` | yaz (N ∈ 0..15) |
| `/sys/devices/system/cpu/cpufreq/policyN/scaling_{min,max}_freq` | yaz |
| `/sys/devices/system/cpu/cpuN/cpufreq/scaling_{governor,min,max}_freq` | yaz (eski düzen) |
| `/sys/block/zram0/{disksize,reset}` | yaz — **yalnızca zram0** |
| `/sys/kernel/aos/<token>` | yaz (AOS çekirdek düğümü) |

Ek korumalar:
- Governor, çekirdeğin `scaling_available_governors` listesinde **birebir**
  bulunmalı; aksi halde `kRejected`.
- Frekanslar `cpuinfo_min/max_freq` içine kelepçelenir; `min > max` oluşmayacak
  sırada yazılır (önce max ya da önce min, mevcut değere göre).
- zram0 aktif swap taşıyorsa ve `zram.swapon=false` ise `kBusy` — dokunulmaz.
- `..` içeren, allowlist dışına çıkan, 16'dan büyük policy indeksi olan her yol
  `open()` çağrılmadan reddedilir (test edilir).

### 6.3 Binder kapısı
`setGovernor`, `setZramSize`, `applyProfile` yalnızca `uid 0` ve `uid 1000`
(`system`) tarafından çağrılabilir; diğer UID'ler `EX_SECURITY` alır.
Uygulamalar için doğru yol framework'ün `android.permission.AOS_CONTROL`
kontrolünü yapan bir sistem servisi sarmalayıcısı sunmasıdır — SELinux domain
koruması binder çağrısını yetkilendirmez, bu yüzden UID kapısı daemon'da.

### 6.4 SELinux
`sepolicy/aosd.te` her yazma kuralını tek tek listeler ve AOSP 13
`neverallow` risklerini (özellikle `sysfs_zram` ve
`sysfs_devices_system_cpu` yazmaları) ayrı bir blokta analiz eder; kural
reddedilirse izlenecek yollar (init tetikleyicisi, cihaza özel muafiyet,
özelliği kapatma) yazılıdır. `permissive aosd`, `dontaudit` ile gizleme veya
domain genişletme **yasak**.

---

## 7. Bilinen sınırlar (dürüst liste)

1. **Soong derlemesi yapılmadı.** `Android.bp` 5.10/AOSP 13 düzenine göre
   yazıldı; `com.aos.IAosService-ndk` modül adı Soong sürümüne göre
   değişebilir (dosyada not var).
2. **Binder stub.** Host binary'de `AServiceManager_addService` her zaman
   hata döner; host'ta AIDL yolu çalıştırılamaz. Sözdizimi ve iş mantığı
   doğrulanır, IPC değil.
3. **zram swap yeniden oluşturma** `CAP_SYS_ADMIN` ister; `aosd-root` ve
   ek sepolicy (yorumlu) olmadan çalışmaz. Varsayılan kapalıdır.
4. **Termal politika uygulanmaz.** aosd `kNormal/kWarn/kCritical` durumunu
   yalnızca *raporlar*; kullanıcının profilini sessizce değiştirmez. Profil
   değişimi framework/SystemUI kararıdır (SPEC §10: güvenlik mekanizmaları
   sessizce kapatılmaz).
5. **`/sys/kernel/aos` düğümü** yalnızca `patches/kernel` uygulanmışsa vardır;
   yoksa aosd bunu "absent" olarak loglar ve çalışmaya devam eder.
6. **CPU yüzdesi** ilk örnekte `null`'dır (delta için iki örnek gerekir);
   `--once` tek örnek aldığı için `busy_pct` null döner.

---

## 8. Hızlı komutlar

```bash
cd native/aosd
make check            # sözdizimi (stub başlıklarla)
make test             # 144 kontrol
make check-aidl       # AIDL yapısal kontrol
make host             # çalıştırılabilir host binary (binder stub)
make all              # üçü birden
make clean

./out/aosd-host --help
./out/aosd-host --once --proc-root /proc --sys-root /sys
./out/aosd-host --validate-config --config /tmp/aosd-demo-config.json
./out/aosd-host --write-default --config /tmp/aosd-demo-config.json
```
