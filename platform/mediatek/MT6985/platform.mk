PLATFORM_SOURCES := platform/mediatek/MT6985/early.c platform/mediatek/MT6985/bootinfo.c
PLATFORM_INCLUDES := platform/mediatek/MT6985/include
PLATFORM_SOURCES += platform/mediatek/MT6985/watchdog.c
ifeq ($(DIAGNOSTIC),ramoops-display)
PLATFORM_SOURCES += platform/mediatek/MT6985/display.c
endif
BOOT_KERNEL_COMPRESSION := gzip
PLATFORM_SOURCES += platform/mediatek/MT6985/xnu.c
