#include <lk/boot.h>
#include <lk/fdt.h>
#include <lk/platform.h>
#include <lk/device.h>
#include <lk/log.h>
#include <lk/pstore.h>
#ifdef LK_DIAGNOSTIC_PMSG
#include <lk/pmsg_diag.h>
#endif
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
#include <lk/terminal.h>
#endif
#include <lk/cpu.h>
#include <lk/xnu_gate.h>
#include <lk/psci_ownership.h>
#include <lk/font.h>
#ifdef LK_M17_WDT_READONLY
#include <platform/wdt_probe.h>
#endif
#if defined(LK_M20D_ONESHOT) || defined(LK_M20H_KEYAUTH_WDT)
#include <platform/wdt_oneshot.h>
#endif
#ifdef LK_M20F_QEMU_SELFTEST
#include <platform/keyauth.h>
#endif
#ifdef LK_M20G_KEYPAD
#include <platform/keyprobe.h>
#endif
#ifdef LK_M20L_WDT_SERVICE
#include <platform/wdt_service.h>
#endif
#ifdef LK_M14_TEXT_CONSOLE
#include <lk/simplefb.h>
#include <lk/simplefb_draw.h>
#include <lk/text8.h>
#endif
#include <lk/hardware.h>
#include <lk/smp.h>
#include <lk/memu.h>
#include <lk/xnu.h>
#include <lk/xnu_payload.h>
#include <lk/xnu_trace.h>
#include <lk/probe.h>
#ifdef LK_DIAGNOSTIC_IRQ
#include <lk/gic.h>
#endif
#include <lk/entropy.h>
#include <platform/gic_runtime.h>
#include <platform/xnu_chopin.h>
#if defined(LK_DIAGNOSTIC_RNG) || defined(LK_PLATFORM_SECURE_RNG)
#include <lk/secure_rng.h>
#endif

extern char __image_start[] __attribute__((visibility("hidden")));
extern char __image_end[] __attribute__((visibility("hidden")));
extern char __core_end[] __attribute__((visibility("hidden")));

volatile struct lk_boot_status lk_boot_status;
static struct lk_memory_map memory_map;
static struct lk_fdt boot_tree;
static struct lk_fb_console framebuffer_console;
static struct lk_framebuffer handoff_framebuffer;
static struct lk_fb_glyph_cache glyph_cache __attribute__((section(".scratch"), aligned(8)));
static lk_u32 counter_frequency;
static lk_u64 boot_ticks, first_frame_us;
static struct lk_hardware_info hardware;
static struct lk_smp_result smp_result;
static struct lk_xnu_boot xnu_boot;
static struct lk_memu boot_menu;
#ifdef LK_CHOPIN_MINIMAL
static int minimal_pmsg_status = -99;
#endif

#ifdef LK_CHOPIN_ENTRY_DIAGNOSTIC
void lk_platform_diagnostic_stage(lk_u32 stage, int ok);
void lk_platform_persist_marker(void);
void lk_platform_display_banner(void);
void lk_platform_watchdog_step(void);
#ifdef LK_DIAGNOSTIC_PMSG
const char *lk_platform_build_tag(void);
lk_u32 lk_platform_pmsg_session(void);
#endif
#define LK_STAGE_REPORT(stage, ok) lk_platform_diagnostic_stage((stage), (ok))
#define LK_PERSIST_MARKER() lk_platform_persist_marker()
#define LK_DISPLAY_BANNER() lk_platform_display_banner()
#define LK_WATCHDOG_STEP() lk_platform_watchdog_step()
#define LK_PERSIST_MARKER() lk_platform_persist_marker()
#define LK_DISPLAY_BANNER() lk_platform_display_banner()
#define LK_WATCHDOG_STEP() lk_platform_watchdog_step()
#define LK_PERSIST_MARKER() lk_platform_persist_marker()
#define LK_DISPLAY_BANNER() lk_platform_display_banner()
#define LK_WATCHDOG_STEP() lk_platform_watchdog_step()
#define LK_PERSIST_MARKER() lk_platform_persist_marker()
#define LK_DISPLAY_BANNER() lk_platform_display_banner()
#define LK_WATCHDOG_STEP() lk_platform_watchdog_step()
#else
#define LK_STAGE_REPORT(stage, ok) ((void)0)
#define LK_PERSIST_MARKER() ((void)0)
#define LK_DISPLAY_BANNER() ((void)0)
#define LK_WATCHDOG_STEP() ((void)0)
#define LK_PERSIST_MARKER() ((void)0)
#define LK_DISPLAY_BANNER() ((void)0)
#define LK_WATCHDOG_STEP() ((void)0)
#define LK_PERSIST_MARKER() ((void)0)
#define LK_DISPLAY_BANNER() ((void)0)
#define LK_WATCHDOG_STEP() ((void)0)
#define LK_PERSIST_MARKER() ((void)0)
#define LK_DISPLAY_BANNER() ((void)0)
#define LK_WATCHDOG_STEP() ((void)0)
#endif
static struct lk_memu_entry boot_entry;
#if defined(LK_XNU_BOOTSTRAP) && defined(LK_DEBUG)
static void trace_hex(char *p, lk_u64 v)
{
    for (unsigned i = 0; i < 16; ++i) p[i] = "0123456789abcdef"[(v >> ((15-i)*4)) & 15];
}
/* Retained LK capsule: no FDT, allocation, serial or persistent-memory access.
 * Kernel bootstrap maps only this capsule, its pixels and display registers. */
/* Video-mode inherited canvas: after the MMU the framebuffer block is the
 * kernel's existing WB V=P mapping (role 3). Clean only the rows the console
 * could have touched; a full-frame clean happens only when a scroll/clear was
 * observed. Cache line size comes from CTR_EL0.DminLine (64 B on A78/A55). */
struct trace_fb_state { lk_u32 row; lk_u64 scroll_ticks, clear_ticks; };

static void trace_fb_state(struct trace_fb_state *s)
{
    s->row = framebuffer_console.row;
    s->scroll_ticks = framebuffer_console.stats.scroll_ticks;
    s->clear_ticks = framebuffer_console.stats.clear_ticks;
}

static void trace_fb_clean(const struct trace_fb_state *before)
{
    lk_u64 sctlr, ctr;
    __asm__ volatile("mrs %0, sctlr_el1; mrs %1, ctr_el0" : "=r"(sctlr), "=r"(ctr));
    if (!(sctlr & 1)) return;                          /* MMU off: no cache */
    const struct lk_framebuffer *fb = &framebuffer_console.framebuffer;
    if (!framebuffer_console.pixels || !fb->base || !fb->size ||
        !fb->stride || !fb->height || fb->size > (~(lk_u64)0 - fb->base)) return;
    lk_u32 line = 4u << ((ctr >> 16) & 0xf);           /* DminLine, log2(words) */
    if (line < 32 || line > 512) line = 64;
    lk_u64 start, end;
    if (before->scroll_ticks != framebuffer_console.stats.scroll_ticks ||
        before->clear_ticks != framebuffer_console.stats.clear_ticks ||
        framebuffer_console.row < before->row) {
        start = fb->base; end = fb->base + fb->size;   /* scroll/clear: full */
    } else {
        lk_u32 scale = framebuffer_console.scale ? framebuffer_console.scale : 1;
        lk_u32 glyph = 30u * scale;                    /* LK_FONT_HEIGHT */
        lk_u32 row0 = before->row < framebuffer_console.row ? before->row : framebuffer_console.row;
        lk_u32 row1 = (before->row > framebuffer_console.row ? before->row : framebuffer_console.row) + 2;
        lk_u64 y0 = (lk_u64)row0 * glyph;
        lk_u64 y1 = (lk_u64)row1 * glyph;
        if (y0 >= fb->height) y0 = 0;
        if (y1 > fb->height) y1 = fb->height;
        if (y1 <= y0) return;
        start = fb->base + y0 * fb->stride;
        end = fb->base + y1 * fb->stride;
        if (end > fb->base + fb->size) end = fb->base + fb->size;
    }
    start &= ~(lk_u64)(line - 1);
    for (lk_u64 a = start; a < end; a += line)
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}
static int xnu_trace_handoff;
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
    static int marker_initialized;
    const struct lk_framebuffer *fb = &framebuffer_console.framebuffer;
    if (!framebuffer_console.pixels || !fb->base || fb->stride < 4) return;
    if (fb->format != LK_PIXEL_XRGB8888 && fb->format != LK_PIXEL_ARGB8888) return;
    const lk_u32 x0 = fb->width > 32 ? fb->width - 32 : 0;
    const lk_u32 y0 = index * 32;
    if (!marker_initialized) {
        for (lk_u32 y = 0; y < 5 * 32 && y < fb->height; ++y) {
            volatile lk_u32 *row = (volatile lk_u32 *)(framebuffer_console.pixels +
                (lk_u64)y * fb->stride + x0 * 4);
            for (lk_u32 x = 0; x < 32 && x0 + x < fb->width; ++x) row[x] = 0;
        }
        marker_initialized = 1;
    }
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
    if (stage == 0x35) { xnu_trace_marker(3, 0x00ffff00u); return; }
    if (stage == 0x36) { xnu_trace_marker(4, 0x00ff00ffu); return; }
    if (stage == 0x30) {
        xnu_trace_handoff = 1;
        xnu_trace_marker(0, 0x00ff0000u);
    }
    if (stage >= 0x100 && stage <= 0x1ff) {
        char text[] = {(char)stage, 0};
        lk_simplefb_puts(text, &framebuffer_console);
        trace_fb_retire(&trace_state);   /* same MMU-on WB canvas path */
        return;
    }
    char line[] = "YukinoXNU: XNU early stage=00\n";
    line[sizeof("YukinoXNU: XNU early stage=")-1] = "0123456789abcdef"[(stage >> 4) & 15];
    line[sizeof("YukinoXNU: XNU early stage=")] = "0123456789abcdef"[stage & 15];
    lk_simplefb_puts(line, &framebuffer_console);
    if (stage == 0x30) xnu_trace_marker(1, 0x0000ff00u);
    if ((stage >= 0xfb && stage <= 0xfd) || (stage >= 0xe0 && stage <= 0xe3) || stage==0x42) {
        char values[] = "A=0000000000000000 B=0000000000000000 C=0000000000000000\n";
        trace_hex(values+2, esr); trace_hex(values+21, elr); trace_hex(values+40, far);
        lk_simplefb_puts(values, &framebuffer_console);
    }
    if (stage == 0xff) {
        char fault[] = "ESR=0000000000000000 ELR=0000000000000000 FAR=0000000000000000\n";
        trace_hex(fault+4, esr); trace_hex(fault+25, elr); trace_hex(fault+46, far);
        lk_simplefb_puts(fault, &framebuffer_console);
    }
    trace_fb_retire(&trace_state);
    if (stage == 0x30) xnu_trace_marker(2, 0x000000ffu);
}
#endif

