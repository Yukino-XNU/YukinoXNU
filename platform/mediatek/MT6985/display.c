#include <platform/display.h>
#include <lk/memory.h>
#include <lk/log.h>

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static lk_u32 be32(const unsigned char *p)
{
    return ((lk_u32)p[0] << 24) | ((lk_u32)p[1] << 16) | ((lk_u32)p[2] << 8) | p[3];
}

struct resource_query {
    struct mt6985_display_resources result;
    const unsigned char *reg;
    lk_u32 length, seen, address_cells, size_cells, found, compatible;
    int enabled;
};

static int collect(const struct lk_fdt_event *event, void *context)
{
    struct resource_query *q = context;
    if (!event->depth && event->type == LK_FDT_PROPERTY &&
        (equal(event->name, "#address-cells") || equal(event->name, "#size-cells"))) {
        if (event->size != 4 || be32(event->value) != 2) return -1;
        lk_u32 *count = equal(event->name, "#address-cells") ? &q->address_cells : &q->size_cells;
        if ((*count)++) return -1;
    }
    if (event->depth != 1) return 0;
    if (event->type == LK_FDT_NODE_BEGIN) {
        q->reg = 0; q->length = q->seen = q->compatible = 0; q->enabled = 1;
    } else if (event->type == LK_FDT_PROPERTY) {
        lk_u32 bit = equal(event->name, "reg") ? 1 : equal(event->name, "compatible") ? 2 :
                     equal(event->name, "status") ? 4 : 0;
        if (!bit) return 0;
        if (q->seen & bit) return -1;
        q->seen |= bit;
        if (bit == 1) { q->reg = event->value; q->length = event->size; }
        else if (bit == 4) {
            q->enabled = (event->size == 5 && equal((const char *)event->value, "okay")) ||
                         (event->size == 3 && equal((const char *)event->value, "ok"));
        } else {
            for (lk_u32 at = 0; at < event->size;) {
                lk_u32 end = at;
                while (end < event->size && event->value[end]) ++end;
                if (end == at || end == event->size) return -1;
                const char *s = (const char *)event->value + at;
                if (equal(s, "mediatek,mt6985-disp-ovl")) q->compatible |= 1;
                if (equal(s, "mediatek,mt6985-dsi")) q->compatible |= 2;
                if (equal(s, "mediatek,mt6985-disp-mutex")) q->compatible |= 4;
                at = end + 1;
            }
        }
    } else if (event->type == LK_FDT_NODE_END && q->enabled && q->compatible) {
        if (!q->reg || q->length < 16 || q->length % 16 || be32(q->reg)) return -1;
        lk_u32 base = be32(q->reg + 4), bit = 0;
        struct lk_memory_range *range = 0;
        if (q->compatible == 1 && base == 0x14402000) { bit = 1; range = &q->result.ovl; }
        else if (q->compatible == 2 && base == 0x1400d000) { bit = 2; range = &q->result.dsi; }
        else if (q->compatible == 4 && base == 0x14001000) { bit = 4; range = &q->result.mutex; }
        else return 0; /* Other OVL/DSI instances are not probed or powered up. */
        if ((q->found & bit) || be32(q->reg + 8) || be32(q->reg + 12) != 0x1000) return -1;
        if (bit != 4 && q->length != 16) return -1;
        if (bit == 4) {
            if (q->length != 64) return -1;
            const lk_u32 banks[] = {0x14001000, 0x14201000, 0x14401000, 0x14601000};
            for (lk_u32 i = 0; i < 4; ++i) {
                const unsigned char *p = q->reg + i * 16;
                if (be32(p) || be32(p + 4) != banks[i] || be32(p + 8) || be32(p + 12) != 0x1000)
                    return -1;
            }
            q->result.ovl_mutex = (struct lk_memory_range){0x14401000, 0x1000};
        }
        q->found |= bit;
        *range = (struct lk_memory_range){base, 0x1000};
    }
    return 0;
}

int mt6985_display_resources(const struct lk_fdt *tree, struct mt6985_display_resources *resources)
{
    if (!tree || !resources) return -1;
    struct resource_query q = {0};
    if (lk_fdt_visit(tree, collect, &q) || !q.address_cells || !q.size_cells) return -1;
    if (q.found != 7) return -2;
    *resources = q.result;
    return 0;
}

