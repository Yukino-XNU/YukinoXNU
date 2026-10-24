#pragma once
#include <lk/types.h>
#define LK_ENTROPY_SEED_SIZE 64U
/* Hardware-backed provider: 0 success, -1 retryable, -2 unsupported. */
int lk_entropy_word(lk_u64 *value);
/* Bounded retries; clears the whole buffer on failure. No clock/ID fallback. */
int lk_entropy_seed(unsigned char seed[LK_ENTROPY_SEED_SIZE]);
void lk_entropy_clear(unsigned char seed[LK_ENTROPY_SEED_SIZE]);
