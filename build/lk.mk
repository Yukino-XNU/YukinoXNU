.DEFAULT_GOAL := all

DEVICE ?= corot
DIAGNOSTIC ?= none
LK_DEBUG ?= 0
DEBUG_SUFFIX :=
ifeq ($(LK_DEBUG),1)
BUILD_MODE := debug
DEBUG_SUFFIX := -debug
# Keep diagnostics/symbols without slowing all boot-time parsing and rendering.
DEBUG_FLAGS := -DLK_DEBUG -O2 -g3 -fno-omit-frame-pointer
else ifeq ($(LK_DEBUG),0)
BUILD_MODE := release
DEBUG_FLAGS := -O2 -g
else
$(error LK_DEBUG must be 0 or 1)
endif
ifneq ($(DIAGNOSTIC),none)
ifeq ($(filter $(DIAGNOSTIC),ramoops ramoops-watchdog ramoops-display),)
$(error Unsupported DIAGNOSTIC: $(DIAGNOSTIC))
endif
ifneq ($(DEVICE),corot)
$(error The ramoops firmware profile is only available for corot)
endif
DIAGNOSTIC_FLAGS := -DLK_DIAGNOSTIC_RAMOOPS
DIAGNOSTIC_SUFFIX := -$(DIAGNOSTIC)
ifneq ($(filter $(DIAGNOSTIC),ramoops-watchdog ramoops-display),)
DIAGNOSTIC_FLAGS += -DLK_DIAGNOSTIC_WATCHDOG
endif
ifeq ($(DIAGNOSTIC),ramoops-display)
DIAGNOSTIC_FLAGS += -DLK_DIAGNOSTIC_DISPLAY
endif
endif
DEVICE_CONFIG_corot := devices/mediatek/xiaomi-corot/device.mk
DEVICE_CONFIG_qemu-virt := devices/qemu-virt/device.mk
ifeq ($(DEVICE_CONFIG_$(DEVICE)),)
$(error Unsupported DEVICE: $(DEVICE))
endif
include $(DEVICE_CONFIG_$(DEVICE))
PLATFORM_CONFIG := platform/$(SOC_VENDOR)/$(SOC)/platform.mk
include $(PLATFORM_CONFIG)
LK_XNU_BOOTSTRAP ?= 0
ifeq ($(LK_XNU_BOOTSTRAP),1)
ifneq ($(DEVICE),corot)
$(error The native XNU hardware bring-up profile is only available for corot)
endif
ifneq ($(DIAGNOSTIC),ramoops-display)
$(error XNU hardware bring-up requires the inherited display profile)
endif
DIAGNOSTIC_FLAGS += -DLK_XNU_BOOTSTRAP
DIAGNOSTIC_SUFFIX := $(DIAGNOSTIC_SUFFIX)-xnu-bootstrap
else ifneq ($(LK_XNU_BOOTSTRAP),0)
$(error LK_XNU_BOOTSTRAP must be 0 or 1)
endif
LK_IRQ_TEST ?= 0
ifeq ($(LK_IRQ_TEST),1)
ifeq ($(PLATFORM_VIRTUAL_TIMER_IRQ),)
$(error This platform has no verified virtual timer INTID)
endif
APPLICATION_MODULES += gic
DIAGNOSTIC_FLAGS += -DLK_DIAGNOSTIC_IRQ -DLK_VIRTUAL_TIMER_IRQ=$(PLATFORM_VIRTUAL_TIMER_IRQ)
DIAGNOSTIC_SUFFIX := $(DIAGNOSTIC_SUFFIX)-irq-test
else ifneq ($(LK_IRQ_TEST),0)
$(error LK_IRQ_TEST must be 0 or 1)
endif
LK_RNG_TEST ?= 0
ifeq ($(LK_RNG_TEST),1)
DIAGNOSTIC_FLAGS += -DLK_DIAGNOSTIC_RNG
DIAGNOSTIC_SUFFIX := $(DIAGNOSTIC_SUFFIX)-rng-test
MODULE_SOURCES_RNG := application/entropy/secure_probe.c
else ifneq ($(LK_RNG_TEST),0)
$(error LK_RNG_TEST must be 0 or 1)
endif
LK_XNU_SMP_TEST ?= 0
ifeq ($(LK_XNU_SMP_TEST),1)
ifneq ($(DEVICE),qemu-virt)
$(error LK_XNU_SMP_TEST is a QEMU-only fixture)
endif
DIAGNOSTIC_FLAGS += -DLK_XNU_SMP_TEST
DIAGNOSTIC_SUFFIX := $(DIAGNOSTIC_SUFFIX)-smp-test
else ifneq ($(LK_XNU_SMP_TEST),0)
$(error LK_XNU_SMP_TEST must be 0 or 1)
endif
LK_XNU_GUI_TEST ?= 0
ifeq ($(LK_XNU_GUI_TEST),1)
ifneq ($(DEVICE):$(LK_XNU_SMP_TEST),qemu-virt:1)
$(error LK_XNU_GUI_TEST requires the QEMU SMP fixture)
endif
DIAGNOSTIC_FLAGS += -DLK_XNU_GUI_TEST
DIAGNOSTIC_SUFFIX := $(DIAGNOSTIC_SUFFIX)-gui-test
else ifneq ($(LK_XNU_GUI_TEST),0)
$(error LK_XNU_GUI_TEST must be 0 or 1)
endif
LK_XNU_WIFI_OWNER_TEST ?= 0
ifeq ($(LK_XNU_WIFI_OWNER_TEST),1)
ifneq ($(DEVICE):$(LK_XNU_SMP_TEST),qemu-virt:1)
$(error LK_XNU_WIFI_OWNER_TEST requires the QEMU SMP fixture)
endif
DIAGNOSTIC_FLAGS += -DLK_XNU_WIFI_OWNER_TEST
else ifneq ($(LK_XNU_WIFI_OWNER_TEST),0)
$(error LK_XNU_WIFI_OWNER_TEST must be 0 or 1)
endif
MODULE_SOURCES :=
MODULE_CONFIGS := $(addsuffix /module.mk,$(addprefix application/,$(APPLICATION_MODULES)))
include $(MODULE_CONFIGS)
MODULE_SOURCES += $(MODULE_SOURCES_RNG)
APP_INCLUDE_FLAGS := -Iapplication/include
PLATFORM_INCLUDE_FLAGS := $(addprefix -I,$(PLATFORM_INCLUDES))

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
ifneq ($(strip $(XNU_UFS_ROOT_PARTITION)),)
TARGET_FLAGS += -DLK_XNU_ROOT_PARTITION='"$(XNU_UFS_ROOT_PARTITION)"'
endif
ifneq ($(strip $(DISPLAY_DPI)),)
TARGET_FLAGS += -DLK_DISPLAY_DPI=$(DISPLAY_DPI)
endif
XNU_BUNDLE ?=
WIFI_FIRMWARE_BUNDLE ?=
BUNDLE_SUFFIX := $(if $(strip $(XNU_BUNDLE)),-xnu-bundle)
WIFI_SUFFIX := $(if $(strip $(WIFI_FIRMWARE_BUNDLE)),-wifi-bundle)
OUT := out/$(DEVICE)/$(TOOLCHAIN)$(DIAGNOSTIC_SUFFIX)$(BUNDLE_SUFFIX)$(WIFI_SUFFIX)$(DEBUG_SUFFIX)
QEMU_OUT := out/qemu-virt/$(TOOLCHAIN)$(DEBUG_SUFFIX)
SOURCES := application/arch/arm64/entry.S application/arch/arm64/exception.c application/main.c $(MODULE_SOURCES) \
           $(PLATFORM_SOURCES) $(DEVICE_SOURCES)
OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o,$(SOURCES)))
ifneq ($(strip $(XNU_BUNDLE)),)
OBJECTS += $(OUT)/xnu-payload.o
.PHONY: force-xnu-bundle
# Recreate this data-only object even when switching to an older payload path.
# No generated assembly or binary enters the source tree.
$(OUT)/xnu-payload.o: $(XNU_BUNDLE) force-xnu-bundle | toolchain
	@mkdir -p $(@D)
	$(OBJCOPY) -I binary -O elf64-littleaarch64 -B aarch64 \
		--rename-section .data=.xnu_payload,alloc,load,readonly,data,contents "$<" "$@"
endif
ifneq ($(strip $(WIFI_FIRMWARE_BUNDLE)),)
OBJECTS += $(OUT)/wifi-payload.o
.PHONY: force-wifi-bundle
$(OUT)/wifi-payload.o: $(WIFI_FIRMWARE_BUNDLE) force-wifi-bundle | toolchain
	@mkdir -p $(@D)
	$(OBJCOPY) -I binary -O elf64-littleaarch64 -B aarch64 \
		--rename-section .data=.wifi_payload,alloc,load,readonly,data,contents "$<" "$@"
endif
DEPFILES := $(OBJECTS:.o=.d) $(OUT)/build/tests/exception_entry.c.d $(OUT)/build/tests/smp_entry.c.d $(OUT)/build/tests/main_handoff.c.d
DEPFILES += $(OUT)/build/tests/menu_entry.c.d
DEPFILES += $(OUT)/build/tests/xnu_entry.c.d $(OUT)/build/tests/xnu_payload.S.d
DEPFILES += $(OUT)/build/tests/xnu_kernel_entry.c.d $(OUT)/build/tests/xnu_vc_entry.c.d
DEPFILES += $(OUT)/build/tests/irq_entry.c.d $(OUT)/build/tests/secure_rng_entry.c.d
CFLAGS := $(TARGET_FLAGS) $(DIAGNOSTIC_FLAGS) $(PLATFORM_FLAGS) $(DEBUG_FLAGS) \
          -DLK_BUILD_PROFILE='"$(TOOLCHAIN)/$(DIAGNOSTIC)/$(BUILD_MODE)"' -march=armv8-a -ffreestanding -fno-builtin \
          -DLK_SOC_VENDOR='"$(SOC_VENDOR)"' -DLK_SOC_NAME='"$(SOC)"' \
          -fno-stack-protector -fpie -fvisibility=hidden -ffunction-sections -fdata-sections -mgeneral-regs-only -mstrict-align \
          -Wall -Wextra -Werror $(APP_INCLUDE_FLAGS) $(PLATFORM_INCLUDE_FLAGS) -MMD -MP

