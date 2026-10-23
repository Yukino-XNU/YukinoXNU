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
};

/* Caller must supply a readable buffer of at least capacity bytes. */
int lk_fdt_open(const void *data, lk_u64 capacity, struct lk_fdt *tree);
/* Returns 0 on success, -1 for malformed input and -2 when absent. */
int lk_fdt_chosen_u64(const struct lk_fdt *tree, const char *name, lk_u64 *value);
