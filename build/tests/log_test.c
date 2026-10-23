#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <lk/log.h>

static unsigned int console_calls;
static char captured[LK_LOG_CAPACITY + 64];
static unsigned int captured_size;

static void sink(const char *text, void *context)
{
    assert(context == captured);
    size_t size = strlen(text);
    assert(captured_size + size < sizeof(captured));
    memcpy(captured + captured_size, text, size + 1);
    captured_size += size;
}

void lk_platform_puts(const char *text)
{
    assert(lk_log_record.length == strlen(text));
    ++console_calls;
}

int main(void)
{
    lk_log_write("before init");
    assert(!lk_log_record.magic && !lk_log_record.length);
    assert(lk_log_attach(sink, captured) < 0);
    lk_log_init();
    assert(lk_log_record.magic == LK_LOG_MAGIC && lk_log_record.header_size == 32);
    lk_puts("first\n");
    assert(console_calls == 1);
    assert(!memcmp((const void *)lk_log_record.text, "first\n", 6));
    lk_log_hex(0x1234);
    assert(!memcmp((const void *)(lk_log_record.text + 6), "0x0000000000001234", 18));
    assert(!lk_log_attach(sink, captured));
    assert(captured_size == 24 && !strcmp(captured, "first\n0x0000000000001234"));
    assert(console_calls == 1 && lk_log_record.length == 24);
    assert(!lk_log_attach(NULL, NULL));
    char text[LK_LOG_CAPACITY + 8];
    memset(text, 'x', sizeof(text) - 1);
    text[sizeof(text) - 1] = 0;
    lk_log_write(text);
    assert(lk_log_record.length == LK_LOG_CAPACITY);
    assert(lk_log_record.dropped == 31);
    captured_size = 0;
    assert(!lk_log_attach(sink, captured));
    assert(captured_size == LK_LOG_CAPACITY);
    lk_log_record.dropped = ~(lk_u64)0;
    lk_log_write("x");
    assert(lk_log_record.dropped == ~(lk_u64)0);
    lk_log_init();
    assert(!lk_log_record.length && !lk_log_record.dropped);
    lk_log_write(NULL);
    lk_puts(NULL);
    assert(!lk_log_record.length && console_calls == 1);
    captured_size = 0;
    assert(!lk_log_attach(sink, captured));
    lk_puts("new\n");
    assert(captured_size == 4 && !strcmp(captured, "new\n"));
    lk_log_init();
    lk_puts("reset\n");
    assert(captured_size == 4); /* init detaches the previous backend */
    puts("RAM log: console ordering, hex, capacity, overflow and reset passed");
    return 0;
}
