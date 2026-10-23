#include <lk/log.h>
#include <lk/platform.h>

volatile struct lk_log_record lk_log_record;

_Static_assert(__builtin_offsetof(struct lk_log_record, text) == 32, "log wire header");
_Static_assert(sizeof(struct lk_log_record) == 32 + LK_LOG_CAPACITY, "log wire size");

void lk_log_init(void)
{
    lk_log_record.magic = 0;
    lk_log_record.version = 1;
    lk_log_record.header_size = 32;
    lk_log_record.capacity = LK_LOG_CAPACITY;
    lk_log_record.length = 0;
    lk_log_record.dropped = 0;
    lk_log_record.magic = LK_LOG_MAGIC;
}

void lk_log_write(const char *text)
{
    if (!text || lk_log_record.magic != LK_LOG_MAGIC) return;
    while (*text) {
        lk_u32 length = lk_log_record.length;
        if (length < LK_LOG_CAPACITY) {
            lk_log_record.text[length] = (unsigned char)*text;
            lk_log_record.length = length + 1;
        } else if (lk_log_record.dropped != ~(lk_u64)0) {
            ++lk_log_record.dropped;
        }
        ++text;
    }
}

void lk_log_hex(lk_u64 value)
{
    const char digits[] = "0123456789abcdef";
    char text[19] = {'0', 'x'};
    for (lk_u32 i = 0; i < 16; ++i) text[2 + i] = digits[(value >> (60 - 4 * i)) & 15];
    text[18] = 0;
    lk_log_write(text);
}

void lk_puts(const char *text)
{
    if (!text) return;
    lk_log_write(text);
    lk_platform_puts(text);
}
