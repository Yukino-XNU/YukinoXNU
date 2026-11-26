# MT6985 platform: a thin shell that includes the per-domain modules.
PLATFORM_INCLUDES := platform/mediatek/MT6985/include
include platform/mediatek/MT6985/boot/boot.mk
include platform/mediatek/MT6985/bus/bus.mk
include platform/mediatek/MT6985/wifi/wifi.mk
include platform/mediatek/MT6985/display/display.mk
include platform/mediatek/MT6985/entropy/entropy.mk
include platform/mediatek/MT6985/input/input.mk
include platform/mediatek/MT6985/memory/memory.mk
include platform/mediatek/MT6985/power/power.mk
include platform/mediatek/MT6985/storage/storage.mk
include platform/mediatek/MT6985/xnu/xnu.mk
