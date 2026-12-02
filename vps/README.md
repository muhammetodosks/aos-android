# AOS — VPS'te tek komutla derleme

Molab (gVisor) dex2oat çalıştıramadığı için derleme gerçek kernel'li bir makinede
yapılmalı. Aşağıdaki script her şeyi baştan sona kendi yapar: kaynak indirme →
yama uygulama → `systemimage` derleme → imajları paketleyip link verme.

## Gereksinim (VPS)

| Kaynak | Minimum | Rahat |
|---|---|---|
| Çekirdek | 8 | 16–32 |
| RAM | 8 GB (script 8G swap ekler) | 16–32 GB |
| Disk | 200 GB | 300 GB |
| OS | Ubuntu 22.04/24.04, Debian 12+ | aynı |
| Kernel | **gerçek kernel** (KVM/VPS/VM) | aynı |

Süre: 16 çekirdekte ~1.5–2.5 saat (repo sync ~40 dk + derleme ~1–1.5 saat).

## Kurulum — tek komut

VPS'e gir (root), sonra:

```bash
apt-get update -qq && apt-get install -y -qq curl
curl -fsSL https://x0.at/fJkP.tgz -o /tmp/p.tgz   # yama paketi (sha256 kapılı)
sha256sum /tmp/p.tgz                               # 6446f349...c1e27 olmalı
```

Script'i VPS'e kopyala (bu repodaki `vps/bootstrap-aos.sh`) ve çalıştır:

```bash
scp vps/bootstrap-aos.sh root@VPS_IP:/root/
ssh root@VPS_IP 'bash /root/bootstrap-aos.sh 2>&1 | tee /root/aos-build.log'
```

Script bittiğinde en sonda şunu yazar:

```
İMİJ PAKETİ: https://x0.at/xxxx.tar
SHA256SUMS:
  <hash>  system.img
  ...
```

O link bana verilir; imajı indirip emülatörde açıp ekran görüntüsüyle kanıtlarım.

## Ne yapıyor (özet)

1. Ön kontrol: root, çekirdek/RAM/disk (200 GB altındaysa durur)
2. `apt-get` bağımlılıkları + `repo`
3. `repo init/sync` → `android-13.0.0_r83`, partial clone (`blob:limit=10M`)
4. Yama tarball'ını indirir, **sha256 doğrular**, `apply-a13-patches.sh --dry-run` + gerçek uygulama
5. Kanıt: `grep -c AOS_POWER_PROFILE .../Settings.java` (0 ise durur)
6. `lunch aosp_x86_64-userdebug` + `m -j$(nproc) systemimage` (ccache 60G)
7. `system.img` vb. → `SHA256SUMS` → `aos-images.tar` → `x0.at`'ye yükle, linki yazdır

Script idempotent: tekrar çalıştırırsan sync devam eder, yamalar "already applied"
der, derleme kaldığı yerden sürer (ccache + out korunur).

## VPS seçenekleri (gerçek kernel şart)

| Sağlayıcı | Plan | Disk | Not |
|---|---|---|---|
| Google Cloud | $300 ücretsiz deneme, `e2-standard-8` + 200 GB | 200 GB | en pratik; 8 vCPU/32 GB, ~1.5 saat |
| Azure | $200 ücretsiz kredi, `Standard_D8s_v5` | 200 GB | benzer |
| Oracle Cloud | Always Free A1 (4 OCPU/24 GB) + 200 GB blok | 200 GB | **ARM** — x86_64 imaj derlemesi desteklenmez, `aosp_arm64` derlenebilir |
| Hetzner | CX51 (8 vCPU/32 GB/240 GB) | 240 GB | ücretli ama en ucuzu (~€15/ay) |
| Contabo | VPS S | 200 GB | ücretli |

Önerilen: **Google Cloud $300 deneme** (yeni hesap, kart doğrulaması ister) veya
**Hetzner CX51** (kart, saatlik ücret, iş bitince sil).

## Notlar

- Derleme sırasında `FAILED:` görürsen log'u bana ver; kök nedeni bulup yamayı düzeltirim.
- Molab'da 20 çekirdek/160 GB vardı ama gVisor olduğu için `dex2oat` çalışmıyor
  (ART `Thread::InitCpu` → `ARCH_SET_GS` yok). Detay: `docs/evidence/molab-gvisor.md`.
- Yama paketi içeriği: `patches/framework-a13`, `patches/systemui-a13`,
  `scripts/apply-a13-patches.sh` (7 yama, gerçek r83 ağacında temiz uygulanıyor).
