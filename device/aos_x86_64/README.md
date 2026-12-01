# device/aos_x86_64 — AOS hedef yapılandırması

Emülatör (ranchu / ATD) hedefi. `lunch aos_x86_64` ile seçilir; **yalnızca
16 GB+ RAM'li CI/sunucuda** derlenir.

| Dosya | Amaç |
|---|---|
| `aos_x86_64.mk` | Product makefile: taban (sdk_phone_x86_64), AOS paketleri, özellikler |
| `BoardConfig.mk` | Mimari, imaj tipleri, kernel cmdline (zram), sepolicy dizinleri |
| `system.prop` | `ro.aos.*` cihaz özellikleri |
| `sepolicy/` | `aosd` domain'i ve AOS sysfs düğümleri (native-kernel-eng ile ortak) |

## Gerçek cihaz desteği
Gerçek bir telefona kurulum için ilgili cihazın device tree'si
(`device/<vendor>/<codename>`) ve vendor blob'ları gerekir. Bu depo şu an
emülatör hedefini tanımlar; cihaz eklemek `docs/DEVICE.md`'de anlatılır.

## Derleme (CI)
```bash
source build/envsetup.sh
lunch aos_x86_64
m -j8
```
