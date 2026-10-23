#include <lk/fdt.h>

static lk_u32 be32(const unsigned char *p)
{
    return ((lk_u32)p[0] << 24) | ((lk_u32)p[1] << 16) |
           ((lk_u32)p[2] << 8) | p[3];
}

static lk_u64 be64(const unsigned char *p)
{
    return ((lk_u64)be32(p) << 32) | be32(p + 4);
}

static int range(lk_u32 offset, lk_u32 size, lk_u32 total)
{
    return offset <= total && size <= total - offset;
}

static int overlap(lk_u32 a, lk_u32 an, lk_u32 b, lk_u32 bn)
{
    return an && bn && a < b + bn && b < a + an;
}

static int bounded_string(const unsigned char *s, lk_u32 available, lk_u32 *size)
{
    for (lk_u32 i = 0; i < available; ++i) {
        if (s[i] == 0) {
            *size = i + 1;
            return 1;
        }
    }
    return 0;
}

static int equal(const unsigned char *a, const char *b)
{
    while (*a && *a == (unsigned char)*b) {
        ++a;
        ++b;
    }
    return *a == (unsigned char)*b;
}

static int walk(const struct lk_fdt *tree, const char *wanted, lk_u64 *result,
                lk_fdt_visitor visitor, void *context)
{
    const unsigned char *s = tree->data + tree->structure_offset;
    const unsigned char *strings = tree->data + tree->strings_offset;
    lk_u32 at = 0, depth = 0;
    int root_seen = 0, chosen_seen = 0, in_chosen = 0, found = 0;
    unsigned char properties_allowed[64];
    while (range(at, 4, tree->structure_size)) {
        lk_u32 token = be32(s + at);
        at += 4;
        if (token == 1) {
            lk_u32 length;
            if (depth >= 64 || (!depth && root_seen) ||
                !bounded_string(s + at, tree->structure_size - at, &length)) {
                return -1;
            }
            if (!depth) {
                if (length != 1) return -1;
                root_seen = 1;
            }
            if (depth == 1 && equal(s + at, "chosen")) {
                if (chosen_seen) return -1;
                chosen_seen = in_chosen = 1;
            }
            if (depth) properties_allowed[depth - 1] = 0;
            properties_allowed[depth] = 1;
            if (visitor) {
                struct lk_fdt_event event = {
                    .type = LK_FDT_NODE_BEGIN, .depth = depth,
                    .name = (const char *)(s + at), .size = length - 1,
                };
                int status = visitor(&event, context);
                if (status) return status < 0 ? status : -1;
            }
            ++depth;
            at = (at + length + 3) & ~3U;
            if (at > tree->structure_size) return -1;
        } else if (token == 2) {
            if (!depth) return -1;
            if (visitor) {
                struct lk_fdt_event event = {.type = LK_FDT_NODE_END, .depth = depth - 1};
                int status = visitor(&event, context);
                if (status) return status < 0 ? status : -1;
            }
            if (depth == 2) in_chosen = 0;
            --depth;
        } else if (token == 3) {
            lk_u32 string_size;
            if (!depth || !properties_allowed[depth - 1] ||
                !range(at, 8, tree->structure_size)) return -1;
            lk_u32 length = be32(s + at);
            lk_u32 name_offset = be32(s + at + 4);
            at += 8;
            if (!range(at, length, tree->structure_size) ||
                name_offset >= tree->strings_size ||
                !bounded_string(strings + name_offset,
                                tree->strings_size - name_offset, &string_size)) {
                return -1;
            }
            if (wanted && depth == 2 && in_chosen &&
                equal(strings + name_offset, wanted)) {
                if (found || (length != 4 && length != 8)) return -1;
                *result = length == 4 ? be32(s + at) : be64(s + at);
                found = 1;
            }
            if (visitor) {
                struct lk_fdt_event event = {
                    .type = LK_FDT_PROPERTY, .depth = depth - 1,
                    .name = (const char *)(strings + name_offset),
                    .value = s + at, .size = length,
                };
                int status = visitor(&event, context);
                if (status) return status < 0 ? status : -1;
            }
            at = (at + length + 3) & ~3U;
            if (at > tree->structure_size) return -1;
        } else if (token == 4) {
            continue;
        } else if (token == 9) {
            if (depth || !root_seen || at != tree->structure_size) return -1;
            return wanted && !found ? -2 : 0;
        } else {
            return -1;
        }
    }
    return -1;
}

