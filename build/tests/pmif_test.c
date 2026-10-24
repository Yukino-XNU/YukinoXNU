#include <lk/pmif.h>
#include <assert.h>
#include <stdio.h>

struct model { lk_u64 time; lk_u32 state, command, writes, clears, mode; };
static lk_u64 ticks(void *context) { return ++((struct model *)context)->time; }
static int read32(void *context, lk_u32 offset, lk_u32 *value)
{
    struct model *m = context;
    if (offset == 0x8a8) { *value = m->state << 1; return m->mode == 4 ? -1 : 0; }
    assert(offset == 0x894 && m->state == 6);
    *value = 0x12345678; return m->mode == 5 ? -1 : 0;
}
static int write32(void *context, lk_u32 offset, lk_u32 value)
{
    struct model *m = context;
    ++m->writes;
    if (offset == 0x880) {
        assert(m->state == 0 && !(value & (1U << 29)));
        m->command = value;
        if (m->mode == 6) return -1;
        m->state = m->mode == 2 ? 2 : 6;
    } else {
        assert(offset == 0x8a4 && value == 1 && m->state == 6);
        ++m->clears;
        m->state = m->mode == 3 ? 6 : 0;
    }
    return 0;
}
int main(void)
{
    for (unsigned mode = 0; mode < 7; ++mode) {
        struct model m = {.mode = mode, .state = mode == 1 ? 6 : 0};
        struct lk_pmif b = {.context = &m, .read32 = read32, .write32 = write32,
                            .ticks = ticks, .timeout = 20, .channel = 0x880};
        unsigned char value = 0xa5;
        int result = lk_pmif_read8(&b, 4, 0x1e, &value);
        if (!mode) {
            assert(!result && !b.failed && value == 0x78 && !b.stage);
            assert(m.command == 0xc400001e && m.writes == 2 && m.clears == 1);
        } else {
            assert(result && b.failed && value == 0xa5 && m.time <= 25);
            if (mode == 1 || mode == 4) assert(!m.writes); /* Never drain foreign data. */
            unsigned writes = m.writes;
            assert(lk_pmif_read8(&b, 4, 0xb, &value) && writes == m.writes);
        }
        assert(lk_pmif_read8(&b, 16, 0x1e, &value));
        assert(lk_pmif_read8(&b, 4, 0x10000, &value));
        assert(lk_pmif_read8(&b, 4, 0x1e, NULL));
    }
    puts("PMIF: read-only encoding, handshake, timeouts, MMIO faults, foreign data and poisoned state passed");
}
