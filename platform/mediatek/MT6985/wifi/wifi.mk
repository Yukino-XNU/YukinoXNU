# Wireless: MT6639 Wi-Fi connectivity silicon and its pinned sources.
PLATFORM_SOURCES += platform/mediatek/MT6985/wifi/mt6639.c

# The XNU kernel build links the same chip driver for its native Wi-Fi stack.
XNU_PLATFORM_SOURCES += platform/mediatek/MT6985/wifi/mt6639.c
