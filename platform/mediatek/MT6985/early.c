#include <lk/platform.h>

void lk_platform_puts(const char *text)
{
    /* UART/framebuffer addresses and handoff state still require board evidence. */
    (void)text;
}
