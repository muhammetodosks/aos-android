# GitHub Actions ile AOS derlemesi

## Neden artık gerçekçi?

Eskiden GitHub'ın ücretsiz runner'ı **14 GB boş disk** veriyordu; AOSP sığmıyordu. Bugün
`ubuntu-24.04` etiketi **Standard_D4ads_v7** makinesine düşüyor:

| Kaynak | Değer |
|---|---|
| vCPU | 4 |
| RAM | 16 GB |
| Disk (kök) | 145 GiB, ~88 GiB boş |
| İş süresi sınırı | **6 saat** |
| Ücret | **public repoda ücretsiz** (private'da 2000 dk/ay) |

Üstüne `easimon/maximize-build-space` önceden kurulu SDK/.NET/Haskell/CodeQL imajlarını silip
swap açıyor → **~110 GiB** kullanılabilir alan. Bizim ihtiyacımız:

| Kalem | Boyut |
|---|---|
| Kaynak (partial clone, `blob:limit=10M`, depth=1) | ~40 GB |
| `out/` (yalnız `systemimage`, `WITH_DEXPREOPT=0`) | ~50–60 GB |
| **Toplam** | **~100 GB** → sığar |

Süre: 4 vCPU SSD'de, dexpreopt kapalı, `--skip-soong-tests` ile **~2.5–4.5 saat**
(6 saat sınırının altında). Dexpreopt açık olursa hem süre hem disk artar (5+ saat) — varsayılan kapalı.

## Dosya

`ci/aos-full-build.yml` — tek iş:

1. `checkout` (yamalar ve `scripts/apply-a13-patches.sh` repodan gelir)
2. `easimon/maximize-build-space` (disk boşaltma + 8 GB swap)
3. JDK 11 (Temurin) + AOSP bağımlılıkları + `repo`
4. `repo init -b android-13.0.0_r83 --depth=1 --partial-clone --clone-filter=blob:limit=10M`
5. `repo sync -c -j4` — **bilinen eksik proje** `prebuilts/remoteexecution-client` (RBE aracı,
   yerel `systemimage` için gereksiz) hata verse de devam eder
6. `bash scripts/apply-a13-patches.sh --tree /mnt/aos13`
7. Doğrulama: `AOS_POWER_PROFILE` sayısı ≥ 4 **ve** `AosTile.java` var → yoksa iş kırılır
8. `WITH_DEXPREOPT=0 USE_CCACHE=0`, `lunch aosp_x86_64-userdebug`,
   `soong_ui.bash --make-mode --skip-soong-tests -j4 systemimage`
   (`timeout` ile 6 saatlik sınırdan önce durur, böylece log/artefakt kaybolmaz)
9. Artefakt: `system.img`, `ramdisk.img`, `kernel-ranchu*` → `aos-images-<run>`

## Nasıl çalıştırılır

```bash
# repo public olmalı (ücretsiz dakika için)
gh repo create <kullanıcı>/aos-android --public --source=/mnt/anka/AOS --push

# elle tetikle
gh workflow run "AOS full build (AOSP 13 x86_64)" \
  -f jobs=4 -f timeout_min=300 -f dexpreopt=0

gh run watch
gh run download <run-id> -n aos-images-<run-number> -D /mnt/anka/AOS/releases/ci
```

## Riskler / notlar

- **6 saat duvarı**: ilk denemede `timeout_min=300` güvenli. Soong grafiği her run'da sıfırdan
  üretilir (cache yok) — bu ~20-40 dk yer.
- **Disk**: `maximize-build-space` sonrası `df -h /mnt` çıktısı loglanır; 95 GiB altındaysa
  `remove-docker-images` ve `root-reserve-mb: 4096` ile biraz daha yer açılabilir.
- **`-j4`**: runner 4 vCPU; `-j8` yapmak RAM'i (16 GB) zorlar, javac OOM riski var.
- **Artefakt 2 GB sınırı yok**: `upload-artifact@v4` tek dosyada ~10 GB'a kadar çıkar; `system.img`
  ~1.2–1.8 GB, sorun değil.
- Başarılı run'dan çıkan `system.img` yerelde emülatöre `-system` ile verilip boot edilebilir
  (`docs/BUILD.md`, `scripts/run-emulator.sh`).
