/* corot (MT6985) Android chainload: the strong platform hooks behind the
 * boot-menu Android and Recovery entries, following docs/lk-boot-menu.md.
 *
 * The stock bootloader already loaded the init_boot and vendor_boot
 * ramdisks into the initrd region and described them plus the Android
 * bootargs in the live FDT. Selecting Android inflates the embedded
 * gzip-compressed stock kernel straight to the DRAM base and enters it
 * with the live FDT; the boot image itself is packed with the preserved
 * stock v4 header as gzip (the loader's own path), because the corot
 * loader refuses gunzip outputs past roughly 15 MiB, so the kernel is
 * embedded deflated and kept inside that proven budget. Recovery
 * additionally rewrites the chosen bootargs, dropping the androidboot
 * tokens and the bootconfig token, so the ramdisk's force_normal_boot
 * cannot override the recovery request. */
#include <lk/fdt.h>
#include <lk/log.h>
#include <lk/platform.h>
#include <lk/types.h>

extern const unsigned char __android_image_start[]
    __attribute__((visibility("hidden")));
extern const unsigned char __android_image_end[]
    __attribute__((visibility("hidden")));
extern char __image_start[] __attribute__((visibility("hidden")));
void lk_android_chain_entry(void *fdt, void *entry)
    __attribute__((visibility("hidden")));

/* MT6985 DRAM starts at 0x40000000; the Image lands text_offset bytes
 * above this 2 MiB-aligned base. The live FDT, the initrd and LK itself
 * (holding the embedded stream) all sit higher, so the decoded footprint
 * must stay strictly below them. */
#define ANDROID_DRAM_BASE 0x40000000ULL

static struct lk_fdt chain_tree;
static char rebuilt_bootargs[2048];

static lk_u32 read_le32(const unsigned char *p)
{
    return (lk_u32)p[0] | (lk_u32)p[1] << 8 | (lk_u32)p[2] << 16 |
           (lk_u32)p[3] << 24;
}

static lk_u64 read_le64(const unsigned char *p)
{
    return (lk_u64)read_le32(p) | (lk_u64)read_le32(p + 4) << 32;
}

static lk_u64 stream_bytes(void)
{
    return (lk_u64)(lk_uptr)(__android_image_end - __android_image_start);
}

_Noreturn static void android_refused(const char *reason)
{
    lk_puts(reason);
#if defined(__aarch64__)
    for (;;) __asm__ volatile("wfe");
#else
    for (;;) ;
#endif
}

/* --- Minimal DEFLATE/gzip inflate (canonical Huffman, all block types) --- */

struct inflate_stream {
    const unsigned char *in;
    lk_u64 in_len, in_pos;
    unsigned long bitbuf;
    int bitcnt;
    unsigned char *out;
    lk_u64 out_cap, out_len;
    int truncated;
};

struct huffman_code {
    short count[16];
    short symbol[288];
};