#ifdef LK_CHOPIN_MINIMAL_FB
static int fb_range_overlap(lk_u64 a, lk_u64 asz, lk_u64 b, lk_u64 bsz)
{
    if (!asz || !bsz) return 0;
    if (a + asz < a || b + bsz < b) return 1;
    return a < b + bsz && b < a + asz;
}
static lk_u64 fb_sctlr(void)
{
    lk_u64 value;
    __asm__ volatile("mrs %0, sctlr_el1" : "=r"(value));
    return value;
}
__attribute__((unused)) static _Noreturn void fb_halt_no_end(void)
{
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
    lk_terminal_other_end();
#else
    __asm__ volatile("dsb sy" ::: "memory");
    for (;;) __asm__ volatile("wfe");
#endif
}
static _Noreturn void fb_refuse_halt(void)
{
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
    lk_terminal_fb_refused();
#else
    fb_halt_no_end();
#endif
}
static int fb_emit_verified(unsigned char stage, const void *payload, unsigned char length)
{
#ifdef LK_CHOPIN_QEMU_FB_WRITE_BEGIN_FAIL
    if (stage == LK_PMSG_STAGE_FB_WRITE_BEGIN) return -5;
#endif
#ifdef LK_CHOPIN_QEMU_FB_WRITE_DONE_FAIL
    if (stage == LK_PMSG_STAGE_FB_WRITE_DONE) return -6;
#endif
#ifdef LK_CHOPIN_QEMU_FB_READBACK_FAIL
    if (stage == LK_PMSG_STAGE_FB_READBACK) return -7;
#endif
    return lk_pmsg_diag_emit_verified(stage, lk_cpu_ticks(), payload, length);
}
static void fb_emit_or_halt(unsigned char stage, const void *payload, unsigned char length)
{
    if (!fb_emit_verified(stage, payload, length)) return;
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
    if (stage == LK_PMSG_STAGE_FB_WRITE_BEGIN) lk_terminal_pmsg_begin_emit_failed();
    else if (stage == LK_PMSG_STAGE_FB_WRITE_DONE) lk_terminal_fb_write_done_emit_failed();
    else if (stage == LK_PMSG_STAGE_FB_READBACK) lk_terminal_fb_readback_failed();
    else lk_terminal_other_end();
#else
    fb_halt_no_end();
#endif
}

#ifdef LK_M12_FB_DIAGNOSTIC
struct fb_check_payload {
    lk_u32 check;
    int result;
    lk_u64 base;
    lk_u64 size;
    char node[8];
};
_Static_assert(sizeof(struct fb_check_payload) == 32u, "fb check payload");
static void fb_check_emit(unsigned char stage, lk_u32 check, int result,
                          lk_u64 base, lk_u64 size, const char *node)
{
    struct fb_check_payload payload;
    for (lk_u32 i = 0; i < sizeof(payload); ++i) ((unsigned char *)&payload)[i] = 0;
    payload.check = check; payload.result = result; payload.base = base; payload.size = size;
    if (node) for (lk_u32 i = 0; i < sizeof(payload.node) && node[i]; ++i) payload.node[i] = node[i];
    fb_emit_or_halt(stage, &payload, sizeof(payload));
}
static _Noreturn void fb_check_fail(unsigned char stage, lk_u32 check, int result,
                                    lk_u64 base, lk_u64 size, const char *node)
{
    fb_check_emit(stage, check, result, base, size, node);
    fb_refuse_halt();
}
#endif
#ifdef LK_M14_TEXT_CONSOLE
static const char lk_m14_lines[7][9] = {
    "YUKINO", "LK OK", "CHOPIN", "EL1 OK", "PMSG OK", "FB OK", "BUILD"
};
#define LK_M14_LINE_STRIDE 9u
#define LK_M14_LINE_COUNT 7u
#define LK_M14_TEXT_PIXELS 64u
#define LK_M14_TEXT_BYTES (LK_M14_TEXT_PIXELS * LK_M14_TEXT_PIXELS * 4u)
#endif
struct fb_write_info {
    lk_u64 start;
    lk_u64 end_exclusive;
    lk_u32 payload_bytes;
    lk_u32 address_span;
    lk_u32 row_span;
    lk_u32 completed_bytes;
};
_Static_assert(sizeof(struct fb_write_info) == 32u, "fb write info");

static void m26_r2_attach_render(const struct lk_fdt *tree,
                                 const struct lk_fb_target *target)
{
    (void)tree;
    struct lk_framebuffer full = {
        .base = target->frame_address, .size = target->frame_size,
        .width = 1080, .height = 2400, .stride = target->pitch,
        .format = LK_PIXEL_XRGB8888};
    struct lk_fb_console attach;
    int attach_status = lk_simplefb_bind(&attach, &full,
        (void *)(lk_uptr)full.base, full.size, 1);
    if (!attach_status) handoff_framebuffer = full;
    lk_u64 a[4] = {(lk_u64)(lk_u32)attach_status, full.base, full.size, full.stride};
    fb_emit_or_halt(LK_PMSG_STAGE_R2_ATTACH, a, sizeof(a));
    if (attach_status) return;

    /* 256x256 at x=64,y=0: does not touch the historical 64x64 block. */
    const lk_u32 x = 64, y = 0, w = 256, h = 256;
    lk_u64 region_base = full.base + (lk_u64)y * full.stride + x * 4u;
    lk_u64 row_span = (lk_u64)w * full.stride;
    lk_u64 span = (lk_u64)(h - 1) * full.stride + (lk_u64)w * 4u;
    lk_u64 begin[4] = {region_base, w, h, full.stride};
    fb_emit_or_halt(LK_PMSG_STAGE_R2_RENDER, begin, sizeof(begin));
    struct lk_framebuffer region_fb = {
        .base = region_base, .size = row_span, .width = w, .height = h,
        .stride = full.stride, .format = LK_PIXEL_XRGB8888};
    struct lk_fb_console region;
    if (lk_simplefb_bind(&region, &region_fb, (void *)(lk_uptr)region_base,
                         region_fb.size, 1)) return;
    lk_fb_fill_rect(&region, 0, 0, w, h, 0x00101010u);
    /* Independent edge colours. */
    lk_fb_fill_rect(&region, 0, 0, w, 4, 0x00FF0000u);       /* top */
    lk_fb_fill_rect(&region, 0, h-4, w, 4, 0x0000FF00u);     /* bottom */
    lk_fb_fill_rect(&region, 0, 0, 4, h, 0x000000FFu);       /* left */
    lk_fb_fill_rect(&region, w-4, 0, 4, h, 0x00FFFF00u);     /* right */
    /* Centre cross + text markers. */
    lk_fb_fill_rect(&region, w/2-4, 0, 8, h, 0x00FFFFFFu);
    lk_fb_fill_rect(&region, 0, h/2-4, w, 8, 0x00FFFFFFu);
    (void)lk_text8_draw(&region, 8, 218, "M26 R2", 0x00FFFFFFu);
    (void)lk_text8_draw(&region, 8, 228, "256X256", 0x00FFFFFFu);
    __asm__ volatile("dsb sy" ::: "memory");

    lk_u32 crc = 0, mismatch = 0; lk_u32 pixels = 0;
    for (lk_u32 row = 0; row < h; ++row) {
        volatile unsigned char *p = (volatile unsigned char *)region.pixels +
            (lk_u64)row * full.stride;
        for (lk_u32 col = 0; col < w; ++col) {
            lk_u32 v = *(volatile lk_u32 *)(p + col * 4u);
            crc = (crc + v) * 16777619u;
            ++pixels;
        }
    }
    lk_u64 done[4] = {region_base, span, ((lk_u64)crc << 32) | pixels, mismatch};
    fb_emit_or_halt(LK_PMSG_STAGE_R2_READBACK, done, sizeof(done));
}


