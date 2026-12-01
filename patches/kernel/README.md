# AOS çekirdek yapılandırması ve yamaları

Bu dizin AOS'un çekirdek katmanını **kaynak düzeyinde** tanımlar:

| Dosya | Ne yapar | Doğrulama |
|---|---|---|
| `aos_defconfig.fragment` | zram, zsmalloc, schedutil, thermal, governor'lar, `CONFIG_AOS_SYSFS` | Sembol sözdizimi + güvenlik-politikası kontrolü (selfcheck) |
| `0001-aos-add-sysfs-control-interface.patch` | `drivers/aos/` + `include/linux/aos.h`, `/sys/kernel/aos/*` | **Temiz ağaca uygulanıyor** (selfcheck, `git apply`) |
| `0002-aos-build-integration.patch` | `drivers/Kconfig`, `drivers/Makefile` iki satır | Diff biçimi doğrulandı; **bağlam (context) doğrulanmadı** |
| `scripts/apply-kernel.sh` | Fragment birleştirme + yama uygulama + harici modül derleme | `shellcheck` temiz, `--dry-run` testli |
| `scripts/selfcheck.sh` | Bu dizinin doğrulanabilir kısmını denetler | 15/15 PASS |

> **Dürüstlük notu:** Bu makinede (7.7 GB RAM, 4 thread, çekirdek kaynak ağacı
> yok) **hiçbir çekirdek derlemesi yapılmadı**. Ne `0001`'deki C kodu ne de
> `0002`'nin bağlamı derlenerek doğrulanmadı. Aşağıdaki "doğrulandı" ifadeleri
> yalnızca diff biçimi, temiz ağaca uygulanabilirlik ve kabuk betiği
> denetimleri için geçerlidir.

---

## 1. `aos_defconfig.fragment`

`merge_config.sh` biçiminde, yorumlu. Tam liste ve gerekçeler:

| Sembol | Değer | Gerekçe |
|---|---|---|
| `CONFIG_ZRAM` | `y` | 4–8 GB cihazda en etkili bellek kaldıracı; aosd zram0'ı yönetir |
| `CONFIG_ZRAM_DEF_COMP_LZ4` | `y` | En düşük gecikme/maliyet dengesi |
| `CONFIG_ZSMALLOC` | `y` | zram'ın tek arka uç ayırıcısı |
| `CONFIG_ZSMALLOC_STAT` | `y` | `/sys/kernel/debug/zsmalloc/*` teşhis verisi |
| `CONFIG_SWAP`, `CONFIG_FRONTSWAP` | `y` | zram swap ve sıkıştırılmış ön-bellek |
| `CONFIG_CPU_FREQ` | `y` | governor/frekans arayüzünün ön koşulu |
| `CONFIG_CPU_FREQ_STAT` | `y` | `time_in_state` telemetrisi |
| `CONFIG_CPU_FREQ_GOV_SCHEDUTIL` + varsayılan | `y` | EAS/schedutil: kullanıcıya "balanced"ın karşılığı |
| `CONFIG_CPU_FREQ_GOV_{PERFORMANCE,POWERSAVE,ONDEMAND,CONSERVATIVE,USERSPACE}` | `y` | Kullanıcı seçebilsin; Control Center'ın listesi budur |
| `CONFIG_THERMAL` + `THERMAL_GOV_STEP_WISE` + varsayılan | `y` | Isıl koruma çekirdekte kalır (aosd yalnızca okur) |
| `CONFIG_CPU_THERMAL`, `CONFIG_DEVFREQ_THERMAL` | `y` | CPU/GPU ısıl kısıtlama |
| `CONFIG_AOS_SYSFS` | `y` | `/sys/kernel/aos/*`; 0001+0002 olmadan `olddefconfig` sembolü düşürür |

Bilinçli olarak **açılmayanlar**:
- `CONFIG_ZRAM_WRITEBACK`: ayrı bir write-back aygıtı ve politika ister;
  açmadan önce veri kaybı analizi gerekir (dosyada yorumlu).
