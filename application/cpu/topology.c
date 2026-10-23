#include <lk/cpu.h>

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static lk_u32 be32(const unsigned char *p)
{
    return (lk_u32)p[0] << 24 | (lk_u32)p[1] << 16 | (lk_u32)p[2] << 8 | p[3];
}

static int string_is(const struct lk_fdt_event *e, const char *wanted)
{
    lk_u32 i = 0;
    while (wanted[i] && i < e->size && e->value[i] == (unsigned char)wanted[i]) ++i;
    return !wanted[i] && i + 1 == e->size && !e->value[i];
}

struct discovery {
    struct lk_cpu_topology topology;
    lk_u64 ids[LK_CPU_MAX_CORES];
    lk_u32 found, inside, address_cells, seen_address, seen_size;
    lk_u32 seen_type, seen_reg, seen_status, cpu, enabled, reg_size;
    const unsigned char *reg;
};

static int collect(const struct lk_fdt_event *e, void *context)
{
    struct discovery *d = context;
    if (e->type == LK_FDT_NODE_BEGIN) {
        if (e->depth == 1) {
            d->inside = equal(e->name, "cpus");
            if (d->inside && d->found++) return -1;
        }
        if (d->inside && e->depth == 2) {
            if (!d->seen_address || !d->seen_size) return -1;
            d->seen_type = d->seen_reg = d->seen_status = d->cpu = d->reg_size = 0;
            d->reg = 0;
            d->enabled = 1;
        }
    } else if (e->type == LK_FDT_PROPERTY && d->inside) {
        if (e->depth == 1) {
            if (equal(e->name, "#address-cells")) {
                if (d->seen_address++ || e->size != 4) return -1;
                d->address_cells = be32(e->value);
                if (d->address_cells != 1 && d->address_cells != 2) return -1;
            } else if (equal(e->name, "#size-cells")) {
                if (d->seen_size++ || e->size != 4 || be32(e->value)) return -1;
            }
        } else if (e->depth == 2) {
            if (equal(e->name, "device_type")) {
                if (d->seen_type++) return -1;
                d->cpu = string_is(e, "cpu");
            } else if (equal(e->name, "reg")) {
                if (d->seen_reg++) return -1;
                d->reg = e->value; d->reg_size = e->size;
            } else if (equal(e->name, "status")) {
                if (d->seen_status++ || !e->size || e->value[e->size - 1]) return -1;
                d->enabled = string_is(e, "okay") || string_is(e, "ok");
            }
        }
    } else if (e->type == LK_FDT_NODE_END && d->inside) {
        if (e->depth == 2 && d->cpu) {
            if (!d->reg || d->reg_size != d->address_cells * 4 ||
                d->topology.described == LK_CPU_MAX_CORES) return -1;
            lk_u64 id = be32(d->reg);
            if (d->address_cells == 2) id = id << 32 | be32(d->reg + 4);
            /* ARM64 affinity fields Aff3:Aff2:Aff1:Aff0; reserved bits are zero. */
            if (id & ~0xff00ffffffULL) return -1;
            for (lk_u32 i = 0; i < d->topology.described; ++i) if (d->ids[i] == id) return -1;
            d->ids[d->topology.described++] = id;
            d->topology.enabled += d->enabled;
        }
        if (e->depth == 1) d->inside = 0;
    }
    return 0;
}

int lk_cpu_topology_from_fdt(const struct lk_fdt *tree, struct lk_cpu_topology *topology)
{
    if (!topology) return -1;
    *topology = (struct lk_cpu_topology){0};
    if (!tree) return -1;
    struct discovery d = {0};
    if (lk_fdt_visit(tree, collect, &d)) return -1;
    if (!d.found) return -2;
    if (!d.topology.described) return -1;
    *topology = d.topology;
    return 0;
}
