#pragma once
#include <lk/types.h>

struct lk_smc_result { lk_u64 a[4]; };
struct lk_secure_rng_config { lk_u32 fid, argument; };
struct lk_secure_rng_report { lk_u32 stage, calls, bytes, error; };
struct lk_fdt;
int lk_platform_secure_rng_config(const struct lk_fdt *, struct lk_secure_rng_config *);
/* EL1 only, SMC32 arguments x0/x1; x2..x7 zero. Output unchanged on refusal. */
int lk_smccc_smc32(lk_u32 fid, lk_u32 argument, struct lk_smc_result *result);
/* Diagnostic only: observe/discard 64 bytes; never install an entropy provider.
 * Reject known firmware errors, all-zero exhaustion, all-ones and repeated
 * 128-bit samples. These checks do not certify entropy quality. */
int lk_secure_rng_probe(const struct lk_secure_rng_config *, struct lk_secure_rng_report *);
/* Configure once before starting concurrent users. Zero disables the source.
 * Runtime reads have no shared sample buffer, allocator or software PRNG. */
int lk_secure_rng_configure(const struct lk_secure_rng_config *);
int lk_secure_rng_enabled(void);
int lk_secure_rng_word(lk_u64 *);