- `CONFIG_THERMAL_EMULATION`: test amaçlı yapay trip noktaları; üretimde
  termal korumayı yanıltabilir.

Fragment hiçbir güvenlik seçeneğini **kapatmaz** (`SELinux`, `MODULE_SIG`,
`STRICT_KERNEL_RWX`, `RANDOMIZE_BASE` vb. yalnızca açık bırakılır).
`selfcheck.sh` bunu kural olarak denetler.

---

## 2. Yamalar

### 0001 — `/sys/kernel/aos` kontrol arayüzü (gerçek, uygulanabilir)

Yeni dosyalar (bağlam gerektirmez, bu yüzden her 5.4+ ağacına uygulanır):

```
drivers/aos/Kconfig          CONFIG_AOS_SYSFS (tristate)
drivers/aos/Makefile         obj-$(CONFIG_AOS_SYSFS) += aos_sysfs.o
drivers/aos/aos_sysfs.c      kobject + 6 sysfs niteliği + notifier zinciri
include/linux/aos.h          struct aos_control, struct aos_event, API
```

Arayüz:

| Düğüm | Erişim | Aralık / doğrulama |
|---|---|---|
| `abi_version` | RO | `1` (userspace daha yenisini görürse yazmamalı) |
| `profile` | RW | `[a-z0-9_-]{1,24}` |
| `min_freq_khz` | RW | 0..6 000 000 (0 = taban yok) |
| `max_freq_khz` | RW | 0..6 000 000 (0 = tavan yok) |
| `zram_target_mb` | RW | 0..16 384 (0 = dokunma) |
| `thermal_margin_mc` | RW | 0..30 000 |

Tasarım: çekirdek **mekanizma**, kullanıcı alanı **politika**. Değerler
doğrulanır, mutex korumalı bir kontrol bloğunda tutulur ve
`blocking_notifier_call_chain()` ile istemcilere yayınlanır. İstemci yoksa
düğümler okunur/yazılır ama **etkisizdir** — sahte bir "uygulandı" izlenimi
vermez. `drivers/aos` ağaç dışı modül olarak da derlenebilir
(`CONFIG_AOS_SYSFS=m` / `make M=drivers/aos modules`), böylece ağacı hiç
değiştirmeden denenebilir.

### 0002 — derleme entegrasyonu (bağlamı DOĞRULANMADI)

İki satır ekler:

```diff
 drivers/Kconfig   : + source "drivers/aos/Kconfig"      (drivers/base/Kconfig'ten sonra)
 drivers/Makefile  : + obj-$(CONFIG_AOS_SYSFS)  += aos/  (başlık yorumundan sonra)
```

Bağlam `android12-5.10` düzenine göre yazıldı; bu ortamda bir çekirdek ağacı
olmadığı için **doğrulanamadı**. `apply-kernel.sh` uygulanamazsa sessizce
geçmez: hunk'ı reddeder, hangi iki satırın elle ekleneceğini yazar ve çıkış
kodu 2 verir. `--dry-run` ile önce denemek önerilir.

---

## 3. Uygulama

```bash
# 0) Önce kuru çalıştırma (hiçbir şey yazmaz)
patches/kernel/scripts/apply-kernel.sh --kernel-dir ~/aosp/kernel/x86_64 \
    --arch x86 --defconfig x86_64_defconfig --dry-run

# 1) Tam ağaç (CI / 16 GB runner)
patches/kernel/scripts/apply-kernel.sh --kernel-dir ~/aosp/kernel/x86_64 \
    --arch x86 --defconfig x86_64_defconfig
# 2) Fragment'i çekirdek ağacına uygulanmış olarak doğrula
make -C ~/aosp/kernel/x86_64 ARCH=x86 olddefconfig
grep -E 'CONFIG_(ZRAM|ZSMALLOC|CPU_FREQ_GOV_SCHEDUTIL|THERMAL|AOS_SYSFS)=' \
    ~/aosp/kernel/x86_64/.config
```

