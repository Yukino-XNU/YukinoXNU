SOC_VENDOR := mediatek
SOC := MT6985
# Device-only source files and dependencies belong here as they are implemented.
APPLICATION_MODULES := runtime fdt memory pstore log cpu font simplefb
DEVICE_SOURCES := devices/mediatek/xiaomi-corot/memory_map.c devices/mediatek/xiaomi-corot/framebuffer.c
