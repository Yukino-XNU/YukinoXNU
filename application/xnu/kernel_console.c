#include <lk/xnu_console.h>
#include <lk/xnu_trace.h>
#include <libsa/string.h>
#include <pexpert/device_tree.h>

static struct lk_framebuffer framebuffer;
static int prepared, ready, busy;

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
    /* Native vc's 32-bit path requires little-endian B,G,R,unused. */
    if (lk_simplefb_validate(&fb) ||
        (fb.format != LK_PIXEL_XRGB8888 && fb.format != LK_PIXEL_ARGB8888) ||
        yukino_display_prepare(map)) return -1;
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
    ready = 1;
    return 1;
}

int yukino_console_ready(void)
{
    return ready;
}

int yukino_console_present(void)
{
    if (!ready) return 0; /* Ordinary continuously scanned framebuffer. */
    if (busy) return -1;
    busy = 1;
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
    int status = yukino_display_present();
    busy = 0;
    return status;
}
