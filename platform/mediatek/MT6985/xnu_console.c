#include <lk/xnu_console.h>
#include <platform/display.h>
#include <kern/misc_protos.h>
#include <libsa/string.h>
#include <pexpert/device_tree.h>
#include <pexpert/arm/protos.h>
#include <machine/machine_routines.h>

static struct mt6985_display_scanout scanout;

int yukino_display_init(const struct lk_framebuffer *fb)
{
    DTEntry node; const void *value; unsigned size;
    if (SecureDTLookupEntry(NULL, "/yukino-framebuffer", &node) != kSuccess ||
        SecureDTGetProperty(node, "compatible", &value, &size) != kSuccess ||
        size != sizeof("mediatek,mt6985-inherited-display") ||
        memcmp(value, "mediatek,mt6985-inherited-display", size) ||
        SecureDTGetProperty(node, "display-reg", &value, &size) != kSuccess || size != 112) return -1;
    struct lk_memory_range banks[7];
    memcpy(banks, value, sizeof(banks));
    const lk_u64 expected[] = {0x14402000, 0x1400d000, 0x14001000,
        0x14401000, 0x14201000, 0x14601000, 0x14602000};
    volatile lk_u32 *mapped[7];
    for (unsigned i = 0; i < 7; ++i) {
        if (banks[i].base != expected[i] || banks[i].size != 0x1000) return -1;
        mapped[i] = (volatile lk_u32 *)ml_io_map(banks[i].base, banks[i].size);
        if (!mapped[i]) return -1;
    }
    const struct mt6985_display_view view = {mapped[0], mapped[1], mapped[2],
        mapped[3], mapped[4], mapped[5], mapped[6]};
    const struct lk_memory_range reservation = {fb->base, fb->size};
    struct lk_framebuffer actual;
    if (mt6985_display_capture(&view, &reservation, &scanout)) return -1;
    actual = scanout.framebuffer;
    if (actual.width != fb->width && mt6985_display_canvas(&scanout, fb->width, fb->height, &actual)) return -1;
    if (actual.base != fb->base || actual.width != fb->width || actual.height != fb->height ||
        actual.stride != fb->stride || actual.format != fb->format) return -1;
    return 0;
}

int yukino_display_present(void)
{
    return mt6985_display_present(&scanout);
}
