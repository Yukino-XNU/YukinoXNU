#pragma once

/* Report the executing ARM64 CPU only; does not probe or start other cores. */
void lk_cpu_log_boot_info(void);
