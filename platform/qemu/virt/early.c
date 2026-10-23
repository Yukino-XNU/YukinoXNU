#include <lk/platform.h>
#include <lk/types.h>

/* QEMU virt's PL011. This address is not shared with physical phone platforms. */
#define PL011_BASE ((lk_uptr)0x09000000)
#define PL011_DR 0x00
#define PL011_FR 0x18
#define PL011_TXFF (1U << 5)

static void putchar_uart(char ch)
{
    volatile lk_u32 *flags = (volatile lk_u32 *)(PL011_BASE + PL011_FR);
    volatile lk_u32 *data = (volatile lk_u32 *)(PL011_BASE + PL011_DR);
    for (unsigned int retries = 0; retries < 1000000; ++retries) {
        if (!(*flags & PL011_TXFF)) {
            *data = (unsigned char)ch;
            return;
        }
    }
}

void lk_platform_puts(const char *text)
{
    while (*text) {
        if (*text == '\n') {
            putchar_uart('\r');
        }
        putchar_uart(*text++);
    }
}
