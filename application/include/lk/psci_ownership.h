#pragma once
#include <lk/types.h>

/* PSCI AFFINITY_INFO return values (DEN0022, Linux include/uapi/linux/psci.h):
 * ON = 0, OFF = 1, ON_PENDING = 2. */
#define LK_PSCI_AFFINITY_ON 0
#define LK_PSCI_AFFINITY_OFF 1
#define LK_PSCI_AFFINITY_ON_PENDING 2

struct lk_psci_ownership {
    lk_u32 off;
    lk_u32 on;
    lk_u32 pending;
    lk_u32 error;
};

/* Single source of truth for the single-core ownership rule: every non-boot
 * CPU must report OFF.  0 = all OFF; 1 = ON present; 2 = ON_PENDING present;
 * 3 = negative/unknown return present.  Inline so the same code is host-tested
 * and linked into the LK image without a separate object. */
static inline int lk_psci_ownership_eval(const lk_s64 *states, lk_u32 count,
                                         struct lk_psci_ownership *out)
{
    struct lk_psci_ownership result = {0};
    if (out) *out = result;
    if (!states || !out || !count) return 3;
    for (lk_u32 i = 0; i < count; ++i) {
        lk_s64 state = states[i];
        if (state == LK_PSCI_AFFINITY_OFF) ++result.off;
        else if (state == LK_PSCI_AFFINITY_ON) ++result.on;
        else if (state == LK_PSCI_AFFINITY_ON_PENDING) ++result.pending;
        else ++result.error;
    }
    *out = result;
    if (result.error) return 3;
    if (result.pending) return 2;
    if (result.on) return 1;
    return 0;
}

