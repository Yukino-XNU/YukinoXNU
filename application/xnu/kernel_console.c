#include <lk/xnu_console.h>
#include <lk/xnu_trace.h>
#include <libsa/string.h>
#include <pexpert/device_tree.h>
#include <machine/machine_routines.h>

static struct lk_fb_console console;
static struct lk_framebuffer framebuffer;
static void *pixels;
static int prepared, ready, busy, serial_ready, present_failed;

static void present(void *context)
{
    (void)context;
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
    if (!ready) yukino_trace_stage(0x38);
    int result = yukino_display_present();
    if (!ready) yukino_trace_values(0xfb, 0x38, (lk_u64)result, 0);
    if (result) {
        present_failed = 1;
        lk_simplefb_set_present(&console, NULL, NULL);
    }
}

int yukino_console_prepare(yukino_console_mapper map)
{
    if (prepared) return 1;
    DTEntry node; const void *value; unsigned size;
    struct lk_framebuffer fb = {0};
    if (SecureDTLookupEntry(NULL, "/yukino-framebuffer", &node) != kSuccess) return 0;
    if (!map || SecureDTGetProperty(node, "reg", &value, &size) != kSuccess || size != 16) return -1;
    memcpy(&fb.base, value, 8); memcpy(&fb.size, (const char *)value + 8, 8);
    const char *names[] = {"width", "height", "stride", "format"};
    lk_u32 fields[4];
    for (unsigned i = 0; i < 4; ++i) {
        if (SecureDTGetProperty(node, names[i], &value, &size) != kSuccess || size != 4) return -1;
        memcpy(&fields[i], value, 4);
    }
    fb.width = fields[0]; fb.height = fields[1]; fb.stride = fields[2]; fb.format = fields[3];
    if (lk_simplefb_validate(&fb)) return -1;
    pixels = map(fb.base, fb.size, 1);
    if (!pixels || yukino_display_prepare(map)) return -1;
    framebuffer = fb;
    prepared = 1;
    return 1;
}

int yukino_console_activate(void)
{
    if (ready) return 1;
    if (!prepared) return 0;
    yukino_trace_stage(0x30);
    if (yukino_display_activate(&framebuffer)) return -1;
    yukino_trace_stage(0x35);
    if (lk_simplefb_bind(&console, &framebuffer, pixels, framebuffer.size, 1)) return -1;
    yukino_trace_stage(0x36);
    lk_simplefb_set_present(&console, present, NULL);
    present_failed = 0;
    lk_simplefb_begin(&console);
    yukino_trace_stage(0x37);
    lk_simplefb_puts("YukinoXNU: XNU framebuffer console attached\n", &console);
    if (present_failed) return -1;
    ready = 1; /* Only expose this backend after a confirmed first submission. */
    return 1;
}

static void *map_io(lk_u64 base, lk_u64 size, int framebuffer_memory)
{
    return (void *)(framebuffer_memory ? ml_io_map_wcomb(base, size) : ml_io_map(base, size));
}

int yukino_console_probe(void)
{
    if (!ready && (yukino_console_prepare(map_io) != 1 || yukino_console_activate() != 1)) return 0;
    serial_ready = 1;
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

void yukino_console_early_putc(unsigned char ch)
{
    if (!serial_ready) yukino_console_putc(ch);
}

int yukino_console_stage(unsigned stage)
{
    if (!ready) return 0;
    static const char hex[] = "0123456789abcdef";
    const char *prefix = "YukinoXNU: XNU VM stage=";
    while (*prefix) yukino_console_putc((unsigned char)*prefix++);
    yukino_console_putc(hex[(stage >> 4) & 15]);
    yukino_console_putc(hex[stage & 15]);
    yukino_console_putc('\n');
    return 1;
}
