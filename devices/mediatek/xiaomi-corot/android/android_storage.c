/* corot Android payload fallback: read the boot partition back through the
 * UFS controller the stock loader left running.
 *
 * The corot loader caps the boot ramdisk it will map (roughly 48 MiB), and the
 * stock initrd already claims 44.6 MiB of that, so the stock Android Image
 * cannot ride in the boot ramdisk.  It travels as a trailer past the boot
 * image instead, outside every range the boot header describes, and this
 * module reads it back by GPT name.  LK runs with the MMU and D-cache off, so
 * physical addresses are DMA addresses and the sync hook only orders stores.
 */
#include <lk/block.h>
#include <lk/cpu.h>
#include <lk/log.h>
#include <lk/ufs.h>
#include <platform/ufs.h>

#define UFS_BASE 0x112b0000ULL
#define UFS_AO 0x112b8000ULL
#define UFS_PDN 0x112bb000ULL

/* Free DRAM between the decoded Android Image (ends ~0x42df0000) and the
 * payload staging window at 0x45000000.  Never overlaps LK, the live FDT or
 * the initrd. */
#define UFS_DMA_PHYS 0x44000000ULL

#define SCRATCH_BYTES 8192

static struct lk_ufs_host host;
static struct lk_block disk;
static struct lk_ufs_device device;
static unsigned char scratch[SCRATCH_BYTES] __attribute__((aligned(8)));
static int state; /* 0 unprobed, 1 ready, negative: the open error */

static lk_u32 mmio_read(void *context, lk_u32 offset)
{
    (void)context;
    return *(volatile lk_u32 *)(lk_uptr)(UFS_BASE + offset);
}

static void mmio_write(void *context, lk_u32 offset, lk_u32 value)
{
    (void)context;
    __asm__ volatile("dmb oshst" ::: "memory");
    *(volatile lk_u32 *)(lk_uptr)(UFS_BASE + offset) = value;
    __asm__ volatile("dsb osh" ::: "memory");
}

static lk_u32 power_read(void *context, lk_u32 offset)
{
    return *(volatile lk_u32 *)((lk_uptr)context + offset);
}

static void power_write(void *context, lk_u32 offset, lk_u32 value)
{
    *(volatile lk_u32 *)((lk_uptr)context + offset) = value;
    __asm__ volatile("dsb sy" ::: "memory");
}

static lk_u64 now_us(void *context)
{
    (void)context;
    return lk_cpu_ticks_to_us(lk_cpu_ticks(), lk_cpu_counter_frequency());
}

static void dma_sync(void *context, lk_u32 offset, lk_u32 size, int cpu)
{
    (void)context; (void)offset; (void)size; (void)cpu;
    /* MMU and D-cache are off in LK: DMA already observes every store. */
    __asm__ volatile("dsb sy" ::: "memory");
}

/* Direct scatter/gather hooks. LK runs with the MMU off, so every virtual
 * address is already the DMA address, and the only ordering needed is a
 * device barrier around the transfer. Without these the block layer bounces
 * every 1 MiB through 0x44004000 and copies it out byte by byte from
 * Device-nGnRnE memory, which dominated the Android payload read. */
static lk_u64 direct_physical(void *context, const void *buffer)
{
    (void)context;
    return (lk_u64)(lk_uptr)buffer;
}

static void direct_sync(void *context, void *buffer, lk_u32 bytes, int cpu)
{
    (void)context; (void)buffer; (void)bytes; (void)cpu;
    __asm__ volatile("dsb sy" ::: "memory");
}

static int open_first_lun(void)
{
    /* A controller handed over by the bootloader can accept register access
     * while its device still needs a NOP before answering QUERY requests, so
     * wake it first and only then enumerate the enabled LUNs. */
    const unsigned char nop[6] = {0};
    int error = lk_ufs_scsi_read(&host, 0, nop, 6, 0, 0);
#ifdef LK_DEBUG
    lk_puts("YukinoXNU: android ufs nop=");
    lk_putdec((unsigned)(error < 0 ? -error : error));
    lk_puts("\n");
#endif
    struct lk_ufs_device_info info;
    error = lk_ufs_read_device_info(&host, &info);
    if (error) return error;
#ifdef LK_DEBUG
    lk_puts("YukinoXNU: android ufs luns=");
    lk_puthex(info.enabled_luns);
    lk_puts("\n");
#endif
    /* The first enabled LUN can be a raw boot area whose GPT carries no
     * Android partitions, so select the LUN that actually owns boot_b. */
    struct lk_gpt_partition partition;
    for (unsigned lun = 0; lun < 8; ++lun) {
        if (!(info.enabled_luns & (1U << lun))) continue;
        error = lk_ufs_device_open(&host, lun, &device, &disk);
        if (error) continue;
        if (!lk_gpt_find(&disk, "boot_b", scratch, sizeof(scratch), &partition))
            return 0;
    }
    return LK_BLOCK_NOT_FOUND;
}

