from pathlib import Path
p = Path('/root/yx/m67-r0/application/main.c')
s = p.read_text()
# M65 trace retirement
old = '''static void xnu_early_trace(lk_u64 stage, lk_u64 esr, lk_u64 elr, lk_u64 far)
{
    struct trace_fb_state trace_state;
    trace_fb_state(&trace_state);
'''
new = '''static int xnu_trace_handoff;
static void trace_fb_retire(const struct trace_fb_state *before)
{
    if (xnu_trace_handoff) {
        __asm__ volatile("dsb sy" ::: "memory");
        return;
    }
    trace_fb_clean(before);
}
static void xnu_trace_marker(unsigned index, lk_u32 color)
{
    const struct lk_framebuffer *fb = &framebuffer_console.framebuffer;
    if (!framebuffer_console.pixels || !fb->base || fb->stride < 4) return;
    if (fb->format != LK_PIXEL_XRGB8888 && fb->format != LK_PIXEL_ARGB8888) return;
    const lk_u32 x0 = fb->width > 32 ? fb->width - 32 : 0;
    const lk_u32 y0 = index * 32;
    for (lk_u32 y = 0; y < 32 && y0 + y < fb->height; ++y) {
        volatile lk_u32 *row = (volatile lk_u32 *)(framebuffer_console.pixels +
            (lk_u64)(y0 + y) * fb->stride + x0 * 4);
        for (lk_u32 x = 0; x < 32 && x0 + x < fb->width; ++x) row[x] = color;
        lk_uptr begin = (lk_uptr)row & ~(lk_uptr)63;
        lk_uptr end = (lk_uptr)row + 32 * 4;
        for (lk_uptr a = begin; a < end; a += 64)
            __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}
static void xnu_early_trace(lk_u64 stage, lk_u64 esr, lk_u64 elr, lk_u64 far)
{
    struct trace_fb_state trace_state;
    trace_fb_state(&trace_state);
    if (stage >= 0x35 && stage <= 0x39) {
        xnu_trace_marker(stage - 0x35, 0x0000ffffu);
        return;
    }
    if (stage == 0x30) {
        xnu_trace_handoff = 1;
        xnu_trace_marker(0, 0x00ff0000u);
    }
'''
assert old in s
s = s.replace(old, new, 1)
# B marker after normal puts
old2 = '''    lk_simplefb_puts(line, &framebuffer_console);
    if ((stage >= 0xfb'''
new2 = '''    lk_simplefb_puts(line, &framebuffer_console);
    if (stage == 0x30) xnu_trace_marker(1, 0x0000ff00u);
    if ((stage >= 0xfb'''
assert old2 in s
s = s.replace(old2, new2, 1)
# C after retire
old3 = '''    trace_fb_clean(&trace_state);
}
#endif

#ifdef LK_CHOPIN_MINIMAL_FB'''
new3 = '''    trace_fb_retire(&trace_state);
    if (stage == 0x30) xnu_trace_marker(2, 0x000000ffu);
}
#endif

#ifdef LK_CHOPIN_MINIMAL_FB'''
assert old3 in s
s = s.replace(old3, new3, 1)
# first clean call in char branch
s = s.replace('trace_fb_clean(&trace_state);   /* same MMU-on WB canvas path */',
              'trace_fb_retire(&trace_state);   /* same MMU-on WB canvas path */', 1)
p.write_text(s)
print('restored M67 LK changes')
