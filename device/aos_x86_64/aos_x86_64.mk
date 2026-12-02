# AOS x86_64 (emülatör / ATD tabanlı) hedef yapılandırması
#
# Bu hedef, tam AOSP derlemesinin yapılabildiği bir makinede/CI'da
# `lunch aos_x86_64` ile seçilir. Yerel 8 GB makinede DERLENMEZ.
#
# Taban: AOSP sdk_phone_x86_64 / aosp_x86_64 (android-14 / LineageOS 21 uyumlu)

$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/sdk_phone_x86_64.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/languages_full.mk)

# AOS mağaza katmanı (F-Droid + Aurora Store) — APK'lar indirildiyse otomatik girer
$(call inherit-product-if-exists, vendor/aos/store/aos_store.mk)

PRODUCT_NAME := aos_x86_64
PRODUCT_DEVICE := aos_x86_64
PRODUCT_BRAND := AOS
PRODUCT_MODEL := AOS x86_64
PRODUCT_MANUFACTURER := AOS Project

PRODUCT_PACKAGES += \
    AosControlCenter \
    aosd \
    AosSettingsOverlay \
    AosSystemUIOverlay

# AOS varsayılan sistem özellikleri
PRODUCT_PRODUCT_PROPERTIES += \
    ro.aos.version=0.1.0 \
    ro.aos.codename=alpha \
    ro.aos.build.type=dev

# SELinux enforcing (SPEC §10)
BOARD_SEPOLICY_DIRS += device/aos_x86_64/sepolicy