static void m26_r3_official_menu(const struct lk_fdt *tree,
                                 const struct lk_fb_target *target)
{
    (void)tree;
    struct lk_framebuffer full = {
        .base = target->frame_address, .size = target->frame_size,
        .width = 1080, .height = 2400, .stride = target->pitch,
        .format = LK_PIXEL_XRGB8888};
    int st = lk_simplefb_bind(&framebuffer_console, &full,
        (void *)(lk_uptr)full.base, full.size, 1);
    lk_u64 a[4] = {(lk_u64)(lk_u32)st, full.base, full.size, full.stride};
    fb_emit_or_halt(LK_PMSG_STAGE_R3_ATTACH, a, sizeof(a));
    if (st) return;
    (void)lk_simplefb_set_glyph_cache(&framebuffer_console, &glyph_cache);
    if (counter_frequency) lk_simplefb_set_clock(&framebuffer_console, lk_cpu_ticks);
    lk_simplefb_begin(&framebuffer_console);
    lk_u64 r[4] = {full.base, full.size,
        ((lk_u64)full.width << 32) | full.height, full.stride};
    fb_emit_or_halt(LK_PMSG_STAGE_R3_RENDER, r, sizeof(r));
    (void)lk_log_attach(lk_simplefb_puts, &framebuffer_console);
    lk_puts("YukinoXNU R3 official simplefb\n");
    lk_puts("64x64 + 256x256 preserved\n");
    lk_simplefb_flush(&framebuffer_console);
    lk_boot_status.framebuffer_status = 4;
}

