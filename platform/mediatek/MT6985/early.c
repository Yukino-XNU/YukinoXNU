#include <lk/platform.h>
#include <platform/bootinfo.h>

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
