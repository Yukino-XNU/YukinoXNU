# MT6985 platform: a thin shell that includes the per-domain modules.
PLATFORM_INCLUDES := platform/mediatek/MT6985/include
include platform/mediatek/MT6985/boot/module.mk
include platform/mediatek/MT6985/bus/module.mk
include platform/mediatek/MT6985/wifi/module.mk
include platform/mediatek/MT6985/display/module.mk
include platform/mediatek/MT6985/entropy/module.mk
include platform/mediatek/MT6985/input/module.mk
include platform/mediatek/MT6985/memory/module.mk
include platform/mediatek/MT6985/power/module.mk
include platform/mediatek/MT6985/storage/module.mk
include platform/mediatek/MT6985/xnu/module.mk