int lk_fdt_open(const void *data, lk_u64 capacity, struct lk_fdt *tree)
{
    if (!data || !tree || capacity < 40) return -1;
    const unsigned char *p = data;
    lk_u32 total = be32(p + 4), reserve = be32(p + 16);
    lk_u32 version = be32(p + 20), compatible = be32(p + 24);
    if (be32(p) != 0xd00dfeed || total < 40 || total > capacity ||
        total > LK_FDT_MAX_SIZE || version < 17 || compatible > 17 ||
        compatible > version || reserve < 40 || (reserve & 7)) return -1;
    struct lk_fdt candidate = {
        .data = p, .total_size = total,
        .structure_offset = be32(p + 8), .structure_size = be32(p + 36),
        .strings_offset = be32(p + 12), .strings_size = be32(p + 32),
        .reserve_offset = reserve,
    };
    if (candidate.structure_offset < 40 || candidate.strings_offset < 40 ||
        (candidate.structure_offset & 3) || (candidate.structure_size & 3) ||
        !range(candidate.structure_offset, candidate.structure_size, total) ||
        !range(candidate.strings_offset, candidate.strings_size, total) ||
        overlap(candidate.structure_offset, candidate.structure_size,
                candidate.strings_offset, candidate.strings_size)) return -1;
    lk_u32 end = reserve;
    for (;;) {
        if (!range(end, 16, total)) return -1;
        lk_u64 address = be64(p + end), size = be64(p + end + 8);
        end += 16;
        if (!address && !size) break;
        if (size > ~(lk_u64)0 - address) return -1;
    }
    candidate.reserve_count = (end - reserve) / 16 - 1;
    if (overlap(reserve, end - reserve, candidate.structure_offset, candidate.structure_size) ||
        overlap(reserve, end - reserve, candidate.strings_offset, candidate.strings_size) ||
        walk(&candidate, 0, 0, 0, 0)) return -1;
    *tree = candidate;
    return 0;
}

int lk_fdt_chosen_u64(const struct lk_fdt *tree, const char *name, lk_u64 *value)
{
    if (!tree || !name || !value) return -1;
    lk_u64 candidate = 0;
    int status = walk(tree, name, &candidate, 0, 0);
    if (!status) *value = candidate;
    return status;
}

int lk_fdt_visit(const struct lk_fdt *tree, lk_fdt_visitor visitor, void *context)
{
    if (!tree || !visitor) return -1;
    return walk(tree, 0, 0, visitor, context);
}

struct chosen_query {
    const char *name;
    const unsigned char *value;
    lk_u32 size;
    int inside;
};

static int chosen_property(const struct lk_fdt_event *event, void *context)
{
    struct chosen_query *query = context;
    if (event->depth == 1 && event->type == LK_FDT_NODE_BEGIN) {
        query->inside = equal((const unsigned char *)event->name, "chosen");
    } else if (event->depth == 1 && event->type == LK_FDT_NODE_END) {
        query->inside = 0;
    } else if (event->depth == 1 && event->type == LK_FDT_PROPERTY && query->inside &&
               equal((const unsigned char *)event->name, query->name)) {
        if (query->value) return -1;
        query->value = event->value;
        query->size = event->size;
    }
    return 0;
}

int lk_fdt_chosen_property(const struct lk_fdt *tree, const char *name,
                           const unsigned char **value, lk_u32 *size)
{
    if (!tree || !name || !value || !size) return -1;
    struct chosen_query query = {.name = name};
    int status = lk_fdt_visit(tree, chosen_property, &query);
    if (status) return status;
    if (!query.value) return -2;
    *value = query.value;
    *size = query.size;
    return 0;
}

int lk_fdt_reservation(const struct lk_fdt *tree, lk_u32 index,
                       lk_u64 *address, lk_u64 *size)
{
    if (!tree || !address || !size) return -1;
    if (index >= tree->reserve_count) return -2;
    lk_u64 offset = (lk_u64)tree->reserve_offset + (lk_u64)index * 16;
    if (offset > tree->total_size || tree->total_size - offset < 16) return -1;
    *address = be64(tree->data + offset);
    *size = be64(tree->data + offset + 8);
    return 0;
}