static lk_u32 read_reg(volatile lk_u32 *base, lk_u32 offset) { return base[offset / 4]; }
static void write_reg(volatile lk_u32 *base, lk_u32 offset, lk_u32 value) { base[offset / 4] = value; }
static void barrier(void)
{
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}

static int refuse(struct mt6985_display_scanout *s, enum mt6985_display_refusal reason)
{
    s->refusal = reason;
    return reason == MT6985_DISPLAY_BUSY ? -4 : -3;
}

const char *mt6985_display_refusal_name(enum mt6985_display_refusal reason)
{
    static const char names[][64] = {
        "accepted", "OVL disabled", "unsupported physical layer mask", "extended layers enabled",
        "DSI command path unavailable", "DSI reset, dual link or video mode", "unsupported linear layout or alpha",
        "unsupported pixel format", "framebuffer outside reservation or invalid geometry",
        "ambiguous or unsupported mutex", "scanout changed before submission", "DSI busy timeout",
        "unsupported DSI start mode",
    };
    return (lk_u32)reason < sizeof(names) / sizeof(names[0]) ? names[reason] : "unknown";
}

#ifdef LK_DEBUG
static void dump_bank(const char *name, volatile lk_u32 *base, const lk_u32 *offsets, lk_u32 count)
{
    lk_debug_event(name, (lk_uptr)base);
    for (lk_u32 i = 0; i < count; ++i) {
        /* The preceding address survives even if the following MMIO read faults. */
        lk_debug_event("display.read", (lk_uptr)base + offsets[i]);
        lk_debug_event("display.value", read_reg(base, offsets[i]));
    }
}

void mt6985_display_debug_dump(const struct mt6985_display_view *v)
{
    if (!v || !v->ovl || !v->dsi || !v->mutex || !v->ovl_mutex) return;
    static const lk_u32 ovl[] = {
        0x0c,0x20,0x24,0x2c,0x2d0,0x324,
        0x30,0x38,0x3c,0x40,0x44,0x4c,0xc0,0xf40,0xf4c,
        0x50,0x58,0x5c,0x60,0x64,0x6c,0xe0,0xf60,0xf6c,
    };
    static const lk_u32 dsi[] = {0,0x0c,0x10,0x14,0x18,0x1c,0x38,0x60,0x6c,0x104,0xd00};
    dump_bank("display.OVL0_2L",v->ovl,ovl,sizeof(ovl)/sizeof(ovl[0]));
    dump_bank("display.DSI0",v->dsi,dsi,sizeof(dsi)/sizeof(dsi[0]));
    for (lk_u32 id = 0; id < 10; ++id) {
        lk_u32 offsets[] = {0x20+id*0x20,0x2c+id*0x20,0x30+id*0x20};
        dump_bank("display.mutex",v->mutex,offsets,3);
        dump_bank("display.OVL_mutex",v->ovl_mutex,offsets,3);
    }
}
#endif

