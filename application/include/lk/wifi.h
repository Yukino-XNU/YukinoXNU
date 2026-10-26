/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <lk/types.h>
#define LK_WIFI_MAX_REGIONS 10
struct lk_wifi_region {
    lk_u32 address,offset,size,features,security;
};
struct lk_wifi_image {
    unsigned count,chip,eco,format;
    struct lk_wifi_region regions[LK_WIFI_MAX_REGIONS];
};
/* Decode vendor wire formats without Linux types or unaligned accesses.
 * Bounds validation only: this neither authenticates nor starts firmware.
 * Output remains untouched on failure. Callers own firmware bytes/lifetime. */
int lk_wifi_connac_image(const void *,lk_u64,struct lk_wifi_image *);
int lk_wifi_connac_patch(const void *,lk_u64,struct lk_wifi_image *);
/* Translate only a single complete static MT6639 register span. Dynamic
 * remap programming is deliberately not guessed for unmapped addresses. */
int lk_wifi_mt6639_bus_address(lk_u32,unsigned,lk_u32 *);
enum {LK_WIFI_RAM=1,LK_WIFI_PATCH,LK_WIFI_NVRAM_MAP,LK_WIFI_NVRAM_DATA,LK_WIFI_CONFIG};
struct lk_wifi_file {const unsigned char *data;lk_u32 size;};
struct lk_wifi_bundle {struct lk_wifi_file files[5];};
/* Fixed five-file bundle, bounded spans plus CRC32 corruption checks.
 * Build tooling pins each original file with SHA256; CRC is not authentication. */
int lk_wifi_bundle_open(const void *,lk_u64,struct lk_wifi_bundle *);
