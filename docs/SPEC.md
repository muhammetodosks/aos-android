# AOS — MASTER DEVELOPMENT SPECIFICATION

**Proje:** AOS — Android tabanlı işletim sistemi dağıtımı
**Model:** Mevcut Android altyapısının kaynak kodunu değiştirme ve genişletme
**Yaklaşım:** Kernel → Native → Framework → SystemUI → Uygulama katmanlı
**Temel hedef:** Maksimum kullanıcı özgürlüğü, sistem kontrolü ve özelleştirme

---

## 1. Amaç
AOS yalnızca görünüm değiştirmez; işletim sisteminin gerçek kaynak kodu
değiştirilir. Kapsam: Linux kernel, native system, Android framework, system
services, SystemUI, sistem uygulamaları, donanım/bellek/güç/uygulama/izin
yönetimi, sistem yapılandırması.
İlke: **Kullanıcı, cihazın ve OS'un nasıl çalıştığı üzerinde mümkün olduğunca
fazla kontrole sahip olmalıdır.**

## 2. Altyapı ve kaynak
- Altyapı (AOSP veya uyumlu dağıtım) önce belirlenir, rastgele kod indirilmez.
- Resmî depolar, uygun sürüm/dal, bağımlılıklar, device tree, kernel, vendor
  bileşenleri belirlenir.
- Eksik/uyumsuz kaynak → geliştirmeden önce raporlanır.
- Yeni bağımsız OS altyapısı kurulmaz; değişiklikler doğrudan mevcut koda.
- Çalışan temel bileşenler gereksiz yeniden yazılmaz.

## 3. Depolama / geliştirme ortamı
Tüm çalışma 1 TB diskte: kaynak, kernel, device tree, vendor, araçlar,
bağımlılıklar, build cache, değiştirilmiş kaynak, derlenmiş çıktılar, test/hata
kayıtları, önceki kararlı sürümler.
Disk yönetimi: boş alan izlenir, cache boyutu ölçülür, kaynak yedeklenir,
geçici dosyalar temizlenebilir, aktif kaynak korunur, **başarılı derleme
doğrulanmadan eski kaynak silinmez**. 1 TB'ın tek başına yeterli olduğu
varsayılmaz.

## 4. Linux kernel (öncelik: çok yüksek)
Diller: C, Assembly, desteklenen yerlerde Rust.
- 4.1 CPU: frekans, governor, scheduler, istatistik, performans profilleri, güç.
- 4.2 Bellek: RAM istatistikleri, bellek baskısı, zRAM, swap, davranış analizi,
  süreç bellek izleme.
- 4.3 Güç: profiller, uyku, tüketim izleme, donanım destekli güç, termal sınır.
- 4.4 Donanım: sürücü bilgisi, sensör, depolama, yetenek tespiti, durum izleme.
- 4.5 Yapılandırma özgürlüğü: desteklenen kernel ayarları için gelişmiş
  seçenekler. Desteklenmeyen özellik zorla açılmaz.

## 5. Native system (öncelik: yüksek)
C/C++, uygun yerde Rust.
- 5.1 Servisler: donanım bilgisi, izleme, yapılandırma, performans istatistikleri.
- 5.2 Binder: servis izleme, kullanılabilirlik, IPC performansı, hata kaydı.
- 5.3 AOS daemon: yapılandırma uygular, izinli bilgi toplar, diğer bileşenlerle
  konuşur. Yetkiler sınırlı ve açıkça tanımlı.

## 6. Android framework (öncelik: çok yüksek)
Java/Kotlin/C++. ActivityManager, WindowManager, PowerManager, PackageManager,
PermissionManager, arka plan süreç yönetimi. Temel servisler gereksiz
değiştirilmez, mimari genişletilir.

## 7. SystemUI (öncelik: çok yüksek)
Kendi sistem arayüzü; tema değil, gerçek kod.
- 7.1 Durum çubuğu: pil, saat, ağ, sistem bilgisi.
- 7.2 Bildirim merkezi: yeniden tasarım, gruplama, gelişmiş kontroller.
- 7.3 Hızlı ayarlar: özel kutucuklar, kullanıcı yerleşimi, AOS kontrolleri.
- 7.4 Kilit ekranı: saat, bildirim, kısayol, görsel özelleştirme.
- 7.5 Navigasyon: çubuk, hareket, özelleştirme.

