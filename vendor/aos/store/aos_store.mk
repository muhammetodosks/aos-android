# AOS mağaza katmanı — F-Droid + Aurora Store
# Kullanım: $(call inherit-product-if-exists, vendor/aos/store/aos_store.mk)

PRODUCT_PACKAGES += \
    F-Droid \
    AuroraStore

# microG (opsiyonel): Play Services isteyen uygulamalar için.
# APK'lar prebuilt/ altına konduğunda aç:
# PRODUCT_PACKAGES += GmsCore GsfProxy FakeStore

PRODUCT_PRODUCT_PROPERTIES += \
    ro.aos.store.model=fdroid+aurora
