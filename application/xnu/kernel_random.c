#include <lk/entropy.h>
#include <kern/debug.h>
#include <libkern/libkern.h>
#include <lk/xnu_random.h>

void yukino_random_require(void *output, __SIZE_TYPE__ size)
{
    if (lk_entropy_fill(output, size))
        panic("YukinoXNU: hardware random source unavailable");
}

void yukino_random_uniform(lk_u64 bound, lk_u64 *value)
{
    if (lk_entropy_uniform(bound, value))
        panic("YukinoXNU: hardware random uniform failed");
}

void yukino_random_bootstrap(void)
{
    unsigned char probe[LK_ENTROPY_SEED_SIZE];
    if (lk_entropy_seed(probe))
        panic("YukinoXNU: hardware random bootstrap failed");
    lk_entropy_clear(probe);
    printf("YukinoXNU: hardware random bootstrap ready (RNDRRS; corecrypto absent)\n");
}