## 8. Sistem/donanım kontrol merkezi
CPU, RAM, depolama, güç, termal, donanım, servisler, uygulamalar, izinler, ağ,
gelişmiş ayarlar. Kullanıcı değiştirir ve sonucu görür.

## 9. Uygulama özgürlüğü
Ayrıntılı izinler, davranış bilgisi, arka plan görünürlüğü, bildirim yönetimi,
kaynak kullanımı, varsayılan uygulama, veri/depolama bilgisi.
**Sandbox korunur.**

## 10. Gizlilik ve güvenlik
SELinux enforcing varsayılan, uygulama izolasyonu, izin denetimi, bileşen
yetkilendirme, güvenli güncelleme, uygun yerde doğrulanabilir imajlar.
Güvenlik mekanizmaları topluca kapatılmaz; etkileyen ayarlar açıkça açıklanır.

## 11. Performans
CPU, RAM, depolama, güç, termal, arka plan, açılış süresi, akıcılık birlikte
ölçülür; optimizasyonlar ölçülüp raporlanır.

## 12. Geliştirme ajanı
Sadece öneri değil, gerçek geliştirme: kaynak inceleme, dosya değiştirme/yeni
dosya, Java/Kotlin, C/C++, Rust, kernel, framework, SystemUI, native, Android.bp,
derleme yapılandırması, test, derleme, hata düzeltme.
Kurallar: (1) önce incele, (2) mimariyi anlamadan değiştirme, (3) gereksiz dosya
değiştirme, (4) kullanıcı değişikliklerini koru, (5) Git ile takip, (6) büyük
işlem öncesi geri dönüş noktası, (7) test edilmemişi çalışıyor deme,
(8) başarısız derlemeyi gizleme.

## 13. Derleme sistemi
Resmî araçlar: Soong, Ninja, Android.bp, gerekirse Android.mk.
Aşamalar: kaynak kontrolü → bağımlılık → ortam → SystemUI → Framework →
native → kernel → boot image → system image → diğer imajlar → ROM paketi.
**SystemUI.apk oluşması tam OS derlemesi demek değildir.**

## 14. Testler
Kernel (açılış, CPU, bellek, termal, donanım), framework (servisler, uyumluluk,
izin, süreç), SystemUI (bildirim, hızlı ayar, durum çubuğu, kilit, navigasyon),
tam sistem (açılış, reboot, Wi-Fi, BT, kamera, ses, ekran, mobil ağ, kurulum,
çalıştırma, pil). Hedef cihaz veya emülatörde.

## 15. Teslimat
A) Değiştirilmiş kaynak (kaynak dosyalar, yeni bileşenler, kernel, framework,
native, SystemUI, derleme yapılandırması) — düzenli, incelenebilir.
B) Derlenmiş OS (boot/system/vendor/recovery imajı, ROM paketi) — gerçek yollar
ve derleme sonuçları raporlanır.

## 16. Eski dosya temizliği
Yeni derleme başarılı olmadan eski kaynak silinmez. Sıra: doğrula → derle →
test → yedek → gereksizi belirle → temizle. Kaynağın tek kopyası silinmez.

## 17. Aşamalar
1 Altyapı · 2 SystemUI · 3 Framework · 4 Native · 5 Kernel · 6 Entegrasyon ·
7 Alpha · 8 Stabil

## 18. Son talimat
Yeni OS deposu oluşturma. Altyapıyı belirle, resmî kaynağı indir, 1 TB diskte
çalış, kaynağı doğrudan incele/değiştir, sadece uygulama geliştirme; kernel,
native, framework, system services, SystemUI katmanlarında gerçek geliştirme
yap. Yeni özellikleri mevcut mimariye entegre et, gerektiğinde yeni bileşen
oluştur, uygulama uyumluluğu ve güvenliği koru, her önemli değişiklikten sonra
test et. Sonunda hem kaynağı hem derlenmiş OS'u teslim et.
**Başarılı derleme olmadan proje tamamlandı sayılmaz.**