int mt6985_display_capture(const struct mt6985_display_view *view,
                          const struct lk_memory_range *reserved,
                          struct mt6985_display_scanout *s)
{
    if (!s) return -1;
    if (!view || !reserved) { s->valid = 0; return -1; }
    struct mt6985_display_view v = *view;
    memset(s, 0, sizeof(*s));
    if (!v.ovl || !v.dsi || !v.mutex || !v.ovl_mutex ||
        (((lk_uptr)v.ovl | (lk_uptr)v.dsi | (lk_uptr)v.mutex | (lk_uptr)v.ovl_mutex) & 3) ||
        !reserved->base || !reserved->size || reserved->size > ~(lk_u64)0 - reserved->base) return -1;
    s->view = v;
    lk_u32 *r = s->raw;
    r[0] = read_reg(v.ovl, 0x0c); r[1] = read_reg(v.ovl, 0x2c);
    r[2] = read_reg(v.ovl, 0x24); r[3] = read_reg(v.ovl, 0x20);
    r[4] = read_reg(v.ovl, 0x324);
    r[14] = read_reg(v.dsi, 0x10); r[15] = read_reg(v.dsi, 0x14);
    r[16] = read_reg(v.dsi, 0x0c); r[17] = read_reg(v.dsi, 0x60);
    r[20] = read_reg(v.mutex, 0x30); r[21] = read_reg(v.ovl_mutex, 0x30);
    r[22] = read_reg(v.mutex, 0x2c); r[23] = read_reg(v.ovl_mutex, 0x2c);
    if (!(r[0] & 1)) return refuse(s, MT6985_DISPLAY_OVL_OFF);
    if (!(r[1] & 3) || (r[1] & 0x1fc)) return refuse(s, MT6985_DISPLAY_LAYERS);
    if (r[4] & 7) return refuse(s, MT6985_DISPLAY_EXT_LAYERS);
    if ((r[14] & 0x15) || (r[15] & 3)) return refuse(s, MT6985_DISPLAY_DSI_MODE);
    if (!(r[14] & 2)) {
        /* The CRC-verified corot boot handoff leaves DSI_EN clear while the
         * clock lane, data lanes and original memory-write packet are set.
         * Adopt only that footprint; present restores EN before triggering.
         */
        r[25] = read_reg(v.dsi, 0x18); r[26] = read_reg(v.dsi, 0x104);
        r[27] = read_reg(v.dsi, 0xd00);
        if ((r[25] & 0x3c) != 0x3c || (r[26] & 7) != 1 ||
            (r[17] & 0x780ff) != 0x8001 || r[27] != 0x002c3909)
            return refuse(s, MT6985_DISPLAY_DSI_OFF);
    }
    /* Physical layer 1 is above layer 0. A full-ROI opaque render in the
     * highest enabled physical layer covers lower layers without disabling
     * them or changing their buffers. Extended layers remain unsupported.
     */
    s->layer = (r[1] & 2) ? 1 : 0;
    lk_u32 layer = s->layer, delta = 0x20 * layer;
    r[5] = read_reg(v.ovl, 0x30 + delta); r[6] = read_reg(v.ovl, 0x38 + delta);
    r[7] = read_reg(v.ovl, 0x3c + delta); r[8] = read_reg(v.ovl, 0x4c + delta);
    r[9] = read_reg(v.ovl, 0x44 + delta); r[10] = read_reg(v.ovl, 0x40 + delta);
    r[11] = read_reg(v.ovl, 0xf40 + delta); r[12] = read_reg(v.ovl, 0xf4c + delta);
    r[13] = read_reg(v.ovl, 0x2d0);
    r[24] = read_reg(v.ovl, 0xc0 + delta);
    /* Refuse compression, rotation, clipping, scaling, color-key, non-memory
     * layers and 10/16-bit extended formats; do not reinterpret them as linear.
     */
    if ((r[2] & (1U << (layer + 4))) || (r[5] & 0xfaf00e00U) || !(r[24] & 1) ||
        ((r[5] & 0x100) && (r[5] & 255) != 255) ||
        r[7] || r[8] || r[3] != r[6] || ((r[13] >> (layer * 4)) & 3)) return refuse(s, MT6985_DISPLAY_LAYOUT);
    lk_u32 format = (r[5] >> 12) & 15, swapped = (r[5] >> 24) & 1;
    struct lk_framebuffer fb = {
        .base = ((lk_u64)(r[12] & 15) << 32) | r[11],
        .width = r[6] & 0x1fff, .height = (r[6] >> 16) & 0x1fff,
        .stride = (r[9] & 0xffff) | ((r[10] & 15) << 16),
    };
    if (format == 2) fb.format = swapped ? LK_PIXEL_ABGR8888 : LK_PIXEL_ARGB8888;
    else if (format == 3) fb.format = swapped ? LK_PIXEL_BGRA8888 : LK_PIXEL_RGBA8888;
    else return refuse(s, MT6985_DISPLAY_FORMAT);
    fb.size = (lk_u64)fb.stride * fb.height;
    if (lk_simplefb_validate(&fb) || fb.base < reserved->base || fb.size > reserved->size ||
        fb.base - reserved->base > reserved->size - fb.size) return refuse(s, MT6985_DISPLAY_BOUNDS);
    for (lk_u32 id = 0; id < 10; ++id) {
        lk_u32 offset = id * 0x20;
        if (!(read_reg(v.mutex, 0x30 + offset) & (1U << 20)) ||
            !(read_reg(v.ovl_mutex, 0x30 + offset) & 1)) continue;
        r[18] |= 1U << id;
        if ((read_reg(v.mutex, 0x2c + offset) & 7) ||
            (read_reg(v.ovl_mutex, 0x2c + offset) & 7)) { r[19] |= 1U << id; continue; }
        s->mutex_id = id;
    }
    if (!r[18] || (r[18] & (r[18] - 1)) || r[19]) return refuse(s, MT6985_DISPLAY_MUTEX);
    s->framebuffer = fb; s->valid = 1;
    return 0;
}

