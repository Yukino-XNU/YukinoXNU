#pragma once

#include <lk/fdt.h>

enum lk_pixel_format {
    LK_PIXEL_XRGB8888 = 1, LK_PIXEL_ARGB8888,
    LK_PIXEL_XBGR8888, LK_PIXEL_ABGR8888, LK_PIXEL_RGB565,
    LK_PIXEL_RGBA8888, LK_PIXEL_BGRA8888,
};

struct lk_framebuffer {
    lk_u64 base, size;
    lk_u32 width, height, stride;
    enum lk_pixel_format format;
};

struct lk_fb_console {
    struct lk_framebuffer framebuffer;
    volatile unsigned char *pixels;
    lk_u32 column, row, columns, rows, scale;
    void (*present)(void *context);
    void *present_context;
    int dirty;
    lk_u32 clear_from;
};

/* Metadata only. Supports one enabled /chosen/framebuffer@... with direct reg.
 * No clock, regulator, display-controller or panel initialization is performed.
 * Returns -2 when absent, -3 for unsupported metadata, -1 for invalid metadata.
 */
int lk_simplefb_from_fdt(const struct lk_fdt *tree, struct lk_framebuffer *framebuffer);
int lk_simplefb_validate(const struct lk_framebuffer *framebuffer);
/* Describe one shared linear canvas fed to two horizontal scanout windows.
 * Windows may overlap. Geometry, format, stride and source address offsets
 * must agree; no controller registers or pixels are changed.
 */
int lk_simplefb_join_horizontal(const struct lk_framebuffer *left,
                                const struct lk_framebuffer *right,
                                lk_u32 width, struct lk_framebuffer *canvas);

/* Bind an already mapped scanout buffer without writing it. Caller establishes
 * ownership, address mapping, display scanout and cache visibility beforehand.
 */
int lk_simplefb_bind(struct lk_fb_console *console, const struct lk_framebuffer *framebuffer,
                     void *mapping, lk_u64 mapping_size, lk_u32 scale);
void lk_simplefb_clear(struct lk_fb_console *console);
/* First-paint startup: clear the top text row, publish its first output, then
 * clear the remaining background without erasing the visible banner. Normal
 * puts/flush completes this one-time initialization; bind still writes nothing.
 */
void lk_simplefb_begin(struct lk_fb_console *console);
/* Optional command-panel update. Called for each puts, line or soft wrap;
 * ordinary continuously scanned simplefb needs no callback. Set before begin.
 * Callback must not call the console. Each puts publishes its final fragment
 * immediately, including text without a newline; flush also publishes clears.
 */
void lk_simplefb_set_present(struct lk_fb_console *console,
                             void (*present)(void *), void *context);
void lk_simplefb_flush(struct lk_fb_console *console);
/* Suitable for lk_log_attach; single CPU, no allocation. Full screen scrolls
 * upward by one text row; it is never cleared between log messages.
 */
void lk_simplefb_puts(const char *text, void *context) __attribute__((visibility("hidden")));
