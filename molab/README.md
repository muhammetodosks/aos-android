# AOS — Molab'da tam imaj derleme (kopyala-yapıştır hücreler)

Hedef: `aosp_x86_64-userdebug` / `android-13.0.0_r83`, AOS yamaları uygulanmış,
çıktı `system.img + ramdisk.img + vendor.img + kernel` → yerel emülatörde boot.

Molab: 4 CPU, 32 GB RAM, 12 saat oturum, 90 dk boşta kapanma.
**Hücreleri sırayla çalıştır. Bir kez çalıştırdığın hücreyi tekrar çalıştırma** (marimo reaktif).

---

## Hücre 1 — ortam kontrolü (30 sn)

```python
import subprocess
print(subprocess.run("""
nproc; free -g | head -2; df -h / /tmp | tail -2; id -u
head -3 /etc/os-release; which git curl unzip python3 java repo || true
curl -sI https://android.googlesource.com | head -1
""", shell=True, capture_output=True, text=True).stdout)
```

Beklenen: `nproc` 4 (GPU açıksa daha fazla olabilir), disk bol, `id -u` = 0.

---

## Hücre 2 — araçlar + repo (1-2 dk)

```python
import subprocess
script = r'''
set -e
apt-get update -qq
DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
  git curl python3 unzip zip bc bison flex libssl-dev libncurses5 rsync \
  openjdk-11-jdk-headless ccache lz4
mkdir -p /root/bin
curl -s https://storage.googleapis.com/git-repo-downloads/repo > /root/bin/repo
chmod +x /root/bin/repo
ln -sf /root/bin/repo /usr/local/bin/repo
repo --version | head -2
java -version 2>&1 | head -1
'''
r = subprocess.run(["bash", "-lc", script], capture_output=True, text=True)
print(r.stdout[-2500:]); print("STDERR:", r.stderr[-1500:]); print("rc:", r.returncode)
```

---

## Hücre 3 — kaynak indir (20-40 dk, ~45 GB)

```python
import subprocess
script = r'''
set -e
mkdir -p /work/aos13 && cd /work/aos13
export PATH=/root/bin:$PATH
repo init -u https://android.googlesource.com/platform/manifest \
  -b android-13.0.0_r83 --depth=1 --partial-clone --clone-filter=blob:limit=10M
repo sync -c -j4 --force-sync --no-clone-bundle --no-tags --optimized-fetch 2>&1 | tail -40
du -sh /work/aos13
'''
r = subprocess.run(["bash", "-lc", script], capture_output=True, text=True)
print(r.stdout[-3000:]); print("rc:", r.returncode)
```

---

## Hücre 4 — AOS yamalarını indir + uygula (1 dk)

```python
import subprocess
PATCH_URL = "https://files.catbox.moe/0go0ge.tgz"   # AOS A13 yamaları (29 KB, sha256 3508ca4b…)
script = f'''
set -e
cd /work
curl -fsSL -o aos-patches.tgz "{PATCH_URL}"
ls -l aos-patches.tgz
mkdir -p aos-patches && tar -xzf aos-patches.tgz -C aos-patches
cd /work/aos13
AOS_PATCHROOT=/work/aos-patches bash aos-patches/scripts/apply-a13-patches.sh 2>&1 | tail -30
'''
r = subprocess.run(["bash", "-lc", script], capture_output=True, text=True)
print(r.stdout[-3000:]); print("rc:", r.returncode)
```

Doğrulama: script sonunda her yama için `APPLIES CLEAN` / `CUMULATIVE OK` görmelisin.

---

## Hücre 5 — derlemeyi arka planda başlat (6-9 saat)

```python
import subprocess
script = r'''
set -e
cd /work/aos13
export PATH=/root/bin:$PATH
export CCACHE_DIR=/work/ccache CCACHE_SIZE=20G
ccache -M 20G >/dev/null
rm -f /work/build.log
nohup bash -lc '
  cd /work/aos13
  export PATH=/root/bin:$PATH CCACHE_DIR=/work/ccache USE_CCACHE=1
  source build/envsetup.sh
  lunch aosp_x86_64-userdebug
  m systemimage vendorimage ramdisk -j4
  echo "BUILD_RC=$?"
' > /work/build.log 2>&1 &
echo started
'''
r = subprocess.run(["bash", "-lc", script], capture_output=True, text=True)
print(r.stdout, r.stderr[-500:], "rc:", r.returncode)
```

Bu hücre **hemen** döner; derleme `nohup` ile arka planda devam eder.

---

## Hücre 6 — ilerleme (istediğin zaman, derlemeyi öldürmez)

```python
import subprocess
print(subprocess.run("tail -15 /work/build.log; echo ---; pgrep -f 'soong_ui|ninja' | head -3; du -sh /work/aos13/out 2>/dev/null", shell=True, capture_output=True, text=True).stdout)
```

Bitince log sonunda `BUILD_RC=0` görürsün (0 = başarı).

---

## Hücre 7 — çıktıyı paketle (1 dk)

```python
import subprocess
script = r'''
set -e
OUT=/work/aos13/out/target/product/generic_x86_64
ls -lh $OUT/system.img $OUT/vendor.img $OUT/ramdisk.img $OUT/userdata.img $OUT/kernel-ranchu* 2>/dev/null
mkdir -p /work/artifacts && cd /work/artifacts
for f in system.img vendor.img ramdisk.img userdata.img kernel-ranchu-64 kernel-ranchu; do
  [ -f $OUT/$f ] && cp $OUT/$f .
done
getprop_emu=$(cat $OUT/build_fingerprint.txt 2>/dev/null || true)
echo "$getprop_emu" > build_fingerprint.txt
sha256sum *.img > SHA256SUMS
tar -cf aos-images.tar *.img build_fingerprint.txt SHA256SUMS
ls -lh aos-images.tar
'''
r = subprocess.run(["bash", "-lc", script], capture_output=True, text=True)
print(r.stdout[-2000:]); print(r.stderr[-800:])
```

---

## Hücre 8 — dosyayı dışarı çıkar (kritik: oturum bitmeden!)

```python
import subprocess
script = r'''
cd /work/artifacts
SIZE=$(stat -c%s aos-images.tar)
echo "size: $SIZE"
# 400 MB parçalara böl (yükleme sınırları için)
split -b 400M -d aos-images.tar part- || true
for f in part-* aos-images.tar; do
  [ -f "$f" ] || continue
  echo "== $f"
  curl -sS -F "file=@$f" -F "expires=72h" https://litterbox.catbox.moe/resources/internals/api.php || true
  echo
done
'''
r = subprocess.run(["bash", "-lc", script], capture_output=True, text=True)
print(r.stdout[-3000:])
```

Çıkan URL'leri lead'e yapıştır; yerelde indirip emülatöre gömeceğiz.

---

## Notlar / riskler
- 12 saat sınırı: build 6-9 saat sürer, sığar. Kopma olursa `out/` kalıcıysa `m` kaldığı yerden devam eder (ccache 20 GB açık).
- Oturum kapanınca `/work` gider → **Hücre 8'i build biter bitmez çalıştır.**
- Bu hücrelerde token/şifre yok; notebook herkese açık olabilir, olmasın diye hassas veri koymuyoruz.
- `aosp_x86_64` derlemesi `sdk_phone_x86_64` ile aynı emülatörde boot eder; yerelde `emulator -sysdir <dir>` ile açılır.
