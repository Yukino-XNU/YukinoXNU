#include <lk/simplefb.h>

/* Original 5x7 ASCII glyphs, rows encoded with the left pixel in bit 4. */
static const unsigned char glyphs[95][7] = {
    ['!'-32]={4,4,4,4,4,0,4}, ['"'-32]={10,10,10,0,0,0,0},
    ['#'-32]={10,31,10,10,31,10,0}, ['$'-32]={4,15,20,14,5,30,4},
    ['%'-32]={24,25,2,4,8,19,3}, ['&'-32]={12,18,20,8,21,18,13},
    ['\''-32]={4,4,8,0,0,0,0}, ['('-32]={2,4,8,8,8,4,2},
    [')'-32]={8,4,2,2,2,4,8}, ['*'-32]={0,21,14,31,14,21,0},
    ['+'-32]={0,4,4,31,4,4,0}, [','-32]={0,0,0,0,0,4,8},
    ['-'-32]={0,0,0,31,0,0,0}, ['.'-32]={0,0,0,0,0,0,4},
    ['/'-32]={1,2,2,4,8,8,16},
    ['0'-32]={14,17,19,21,25,17,14}, ['1'-32]={4,12,4,4,4,4,14},
    ['2'-32]={14,17,1,2,4,8,31}, ['3'-32]={30,1,1,14,1,1,30},
    ['4'-32]={2,6,10,18,31,2,2}, ['5'-32]={31,16,16,30,1,1,30},
    ['6'-32]={14,16,16,30,17,17,14}, ['7'-32]={31,1,2,4,8,8,8},
    ['8'-32]={14,17,17,14,17,17,14}, ['9'-32]={14,17,17,15,1,1,14},
    [':'-32]={0,4,0,0,4,0,0}, [';'-32]={0,4,0,0,4,4,8},
    ['<'-32]={1,2,4,8,4,2,1}, ['='-32]={0,0,31,0,31,0,0},
    ['>'-32]={16,8,4,2,4,8,16}, ['?'-32]={14,17,1,2,4,0,4},
    ['@'-32]={14,17,23,21,23,16,14},
    ['A'-32]={14,17,17,31,17,17,17}, ['B'-32]={30,17,17,30,17,17,30},
    ['C'-32]={14,17,16,16,16,17,14}, ['D'-32]={30,17,17,17,17,17,30},
    ['E'-32]={31,16,16,30,16,16,31}, ['F'-32]={31,16,16,30,16,16,16},
    ['G'-32]={14,17,16,23,17,17,15}, ['H'-32]={17,17,17,31,17,17,17},
    ['I'-32]={14,4,4,4,4,4,14}, ['J'-32]={7,2,2,2,18,18,12},
    ['K'-32]={17,18,20,24,20,18,17}, ['L'-32]={16,16,16,16,16,16,31},
    ['M'-32]={17,27,21,21,17,17,17}, ['N'-32]={17,25,25,21,19,19,17},
    ['O'-32]={14,17,17,17,17,17,14}, ['P'-32]={30,17,17,30,16,16,16},
    ['Q'-32]={14,17,17,17,21,18,13}, ['R'-32]={30,17,17,30,20,18,17},
    ['S'-32]={15,16,16,14,1,1,30}, ['T'-32]={31,4,4,4,4,4,4},
    ['U'-32]={17,17,17,17,17,17,14}, ['V'-32]={17,17,17,17,17,10,4},
    ['W'-32]={17,17,17,21,21,27,17}, ['X'-32]={17,17,10,4,10,17,17},
    ['Y'-32]={17,17,10,4,4,4,4}, ['Z'-32]={31,1,2,4,8,16,31},
    ['['-32]={14,8,8,8,8,8,14}, ['\\'-32]={16,8,8,4,2,2,1},
    [']'-32]={14,2,2,2,2,2,14}, ['^'-32]={4,10,17,0,0,0,0},
    ['_'-32]={0,0,0,0,0,0,31}, ['`'-32]={8,4,0,0,0,0,0},
    ['a'-32]={0,0,14,1,15,17,15}, ['b'-32]={16,16,30,17,17,17,30},
    ['c'-32]={0,0,14,17,16,17,14}, ['d'-32]={1,1,15,17,17,17,15},
    ['e'-32]={0,0,14,17,31,16,14}, ['f'-32]={6,9,8,28,8,8,8},
    ['g'-32]={0,15,17,17,15,1,14}, ['h'-32]={16,16,30,17,17,17,17},
    ['i'-32]={4,0,12,4,4,4,14}, ['j'-32]={2,0,6,2,2,18,12},
    ['k'-32]={16,16,18,20,24,20,18}, ['l'-32]={12,4,4,4,4,4,14},
    ['m'-32]={0,0,26,21,21,21,21}, ['n'-32]={0,0,30,17,17,17,17},
    ['o'-32]={0,0,14,17,17,17,14}, ['p'-32]={0,30,17,17,30,16,16},
    ['q'-32]={0,15,17,17,15,1,1}, ['r'-32]={0,0,22,25,16,16,16},
    ['s'-32]={0,0,15,16,14,1,30}, ['t'-32]={8,8,28,8,8,9,6},
    ['u'-32]={0,0,17,17,17,19,13}, ['v'-32]={0,0,17,17,17,10,4},
    ['w'-32]={0,0,17,17,21,21,10}, ['x'-32]={0,0,17,10,4,10,17},
    ['y'-32]={0,17,17,17,15,1,14}, ['z'-32]={0,0,31,2,4,8,31},
    ['{'-32]={3,4,4,8,4,4,3}, ['|'-32]={4,4,4,4,4,4,4},
    ['}'-32]={24,4,4,2,4,4,24}, ['~'-32]={0,0,9,22,0,0,0},
};

static lk_u32 pixel_bytes(enum lk_pixel_format format)
{
    return format == LK_PIXEL_RGB565 ? 2 : 4;
}

int lk_simplefb_validate(const struct lk_framebuffer *fb)
{
    if (!fb || fb->format < LK_PIXEL_XRGB8888 || fb->format > LK_PIXEL_BGRA8888 ||
        !fb->base || !fb->size || fb->size > ~(lk_u64)0 - fb->base ||
        fb->width < 6 || fb->height < 8 || fb->width > 8192 || fb->height > 8192 ||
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
        fb->width < 6 * scale || fb->height < 8 * scale ||
        (lk_u64)fb->stride * fb->height > mapping_size ||
        (lk_u64)fb->stride * fb->height > ~(lk_uptr)0 - (lk_uptr)mapping) return -1;
    console->framebuffer = *fb;
    console->pixels = mapping;
    console->column = console->row = 0;
    console->scale = scale;
    console->columns = fb->width / (6 * scale);
    console->rows = fb->height / (8 * scale);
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
    lk_u32 line = 8 * console->scale, end = console->rows * line;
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
        for (lk_u32 y = 0; y < 8 * console->scale; ++y) {
            for (lk_u32 x = 0; x < 6 * console->scale; ++x) {
                lk_u32 gx = x / console->scale, gy = y / console->scale;
                int foreground = gx < 5 && gy < 7 && (glyphs[ch - 32][gy] & (16U >> gx));
                pixel(console, console->column * 6 * console->scale + x,
                      console->row * 8 * console->scale + y, foreground ? 0xffffff : 0x101820);
            }
        }
        ++console->column;
    }
}
