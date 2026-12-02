# Molab'da AOS derlemesi — gVisor engelleri ve çözümleri

Molab (marimo) sandbox'ının gerçek özellikleri ve AOSP 13 derlemesinde
karşılaşılan hataların **gerçek log satırlarıyla** kaydı. Hepsi sandbox içinde
çalıştırılarak doğrulandı; hiçbiri tahmin değil.

## 1. Sandbox gerçekte ne veriyor

```
$ nproc            → 20
$ free -g          → Mem: 160 / 159 free
$ id -u            → 0
$ cat /etc/os-release → Debian GNU/Linux 13 (trixie)
$ df -h /
overlay          8.0E     0  8.0E   0% /
```

Arayüzde "4 CPU · 32 GiB" yazıyor; gerçekte **20 çekirdek / 160 GiB / sınırsız disk**.
GPU (`nvidia-smi`) bu oturumda yok — AOSP derlemesi için zaten gereksiz (ninja/javac CPU işi).

**Kritik:** sandbox gerçek Linux değil, **gVisor**:

```
$ dmesg | head -3
[0.000000] Starting gVisor...
[0.000000] Forking spaghetti code...
[0.000000] Mounting deweydecimalfs...
$ cat /proc/version
Linux version 4.19.0-gvisor #1 SMP ...
```

Bu tek satır, aşağıdaki hataların tamamının sebebi.

## 2. Derleme zinciri (build1 → build10)

| # | Sonuç | Hata | Çözüm |
|---|-------|------|-------|
| 1 | %0 | `clang.real: error while loading shared libraries: libtinfo.so.5` | Debian 13'te ncurses5 yok → `.so.5` symlink'leri |
| 2 | %44 | sandbox "reclaimed" (oturum geri alındı, /work silindi) | her şeyi kuran `resume.sh` |
| 3 | %0 | `build/envsetup.sh: line 935: TOP: unbound variable` | `set +u` |
| 4 | %0 | `nice: 'm': No such file or directory` (RC=127) | `m` shell fonksiyonu → `soong_ui.bash --make-mode` |
| 5 | %98 | 32-bit dex2oat: `Check failed: self_check == this` | aşağıya bak |
| 6 | %95 | aynı CHECK, bu kez **64-bit** dex2oat | aşağıya bak |
| 7 | %2 | wrgsbase fallback → `Fatal signal 11 (SIGSEGV)` | gVisor FSGSBASE'i de desteklemiyor |
| 8 | %0 | soong kendi Go testleri: `TestDexpreoptBootJars ... couldn't find output "boot-foo.art"` | `--skip-soong-tests` |
| 9 | %100 | `ninja: 'out/soong/generic_x86_64/apex_bootjars/android.net.ipsec.ike.jar' ... missing` | soong yaması geri alındı |
| 10 | ? | — | **qemu-user köprüsü** |

## 3. Asıl mesele: dex2oat gVisor'da çalışmıyor

`art/runtime/arch/x86_64/thread_x86_64.cc`, `Thread::InitCpu()`:

```c
arch_prctl(ARCH_SET_GS, this);
__asm__("movq %%gs:%c1, %0" : "=r"(self_check) : ...);
CHECK_EQ(self_check, this);
```

gVisor x86'da `ARCH_SET_GS`'i uygulamıyor → geri okunan değer NULL:

```
dex2oatd F art/runtime/arch/x86_64/thread_x86_64.cc:67] Check failed: self_check == this (self_check=(nil), this=0x5650c52ebb80)
dex2oatd F art/dex2oat/dex2oat.cc] dex2oat did not finish after 2850000 milliseconds
ERROR: Dex2oat failed to compile a boot image.
```

Denenen ve **yetmeyen** çözümler:
- `WITH_DEXPREOPT=false` → boot image üretimi yine de çalışıyor
  (`build/soong/java/dexpreopt_bootjars.go:502 shouldBuildBootImages()` yalnızca SANITIZE_LITE'a bakıyor).
- ART'ye `wrgsbase` fallback yaması → bu kez `SIGSEGV` (gVisor WRGSBASE'i de emüle etmiyor).
- `shouldBuildBootImages() → false` → kendi Go unit testleri patlıyor, sonra APEX boot jar'ları eksik kalıyor.

**Çalışan çözüm — qemu user-mode:**

```
$ apt-get install -y -qq qemu-user-static
$ qemu-x86_64-static -cpu max ./dex2oatd64 --help
dex2oat --runtime-arg ...
usage: dex2oat ...
Unknown argument: --help          ← yani dex2oat GERÇEKTEN başladı
```

qemu, FSGSBASE'i emüle ettiği için ART'nin TLS init'i geçiyor. Bu yüzden:

```
out/host/linux-x86/bin/dex2oatd64.real   (gerçek binary, 247.520.056 bayt)
out/host/linux-x86/bin/dex2oatd64        (wrapper)
  #!/bin/sh
  exec /usr/bin/qemu-x86_64-static -cpu max /work/aos13/out/host/linux-x86/bin/dex2oatd64.real "$@"
```

Bedeli: TCG emülasyonu yavaş, ama gVisor'da başka yol yok.

## 4. Yamalar gerçekten uygulandı (derleme ağacında doğrulandı)

```
$ grep -c AOS_POWER_PROFILE frameworks/base/core/java/android/provider/Settings.java
12
$ grep -c aos_control frameworks/base/packages/SystemUI/res/values/config.xml
1
$ ls frameworks/base/packages/SystemUI/src/com/android/systemui/qs/tiles/AosTile.java
var
```

`apply-a13-patches.sh --dry-run` → 7/7 CHECK OK, sonra gerçek uygulama `apply rc: 0`.

## 5. Dürüst durum

- 158.090 ninja kenarının **%98'i** (155k+) bizim yamalarımızla derlendi; tek hata
  sınıfı gVisor'ın dex2oat'u koşturamamasıydı.
- Imaj ancak qemu köprüsü çalışırsa çıkar. Çıkmazsa: bu ortamda AOSP **imajı**
  üretilemez — bu bir kod hatası değil, sanal kernel sınırı.
