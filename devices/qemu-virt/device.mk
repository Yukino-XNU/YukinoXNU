# qemu-virt: a thin shell that includes the per-domain modules.
SOC_VENDOR := qemu
SOC := virt
PLATFORM_CONFIG := platform/$(SOC_VENDOR)/$(SOC)/platform.mk
include $(PLATFORM_CONFIG)
DEVICE_EMULATOR := 1
APPLICATION_MODULES := runtime fdt memory entropy pstore log cpu font simplefb memu xnu
include devices/qemu-virt/display/display.mk
include devices/qemu-virt/input/input.mk
include devices/qemu-virt/memory/memory.mk