static unsigned char link_probe[512] __attribute__((aligned(8)));

/* Read the boot image header back: the only proof the link still answers
 * after a power-mode change, and cheap enough to run before every big read. */
static int link_answers(void)
{
    static const char magic[8] = {'A', 'N', 'D', 'R', 'O', 'I', 'D', '!'};
    if (lk_block_read_bytes(&disk, 0, sizeof(link_probe), link_probe, scratch,
                            sizeof(scratch)))
        return 0;
    for (unsigned i = 0; i < 8; ++i)
        if (link_probe[i] != (unsigned char)magic[i]) return 0;
    return 1;
}

int lk_platform_android_storage_status(void)
{
    if (state) return state > 0 ? 0 : state;
    struct lk_dma_io io = {0};
    struct lk_dma_io ao = {0}, pdn = {0};
    struct lk_ufs_link_state link = {0};
    /* Assign the hooks in statements, not in an aggregate initializer: a
     * pooled initializer would need R_AARCH64_ABS64 against .text, which a
     * position-independent LK image cannot relocate. */
    io.context = 0;
    io.read32 = mmio_read;
    io.write32 = mmio_write;
    io.time_us = now_us;
    io.sync = dma_sync;
    io.memory = (unsigned char *)(lk_uptr)UFS_DMA_PHYS;
    io.physical = UFS_DMA_PHYS;
    io.bytes = LK_UFS_DMA_BYTES;
    /* Prefer the controller exactly as the stock loader left it. A pending
     * fatal interrupt (LK_BLOCK_IO) means the inherited state is unusable even
     * though the controller is still powered, so it takes the same cold
     * re-init as a powered-down or busy controller; a failed cold init gets
     * one recovery reset, matching the XNU storage path. */
#ifdef LK_DEBUG
    /* Raw controller state before any takeover attempt: a fully powered-off
     * block reads back 0xffffffff in cap/enable, which no reset can fix. */
    struct lk_ufs_snapshot snap;
    lk_ufs_snapshot(&io, &snap);
    lk_puts("YukinoXNU: android ufs cap=");
    lk_puthex(snap.cap);
    lk_puts(" hcs=");
    lk_puthex(snap.status);
    lk_puts(" hce=");
    lk_puthex(snap.enable);
    lk_puts(" is=");
    lk_puthex(snap.interrupts);
    lk_puts(" dbr=");
    lk_puthex(snap.doorbell);
    lk_puts("\n");
#endif
    int error = lk_ufs_open_inherited(&host, &io);
    if (error == LK_BLOCK_IO) {
        /* The bootloader can leave fatal bits latched in IS. They describe
         * errors in its own I/O, not a dead link, and are write-one-to-clear.
         * Clear them and retry the non-destructive inherited open before any
         * reset, since a reset also tears down a link that is still healthy. */
        lk_u32 is = mmio_read(0, 0x20);
        mmio_write(0, 0x20, is);
        error = lk_ufs_open_inherited(&host, &io);
#ifdef LK_DEBUG
        lk_puts("YukinoXNU: android ufs is=");
        lk_puthex(is);
        lk_puts(" clear_status=");
        lk_putdec((unsigned)(error < 0 ? -error : error));
        lk_puts("\n");
#endif
    }
    if (!error) error = open_first_lun();
#ifdef LK_DEBUG
    lk_puts("YukinoXNU: android ufs open_lun=");
    lk_putdec((unsigned)(error < 0 ? -error : error));
    lk_puts("\n");
#endif
    if (error) {
        /* The inherited takeover only validates registers, never that the link
         * still carries commands, so a failed first SCSI I/O has to rebuild
         * the link even though the open itself reported success. */
        ao.context = (void *)(lk_uptr)UFS_AO;
        ao.read32 = power_read;
        ao.write32 = power_write;
        pdn.context = (void *)(lk_uptr)UFS_PDN;
        pdn.read32 = power_read;
        pdn.write32 = power_write;
        /* The failed SCSI NOP leaves our own doorbell set, which only the
         * recovery mode may abort, so rebuild with RECOVER first. Only a
         * device RST_n lets the link retrain, and the LUN configuration is
         * re-established by the mandatory fDeviceInit handshake below. */
        error = mt6985_ufs_prepare(&io, &ao, &pdn, &link, LK_UFS_RECOVER);
#ifdef LK_DEBUG
        lk_puts("YukinoXNU: android ufs rebuild=");
        lk_putdec((unsigned)(error < 0 ? -error : error));
        lk_puts(" stage=");
        lk_putdec(link.stage);
        lk_puts(" startup=");
        lk_putdec(link.startup_count);
        lk_puts("\n");
#endif
        if (error == LK_BLOCK_IO) {
            /* The reset itself can latch fresh fatal bits; clear them and let
             * the open decide whether the link actually works. */
            mmio_write(0, 0x20, mmio_read(0, 0x20));
            error = 0;
        }
        if (!error) error = lk_ufs_open_inherited(&host, &io);
        if (!error) error = lk_ufs_device_init(&host);
#ifdef LK_DEBUG
        lk_puts("YukinoXNU: android ufs init=");
        lk_putdec((unsigned)(error < 0 ? -error : error));
        lk_puts("\n");
#endif
        if (!error) error = open_first_lun();
#ifdef LK_DEBUG
        lk_puts("YukinoXNU: android ufs relink_lun=");
        lk_putdec((unsigned)(error < 0 ? -error : error));
        lk_puts("\n");
#endif
        if (error) {
            error = mt6985_ufs_prepare(&io, &ao, &pdn, &link, LK_UFS_COLD);
            if (error == LK_BLOCK_IO) {
                mmio_write(0, 0x20, mmio_read(0, 0x20));
                error = 0;
            }
            if (!error) error = lk_ufs_open_inherited(&host, &io);
            if (!error) error = lk_ufs_device_init(&host);
            if (!error) error = open_first_lun();
        }
    }
    state = error ? error : 1;
    if (!error) {
        /* Page-aligned callers now DMA straight into their own buffers. LK
         * runs with the MMU and caches off, so no shared cache line exists and
         * the PRDT only needs 4-byte addresses: line 1 lets every destination
         * (the vendor ramdisk starts a few bytes past a 1 MiB boundary) use
         * scatter/gather instead of the bytewise bounce copy. */
        host.direct.context = 0;
        host.direct.physical = direct_physical;
        host.direct.sync = direct_sync;
        host.direct.page_size = 4096;
        host.direct.cache_line = 1;
#ifdef LK_DEBUG
        lk_puts("YukinoXNU: android ufs direct=dma page=4096 line=1\n");
#endif
        /* A host-only reset re-trains the link at its power-on gear, and the
         * bootloader's FastAuto setting is gone with it. Re-negotiate the
         * advertised HS gear (the stock loader always does) so the 21 MiB
         * payload and the 44.6 MiB initrd stop reading at PWM speed. */
        struct lk_ufs_power_state power;
        int power_status = mt6985_ufs_power(&io, &power, 5);
#ifdef LK_DEBUG
        lk_puts("YukinoXNU: android ufs power=");
        lk_putdec((unsigned)(power_status < 0 ? -power_status : power_status));
        lk_puts(" gear=");
        lk_putdec(power_status ? 0 : power.rx_gear);
        lk_puts(" lanes=");
        lk_putdec(power_status ? 0 : power.rx_lanes);
        lk_puts(" mode=");
        lk_puthex(power_status ? 0 : power.mode);
        lk_puts(" stage=");
        lk_putdec(power.stage);
        lk_puts("\n");
#endif
        if (power_status && !link_answers()) {
            /* A rejected negotiation can leave the link mid-transition. Prove
             * it, and rebuild the link once instead of reading garbage. */
            error = mt6985_ufs_prepare(&io, &ao, &pdn, &link, LK_UFS_RECOVER);
            if (error == LK_BLOCK_IO) {
                mmio_write(0, 0x20, mmio_read(0, 0x20));
                error = 0;
            }
            if (!error) error = lk_ufs_open_inherited(&host, &io);
            if (!error) error = lk_ufs_device_init(&host);
            if (!error) error = open_first_lun();
            if (!error && !link_answers()) error = LK_BLOCK_IO;
            state = error ? error : 1;
        }
    }
#ifdef LK_DEBUG
    lk_puts("YukinoXNU: android flash store status=");
    lk_putdec((unsigned)(error ? -error : 0));
    lk_puts(" stage=");
    lk_putdec(link.stage);
    lk_puts(" restarted=");
    lk_putdec(link.restarted);
    lk_puts(" startup=");
    lk_putdec(link.startup_count);
    lk_puts(" probe=");
    lk_puthex(link.probe_after);
    lk_puts("\n");
#endif
    return error;
}

