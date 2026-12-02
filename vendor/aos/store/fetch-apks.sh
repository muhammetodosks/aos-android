#!/usr/bin/env bash
# AOS — mağaza APK'larını indirir (F-Droid + Aurora Store).
# Kullanım: bash vendor/aos/store/fetch-apks.sh [--force]
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="$HERE/prebuilt"
FDROID_URL="${FDROID_URL:-https://f-droid.org/F-Droid.apk}"
# Aurora Store, F-Droid deposunda da yayınlanıyor (GitHub release asset adı değişebiliyor).
# Daha yeni bir sürüm için: https://auroraoss.com/downloads (AURORA_URL=... ile geçersiz kıl)
AURORA_URL="${AURORA_URL:-https://f-droid.org/repo/com.aurora.store_66.apk}"
FORCE="${1:-}"

mkdir -p "$OUT"

fetch() {
    local url="$1" dest="$2"
    if [[ -f "$dest" && "$FORCE" != "--force" ]]; then
        echo "VAR: ${dest##*/} ($(stat -c%s "$dest") bayt) — atlandı (--force ile yenile)"
        return 0
    fi
    echo "INDIRILIYOR: $url"
    if ! curl -fSL --retry 3 --connect-timeout 20 -o "$dest.tmp" "$url"; then
        echo "HATA: indirilemedi: $url" >&2
        rm -f "$dest.tmp"
        return 1
    fi
    mv "$dest.tmp" "$dest"
    echo "TAMAM: ${dest##*/} ($(stat -c%s "$dest") bayt) sha256=$(sha256sum "$dest" | cut -d' ' -f1)"
}

rc=0
fetch "$FDROID_URL" "$OUT/F-Droid.apk" || rc=1
fetch "$AURORA_URL" "$OUT/AuroraStore.apk" || rc=1

if [[ $rc -ne 0 ]]; then
    echo
    echo "Bir APK indirilemedi. Elle de koyabilirsin:" >&2
    echo "  $OUT/F-Droid.apk      <- https://f-droid.org/F-Droid.apk" >&2
    echo "  $OUT/AuroraStore.apk  <- https://github.com/whyorean/AuroraStore/releases" >&2
    exit 1
fi

echo
echo "Hazır. Ürün yapılandırmasına şunu ekle:"
echo "  \$(call inherit-product-if-exists, vendor/aos/store/aos_store.mk)"
