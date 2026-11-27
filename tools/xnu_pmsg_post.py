from pathlib import Path
p = Path('/root/yx/m23b/out/xiaomi-chopin/xnu/linux-m67/source/osfmk/arm64/arm_vm_init.c')
s = p.read_text()
if 'yukino_pmsg_post' not in s:
    helper = r'''
#include <pexpert/device_tree.h>
#include <vm/pmap.h>

struct yukino_pmsg_rec {
    uint32_t magic; uint8_t version, stage, flags, payload_length;
    uint32_t sequence, session, crc32;
    uint64_t ticks;
    char build[16];
    unsigned char payload[32];
} __attribute__((packed));

static uint32_t yukino_pmsg_crc(const void *p, uint32_t n)
{
    const unsigned char *b = p; uint32_t c = 0xffffffffu;
    for (uint32_t i = 0; i < n; i++) {
        c ^= b[i];
        for (uint32_t k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

void yukino_pmsg_post(uint8_t stage)
{
    DTEntry e; const void *prop; uint32_t len;
    if (SecureDTFindEntry("compatible", "yukino,pmsg-ring", &e) != kSuccess) return;
    if (SecureDTGetProperty(e, "reg", &prop, &len) || len < 16) return;
    uint64_t base = ((const uint64_t *)prop)[0];
    uint64_t size = ((const uint64_t *)prop)[1];
    if (!base || size < 12 + sizeof(struct yukino_pmsg_rec)) return;
    volatile uint32_t *hdr = (volatile uint32_t *)phystokv(base);
    if (!hdr || hdr[0] != 0x43474244u) return;
    uint32_t cap = (uint32_t)(size - 12);
    volatile unsigned char *data = (volatile unsigned char *)(hdr + 3);
    uint32_t start = hdr[1], oldsize = hdr[2];
    if (start >= cap || oldsize > cap) return;
    uint32_t session = 0, bootlen = 0;
    const void *bp = 0; uint32_t bl = 0;
    if (SecureDTGetProperty(e, "boot-id", &bp, &bl) == kSuccess && bl >= 4) session = *(const uint32_t *)bp;
    char build[16] = {0};
    if (SecureDTGetProperty(e, "build-id", &bp, &bl) == kSuccess) {
        for (uint32_t i = 0; i < 15 && i < bl; i++) build[i] = ((const char *)bp)[i];
    }
    struct yukino_pmsg_rec r;
    for (uint32_t i = 0; i < sizeof(r); i++) ((unsigned char *)&r)[i] = 0;
    r.magic = 0x31445059u; r.version = 1; r.stage = stage;
    r.session = session;
    for (uint32_t i = 0; i < 16; i++) r.build[i] = build[i];
    r.sequence = start; /* bounded monotonic within this boot */
    r.crc32 = 0; r.crc32 = yukino_pmsg_crc(&r, sizeof(r));
    const unsigned char *src = (const unsigned char *)&r;
    uint32_t at = start;
    for (uint32_t i = 0; i < sizeof(r); i++) {
        data[at] = src[i];
        if (++at == cap) at = 0;
    }
    __asm__ volatile("dsb sy" ::: "memory");
    uint32_t ns = oldsize + sizeof(r);
    if (ns > cap) ns = cap;
    hdr[2] = ns; hdr[1] = at;
    __asm__ volatile("dsb sy" ::: "memory");
}
'''
    # put helper before first function definition after includes
    marker = 'extern void '
    idx = s.find(marker)
    if idx < 0:
        idx = s.find('void arm_vm_init')
    s = s[:idx] + helper + '\n' + s[idx:]
    s = s.replace('\tpmap_bootstrap(dynamic_memory_begin);', '\tpmap_bootstrap(dynamic_memory_begin);\n\tyukino_pmsg_post(0x61);')
    p.write_text(s)
    print('pmsg helper inserted')
else:
    print('already inserted')
