#pragma once
#include <lk/types.h>

/* A read-only SPMI client using an already initialized PMIF SW channel.
 * Only command/valid-clear controller registers are written. No bus reset,
 * clock/permission changes, PMIC writes, or draining another client's data. */
struct lk_pmif {
    void *context;
    int (*read32)(void *, lk_u32 offset, lk_u32 *value);
    int (*write32)(void *, lk_u32 offset, lk_u32 value);
    lk_u64 (*ticks)(void *);
    lk_u64 timeout;
    lk_u32 channel, stage, status;
    int failed;
};
int lk_pmif_read8(struct lk_pmif *bus, lk_u32 slave, lk_u32 address, unsigned char *value);