static int wait_idle(volatile lk_u32 *dsi)
{
    for (lk_u32 i = 0; i < 20000000U; ++i) if (!(read_reg(dsi, 0x0c) & (1U << 31))) return 0;
    return -4;
}

int mt6985_display_present(struct mt6985_display_scanout *s)
{
    if (!s || !s->valid || s->mutex_id >= 10) return -1;
    struct mt6985_display_scanout current;
    struct lk_memory_range range = {s->framebuffer.base, s->framebuffer.size};
    if (mt6985_display_capture(&s->view, &range, &current) || current.mutex_id != s->mutex_id || current.layer != s->layer ||
        current.framebuffer.base != s->framebuffer.base || current.framebuffer.width != s->framebuffer.width ||
        current.framebuffer.height != s->framebuffer.height || current.framebuffer.stride != s->framebuffer.stride ||
        current.framebuffer.format != s->framebuffer.format) return refuse(s, MT6985_DISPLAY_CHANGED);
    volatile lk_u32 *dsi = s->view.dsi;
    if (wait_idle(dsi)) return refuse(s, MT6985_DISPLAY_BUSY);
    lk_u32 start = read_reg(dsi, 0), queue = read_reg(dsi, 0x60);
    if (start & ~1U) return refuse(s, MT6985_DISPLAY_START_MODE);
    if (!(current.raw[14] & 2)) {
        lk_debug_event("display.DSI.enable.before", current.raw[14]);
        /* Same EN-only operation as corot's mtk_dsi_enable(); no reset,
         * PHY, timing, DSC, power-domain or clock programming here.
         */
        write_reg(dsi, 0x10, current.raw[14] | 2);
        barrier();
        lk_u32 control = read_reg(dsi, 0x10);
        lk_debug_event("display.DSI.enable.after", control);
        if (!(control & 2)) return refuse(s, MT6985_DISPLAY_DSI_OFF);
    }
    barrier(); /* Publish rendered pixels before DMA starts (entry D-cache off). */
    /* MT6985 uses CMDQ0=0xd00. BL2_EXT +0x34c20 and the corot kernel both
     * submit this DCS memory-write packet before toggling DSI START.
     */
    write_reg(dsi, 0xd00, 0x002c3909);
    write_reg(dsi, 0x60, (queue & ~0x700ffU) | 0x8001U);
    write_reg(dsi, 0x6c, read_reg(dsi, 0x6c) | (1U << 16));
    lk_u32 offset = s->mutex_id * 0x20;
    write_reg(s->view.mutex, 0x20 + offset, 1);
    write_reg(s->view.ovl_mutex, 0x20 + offset, 1);
    barrier();
    write_reg(dsi, 0, start & ~1U);
    barrier();
    write_reg(dsi, 0, start | 1U);
    barrier();
    if (wait_idle(dsi)) return refuse(s, MT6985_DISPLAY_BUSY);
    /* A submitted START alone does not prove scanout. Observe latched command
     * or frame completion, without clearing interrupt status or resetting it.
     */
    for (lk_u32 i = 0; i < 2000000U; ++i) {
        s->irq_after = read_reg(dsi, 0x0c);
        if (s->irq_after & 0x12) break;
    }
    lk_debug_event("display.present.intsta", s->irq_after);
    s->refusal = MT6985_DISPLAY_ACCEPTED;
    return 0;
}
