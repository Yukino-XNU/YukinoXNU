#include <lk/boot.h>
#include <lk/cpu.h>
#include <lk/entropy.h>
#include <lk/fdt.h>
#include <lk/log.h>
#include <lk/memory.h>
#include <lk/memu.h>
#include <lk/xnu.h>
#include <lk/xnu_payload.h>
#ifdef LK_DIAGNOSTIC_RNG
#include <lk/secure_rng.h>
#include <lk/adt.h>
/* Deterministic EL3 firmware is only a protocol fixture, never phone entropy. */
static int firmware_tree(struct lk_adt_writer *w, const struct lk_xnu_environment *env)
{
    (void)env;
    lk_u32 fid = 0x8200026a, argument = 0x74726e67;
    return lk_adt_begin(w, "yukino-entropy") ||
        lk_adt_string(w, "compatible", "mediatek,mt6985-sec-rng") ||
        lk_adt_property(w, "method-fid", &fid, 4) ||
        lk_adt_property(w, "argument", &argument, 4) || lk_adt_end(w);
}
#endif

/* Real-kernel QEMU probe only. This wrapper is never linked into a phone image.
 * Single CPU, 512 MiB: the model is specified by xnu-kernel-smoke.py, not FDT. */
extern unsigned char __image_start[] __attribute__((visibility("hidden")));
extern unsigned char __image_end[] __attribute__((visibility("hidden")));
volatile struct lk_boot_status lk_boot_status;
static struct lk_memory_map map;
static struct lk_xnu_boot kernel;
static struct lk_smp_result smp;
static struct lk_memu menu;

static int resources(const struct lk_fdt *tree, struct lk_xnu_io *io)
{
    struct lk_memory_range gic[2], uart; lk_u32 count;
    if (lk_fdt_root_resources(tree, "arm,gic-v3", 0x08000000, gic, 2, &count) || count != 2 ||
        lk_fdt_root_resources(tree, "arm,pl011", 0x09000000, &uart, 1, &count) || count != 1) return -1;
    *io = (struct lk_xnu_io){.soc = {0x08000000, 0x02000000},
        .gicd = gic[0], .gicr = gic[1], .pl011 = uart};
    return 0;
}
void __wrap_lk_platform_xnu_profile(struct lk_xnu_profile *profile)
{
    *profile = (struct lk_xnu_profile){.model = "YukinoXNU real-kernel QEMU probe",
        .compatible = "qemu,virt", .resources = resources};
#ifdef LK_DIAGNOSTIC_RNG
    profile->describe = firmware_tree;
    profile->single_cpu = 1;
#endif
}
static _Noreturn void blocked(const char *reason)
{
    lk_puts("YukinoXNU: real-kernel probe blocked: "); lk_puts(reason); lk_puts("\n");
    for (;;) __asm__ volatile("wfe");
}
_Noreturn void lk_main(lk_u64 x0, lk_u64 x1, lk_u64 x2, lk_u64 x3, lk_u64 el, lk_u64 sctlr)
{
    (void)x1; (void)x2; (void)x3;
    lk_log_init();
    lk_puts("YukinoXNU: real-kernel probe EL"); lk_putdec(el); lk_puts("\n");
    if (sctlr & 5) blocked("entry MMU/cache state");
    lk_cpu_enable_icache(el);
    struct lk_fdt fdt; lk_u64 begin = 0, end = 0;
    if (lk_fdt_open((void *)(lk_uptr)x0, LK_FDT_MAX_SIZE, &fdt)) blocked("FDT");
    int a = lk_fdt_chosen_u64(&fdt, "linux,initrd-start", &begin);
    int b = lk_fdt_chosen_u64(&fdt, "linux,initrd-end", &end);
    if ((a != -2 || b != -2) && (a || b || end <= begin)) blocked("initrd bounds");
    struct lk_memory_range source = lk_xnu_embedded_payload();
    lk_puts(source.size ? "YukinoXNU: probe XNU source=embedded\n" : "YukinoXNU: probe XNU source=initrd\n");
    if (!source.size) source = (struct lk_memory_range){begin, end - begin};
    if (!source.size) blocked("kernel payload missing");
    map.banks[0] = (struct lk_memory_range){0x40000000, 512ULL * 1024 * 1024}; map.bank_count = 1;
    map.reserved[0] = (struct lk_memory_range){(lk_uptr)__image_start,
        (lk_uptr)__image_end - (lk_uptr)__image_start};
    map.reserved[1] = (struct lk_memory_range){x0, fdt.total_size};
    map.reserved_count = 2;
    if (end > begin) map.reserved[map.reserved_count++] = (struct lk_memory_range){begin, end - begin};
    if (lk_memory_finalize(&map)) blocked("memory ownership");
    struct lk_smp_config config = {.count = 1, .conduit = el == 2 ? LK_PSCI_SMC : LK_PSCI_HVC};
#ifdef LK_DIAGNOSTIC_RNG
    config.conduit = LK_PSCI_SMC;
    struct lk_secure_rng_config rng = {0x8200026a, 0x74726e67};
    if (lk_secure_rng_configure(&rng)) blocked("firmware fixture configuration");
#endif
    if (lk_smp_start(&config, &smp)) blocked("PSCI initialization");
    unsigned char seed[LK_ENTROPY_SEED_SIZE];
    if (lk_entropy_seed(seed)) blocked("hardware entropy unavailable");
    const struct lk_xnu_environment env = {.actual_ram = 512ULL * 1024 * 1024,
        .random_seed = seed, .counter_frequency = lk_cpu_counter_frequency(),
        .tree = &fdt, .boot_affinity = lk_xnu_arch_affinity(), .smp = &smp};
    lk_xnu_prepare(&map, source, &env, &kernel);
    lk_entropy_clear(seed);
    if (!kernel.ready) blocked(kernel.unavailable);
    lk_puts("YukinoXNU: real XNU prepared before menu\n");
    static struct lk_memu_entry item;
    item = (struct lk_memu_entry){.name = "Real XNU (QEMU probe only)",
        .boot = lk_xnu_enter, .context = &kernel};
    if (lk_memu_open(&menu, &item, 1)) blocked("menu");
    lk_memu_run(&menu);
}
