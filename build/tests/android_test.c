#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <zlib.h>

#include "../../devices/mediatek/xiaomi-corot/android.c"

/* Host stand-ins for the log API the chainload code prints through. */
void lk_puts(const char *text) { fputs(text, stdout); }
void lk_puthex(lk_u64 value) { printf("%llx", (unsigned long long)value); }
void lk_putdec(lk_u64 value) { printf("%llu", (unsigned long long)value); }

/* Host stand-ins for the linker-script bounds and the assembly entry. */
unsigned char test_image_blob[1024];
char __image_start[16];
void lk_android_chain_entry(void *fdt, void *entry)
{
    printf("chain-entry fdt=%p entry=%p\n", fdt, entry);
}

static void t32(unsigned char *at, lk_u32 value)
{
    at[0] = value >> 24;
    at[1] = value >> 16;
    at[2] = value >> 8;
    at[3] = value;
}

static void put_le32(unsigned char *at, lk_u32 value)
{
    at[0] = value;
    at[1] = value >> 8;
    at[2] = value >> 16;
    at[3] = value >> 24;
}

static void put_be64(unsigned char *at, lk_u64 value)
{
    t32(at, (lk_u32)(value >> 32));
    t32(at + 4, (lk_u32)value);
}

static void put_le64(unsigned char *at, lk_u64 value)
{
    put_le32(at, (lk_u32)value);
    put_le32(at + 4, (lk_u32)(value >> 32));
}

/* Same deterministic container the build-side gzip_payload() produces. */
static unsigned long gzip_of(const unsigned char *data, unsigned long length,
                             unsigned char *out, unsigned long out_size,
                             int level)
{
    z_stream stream = {0};
    if (deflateInit2(&stream, level, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY))
        return 0;
    unsigned long used = 10;
    memcpy(out, "\x1f\x8b\x08\0\0\0\0\0\x02\xff", 10);
    stream.next_in = (unsigned char *)data;
    stream.avail_in = (unsigned)length;
    stream.next_out = out + 10;
    stream.avail_out = (unsigned)(out_size - 18);
    int status = deflate(&stream, Z_FINISH);
    deflateEnd(&stream);
    if (status != Z_STREAM_END) return 0;
    used += stream.total_out;
    struct { lk_u32 crc, len; } trailer = {crc32(crc32(0, 0, 0), data, (unsigned)length),
                                           (lk_u32)length};
    memcpy(out + used, &trailer, 8);
    return used + 8;
}

static const char *const sample_bootargs =
    "console=tty0 root=/dev/ram rcupdate.rcu_expedited=1 "
    "androidboot.mode=normal androidboot.slot_suffix=_b "
    "firmware_class.path=/vendor/etc/firmware bootconfig "
    "androidboot.verifiedbootstate=orange";

static unsigned char fdt[2048];
static unsigned char strtab[512];
static unsigned int fdt_len, strtab_len;

static unsigned int intern(const char *name)
{
    unsigned int offset = strtab_len;
    unsigned int span = strlen(name) + 1;
    memcpy(strtab + strtab_len, name, span);
    strtab_len += span;
    return offset;
}

static void token(unsigned int value)
{
    t32(fdt + fdt_len, value);
    fdt_len += 4;
}

static void node(const char *name)
{
    token(1);
    unsigned int span = strlen(name) + 1;
    memcpy(fdt + fdt_len, name, span);
    fdt_len += (span + 3) & ~3U;
}

static void property(const char *name, const void *value, unsigned int length)
{
    token(3);
    token(length);
    token(intern(name));
    memcpy(fdt + fdt_len, value, length);
    fdt_len += (length + 3) & ~3U;
}

static void build_fdt(const char *bootargs, unsigned int capacity)
{
    unsigned char initrd[16];
    put_be64(initrd, 0x66f00000ULL);
    put_be64(initrd + 8, 0x69998cdfULL);
    fdt_len = 56;
    strtab_len = 0;
    memset(fdt, 0, sizeof(fdt));
    memset(strtab, 0, sizeof(strtab));
    node("");
    node("chosen");
    if (bootargs) {
        char value[1024];
        assert(capacity >= strlen(bootargs) + 1);
        memset(value, 0, sizeof(value));
        strcpy(value, bootargs);
        property("bootargs", value, capacity);
    }
    property("linux,initrd-start", initrd, 8);
    property("linux,initrd-end", initrd + 8, 8);
    token(2);
    token(2);
    token(9);
    memcpy(fdt + fdt_len, strtab, strtab_len);
    t32(fdt, 0xd00dfeed);
    t32(fdt + 4, fdt_len + strtab_len);
    t32(fdt + 8, 56);
    t32(fdt + 12, fdt_len);
    t32(fdt + 16, 40);
    t32(fdt + 20, 17);
    t32(fdt + 24, 16);
    t32(fdt + 28, 0);
    t32(fdt + 32, strtab_len);
    t32(fdt + 36, fdt_len - 56);
}

