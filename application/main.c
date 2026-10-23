#include <lk/boot.h>
#include <lk/fdt.h>
#include <lk/platform.h>

extern char __image_start[] __attribute__((visibility("hidden")));
extern char __image_end[] __attribute__((visibility("hidden")));

volatile struct lk_boot_status lk_boot_status;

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
    if (!address || (address & 7) ||
        lk_fdt_open((const void *)(lk_uptr)address, LK_FDT_MAX_SIZE, &tree)) {
        lk_platform_puts("lk: invalid bootloader FDT\n");
        return;
    }
    lk_boot_status.fdt_status = 0;
    lk_boot_status.fdt_size = tree.total_size;
    lk_platform_puts("lk: bootloader FDT validated\n");
    lk_u64 start, end;
    if (!lk_fdt_chosen_u64(&tree, "linux,initrd-start", &start) &&
        !lk_fdt_chosen_u64(&tree, "linux,initrd-end", &end) && start < end) {
        lk_boot_status.initrd_start = start;
        lk_boot_status.initrd_end = end;
        lk_platform_puts("lk: initrd located (not loaded)\n");
    }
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
