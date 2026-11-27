#include <lk/secure_rng.h>

static struct lk_secure_rng_config source;
int lk_secure_rng_enabled(void) { return source.fid != 0; }

int lk_secure_rng_configure(const struct lk_secure_rng_config *cfg)
{
    source = (struct lk_secure_rng_config){0};
    if (!cfg) return 0;
    /* The only firmware protocol verified on our hardware so far. */
    if (cfg->fid != 0x8200026aU || cfg->argument != 0x74726e67U) return -1;
    source = *cfg;
    return 0;
}

static void clear(lk_u32 *p, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) ((volatile lk_u32 *)p)[i] = 0;
}

int lk_secure_rng_word(lk_u64 *value)
{
    if (!value) return -2;
    *value = 0;
    if (!source.fid) return -2;
    lk_u32 data[2][4] = {{0}};
    int status = 0;
    /* Compare two fresh firmware blocks, without a shared mutable cache.
     * A stuck source is refused; this is a basic health check, not certification. */
    for (unsigned n = 0; n < 2; ++n) {
        struct lk_smc_result raw = {0};
        if (lk_smccc_smc32(source.fid, source.argument, &raw)) status = -2;
        lk_u32 any = 0;
        for (unsigned i = 0; i < 4; ++i) {
            data[n][i] = (lk_u32)raw.a[i]; any |= data[n][i];
            ((volatile lk_u64 *)raw.a)[i] = 0;
        }
        if (data[n][0] >= 0xfffffffcU) status = -2;
        if (!status && !any) status = -1;
        if (status) break;
    }
    if (!status) {
        lk_u32 difference = 0;
        for (unsigned i = 0; i < 4; ++i) difference |= data[0][i] ^ data[1][i];
        if (!difference) status = -2;
        else *value = (lk_u64)data[1][0] | (lk_u64)data[1][1] << 32;
    }
    clear(data[0], 4); clear(data[1], 4);
    return status;
}
