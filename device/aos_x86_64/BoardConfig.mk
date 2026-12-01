# AOS x86_64 BoardConfig
#
# Emülatör (ranchu) hedefi. Gerçek cihaz için device tree'si ayrıca eklenir.

TARGET_ARCH := x86_64
TARGET_ARCH_VARIANT := x86_64
TARGET_CPU_ABI := x86_64
TARGET_CPU_ABI2 :=
TARGET_CPU_VARIANT := generic
TARGET_CPU_VARIANT_RUNTIME := generic
TARGET_2ND_ARCH := x86
TARGET_2ND_ARCH_VARIANT := x86_64
TARGET_2ND_CPU_ABI := x86
TARGET_2ND_CPU_VARIANT := generic

TARGET_BOARD_PLATFORM := ranchu
TARGET_BOOTLOADER_BOARD_NAME := ranchu
TARGET_NO_BOOTLOADER := true
TARGET_NO_KERNEL := false

TARGET_USES_MKE2FS := true
BOARD_USERDATAIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_SYSTEMIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := ext4
TARGET_COPY_OUT_VENDOR := vendor

# AOS: zram + swap desteği (SPEC §4.2)
BOARD_KERNEL_CMDLINE += zswap.enabled=0 zram.num_devices=1

# SELinux
BOARD_SEPOLICY_DIRS += device/aos_x86_64/sepolicy
BOARD_PLAT_PUBLIC_SEPOLICY_DIR += device/aos_x86_64/sepolicy/public
BOARD_PLAT_PRIVATE_SEPOLICY_DIR += device/aos_x86_64/sepolicy/private

# AOS imza anahtarları (CI'da üretilir; yerelde test anahtarı)
# PRODUCT_DEFAULT_DEV_CERTIFICATE := vendor/aos/security/releasekey