.PHONY: all toolchain xnu-source xnu-linux xnu-linux-tools xnu-linux-headers xnu-linux-smoke xnu-bundle-smoke irq-smoke rng-smoke check smoke test boot boot-v2 clean
all: $(OUT)/lk.bin

xnu-source:
	python3 build/fetch-xnu.py

# Linux native host tools and an experimental source-only ARM64 XNU kernel.
# The original Apple checkout remains untouched; hardware testing is separate.
xnu-linux:
	python3 build/xnu-linux.py kernel

# Prepare a separately selected physical disk-root payload. Does not flash,
# format, resize or select a root device for normal/probe builds.
XNU_KERNEL ?= out/xnu/linux/kernel
XNU_STORAGE_STATS ?= 0
XNU_TOUCH_DEBUG ?= 0
XNU_POWER_DEBUG ?= 0
XNU_WIFI_PROBE ?= 0
XNU_DESKTOP ?= 0
XNU_UI_DIAGNOSTICS ?= 0
ifeq ($(XNU_POWER_DEBUG),1)
XNU_POWER_FLAGS := yukino-power-debug=1
else ifneq ($(XNU_POWER_DEBUG),0)
$(error XNU_POWER_DEBUG must be 0 or 1)
endif
ifeq ($(XNU_WIFI_PROBE),1)
XNU_WIFI_FLAGS := yukino-wifi-probe=1
else ifneq ($(XNU_WIFI_PROBE),0)
$(error XNU_WIFI_PROBE must be 0 or 1)
endif
ifeq ($(XNU_TOUCH_DEBUG),1)
XNU_TOUCH_FLAGS := yukino-touch-debug=1
else ifneq ($(XNU_TOUCH_DEBUG),0)
$(error XNU_TOUCH_DEBUG must be 0 or 1)
endif
ifeq ($(XNU_STORAGE_STATS),1)
XNU_STORAGE_FLAGS := yukino-storage-stats=1
else ifneq ($(XNU_STORAGE_STATS),0)
$(error XNU_STORAGE_STATS must be 0 or 1)
endif
ifeq ($(XNU_UI_DIAGNOSTICS),1)
XNU_UI_FLAGS := yukino-crash-log=1
else ifneq ($(XNU_UI_DIAGNOSTICS),0)
$(error XNU_UI_DIAGNOSTICS must be 0 or 1)
endif
XNU_UFS_PAYLOAD := out/$(DEVICE)/xnu-ufs-root.bin
ifeq ($(XNU_DESKTOP),1)
XNU_DESKTOP_FLAGS := yukino-desktop=1
else ifneq ($(XNU_DESKTOP),0)
$(error XNU_DESKTOP must be 0 or 1)
endif

.PHONY: xnu-ufs-payload
xnu-ufs-payload:
	@test -n "$(XNU_UFS_ROOT_PARTITION)" || { echo 'Set a device-specific XNU_UFS_ROOT_PARTITION'; exit 1; }
	python3 build/pack-xnu.py --kernel "$(XNU_KERNEL)" \
		--command-line "-v serial=3 debug=0x8 keepsyms=1 -noprogress cpus=8 yukino-irq-test=1 rd=yukino0 yukino-test-init=1 yukino-no-rtc=1 yukino-unsealed-root=1 yukino-ios-userland=1 ignition_level=1 yukino-root-partition=$(XNU_UFS_ROOT_PARTITION) yukino-root-rw=1 yukino-aks-test=1 launchd_unsecure_cache=1 yukino-watchdog-test=1 yukino-gui=1 yukino-sandbox-test=1 $(XNU_STORAGE_FLAGS) $(XNU_TOUCH_FLAGS) $(XNU_POWER_FLAGS) $(XNU_WIFI_FLAGS) $(XNU_DESKTOP_FLAGS) $(XNU_UI_FLAGS)" \
		--output "$(XNU_UFS_PAYLOAD)" --report "$(XNU_UFS_PAYLOAD).json"

xnu-linux-tools:
	python3 build/xnu-linux.py tools

xnu-linux-headers:
	python3 build/xnu-linux.py headers

xnu-linux-smoke: xnu-linux
	$(MAKE) DEVICE=qemu-virt LK_XNU_BOOTSTRAP=0 DIAGNOSTIC=none LK_RNG_TEST=0 XNU_BUNDLE= TOOLCHAIN=llvm out/qemu-virt/llvm$(DEBUG_SUFFIX)/xnu-kernel.bin
	python3 build/xnu-kernel-smoke.py out/qemu-virt/llvm$(DEBUG_SUFFIX)/xnu-kernel.bin

