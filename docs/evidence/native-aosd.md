# Kanıt — Native `aosd` ve kernel katmanı (bağımsız doğrulama)

Tarih: 2026-12-01 20:45 — lead tarafından yeniden çalıştırıldı.

## 1. Derleme (host sözdizimi)

```
$ make -C native/aosd check
g++ -std=c++17 -Wall -Wextra -Werror -Wpedantic -Wshadow -DAOS_HOST_BUILD -Istubs -I. -fsyntax-only \
    main.cpp metrics.cpp config.cpp controller.cpp system_io.cpp binder_service.cpp log.cpp
== syntax check OK
```
7 çeviri birimi, `-Werror` ile temiz.

## 2. Testler

```
$ make -C native/aosd test
144 checks, 0 failures
ALL TESTS PASSED
```
Bozuk config JSON'u önceki yapılandırmayı koruyor:
`[aosd/w] config: unexpected end of input at byte 7 (keeping previous configuration)`.

## 3. Gerçek sistemde çalıştırma

```
$ ./out/aosd-host --once
{"schema":1,"mem":{"total_kb":8025188,"free_kb":3473968,"available_kb":5244176,
 "swap_total_kb":10485752,"zram_swap_used_kb":1259096},
 "cpu":{"busy_pct":null,"policies":[
   {"policy":0,"governor":"powersave","cur_khz":3099988,"min_khz":400000,"max_khz":3100000,
    "available_governors":"performance powersave"}, ... 4 policy]}, ...}
```
Bu, bu makinenin gerçek `/proc` + `/sys` verisidir — sahte veri değil.

## 4. Kernel paketi

```
$ bash patches/kernel/scripts/selfcheck.sh
15 passed, 0 failed
KERNEL SELF-CHECK PASSED
```
- `0001-aos-add-sysfs-control-interface.patch` temiz ağaca uygulanıyor, yalnızca yeni
  dosya ekliyor (`drivers/aos/{Kconfig,Makefile,aos_sysfs.c}`, `include/linux/aos.h`).
- `0002-aos-build-integration.patch` bağlamı **doğrulanmadı** (android12-5.10 ağacı yok) —
  betik sessizce geçmiyor, manuel adım yazıp `exit 2` veriyor. Dürüst davranış.

## 5. Doğrulanmayan (açıkça)
Soong/`m aosd`, cihazda binder IPC, SELinux politika derlemesi, kernel derlemesi.
Hepsi CI/gerçek ağaç gerektiriyor; README'lerde komutlarıyla yazılı.
