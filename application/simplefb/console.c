#include <lk/simplefb.h>
#include <lk/font.h>

static lk_u32 pixel_bytes(enum lk_pixel_format format)
{
    return format == LK_PIXEL_RGB565 ? 2 : 4;
}

int lk_simplefb_validate(const struct lk_framebuffer *fb)
{
    if (!fb || fb->format < LK_PIXEL_XRGB8888 || fb->format > LK_PIXEL_BGRA8888 ||
        !fb->base || !fb->size || fb->size > ~(lk_u64)0 - fb->base ||
        fb->width < LK_FONT_WIDTH || fb->height < LK_FONT_HEIGHT || fb->width > 8192 || fb->height > 8192 ||
        fb->stride > 1024 * 1024 || fb->size > 256ULL * 1024 * 1024 ||
        fb->stride < fb->width * pixel_bytes(fb->format) ||
        (lk_u64)fb->stride * fb->height > fb->size) return -1;
    return 0;
}

int lk_simplefb_bind(struct lk_fb_console *console, const struct lk_framebuffer *fb,
                     void *mapping, lk_u64 mapping_size, lk_u32 scale)
{
    if (!console) return -1;
    console->pixels = 0;
    if (lk_simplefb_validate(fb) || !mapping || !scale || scale > 4 ||
        fb->width < LK_FONT_WIDTH * scale || fb->height < LK_FONT_HEIGHT * scale ||
        (lk_u64)fb->stride * fb->height > mapping_size ||
        (lk_u64)fb->stride * fb->height > ~(lk_uptr)0 - (lk_uptr)mapping) return -1;
    console->framebuffer = *fb;
    console->pixels = mapping;
    console->column = console->row = 0;
    console->scale = scale;
    console->columns = fb->width / (LK_FONT_WIDTH * scale);
    console->rows = fb->height / (LK_FONT_HEIGHT * scale);
    return 0;
}

static void pixel(struct lk_fb_console *console, lk_u32 x, lk_u32 y, lk_u32 rgb)
{
    enum lk_pixel_format format = console->framebuffer.format;
    lk_u32 bytes = pixel_bytes(format), value;
    if (format == LK_PIXEL_RGB565) {
        value = ((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x7e0) | ((rgb >> 3) & 0x1f);
    } else if (format == LK_PIXEL_XBGR8888 || format == LK_PIXEL_ABGR8888) {
        value = 0xff000000U | ((rgb & 255) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 255);
    } else if (format == LK_PIXEL_RGBA8888) {
        value = (rgb << 8) | 255;
    } else if (format == LK_PIXEL_BGRA8888) {
        value = ((rgb & 255) << 24) | ((rgb & 0xff00) << 8) | ((rgb >> 16) << 8) | 255;
    } else {
        value = 0xff000000U | rgb;
    }
    lk_u64 offset = (lk_u64)y * console->framebuffer.stride + x * bytes;
    for (lk_u32 i = 0; i < bytes; ++i) console->pixels[offset + i] = value >> (8 * i);
}

static void clear_rows(struct lk_fb_console *console, lk_u32 first, lk_u32 end)
{
    for (lk_u32 y = first; y < end; ++y) {
        for (lk_u32 x = 0; x < console->framebuffer.width; ++x) pixel(console, x, y, 0x101820);
    }
}

void lk_simplefb_clear(struct lk_fb_console *console)
{
    if (!console || !console->pixels) return;
    clear_rows(console, 0, console->framebuffer.height);
    console->column = console->row = 0;
}

static void newline(struct lk_fb_console *console)
{
    console->column = 0;
    if (++console->row < console->rows) return;
    lk_u32 line = LK_FONT_HEIGHT * console->scale, end = console->rows * line;
    lk_u32 width_bytes = console->framebuffer.width * pixel_bytes(console->framebuffer.format);
    for (lk_u32 y = 0; y < end - line; ++y) {
        for (lk_u32 x = 0; x < width_bytes; ++x) {
            console->pixels[(lk_u64)y * console->framebuffer.stride + x] =
                console->pixels[(lk_u64)(y + line) * console->framebuffer.stride + x];
        }
    }
    clear_rows(console, end - line, end);
    console->row = console->rows - 1;
}

void lk_simplefb_puts(const char *text, void *context)
{
    struct lk_fb_console *console = context;
    if (!text || !console || !console->pixels) return;
    while (*text) {
        unsigned char ch = *text++;
        if (ch == '\n') { newline(console); continue; }
        if (ch == '\r') { console->column = 0; continue; }
        if (ch == '\t') {
            lk_u32 spaces = 4 - console->column % 4;
            while (spaces--) lk_simplefb_puts(" ", context);
            continue;
        }
        if (ch < 32 || ch > 126) ch = '?';
        if (console->column == console->columns) newline(console);
        for (lk_u32 y = 0; y < LK_FONT_HEIGHT * console->scale; ++y) {
            for (lk_u32 x = 0; x < LK_FONT_WIDTH * console->scale; ++x) {
                lk_u32 gx = x / console->scale, gy = y / console->scale;
                int foreground = lk_font_8x16[ch - 32][gy] & (0x80U >> gx);
                pixel(console, console->column * LK_FONT_WIDTH * console->scale + x,
                      console->row * LK_FONT_HEIGHT * console->scale + y, foreground ? 0xffffff : 0x101820);
            }
        }
        ++console->column;
    }
}
