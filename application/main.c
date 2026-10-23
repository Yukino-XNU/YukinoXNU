#include <lk/boot.h>
#include <lk/fdt.h>
#include <lk/platform.h>
#include <lk/device.h>

extern char __image_start[] __attribute__((visibility("hidden")));
extern char __image_end[] __attribute__((visibility("hidden")));

volatile struct lk_boot_status lk_boot_status;
static struct lk_memory_map memory_map;

static _Noreturn void lk_halt(void)
{
    __asm__ volatile("dsb sy" ::: "memory");
    for (;;) {
        __asm__ volatile("wfe");
    }
}

static void inspect_fdt(lk_u64 address)
{
    struct lk_fdt tree;
    lk_boot_status.fdt_status = 1;
    lk_boot_status.memory_status = 1;
    if (!address || (address & 7) ||
        lk_fdt_open((const void *)(lk_uptr)address, LK_FDT_MAX_SIZE, &tree)) {
        lk_platform_puts("lk: invalid bootloader FDT\n");
        return;
    }
    lk_boot_status.fdt_status = 0;
    lk_boot_status.fdt_size = tree.total_size;
    lk_platform_puts("lk: bootloader FDT validated\n");
    struct lk_memory_range extra[8] = {
        {lk_boot_status.image_base, lk_boot_status.image_size},
        {address, tree.total_size},
    };
    lk_u32 extra_count = 2, platform_count = 0;
    lk_u64 start = 0, end = 0;
    int start_status = lk_fdt_chosen_u64(&tree, "linux,initrd-start", &start);
    int end_status = lk_fdt_chosen_u64(&tree, "linux,initrd-end", &end);
    if (start_status != -2 || end_status != -2) {
        if (start_status || end_status || start >= end) {
            lk_platform_puts("lk: invalid initrd bounds; memory plan refused\n");
            return;
        }
        lk_boot_status.initrd_start = start;
        lk_boot_status.initrd_end = end;
        extra[extra_count++] = (struct lk_memory_range){start, end - start};
        lk_platform_puts("lk: initrd located (not loaded)\n");
    }
    if (lk_platform_reserved(&tree, extra + extra_count, 8 - extra_count, &platform_count) ||
        platform_count > 8 - extra_count ||
        lk_device_memory_discover(&tree, extra, extra_count + platform_count, &memory_map)) {
        lk_platform_puts("lk: unsupported or invalid memory description\n");
        return;
    }
    lk_boot_status.memory_status = 0;
    lk_boot_status.ram_bytes = memory_map.total_ram;
    lk_boot_status.usable_bytes = memory_map.total_usable;
    lk_boot_status.reserved_ranges = memory_map.reserved_count;
    lk_boot_status.dynamic_requests = memory_map.dynamic_count;
    struct lk_memory_range candidate;
    if (!lk_device_memory_candidate(&memory_map, &candidate)) {
        lk_boot_status.candidate_base = candidate.base;
        lk_boot_status.candidate_size = candidate.size;
    }
    lk_platform_puts("lk: memory map planned (no allocation)\n");
}

_Noreturn void lk_main(lk_u64 x0, lk_u64 x1, lk_u64 x2, lk_u64 x3,
                      lk_u64 exception_level, lk_u64 sctlr)
{
    lk_boot_status.magic = 0x4c4b424f4f543031ULL;
    lk_boot_status.stage = LK_STAGE_ENTERED;
    lk_boot_status.args[0] = x0;
    lk_boot_status.args[1] = x1;
    lk_boot_status.args[2] = x2;
    lk_boot_status.args[3] = x3;
    lk_boot_status.exception_level = exception_level;
    lk_boot_status.sctlr = sctlr;
    lk_boot_status.image_base = (lk_uptr)__image_start;
    lk_boot_status.image_size = (lk_uptr)__image_end - (lk_uptr)__image_start;

    lk_platform_puts("lk: entered at ");
    lk_platform_puts(exception_level == 2 ? "EL2\n" : "EL1\n");
    /* Only inspect the boot-protocol DTB; do not allocate or load into its RAM. */
    inspect_fdt(x0);
    lk_boot_status.stage = LK_STAGE_WAITING_FOR_LOADER;
    lk_platform_puts("lk: awaiting XNU loader\n");
    lk_halt();
}

_Noreturn void lk_exception(lk_u64 esr, lk_u64 elr, lk_u64 far)
{
    lk_boot_status.esr = esr;
    lk_boot_status.elr = elr;
    lk_boot_status.far = far;
    lk_boot_status.stage = LK_STAGE_EXCEPTION;
    /* Do not access the console: the fault may have originated in its MMIO. */
    lk_halt();
}
