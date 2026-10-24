#include <lk/boot.h>
#include <lk/log.h>
#include <lk/secure_rng.h>

volatile struct lk_boot_status lk_boot_status;
_Noreturn void lk_main(lk_u64 x0, lk_u64 x1, lk_u64 x2, lk_u64 x3, lk_u64 el, lk_u64 sctlr)
{
    (void)x0; (void)x1; (void)x2; (void)x3; (void)sctlr;
    lk_log_init();
    struct lk_smc_result raw = {{0}};
    if (el == 2) {
        if (lk_smccc_smc32(0x8200026a, 0x74726e67, &raw) != -1 || raw.a[0]) goto fail;
        lk_puts("YukinoXNU: SMC32 fixture EL2 refused\n"); goto done;
    }
    register lk_u64 guard __asm__("x19") = 0x123456789abcdef0ULL;
    __asm__ volatile("" : "+r"(guard));
    int status = lk_smccc_smc32(0x8200026a, 0x74726e67, &raw);
    __asm__ volatile("" : "+r"(guard));
    if (status || guard != 0x123456789abcdef0ULL || raw.a[0] != 1 || raw.a[1] != 2 ||
        raw.a[2] != 3 || raw.a[3] != 4) goto fail;
    struct lk_secure_rng_config cfg = {0x8200026a, 0x74726e67};
    struct lk_secure_rng_report r;
    if (lk_secure_rng_probe(&cfg, &r) || r.calls != 4 || r.bytes != 64) goto fail;
    cfg.fid = 0x8200026b;
    if (!lk_secure_rng_probe(&cfg, &r) || r.calls != 32 || r.stage != 3) goto fail;
    cfg.fid = 0x8200026c;
    if (lk_secure_rng_probe(&cfg, &r) != -2 || r.error != 0xffffffff || r.calls != 1) goto fail;
    cfg.fid = 0x8200026d;
    if (lk_secure_rng_probe(&cfg, &r) != -3 || r.calls != 2) goto fail;
    cfg.fid = 0x8200026e;
    if (lk_secure_rng_probe(&cfg, &r) != -2 || r.calls != 1) goto fail;
    cfg.fid = 0x8200026f;
    if (lk_secure_rng_probe(&cfg, &r) || r.bytes != 64) goto fail;
    lk_puts("YukinoXNU: SMC32 fixture PASS (deterministic ABI test; not an entropy source)\n");
    goto done;
fail:
    lk_puts("YukinoXNU: SMC32 fixture FAILED\n");
done:
    for (;;) __asm__ volatile("wfe");
}
