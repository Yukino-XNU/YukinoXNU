#pragma once
#include <lk/types.h>
struct lk_smc_result { lk_u64 a[4]; };
/* EL1 only. Outputs are unchanged if the call is refused locally.
 * SMC32: x0/x1 are zero extended; x2..x7 are zero. */
int lk_smccc_smc32(lk_u32 fid, lk_u32 argument, struct lk_smc_result *);
/* SMC64 function ID, three argument registers; x4..x7 are zero. */
int lk_smccc_smc64(lk_u32 fid, lk_u64 a1, lk_u64 a2, lk_u64 a3, struct lk_smc_result *);
