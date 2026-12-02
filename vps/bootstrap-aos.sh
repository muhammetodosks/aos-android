#!/usr/bin/env bash
#
# AOS — tek komutla VPS'te Android 13 (AOSP r83) + AOS yamaları derleme
#
# Kullanım (VPS'te root olarak):
#   curl -fsSL <bu-dosyanin-url'si> -o aos-bootstrap.sh && bash aos-bootstrap.sh
# veya dosyayı kopyalayıp:
#   bash aos-bootstrap.sh
#
# Gereksinim: Ubuntu 22.04/24.04 veya Debian 12+ , >=8 çekirdek, >=16 GB RAM
#             (8 GB'da -j2 ile denenebilir), >=200 GB boş disk.
#
# Ne yapar:
#   1) ön kontrol (cpu/ram/disk)
#   2) derleme bağımlılıkları + repo
#   3) AOSP android-13.0.0_r83 kaynağını indirir (partial clone)
#   4) AOS yamalarını indirir (sha256 doğrulamalı) ve uygular
#   5) systemimage derler (ccache ile)
#   6) imajları paketler, sha256 üretir, halka açık bir host'a yükler ve linki yazar
#
set -euo pipefail

PATCH_URL="${PATCH_URL:-https://x0.at/fJkP.tgz}"
PATCH_SHA256="${PATCH_SHA256:-6446f349f192497427b3a25e8ea8cce6b3959406b5ad7901dc658a2cda0c1e27}"
AOSP_TAG="${AOSP_TAG:-android-13.0.0_r83}"
SRC_ROOT="${SRC_ROOT:-/work/aos13}"
JOBS="${JOBS:-$(nproc)}"
LOG_DIR="/work/logs"

say() { printf '\n\033[1;32m==> %s\033[0m\n' "$*"; }
die() { printf '\n\033[1;31mHATA: %s\033[0m\n' "$*" >&2; exit 1; }

say "0) Ön kontrol"
[ "$(id -u)" -eq 0 ] || die "root olarak çalıştır (sudo -i)"
CORES="$(nproc)"
RAM_GB="$(awk '/MemTotal/{printf "%d", $2/1024/1024}' /proc/meminfo)"
DISK_GB="$(df -BG --output=avail / | tail -1 | tr -dc '0-9')"
echo "    çekirdek: $CORES   RAM: ${RAM_GB}G   boş disk(/): ${DISK_GB}G"
[ "$DISK_GB" -ge 200 ] || die "en az 200 GB boş disk gerekli (şu an ${DISK_GB}G). Disk büyüt veya başka VPS."
if [ "$RAM_GB" -lt 16 ]; then
  echo "    UYARI: RAM ${RAM_GB}G < 16G. Derleme -j$JOBS ile OOM olabilir; 4G swap ekleniyor."
  if [ ! -f /swap-aos ]; then
    fallocate -l 8G /swap-aos || dd if=/dev/zero of=/swap-aos bs=1M count=8192 status=none
    chmod 600 /swap-aos; mkswap -q /swap-aos >/dev/null; swapon /swap-aos
  fi
fi

say "1) Bağımlılıklar"
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq git curl unzip zip bc bison flex libssl-dev libncurses-dev \
  rsync ccache lz4 python3 g++ make file openjdk-11-jdk-headless cpio \
  libelf-dev libxml2-utils xsltproc zlib1g-dev >/dev/null

mkdir -p /work/bin "$LOG_DIR"
if [ ! -x /work/bin/repo ]; then
  curl -fsSL https://storage.googleapis.com/git-repo-downloads/repo -o /work/bin/repo
  chmod +x /work/bin/repo
fi
export PATH="/work/bin:$PATH"
git config --global user.name  "AOS Builder"
git config --global user.email "build@aos.local"
git config --global http.postBuffer 500M

say "2) AOSP $AOSP_TAG kaynağı (partial clone, ~40-100 GB)"
mkdir -p "$SRC_ROOT"
cd "$SRC_ROOT"
if [ ! -d .repo ]; then
  repo init -u https://android.googlesource.com/platform/manifest -b "$AOSP_TAG" \
    --depth=1 --partial-clone --clone-filter=blob:limit=10M --no-clone-bundle
fi
repo sync -c -j8 --no-clone-bundle --no-tags --optimized-fetch
echo "    kaynak hazır: $(du -sh "$SRC_ROOT" | cut -f1)"

say "3) AOS yamaları (sha256 kapılı)"
cd /work
curl -fsSL "$PATCH_URL" -o aos13-patches.tgz
GOT="$(sha256sum aos13-patches.tgz | cut -d' ' -f1)"
[ "$GOT" = "$PATCH_SHA256" ] || die "yama tarball sha256 uyuşmuyor: $GOT"
tar -xzf aos13-patches.tgz
test -x /work/aos-patches/scripts/apply-a13-patches.sh || die "tarball içinde apply script yok"

say "4) Yamaları uygula"
bash /work/aos-patches/scripts/apply-a13-patches.sh --tree "$SRC_ROOT" --dry-run
bash /work/aos-patches/scripts/apply-a13-patches.sh --tree "$SRC_ROOT"

say "   kanıt: AOS_POWER_PROFILE sayısı"
grep -c AOS_POWER_PROFILE "$SRC_ROOT/frameworks/base/core/java/android/provider/Settings.java" || die "yama uygulanmamış görünüyor"

say "5) Derleme (lunch aosp_x86_64-userdebug, -j$JOBS)"
export USE_CCACHE=1 CCACHE_DIR=/work/ccache CCACHE_MAXSIZE=60G LC_ALL=C
ccache -M 60G >/dev/null || true
cd "$SRC_ROOT"
set +u
source build/envsetup.sh
lunch aosp_x86_64-userdebug
set -u
nice -n 10 build/soong/soong_ui.bash --make-mode -j"$JOBS" systemimage 2>&1 | tee "$LOG_DIR/build.log"
BUILD_RC=${PIPESTATUS[0]}
[ "$BUILD_RC" -eq 0 ] || die "derleme başarısız (rc=$BUILD_RC). Log: $LOG_DIR/build.log"

OUT="$SRC_ROOT/out/target/product/generic_x86_64"
say "6) İmajlar"
ls -l "$OUT"/*.img || die "imaj bulunamadı"

say "7) Paketle + yükle"
cd "$OUT"
sha256sum *.img > SHA256SUMS
tar -cf /work/aos-images.tar *.img SHA256SUMS
ls -lh /work/aos-images.tar
URL="$(curl -fsS -F "file=@/work/aos-images.tar" https://x0.at || true)"
if [ -n "$URL" ]; then
  echo "İMİJ PAKETİ: $URL"
else
  echo "Yükleme başarısız — dosya VPS'te: /work/aos-images.tar (scp ile al)"
fi
echo "SHA256SUMS:"; cat SHA256SUMS
say "BİTTİ — imajlar VPS'te: $OUT"
