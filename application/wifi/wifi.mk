# XNU-side Wi-Fi stack: firmware/DMA glue and the station state machine.
XNU_DEVICE_SOURCES += application/wifi/kernel_wifi.cpp \
    application/wifi/kernel_network.cpp \
    application/wifi/power.c \
    application/wifi/rom.c \
    application/wifi/command.c \
    application/wifi/wfdma.c \
    application/wifi/kernel_dma.c \
    application/wifi/runtime.c \
    application/wifi/ios.c \
    application/wifi/scan.c \
    application/wifi/station.c \
    application/wifi/station_wire.c \
    application/wifi/station_crypto.c \
    application/wifi/firmware.c \
    application/wifi/bundle.c \
    application/wifi/nvram.c
