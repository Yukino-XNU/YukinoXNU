#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../devices/mediatek/xiaomi-corot/android.c"

/* Host stand-ins for the log API the chainload code prints through. */
void lk_puts(const char *text) { fputs(text, stdout); }
void lk_puthex(lk_u64 value) { printf("%llx", (unsigned long long)value); }
void lk_putdec(lk_u64 value) { printf("%llu", (unsigned long long)value); }

/* The linker-script bounds are redirected onto this blob by --defsym. */
unsigned char test_image_blob[1114112];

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

static void put_le64(unsigned char *at, lk_u64 value)
{
    put_le32(at, (lk_u32)value);
    put_le32(at + 4, (lk_u32)(value >> 32));
}

static void put_be64(unsigned char *at, lk_u64 value)
{
    t32(at, (lk_u32)(value >> 32));
    t32(at + 4, (lk_u32)value);
}

/* The tokens the rewrite must drop, keep and append. */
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

static void write_header(lk_u32 code0, lk_u32 code1, lk_u64 text_offset,
                         lk_u64 image_size)
{
    memset(test_image_blob, 0, 128);
    put_le32(test_image_blob, code0);
    put_le32(test_image_blob + 4, code1);
    put_le64(test_image_blob + 8, text_offset);
    put_le64(test_image_blob + 16, image_size);
    put_le32(test_image_blob + 56, 0x644d5241U);
}

int main(void)
{
    struct lk_fdt tree;
    lk_u64 initrd_start, initrd_end;

    /* Header validation matrix. */
    write_header(0x14000010, 0, 0, 48168960);
    assert(lk_platform_android_present() == 1);
    write_header(0xfa405a4d, 0x14a1bfff, 0, 48168960); /* MZ + b */
    assert(lk_platform_android_present() == 1);
    write_header(0x91005a4d, 0, 0, 48168960); /* add-prefixed variant */
    assert(lk_platform_android_present() == 1);
    write_header(0x14000010, 0, 0, 0x10000); /* declared image too small */
    assert(lk_platform_android_present() == 0);
    write_header(0x14000010, 0, 0x300000, 48168960); /* text_offset > 2 MiB */
    assert(lk_platform_android_present() == 0);
    write_header(0xd503201f, 0, 0, 48168960); /* not an entry form */
    assert(lk_platform_android_present() == 0);
    write_header(0x14000010, 0, 0, 48168960);
    put_le32(test_image_blob + 56, 0x644d5242); /* wrong magic */
    assert(lk_platform_android_present() == 0);
    write_header(0x14000010, 0, 0, 48168960);

    /* The recovery rewrite keeps the property length, drops the
     * androidboot and bootconfig tokens, and appends the recovery set. */
    build_fdt(sample_bootargs, 512);
    assert(lk_fdt_open(fdt, sizeof(fdt), &tree) == 0);
    assert(lk_fdt_chosen_u64(&tree, "linux,initrd-start", &initrd_start) == 0);
    assert(initrd_start == 0x66f00000ULL);
    assert(lk_fdt_chosen_u64(&tree, "linux,initrd-end", &initrd_end) == 0 &&
           initrd_end == 0x69998cdfULL);
    assert(rewrite_recovery_bootargs(&tree) == 0);
    {
        const unsigned char *value;
        lk_u32 size;
        assert(lk_fdt_chosen_property(&tree, "bootargs", &value, &size) == 0);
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
        assert(memcmp(value, expected, strlen(expected) + 1) == 0);
        for (lk_u32 i = strlen(expected) + 1; i < size; i++)
            assert(value[i] == 0);
        /* The token edits must stay within the chosen span. */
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

    puts("Android chainload header and recovery bootargs tests passed");
    return 0;
}
