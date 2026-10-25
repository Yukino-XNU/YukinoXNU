#pragma once

/* Setup runs with IRQs masked in PE_init_cpu. The optional selftest runs
 * in the bootstrap thread with the scheduler and timer interrupts enabled. */
void yukino_gic_init(void);
void yukino_gic_selftest(void);
void yukino_send_self_ipi(void);

void yukino_send_ipi(unsigned long long affinity);
