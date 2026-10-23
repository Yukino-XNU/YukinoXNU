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

static void persistent_tests(void)
{
    struct { lk_u32 before; lk_u32 words[19]; lk_u32 after; } zone;
    memset(&zone, 0xa5, sizeof(zone));
    zone.words[0] = 0x43474244;
    zone.words[1] = zone.words[2] = 0;
    lk_log_init();
    lk_log_write("entered\n");
    assert(!lk_log_persist_attach(zone.words, sizeof(zone.words)));
    assert(zone.words[0] == 0x43474244 && zone.words[1] == 8 && zone.words[2] == 8);
    assert(!memcmp((unsigned char *)zone.words + 12, "entered\n", 8));
    lk_log_write("exception="); lk_log_hex(0x1234);
    assert(zone.words[2] == 36);
    assert(!memcmp((unsigned char *)zone.words + 12,
                   "entered\nexception=0x0000000000001234", 36));
    char text[100]; memset(text, 'z', sizeof(text) - 1); text[99] = 0;
    lk_log_write(text);
    assert(zone.words[1] == 0 && zone.words[2] == 64);
    assert(zone.before == 0xa5a5a5a5 && zone.after == 0xa5a5a5a5);
    unsigned char saved[sizeof(zone)]; memcpy(saved, &zone, sizeof(zone));
    lk_log_init(); lk_log_write("detached");
    assert(!memcmp(saved, &zone, sizeof(zone)));
    assert(!lk_log_persist_attach(zone.words, sizeof(zone.words)));
    assert(zone.words[1] == 8 && zone.words[2] == 8); /* reset and replay */
    assert(!lk_log_persist_attach(NULL, 0));
    memcpy(saved, &zone, sizeof(zone)); lk_log_write("still detached");
    assert(!memcmp(saved, &zone, sizeof(zone)));
    for (unsigned int invalid = 0; invalid < 4; ++invalid) {
        zone.words[0] = invalid == 0 ? 0 : 0x43474244;
        zone.words[1] = invalid == 1 ? 65 : invalid == 2 ? 9 : 0;
        zone.words[2] = invalid == 3 ? 65 : 8;
        memcpy(saved, &zone, sizeof(zone));
        assert(lk_log_persist_attach(zone.words, sizeof(zone.words)) < 0);
        lk_log_write("must not modify invalid zone");
        assert(!memcmp(saved, &zone, sizeof(zone)));
    }
    assert(lk_log_persist_attach(zone.words, 12) < 0);
    assert(lk_log_persist_attach((unsigned char *)zone.words + 1, 64) < 0);
    assert(lk_log_persist_attach(zone.words, 1024U * 1024U + 1) < 0);
    lk_log_init();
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
    persistent_tests();
    puts("RAM log: console ordering, hex, capacity, overflow and reset passed");
    return 0;
}
