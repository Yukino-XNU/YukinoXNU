#include <lk/fdt.h>
#include <lk/memory_map.h>

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static lk_u64 cells(const unsigned char *p, lk_u32 count)
{
    lk_u64 value = 0;
    for (lk_u32 i = 0; i < count * 4; ++i) value = (value << 8) | p[i];
    return value;
}

struct resource_query {
    const char *compatible;
    lk_u64 first_address;
    const unsigned char *reg, *selected;
    lk_u32 length, selected_length, seen, address_cells, size_cells;
    int matched, enabled;
};

static int collect(const struct lk_fdt_event *event, void *context)
{
    struct resource_query *q = context;
    if (!event->depth && event->type == LK_FDT_PROPERTY) {
        lk_u32 *count = equal(event->name, "#address-cells") ? &q->address_cells :
                        equal(event->name, "#size-cells") ? &q->size_cells : 0;
        if (count) {
            if (*count || event->size != 4) return -1;
            lk_u64 value = cells(event->value, 1);
            if (value != 1 && value != 2) return -1;
            *count = (lk_u32)value;
        }
    }
    if (event->depth != 1) return 0;
    if (event->type == LK_FDT_NODE_BEGIN) {
        q->reg = 0; q->length = q->seen = 0;
        q->matched = 0; q->enabled = 1;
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
                if (equal((const char *)event->value + at, q->compatible)) q->matched = 1;
                at = end + 1;
            }
        }
    } else if (event->type == LK_FDT_NODE_END && q->enabled && q->matched) {
        lk_u32 stride = (q->address_cells + q->size_cells) * 4;
        if (!q->address_cells || !q->size_cells || !q->reg || !q->length ||
            q->length % stride) return -1;
        if (cells(q->reg, q->address_cells) != q->first_address) return 0;
        if (q->selected) return -1;
        q->selected = q->reg; q->selected_length = q->length;
    }
    return 0;
}

int lk_fdt_root_resources(const struct lk_fdt *tree, const char *compatible,
                          lk_u64 first_address, struct lk_memory_range *ranges,
                          lk_u32 capacity, lk_u32 *count)
{
    if (count) *count = 0;
    if (!tree || !compatible || !*compatible || !ranges || !capacity || !count) return -1;
    struct resource_query q = {.compatible = compatible, .first_address = first_address};
    if (lk_fdt_visit(tree, collect, &q) || !q.address_cells || !q.size_cells) return -1;
    if (!q.selected) return -2;
    lk_u32 stride = (q.address_cells + q.size_cells) * 4;
    lk_u32 found = q.selected_length / stride;
    if (found > capacity) return -1;
    /* Validate the entire result before changing caller-owned ranges. */
    for (lk_u32 i = 0; i < found; ++i) {
        const unsigned char *p = q.selected + i * stride;
        lk_u64 base = cells(p, q.address_cells);
        lk_u64 size = cells(p + q.address_cells * 4, q.size_cells);
        if (!size || size > ~(lk_u64)0 - base) return -1;
    }
    for (lk_u32 i = 0; i < found; ++i) {
        const unsigned char *p = q.selected + i * stride;
        ranges[i] = (struct lk_memory_range){cells(p, q.address_cells),
                                              cells(p + q.address_cells * 4, q.size_cells)};
    }
    *count = found;
    return 0;
}
