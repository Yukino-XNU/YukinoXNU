#include <lk/platform.h>
#include <lk/hardware.h>
#include <platform/bootinfo.h>
#ifdef LK_DIAGNOSTIC_WATCHDOG
#include <platform/watchdog.h>
#include <lk/log.h>
#endif

void lk_platform_puts(const char *text)
{
    /* UART/framebuffer addresses and handoff state still require board evidence. */
    (void)text;
}

int lk_platform_reserved(const struct lk_fdt *tree, struct lk_memory_range *ranges,
                          lk_u32 capacity, lk_u32 *count)
{
    if (!ranges || !capacity || !count) return -1;
    *count = 0;
    struct mt6985_boot_framebuffer info;
    int status = mt6985_boot_framebuffer(tree, &info);
    if (status) return status;
    ranges[0] = (struct lk_memory_range){info.base, info.size};
    *count = 1;
    return 0;
}

#ifdef LK_DIAGNOSTIC_WATCHDOG
void lk_platform_watchdog_diagnostic(const struct lk_fdt *tree)
{
    struct lk_memory_range resource;
    if (mt6985_watchdog_resource(tree, &resource)) {
        lk_puts("YukinoXNU: AP watchdog resource refused\n");
        return;
    }
    /* Persist the attempt before touching MMIO so an access fault is visible. */
    lk_puts("YukinoXNU: AP watchdog diagnostic probe\n");
    lk_u32 before = 0, after = 0;
    int status = mt6985_watchdog_stop((volatile void *)(lk_uptr)resource.base,
                                     resource.size, &before, &after);
    lk_log_write("YukinoXNU: AP watchdog mode before="); lk_log_hex(before);
    lk_log_write(" after="); lk_log_hex(after); lk_log_write("\n");
    lk_puts(status ? "YukinoXNU: AP watchdog stop not confirmed\n" :
                     "YukinoXNU: AP watchdog disabled for diagnostic wait\n");
}
#endif

void lk_platform_hardware_layout(struct lk_hardware_layout *layout)
{
    /* MT6985 register map. Values are sampled by shared application code;
     * neither corot's FDT CPU list nor its RAM/rank-size properties are used.
     */
    *layout = (struct lk_hardware_layout){
        .cpu_kind = LK_HW_CPU_DSU110,
        .dram_kind = LK_HW_DRAM_MTK_EMI_V2,
        .emi_central = 0x10219000,
        .emi_channels = {0x10235000, 0x10245000, 0x10255000, 0x10265000},
    };
}
