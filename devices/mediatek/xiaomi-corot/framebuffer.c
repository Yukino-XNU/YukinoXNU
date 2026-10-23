#include <lk/device.h>
#include <platform/bootinfo.h>
#ifdef LK_DIAGNOSTIC_DISPLAY
#include <platform/display.h>
#include <lk/log.h>
#endif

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

#ifdef LK_DIAGNOSTIC_DISPLAY
static struct mt6985_display_scanout scanout;

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

int lk_device_framebuffer_handoff(const struct lk_fdt *tree, struct lk_framebuffer *framebuffer)
{
    scanout.valid = 0;
    struct mt6985_boot_framebuffer info;
    struct mt6985_display_resources resources;
    if (!framebuffer || mt6985_boot_framebuffer(tree, &info) || info.panel_flags != 0x10001 ||
        !equal(info.panel_name, "m12_42_02_0a_dsc_cmd_lcm_drv") ||
        mt6985_display_resources(tree, &resources)) return -3;
    struct mt6985_display_view view = {
        .ovl = (volatile lk_u32 *)(lk_uptr)resources.ovl.base,
        .dsi = (volatile lk_u32 *)(lk_uptr)resources.dsi.base,
        .mutex = (volatile lk_u32 *)(lk_uptr)resources.mutex.base,
        .ovl_mutex = (volatile lk_u32 *)(lk_uptr)resources.ovl_mutex.base,
    };
    struct lk_memory_range reservation = {info.base, info.size};
    lk_puts("YukinoXNU: probing inherited MT6985 display\n");
    int status = mt6985_display_capture(&view, &reservation, &scanout);
    lk_log_write("YukinoXNU: display handoff registers:");
    for (lk_u32 i = 0; i < 25; ++i) { lk_log_write(" "); lk_log_hex(scanout.raw[i]); }
    lk_log_write("\n");
    if (!status && (scanout.framebuffer.width != 1220 || scanout.framebuffer.height != 2712)) status = -3;
    if (status) { scanout.valid = 0; return status; }
    *framebuffer = scanout.framebuffer;
    lk_log_write("YukinoXNU: inherited framebuffer base="); lk_log_hex(framebuffer->base);
    lk_log_write(" stride="); lk_log_hex(framebuffer->stride);
    lk_log_write(" format="); lk_log_hex(framebuffer->format);
    lk_log_write(" mutex="); lk_log_hex(scanout.mutex_id); lk_log_write("\n");
    return 0;
}

int lk_device_framebuffer_present(void)
{
    return mt6985_display_present(&scanout);
}
#endif
