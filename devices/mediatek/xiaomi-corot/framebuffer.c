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
    struct lk_memory_range outer = {reserved.base, reserved.size};
    struct lk_memory_range inner = {candidate.base, candidate.size};
    if (!lk_memory_range_contains(&outer, &inner)) return -1;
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
    if (!framebuffer) return -3;
    int status = mt6985_boot_framebuffer(tree, &info);
    lk_debug_event("display.vendor_tag.status", (lk_u64)status);
    if (status) return -3;
    lk_debug_event("display.vendor_tag.base", info.base);
    lk_debug_event("display.vendor_tag.size", info.size);
    lk_debug_event("display.vendor_tag.flags", info.panel_flags);
    if (info.panel_flags != 0x10001 || !equal(info.panel_name, "m12_42_02_0a_dsc_cmd_lcm_drv")) {
        lk_puts("YukinoXNU: display panel profile refused\n"); return -3;
    }
    status = mt6985_display_resources(tree, &resources);
    lk_debug_event("display.resources.status", (lk_u64)status);
    if (status) { lk_puts("YukinoXNU: display FDT resources refused\n"); return -3; }
    struct mt6985_display_view view = {
        .ovl = (volatile lk_u32 *)(lk_uptr)resources.ovl.base,
        .dsi = (volatile lk_u32 *)(lk_uptr)resources.dsi.base,
        .mutex = (volatile lk_u32 *)(lk_uptr)resources.mutex.base,
        .ovl_mutex = (volatile lk_u32 *)(lk_uptr)resources.ovl_mutex.base,
        .side_mutex = (volatile lk_u32 *)(lk_uptr)resources.side_mutex.base,
        .side_ovl_mutex = (volatile lk_u32 *)(lk_uptr)resources.side_ovl_mutex.base,
        .side_ovl = resources.side_ovl.base ? (volatile lk_u32 *)(lk_uptr)resources.side_ovl.base : 0,
    };
    struct lk_memory_range reservation = {info.base, info.size};
    lk_puts("YukinoXNU: probing inherited MT6985 display\n");
    status = mt6985_display_capture(&view, &reservation, &scanout);
    /* Physical panel width is 1220; the verified boot path feeds it a
     * 629-pixel OVL ROI through the inherited processing/DSC chain.
     * Keep input geometry and stride from hardware, not panel dimensions.
     */
    if (!status && ((scanout.framebuffer.width != 1220 && scanout.framebuffer.width != 629) ||
                    scanout.framebuffer.height != 2712)) {
        lk_puts("YukinoXNU: display geometry differs from corot panel\n");
        scanout.valid = 0; return -3;
    }
    if (status) {
#ifdef LK_DEBUG
        mt6985_display_debug_dump(&view);
#endif
        lk_puts("YukinoXNU: display refused: ");
        lk_puts(mt6985_display_refusal_name(scanout.refusal)); lk_puts("\n");
        lk_debug_event("display.refusal", scanout.refusal);
        scanout.valid = 0; return status;
    }
    *framebuffer = scanout.framebuffer;
    struct lk_framebuffer canvas;
    int canvas_status = mt6985_display_canvas(&scanout,1220,2712,&canvas);
    lk_debug_event("display.canvas.status",(lk_u64)canvas_status);
    lk_debug_event("display.source.width",scanout.framebuffer.width);
    if (!canvas_status) *framebuffer = canvas;
    if (scanout.canvas_valid) lk_puts("YukinoXNU: shared framebuffer canvas enabled\n");
    lk_log_write("YukinoXNU: inherited framebuffer base="); lk_log_hex(framebuffer->base);
    lk_log_write(" width="); lk_log_hex(framebuffer->width);
    lk_log_write(" height="); lk_log_hex(framebuffer->height);
    lk_log_write(" stride="); lk_log_hex(framebuffer->stride);
    lk_log_write(" format="); lk_log_hex(framebuffer->format);
    lk_log_write(" layer="); lk_log_hex(scanout.layer);
    lk_log_write(" mutex="); lk_log_hex(scanout.mutex_id); lk_log_write("\n");
    lk_debug_event("display.companion_pipe", scanout.side_active);
    return 0;
}

int lk_device_framebuffer_present(void)
{
    int status = mt6985_display_present(&scanout);
    if (status) {
        lk_log_write("YukinoXNU: display submission refused: ");
        lk_log_write(mt6985_display_refusal_name(scanout.refusal)); lk_log_write("\n");
    }
    return status;
}

void lk_device_framebuffer_diagnostics(void)
{
#ifdef LK_DEBUG
    if (scanout.valid) {
        lk_debug_event("display.post_console_dump", 1);
        mt6985_display_debug_dump(&scanout.view);
        mt6985_display_debug_submission(&scanout);
    }
#endif
}
#endif
