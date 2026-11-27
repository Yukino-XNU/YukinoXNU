#include <lk/entropy.h>
#include <kern/debug.h>
#include <libkern/libkern.h>
#include <lk/xnu_random.h>
#include <lk/secure_rng.h>
#include <pexpert/device_tree.h>

static int firmware_source;

void yukino_random_init(void)
{
    DTEntry node; const void *value; unsigned size;
    lk_secure_rng_configure(NULL);
    if (SecureDTLookupEntry(NULL, "/yukino-entropy", &node) != kSuccess) return;
    if (SecureDTGetProperty(node, "compatible", &value, &size) != kSuccess ||
        size != sizeof("mediatek,mt6985-sec-rng") ||
        memcmp(value, "mediatek,mt6985-sec-rng", size))
        panic("YukinoXNU: unsupported firmware entropy protocol");
    struct lk_secure_rng_config cfg;
    if (SecureDTGetProperty(node, "method-fid", &value, &size) != kSuccess || size != 4)
        panic("YukinoXNU: firmware entropy FID missing");
    memcpy(&cfg.fid, value, 4);
    if (SecureDTGetProperty(node, "argument", &value, &size) != kSuccess || size != 4)
        panic("YukinoXNU: firmware entropy argument missing");
    memcpy(&cfg.argument, value, 4);
    if (lk_secure_rng_configure(&cfg)) panic("YukinoXNU: firmware entropy protocol refused");
    firmware_source = 1;
}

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
    printf("YukinoXNU: hardware random bootstrap ready (%s; corecrypto absent)\n",
           firmware_source ? "firmware/RNDRRS" : "RNDRRS");
}