static void minimal_fb_probe_draw(const struct lk_fdt *tree,
    const struct lk_memory_range *pstore1, const struct lk_memory_range *pstore2,
    const struct lk_memory_range *extra, lk_u32 extra_count)
{
    /* The draw must never start unless PMSG is bound, writable and has
     * confirmed a record submission.  Bind status alone is not enough. */
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
    if (minimal_pmsg_status != 0) lk_terminal_pmsg_bind_failed();
    if (!lk_pmsg_diag_ready()) lk_terminal_pmsg_not_ready();
#else
    if (minimal_pmsg_status != 0 || !lk_pmsg_diag_ready()) return;
#endif
    lk_u64 zero[4] = {0, 0, 0, 0};
    fb_emit_or_halt(LK_PMSG_STAGE_FB_PROBE_BEGIN, zero, sizeof(zero));
    struct lk_fb_target target;
    int status = lk_device_framebuffer_target(tree, &target);
    if (status) {
        lk_u64 refused[4] = {0x100u | (lk_u64)(lk_u32)status, 0, 0, 0};
        fb_emit_or_halt(LK_PMSG_STAGE_FB_REFUSED, refused, sizeof(refused));
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
        lk_terminal_fb_refused();
#endif
        return;
    }
    lk_u64 atag[4] = {target.base, target.size, target.frame_size,
                      ((lk_u64)target.width << 32) | target.height};
    fb_emit_or_halt(LK_PMSG_STAGE_FB_ATAG, atag, sizeof(atag));
    lk_u64 reserved[4] = {target.base, target.size, target.pitch, target.frame_address};
    fb_emit_or_halt(LK_PMSG_STAGE_FB_RESERVED, reserved, sizeof(reserved));
    lk_u64 frame2[4] = {target.frame_address, target.frame_size, 64, target.pitch};
    fb_emit_or_halt(LK_PMSG_STAGE_FB_FRAME2, frame2, sizeof(frame2));
    {
        struct lk_framebuffer full;
        struct lk_fb_target full_target;
        lk_u64 probe[4] = {(lk_u64)(lk_uptr)0, 0, 0, 0};
        int full_status = lk_device_framebuffer_full(tree, &full, &full_target);
        probe[0] = (lk_u64)(lk_u32)full_status;
        if (!full_status)
            probe[1] = full.base;
        fb_emit_or_halt(LK_PMSG_STAGE_FULL_FB_PROBE, probe, sizeof(probe));
        if (!full_status) {
            lk_u64 ready[4] = {full.base, full.size, ((lk_u64)full.width << 32) | full.height, full.stride};
            fb_emit_or_halt(LK_PMSG_STAGE_FULL_FB_READY, ready, sizeof(ready));
        } else {
            lk_u64 refused[4] = {0x600u | (lk_u64)(lk_u32)full_status, 0, 0, 0};
            fb_emit_or_halt(LK_PMSG_STAGE_FULL_FB_REFUSED, refused, sizeof(refused));
        }
    }
    const lk_u32 pixels = 64;
    const lk_u32 payload_bytes = pixels * pixels * 4u;            /* 0x4000 */
    const lk_u32 address_span = (pixels - 1u) * target.pitch + pixels * 4u; /* 0x43000 */
    const lk_u32 row_span = pixels * target.pitch;                /* 0x44000 */
#ifdef LK_M12_FB_DIAGNOSTIC
    fb_check_emit(LK_PMSG_STAGE_FB_CHECK_BEGIN, 0, 0, target.frame_address, row_span, "BEGIN");
#endif
    if (target.frame_index != 2 || target.frame_address < target.base ||
        row_span > target.frame_size ||
        target.frame_address + row_span > target.base + target.size ||
        target.frame_address + address_span < target.frame_address) {
#ifdef LK_M12_FB_DIAGNOSTIC
        fb_check_fail(LK_PMSG_STAGE_FB_CHECK_RANGE, 4, -1, target.frame_address, row_span, "GEOM");
#endif
        fb_refuse_halt();
    }
#ifdef LK_M12_FB_DIAGNOSTIC
    struct lk_fb_check_result check_result;
    int check_rc = lk_device_framebuffer_check_write_detail(tree, &target,
        target.frame_address, row_span, &check_result);
    if (check_rc) {
        unsigned char stage = LK_PMSG_STAGE_FB_CHECK_INVALID;
        if (check_result.kind == LK_FB_CHECK_RESERVED_CONFLICT) stage = LK_PMSG_STAGE_FB_CHECK_RESERVED;
        else if (check_result.kind == LK_FB_CHECK_MEMRESERVE_CONFLICT) stage = LK_PMSG_STAGE_FB_CHECK_MEMRESERVE;
        fb_check_fail(stage, check_result.kind, (int)check_result.result,
                      check_result.conflict_base, check_result.conflict_size, check_result.node);
    }
#else
    if (lk_device_framebuffer_check_write(tree, &target, target.frame_address, row_span))
        fb_refuse_halt();
#endif
    if (fb_range_overlap(target.frame_address, row_span,
            (lk_u64)(lk_uptr)__image_start, (lk_u64)(lk_uptr)__image_end - (lk_u64)(lk_uptr)__image_start)) {
#ifdef LK_M12_FB_DIAGNOSTIC
        fb_check_fail(LK_PMSG_STAGE_FB_CHECK_BOOTDATA, 5, -1, target.frame_address, row_span, "IMAGE");
#endif
        fb_refuse_halt();
    }
    if (fb_range_overlap(target.frame_address, row_span,
            (lk_u64)(lk_uptr)tree->data, (lk_u64)tree->total_size)) {
#ifdef LK_M12_FB_DIAGNOSTIC
        fb_check_fail(LK_PMSG_STAGE_FB_CHECK_BOOTDATA, 5, -1, target.frame_address, row_span, "FDT");
#endif
        fb_refuse_halt();
    }
    if (pstore1 && fb_range_overlap(target.frame_address, row_span, pstore1->base, pstore1->size)) {
#ifdef LK_M12_FB_DIAGNOSTIC
        fb_check_fail(LK_PMSG_STAGE_FB_CHECK_BOOTDATA, 5, -1, target.frame_address, row_span, "PSTORE1");
#endif
        fb_refuse_halt();
    }
    if (pstore2 && fb_range_overlap(target.frame_address, row_span, pstore2->base, pstore2->size)) {
#ifdef LK_M12_FB_DIAGNOSTIC
        fb_check_fail(LK_PMSG_STAGE_FB_CHECK_BOOTDATA, 5, -1, target.frame_address, row_span, "PSTORE2");
#endif
        fb_refuse_halt();
    }
    for (lk_u32 i = 0; i < extra_count; ++i) {
        if (extra[i].base == target.base && extra[i].size == target.size) continue;
        if (fb_range_overlap(target.frame_address, row_span, extra[i].base, extra[i].size)) {
#ifdef LK_M12_FB_DIAGNOSTIC
            fb_check_fail(LK_PMSG_STAGE_FB_CHECK_BOOTDATA, 5, -1, target.frame_address, row_span, "EXTRA");
#endif
            fb_refuse_halt();
        }
    }
    lk_u64 sctlr = fb_sctlr();
#ifdef LK_CHOPIN_QEMU_FB_BAD_SCTLR
    sctlr |= 4u;   /* QEMU-only refusal-path test */
#endif
    if (sctlr & 0x5u) {
        lk_u64 refused[4] = {0x300u | (sctlr & 0x5u), sctlr, 0, 0};
        fb_emit_or_halt(LK_PMSG_STAGE_FB_REFUSED, refused, sizeof(refused));
#ifdef LK_M12_FB_DIAGNOSTIC
        fb_check_fail(LK_PMSG_STAGE_FB_CHECK_SCTLR, 6, (int)(sctlr & 0x5u), sctlr, 0, "SCTLR");
#endif
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
        lk_terminal_fb_refused();
#endif
        return;
    }
#ifdef LK_M12_FB_DIAGNOSTIC
    fb_check_emit(LK_PMSG_STAGE_FB_CHECK_PASSED, 7, 0, target.frame_address, row_span, "PASS");
#endif
#ifdef LK_M14_TEXT_CONSOLE
    struct lk_framebuffer text_fb = {
        .base = target.frame_address,
        .size = row_span,
        .width = LK_M14_TEXT_PIXELS,
        .height = LK_M14_TEXT_PIXELS,
        .stride = target.pitch,
        .format = LK_PIXEL_XRGB8888,
    };
    struct lk_fb_console text_console;
    lk_u32 text_glyphs = lk_text8_glyph_count(&lk_m14_lines[0][0], LK_M14_LINE_STRIDE, LK_M14_LINE_COUNT);
    /* Reuse the official framebuffer descriptor and draw layer, but do not
     * run the full official console init (which would clear/scroll the whole
     * scanout). This bounded 64x64 view is metadata-only until TEXT_BEGIN. */
    if (lk_simplefb_validate(&text_fb)) {
        lk_u64 refused[4] = {2, 0, target.frame_address, row_span};
        fb_emit_or_halt(LK_PMSG_STAGE_TEXT_REFUSED, refused, sizeof(refused));
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
        lk_terminal_fb_refused();
#endif
        return;
    }
    text_console.framebuffer = text_fb;
    text_console.pixels = (volatile unsigned char *)(lk_uptr)target.frame_address;
    {
        lk_u64 info[4] = {target.frame_address,
                          ((lk_u64)LK_M14_TEXT_PIXELS << 32) | LK_M14_TEXT_PIXELS,
                          ((lk_u64)target.pitch << 32) | LK_TEXT8_WIDTH,
                          ((lk_u64)LK_M14_LINE_COUNT << 32) | text_glyphs};
        fb_emit_or_halt(LK_PMSG_STAGE_TEXT_INIT, info, sizeof(info));
    }
#endif
    struct fb_write_info begin = {
        .start = target.frame_address,
        .end_exclusive = target.frame_address + address_span,
        .payload_bytes = payload_bytes,
        .address_span = address_span,
        .row_span = row_span,
        .completed_bytes = 0,
    };
    /* The first framebuffer store may only follow a confirmed WRITE_BEGIN. */
#ifdef LK_M12_FB_DIAGNOSTIC
    if (fb_emit_verified(LK_PMSG_STAGE_FB_WRITE_BEGIN, &begin, sizeof(begin))) {
        fb_check_emit(LK_PMSG_STAGE_FB_BEGIN_EMIT_FAILED, 8, -1, target.frame_address, row_span, "BEGIN");
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
        lk_terminal_pmsg_begin_emit_failed();
#endif
    }
#else
    fb_emit_or_halt(LK_PMSG_STAGE_FB_WRITE_BEGIN, &begin, sizeof(begin));
#endif
#ifdef LK_M14_TEXT_CONSOLE
    lk_u64 text_begin[4] = {target.frame_address, LK_M14_TEXT_BYTES,
                            text_glyphs, LK_M14_LINE_COUNT};
    fb_emit_or_halt(LK_PMSG_STAGE_TEXT_BEGIN, text_begin, sizeof(text_begin));
    lk_fb_fill_rect(&text_console, 0, 0, LK_M14_TEXT_PIXELS, LK_M14_TEXT_PIXELS, 0x000000);
    for (lk_u32 line = 0; line < LK_M14_LINE_COUNT; ++line) {
        int tx = 0;
        int ty = 4 + (int)line * LK_TEXT8_HEIGHT;
        if (lk_text8_draw(&text_console, tx, ty, lk_m14_lines[line], 0xFFFFFFFFu)) {
            lk_u64 refused[4] = {3, 0, target.frame_address, row_span};
            fb_emit_or_halt(LK_PMSG_STAGE_TEXT_REFUSED, refused, sizeof(refused));
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
            lk_terminal_fb_refused();
#endif
            return;
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    lk_u32 completed = LK_M14_TEXT_BYTES;
    {
        lk_u64 done[4] = {completed, text_glyphs, 0, 0};
        fb_emit_or_halt(LK_PMSG_STAGE_TEXT_DONE, done, sizeof(done));
    }
    struct fb_write_info done = begin;
    done.completed_bytes = completed;
    fb_emit_or_halt(LK_PMSG_STAGE_FB_WRITE_DONE, &done, sizeof(done));
    lk_u64 readback[4] = {target.frame_address,
                          *(volatile lk_u32 *)(lk_uptr)(target.frame_address),
                          *(volatile lk_u32 *)(lk_uptr)(target.frame_address + address_span - 4u),
                          completed};
    fb_emit_or_halt(LK_PMSG_STAGE_FB_READBACK, readback, sizeof(readback));
    {
        lk_u32 mismatch = 0, text_crc = 0, glyphs = 0;
        int verify_rc = lk_text8_verify_region(&text_console, 0, 4,
            &lk_m14_lines[0][0], LK_M14_LINE_STRIDE, LK_M14_LINE_COUNT, 0xFFFFFFFFu, 0xFF000000u,
            &mismatch, &text_crc, &glyphs);
        if (verify_rc) {
            lk_u64 refused[4] = {4, (lk_u32)verify_rc, target.frame_address, row_span};
            fb_emit_or_halt(LK_PMSG_STAGE_TEXT_REFUSED, refused, sizeof(refused));
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
            lk_terminal_fb_refused();
#endif
            return;
        }
        lk_u64 tr[4] = {text_crc, mismatch, glyphs, completed};
        fb_emit_or_halt(LK_PMSG_STAGE_TEXT_READBACK, tr, sizeof(tr));
        m26_r2_attach_render(tree, &target);
#ifdef LK_M26_R3_MENU_ONLY
        m26_r3_official_menu(tree, &target);
#endif
#ifndef LK_M26_R3_MENU_ONLY
#ifdef LK_M20F_QEMU_SELFTEST
        lk_keyauth_qemu_selftest();
#endif
#ifdef LK_M20L_WDT_SERVICE
        if (lk_platform_keyprobe_run(tree) == 0)
            lk_platform_wdt_service_run(tree);
#elif defined(LK_M20H_KEYAUTH_WDT)
        if (lk_platform_keyprobe_run(tree) == 0)
            lk_platform_wdt_oneshot_run(tree);
#elif defined(LK_M20G_KEYPAD)
        lk_platform_keyprobe_run(tree);
#endif
#ifdef LK_M17_WDT_READONLY
        if (lk_platform_wdt_readonly_probe(tree)) {
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
            lk_terminal_wdt_probe_refused();
#endif
        }
#endif
#ifdef LK_M20D_ONESHOT
        lk_platform_wdt_oneshot_run(tree);
#endif
#endif /* LK_M26_R3_MENU_ONLY */
    }
#else
    volatile unsigned char *canvas = (volatile unsigned char *)(lk_uptr)target.frame_address;
    lk_u32 completed = 0;
    for (lk_u32 y = 0; y < pixels; ++y) {
        for (lk_u32 x = 0; x < pixels; ++x) {
            lk_u32 white = (((x / 8u) + (y / 8u)) & 1u) != 0;
            *(volatile lk_u32 *)(canvas + (lk_u64)y * target.pitch + (lk_u64)x * 4u) =
                white ? 0xFFFFFFFFu : 0xFF000000u;
            completed += 4u;
#ifdef LK_CHOPIN_QEMU_FB_FAULT
            if (y == 0 && x == 0) {
                *(volatile lk_u32 *)(lk_uptr)0 = 0;
            }
#endif
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    struct fb_write_info done = begin;
    done.completed_bytes = completed;
    fb_emit_or_halt(LK_PMSG_STAGE_FB_WRITE_DONE, &done, sizeof(done));
    lk_u64 readback[4] = {target.frame_address,
                          *(volatile lk_u32 *)(canvas),
                          *(volatile lk_u32 *)(canvas + address_span - 4u),
                          completed};
    fb_emit_or_halt(LK_PMSG_STAGE_FB_READBACK, readback, sizeof(readback));
#endif
}
#endif

static _Noreturn void main_continue(void);

static lk_u64 trace_phase(const char *name, lk_u64 start)
{
#ifdef LK_DEBUG
    lk_u64 now = lk_cpu_ticks();
    if (name) lk_debug_event(name, lk_cpu_ticks_to_us(now - start, counter_frequency));
    return now;
#else
    (void)name; (void)start;
    return 0;
#endif
}

static int in_ram(struct lk_memory_range range)
{
    for (lk_u32 i = 0; i < memory_map.bank_count; ++i)
        if (lk_memory_range_contains(&memory_map.banks[i], &range)) return 1;
    return 0;
}

static int overlaps_boot_data(struct lk_memory_range range,
                              const struct lk_memory_range *extra, lk_u32 count)
{
    if (!range.size || range.size > ~(lk_u64)0 - range.base) return 1;
    for (lk_u32 i = 0; i < count; ++i)
        if (extra[i].size > ~(lk_u64)0 - extra[i].base ||
            (range.base < extra[i].base + extra[i].size &&
             extra[i].base < range.base + range.size)) return 1;
    return 0;
}
#ifdef LK_DIAGNOSTIC_DISPLAY
static int native_present_needed;
static lk_u32 console_frames;

static void present_console(void *context)
{
    (void)context;
#if defined(__aarch64__) && defined(LK_XNU_BOOTSTRAP)
    /* A sparse bootstrap framebuffer retains its original normal-WB mapping.
     * LK itself enters M=C=0; only the temporary MMU-enabled XNU trace needs
     * cache cleaning. Never change its TTE to an incompatible memory type. */
    lk_u64 el,control,ctr;
    __asm__ volatile("mrs %0,CurrentEL":"=r"(el));
    if(el==4){
        __asm__ volatile("mrs %0,sctlr_el1":"=r"(control));
        if((control&5)==5){
            __asm__ volatile("mrs %0,ctr_el0":"=r"(ctr));
            lk_u64 line=4ULL<<((ctr>>16)&15);
            lk_u64 begin=framebuffer_console.framebuffer.base;
            lk_u64 end=begin+framebuffer_console.framebuffer.size;
            for(lk_u64 p=begin&~(line-1);p<end;p+=line)
                __asm__ volatile("dc cvac,%0"::"r"(p):"memory");
            __asm__ volatile("dsb sy":::"memory");
        }
    }
#endif
    if (!console_frames) lk_debug_event("display.first_frame.begin", lk_boot_status.stage);
    int status = lk_device_framebuffer_present();
    if (!status) {
        if (!console_frames) {
            first_frame_us = lk_cpu_ticks_to_us(lk_cpu_ticks() - boot_ticks, counter_frequency);
            lk_debug_event("display.first_frame.done", lk_boot_status.stage);
        }
        ++console_frames;
        return;
    }
    /* No sink recursion or repeated long waits if the panel stops responding.
     * RAM/pstore logging continues without further command-panel submissions.
     */
    lk_simplefb_set_present(&framebuffer_console, 0, 0);
    lk_boot_status.framebuffer_status = 4;
    lk_debug_event("display.present.status", (lk_u64)status);
    lk_log_write("YukinoXNU: live console refresh stopped; frame unconfirmed\n");
}
#endif

static _Noreturn void lk_halt(void)
{
    __asm__ volatile("dsb sy" ::: "memory");
    for (;;) {
        __asm__ volatile("wfe");
    }
}

#ifdef LK_MEMU_MIUIX
/* Local wrappers keep the function pointers in this translation unit and
 * avoid GOT entries in the PIE bootloader. */
static void render_miuix(const struct lk_memu *menu, void *context)
{
    lk_memu_render_miuix(menu, context);
}

static void render_idle(void *context)
{
    lk_memu_idle_miuix(context);
    LK_WATCHDOG_STEP();
}
#endif

static void inspect_fdt(lk_u64 address)
{
    lk_u64 phase_ticks = trace_phase(0, 0);
    lk_debug_event("fdt.address", address);
    lk_boot_status.fdt_status = 1;
    lk_boot_status.memory_status = 1;
    lk_boot_status.framebuffer_status = 0;
    if (!address || (address & 7) ||
        lk_fdt_open((const void *)(lk_uptr)address, LK_FDT_MAX_SIZE, &boot_tree)) {
        lk_puts("YukinoXNU: invalid bootloader FDT\n");
        LK_STAGE_REPORT(5, 0);
        return;
    }
    lk_boot_status.fdt_status = 0;
    lk_boot_status.fdt_size = boot_tree.total_size;
    lk_puts("YukinoXNU: bootloader FDT validated\n");
    LK_STAGE_REPORT(5, 1);
    struct lk_memory_range extra[8] = {
        {lk_boot_status.image_base, lk_boot_status.image_size},
        {address, boot_tree.total_size},
    };
    lk_u32 extra_count = 2, platform_count = 0;
    lk_u64 start = 0, end = 0;
    int start_status = lk_fdt_chosen_u64(&boot_tree, "linux,initrd-start", &start);
    int end_status = lk_fdt_chosen_u64(&boot_tree, "linux,initrd-end", &end);
    if (start_status != -2 || end_status != -2) {
        if (start_status || end_status || start >= end) {
            lk_puts("YukinoXNU: invalid initrd bounds; memory plan refused\n");
            return;
        }
        lk_boot_status.initrd_start = start;
        lk_boot_status.initrd_end = end;
        extra[extra_count++] = (struct lk_memory_range){start, end - start};
        lk_puts("YukinoXNU: initrd located (not loaded)\n");
    }
    struct lk_framebuffer framebuffer;
    int framebuffer_status = lk_device_framebuffer(&boot_tree, &framebuffer);
    lk_debug_event("framebuffer.metadata.status", (lk_u64)framebuffer_status);
    if (!framebuffer_status && lk_simplefb_validate(&framebuffer)) framebuffer_status = -1;
    if (!framebuffer_status) {
        if (overlaps_boot_data((struct lk_memory_range){framebuffer.base, framebuffer.size},
                                extra, extra_count)) framebuffer_status = -1;
        if (!framebuffer_status) {
            extra[extra_count++] = (struct lk_memory_range){framebuffer.base, framebuffer.size};
        }
    }
    if (lk_platform_reserved(&boot_tree, extra + extra_count, 8 - extra_count, &platform_count) ||
        platform_count > 8 - extra_count ||
        lk_device_memory_discover(&boot_tree, extra, extra_count + platform_count, &memory_map)) {
        lk_puts("YukinoXNU: unsupported or invalid memory description\n");
        LK_STAGE_REPORT(6, 0);
        return;
    }
    lk_boot_status.memory_status = 0;
    LK_STAGE_REPORT(6, 1);

#ifdef LK_DIAGNOSTIC_PMSG
    /* PMSG is independent of console: bind and emit even if the console
     * backend later refuses.  It is still after FDT + memory validation, so
     * the earliest externally observable stage remains P6. */
    struct lk_memory_range pmsg_range;
    int pmsg_status = lk_device_persistent_pmsg(&boot_tree, &pmsg_range);
    if (!pmsg_status && (!in_ram(pmsg_range) ||
        overlaps_boot_data(pmsg_range, extra, extra_count))) pmsg_status = -1;
    if (!pmsg_status)
        pmsg_status = lk_pmsg_diag_bind((volatile void *)(lk_uptr)pmsg_range.base,
            (lk_u32)pmsg_range.size, lk_platform_build_tag(), lk_platform_pmsg_session());
    minimal_pmsg_status = pmsg_status;
    if (!pmsg_status) {
        static const unsigned char p6_marker[] = {'P', '6'};
        (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_PSTORE, lk_cpu_ticks(), p6_marker, 2);
        lk_puts("YukinoXNU: pmsg backup diagnostic bound\n");
    } else {
        lk_puts("YukinoXNU: pmsg backup diagnostic refused status=");
        lk_puthex((lk_u64)(long)pmsg_status); lk_puts("\n");
    }
#endif
    lk_debug_event("memory.planned", memory_map.total_ram);
    phase_ticks = trace_phase("boot.metadata_us", phase_ticks);
#ifdef LK_DIAGNOSTIC_RAMOOPS
    struct lk_memory_range persistent;
#ifdef LK_CHOPIN_MINIMAL_FB
    int minimal_console_policy_status = 0, minimal_console_range_status = 0;
    int minimal_console_attach_status = 0, minimal_console_prepare_status = -99;
    lk_u64 minimal_header_sig = 0, minimal_header_start = 0, minimal_header_size = 0;
#endif
    int persistent_status = lk_device_persistent_console(&boot_tree, &persistent);
#ifdef LK_CHOPIN_MINIMAL_FB
    minimal_console_policy_status = persistent_status;
#endif
    const char *persistent_stage = "profile";
    if (!persistent_status) {
        if (!in_ram(persistent)) { persistent_status = -1; persistent_stage = "RAM bounds"; }
        if (overlaps_boot_data(persistent, extra, extra_count)) {
            persistent_status = -1; persistent_stage = "overlap";
        }
#ifdef LK_CHOPIN_MINIMAL_FB
        minimal_console_range_status = persistent_status;
#endif
        if (!persistent_status) {
            persistent_stage = "bind";
            persistent_status = lk_log_persist_attach(
                (volatile void *)(lk_uptr)persistent.base, (lk_u32)persistent.size);
#ifdef LK_CHOPIN_MINIMAL_FB
            minimal_console_attach_status = persistent_status;
#endif
            if (!persistent_status) LK_PERSIST_MARKER();
            if (persistent_status) {
                volatile void *mapping = (volatile void *)(lk_uptr)persistent.base;
                struct lk_pstore_header header;
                if (!lk_pstore_console_read_header(mapping, (lk_u32)persistent.size, &header)) {
                    lk_puts("YukinoXNU: ramoops header sig="); lk_puthex(header.signature);
                    lk_puts(" start="); lk_puthex(header.start);
                    lk_puts(" size="); lk_puthex(header.size); lk_puts("\n");
                    if (!lk_pstore_console_prepare_empty(mapping, (lk_u32)persistent.size)) {
                        persistent_status = lk_log_persist_attach(mapping, (lk_u32)persistent.size);
#ifdef LK_CHOPIN_MINIMAL_FB
                        minimal_console_prepare_status = persistent_status;
#endif
                        if (!persistent_status) lk_puts("YukinoXNU: initialized empty corot ramoops header\n");
                    }
                }
            }
        }
    }
    if (persistent_status) {
        lk_puts("YukinoXNU: persistent console refused at "); lk_puts(persistent_stage);
        lk_puts(" status="); lk_puthex((lk_u64)persistent_status); lk_puts("\n");
        LK_STAGE_REPORT(7, 0);
    } else {
        LK_PERSIST_MARKER();
        LK_STAGE_REPORT(7, 1);
        lk_puts("YukinoXNU: corot ramoops diagnostic v1 attached\n");
    }
    lk_debug_event("pstore.status", (lk_u64)persistent_status);
#ifdef LK_CHOPIN_MINIMAL_FB
    {
        lk_u64 fields[4] = {
            ((lk_u64)(lk_u32)minimal_console_policy_status << 32) | (lk_u32)minimal_console_range_status,
            ((lk_u64)(lk_u32)minimal_console_attach_status << 32) | (lk_u32)minimal_console_prepare_status,
            ((lk_u64)(lk_u32)minimal_header_sig << 32) | (lk_u32)minimal_header_start,
            ((lk_u64)(lk_u32)minimal_header_size << 32) | (lk_u32)persistent_status,
        };
        (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_CONSOLE_STATUS, lk_cpu_ticks(), fields, sizeof(fields));
    }
#endif
#endif
#ifdef LK_CHOPIN_MINIMAL_FB
    minimal_fb_probe_draw(&boot_tree, &persistent, &pmsg_range, extra, extra_count);
#endif
#ifdef LK_DIAGNOSTIC_WATCHDOG
    lk_platform_watchdog_diagnostic(&boot_tree);
    LK_STAGE_REPORT(9, 1);
#endif
#ifdef LK_DIAGNOSTIC_DISPLAY
    if (framebuffer_status == -2) {
        lk_debug_event("display.handoff.begin", 0);
        framebuffer_status = lk_device_framebuffer_handoff(&boot_tree, &framebuffer);
        lk_debug_event("display.handoff.status", (lk_u64)framebuffer_status);
        if (!framebuffer_status && lk_simplefb_validate(&framebuffer)) framebuffer_status = -1;
        if (!framebuffer_status) {
            if (overlaps_boot_data((struct lk_memory_range){framebuffer.base, framebuffer.size},
                                    extra, extra_count)) framebuffer_status = -1;
            if (!framebuffer_status) {
                /* Native scanout is discovered after the initial memory plan.
                 * Exclude its entire canvas before any XNU allocation. */
                if (lk_memory_add_range(memory_map.reserved, &memory_map.reserved_count,
                        LK_MEMORY_MAX_RESERVED, framebuffer.base, framebuffer.size) ||
                    lk_memory_finalize(&memory_map)) {
                    lk_boot_status.memory_status = 1;
                    lk_puts("YukinoXNU: framebuffer reservation failed; XNU loading disabled\n");
                }
                native_present_needed = 1;
            }
        }
    }
#endif
    LK_STAGE_REPORT(8, !framebuffer_status);
    phase_ticks = trace_phase("boot.platform_us", phase_ticks);
    if (!framebuffer_status) {
        lk_u32 scale = LK_FONT_DEFAULT_SCALE;
        if (!in_ram((struct lk_memory_range){framebuffer.base, framebuffer.size}) ||
            lk_simplefb_bind(&framebuffer_console, &framebuffer,
                (void *)(lk_uptr)framebuffer.base, framebuffer.size, scale)) {
            framebuffer_status = -1;
        } else {
            (void)lk_simplefb_set_glyph_cache(&framebuffer_console, &glyph_cache);
#ifdef LK_DIAGNOSTIC_DISPLAY
            if (native_present_needed)
                lk_simplefb_set_present(&framebuffer_console, present_console, 0);
#endif
            if (counter_frequency) lk_simplefb_set_clock(&framebuffer_console, lk_cpu_ticks);
            lk_debug_event("framebuffer.first_row.begin", framebuffer.base);
            lk_simplefb_begin(&framebuffer_console);
            framebuffer_status = lk_log_attach(lk_simplefb_puts, &framebuffer_console);
            lk_simplefb_flush(&framebuffer_console);
            lk_debug_event("framebuffer.background.complete", !framebuffer_console.clear_from);
        }
    }
    if (lk_boot_status.framebuffer_status != 4)
        lk_boot_status.framebuffer_status = !framebuffer_status ? 1 : framebuffer_status == -2 ? 2 : 3;
    (void)trace_phase("boot.replay_us", phase_ticks);
    if (!framebuffer_status) {
        lk_puts("YukinoXNU: simplefb console attached\n");
        LK_DISPLAY_BANNER();
    }
    else if (framebuffer_status == -2) lk_puts("YukinoXNU: no simple-framebuffer description; screen log unavailable\n");
    else lk_puts("YukinoXNU: framebuffer description refused\n");
    lk_boot_status.ram_bytes = memory_map.total_ram;
    lk_boot_status.usable_bytes = memory_map.total_usable;
    lk_boot_status.reserved_ranges = memory_map.reserved_count;
    lk_boot_status.dynamic_requests = memory_map.dynamic_count;
}

__attribute__((unused)) static void report_hardware(void)
{
    const struct lk_hardware_info info = hardware;
    if (!info.cpu_status) {
        lk_puts("YukinoXNU: CPU cores (DSU)="); lk_putdec(info.cores);
        lk_puts(" PEs="); lk_putdec(info.pes);
        lk_puts("\n");
    } else lk_puts("YukinoXNU: CPU cores (hardware)=unknown\n");
    if (!info.dram_status) {
        lk_puts("YukinoXNU: physical RAM (EMI)="); lk_putdec(info.dram.bytes / (1024 * 1024));
        lk_puts(" MiB controllers="); lk_putdec(info.dram.controllers);
        lk_puts(" channels="); lk_putdec(info.dram.channels);
        lk_puts(" max_ranks="); lk_putdec(info.dram.ranks); lk_puts("\n");
    } else lk_puts("YukinoXNU: physical RAM (hardware)=unknown\n");
    lk_debug_event("hardware.cpu.status", (lk_u64)info.cpu_status);
    lk_debug_event("hardware.dram.status", (lk_u64)info.dram_status);
}

_Noreturn void lk_main(lk_u64 x0, lk_u64 x1, lk_u64 x2, lk_u64 x3,
                      lk_u64 exception_level, lk_u64 sctlr)
{
    lk_log_init();
    lk_puts("YukinoXNU Booted\n");
    lk_cpu_enable_icache(exception_level);
    counter_frequency = lk_cpu_counter_frequency();
    boot_ticks = lk_cpu_ticks();
    lk_puts("YukinoXNU: platform=" LK_SOC_VENDOR " name=" LK_SOC_NAME "\n");
    lk_debug_event("entry.el", exception_level);
    lk_boot_status.magic = 0x4c4b424f4f543031ULL;
    lk_boot_status.stage = LK_STAGE_ENTERED;
    lk_boot_status.args[0] = x0;
    lk_boot_status.args[1] = x1;
    lk_boot_status.args[2] = x2;
    lk_boot_status.args[3] = x3;
    lk_boot_status.exception_level = exception_level;
    lk_boot_status.sctlr = sctlr;
    lk_boot_status.image_base = (lk_uptr)__image_start;
    lk_boot_status.image_size = (lk_uptr)__image_end - (lk_uptr)__image_start;
    lk_cpu_log_info("entry");
#ifndef LK_CHOPIN_MINIMAL
    lk_hardware_probe(&hardware);
    lk_u64 smp_ticks = trace_phase(0, 0);
    struct lk_xnu_profile boot_profile = {0};
    lk_platform_xnu_profile(&boot_profile);
    if (!boot_profile.single_cpu)
        lk_smp_boot(hardware.cpu_status ? 0 : hardware.pes, &smp_result);
    (void)trace_phase("boot.smp_us", smp_ticks);
    if (smp_result.requested && lk_smp_handoff(&smp_result, main_continue))
        lk_puts("YukinoXNU: main CPU handoff refused; keeping entry CPU\n");
#endif
    main_continue();
}


#if defined(LK_CHOPIN_NATIVE_XNU) && !defined(LK_CHOPIN_QEMU_AFFINITY)
/* Single-core ownership contract: every non-boot CPU must report
 * PSCI AFFINITY_INFO = OFF(1). ON(0), ON_PENDING(2), negative or unknown
 * returns are contract failures; counts are emitted in the stage record. */
#define PSCI_AFFINITY_INFO64 0xc4000004ULL
static int r4_secondaries_off(lk_u32 *off_count, lk_u32 *on_count, lk_u32 *cpu_count)
{
    struct lk_smp_config c = {0};
    if (off_count) *off_count = 0;
    if (on_count) *on_count = 0;
    if (cpu_count) *cpu_count = 0;
    if (lk_platform_smp_config(hardware.pes, &c) || !c.count) return 3;
    lk_u64 m; __asm__ volatile("mrs %0, mpidr_el1" : "=r"(m)); m &= LK_MPIDR_AFFINITY_MASK;
    if (c.conduit != LK_PSCI_SMC) {
        lk_puts("YukinoXNU: PSCI contract unsupported conduit="); lk_putdec((lk_u32)c.conduit); lk_puts("\n");
        return 3;
    }
    lk_u32 version = (lk_u32)lk_psci_call(c.conduit, 0x84000000ULL, 0, 0, 0);
    lk_u32 major = version >> 16, minor = version & 0xffff;
    lk_puts("YukinoXNU: PSCI version="); lk_putdec(major); lk_puts("."); lk_putdec(minor); lk_puts("\n");
    if (major != 1 || minor > 1) {
        lk_puts("YukinoXNU: PSCI version unsupported (verified contract PSCI 1.x / SMC64)\n");
        return 3;
    }
    const lk_u64 fid = 0xc4000004ULL; /* PSCI 1.0 AFFINITY_INFO, SMC64 (arm64) */
    lk_puts("YukinoXNU: affinity_info_fid="); lk_puthex(fid); lk_puts(" boot_mpidr="); lk_puthex(m); lk_puts("\n");
    lk_s64 states[LK_SMP_MAX_CPUS];
    lk_u32 count = 0;
    for (lk_u32 i = 0; i < c.count; ++i) {
        if (c.affinity[i] == m) continue;
        if (count >= LK_SMP_MAX_CPUS) return 3;
        lk_u64 raw = lk_psci_call(c.conduit, fid, c.affinity[i], 0, 0);
        states[count++] = (lk_s64)raw;
        const char *name = raw == 0 ? "ON" : (raw == 1 ? "OFF" : (raw == 2 ? "ON_PENDING" : "ERROR"));
        lk_puts("YukinoXNU: cpu affinity="); lk_puthex(c.affinity[i]);
        lk_puts(" info="); lk_puthex(raw); lk_puts(" state="); lk_puts(name); lk_puts("\n");
    }
    if (cpu_count) *cpu_count = c.count;
    struct lk_psci_ownership own = {0};
    int result = lk_psci_ownership_eval(states, count, &own);
    if (off_count) *off_count = own.off;
    if (on_count) *on_count = own.on;
    return result;
}
#endif

static void put_signed_decimal(lk_s64 value)
{
    if (value < 0) { lk_puts("-"); lk_putdec((lk_u64)(-value)); }
    else lk_putdec((lk_u64)value);
}

static _Noreturn void main_continue(void)
{
    int prepare_gate_ok = 0;
    const char *prepare_gate_reason = "platform gate not evaluated";
    lk_u64 exception_level = lk_boot_status.exception_level;
    lk_u64 runtime_sctlr = lk_cpu_enable_icache(exception_level);
    lk_cpu_log_info("main");
    /* Discover exclusions before allocating any XNU RAM. */
    inspect_fdt(lk_boot_status.args[0]);
#ifdef LK_CHOPIN_TERMINAL_DIAGNOSTIC
    if (lk_boot_status.fdt_status || lk_boot_status.memory_status)
        lk_terminal_fdt_or_memory_failed();
#endif
#ifdef LK_CHOPIN_MINIMAL
    lk_platform_pmsg_replay(lk_boot_status.args[0], !lk_boot_status.fdt_status,
                            !lk_boot_status.memory_status, lk_log_persist_ready(),
                            minimal_pmsg_status == 0);
#ifndef LK_M26_R3_MENU_ONLY
    lk_platform_minimal_finish();
#endif
#endif
    /* Console ownership and first paint precede optional CPU reporting. */
    lk_puts(exception_level == 2 ? "YukinoXNU: entered at EL2\n" : "YukinoXNU: entered at EL1\n");
    lk_puts((runtime_sctlr & (1U << 12)) ? "YukinoXNU: cache I=on" : "YukinoXNU: cache I=off");
    lk_puts((runtime_sctlr & 4) ? " D=on" : " D=off");
    lk_puts((runtime_sctlr & 1) ? " MMU=on\n" : " MMU=off\n");
    lk_debug_event("cpu.runtime_sctlr", runtime_sctlr);
#ifndef LK_CHOPIN_MINIMAL
    report_hardware();
    if (smp_result.requested) lk_smp_report(&smp_result);
#endif
#ifdef LK_PLATFORM_SECURE_RNG
    struct lk_secure_rng_config firmware_rng;
    if (lk_platform_secure_rng_config(&boot_tree, &firmware_rng) ||
        lk_secure_rng_configure(&firmware_rng))
        lk_puts("YukinoXNU: firmware entropy unavailable\n");
#endif
#ifdef LK_DIAGNOSTIC_RNG
    struct lk_secure_rng_config rng_cfg;
    struct lk_secure_rng_report rng_result;
    lk_puts("YukinoXNU: firmware RNG probe starting\n");
    if (lk_platform_secure_rng_config(&boot_tree, &rng_cfg)) {
        lk_puts("YukinoXNU: firmware RNG probe REFUSED: FDT protocol mismatch\n");
    } else {
        int rng_status = lk_secure_rng_probe(&rng_cfg, &rng_result);
        lk_puts(rng_status ? "YukinoXNU: firmware RNG probe FAIL stage=" : "YukinoXNU: firmware RNG probe PASS stage=");
        lk_putdec(rng_result.stage); lk_puts(" bytes="); lk_putdec(rng_result.bytes);
        lk_puts(" calls="); lk_putdec(rng_result.calls);
        if (rng_result.error) { lk_puts(" status="); lk_puthex(rng_result.error); }
        lk_puts("\n");
    }
#endif
#ifdef LK_DIAGNOSTIC_IRQ
    struct lk_xnu_profile irq_profile = {0};
    struct lk_xnu_io irq_io;
    struct lk_gic_test irq_result;
    lk_platform_xnu_profile(&irq_profile);
    lk_puts("YukinoXNU: Group1 virtual timer IRQ test starting\n");
    if (!irq_profile.resources || irq_profile.resources(&boot_tree, &irq_io)) {
        lk_puts("YukinoXNU: IRQ test refused: platform resources unavailable\n");
    } else {
        int irq_status = lk_gic_timer_test(irq_io.gicd, irq_io.gicr, LK_VIRTUAL_TIMER_IRQ, &irq_result);
        lk_puts(irq_status == -2 ? "YukinoXNU: IRQ test REFUSED stage=" :
                irq_status ? "YukinoXNU: IRQ test FAIL stage=" : "YukinoXNU: IRQ test PASS stage=");
        lk_putdec(irq_result.stage); lk_puts(" intid="); lk_putdec(irq_result.intid);
        lk_puts(" gicr="); lk_puthex(irq_result.redistributor);
        lk_puts(" elapsed_us="); lk_putdec(irq_result.elapsed_us);
        lk_puts(" counter_hz="); lk_putdec(irq_result.frequency);
        lk_puts(" gicd_ctlr="); lk_puthex(irq_result.distributor); lk_puts("\n");
        if (irq_status) {
            lk_puts("YukinoXNU: IRQ detail="); lk_putdec(irq_result.detail);
            lk_puts(" group="); lk_puthex(irq_result.group);
            lk_puts(" priority="); lk_puthex(irq_result.priority);
            lk_puts(" config="); lk_puthex(irq_result.config);
            lk_puts(" enabled="); lk_puthex(irq_result.enabled);
            lk_puts(" pmr="); lk_puthex(irq_result.pmr); lk_puts("\n");
        }
        unsigned char irq_seed[LK_ENTROPY_SEED_SIZE];
        lk_u64 granules;
        __asm__ volatile("mrs %0, id_aa64mmfr0_el1" : "=r"(granules));
        lk_puts("YukinoXNU: XNU preflight MMFR0="); lk_puthex(granules);
        lk_puts(lk_entropy_seed(irq_seed) ? " hardware_entropy=unavailable\n" : " hardware_entropy=ready\n");
        lk_entropy_clear(irq_seed);
    }
#endif
    lk_boot_status.stage = LK_STAGE_PREPARING_XNU;
    if (lk_boot_status.memory_status) {
        xnu_boot = (struct lk_xnu_boot){.status = LK_XNU_NO_MEMORY,
            .unavailable = "Boot memory ownership unavailable"};
    } else {
        struct lk_memory_range initrd = {lk_boot_status.initrd_start,
            lk_boot_status.initrd_end - lk_boot_status.initrd_start};
        struct lk_memory_range source = lk_xnu_embedded_payload();
        int embedded = source.size != 0;
        if (!embedded) source = initrd;
        lk_puts(embedded ? "YukinoXNU: XNU source=embedded bytes=" : "YukinoXNU: XNU source=initrd bytes=");
        lk_putdec(source.size); lk_puts("\n");
#ifdef LK_DEBUG
        lk_puts("YukinoXNU: bootloader initrd bytes="); lk_putdec(initrd.size);
        /* Only inspect an eight-byte prefix inside an actual RAM bank.
         * This is format evidence, never an unbounded dump or a magic scan. */
        for (lk_u32 i = 0; i < memory_map.bank_count && initrd.size >= 8; ++i) {
            if (!lk_memory_range_contains(&memory_map.banks[i], &initrd)) continue;
            lk_u32 low, high;
            if (!lk_probe_read32((const volatile lk_u32 *)(lk_uptr)initrd.base, &low) &&
                !lk_probe_read32((const volatile lk_u32 *)(lk_uptr)(initrd.base + 4), &high)) {
                lk_puts(" head_le="); lk_puthex(((lk_u64)high << 32) | low);
            }
            break;
        }
        lk_puts("\n");
#endif
        int platform_gic_status;
#if defined(LK_CHOPIN_NATIVE_XNU) && !defined(LK_CHOPIN_QEMU_AFFINITY)
        int platform_psci_status = -1, platform_wdt_status = -1;
#endif
        lk_platform_smp_bind_fdt(&boot_tree);
        struct lk_gic_runtime gic_runtime;
        int gic_status = lk_gic_runtime_parse(&boot_tree, &gic_runtime);
        platform_gic_status = gic_status;
        lk_u64 gic_rec[4] = {(lk_u64)(lk_u32)gic_status, gic_runtime.distributor.base,
                             gic_runtime.redistributors.base, gic_runtime.cpus};
        (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_R4_GIC, lk_cpu_ticks(), gic_rec, sizeof(gic_rec));
#if defined(LK_CHOPIN_NATIVE_XNU) && !defined(LK_CHOPIN_QEMU_AFFINITY)
        lk_u32 psci_on = 0, psci_off = 0, psci_cpus = 0;
        int psci_status = r4_secondaries_off(&psci_off, &psci_on, &psci_cpus);
        platform_psci_status = psci_status;
        lk_u64 psci_rec[4] = {(lk_u64)(lk_u32)psci_status, psci_cpus, psci_off, psci_on};
        (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_R4_PSCI, lk_cpu_ticks(), psci_rec, sizeof(psci_rec));
        if (psci_status) lk_puts("YukinoXNU: PSCI secondaries not OFF (ownership contract)\n");
        int wdt_status = lk_platform_wdt_handoff(&boot_tree);
        platform_wdt_status = wdt_status;
        lk_u64 wdt_rec[4] = {(lk_u64)(lk_u32)wdt_status, 0, 0, 0};
        (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_R4_WDT, lk_cpu_ticks(), wdt_rec, sizeof(wdt_rec));
        if (wdt_status) lk_puts("YukinoXNU: WDT ownership handoff FAILED\n");
#endif
        unsigned char seed[LK_ENTROPY_SEED_SIZE];
        lk_u64 entropy_start = lk_cpu_ticks();
        int seed_status = source.size ? lk_entropy_seed(seed) : -1;
        lk_u64 entropy_us = lk_cpu_ticks_to_us(lk_cpu_ticks() - entropy_start, counter_frequency);
        lk_u32 entropy_calls = 0, entropy_bytes = 0;
        lk_platform_entropy_stats(&entropy_calls, &entropy_bytes);
        lk_puts("YukinoXNU: entropy seed status="); lk_putdec((lk_u64)(lk_u32)seed_status);
        lk_puts(" calls="); lk_putdec(entropy_calls);
        lk_puts(" bytes="); lk_putdec(entropy_bytes);
        lk_puts(" us="); lk_putdec(entropy_us);
        lk_puts(seed_status ? " health=rejected\n" : " health=ok\n");
        lk_u64 ent[4] = {(lk_u64)(lk_u32)seed_status, 0, 0, 0};
        (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_R4_ENTROPY, lk_cpu_ticks(), ent, sizeof(ent));
#if defined(LK_XNU_BOOTSTRAP) && defined(LK_DEBUG)
        const struct lk_xnu_trace_config trace = {
            .callback = (lk_uptr)xnu_early_trace,
            .code = {(lk_uptr)__image_start, (lk_uptr)__core_end - (lk_uptr)__image_start},
            .framebuffer = {framebuffer_console.framebuffer.base, framebuffer_console.framebuffer.size},
        };
#endif
        const struct lk_xnu_environment env = {
            .actual_ram = memory_map.total_ram ? memory_map.total_ram : hardware.dram.bytes,
#ifdef LK_XNU_ROOT_PARTITION
            .root_partition=LK_XNU_ROOT_PARTITION,
#endif
#ifdef LK_DISPLAY_DPI
            .display_dpi=LK_DISPLAY_DPI,
#endif
            .boot_affinity = lk_xnu_arch_affinity(), .smp = &smp_result,
            .counter_frequency = counter_frequency, .tree = &boot_tree,
            .random_seed = seed_status ? 0 : seed,
            .framebuffer = handoff_framebuffer.base ? &handoff_framebuffer :
                          (lk_boot_status.framebuffer_status == 1 ? &framebuffer_console.framebuffer : 0),
#if defined(LK_XNU_BOOTSTRAP) && defined(LK_DEBUG)
            .trace = &trace,
#endif
        };
        lk_xnu_prepare(&memory_map, source, &env, &xnu_boot);
        { lk_u64 pr[4] = {(lk_u64)(lk_u32)xnu_boot.status, xnu_boot.physical_base, xnu_boot.size, (lk_u64)xnu_boot.ready}; (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_R4_PREPARE, lk_cpu_ticks(), pr, sizeof(pr)); }
        struct lk_prepare_gate gate = {
            .gic_status = platform_gic_status,
#if defined(LK_CHOPIN_NATIVE_XNU) && !defined(LK_CHOPIN_QEMU_AFFINITY)
            .psci_status = platform_psci_status,
            .wdt_status = platform_wdt_status,
#else
            .psci_status = 0,
            .wdt_status = 0,
#endif
            .prepare_status = xnu_boot.status,
            .ready = xnu_boot.ready,
        };
        int gate_reason = LK_GATE_OK;
        prepare_gate_ok = lk_prepare_gate_eval(&gate, &gate_reason);
        prepare_gate_reason = lk_prepare_gate_text(gate_reason);
        lk_puts("YukinoXNU: platform gate gic="); put_signed_decimal((lk_s64)gate.gic_status);
        lk_puts(" psci="); put_signed_decimal((lk_s64)gate.psci_status);
        lk_puts(" entropy="); put_signed_decimal((lk_s64)seed_status);
        lk_puts(" wdt="); put_signed_decimal((lk_s64)gate.wdt_status);
        lk_puts(" prepare="); put_signed_decimal((lk_s64)gate.prepare_status);
        lk_puts(" ready="); put_signed_decimal((lk_s64)gate.ready);
        lk_puts(prepare_gate_ok ? " => PASS\n" : " => BLOCKED\n");
        if (!prepare_gate_ok || xnu_boot.unavailable) {
            unsigned char reason[32] = {0};
            const char *text = prepare_gate_ok ? xnu_boot.unavailable : prepare_gate_reason;
            for (lk_u32 i = 0; i < 31 && text && text[i]; ++i) reason[i] = (unsigned char)text[i];
            (void)lk_pmsg_diag_emit(LK_PMSG_STAGE_R4_REASON, lk_cpu_ticks(), reason, sizeof(reason));
        }
        lk_entropy_clear(seed);
    }
    lk_boot_status.candidate_base = xnu_boot.physical_base;
    lk_boot_status.candidate_size = xnu_boot.size;
    lk_boot_status.usable_bytes = memory_map.total_usable;
    lk_boot_status.reserved_ranges = memory_map.reserved_count;
    lk_debug_event("xnu.prepare.status", (lk_u64)xnu_boot.status);
#ifdef LK_DIAGNOSTIC_DISPLAY
    if (native_present_needed) {
        lk_simplefb_flush(&framebuffer_console);
        lk_debug_event("display.console.frames", console_frames);
    }
#endif
    if ((lk_boot_status.framebuffer_status == 1 || lk_boot_status.framebuffer_status == 4) && counter_frequency) {
        /* Snapshot before reporting: these extra output lines are not included. */
        struct lk_fb_stats stats = framebuffer_console.stats;
        lk_u64 elapsed = lk_cpu_ticks_to_us(lk_cpu_ticks() - boot_ticks, counter_frequency);
        lk_puts("YukinoXNU: console us: draw="); lk_putdec(lk_cpu_ticks_to_us(stats.render_ticks, counter_frequency));
        lk_puts(" clear="); lk_putdec(lk_cpu_ticks_to_us(stats.clear_ticks, counter_frequency));
        lk_puts(" scroll="); lk_putdec(lk_cpu_ticks_to_us(stats.scroll_ticks, counter_frequency));
        lk_puts(" present="); lk_putdec(lk_cpu_ticks_to_us(stats.present_ticks, counter_frequency));
        lk_puts("\nYukinoXNU: console submits="); lk_putdec(stats.present_calls);
        lk_puts(" first_frame_us=");
        if (first_frame_us) lk_putdec(first_frame_us); else lk_puts("unobserved");
        lk_puts(" startup_us="); lk_putdec(elapsed); lk_puts("\n");
        lk_debug_event("console.counter_hz", counter_frequency);
    }
#ifdef LK_DEBUG
    int pstore_status = lk_pstore_console_check(lk_log_record.text, lk_log_record.length);
    lk_debug_event("pstore.readback.status", (lk_u64)pstore_status);
    /* Redundant recovery frames are for corruption/faults, not every boot. */
    if (pstore_status == -2) lk_log_debug_snapshot();
#endif
#ifdef LK_M26_R3_MENU_ONLY
    boot_entry = (struct lk_memu_entry){
#if defined(LK_M27_HANDOFF)
        .name = prepare_gate_ok ? "XNU handoff READY (prepare ready=1)" : "XNU prepare BLOCKED",
        .unavailable = prepare_gate_ok ? 0 : prepare_gate_reason,
#else
        .name = prepare_gate_ok ? "XNU prepare PASS (ready=1, handoff disabled)" : "XNU prepare BLOCKED",
        .unavailable = prepare_gate_ok ? "R4 prepare-only: XNU handoff not authorized" : prepare_gate_reason,
#endif
        .boot = lk_xnu_enter, .context = &xnu_boot};
#else
    if (!prepare_gate_ok) xnu_boot.unavailable = prepare_gate_reason;
    boot_entry = (struct lk_memu_entry){.name = "XNU",
        .unavailable = xnu_boot.unavailable,
        .boot = lk_xnu_enter, .context = &xnu_boot};
#endif
    if (lk_memu_open(&boot_menu, &boot_entry, 1)) lk_halt();
#ifdef LK_MEMU_MIUIX
    if (framebuffer_console.pixels) {
        boot_menu.render = render_miuix;
        boot_menu.render_context = &framebuffer_console;
        boot_menu.idle = render_idle;
        boot_menu.idle_context = &framebuffer_console;
    }
#endif
    lk_boot_status.stage = LK_STAGE_MENU;
    lk_debug_event("menu.stage", lk_boot_status.stage);
    LK_WATCHDOG_STEP();
    LK_STAGE_REPORT(10, 1);
    lk_memu_run(&boot_menu);
}
