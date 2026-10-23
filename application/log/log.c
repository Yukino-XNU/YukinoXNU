#include <lk/log.h>
#include <lk/pstore.h>
#include <lk/platform.h>

volatile struct lk_log_record lk_log_record;
static void (*console_sink)(const char *, void *);
static void *console_context;
_Static_assert(__builtin_offsetof(struct lk_log_record, text) == 32, "log wire header");
_Static_assert(sizeof(struct lk_log_record) == 32 + LK_LOG_CAPACITY, "log wire size");

void lk_log_init(void)
{
    lk_log_record.magic = 0;
    console_sink = 0;
    console_context = 0;
    lk_pstore_console_bind(0, 0);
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
    const char *original = text;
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
    lk_pstore_console_write(original);
}

int lk_log_persist_attach(volatile void *mapping, lk_u32 zone_size)
{
    lk_pstore_console_bind(0, 0);
    if (lk_log_record.magic != LK_LOG_MAGIC || lk_log_record.length > LK_LOG_CAPACITY) return -1;
    int status = lk_pstore_console_bind(mapping, zone_size);
    if (status || !mapping) return status;
    char chunk[65];
    for (lk_u32 at = 0; at < lk_log_record.length;) {
        lk_u32 count = lk_log_record.length - at;
        if (count > sizeof(chunk) - 1) count = sizeof(chunk) - 1;
        for (lk_u32 i = 0; i < count; ++i) chunk[i] = lk_log_record.text[at + i];
        chunk[count] = 0;
        lk_pstore_console_write(chunk);
        at += count;
    }
    return 0;
}

static void format_hex(lk_u64 value, char text[19])
{
    const char digits[] = "0123456789abcdef";
    text[0] = '0'; text[1] = 'x';
    for (lk_u32 i = 0; i < 16; ++i) text[2 + i] = digits[(value >> (60 - 4 * i)) & 15];
    text[18] = 0;
}

void lk_log_hex(lk_u64 value)
{
    char text[19];
    format_hex(value, text);
    lk_log_write(text);
}

void lk_puthex(lk_u64 value)
{
    char text[19];
    format_hex(value, text);
    lk_puts(text);
}

void lk_puts(const char *text)
{
    if (!text) return;
    lk_log_write(text);
    lk_platform_puts(text);
    if (console_sink) console_sink(text, console_context);
}

int lk_log_attach(void (*sink)(const char *text, void *context), void *context)
{
    console_sink = 0;
    console_context = 0;
    if (!sink) return 0;
    if (lk_log_record.magic != LK_LOG_MAGIC || lk_log_record.length > LK_LOG_CAPACITY) return -1;
    lk_u32 length = lk_log_record.length;
    char chunk[65];
    for (lk_u32 at = 0; at < length;) {
        lk_u32 count = length - at;
        if (count > sizeof(chunk) - 1) count = sizeof(chunk) - 1;
        for (lk_u32 i = 0; i < count; ++i) chunk[i] = lk_log_record.text[at + i];
        chunk[count] = 0;
        sink(chunk, context);
        at += count;
    }
    console_context = context;
    console_sink = sink;
    return 0;
}
