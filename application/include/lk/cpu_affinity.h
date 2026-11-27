#pragma once
#include <lk/types.h>

/* ARM MPIDR affinity mask: Aff3[39:32] Aff2[23:16] Aff1[15:8] Aff0[7:0]. */
#define LK_AFFINITY_MASK 0xff00ffffffULL

/* Normalize FDT CPU reg values into MPIDR affinity and validate the CPU set:
 * nonzero count, count <= max (never truncate), no duplicates, boot CPU present.
 * Returns 0 and writes normalized affinities on success; -1 otherwise. */
static inline int lk_affinity_eval(const lk_u64 *raw, lk_u32 count,
                                   lk_u64 boot_affinity, lk_u32 max,
                                   lk_u64 *out, lk_u32 *out_count)
{
    if (!raw || !out || !out_count || !count || count > max) return -1;
    for (lk_u32 i = 0; i < count; ++i) {
        lk_u64 normalized = raw[i] & LK_AFFINITY_MASK;
        for (lk_u32 j = 0; j < i; ++j)
            if (out[j] == normalized) return -1;
        out[i] = normalized;
    }
    lk_u64 boot = boot_affinity & LK_AFFINITY_MASK;
    lk_u32 found = 0;
    for (lk_u32 i = 0; i < count; ++i)
        if (out[i] == boot) found = 1;
    if (!found) return -1;
    *out_count = count;
    return 0;
}
