.DEFAULT_GOAL := all

DEVICE ?= corot
DEVICE_CONFIG_corot := devices/mediatek/xiaomi-corot/device.mk
DEVICE_CONFIG_qemu-virt := devices/qemu-virt/device.mk
ifeq ($(DEVICE_CONFIG_$(DEVICE)),)
$(error Unsupported DEVICE: $(DEVICE))
endif
include $(DEVICE_CONFIG_$(DEVICE))
PLATFORM_CONFIG := platform/$(SOC_VENDOR)/$(SOC)/platform.mk
include $(PLATFORM_CONFIG)
include platform/common/platform.mk

TOOLCHAIN ?= gnu
ifeq ($(TOOLCHAIN),gnu)
TOOLS := $(shell python3 build/toolchain.py --prefix)
COMPILER := $(TOOLS)/bin/aarch64-none-elf-gcc
LINKER := $(TOOLS)/bin/aarch64-none-elf-ld
OBJCOPY := $(TOOLS)/bin/aarch64-none-elf-objcopy
else ifeq ($(TOOLCHAIN),llvm)
LLVM ?= $(CURDIR)/build/tools/llvm/usr/lib/llvm-18/bin
COMPILER := $(LLVM)/clang
LINKER := $(LLVM)/ld.lld
OBJCOPY := $(LLVM)/llvm-objcopy
TARGET_FLAGS := --target=aarch64-none-elf
else
$(error Unsupported TOOLCHAIN: $(TOOLCHAIN))
endif
OUT := out/$(DEVICE)/$(TOOLCHAIN)
SOURCES := application/arch/arm64/entry.S application/main.c application/lib/memory.c $(COMMON_SOURCES) \
           $(PLATFORM_SOURCES) $(DEVICE_SOURCES)
OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o,$(SOURCES)))
DEPFILES := $(OBJECTS:.o=.d)
CFLAGS := $(TARGET_FLAGS) -march=armv8-a -ffreestanding -fno-builtin \
          -fno-stack-protector -fpie -fvisibility=hidden -mgeneral-regs-only -mstrict-align \
          -Wall -Wextra -Werror -O2 -g -Iapplication/include -MMD -MP

.PHONY: all toolchain check smoke test boot clean
all: $(OUT)/lk.bin

toolchain:
ifeq ($(TOOLCHAIN),gnu)
	bash build/bootstrap-toolchain.sh
else
	@test -x "$(COMPILER)" -a -x "$(LINKER)" -a -x "$(OBJCOPY)"
endif

$(OUT)/%.c.o: %.c build/lk.mk $(DEVICE_CONFIG_$(DEVICE)) $(PLATFORM_CONFIG) | toolchain
	@mkdir -p $(@D)
	$(COMPILER) $(CFLAGS) -std=c11 -c $< -o $@

$(OUT)/%.S.o: %.S build/lk.mk $(DEVICE_CONFIG_$(DEVICE)) $(PLATFORM_CONFIG) | toolchain
	@mkdir -p $(@D)
	$(COMPILER) $(CFLAGS) -c $< -o $@

$(OUT)/lk.elf: $(OBJECTS) application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined \
		--fatal-warnings -Map=$(OUT)/lk.map $(OBJECTS) -o $@

$(OUT)/lk.bin: $(OUT)/lk.elf | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@

check: all
	python3 build/check-image.py $(OUT)/lk.bin

HOST_CC ?= cc
out/tests/fdt_test: build/tests/fdt_test.c platform/common/fdt.c application/include/lk/fdt.h application/include/lk/types.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		-Iapplication/include build/tests/fdt_test.c platform/common/fdt.c -o $@

test: out/tests/fdt_test
	./out/tests/fdt_test
	python3 build/tests/test_boot.py

boot: all
	@test -n "$(BOOT_HEADER)" || { echo 'Set BOOT_HEADER to the captured stock boot header'; exit 1; }
	python3 build/pack-boot.py --header "$(BOOT_HEADER)" --kernel $(OUT)/lk.bin --output $(OUT)/boot.img

smoke:
	$(MAKE) DEVICE=qemu-virt all
	python3 build/smoke.py out/qemu-virt/$(TOOLCHAIN)/lk.bin

clean:
	rm -rf -- $(OUT)

-include $(DEPFILES)
