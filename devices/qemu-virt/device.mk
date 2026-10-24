SOC_VENDOR := qemu
SOC := virt
APPLICATION_MODULES := runtime fdt memory entropy pstore log cpu font simplefb memu xnu
DEVICE_SOURCES := devices/qemu-virt/memory_map.c devices/qemu-virt/framebuffer.c devices/qemu-virt/input.c
