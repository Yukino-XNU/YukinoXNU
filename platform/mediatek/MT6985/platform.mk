PLATFORM_SOURCES := platform/mediatek/MT6985/boot/early.c platform/mediatek/MT6985/boot/bootinfo.c
PLATFORM_INCLUDES := platform/mediatek/MT6985/include
PLATFORM_SOURCES += platform/mediatek/MT6985/power/watchdog.c
ifeq ($(DIAGNOSTIC),ramoops-display)
PLATFORM_SOURCES += platform/mediatek/MT6985/display/display.c platform/mediatek/MT6985/display/display_resources.c
endif
BOOT_KERNEL_COMPRESSION := gzip
PLATFORM_SOURCES += platform/mediatek/MT6985/xnu/xnu.c
PLATFORM_SOURCES += platform/mediatek/MT6985/input/keys.c
# MT6985 arm,armv8-timer: virtual PPI 11 => GIC INTID 27 in captured firmware.
PLATFORM_VIRTUAL_TIMER_IRQ := 27
PLATFORM_SOURCES += platform/mediatek/MT6985/entropy/entropy.c
PLATFORM_FLAGS += -DLK_PLATFORM_SECURE_RNG
PLATFORM_SOURCES += platform/mediatek/MT6985/storage/ufs_resources.c
# The boot loader keeps the inherited UFS link alive so the Android payload
# trailer can be read back; the same driver serves the native XNU kernel.
PLATFORM_SOURCES += platform/mediatek/MT6985/storage/ufs.c

XNU_PLATFORM_SOURCES := \
    platform/mediatek/MT6985/storage/ufs.c \
    platform/mediatek/MT6985/xnu/xnu_storage.c \
    platform/mediatek/MT6985/include/platform/ufs.h \
    platform/mediatek/MT6985/xnu/kernel_i2c.c \
    platform/mediatek/MT6985/connectivity/pcie.c \
    platform/mediatek/MT6985/include/platform/pcie.h \
    platform/mediatek/MT6985/xnu/xnu_console.c \
    platform/mediatek/MT6985/display/display.c \
    platform/mediatek/MT6985/include/platform/display.h
XNU_SOURCE_MAP += platform/mediatek/MT6985/storage/ufs.c=libkern/yukino/platform_ufs.c \
    platform/mediatek/MT6985/xnu/xnu_storage.c=libkern/yukino/platform_xnu_storage.c \
    platform/mediatek/MT6985/connectivity/pcie.c=libkern/yukino/platform_pcie.c \
    platform/mediatek/MT6985/xnu/xnu_console.c=osfmk/arm64/yukino_display.c

XNU_PLATFORM_SOURCES += \
    platform/mediatek/MT6985/bus/spi.c \
    platform/mediatek/MT6985/power/pmif.c \
    platform/mediatek/MT6985/xnu/kernel_pmif.c \
    platform/mediatek/MT6985/bus/i2c.c \
    platform/mediatek/MT6985/bus/gpio.c \
    platform/mediatek/MT6985/connectivity/pcie_gen3.c
