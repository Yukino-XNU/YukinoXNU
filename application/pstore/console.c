#include <lk/pstore.h>

static volatile lk_u32 * volatile persistent_header;
static lk_u32 persistent_capacity, persistent_length;

#define RAMOOPS_SIGNATURE 0x43474244U
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "ramoops wire byte order");

static void publish(void)
{
#if defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}

void lk_pstore_console_write(const char *text)
{
    volatile lk_u32 *header = persistent_header;
    if (!header || !text) return;
    /* A data abort here must not make the exception handler retry this region. */
    persistent_header = 0;
    volatile unsigned char *data = (volatile unsigned char *)header + 12;
    lk_u32 length = persistent_length;
    while (*text && length < persistent_capacity) data[length++] = (unsigned char)*text++;
    publish();
    header[1] = length == persistent_capacity ? 0 : length;
    header[2] = length;
    publish();
    persistent_length = length;
    persistent_header = header;
}

int lk_pstore_console_bind(volatile void *mapping, lk_u32 zone_size)
{
    persistent_header = 0;
    persistent_capacity = persistent_length = 0;
    if (!mapping) return zone_size ? -1 : 0;
    if (((lk_uptr)mapping & 3) || zone_size <= 12 || zone_size > 1024U * 1024U) return -1;
    volatile lk_u32 *header = mapping;
    lk_u32 capacity = zone_size - 12;
    lk_u32 start = header[1], size = header[2];
    if (header[0] != RAMOOPS_SIGNATURE || size > capacity || start > size ||
        start >= capacity) return -1;
    header[0] = 0;
    publish();
    header[1] = header[2] = 0;
    publish();
    header[0] = RAMOOPS_SIGNATURE;
    publish();
    persistent_capacity = capacity;
    persistent_header = header;
    return 0;
}

#ifdef LK_DEBUG
int lk_pstore_console_check(const volatile unsigned char *expected, lk_u32 length)
{
    volatile lk_u32 *header = persistent_header;
    if (!header || !expected || length > persistent_length) return -1;
    persistent_header = 0;
    volatile unsigned char *data = (volatile unsigned char *)header + 12;
    int status = 0;
    publish();
    for (lk_u32 i = 0; i < length; ++i) if (data[i] != expected[i]) { status = -2; break; }
    publish();
    persistent_header = header;
    return status;
}
#endif
