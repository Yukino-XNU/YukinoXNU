/* MT6985 vendor queue mode; all standard UFS/SCSI/GPT code is generic. */
#include <platform/ufs.h>
int mt6985_ufs_legacy_mode(const struct lk_dma_io *io, lk_u32 *mode)
{
    if (!io || !io->read32 || !mode) return LK_BLOCK_INVALID;
    /* MiCode corot-t-oss cb2ab59a, ufs-mediatek.h: REG_UFS_MCQCFG,
     * MCQCFG_TYPE bit0. Inspect only; do not disable/overwrite live queues. */
    *mode=io->read32(io->context,0x28);
    return *mode==0xffffffffU || (*mode&1) ? LK_BLOCK_UNSUPPORTED:0;
}
