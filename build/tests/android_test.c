#include <assert.h>
#include <stdio.h>
#include <string.h>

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

static void put_le64(unsigned char *at, lk_u64 value)
{
    put_le32(at, (lk_u32)value);
    put_le32(at + 4, (lk_u32)(value >> 32));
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

/* Exactly 1024 stream bytes: magic + one literal-only block whose
 * sequence is 1 token + 4 extension bytes + 1011 literals. */
static void craft_blob_stream(const unsigned char *header)
{
    memset(test_image_blob, 0, sizeof(test_image_blob));
    put_le32(test_image_blob, 0x184c2102U);
    unsigned char *sequence = test_image_blob + 8;
    sequence[0] = 0xf0;
    sequence[1] = 255;
    sequence[2] = 255;
    sequence[3] = 255;
    sequence[4] = 201; /* 15 + 3*255 + 201 = 1011 literals */
    memcpy(sequence + 5, header, 128);
    put_le32(test_image_blob + 4, 1 + 4 + 1011);
}

/* Append a literal-only block to a local stream buffer. */
static unsigned int emit_literals(unsigned char *stream, unsigned int length,
                                  const unsigned char *data, unsigned int count)
{
    unsigned char sequence[4096];
    unsigned int size = 0;
    if (count < 15) {
        sequence[size++] = (unsigned char)(count << 4);
    } else {
        unsigned int remaining = count - 15;
        sequence[size++] = 0xf0;
        while (remaining >= 255) {
            sequence[size++] = 255;
            remaining -= 255;
        }
        sequence[size++] = (unsigned char)remaining;
    }
    memcpy(sequence + size, data, count);
    size += count;
    put_le32(stream + length, size);
    memcpy(stream + length + 4, sequence, size);
    return length + 4 + size;
}

int main(void)
{
    struct lk_fdt tree;
    lk_u64 value, produced;
    int truncated;
    unsigned char buffer[8192];

    /* LZ4 block and stream decoding. */
    put_le32(buffer, 0x184c2102U);
    unsigned int length = emit_literals(buffer, 4, (const unsigned char *)"hello world", 11);
    assert(lz4_stream_decode(buffer, length, buffer + 4096, 8192 - 4096,
                             &produced, &truncated) == 0);
    assert(produced == 11 && !truncated &&
           memcmp(buffer + 4096, "hello world", 11) == 0);

    /* A match sequence: 4 literals then a 6-byte match at offset 4. */
    put_le32(buffer, 0x184c2102U);
    {
        unsigned char sequence[] = {(4 << 4) | 2, 'A', 'B', 'C', 'D', 4, 0};
        put_le32(buffer + 4, sizeof(sequence));
        memcpy(buffer + 8, sequence, sizeof(sequence));
        length = 8 + sizeof(sequence);
    }
    assert(lz4_stream_decode(buffer, length, buffer + 4096, 8192 - 4096,
                             &produced, &truncated) == 0);
    assert(produced == 10 && !truncated &&
           memcmp(buffer + 4096, "ABCDABCDAB", 10) == 0);

    /* Two literal blocks concatenate. */
    put_le32(buffer, 0x184c2102U);
    length = emit_literals(buffer, 4, (const unsigned char *)"one", 3);
    length = emit_literals(buffer, length, (const unsigned char *)"two", 3);
    assert(lz4_stream_decode(buffer, length, buffer + 4096, 8192 - 4096,
                             &produced, &truncated) == 0);
    assert(produced == 6 && !truncated &&
           memcmp(buffer + 4096, "onetwo", 6) == 0);

    /* Output exhaustion truncates instead of failing. */
    put_le32(buffer, 0x184c2102U);
    length = emit_literals(buffer, 4, (const unsigned char *)"0123456789abcdef", 16);
    assert(lz4_stream_decode(buffer, length, buffer + 4096, 8,
                             &produced, &truncated) == 0);
    assert(produced == 8 && truncated &&
           memcmp(buffer + 4096, "01234567", 8) == 0);

    /* Malformed streams are refused. */
    put_le32(buffer, 0x184c2102U + 1);
    assert(lz4_stream_decode(buffer, 4, buffer + 4096, 8, &produced,
                             &truncated) == -1);
    put_le32(buffer, 0x184c2102U);
    put_le32(buffer + 4, 100); /* block beyond the stream */
    assert(lz4_stream_decode(buffer, 8, buffer + 4096, 8, &produced,
                             &truncated) == -1);
    {
        unsigned char sequence[] = {(4 << 4) | 0, 'A', 'B', 'C', 'D', 0, 0};
        put_le32(buffer, 0x184c2102U);
        put_le32(buffer + 4, sizeof(sequence));
        memcpy(buffer + 8, sequence, sizeof(sequence));
        assert(lz4_stream_decode(buffer, 8 + sizeof(sequence), buffer + 4096,
                                 8, &produced, &truncated) == -1);
    }

    /* Header validation matrix on decoded bytes. */
    write_header(buffer, 0x14000010, 0, 0, 48168960);
    lk_u64 text_offset, declared;
    assert(image_header_fields(buffer, &text_offset, &declared) == 1 &&
           text_offset == 0 && declared == 48168960);
    write_header(buffer, 0xfa405a4d, 0x14a1bfff, 0, 48168960);
    assert(image_header_fields(buffer, &text_offset, &declared) == 1);
    write_header(buffer, 0x91005a4d, 0, 0, 48168960);
    assert(image_header_fields(buffer, &text_offset, &declared) == 1);
    write_header(buffer, 0x14000010, 0, 0, 0x10000);
    assert(image_header_fields(buffer, &text_offset, &declared) == 0);
    write_header(buffer, 0x14000010, 0, 0x300000, 48168960);
    assert(image_header_fields(buffer, &text_offset, &declared) == 0);
    write_header(buffer, 0xd503201f, 0, 0, 48168960);
    assert(image_header_fields(buffer, &text_offset, &declared) == 0);
    write_header(buffer, 0x14000010, 0, 0, 48168960);
    put_le32(buffer + 56, 0x644d5242);
    assert(image_header_fields(buffer, &text_offset, &declared) == 0);

    /* Present() peeks the embedded stream without decoding it fully. */
    write_header(buffer, 0x14000010, 0, 0, 48168960);
    craft_blob_stream(buffer);
    assert(lk_platform_android_present() == 1);
    write_header(buffer, 0xfa405a4d, 0x14a1bfff, 0x80000, 2097152);
    craft_blob_stream(buffer);
    assert(lk_platform_android_present() == 1);
    write_header(buffer, 0xd503201f, 0, 0, 48168960);
    craft_blob_stream(buffer);
    assert(lk_platform_android_present() == 0);
    write_header(buffer, 0x14000010, 0, 0, 48168960);
    craft_blob_stream(buffer);
    put_le32(test_image_blob, 0x184c2102U + 1);
    assert(lk_platform_android_present() == 0);
    craft_blob_stream(buffer);
    put_le32(test_image_blob + 4, 4096); /* block beyond the stream span */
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

    puts("Android chainload LZ4, header and recovery bootargs tests passed");
    return 0;
}
