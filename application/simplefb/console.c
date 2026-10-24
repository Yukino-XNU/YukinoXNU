#include <lk/simplefb.h>
#include <lk/font.h>

static lk_u32 pixel_bytes(enum lk_pixel_format format)
{
    return format == LK_PIXEL_RGB565 ? 2 : 4;
}

static lk_u32 glyph_color(lk_u32 coverage)
{
    /* White glyphs over the console's fixed background. No destination read
     * or RGB subpixel assumptions; all pixel formats share this blend.
     */
    lk_u32 red = 0x10 + ((255 - 0x10) * coverage + 127) / 255;
    lk_u32 green = 0x18 + ((255 - 0x18) * coverage + 127) / 255;
    lk_u32 blue = 0x20 + ((255 - 0x20) * coverage + 127) / 255;
    return red << 16 | green << 8 | blue;
}

static lk_u32 pack_color(enum lk_pixel_format format, lk_u32 rgb)
{
    if (format == LK_PIXEL_RGB565)
        return ((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x7e0) | ((rgb >> 3) & 0x1f);
    if (format == LK_PIXEL_XBGR8888 || format == LK_PIXEL_ABGR8888)
        return 0xff000000U | ((rgb & 255) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 255);
    if (format == LK_PIXEL_RGBA8888) return (rgb << 8) | 255;
    if (format == LK_PIXEL_BGRA8888)
        return ((rgb & 255) << 24) | ((rgb & 0xff00) << 8) | ((rgb >> 16) << 8) | 255;
    return 0xff000000U | rgb;
}

static lk_u64 clock_now(struct lk_fb_console *console)
{
    return console->ticks ? console->ticks() : 0;
}

void lk_simplefb_set_clock(struct lk_fb_console *console, lk_u64 (*ticks)(void))
{
    if (console) console->ticks = ticks;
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
    console->present = 0;
    console->present_context = 0;
    console->dirty = 0;
    console->clear_from = 0;
    console->ticks = 0;
    console->glyph_cache = 0;
    console->stats = (struct lk_fb_stats){0};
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
    for (lk_u32 i = 0; i < 256; ++i) console->palette[i] = pack_color(fb->format, glyph_color(i));
    return 0;
}

static void store_pixel(volatile unsigned char *p, lk_u32 bytes, lk_u32 value)
{
    if (bytes == 4 && !((lk_uptr)p & 3)) *(volatile lk_u32 *)p = value;
    else if (bytes == 2 && !((lk_uptr)p & 1)) *(volatile unsigned short *)p = (unsigned short)value;
    else for (lk_u32 i = 0; i < bytes; ++i) p[i] = (unsigned char)(value >> (8 * i));
}

int lk_simplefb_set_glyph_cache(struct lk_fb_console *console, struct lk_fb_glyph_cache *cache)
{
    if (!console) return -1;
    console->glyph_cache = 0;
    if (!cache) return 0;
    if (!console->pixels || console->scale != 1 || ((lk_uptr)cache & 7) ||
        sizeof(*cache) > ~(lk_uptr)0 - (lk_uptr)cache) return -1;
    lk_uptr begin = (lk_uptr)cache, end = begin + sizeof(*cache);
    lk_uptr pixels = (lk_uptr)console->pixels;
    lk_u64 size = (lk_u64)console->framebuffer.stride * console->framebuffer.height;
    if (begin < pixels + size && pixels < end) return -1;
    for (lk_u32 i = 0; i < 95; ++i) cache->ready[i] = 0;
    console->glyph_cache = cache;
    return 0;
}

static void cached_glyph(struct lk_fb_console *console, unsigned char ch,
                          volatile unsigned char *origin, lk_u32 bytes)
{
    struct lk_fb_glyph_cache *cache = console->glyph_cache;
    lk_u32 glyph = ch - 32;
    if (!cache->ready[glyph]) {
        for (lk_u32 y = 0; y < LK_FONT_HEIGHT; ++y) {
            for (lk_u32 x = 0; x < LK_FONT_WIDTH; x += 2) {
                lk_u64 low = console->palette[lk_font_alpha[glyph][y][x]];
                lk_u64 high = x + 1 < LK_FONT_WIDTH ? console->palette[lk_font_alpha[glyph][y][x + 1]] : 0;
                cache->words[glyph][y][x / 2] = low | high << 32;
            }
        }
        cache->ready[glyph] = 1;
    }
    for (lk_u32 y = 0; y < LK_FONT_HEIGHT; ++y) {
        volatile unsigned char *p = origin + (lk_u64)y * console->framebuffer.stride;
        const lk_u64 *row = cache->words[glyph][y];
        if (bytes == 4 && !((lk_uptr)p & 3)) {
            lk_u32 x = 0;
            if ((lk_uptr)p & 7) {
                lk_u64 previous = row[0];
                *(volatile lk_u32 *)p = (lk_u32)previous;
                x = 1;
                for (; x + 1 < LK_FONT_WIDTH; x += 2) {
                    lk_u64 next = row[(x + 1) / 2];
                    *(volatile lk_u64 *)(p + x * 4) = previous >> 32 | next << 32;
                    previous = next;
                }
            } else {
                for (; x + 1 < LK_FONT_WIDTH; x += 2)
                    *(volatile lk_u64 *)(p + x * 4) = row[x / 2];
            }
            if (x < LK_FONT_WIDTH) *(volatile lk_u32 *)(p + x * 4) = (lk_u32)(row[x / 2] >> ((x & 1) * 32));
        } else {
            /* RGB565, odd stride and unaligned mappings retain narrow stores. */
            for (lk_u32 x = 0; x < LK_FONT_WIDTH; ++x)
                store_pixel(p + x * bytes, bytes, (lk_u32)(row[x / 2] >> ((x & 1) * 32)));
        }
    }
}

static void fill_words(volatile lk_u64 *pixels, lk_u64 value, lk_u64 count)
{
#if defined(__aarch64__)
    lk_u64 blocks = count / 16;
    if (blocks) {
        /* Eight aligned pairs per 128 bytes, without SIMD/cache assumptions.
         * Both pointer and counter are early-clobber: value must remain in
         * a separate register throughout the loop. No writes past count.
         */
        __asm__ volatile(
            "1: stp %[value], %[value], [%[pixels], #0]\n"
            "stp %[value], %[value], [%[pixels], #16]\n"
            "stp %[value], %[value], [%[pixels], #32]\n"
            "stp %[value], %[value], [%[pixels], #48]\n"
            "stp %[value], %[value], [%[pixels], #64]\n"
            "stp %[value], %[value], [%[pixels], #80]\n"
            "stp %[value], %[value], [%[pixels], #96]\n"
            "stp %[value], %[value], [%[pixels], #112]\n"
            "add %[pixels], %[pixels], #128\n"
            "subs %[blocks], %[blocks], #1\n"
            "b.ne 1b\n"
            : [pixels] "+&r"(pixels), [blocks] "+&r"(blocks)
            : [value] "r"(value) : "cc", "memory");
    }
    count &= 15;
#endif
    while (count--) *pixels++ = value;
}

static void fill_pixels(volatile unsigned char *pixels, lk_u64 size,
                         lk_u32 bytes, lk_u32 value, lk_u64 wide)
{
    if (!((lk_uptr)pixels & (bytes - 1))) {
        while (size && ((lk_uptr)pixels & 7)) {
            store_pixel(pixels, bytes, value);
            pixels += bytes; size -= bytes;
        }
        lk_u64 words = size / 8;
        fill_words((volatile lk_u64 *)pixels, wide, words);
        pixels += words * 8; size -= words * 8;
    }
    while (size) {
        store_pixel(pixels, bytes, value);
        pixels += bytes; size -= bytes;
    }
}

static void clear_rows(struct lk_fb_console *console, lk_u32 first, lk_u32 end)
{
    lk_u64 begin = clock_now(console);
    lk_u32 bytes = pixel_bytes(console->framebuffer.format);
    lk_u32 value = pack_color(console->framebuffer.format, 0x101820);
    lk_u64 wide = bytes == 2 ? (lk_u64)value * 0x0001000100010001ULL :
                              (lk_u64)value << 32 | value;
    lk_u32 width = console->framebuffer.width * bytes;
    volatile unsigned char *pixels = console->pixels + (lk_u64)first * console->framebuffer.stride;
    if (console->framebuffer.stride == width)
        fill_pixels(pixels, (lk_u64)(end - first) * width, bytes, value, wide);
    else
        for (lk_u32 y = first; y < end; ++y, pixels += console->framebuffer.stride)
            fill_pixels(pixels, width, bytes, value, wide);
    console->dirty = 1;
    console->stats.clear_ticks += clock_now(console) - begin;
}

void lk_simplefb_set_present(struct lk_fb_console *console,
                             void (*present)(void *), void *context)
{
    if (!console) return;
    console->present = present;
    console->present_context = context;
}

void lk_simplefb_flush(struct lk_fb_console *console)
{
    if (!console || !console->pixels || !console->dirty) return;
    console->dirty = 0;
    if (console->present) {
        lk_u64 begin = clock_now(console);
        console->present(console->present_context);
        console->stats.present_ticks += clock_now(console) - begin;
        ++console->stats.present_calls;
    }
    if (console->clear_from) {
        lk_u32 first = console->clear_from;
        console->clear_from = 0;
        clear_rows(console, first, console->framebuffer.height);
    }
}

void lk_simplefb_clear(struct lk_fb_console *console)
{
    if (!console || !console->pixels) return;
    console->clear_from = 0;
    clear_rows(console, 0, console->framebuffer.height);
    console->column = console->row = 0;
}

void lk_simplefb_begin(struct lk_fb_console *console)
{
    if (!console || !console->pixels) return;
    lk_u32 line = LK_FONT_HEIGHT * console->scale;
    console->column = console->row = 0;
    clear_rows(console, 0, line);
    console->clear_from = line < console->framebuffer.height ? line : 0;
}

static void newline(struct lk_fb_console *console)
{
    console->column = 0;
    if (++console->row < console->rows) { lk_simplefb_flush(console); return; }
    lk_u64 begin = clock_now(console);
    lk_u32 line = LK_FONT_HEIGHT * console->scale, end = console->rows * line;
    lk_u32 width_bytes = console->framebuffer.width * pixel_bytes(console->framebuffer.format);
    for (lk_u32 y = 0; y < end - line; ++y) {
        volatile unsigned char *to = console->pixels + (lk_u64)y * console->framebuffer.stride;
        volatile unsigned char *from = to + (lk_u64)line * console->framebuffer.stride;
        lk_u32 x = 0;
        /* Forward copy is safe for upward scrolling. Never copy row padding. */
        if (!(((lk_uptr)to | (lk_uptr)from) & 7))
            for (; x + 8 <= width_bytes; x += 8)
                *(volatile lk_u64 *)(to + x) = *(volatile lk_u64 *)(from + x);
        for (; x < width_bytes; ++x) to[x] = from[x];
    }
    console->stats.scroll_ticks += clock_now(console) - begin;
    clear_rows(console, end - line, end);
    console->row = console->rows - 1;
    lk_simplefb_flush(console);
}

static void render_text(const char *text, struct lk_fb_console *console)
{
    while (*text) {
        unsigned char ch = *text++;
        if (ch == '\n') { newline(console); continue; }
        if (ch == '\r') { console->column = 0; continue; }
        if (ch == '\t') {
            lk_u32 spaces = 4 - console->column % 4;
            while (spaces--) render_text(" ", console);
            continue;
        }
        if (ch < 32 || ch > 126) ch = '?';
        if (console->column == console->columns) newline(console);
        lk_u32 bytes = pixel_bytes(console->framebuffer.format);
        lk_u32 width = LK_FONT_WIDTH * console->scale, height = LK_FONT_HEIGHT * console->scale;
        volatile unsigned char *origin = console->pixels +
            (lk_u64)console->row * height * console->framebuffer.stride + console->column * width * bytes;
        if (console->glyph_cache) cached_glyph(console, ch, origin, bytes);
        else if (console->scale == 1) {
            /* Native glyphs: no per-pixel division, blending, format switch or
             * repeated address multiplication in the common boot-console path.
             */
            for (lk_u32 y = 0; y < LK_FONT_HEIGHT; ++y) {
                volatile unsigned char *p = origin + (lk_u64)y * console->framebuffer.stride;
                for (lk_u32 x = 0; x < LK_FONT_WIDTH; ++x, p += bytes)
                    store_pixel(p, bytes, console->palette[lk_font_alpha[ch - 32][y][x]]);
            }
        } else {
            for (lk_u32 y = 0; y < height; ++y) {
                volatile unsigned char *p = origin + (lk_u64)y * console->framebuffer.stride;
                for (lk_u32 x = 0; x < width; ++x, p += bytes)
                    store_pixel(p, bytes, console->palette[lk_font_alpha[ch - 32][y / console->scale][x / console->scale]]);
            }
        }
        console->dirty = 1;
        ++console->column;
    }
}

void lk_simplefb_puts(const char *text, void *context)
{
    struct lk_fb_console *console = context;
    if (!text || !console || !console->pixels) return;
    lk_u64 begin = clock_now(console);
    lk_u64 work = console->stats.clear_ticks + console->stats.scroll_ticks + console->stats.present_ticks;
    render_text(text, console);
    lk_u64 elapsed = clock_now(console) - begin;
    lk_u64 nested = console->stats.clear_ticks + console->stats.scroll_ticks + console->stats.present_ticks - work;
    console->stats.render_ticks += elapsed - nested;
}
