#include <lk/device.h>
#include <platform/bootinfo.h>

int lk_device_framebuffer(const struct lk_fdt *tree, struct lk_framebuffer *framebuffer)
{
    if (!framebuffer) return -1;
    struct lk_framebuffer candidate;
    int status = lk_simplefb_from_fdt(tree, &candidate);
    if (status) return status;
    struct mt6985_boot_framebuffer reserved;
    if (mt6985_boot_framebuffer(tree, &reserved)) return -1;
    /* The vendor tag is the reservation boundary, not enough to infer a mode.
     * Require explicit simplefb metadata inside this boot's vendor window.
     */
    if (candidate.base < reserved.base || candidate.size > reserved.size ||
        candidate.base - reserved.base > reserved.size - candidate.size) return -1;
    *framebuffer = candidate;
    return 0;
}
