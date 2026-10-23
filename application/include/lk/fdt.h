#pragma once

#include <lk/types.h>

#define LK_FDT_MAX_SIZE (2U * 1024U * 1024U)

struct lk_fdt {
    const unsigned char *data;
    lk_u32 total_size;
    lk_u32 structure_offset;
    lk_u32 structure_size;
    lk_u32 strings_offset;
    lk_u32 strings_size;
    lk_u32 reserve_offset;
    lk_u32 reserve_count;
};

struct lk_memory_range;

enum lk_fdt_event_type { LK_FDT_NODE_BEGIN, LK_FDT_PROPERTY, LK_FDT_NODE_END };

struct lk_fdt_event {
    enum lk_fdt_event_type type;
    lk_u32 depth; /* Root is depth zero. */
    const char *name;
    const unsigned char *value;
    lk_u32 size;
};

typedef int (*lk_fdt_visitor)(const struct lk_fdt_event *event, void *context);

/* Caller must supply a readable buffer of at least capacity bytes. */
int lk_fdt_open(const void *data, lk_u64 capacity, struct lk_fdt *tree);
/* Returns 0 on success, -1 for malformed input and -2 when absent. */
int lk_fdt_chosen_u64(const struct lk_fdt *tree, const char *name, lk_u64 *value);
/* Visitors return zero to continue, or a negative error to abort. */
int lk_fdt_visit(const struct lk_fdt *tree, lk_fdt_visitor visitor, void *context);
int lk_fdt_chosen_property(const struct lk_fdt *tree, const char *name,
                           const unsigned char **value, lk_u32 *size);
int lk_fdt_reservation(const struct lk_fdt *tree, lk_u32 index,
                       lk_u64 *address, lk_u64 *size);
/* Find one enabled direct child of the root by compatible and first reg
 * address. Explicit one/two-cell root addresses and sizes are supported.
 * Nested buses require address translation and are deliberately not searched.
 * Returns -2 if absent, -1 for malformed/duplicate input or insufficient space.
 * Count is zero on failure; output ranges are only written on success.
 */
int lk_fdt_root_resources(const struct lk_fdt *tree, const char *compatible,
                          lk_u64 first_address, struct lk_memory_range *ranges,
                          lk_u32 capacity, lk_u32 *count);