/* Returns the next `need` bits, or -1 when the input is exhausted. */
static int inflate_bits(struct inflate_stream *s, int need)
{
    long value = (long)s->bitbuf;
    while (s->bitcnt < need) {
        if (s->in_pos >= s->in_len) return -1;
        value |= (long)s->in[s->in_pos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = (unsigned long)(value >> need);
    s->bitcnt -= need;
    return (int)(value & ((1L << need) - 1));
}

static int huffman_decode(struct inflate_stream *s, const struct huffman_code *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        int bit = inflate_bits(s, 1);
        if (bit < 0) return -1;
        code |= bit;
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -10; /* over-subscribed or incomplete code */
}

static int huffman_construct(struct huffman_code *h, const short *length, int n)
{
    for (int len = 0; len < 16; len++) h->count[len] = 0;
    for (int symbol = 0; symbol < n; symbol++) h->count[length[symbol]]++;
    if (h->count[0] == n) return 0; /* degenerate but complete */
    int left = 1;
    for (int len = 1; len < 16; len++) {
        left <<= 1;
        left -= h->count[len];
        if (left < 0) return left; /* over-subscribed */
    }
    short offsets[16];
    offsets[1] = 0;
    for (int len = 1; len < 15; len++) offsets[len + 1] = offsets[len] + h->count[len];
    for (int symbol = 0; symbol < n; symbol++)
        if (length[symbol]) h->symbol[offsets[length[symbol]]++] = (short)symbol;
    return left; /* >0 means incomplete, which is fine for a single block */
}

static int inflate_stored(struct inflate_stream *s)
{
    s->bitbuf = 0;
    s->bitcnt = 0;
    if (s->in_pos + 4 > s->in_len) return -1;
    unsigned length = (unsigned)s->in[s->in_pos] | (unsigned)s->in[s->in_pos + 1] << 8;
    s->in_pos += 4;
    if (s->in_pos + length > s->in_len) return -1;
    if (s->out_len + length > s->out_cap) {
        length = (unsigned)(s->out_cap - s->out_len);
        for (unsigned i = 0; i < length; i++)
            s->out[s->out_len + i] = s->in[s->in_pos + i];
        s->out_len = s->out_cap;
        s->truncated = 1;
        return 1; /* peek stop */
    }
    for (unsigned i = 0; i < length; i++)
        s->out[s->out_len + i] = s->in[s->in_pos + i];
    s->out_len += length;
    s->in_pos += length;
    return 0;
}

static const short length_base[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
    67, 83, 99, 115, 131, 163, 195, 227, 258};
static const short length_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4,
    5, 5, 5, 5, 0};
static const short distance_base[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513,
    769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const short distance_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10,
    11, 11, 12, 12, 13, 13};

static int inflate_codes(struct inflate_stream *s,
                         const struct huffman_code *lencode,
                         const struct huffman_code *distcode)
{
    for (;;) {
        int symbol = huffman_decode(s, lencode);
        if (symbol < 0) return symbol;
        if (symbol < 256) {
            if (s->out_len == s->out_cap) {
                s->truncated = 1;
                return 1; /* peek stop */
            }
            s->out[s->out_len++] = (unsigned char)symbol;
        } else if (symbol == 256) {
            return 0;
        } else {
            symbol -= 257;
            if (symbol >= 29) return -10;
            int bits = inflate_bits(s, length_extra[symbol]);
            if (bits < 0) return -1;
            unsigned length = (unsigned)length_base[symbol] + (unsigned)bits;
            symbol = huffman_decode(s, distcode);
            if (symbol < 0) return symbol;
            if (symbol >= 30) return -10;
            bits = inflate_bits(s, distance_extra[symbol]);
            if (bits < 0) return -1;
            lk_u64 distance = (lk_u64)distance_base[symbol] + (lk_u64)bits;
            if (!distance || distance > s->out_len) return -11;
            while (length--) {
                if (s->out_len == s->out_cap) {
                    s->truncated = 1;
                    return 1; /* peek stop */
                }
                s->out[s->out_len] = s->out[s->out_len - distance];
                s->out_len++;
            }
        }
    }
}

static int inflate_fixed(struct inflate_stream *s)
{
    static struct huffman_code lencode, distcode;
    static int built;
    if (!built) {
        short lengths[288];
        int symbol = 0;
        for (; symbol < 144; symbol++) lengths[symbol] = 8;
        for (; symbol < 256; symbol++) lengths[symbol] = 9;
        for (; symbol < 280; symbol++) lengths[symbol] = 7;
        for (; symbol < 288; symbol++) lengths[symbol] = 8;
        huffman_construct(&lencode, lengths, 288);
        for (symbol = 0; symbol < 30; symbol++) lengths[symbol] = 5;
        huffman_construct(&distcode, lengths, 30);
        built = 1;
    }
    return inflate_codes(s, &lencode, &distcode);
}

static int inflate_dynamic(struct inflate_stream *s)
{
    static const short order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    short lengths[288 + 30];
    int index = 0;
    int nlen = inflate_bits(s, 5), ndist = inflate_bits(s, 5);
    int ncode = inflate_bits(s, 4);
    if (nlen < 0 || ndist < 0 || ncode < 0) return -1;
    nlen += 257;
    ndist += 1;
    ncode += 4;
    if (nlen > 288 || ndist > 30) return -3;
    for (index = 0; index < ncode; index++) {
        int bits = inflate_bits(s, 3);
        if (bits < 0) return -1;
        lengths[order[index]] = (short)bits;
    }
    for (; index < 19; index++) lengths[order[index]] = 0;
    struct huffman_code lencode;
    if (huffman_construct(&lencode, lengths, 19)) return -4;
    index = 0;
    while (index < nlen + ndist) {
        int symbol = huffman_decode(s, &lencode);
        if (symbol < 0) return symbol;
        if (symbol < 16) {
            lengths[index++] = (short)symbol;
        } else {
            int len = 0, bits;
            if (symbol == 16) {
                if (!index) return -5;
                len = lengths[index - 1];
                bits = inflate_bits(s, 2);
                if (bits < 0) return -1;
                bits += 3;
            } else if (symbol == 17) {
                bits = inflate_bits(s, 3);
                if (bits < 0) return -1;
                bits += 3;
            } else {
                bits = inflate_bits(s, 7);
                if (bits < 0) return -1;
                bits += 11;
            }
            if (index + bits > nlen + ndist) return -6;
            while (bits--) lengths[index++] = (short)len;
        }
    }
    if (lengths[256] == 0) return -9;
    struct huffman_code distcode;
    int error = huffman_construct(&lencode, lengths, nlen);
    if (error && (error > 0 || nlen != lencode.count[0] + lencode.count[1]))
        return -7;
    error = huffman_construct(&distcode, lengths + nlen, ndist);
    if (error && (error > 0 || ndist != distcode.count[0] + distcode.count[1]))
        return -8;
    return inflate_codes(s, &lencode, &distcode);
}

/* Inflate a gzip stream (RFC 1952 header, DEFLATE body) into out. When the
 * output cap is reached the decode stops and reports truncation, which the
 * header peek relies on; a complete decode requires !truncated. */
static int gzip_inflate(const unsigned char *stream, lk_u64 stream_len,
                        unsigned char *out, lk_u64 out_cap,
                        lk_u64 *produced, int *truncated)
{
    struct inflate_stream state = {stream, stream_len, 10, 0, 0, out, out_cap, 0, 0};
    if (stream_len < 18 || stream[0] != 0x1f || stream[1] != 0x8b ||
        stream[2] != 8)
        return -1;
    unsigned flags = stream[3];
    if (flags & 0xe0) return -2; /* reserved bits must be clear */
    lk_u64 p = 10;
    for (int field = 0; field < 4; field++) {
        if (!(flags & (1 << field))) continue;
        if (field == 1) { /* FEXTRA */
            if (p + 2 > stream_len) return -1;
            p += 2 + (lk_u64)stream[p] + ((lk_u64)stream[p + 1] << 8);
        } else if (field == 2) { /* FNAME */
            while (p < stream_len && stream[p]) p++;
            p++;
        } else if (field == 3) { /* FCOMMENT */
            while (p < stream_len && stream[p]) p++;
            p++;
        } else { /* FHCRC */
            p += 2;
        }
        if (p > stream_len) return -1;
    }
    state.in_pos = p;
    int last, error;
    do {
        last = inflate_bits(&state, 1);
        if (last < 0) return -1;
        int type = inflate_bits(&state, 2);
        if (type < 0) return -1;
        if (type == 0) error = inflate_stored(&state);
        else if (type == 1) error = inflate_fixed(&state);
        else if (type == 2) error = inflate_dynamic(&state);
        else return -3;
        if (error) {
            if (error == 1 && state.truncated) break; /* peek stop */
            return error;
        }
    } while (!last);
    if (!state.truncated) {
        /* The gzip trailer (CRC32, ISIZE) must fit; ISIZE is checked
         * against the produced byte count. */
        lk_u64 trailer = state.in_pos - (lk_u64)state.bitcnt / 8;
        if (trailer + 8 > stream_len) return -1;
        lk_u64 isize = (lk_u64)read_le32(stream + trailer + 4);
        if (isize != state.out_len) return -12;
    }
    *produced = state.out_len;
    *truncated = state.truncated;
    return 0;
}

static int image_header_fields(const unsigned char *image,
                               lk_u64 *text_offset, lk_u64 *image_size)
{
    lk_u32 code0 = read_le32(image);
    lk_u32 code1 = read_le32(image + 4);
    if (read_le32(image + 56) != 0x644d5241U) return 0;
    /* Plain branch at code0, the MZ-prefixed EFI-stub form with its
     * branch at code1, or the add-prefixed variant some Images carry. */
    int entry_ok = ((code0 & 0xfc000000U) == 0x14000000U) ||
                   (code0 == 0x91005a4dU) ||
                   ((code0 & 0xffffU) == 0x5a4dU &&
                    (code1 & 0xfc000000U) == 0x14000000U);
    if (!entry_ok) return 0;
    lk_u64 offset = read_le64(image + 8);
    lk_u64 size = read_le64(image + 16);
    if (offset > 0x200000 || size < 0x100000 || size > 0x10000000ULL) return 0;
    *text_offset = offset;
    *image_size = size;
    return 1;
}

/* Rebuild the recovery command line in a side buffer first: the source
 * tokens live in the same FDT memory the result is written back to. */
static int append_token(lk_u32 *length, const char *token, lk_u32 size)
{
    if ((lk_u64)*length + size + 1 >= sizeof(rebuilt_bootargs)) return -1;
    if (*length) rebuilt_bootargs[(*length)++] = ' ';
    for (lk_u32 i = 0; i < size; i++)
        rebuilt_bootargs[(*length)++] = token[i];
    return 0;
}

static int append_literal(lk_u32 *length, const char *token)
{
    lk_u32 size = 0;
    while (token[size]) size++;
    return append_token(length, token, size);
}

static int token_equals(const char *token, lk_u32 size, const char *literal)
{
    for (lk_u32 i = 0; i < size; i++) {
        if (!literal[i] || token[i] != literal[i]) return 0;
    }
    return literal[size] == 0;
}

static int token_starts(const char *token, lk_u32 size, const char *prefix)
{
    for (lk_u32 i = 0; i < size; i++) {
        if (!prefix[i]) return 1;
        if (token[i] != prefix[i]) return 0;
    }
    return 0;
}

static int rewrite_recovery_bootargs(struct lk_fdt *tree)
{
    const unsigned char *value;
    lk_u32 size;
    if (lk_fdt_chosen_property(tree, "bootargs", &value, &size) || !size)
        return -1;
    lk_u32 length = 0;
    lk_u32 i = 0;
    while (i < size && value[i]) {
        while (i < size && value[i] == ' ') i++;
        lk_u32 start = i;
        while (i < size && value[i] && value[i] != ' ') i++;
        lk_u32 span = i - start;
        if (!span) break;
        const char *token = (const char *)value + start;
        if (token_starts(token, span, "androidboot.")) continue;
        if (token_equals(token, span, "bootconfig")) continue;
        if (append_token(&length, token, span)) return -1;
    }
    if (append_literal(&length, "androidboot.force_normal_boot=0") ||
        append_literal(&length, "androidboot.mode=recovery") ||
        append_literal(&length, "androidboot.hardware=mt6985") ||
        append_literal(&length, "androidboot.slot_suffix=_b") ||
        append_literal(&length, "androidboot.verifiedbootstate=orange") ||
        append_literal(&length,
                       "androidboot.boot_devices=bootdevice,"
                       "soc/112b0000.ufshci,112b0000.ufshci"))
        return -1;
    if (length + 1 > size) return -1;
    unsigned char *target = (unsigned char *)value;
    for (lk_u32 j = 0; j < size; j++)
        target[j] = j < length ? (unsigned char)rebuilt_bootargs[j] : 0;
    return 0;
}

int lk_platform_android_present(void)
{
    unsigned char peek[128];
    lk_u64 produced;
    int truncated;
    if (gzip_inflate(__android_image_start, stream_bytes(), peek,
                     sizeof(peek), &produced, &truncated))
        return 0;
    if (produced < 128 || !truncated) return 0;
    lk_u64 text_offset, declared;
    return image_header_fields(peek, &text_offset, &declared);
}

_Noreturn void lk_platform_android_boot(void *fdt, int recovery)
{
    lk_debug_event("android.chain", 1);
    unsigned char peek[128];
    lk_u64 produced;
    int truncated;
    if (gzip_inflate(__android_image_start, stream_bytes(), peek,
                     sizeof(peek), &produced, &truncated) ||
        produced < 128 || !truncated)
        android_refused("YukinoXNU: Android stream missing or malformed\n");
    lk_u64 text_offset, declared;
    if (!image_header_fields(peek, &text_offset, &declared))
        android_refused("YukinoXNU: Android Image header malformed\n");

    const struct lk_fdt *live = fdt;
    if (!live || !live->data ||
        lk_fdt_open(live->data, LK_FDT_MAX_SIZE, &chain_tree))
        android_refused("YukinoXNU: Android boot refused; live FDT unusable\n");
    lk_u64 initrd_start, initrd_end;
    if (lk_fdt_chosen_u64(&chain_tree, "linux,initrd-start", &initrd_start) ||
        lk_fdt_chosen_u64(&chain_tree, "linux,initrd-end", &initrd_end) ||
        initrd_end <= initrd_start)
        android_refused("YukinoXNU: Android boot refused; no initrd in live FDT\n");

    lk_u64 destination = ANDROID_DRAM_BASE + text_offset;
    lk_u64 footprint = destination + declared;
    lk_u64 fdt_address = (lk_u64)(lk_uptr)chain_tree.data;
    lk_u64 lk_base = (lk_u64)(lk_uptr)__image_start;
    if (footprint > fdt_address || footprint > lk_base ||
        footprint > (lk_u64)(lk_uptr)__android_image_start)
        android_refused(
            "YukinoXNU: Android boot refused; footprint overlaps FDT or LK\n");

    lk_puts("YukinoXNU: Android initrd=");
    lk_puthex(initrd_start);
    lk_puts("-");
    lk_puthex(initrd_end);
    lk_puts(" FDT=");
    lk_puthex(fdt_address);
    lk_puts("\n");
    lk_puts("YukinoXNU: Android stream bytes=");
    lk_putdec(stream_bytes());
    lk_puts(" declared=");
    lk_putdec(declared);
    lk_puts(" entry=");
    lk_puthex(destination);
    lk_puts(" recovery=");
    lk_putdec((unsigned)recovery);
    lk_puts("\n");

    if (recovery && rewrite_recovery_bootargs(&chain_tree))
        android_refused(
            "YukinoXNU: Android boot refused; recovery bootargs unwritable\n");

    lk_puts("YukinoXNU: Android inflating\n");
    if (gzip_inflate(__android_image_start, stream_bytes(),
                     (unsigned char *)(lk_uptr)destination, declared,
                     &produced, &truncated) ||
        truncated || produced < 0x100000 || produced > declared ||
        !image_header_fields((const unsigned char *)(lk_uptr)destination,
                             &text_offset, &declared) ||
        text_offset != destination - ANDROID_DRAM_BASE)
        android_refused("YukinoXNU: Android inflate failed or Image invalid\n");

    lk_debug_event("android.chain", 2);
    lk_puts("YukinoXNU: Android inflated bytes=");
    lk_putdec(produced);
    lk_puts("\n");
    lk_puts("YukinoXNU: entering Android\n");
    lk_android_chain_entry((void *)(lk_uptr)fdt_address,
                           (void *)(lk_uptr)destination);
    for (;;) ;
}
