SOC_VENDOR := mediatek
SOC := MT6985
# Full boot_b partition readback in the corot capture, not a generic SoC limit.
BOOT_PARTITION_SIZE := 67108864
# Device-only source files and dependencies belong here as they are implemented.
APPLICATION_MODULES := runtime fdt memory entropy pstore log cpu font simplefb memu spmi xnu
DEVICE_SOURCES := devices/mediatek/xiaomi-corot/memory_map.c devices/mediatek/xiaomi-corot/framebuffer.c devices/mediatek/xiaomi-corot/input.c
DEVICE_SOURCES += devices/mediatek/xiaomi-corot/touch.c
DEVICE_SOURCES += devices/mediatek/xiaomi-corot/power.c
DEVICE_SOURCES += devices/mediatek/xiaomi-corot/wifi.c

# Explicit destructive HFS-root test profile only; normal/probe builds ignore it.
XNU_UFS_ROOT_PARTITION := userdata
# Xiaomi display specification: 1220 x 2712, 446 pixels per inch.
DISPLAY_DPI := 446
