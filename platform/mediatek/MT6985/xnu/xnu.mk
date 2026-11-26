# XNU-side drivers: kernel-mode I2C/PMIF, console and storage glue.
# MT6985 arm,armv8-timer: virtual PPI 11 => GIC INTID 27 in captured firmware.
PLATFORM_SOURCES += platform/mediatek/MT6985/xnu/xnu.c
XNU_PLATFORM_SOURCES += platform/mediatek/MT6985/xnu/xnu_storage.c \
    platform/mediatek/MT6985/xnu/kernel_i2c.c \
    platform/mediatek/MT6985/xnu/kernel_pmif.c \
    platform/mediatek/MT6985/xnu/xnu_console.c
XNU_SOURCE_MAP += platform/mediatek/MT6985/xnu/xnu_storage.c=libkern/yukino/platform_xnu_storage.c \
    platform/mediatek/MT6985/xnu/xnu_console.c=osfmk/arm64/yukino_display.c
BOOT_KERNEL_COMPRESSION := gzip
PLATFORM_VIRTUAL_TIMER_IRQ := 27
