# Kanıt — Framework yamaları gerçek AOSP kaynağına uygulanıyor

Tarih: 2026-12-01 20:35
Yöntem: Resmî AOSP `android-14.0.0_r1` kaynakları android.googlesource.com'dan
indirildi, yamalar temiz bir ağaçta `git apply --check` ile denendi (bağımsız
doğrulama, yama yazarının raporundan ayrı).

```
$ curl .../android-14.0.0_r1/services/core/java/.../PowerManagerService.java?format=TEXT | base64 -d > PMS.java
$ curl .../android-14.0.0_r1/core/java/android/provider/Settings.java?format=TEXT | base64 -d > Settings.java
$ curl .../android-14.0.0_r1/services/core/java/.../ActivityManagerService.java?format=TEXT | base64 -d > AMS.java
$ wc -l PMS.java Settings.java AMS.java
   7087 PMS.java
  20028 Settings.java
  20146 AMS.java
  47261 toplam

$ git apply --check 0001-power-manager-aos-power-profiles.patch && echo "0001 APPLIES CLEAN"
0001 APPLIES CLEAN
$ git apply --check 0002-settings-aos-keys.patch && echo "0002 APPLIES CLEAN"
0002 APPLIES CLEAN
$ git apply --check 0003-am-dumpsys-aos.patch && echo "0003 APPLIES CLEAN"
0003 APPLIES CLEAN
$ git apply 0001 0002 0003 && echo "CUMULATIVE APPLIED OK"
CUMULATIVE APPLIED OK
```

## Sonuç
Üç framework yaması da **gerçek AOSP 14 kaynağına temiz uygulanıyor**; bağlam
satırları uydurma değil. Bu, derleme değildir — derleme CI'da yapılacak.
