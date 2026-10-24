#pragma once
#include <lk/block.h>
#include <lk/memory_map.h>
struct lk_fdt;
int mt6985_ufs_resources(const struct lk_fdt *, struct lk_memory_range *);
/* MT6985's vendor MCQ mode is not the standard legacy UTRL queue. */
int mt6985_ufs_legacy_mode(const struct lk_dma_io *, lk_u32 *);
