# xiaomi-corot (MT6985): a thin shell that includes the per-domain modules.
SOC_VENDOR := mediatek
SOC := MT6985
DEVICE_ALIASES := corot
# Full default build: the Miuix menu, the display diagnostic and the captured
# stock inputs under inputs/xiaomi-corot/ (see .gitignore) produce the
# ready-to-flash v2 image with a plain ./build.sh xiaomi-corot.
# The diagnostic default must precede the platform include: the per-domain
# makefiles test DIAGNOSTIC while they are being included.
DIAGNOSTIC ?= ramoops-display
LK_MEMU_MIUIX ?= 1
PLATFORM_CONFIG := platform/$(SOC_VENDOR)/$(SOC)/platform.mk
include $(PLATFORM_CONFIG)
CONTROLLER_MODULES += ufs
# The inherited-UFS GPT partition reader is device infrastructure: the Android
# chainloader and the XNU payload path both read partitions through it, so it
# builds regardless of ANDROID_SUPPORT.
DEVICE_SOURCES += devices/mediatek/xiaomi-corot/android/android_storage.c
# This model chains the stock Android kernel from the Miuix menu.
ANDROID_SUPPORT := true
BOOT_HEADER ?= inputs/xiaomi-corot/boot_b.header
VENDOR_BOOT ?= inputs/xiaomi-corot/vendor_boot_b.img
LIVE_FDT ?= inputs/xiaomi-corot/live.dtb
ANDROID_TRAILER ?= inputs/xiaomi-corot/android-payload.gz
# The XNU payload is embedded inside the LK image itself (the .xnu_payload
# section): the stock loader gunzips the kernel slot in DRAM, so the YUKXNU01
# container travels together with LK in one kernel blob and needs no extra
# partition, no ramdisk slot and no runtime read. The kernel-slot gzip output
# stays around 5 MiB, well under the loader's ~15 MiB kernel cap.
# build/lk.mk derives the Android trailer offset from this (6 MiB with the
# bundle, the historical 2 MiB without).
XNU_BUNDLE := out/xiaomi-corot/xnu-ufs-root.bin
# Full partition image: the packed result is padded to the real boot
# partition size and carries its own AVB footer paired with the vbmeta
# blob, so every AVB number the loader reads comes from this image
# instead of the overwritten stock metadata.
BOOT_PARTITION_SIZE := 67108864
# Self-sign the AVB chain with the AOSP avbtool: the vbmeta at the
# captured offset carries a SHA256_RSA2048 signature and a hash
# descriptor covering this image's own boot data. The unlocked loader
# skips hash enforcement, but a structurally complete, signed vbmeta is
# the closest match to what the stock metadata that used to boot always
# provided. Test key - never trusted by any locked device.
AVB_KEY := build/keys/xiaomi-corot-avb.pem
DEVICE_DIAGNOSTICS := ramoops ramoops-watchdog ramoops-display
XNU_BOOTSTRAP_DIAGNOSTIC := ramoops-display
# Device boot policy; shared feature flags live in build/xnu.mk.
XNU_CPU_COUNT := 8
# Full boot_b partition readback in the corot capture, not a generic SoC limit.
BOOT_PARTITION_SIZE := 67108864

include devices/mediatek/xiaomi-corot/display/display.mk
include devices/mediatek/xiaomi-corot/input/input.mk
include devices/mediatek/xiaomi-corot/memory/memory.mk
include devices/mediatek/xiaomi-corot/power/power.mk
include devices/mediatek/xiaomi-corot/wifi/wifi.mk
include devices/mediatek/xiaomi-corot/xnu/xnu.mk

# Device drivers contributed by this model's XNU build.
include platform/common/goodix/berlin/berlin.mk
include platform/common/bq28z610/bq28z610.mk

# Explicit destructive HFS-root test profile only; normal/probe builds ignore it.
XNU_UFS_ROOT_PARTITION := userdata
# Xiaomi display specification: 1220 x 2712, 446 pixels per inch.
DISPLAY_DPI := 446

XNU_NATIVE_SUPPORTED := 1
include application/power/power.mk
include application/wifi/wifi.mk
