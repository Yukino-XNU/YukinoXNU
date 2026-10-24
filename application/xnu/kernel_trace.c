#include <lk/xnu_trace.h>
#include <lk/xnu_console.h>

/* The original boot-args page, including our sidecar, remains reserved. Apple's
 * later const_boot_args copy contains only the public 736-byte structure. */
static volatile lk_u64 *trace;

void yukino_trace_stage(unsigned stage)
{
    if (stage < 0x100 && yukino_console_stage(stage)) return;
    if (!trace || trace[0] != LK_XNU_TRACE_MAGIC || trace[3] != 1 || !trace[1]) return;
    void (*callback)(lk_u64, lk_u64, lk_u64, lk_u64) = (void *)(lk_uptr)trace[1];
    callback(stage, 0, 0, 0);
}

void yukino_trace_begin(const void *args)
{
    trace = (volatile lk_u64 *)((const unsigned char *)args + LK_XNU_TRACE_OFFSET);
    if (trace[0] != LK_XNU_TRACE_MAGIC || trace[3] != 1) trace = 0;
    yukino_trace_stage(4);
}

void yukino_trace_disable(void)
{
    yukino_trace_stage(0x19);
    trace = 0; /* Before bootstrap TTBR0 is invalidated, never afterwards. */
}

void yukino_trace_putc(char ch)
{
    if (trace) yukino_trace_stage(0x100U | (unsigned char)ch);
    else yukino_console_early_putc((unsigned char)ch);
}
