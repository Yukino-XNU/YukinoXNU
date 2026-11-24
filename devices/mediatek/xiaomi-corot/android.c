/* corot (MT6985) Android chainload: the strong platform hooks behind the
 * boot-menu Android and Recovery entries, following docs/lk-boot-menu.md.
 *
 * The stock bootloader already loaded the init_boot and vendor_boot
 * ramdisks into the initrd region and described them plus the Android
 * bootargs in the live FDT. Selecting Android decodes the embedded
 * LZ4-legacy stock kernel stream straight to the DRAM base and enters it
 * with the live FDT; the boot image kernel field itself is packed as
 * LZ4-legacy too, because the stock gzip decompression path refuses
 * oversized outputs. Recovery additionally rewrites the chosen bootargs,
 * dropping the androidboot tokens and the bootconfig token, so the
 * ramdisk's force_normal_boot cannot override the recovery request. */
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

/* One LZ4 block. Fills at most out_cap bytes; when the output runs out
 * mid-sequence it fills what fits, reports truncation and returns the
 * produced count. Malformed input returns (lk_u64)-1. */
static lk_u64 lz4_block_decode(const unsigned char *src, lk_u64 src_len,
                               unsigned char *out, lk_u64 out_cap,
                               int *truncated)
{
    lk_u64 i = 0, produced = 0;
    *truncated = 0;
    while (i < src_len) {
        unsigned char token = src[i++];
        lk_u64 literals = token >> 4;
        if (literals == 15) {
            unsigned char more;
            do {
                if (i >= src_len) return (lk_u64)-1;
                more = src[i++];
                literals += more;
            } while (more == 255);
        }
        if (i + literals > src_len) return (lk_u64)-1;
        if (produced + literals > out_cap) {
            lk_u64 fit = out_cap - produced;
            for (lk_u64 k = 0; k < fit; k++) out[produced + k] = src[i + k];
            *truncated = 1;
            return out_cap;
        }
        for (lk_u64 k = 0; k < literals; k++) out[produced + k] = src[i + k];
        i += literals;
        produced += literals;
        if (i >= src_len) break;
        if (i + 2 > src_len) return (lk_u64)-1;
        lk_u64 offset = (lk_u64)src[i] | (lk_u64)src[i + 1] << 8;
        i += 2;
        if (!offset || offset > produced) return (lk_u64)-1;
        lk_u64 match = (lk_u64)(token & 15) + 4;
        if ((token & 15) == 15) {
            unsigned char more;
            do {
                if (i >= src_len) return (lk_u64)-1;
                more = src[i++];
                match += more;
            } while (more == 255);
        }
        if (produced + match > out_cap) {
            lk_u64 fit = out_cap - produced;
            for (lk_u64 k = 0; k < fit; k++)
                out[produced + k] = out[produced - offset + k];
            *truncated = 1;
            return out_cap;
        }
        for (lk_u64 k = 0; k < match; k++)
            out[produced + k] = out[produced - offset + k];
        produced += match;
    }
    return produced;
}

/* LZ4-legacy stream: [magic][u32 block size][block data]* */
static int lz4_stream_decode(const unsigned char *stream, lk_u64 stream_len,
                             unsigned char *out, lk_u64 out_cap,
                             lk_u64 *produced, int *truncated)
{
    if (stream_len < 8 || read_le32(stream) != 0x184c2102U) return -1;
    lk_u64 p = 4, total = 0;
    *truncated = 0;
    while (p + 4 <= stream_len) {
        lk_u32 block = read_le32(stream + p);
        p += 4;
        if (!block || p + block > stream_len) return -1;
        int cut = 0;
        lk_u64 count = lz4_block_decode(stream + p, block, out + total,
                                        out_cap - total, &cut);
        if (count == (lk_u64)-1) return -1;
        total += count;
        p += block;
        if (cut) {
            *truncated = 1;
            break;
        }
    }
    if (!*truncated && p != stream_len) return -1;
    *produced = total;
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
    if (lz4_stream_decode(__android_image_start, stream_bytes(), peek,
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
    if (lz4_stream_decode(__android_image_start, stream_bytes(), peek,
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

    lk_puts("YukinoXNU: Android decoding\n");
    lk_u64 decoded;
    if (lz4_stream_decode(__android_image_start, stream_bytes(),
                          (unsigned char *)(lk_uptr)destination, declared,
                          &decoded, &truncated) ||
        truncated || decoded < 0x100000 || decoded > declared ||
        !image_header_fields((const unsigned char *)(lk_uptr)destination,
                             &text_offset, &declared) ||
        text_offset != destination - ANDROID_DRAM_BASE)
        android_refused("YukinoXNU: Android decode failed or Image invalid\n");

    lk_debug_event("android.chain", 2);
    lk_puts("YukinoXNU: Android decoded bytes=");
    lk_putdec(decoded);
    lk_puts("\n");
    lk_puts("YukinoXNU: entering Android\n");
    lk_android_chain_entry((void *)(lk_uptr)fdt_address,
                           (void *)(lk_uptr)destination);
    for (;;) ;
}