# Requires an already built source-only kernel; never refreshes shared tools
# while a compiler may be running in another validation job.
xnu-bundle-smoke:
	python3 build/pack-xnu.py --kernel out/xnu/linux/kernel \
		--command-line '-v serial=3 debug=0x8 keepsyms=1 -noprogress yukino-irq-test=1' \
		--output out/xnu/embedded-smoke/$(TOOLCHAIN)/payload.bin
	$(MAKE) DEVICE=qemu-virt LK_XNU_BOOTSTRAP=0 DIAGNOSTIC=none LK_RNG_TEST=0 XNU_BUNDLE=out/xnu/embedded-smoke/$(TOOLCHAIN)/payload.bin \
		out/qemu-virt/$(TOOLCHAIN)-xnu-bundle$(DEBUG_SUFFIX)/xnu-kernel.bin
	python3 build/xnu-kernel-smoke.py out/qemu-virt/$(TOOLCHAIN)-xnu-bundle$(DEBUG_SUFFIX)/xnu-kernel.bin \
		--embedded --output out/xnu/embedded-smoke/$(TOOLCHAIN)

irq-smoke:
	$(MAKE) DEVICE=qemu-virt LK_XNU_BOOTSTRAP=0 DIAGNOSTIC=none LK_RNG_TEST=0 XNU_BUNDLE= LK_IRQ_TEST=1 out/qemu-virt/$(TOOLCHAIN)-irq-test$(DEBUG_SUFFIX)/irq-test.bin out/qemu-virt/$(TOOLCHAIN)-irq-test$(DEBUG_SUFFIX)/irq-secure.bin
	python3 build/irq-smoke.py out/qemu-virt/$(TOOLCHAIN)-irq-test$(DEBUG_SUFFIX)/irq-test.bin --firmware out/qemu-virt/$(TOOLCHAIN)-irq-test$(DEBUG_SUFFIX)/irq-secure.bin --output out/platform/mt6985/irq/$(TOOLCHAIN)$(DEBUG_SUFFIX)

rng-smoke:
	$(MAKE) DEVICE=qemu-virt LK_XNU_BOOTSTRAP=0 DIAGNOSTIC=none XNU_BUNDLE= LK_IRQ_TEST=0 LK_RNG_TEST=1 \
		out/qemu-virt/$(TOOLCHAIN)-rng-test$(DEBUG_SUFFIX)/secure-rng.bin \
		out/qemu-virt/$(TOOLCHAIN)-rng-test$(DEBUG_SUFFIX)/secure-rng-firmware.bin
	python3 build/secure-rng-smoke.py out/qemu-virt/$(TOOLCHAIN)-rng-test$(DEBUG_SUFFIX)/secure-rng.bin \
		--firmware out/qemu-virt/$(TOOLCHAIN)-rng-test$(DEBUG_SUFFIX)/secure-rng-firmware.bin \
		--output out/platform/mt6985/rng/$(TOOLCHAIN)$(DEBUG_SUFFIX)

toolchain:
ifeq ($(TOOLCHAIN),gnu)
	bash build/bootstrap-toolchain.sh
else
	@test -x "$(COMPILER)" -a -x "$(LINKER)" -a -x "$(OBJCOPY)"
endif

$(OUT)/%.c.o: %.c build/lk.mk $(DEVICE_CONFIG_$(DEVICE)) $(PLATFORM_CONFIG) $(MODULE_CONFIGS) | toolchain
	@mkdir -p $(@D)
	$(COMPILER) $(CFLAGS) -std=c11 -c $< -o $@

$(OUT)/%.S.o: %.S build/lk.mk $(DEVICE_CONFIG_$(DEVICE)) $(PLATFORM_CONFIG) $(MODULE_CONFIGS) | toolchain
	@mkdir -p $(@D)
	$(COMPILER) $(CFLAGS) -c $< -o $@

$(OUT)/lk.elf: $(OBJECTS) application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined \
		--fatal-warnings --gc-sections --emit-relocs -Map=$(OUT)/lk.map $(OBJECTS) -o $@

$(OUT)/lk.bin: $(OUT)/lk.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

# An isolated QEMU fixture exercises the same vectors and exception handler.
$(OUT)/exception.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/exception_entry.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs \
		$(filter %.o,$^) -o $@

$(OUT)/exception.bin: $(OUT)/exception.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/smp.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/smp_entry.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs --wrap=lk_secondary_entry \
		$(filter %.o,$^) -o $@

$(OUT)/smp.bin: $(OUT)/smp.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/main-handoff.elf: $(OBJECTS) $(OUT)/build/tests/main_handoff.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs \
		--wrap=lk_hardware_probe --wrap=lk_platform_smp_config --wrap=lk_smp_handoff $(filter %.o,$^) -o $@

$(OUT)/main-handoff.bin: $(OUT)/main-handoff.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/menu.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/menu_entry.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs $(filter %.o,$^) -o $@

$(OUT)/menu.bin: $(OUT)/menu.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/xnu-flow.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/xnu_entry.c.o $(OUT)/build/tests/xnu_payload.S.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs \
		--wrap=lk_platform_xnu_profile --wrap=lk_psci_call $(filter %.o,$^) -o $@

$(OUT)/xnu-flow.bin: $(OUT)/xnu-flow.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/xnu-kernel.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/xnu_kernel_entry.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs \
		--wrap=lk_platform_xnu_profile $(filter %.o,$^) -o $@

$(OUT)/xnu-kernel.bin: $(OUT)/xnu-kernel.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/xnu-vc-kernel.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/xnu_vc_entry.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs \
		--wrap=lk_platform_xnu_profile $(filter %.o,$^) -o $@

