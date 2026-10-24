#include <lk/xnu_console.h>
#include <kern/misc_protos.h>
#include <libsa/string.h>
#include <pexpert/device_tree.h>
#include <pexpert/arm/protos.h>
#include <machine/machine_routines.h>

static struct lk_fb_console console;
static int probed, ready, busy;

static void present(void *context)
{
    (void)context;
    __asm__ volatile("dsb sy" ::: "memory");
    if (yukino_display_present()) lk_simplefb_set_present(&console, NULL, NULL);
}

int yukino_console_probe(void)
{
    if (probed) return ready;
    probed = 1;
    DTEntry node; const void *value; unsigned size;
    struct lk_framebuffer fb = {0};
    if (SecureDTLookupEntry(NULL, "/yukino-framebuffer", &node) != kSuccess) return 0;
    if (SecureDTGetProperty(node, "reg", &value, &size) != kSuccess || size != 16) return 0;
    memcpy(&fb.base, value, 8); memcpy(&fb.size, (const char *)value + 8, 8);
    const char *names[] = {"width", "height", "stride", "format"};
    lk_u32 fields[4];
    for (unsigned i = 0; i < 4; ++i) {
        if (SecureDTGetProperty(node, names[i], &value, &size) != kSuccess || size != 4) return 0;
        memcpy(&fields[i], value, 4);
    }
    fb.width = fields[0]; fb.height = fields[1]; fb.stride = fields[2]; fb.format = fields[3];
    if (lk_simplefb_validate(&fb) || yukino_display_init(&fb)) return 0;
    void *pixels = (void *)ml_io_map_wcomb(fb.base, fb.size);
    if (!pixels || lk_simplefb_bind(&console, &fb, pixels, fb.size, 1)) return 0;
    lk_simplefb_set_present(&console, present, NULL);
    ready = 1;
    lk_simplefb_begin(&console);
    lk_simplefb_puts("YukinoXNU: XNU framebuffer console attached\n", &console);
    return 1;
}

void yukino_console_putc(unsigned char ch)
{
    /* Boot-only single CPU. Reentrant panic output must never deadlock. */
    if (!ready || busy) return;
    busy = 1;
    char text[] = {(char)ch, 0};
    lk_simplefb_puts(text, &console);
    busy = 0;
}