ARM64/GKI için `--arch arm64 --defconfig gki_defconfig` kullanın.

Sadece modülü denemek (ağacı Kconfig/Makefile düzeyinde değiştirmeden):

```bash
patches/kernel/scripts/apply-kernel.sh --kernel-dir ~/kernel/tree \
    --mode external --skip-fragment
# -> ~/kernel/tree/drivers/aos/aos_sysfs.ko
# Ağaçta `make modules_prepare` yapılmış olmalı.
```

Çıkış kodları: `0` başarı, `1` ortam/kullanım hatası, `2` yama uygulanamadı
(elle adımlar yazdırılır), `3` defconfig birleştirme hatası.

---

## 4. cpufreq entegrasyon planı (yazılmadı — bilinçli)

`/sys/kernel/aos/{min,max}_freq_khz` bugün yalnızca **saklanır**; cpufreq
politikalarına uygulanması ayrı bir yama (planlanan 0003) gerektirir. Sahte
bir "yama" yazmak yerine doğru plan:

1. **Yer:** `drivers/cpufreq/cpufreq.c` içinde, `static` iç yardımcılara
   (`cpufreq_set_policy()`, `cpufreq_policy_alloc()`) erişebilmek için. Ayrı
   bir modül yolu yok: bu semboller `EXPORT_SYMBOL` değil, `symbol_get` ile
   çağırmak desteklenmeyen bir hack olur.
2. **Kayıt:** `cpufreq_core_init()` içinde `aos_register_client(&aos_cpufreq_nb)`;
   `cpufreq_core_exit()` içinde `aos_unregister_client()`. Modül init sırası:
   `drivers/aos` `cpufreq`'ten önce yüklenmeli (`late_initcall` yerine
   `module_init` + `aos_get_control()` ile ilk senkronizasyon).
3. **Bağlam:** notifier `blocking_notifier_call_chain()` ile **süreç
   bağlamında** (sysfs store) çağrılır; `mutex_lock` ve
   `down_write(&policy->rwsem)` güvenlidir. IRQ bağlamı yoktur.
4. **Algoritma (politika başına):**
   - `cpufreq_cpu_get(cpu)` ile referans al, `!policy` ise atla, sonunda
     `cpufreq_cpu_put()`.
   - `min = ctl.min_freq_khz ?: policy->cpuinfo.min_freq`,
     `max = ctl.max_freq_khz ?: policy->cpuinfo.max_freq`.
   - `clamp_t()` ile `cpuinfo.min_freq..cpuinfo.max_freq` aralığına kelepçele;
     `min > max` ise `max`'ı `min`'e çek ve `pr_warn` ile bildir (kullanıcı
     hatası sessizce yutulmaz).
   - Yazma sırası: daraltırken önce `max`, sonra `min`; genişletirken tersi
     (kullanıcı alanındaki `system_io.cpp` ile aynı kural).
   - Değişikliği `cpufreq_set_policy(policy, new_policy)` ile uygula; hedef
     frekansı `cpufreq_driver_target()` ile **doğrudan sürmeye çalışma** —
     bu governor'ı (schedutil/EAS) devre dışı bırakır ve termal yönetimle
     çakışır.
5. **Yapılmaması gerekenler:** offline politikaları zorla online yapmak,
   `policy->min/max`'ı kilitsiz yazmak, termal trip noktalarını değiştirmek,
   `powersave`/`performance` governor'larını zorla seçmek.