$(OUT)/xnu-vc-kernel.bin: $(OUT)/xnu-vc-kernel.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/irq-test.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/irq_entry.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs $(filter %.o,$^) -o $@

$(OUT)/irq-test.bin: $(OUT)/irq-test.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

# Separate test-only EL3 image; production lk continues to reject EL3 entry.
$(OUT)/irq-secure.elf: $(OUT)/build/tests/irq_secure.S.o | toolchain
	$(LINKER) -Ttext=0 --entry=irq_secure_reset --no-undefined --fatal-warnings $< -o $@

$(OUT)/irq-secure.bin: $(OUT)/irq-secure.elf | toolchain
	$(OBJCOPY) -O binary $< $@

$(OUT)/secure-rng.elf: $(filter-out $(OUT)/application/main.c.o,$(OBJECTS)) $(OUT)/build/tests/secure_rng_entry.c.o application/arch/arm64/link.ld | toolchain
	$(LINKER) -T application/arch/arm64/link.ld --no-undefined --fatal-warnings --gc-sections --emit-relocs $(filter %.o,$^) -o $@

$(OUT)/secure-rng.bin: $(OUT)/secure-rng.elf build/check-image.py | toolchain
	$(OBJCOPY) -O binary $< $@
	python3 build/check-image.py $@ --elf $<

$(OUT)/secure-rng-firmware.elf: $(OUT)/build/tests/secure_rng_firmware.S.o | toolchain
	$(LINKER) -Ttext=0 --entry=rng_fixture_reset --no-undefined --fatal-warnings $< -o $@

$(OUT)/secure-rng-firmware.bin: $(OUT)/secure-rng-firmware.elf | toolchain
	$(OBJCOPY) -O binary $< $@

check: all
	python3 build/check-image.py $(OUT)/lk.bin --elf $(OUT)/lk.elf

HOST_CC ?= cc
out/tests/runtime_memory.o: application/runtime/memory.c application/include/lk/memory.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) -Dmemcpy=lk_test_memcpy -Dmemset=lk_test_memset -c $< -o $@

out/tests/runtime_memory_test: build/tests/runtime_memory_test.c out/tests/runtime_memory.o build/lk.mk
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(filter %.c %.o,$^) -o $@

out/tests/cpu_test: build/tests/cpu_test.c application/cpu/dsu.c application/cpu/counter.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) build/tests/cpu_test.c application/cpu/dsu.c application/cpu/counter.c -o $@

out/tests/hardware_test: build/tests/hardware_test.c application/runtime/hardware.c application/memory/emi.c application/cpu/dsu.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) build/tests/hardware_test.c application/runtime/hardware.c application/memory/emi.c application/cpu/dsu.c -o $@

out/tests/fdt_test: build/tests/fdt_test.c application/fdt/fdt.c application/fdt/resources.c application/include/lk/fdt.h application/include/lk/types.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) build/tests/fdt_test.c application/fdt/fdt.c application/fdt/resources.c -o $@

out/tests/memory_test: build/tests/memory_test.c application/fdt/fdt.c application/fdt/resources.c application/memory/ranges.c devices/mediatek/xiaomi-corot/memory_map.c application/include/lk/fdt.h application/include/lk/memory_map.h application/include/lk/memory.h application/include/lk/types.h application/include/lk/device.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -DLK_DIAGNOSTIC_RAMOOPS -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) build/tests/memory_test.c application/fdt/fdt.c application/fdt/resources.c application/memory/ranges.c devices/mediatek/xiaomi-corot/memory_map.c -o $@

out/tests/bootinfo_test: build/tests/bootinfo_test.c platform/mediatek/MT6985/bootinfo.c platform/mediatek/MT6985/include/platform/bootinfo.h application/fdt/fdt.c application/fdt/resources.c application/include/lk/fdt.h application/include/lk/types.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include build/tests/bootinfo_test.c \
		application/fdt/fdt.c application/fdt/resources.c platform/mediatek/MT6985/bootinfo.c -o $@

out/tests/watchdog_test: build/tests/watchdog_test.c platform/mediatek/MT6985/watchdog.c platform/mediatek/MT6985/include/platform/watchdog.h application/fdt/fdt.c application/fdt/resources.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include build/tests/watchdog_test.c \
		application/fdt/fdt.c application/fdt/resources.c platform/mediatek/MT6985/watchdog.c -o $@

out/tests/log_test: build/tests/log_test.c application/log/log.c application/pstore/console.c application/include/lk/pstore.h application/include/lk/log.h application/include/lk/platform.h application/include/lk/types.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) build/tests/log_test.c application/log/log.c application/pstore/console.c -o $@

out/tests/debug_log_test: build/tests/log_test.c application/log/log.c application/pstore/console.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -DLK_DEBUG -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) build/tests/log_test.c application/log/log.c application/pstore/console.c -o $@

DISPLAY_TEST_SOURCES := build/tests/display_test.c platform/mediatek/MT6985/display.c platform/mediatek/MT6985/display_resources.c application/fdt/fdt.c application/fdt/resources.c application/simplefb/console.c application/simplefb/layout.c application/font/builtin.c
out/tests/display_test: $(DISPLAY_TEST_SOURCES) platform/mediatek/MT6985/include/platform/display.h $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -DLK_DISPLAY_TEST -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(DISPLAY_TEST_SOURCES) -o $@

