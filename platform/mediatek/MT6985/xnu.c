#include <platform/xnu.h>
#include <lk/fdt.h>

int mt6985_xnu_resources(const struct lk_fdt *tree, struct lk_xnu_io *io)
{
    if (!io) return -1;
    *io = (struct lk_xnu_io){0};
    struct lk_memory_range reg[2]; lk_u32 count;
    if (!tree || lk_fdt_root_resources(tree, "arm,gic-v3", 0x0c400000, reg, 2, &count) ||
        count != 2 || reg[0].size != 0x40000 ||
        reg[1].base != 0x0c440000 || reg[1].size != 0x200000) return -1;
    /* Captured corot FDT identifies MT6985 GICD/GICR resources. This only
     * publishes the controller window; it neither probes nor reconfigures it.
     * No PL011 node: MT6985's UARTs are not compatible with that interface. */
    *io = (struct lk_xnu_io){.soc = {0x0c400000, 0x240000}, .gicd = reg[0], .gicr = reg[1]};
    return 0;
}
