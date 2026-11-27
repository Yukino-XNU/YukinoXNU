#include <lk/entropy.h>
#include <lk/log.h>
#include <lk/smccc.h>
#include <lk/boot.h>
#include <lk/fdt.h>
#include <lk/memory_map.h>
#include <platform/mt6893_io.h>

static lk_u32 rd32(void *ctx, lk_u64 address) { (void)ctx; return *(volatile lk_u32 *)(lk_uptr)address; }
static void wr32(void *ctx, lk_u64 address, lk_u32 value) { (void)ctx; *(volatile lk_u32 *)(lk_uptr)address = value; }

#define MT67XX_RNG_FID 0xC200026AULL
#define MT67XX_RNG_MAGIC 0x74726e67ULL
#define ENTROPY_MAX_ATTEMPTS 3

struct rng_scan { int mt67xx; };
static int rng_name(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static int rng_compat(const unsigned char *value, lk_u32 size)
{
    lk_u32 i = 0;
    while (i < size) {
        const char *s = (const char *)(value + i);
        lk_u32 n = 0;
        while (i + n < size && s[n]) ++n;
        if (n == sizeof("mediatek,mt67xx-rng") - 1) {
            const char *want = "mediatek,mt67xx-rng";
            lk_u32 same = 1;
            for (lk_u32 k = 0; k < n; ++k) if (s[k] != want[k]) { same = 0; break; }
            if (same) return 1;
        }
        i += n + 1;
    }
    return 0;
}
static int rng_event(const struct lk_fdt_event *e, void *context)
{
    struct rng_scan *scan = context;
    if (e->type == LK_FDT_PROPERTY && e->value && rng_name(e->name, "compatible") &&
        rng_compat(e->value, e->size)) scan->mt67xx = 1;
    return 0;
}

static lk_u32 cache[4];
static lk_u32 cache_pos = 4;
static lk_u32 last_block[4];
static lk_u32 call_count, byte_count, last_valid;
static int rng_fail_reported;

void lk_entropy_provider_reset(void) { cache_pos = 4; call_count = 0; byte_count = 0; last_valid = 0; }
void lk_platform_entropy_stats(lk_u32 *calls, lk_u32 *bytes)
{
    if (calls) *calls = call_count;
    if (bytes) *bytes = byte_count;
}

static int smc_block(void)
{
    for (lk_u32 attempt = 0; attempt < ENTROPY_MAX_ATTEMPTS; ++attempt) {
        struct lk_smc_result raw = {0};
        if (lk_smccc_smc64((lk_u32)MT67XX_RNG_FID, MT67XX_RNG_MAGIC, 0, 0, &raw)) continue;
        lk_u32 w0 = (lk_u32)raw.a[0], w1 = (lk_u32)raw.a[1];
        lk_u32 w2 = (lk_u32)raw.a[2], w3 = (lk_u32)raw.a[3];
        lk_u32 any = w0 | w1 | w2 | w3, ones = w0 & w1 & w2 & w3;
        lk_u32 duplicate = last_valid && w0 == last_block[0] && w1 == last_block[1] &&
                             w2 == last_block[2] && w3 == last_block[3];
        if (!any || ones == 0xFFFFFFFFu || duplicate) continue;
        cache[0] = w0; cache[1] = w1; cache[2] = w2; cache[3] = w3;
        last_block[0] = w0; last_block[1] = w1; last_block[2] = w2; last_block[3] = w3;
        last_valid = 1; ++call_count; byte_count += 16;
        return 0;
    }
    return -1;
}
static int rng_smc_word(lk_u64 *value)
{
    if (!value) return -2;
    if (cache_pos >= 4) {
        if (smc_block()) {
            if (!rng_fail_reported) {
                rng_fail_reported = 1;
                lk_puts("YukinoXNU: entropy interface=mt67xx-rng-smc64 status=failed health=rejected\n");
            }
            return -1;
        }
        cache_pos = 0;
    }
    *value = (lk_u64)cache[cache_pos] | ((lk_u64)cache[cache_pos + 1] << 32);
    cache_pos += 2;
    return 0;
}

static int mmio_fallback(lk_u64 *value)
{
    if (!value) return -2;
    if (!lk_boot_status.args[0]) return -2;
    struct lk_fdt tree;
    if (lk_fdt_open((const void *)(lk_uptr)lk_boot_status.args[0], LK_FDT_MAX_SIZE, &tree)) return -2;
    struct lk_memory_range range[1];
    lk_u32 count = 0;
    int root_status = lk_fdt_root_resources(&tree, "mediatek,trng", MT6893_TRNG_BASE, range, 1, &count);
    int ok = !root_status && count == 1 && range[0].base == MT6893_TRNG_BASE && range[0].size >= 0x1000;
    if (!ok) {
        struct lk_fdt_resource_request req = {.compatible = "mediatek,trng", .first_address = MT6893_TRNG_BASE,
                                              .ranges = range, .capacity = 1};
        int bus = lk_fdt_identity_bus_resources(&tree, "soc", &req);
        ok = !bus && req.count == 1 && range[0].base == MT6893_TRNG_BASE && range[0].size >= 0x1000;
        if (!ok) return -2;
    }
    struct mt6893_io io = {.read32 = rd32, .write32 = wr32};
    lk_u32 words[2] = {0, 0};
    if (mt6893_trng_read(&io, MT6893_TRNG_BASE, words, 2, 100000)) return -1;
    *value = (lk_u64)words[0] | ((lk_u64)words[1] << 32);
    return 0;
}

int lk_platform_entropy_word(lk_u64 *value)
{
    if (!value || !lk_boot_status.args[0]) return -2;
    struct lk_fdt tree;
    if (lk_fdt_open((const void *)(lk_uptr)lk_boot_status.args[0], LK_FDT_MAX_SIZE, &tree)) return -2;
    struct rng_scan scan = {0};
    if (!lk_fdt_visit(&tree, rng_event, &scan) && scan.mt67xx) return rng_smc_word(value);
    return mmio_fallback(value);
}
