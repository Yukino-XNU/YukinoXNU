#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <lk/log.h>

static unsigned int console_calls;

void lk_platform_puts(const char *text)
{
    assert(lk_log_record.length == strlen(text));
    ++console_calls;
}

int main(void)
{
    lk_log_write("before init");
    assert(!lk_log_record.magic && !lk_log_record.length);
    lk_log_init();
    assert(lk_log_record.magic == LK_LOG_MAGIC && lk_log_record.header_size == 32);
    lk_puts("first\n");
    assert(console_calls == 1);
    assert(!memcmp((const void *)lk_log_record.text, "first\n", 6));
    lk_log_hex(0x1234);
    assert(!memcmp((const void *)(lk_log_record.text + 6), "0x0000000000001234", 18));
    char text[LK_LOG_CAPACITY + 8];
    memset(text, 'x', sizeof(text) - 1);
    text[sizeof(text) - 1] = 0;
    lk_log_write(text);
    assert(lk_log_record.length == LK_LOG_CAPACITY);
    assert(lk_log_record.dropped == 31);
    lk_log_record.dropped = ~(lk_u64)0;
    lk_log_write("x");
    assert(lk_log_record.dropped == ~(lk_u64)0);
    lk_log_init();
    assert(!lk_log_record.length && !lk_log_record.dropped);
    lk_log_write(NULL);
    lk_puts(NULL);
    assert(!lk_log_record.length && console_calls == 1);
    puts("RAM log: console ordering, hex, capacity, overflow and reset passed");
    return 0;
}