int lk_platform_android_storage_partition(const char *name, lk_u64 *offset,
                                          lk_u64 *bytes)
{
    if (!name || !offset || !bytes) return LK_BLOCK_INVALID;
    int error = lk_platform_android_storage_status();
    if (error) return error;
    struct lk_gpt_partition partition;
    error = lk_gpt_find(&disk, name, scratch, sizeof(scratch), &partition);
    if (error) return error;
    if (!partition.count || partition.count > ~(lk_u64)0 / disk.size)
        return LK_BLOCK_INVALID;
    *offset = partition.first * disk.size;
    *bytes = partition.count * disk.size;
    return 0;
}

/* Chunked reads: the stock initrd is 44.6 MiB and the Android payload is
 * 15.7 MiB, so one oversized request would hide where a stall happens.
 * Every chunk is at most 1 MiB and a multi-chunk read names the offset it
 * is about to fetch, which turns a hang into an exact address on screen. */
#define ANDROID_STORAGE_CHUNK 0x100000U

int lk_platform_android_storage_read(const char *name, lk_u64 offset,
                                     lk_u32 bytes, void *out)
{
    if (!out || !bytes) return LK_BLOCK_INVALID;
    lk_u64 base, total;
    int error = lk_platform_android_storage_partition(name, &base, &total);
    if (error) return error;
    if (offset > total || bytes > total - offset) return LK_BLOCK_INVALID;
    unsigned char *p = out;
    lk_u64 at = offset;
    lk_u32 left = bytes;
#ifdef LK_DEBUG
    int trace = bytes > ANDROID_STORAGE_CHUNK;
#endif
    lk_u64 frequency = lk_cpu_counter_frequency();
    lk_u64 slowest_us = 0;
#ifdef LK_DEBUG
    lk_u64 read_start = lk_cpu_ticks();
    lk_u32 max_retries = 0, last_status = 0;
#endif
    while (left) {
        lk_u32 n = left > ANDROID_STORAGE_CHUNK ? ANDROID_STORAGE_CHUNK : left;
        lk_u64 chunk_start = lk_cpu_ticks();
        error = lk_block_read_bytes(&disk, base + at, n, p, scratch,
                                    sizeof(scratch));
        lk_u64 chunk_us = lk_cpu_ticks_to_us(lk_cpu_ticks() - chunk_start,
                                             frequency);
        if (chunk_us > slowest_us) slowest_us = chunk_us;
#ifdef LK_DEBUG
        if (host.retries > max_retries) max_retries = host.retries;
        last_status = host.scsi_status;
#endif
        if (error) {
#ifdef LK_DEBUG
            if (trace) {
                lk_puts("YukinoXNU: android rd err=");
                lk_putdec((lk_u64)(error < 0 ? -error : error));
                lk_puts(" off=");
                lk_puthex(at);
                lk_puts("\n");
            }
#endif
            return error;
        }
        p += n;
        at += n;
        left -= n;
    }
#ifdef LK_DEBUG
    if (trace) {
        lk_u64 us = lk_cpu_ticks_to_us(lk_cpu_ticks() - read_start, frequency);
        lk_puts("YukinoXNU: android rd ");
        lk_puts(name);
        lk_puts(" total=");
        lk_putdec(us / 1000U);
        lk_puts("ms bytes=");
        lk_putdec(bytes);
        lk_puts(" kb_per_s=");
        lk_putdec(us ? ((lk_u64)bytes * 1000000ULL / us / 1024ULL) : 0);
        lk_puts(" slow_ms=");
        lk_putdec(slowest_us / 1000U);
        lk_puts(" retries=");
        lk_putdec(max_retries);
        lk_puts(" st=");
        lk_puthex(last_status);
        lk_puts("\n");
    }
#endif
    return 0;
}