static void write_header(unsigned char *image, lk_u32 code0, lk_u32 code1,
                         lk_u64 text_offset, lk_u64 image_size)
{
    memset(image, 0, 128);
    put_le32(image, code0);
    put_le32(image + 4, code1);
    put_le64(image + 8, text_offset);
    put_le64(image + 16, image_size);
    put_le32(image + 56, 0x644d5241U);
}

int main(void)
{
    struct lk_fdt tree;
    lk_u64 value, produced;
    int truncated;
    unsigned char plain[4096], stream[8192], output[8192];

    /* Full round trip over a dynamic-Huffman payload (random head, a
     * highly repetitive middle, random tail). */
    srand(7);
    for (unsigned i = 0; i < 1024; i++) plain[i] = (unsigned char)rand();
    for (unsigned i = 1024; i < 2824; i++) plain[i] = "REPEAT"[i % 6];
    for (unsigned i = 2824; i < 3336; i++) plain[i] = (unsigned char)rand();
    unsigned long stream_len = gzip_of(plain, 3336, stream, sizeof(stream), 9);
    assert(stream_len && stream_len < 2000); /* dynamic block must dominate */
    assert(gzip_inflate(stream, stream_len, output, sizeof(output),
                        &produced, &truncated) == 0);
    assert(produced == 3336 && !truncated &&
           memcmp(output, plain, 3336) == 0);

    /* Stored blocks via level 0. */
    stream_len = gzip_of(plain, 3336, stream, sizeof(stream), 0);
    assert(stream_len > 3336);
    assert(gzip_inflate(stream, stream_len, output, sizeof(output),
                        &produced, &truncated) == 0);
    assert(produced == 3336 && !truncated &&
           memcmp(output, plain, 3336) == 0);

    /* Short repetitive payload lands in a fixed-Huffman block. */
    for (unsigned i = 0; i < 240; i++) plain[i] = (unsigned char)("hello world "[i % 12]);
    stream_len = gzip_of(plain, 240, stream, sizeof(stream), 9);
    assert(stream_len < 100);
    assert(gzip_inflate(stream, stream_len, output, sizeof(output),
                        &produced, &truncated) == 0);
    assert(produced == 240 && !truncated &&
           memcmp(output, plain, 240) == 0);

    /* Output exhaustion truncates instead of failing. */
    assert(gzip_inflate(stream, stream_len, output, 128,
                        &produced, &truncated) == 0);
    assert(produced == 128 && truncated && memcmp(output, plain, 128) == 0);

    /* Malformed streams are refused. */
    assert(gzip_inflate(stream, 9, output, sizeof(output), &produced,
                        &truncated) != 0);
    stream_len = gzip_of(plain, 240, stream, sizeof(stream), 9);
    stream[2] = 9; /* unknown compression method */
    assert(gzip_inflate(stream, stream_len, output, sizeof(output),
                        &produced, &truncated) != 0);
    stream_len = gzip_of(plain, 240, stream, sizeof(stream), 9);
    stream[stream_len - 4] ^= 0xff; /* corrupt ISIZE */
    assert(gzip_inflate(stream, stream_len, output, sizeof(output),
                        &produced, &truncated) == -12);
    stream_len = gzip_of(plain, 240, stream, sizeof(stream), 9);
    stream[10] = 0x07; /* reserved block type 3 */
    assert(gzip_inflate(stream, stream_len, output, sizeof(output),
                        &produced, &truncated) == -3);

    /* Header validation matrix on decoded bytes. */
    write_header(plain, 0x14000010, 0, 0, 48168960);
    lk_u64 text_offset, declared;
    assert(image_header_fields(plain, &text_offset, &declared) == 1 &&
           text_offset == 0 && declared == 48168960);
    write_header(plain, 0xfa405a4d, 0x14a1bfff, 0, 48168960);
    assert(image_header_fields(plain, &text_offset, &declared) == 1);
    write_header(plain, 0x91005a4d, 0, 0, 48168960);
    assert(image_header_fields(plain, &text_offset, &declared) == 1);
    write_header(plain, 0x14000010, 0, 0, 0x10000);
    assert(image_header_fields(plain, &text_offset, &declared) == 0);
    write_header(plain, 0x14000010, 0, 0x300000, 48168960);
    assert(image_header_fields(plain, &text_offset, &declared) == 0);
    write_header(plain, 0xd503201f, 0, 0, 48168960);
    assert(image_header_fields(plain, &text_offset, &declared) == 0);
    write_header(plain, 0x14000010, 0, 0, 48168960);
    put_le32(plain + 56, 0x644d5242);
    assert(image_header_fields(plain, &text_offset, &declared) == 0);

    /* Present() peeks the embedded gzip stream without inflating it
     * fully; the fixed 1024-byte blob span tolerates trailing space.
     * The stream must decode past the 128-byte peek window so the
     * truncation the peek relies on actually happens. */
    write_header(plain, 0x14000010, 0, 0, 48168960);
    memset(test_image_blob, 0, sizeof(test_image_blob));
    stream_len = gzip_of(plain, 256, test_image_blob, sizeof(test_image_blob), 1);
    assert(stream_len && stream_len <= sizeof(test_image_blob));
    assert(lk_platform_android_present() == 1);
    write_header(plain, 0xfa405a4d, 0x14a1bfff, 0x80000, 2097152);
    memset(test_image_blob, 0, sizeof(test_image_blob));
    stream_len = gzip_of(plain, 256, test_image_blob, sizeof(test_image_blob), 1);
    assert(lk_platform_android_present() == 1);
    write_header(plain, 0xd503201f, 0, 0, 48168960);
    memset(test_image_blob, 0, sizeof(test_image_blob));
    stream_len = gzip_of(plain, 256, test_image_blob, sizeof(test_image_blob), 1);
    assert(lk_platform_android_present() == 0);
    write_header(plain, 0x14000010, 0, 0, 48168960);
    memset(test_image_blob, 0, sizeof(test_image_blob));
    stream_len = gzip_of(plain, 256, test_image_blob, sizeof(test_image_blob), 1);
    test_image_blob[0] = 0x1e; /* not gzip */
    assert(lk_platform_android_present() == 0);

    /* The recovery rewrite keeps the property length, drops the
     * androidboot and bootconfig tokens, and appends the recovery set. */
    build_fdt(sample_bootargs, 512);
    assert(lk_fdt_open(fdt, sizeof(fdt), &tree) == 0);
    assert(lk_fdt_chosen_u64(&tree, "linux,initrd-start", &value) == 0 &&
           value == 0x66f00000ULL);
    assert(lk_fdt_chosen_u64(&tree, "linux,initrd-end", &value) == 0 &&
           value == 0x69998cdfULL);
    assert(rewrite_recovery_bootargs(&tree) == 0);
    {
        const unsigned char *data;
        lk_u32 size;
        assert(lk_fdt_chosen_property(&tree, "bootargs", &data, &size) == 0);
        assert(size == 512);
        const char *expected =
            "console=tty0 root=/dev/ram rcupdate.rcu_expedited=1 "
            "firmware_class.path=/vendor/etc/firmware "
            "androidboot.force_normal_boot=0 androidboot.mode=recovery "
            "androidboot.hardware=mt6985 androidboot.slot_suffix=_b "
            "androidboot.verifiedbootstate=orange "
            "androidboot.boot_devices=bootdevice,soc/112b0000.ufshci,"
            "112b0000.ufshci";
        assert(strlen(expected) + 1 <= size);
        assert(memcmp(data, expected, strlen(expected) + 1) == 0);
        for (lk_u32 i = strlen(expected) + 1; i < size; i++)
            assert(data[i] == 0);
        assert(tree.chosen_size >= size);
    }

    /* A property without room for the recovery tokens must be refused. */
    build_fdt("console=tty0", 13);
    assert(lk_fdt_open(fdt, sizeof(fdt), &tree) == 0);
    assert(rewrite_recovery_bootargs(&tree) == -1);

    /* A tree without bootargs must be refused. */
    build_fdt(0, 0);
    assert(lk_fdt_open(fdt, sizeof(fdt), &tree) == 0);
    assert(rewrite_recovery_bootargs(&tree) == -1);

    puts("Android chainload inflate, header and recovery bootargs tests passed");
    return 0;
}
