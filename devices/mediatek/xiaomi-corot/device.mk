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
ANDROID_SUPPORT := false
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
# Full partition image built on the factory boot_b base: the stock AVB
# vbmeta and footer are preserved byte-for-byte (the loader verifies the
# vbmeta against the OEM key and rejects any re-signed blob). Our boot
# front overlays [0, front) and the Android trailer rides past the vbmeta
# in the partition's spare space, where LK reads it back over UFS.
BOOT_PARTITION_SIZE := 67108864
BOOT_BASE ?= inputs/xiaomi-corot/boot_b.base.img
DEVICE_DIAGNOSTICS := ramoops ramoops-watchdog ramoops-display
XNU_BOOTSTRAP_DIAGNOSTIC := ramoops-display
# The menu's XNU entry is only usable with the native bring-up profile, so make
# the default diagnostic build enable it. Other diagnostic variants fall back to
# 0 because LK_XNU_BOOTSTRAP requires DIAGNOSTIC == XNU_BOOTSTRAP_DIAGNOSTIC.
LK_XNU_BOOTSTRAP ?= $(if $(filter $(XNU_BOOTSTRAP_DIAGNOSTIC),$(DIAGNOSTIC)),1,0)
# Device boot policy; shared feature flags live in build/xnu.mk.
XNU_CPU_COUNT := 8
# The iOS userland is a development desktop: the ADT must publish the
# development serial/MAC/production status, otherwise MobileGestalt waits on
# absent Apple radios and boot stalls at the white logo.
XNU_DESKTOP ?= 1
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
