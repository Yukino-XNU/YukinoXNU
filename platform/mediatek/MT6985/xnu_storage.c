#include <lk/xnu_storage.h>
#include <platform/ufs.h>

int lk_xnu_platform_ufs_resource(const char *compatible, lk_u64 address, lk_u64 size)
{
    const char expected[]="mediatek,mt6985-ufshci";
    if (!compatible || address!=0x112b0000 || size!=0x2300) return LK_BLOCK_UNSUPPORTED;
    for (unsigned i=0;i<sizeof(expected);++i)
        if (compatible[i]!=expected[i]) return LK_BLOCK_UNSUPPORTED;
    return 0;
}
int lk_xnu_platform_ufs(const char *compatible, lk_u64 address, lk_u64 size,
                        const struct lk_dma_io *io, lk_u32 *mode)
{
    int error=lk_xnu_platform_ufs_resource(compatible,address,size);
    return error ? error:mt6985_ufs_legacy_mode(io,mode);
}
