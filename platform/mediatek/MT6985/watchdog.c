#include <platform/watchdog.h>
#include <lk/memory.h>

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static lk_u32 be32(const unsigned char *p)
{
    return ((lk_u32)p[0] << 24) | ((lk_u32)p[1] << 16) | ((lk_u32)p[2] << 8) | p[3];
}

struct query {
    const unsigned char *reg;
    lk_u32 reg_size, seen, address_cells, size_cells;
    int compatible, enabled, found;
    struct lk_memory_range range;
};

static int visit(const struct lk_fdt_event *event, void *context)
{
    struct query *q = context;
    if (!event->depth && event->type == LK_FDT_PROPERTY) {
        if (equal(event->name, "#address-cells") || equal(event->name, "#size-cells")) {
            if (event->size != 4 || be32(event->value) != 2) return -1;
            lk_u32 *field = equal(event->name, "#address-cells") ? &q->address_cells : &q->size_cells;
            if ((*field)++) return -1;
        }
    }
    if (event->depth != 1) return 0;
    if (event->type == LK_FDT_NODE_BEGIN) {
        q->reg = 0; q->reg_size = q->seen = 0;
        q->compatible = 0; q->enabled = 1;
    } else if (event->type == LK_FDT_PROPERTY) {
        lk_u32 bit = equal(event->name, "compatible") ? 1 : equal(event->name, "reg") ? 2 :
                     equal(event->name, "status") ? 4 : 0;
        if (!bit) return 0;
        if (q->seen & bit) return -1;
        q->seen |= bit;
        if (bit == 1) {
            for (lk_u32 at = 0; at < event->size;) {
                lk_u32 end = at;
                while (end < event->size && event->value[end]) ++end;
                if (end == event->size || end == at) return -1;
                if (equal((const char *)event->value + at, "mediatek,mt6985-wdt")) q->compatible = 1;
                at = end + 1;
            }
        } else if (bit == 2) {
            q->reg = event->value; q->reg_size = event->size;
        } else {
            q->enabled = (event->size == 5 && equal((const char *)event->value, "okay")) ||
                         (event->size == 3 && equal((const char *)event->value, "ok"));
        }
    } else if (event->type == LK_FDT_NODE_END && q->compatible && q->enabled) {
        if (q->found++ || q->reg_size != 16 || !q->reg ||
            be32(q->reg) || be32(q->reg + 4) != 0x1c007000 ||
            be32(q->reg + 8) || be32(q->reg + 12) != 0x100) return -1;
        q->range = (struct lk_memory_range){0x1c007000, 0x100};
    }
    return 0;
}

int mt6985_watchdog_resource(const struct lk_fdt *tree, struct lk_memory_range *range)
{
    if (!tree || !range) return -1;
    struct query query = {0};
    if (lk_fdt_visit(tree, visit, &query) || !query.address_cells || !query.size_cells) return -1;
    if (!query.found) return -2;
    *range = query.range;
    return 0;
}

int mt6985_watchdog_stop(volatile void *mapping, lk_u64 size,
                        lk_u32 *before, lk_u32 *after)
{
    if (!mapping || ((lk_uptr)mapping & 3) || size < 4 || !before || !after) return -1;
    volatile lk_u32 *mode = mapping;
    *before = *mode;
    if (*before == ~(lk_u32)0) return -1;
    /* Original corot LK +0x36704..0x3671c and the stock kernel stop path
     * independently use MODE_KEY=0x22000000 and clear only EN (bit 0).
     */
    if (*before & 1U) {
        *mode = (*before & ~1U) | 0x22000000U;
#if defined(__aarch64__)
        __asm__ volatile("dsb sy" ::: "memory");
#else
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
    }
    *after = *mode;
    return (*after & 1U) ? -1 : 0;
}
