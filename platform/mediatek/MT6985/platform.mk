PLATFORM_SOURCES := platform/mediatek/MT6985/early.c platform/mediatek/MT6985/bootinfo.c
PLATFORM_INCLUDES := platform/mediatek/MT6985/include
PLATFORM_SOURCES += platform/mediatek/MT6985/watchdog.c
ifeq ($(DIAGNOSTIC),ramoops-display)
PLATFORM_SOURCES += platform/mediatek/MT6985/display.c platform/mediatek/MT6985/display_resources.c
endif
BOOT_KERNEL_COMPRESSION := gzip
PLATFORM_SOURCES += platform/mediatek/MT6985/xnu.c
PLATFORM_SOURCES += platform/mediatek/MT6985/keys.c
# MT6985 arm,armv8-timer: virtual PPI 11 => GIC INTID 27 in captured firmware.
PLATFORM_VIRTUAL_TIMER_IRQ := 27
PLATFORM_SOURCES += platform/mediatek/MT6985/entropy.c
PLATFORM_FLAGS += -DLK_PLATFORM_SECURE_RNG
PLATFORM_SOURCES += platform/mediatek/MT6985/ufs.c platform/mediatek/MT6985/ufs_resources.c
