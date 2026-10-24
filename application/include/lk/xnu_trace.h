#pragma once

/* Private, optional sidecar in our reserved boot-args page. Apple boot_args
 * stays unchanged. All mappings are temporary 32 MiB bootstrap blocks. */
#define LK_XNU_TRACE_OFFSET 768
#define LK_XNU_TRACE_MAGIC 0x31524354584b5559
#define LK_XNU_TRACE_BLOCK 0x2000000
#define LK_XNU_TRACE_MAX 4
#define LK_XNU_TRACE_HEADER 40
#define LK_XNU_TRACE_SIZE 104

#ifndef __ASSEMBLER__
#include <lk/memory_map.h>
struct lk_xnu_trace_config {
    lk_u64 callback;
    struct lk_memory_range code, framebuffer, io;
};
/* The callback must be freestanding, general-register-only, position independent
 * and confined to code/framebuffer/io. No FDT, allocator or persistent sink. */
int lk_xnu_trace_build(void *, const struct lk_xnu_trace_config *,
                       const struct lk_memory_map *, struct lk_memory_range, lk_u64);
void yukino_trace_begin(const void *);
void yukino_trace_stage(unsigned);
void yukino_trace_disable(void);
void yukino_trace_putc(char);
#endif
