PLATFORM_SOURCES := platform/mediatek/MT6985/early.c platform/mediatek/MT6985/bootinfo.c
PLATFORM_INCLUDES := platform/mediatek/MT6985/include
PLATFORM_SOURCES += platform/mediatek/MT6985/watchdog.c
ifeq ($(DIAGNOSTIC),ramoops-display)
PLATFORM_SOURCES += platform/mediatek/MT6985/display.c
endif
BOOT_KERNEL_COMPRESSION := gzip
PLATFORM_SOURCES += platform/mediatek/MT6985/xnu.c
PLATFORM_SOURCES += platform/mediatek/MT6985/keys.c
# MT6985 arm,armv8-timer: virtual PPI 11 => GIC INTID 27 in captured firmware.
PLATFORM_VIRTUAL_TIMER_IRQ := 27
ifeq ($(LK_RNG_TEST),1)
PLATFORM_SOURCES += platform/mediatek/MT6985/entropy.c
endif
