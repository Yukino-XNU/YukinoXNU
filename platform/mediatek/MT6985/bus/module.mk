# SoC peripheral buses: GPIO, I2C, SPI, SPMI (PMIF) and PCIe.
PLATFORM_SOURCES += platform/mediatek/MT6985/bus/gpio.c \
    platform/mediatek/MT6985/bus/i2c.c \
    platform/mediatek/MT6985/bus/spi.c \
    platform/mediatek/MT6985/bus/pmif.c \
    platform/mediatek/MT6985/bus/pcie.c \
    platform/mediatek/MT6985/bus/pcie_gen3.c
XNU_PLATFORM_SOURCES += platform/mediatek/MT6985/bus/spi.c \
    platform/mediatek/MT6985/bus/pmif.c \
    platform/mediatek/MT6985/bus/i2c.c \
    platform/mediatek/MT6985/bus/gpio.c \
    platform/mediatek/MT6985/bus/pcie.c \
    platform/mediatek/MT6985/bus/pcie_gen3.c \
    platform/mediatek/MT6985/include/platform/pcie.h
XNU_SOURCE_MAP += platform/mediatek/MT6985/bus/pcie.c=libkern/yukino/platform_pcie.c