6. **Cihaz testi (yamadan sonra):**
   ```bash
   adb shell 'echo 1200000 > /sys/kernel/aos/max_freq_khz'
   adb shell 'cat /sys/devices/system/cpu/cpufreq/policy*/scaling_max_freq'
   adb shell 'cat /sys/kernel/aos/max_freq_khz'      # 1200000
   adb shell 'echo 0 > /sys/kernel/aos/max_freq_khz' # tavanı kaldır
   adb shell dmesg | grep aos                         # tek satır/uygulama
   ```
   Termal test: `stress-ng --cpu 4` altında `thermal_zone*/temp` ve
   `scaling_max_freq`'in trip sonrası düştüğünü doğrula (step_wise hâlâ
   çalışıyor olmalı).

Bugünkü desteklenen yol: **aosd doğrudan standart sysfs'e yazar**
(`policyN/scaling_max_freq`). Yani kullanıcı işlevi görür; 0003 yalnızca
arayüzü tek düğümde toplar.

### zram hedefi
`zram_target_mb` da bugün itibarıyla **danışma** niteliğindedir; gerçek
yeniden boyutlandırmayı aosd `/sys/block/zram0/{reset,disksize}` üzerinden
yapar. Çekirdek içi bir zram istemcisi (`drivers/block/zram/zram_drv.c`)
ancak swap güvenliği (aktif swap varken reset) tasarlandıktan sonra
eklenmelidir; bu yüzden burada yama yok.

---

## 5. Doğrulama (bu makinede çalıştırıldı)

```console
$ shellcheck -S warning patches/kernel/scripts/apply-kernel.sh
$ echo $?
0

$ bash patches/kernel/scripts/selfcheck.sh
PASS: bash -n apply-kernel.sh
PASS: shellcheck -S warning apply-kernel.sh
PASS: valid diff format: 0001-aos-add-sysfs-control-interface.patch (4 file(s))
PASS: valid diff format: 0002-aos-build-integration.patch (2 file(s))
PASS: apply-kernel.sh --dry-run reports 0001 applicable
PASS: apply-kernel.sh --dry-run exited 2 (0 clean / 2 manual steps, both expected)
PASS: manual-step guidance emitted when a hunk rejects
PASS: 0001 applies to empty tree (adds only new files)
PASS: 0001 created drivers/aos/aos_sysfs.c
PASS: 0001 created include/linux/aos.h
PASS: re-run is idempotent for 0001
PASS: fragment text-merge inserts the AOS block
PASS: fragment lines are syntactically valid Kconfig assignments
PASS: fragment never disables a security/hardening option
PASS: fragment enables CONFIG_AOS_SYSFS

15 passed, 0 failed
KERNEL SELF-CHECK PASSED
```

Bu kanıtların **kapsamadığı** şeyler: C kodunun derlenmesi, Kconfig
sembollerinin gerçek bir ağaçta çözülmesi, `0002` bağlamının eşleşmesi,
cihazda açılış. Bunlar 16 GB CI runner'da sırayla yapılmalıdır:

```bash
# CI'da (önerilen sıra)
patches/kernel/scripts/apply-kernel.sh -k "$KERNEL" -a arm64 -d gki_defconfig --dry-run
patches/kernel/scripts/apply-kernel.sh -k "$KERNEL" -a arm64 -d gki_defconfig
make -C "$KERNEL" ARCH=arm64 olddefconfig
make -C "$KERNEL" ARCH=arm64 -j"$(nproc)" Image modules   # gerçek derleme
```

---

## 6. Güvenlik notları

- Yamalar permissive SELinux, imza doğrulaması kapatma veya hata ayıklama
  arka kapısı **eklemez**.
- `/sys/kernel/aos` düğümleri `0644`'tür; yazma yetkisi SELinux'ta
  `aosd` domain'ine (veya ürün politikasına) aittir. Çekirdek, SELinux'un
  yerine geçmez; yalnızca değer doğrular.
- `min_freq_khz > max_freq_khz` gibi tutarsız istekler reddedilmez, güvenli
  biçimde kelepçelenir ve loglanır (kullanıcı ayarı cihazı kilitlememeli).
- Termal trip noktaları çekirdek/ACPI'ye aittir; AOS bunları değiştirmez.
