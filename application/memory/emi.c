#include <lk/hardware.h>

/* Shared EMI v2 register interpretation, independently implemented from the
 * field definitions in MiCode corot's drivers/memory/mediatek/emi-cen.c
 * (mt6877_compat, a2d_s6s_v2). Per-channel CONA is at offset zero.
 * Explicit rank size is ((extension << 4) | nibble) * 256 MiB.
 */
static int rank_bytes(lk_u32 cona, lk_u32 rank, lk_u64 *bytes)
{
    lk_u32 size = ((cona >> (16 + rank * 4)) & 15) | (((cona >> (8 + rank)) & 1) << 4);
    if (size) { *bytes = (lk_u64)size << 28; return 0; }
    lk_u32 row = 13 + ((cona >> (12 + rank * 2)) & 3) + (((cona >> (2 + rank)) & 1) * 4);
    lk_u32 col = 9 + ((cona >> (4 + rank * 2)) & 3);
    lk_u32 bank = (cona & (1U << (10 + rank))) ? 4 : (cona & (1U << 24)) ? 2 : 3;
    lk_u32 exponent = row + col + bank + 1 + ((cona >> 1) & 1);
    if (exponent >= 40) return -1;
    *bytes = 1ULL << exponent;
    return 0;
}

int lk_emi_v2_capacity(const struct lk_hardware_layout *layout,
                       const struct lk_hardware_io *io, struct lk_dram_info *dram)
{
    if (!dram) return -1;
    *dram = (struct lk_dram_info){0};
    if (!layout || !io || !io->read32 || layout->dram_kind != LK_HW_DRAM_MTK_EMI_V2 ||
        !layout->emi_central || (layout->emi_central & 3)) return -1;
    lk_u32 central, channels[4];
    if (io->read32(layout->emi_central, &central, io->context) || !central || central == ~(lk_u32)0) return -1;
    lk_u32 encoding = (central >> 8) & 3;
    if (encoding == 3) return -1;
    lk_u32 count = 1U << encoding;
    struct lk_dram_info result = {.channels = count};
    for (lk_u32 channel = 0; channel < count; ++channel) {
        lk_u64 address = layout->emi_channels[channel];
        if (!address || (address & 3) || address == layout->emi_central) return -1;
        for (lk_u32 j = 0; j < channel; ++j) if (layout->emi_channels[j] == address) return -1;
        if (io->read32(address, &channels[channel], io->context) ||
            !channels[channel] || channels[channel] == ~(lk_u32)0) return -1;
        lk_u32 ranks = 1 + (channels[channel] & 1);
        if (ranks > result.ranks) result.ranks = ranks;
        for (lk_u32 rank = 0; rank < ranks; ++rank) {
            lk_u64 bytes;
            if (rank_bytes(channels[channel], rank, &bytes) || bytes > ~(lk_u64)0 - result.bytes) return -1;
            result.bytes += bytes;
        }
    }
    /* Capacity configuration must not change during sampling. No writes or
     * requests to DRAMC mode registers are needed for this inventory.
     */
    lk_u32 again;
    if (io->read32(layout->emi_central, &again, io->context) || central != again) return -1;
    for (lk_u32 channel = 0; channel < count; ++channel)
        if (io->read32(layout->emi_channels[channel], &again, io->context) || channels[channel] != again) return -1;
    *dram = result;
    return 0;
}