out/tests/debug_display_test: $(DISPLAY_TEST_SOURCES) application/log/log.c application/pstore/console.c platform/mediatek/MT6985/include/platform/display.h $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -DLK_DEBUG -DLK_DISPLAY_TEST -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(DISPLAY_TEST_SOURCES) \
		application/log/log.c application/pstore/console.c -o $@

SIMPLEFB_TEST_SOURCES := build/tests/simplefb_test.c application/simplefb/fdt.c application/simplefb/console.c application/simplefb/layout.c application/font/builtin.c \
                         application/fdt/fdt.c application/fdt/resources.c application/log/log.c application/pstore/console.c \
                         platform/mediatek/MT6985/bootinfo.c devices/mediatek/xiaomi-corot/framebuffer.c
out/tests/simplefb_test: $(SIMPLEFB_TEST_SOURCES) build/tests/fill_cases.h $(wildcard application/include/lk/*.h) platform/mediatek/MT6985/include/platform/bootinfo.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		$(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(SIMPLEFB_TEST_SOURCES) -o $@

XNU_TEST_SOURCES := build/tests/xnu_test.c application/xnu/macho.c application/xnu/prepare.c application/xnu/platform.c application/xnu/payload.c \
                    application/xnu/trace.c \
                    application/xnu/adt.c application/xnu/boot_args.c application/memu/state.c application/memory/ranges.c \
                    application/simplefb/console.c application/simplefb/layout.c application/font/builtin.c
out/tests/xnu_test: $(XNU_TEST_SOURCES) $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(XNU_TEST_SOURCES) -o $@

XNU_ABI_TEST_SOURCES := build/tests/xnu_abi_test.c application/xnu/adt.c application/xnu/boot_args.c application/xnu/payload.c application/xnu/macho.c application/memory/ranges.c \
                        application/simplefb/console.c application/simplefb/layout.c application/font/builtin.c
out/tests/xnu_abi_test: $(XNU_ABI_TEST_SOURCES) $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(XNU_ABI_TEST_SOURCES) -o $@

out/tests/entropy_test: build/tests/entropy_test.c application/entropy/seed.c application/include/lk/entropy.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/random_test: build/tests/random_test.c application/entropy/random.c application/include/lk/entropy.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/keys_test: build/tests/keys_test.c application/memu/keys.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS)  $(filter %.c,$^) -o $@

out/tests/buttons_test: build/tests/buttons_test.c application/include/lk/buttons.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $< -o $@

out/tests/pmif_test: build/tests/pmif_test.c application/spmi/pmif.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS)  $(filter %.c,$^) -o $@

out/tests/corot_keys_test: build/tests/corot_keys_test.c devices/mediatek/xiaomi-corot/input.c application/memu/keys.c application/spmi/pmif.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(filter %.c,$^) -o $@

out/tests/gic_test: build/tests/gic_test.c application/gic/redistributor.c application/gic/affinity.c application/include/lk/gic.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/secure_rng_test: build/tests/secure_rng_test.c application/entropy/secure_probe.c application/entropy/secure_provider.c application/entropy/seed.c platform/mediatek/MT6985/entropy.c application/fdt/fdt.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/xnu_platform_test: application/simplefb/layout.c build/tests/xnu_platform_test.c application/xnu/platform.c application/xnu/adt.c application/fdt/fdt.c application/fdt/resources.c platform/mediatek/MT6985/xnu.c $(wildcard application/include/lk/*.h) platform/mediatek/MT6985/include/platform/xnu.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(filter %.c,$^) -o $@

# Optional read-only check against a captured live FDT, supplied as argv[1].
out/tests/xnu_handoff_test: build/tests/xnu_platform_test.c devices/mediatek/xiaomi-corot/touch.c devices/mediatek/xiaomi-corot/power.c devices/mediatek/xiaomi-corot/wifi.c application/xnu/platform.c application/xnu/adt.c application/fdt/fdt.c application/fdt/resources.c platform/mediatek/MT6985/xnu.c platform/mediatek/MT6985/entropy.c platform/mediatek/MT6985/display_resources.c platform/mediatek/MT6985/ufs_resources.c application/simplefb/console.c application/simplefb/layout.c application/font/builtin.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -DLK_XNU_BOOTSTRAP -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(filter %.c,$^) -o $@

test: out/tests/buttons_test out/tests/keys_test out/tests/pmif_test out/tests/corot_keys_test out/tests/gic_test out/tests/random_test out/tests/xnu_platform_test out/tests/entropy_test out/tests/xnu_abi_test out/tests/xnu_test out/tests/runtime_memory_test out/tests/hardware_test out/tests/cpu_test out/tests/fdt_test out/tests/memory_test out/tests/bootinfo_test out/tests/watchdog_test out/tests/display_test out/tests/debug_display_test out/tests/log_test out/tests/debug_log_test out/tests/simplefb_test
XNU_CONSOLE_TEST_SOURCES := build/tests/xnu_console_test.c application/xnu/kernel_console.c platform/mediatek/MT6985/xnu_console.c $(filter-out build/tests/display_test.c,$(DISPLAY_TEST_SOURCES))
out/tests/xnu_console_test: $(XNU_CONSOLE_TEST_SOURCES) build/tests/display_test.c $(wildcard build/tests/xnu_headers/*/*.h) $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -DLK_DISPLAY_TEST -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
		-Ibuild/tests/xnu_headers $(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(XNU_CONSOLE_TEST_SOURCES) -o $@

out/tests/xnu_trace_test: build/tests/xnu_trace_test.c application/xnu/trace.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/block_test: build/tests/block_test.c application/block/io.c application/block/gpt.c application/virtio/block.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -lz -o $@

out/tests/ufs_test: build/tests/ufs_test.c application/ufs/host.c application/ufs/scsi.c application/ufs/uic.c platform/mediatek/MT6985/ufs.c platform/mediatek/MT6985/xnu_storage.c $(wildcard application/include/lk/*.h) platform/mediatek/MT6985/include/platform/ufs.h build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(filter %.c,$^) -o $@

out/tests/block_cache_test: build/tests/block_cache_test.c application/block/cache.c application/block/io.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

test: out/tests/block_cache_test

out/tests/fb_blit_test: build/tests/fb_blit_test.c application/simplefb/blit.c $(wildcard application/include/lk/*.h) build/lk.mk
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/xnu_frame_refs_test: build/tests/xnu_frame_refs_test.cpp application/include/lk/xnu_frame_refs.h application/include/lk/xnu_surface_use.h
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -Wall -Wextra -Werror -O2 -g -pthread -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $< -o $@

out/tests/xnu_swap_test: build/tests/xnu_swap_test.c application/include/lk/xnu_swap.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $< -o $@

out/tests/xnu_user_memory_test: build/tests/xnu_user_memory_test.cpp build/tests/xnu_memory_headers/IOKit/IOMemoryDescriptor.h application/include/lk/xnu_user_memory.h
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -Ibuild/tests/xnu_memory_headers -Iapplication/include $< -o $@

out/tests/power_test: build/tests/power_test.c application/power/bq28z610.c application/power/mt6375.c application/i2c/mediatek.c application/include/lk/power.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/wifi_dma_test: build/tests/wifi_dma_test.c application/wifi/wfdma.c application/wifi/runtime.c application/wifi/nvram.c application/wifi/command.c application/wifi/firmware.c application/wifi/bundle.c application/include/lk/wifi_dma.h application/include/lk/wifi_runtime.h application/include/lk/wifi_nvram.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/wifi_runtime_test: build/tests/wifi_runtime_test.c application/wifi/rom.c application/wifi/command.c application/wifi/firmware.c application/wifi/bundle.c application/include/lk/wifi_runtime.h application/include/lk/wifi.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/wifi_power_test: build/tests/wifi_power_test.c application/gpio/mediatek.c application/wifi/power.c application/include/lk/wifi.h application/include/lk/gpio.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/wifi_test: build/tests/wifi_test.c application/wifi/firmware.c application/wifi/mt6639.c application/wifi/bundle.c application/include/lk/wifi.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/pcie_test: build/tests/pcie_test.c application/pcie/mediatek_gen3.c platform/mediatek/MT6985/pcie.c application/include/lk/pcie.h platform/mediatek/MT6985/include/platform/pcie.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) -Iplatform/mediatek/MT6985/include $(filter %.c,$^) -o $@

test: out/tests/wifi_dma_test out/tests/wifi_runtime_test out/tests/wifi_power_test out/tests/pcie_test out/tests/wifi_test out/tests/power_test out/tests/xnu_swap_test out/tests/xnu_frame_refs_test out/tests/secure_rng_test out/tests/xnu_trace_test out/tests/xnu_console_test out/tests/block_test out/tests/ufs_test out/tests/fb_blit_test out/tests/xnu_user_memory_test
	./out/tests/wifi_dma_test
	./out/tests/wifi_unified_test
	./out/tests/wifi_nvram_test
	python3 build/tests/test_ext4.py
	./out/tests/wifi_runtime_test
	./out/tests/wifi_power_test
	./out/tests/pcie_test
	./out/tests/wifi_test
	./out/tests/power_test
	./out/tests/xnu_keybag_state_test
	./out/tests/touch_test
	./out/tests/xnu_frame_refs_test
	./out/tests/xnu_swap_test
	./out/tests/xnu_user_memory_test
	./out/tests/block_cache_test
	./out/tests/fb_blit_test
	./out/tests/block_test
	./out/tests/ufs_test
	./out/tests/xnu_console_test
	./out/tests/xnu_trace_test
	./out/tests/secure_rng_test
	./out/tests/xnu_platform_test
	./out/tests/entropy_test
	./out/tests/random_test
	./out/tests/gic_test
	./out/tests/buttons_test
	./out/tests/keys_test
	./out/tests/pmif_test
	./out/tests/corot_keys_test
	./out/tests/xnu_abi_test
	./out/tests/xnu_test
	./out/tests/runtime_memory_test
	./out/tests/hardware_test
	./out/tests/cpu_test
	./out/tests/fdt_test
	./out/tests/memory_test
	./out/tests/bootinfo_test
	./out/tests/watchdog_test
	./out/tests/display_test
	./out/tests/debug_display_test
	./out/tests/log_test
	./out/tests/debug_log_test
	./out/tests/simplefb_test
	python3 build/tests/test_boot.py
	python3 build/tests/test_boot_v2.py
	python3 build/tests/test_capture.py
	python3 build/tests/test_inspect_lk.py
	python3 build/tests/test_log.py
	python3 build/tests/test_image.py
	python3 build/tests/test_pstore_log.py
	python3 build/tests/test_xnu_payload.py
	python3 build/tests/test_xnu_linux.py
	python3 build/tests/test_mininit.py
	python3 build/tests/test_ios_root.py

boot: all
	@test -n "$(BOOT_HEADER)" || { echo 'Set BOOT_HEADER to the captured stock boot header'; exit 1; }
	python3 build/pack-boot.py --header "$(BOOT_HEADER)" --kernel $(OUT)/lk.bin --output $(OUT)/boot.img $(if $(BOOT_KERNEL_COMPRESSION),--compression "$(BOOT_KERNEL_COMPRESSION)")

boot-v2: all
	@test -n "$(BOOT_HEADER)" -a -n "$(VENDOR_BOOT)" || { echo 'Set BOOT_HEADER and VENDOR_BOOT to captured originals'; exit 1; }
	python3 build/pack-boot-v2.py --header "$(BOOT_HEADER)" --vendor-boot "$(VENDOR_BOOT)" \
		--kernel $(OUT)/lk.bin $(if $(LIVE_FDT),--live-fdt "$(LIVE_FDT)") \
		$(if $(XNU_PAYLOAD),--ramdisk "$(XNU_PAYLOAD)") \
		$(if $(BOOT_PARTITION_SIZE),--partition-size "$(BOOT_PARTITION_SIZE)") \
		$(if $(BOOT_KERNEL_COMPRESSION),--compression "$(BOOT_KERNEL_COMPRESSION)") \
		--output $(OUT)/lk-boot-v2.img --report $(OUT)/lk-boot-v2.json

smoke: out/tests/simplefb_test out/tests/xnu_test
	$(MAKE) DEVICE=qemu-virt LK_XNU_BOOTSTRAP=0 DIAGNOSTIC=none LK_RNG_TEST=0 XNU_BUNDLE= all $(QEMU_OUT)/exception.bin $(QEMU_OUT)/smp.bin $(QEMU_OUT)/main-handoff.bin $(QEMU_OUT)/menu.bin $(QEMU_OUT)/xnu-flow.bin
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) $(QEMU_OUT)/lk.bin
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) --exception $(QEMU_OUT)/exception.bin
	./out/tests/simplefb_test --dtb out/tests/simplefb.dtb
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) --framebuffer --dtb out/tests/simplefb.dtb $(QEMU_OUT)/lk.bin
	./out/tests/simplefb_test --overlap-dtb out/tests/simplefb-overlap.dtb
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) --reject-framebuffer --dtb out/tests/simplefb-overlap.dtb $(QEMU_OUT)/lk.bin
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) --smp --cpus 8 $(QEMU_OUT)/smp.bin
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) --smp --cpus 4 $(QEMU_OUT)/smp.bin
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) --handoff --cpus 8 --framebuffer --dtb out/tests/simplefb.dtb $(QEMU_OUT)/main-handoff.bin
	python3 build/menu-smoke.py $(QEMU_OUT)/menu.bin
	./out/tests/xnu_test --payload out/tests/xnu-fixture.macho
	python3 build/smoke.py $(if $(filter 1,$(LK_DEBUG)),--debug) --xnu-payload out/tests/xnu-fixture.macho $(QEMU_OUT)/lk.bin
	python3 build/xnu-smoke.py $(QEMU_OUT)/xnu-flow.bin

clean:
	rm -rf -- $(OUT)

-include $(DEPFILES)

out/tests/touch_test: build/tests/touch_test.c application/touch/goodix.c application/spi/mediatek.c application/include/lk/goodix.h application/include/lk/spi.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

test: out/tests/touch_test

out/tests/xnu_keybag_state_test: build/tests/xnu_keybag_state_test.c application/include/lk/xnu_keybag_state.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g $(APP_INCLUDE_FLAGS) $< -o $@

test: out/tests/xnu_keybag_state_test


out/tests/wifi_unified_test: build/tests/wifi_unified_test.c application/wifi/runtime.c application/include/lk/wifi_runtime.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

test: out/tests/wifi_unified_test

out/tests/ext4_test: build/tests/ext4_test.c application/ext4/read.c application/include/lk/ext4.h application/include/lk/endian.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

out/tests/wifi_nvram_test: build/tests/wifi_nvram_test.c application/wifi/nvram.c application/include/lk/wifi_nvram.h
	@mkdir -p $(@D)
	$(HOST_CC) -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined $(APP_INCLUDE_FLAGS) $(filter %.c,$^) -o $@

test: out/tests/ext4_test out/tests/wifi_nvram_test
