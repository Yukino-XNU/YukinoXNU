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
# This model chains the stock Android kernel from the Miuix menu.
ANDROID_SUPPORT := true
BOOT_HEADER ?= inputs/xiaomi-corot/boot_b.header
VENDOR_BOOT ?= inputs/xiaomi-corot/vendor_boot_b.img
LIVE_FDT ?= inputs/xiaomi-corot/live.dtb
ANDROID_TRAILER ?= inputs/xiaomi-corot/android-payload.gz
# The zopfli-compressed XNU ramdisk keeps the image front under ~6 MiB, so the
# trailer starts at 8 MiB: a 2 MiB-aligned offset clear of every declared
# range. The stock vbmeta at 0x17dd000 is overwritten either way; the unlocked
# loader has never enforced its hash.
ANDROID_TRAILER_OFFSET ?= 8388608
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
# Extreme transport compression for the payload in the boot ramdisk slot:
# zopfli deflate (gzip -9 fallback), inflated by LK into a cached DRAM window.
XNU_PAYLOAD_COMPRESS ?= gzip
# Xiaomi display specification: 1220 x 2712, 446 pixels per inch.
DISPLAY_DPI := 446

XNU_NATIVE_SUPPORTED := 1
include application/power/power.mk
include application/wifi/wifi.mk
