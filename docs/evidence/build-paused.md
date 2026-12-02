# AOS yerel derleme — duraklatıldı (2026-12-02 20:43)

Kullanıcı kararı: "bu projeyi durduruyorum".

## Durdurulanlar

| Ne | Durum |
|----|-------|
| `out/soong_ui --make-mode -j3 systemimage` | öldürüldü (makine yeniden başlamasıyla zaten ölmüştü) |
| `soong_build`, `ninja` | öldürüldü |
| `watch.sh` bekçi ajanı | öldürüldü |
| otomasyon `aos local watcher guard` | silindi (aktif otomasyon: 0) |
| 32G `/mnt/anka/swap-aos` | swapoff + silindi, disk geri kazanıldı |

Doğrulama:
```
ps -eo args | grep -E 'soong|ninja|watch.sh|build.sh|repo/main' | wc -l   → 0
swapon --show                                                            → yalnız /swap.img 4G
df -h /mnt/anka                                                          → 293G dolu / 577G boş
```

## Korunanlar (silinmedi)

- `/mnt/anka/aos13-build` — AOSP 13 kaynak ağacı (android-13.0.0_r83), yamalar **uygulanmış** durumda
  (`grep -c AOS_POWER_PROFILE frameworks/base/core/java/android/provider/Settings.java` = 12).
  1145 projeden yalnız `prebuilts/remoteexecution-client` eksik (RBE aracı, derleme için gerekmiyor)
  ve `SYNC_OK` işaretçisi mevcut.
- `/mnt/anka/AOS` — tüm kaynak, yamalar, APK, doküman ve kanıtlar (git).
- Derlenmiş `aosd` ve `AOS-Control-Center-0.2.0-debug.apk`.

## Neden durdu (özet)

Makine 8 GB RAM / 4 thread / 5400 rpm HDD. Soong grafiği her seferinde 30-60 dk sürüyor,
tam `systemimage` derlemesi bu donanımda 15-30 saat. Bulut alternatifleri denendi ve kapandı:

- **Molab (marimo)** — gVisor sanal kernel; ART `dex2oat` `ARCH_SET_GS` yok → CHECK failed/SIGSEGV.
- **Modal** — gerçek KVM VM (iyiydi) ama bedava kota reklamdaki $30 değil ~$1; "exceeded its spend limit".
- Diğer bedava bulutlar 200 GB disk + gerçek kernel şartını karşılamıyor (Colab/Kaggle/Codespaces/Actions/Cloud Shell/HF Spaces).

## Devam etmek için (tek komut)

Gerçek kernel + en az 8 çekirdek/16 GB RAM/200 GB disk olan herhangi bir sunucuda:

```bash
curl -fsSL https://x0.at/fJkP.tgz -o /tmp/p.tgz
sha256sum /tmp/p.tgz   # 6446f349f192497427b3a25e8ea8cce6b3959406b5ad7901dc658a2cda0c1e27
scp vps/bootstrap-aos.sh root@SUNUCU:/root/ && ssh root@SUNUCU 'bash /root/bootstrap-aos.sh'
```

Bu makinede devam edilecekse:

```bash
cd /mnt/anka/aos13-build
sudo fallocate -l 32G swap-aos && sudo chmod 600 swap-aos && sudo swapon swap-aos
./build.sh                      # -j3, ccache /mnt/anka/ccache, log build.log
```

## Dürüst durum

- Kaynak + yamalar: **hazır ve gerçek kaynağa uygulanmış**.
- `aosd`: **derlendi**, 144 test geçti. Control Center APK: **derlendi**, emülatörde çalıştı.
- Framework/SystemUI yamaları: **henüz derlenmedi** (derleme soong grafiği aşamasında durdu).
- İmaj: **yok**. Bu yüzden "AOS ROM derlendi" iddiası yapılmıyor.
