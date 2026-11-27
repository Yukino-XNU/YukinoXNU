from pathlib import Path
p = Path('/root/yx/m67-r0/application/simplefb/console.c')
s = p.read_text()
# reserve 32 px marker strip
s = s.replace('''    console->columns = fb->width / (LK_FONT_WIDTH * scale);''',
'''    const lk_u32 marker = fb->width > 32 ? 32 : 0;
    console->columns = (fb->width - marker) / (LK_FONT_WIDTH * scale);''', 1)
old = '''static void clear_rows(struct lk_fb_console *console, lk_u32 first, lk_u32 end)
{
    lk_u64 begin = clock_now(console);
    lk_u32 bytes = pixel_bytes(console->framebuffer.format);
    lk_u32 value = pack_color(console->framebuffer.format, 0x101820);
    lk_u64 wide = bytes == 2 ? (lk_u64)value * 0x0001000100010001ULL :
                              (lk_u64)value << 32 | value;
    lk_u32 width = console->framebuffer.width * bytes;'''
new = '''static lk_u32 marker_text_width(struct lk_fb_console *console)
{
    lk_u32 width = console->framebuffer.width;
    if (width > 32) width -= 32;
    return width * pixel_bytes(console->framebuffer.format);
}

static void clear_rows(struct lk_fb_console *console, lk_u32 first, lk_u32 end)
{
    lk_u64 begin = clock_now(console);
    lk_u32 bytes = pixel_bytes(console->framebuffer.format);
    lk_u32 value = pack_color(console->framebuffer.format, 0x101820);
    lk_u64 wide = bytes == 2 ? (lk_u64)value * 0x0001000100010001ULL :
                              (lk_u64)value << 32 | value;
    lk_u32 width = marker_text_width(console);'''
assert old in s
s = s.replace(old, new, 1)
old2 = '''    lk_u32 width_bytes = console->framebuffer.width * pixel_bytes(console->framebuffer.format);'''
new2 = '''    lk_u32 width_bytes = marker_text_width(console);'''
assert old2 in s
s = s.replace(old2, new2, 1)
# initialize reserved strip in bind
old3 = '''    console->framebuffer = *fb;
    console->pixels = mapping;'''
new3 = '''    console->framebuffer = *fb;
    console->pixels = mapping;
    if (fb->width > 32) {
        lk_u32 bytes = pixel_bytes(fb->format);
        lk_u32 x = (fb->width - 32) * bytes;
        for (lk_u32 y = 0; y < fb->height; ++y)
            fill_pixels((volatile unsigned char *)mapping + (lk_u64)y * fb->stride + x,
                        32 * bytes, bytes, 0, 0);
    }'''
assert old3 in s
s = s.replace(old3, new3, 1)
p.write_text(s)
print('patched marker strip')
