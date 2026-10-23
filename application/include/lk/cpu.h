#pragma once

#include <lk/fdt.h>

#define LK_CPU_MAX_CORES 256U
struct lk_cpu_topology {
    lk_u32 described, enabled;
};
/* Count unique CPU affinity IDs described by /cpus, not running CPUs.
 * Returns -2 when absent, -1 on malformed or unsupported metadata.
 */
int lk_cpu_topology_from_fdt(const struct lk_fdt *tree, struct lk_cpu_topology *topology);
/* Report the executing ARM64 CPU only; does not start other cores. */
void lk_cpu_log_boot_info(void);
/* Local I-cache only. MMU, D-cache and firmware frequency controls untouched. */
lk_u64 lk_cpu_enable_icache(lk_u64 exception_level);
/* arm64 boot protocol requires EL1 access to the physical counter. */
lk_u64 lk_cpu_ticks(void) __attribute__((visibility("hidden")));
lk_u32 lk_cpu_counter_frequency(void);
lk_u64 lk_cpu_ticks_to_us(lk_u64 ticks, lk_u32 frequency);
