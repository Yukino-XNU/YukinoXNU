#pragma once
#include <lk/block.h>
#define LK_UFS_DMA_BYTES (0x4000U+0x100000U)
struct lk_ufs_snapshot {
    lk_u32 cap, version, enable, status, doorbell, task_doorbell, running, interrupts;
    lk_u32 ahit, list_low, list_high, uic[5];
};
struct lk_ufs_host {
    struct lk_dma_io io;
    struct lk_ufs_snapshot snapshot;
    lk_u32 timeout_us, stage, ocs, scsi_status, response;
    unsigned char tag, sense_key, asc, ascq;
    int ready;
};
struct lk_ufs_device { struct lk_ufs_host *host; lk_u64 blocks; lk_u32 block_size; unsigned char lun; };
/* Inspect inherited state without writing registers or issuing any UPIUs. */
int lk_ufs_snapshot(const struct lk_dma_io *, struct lk_ufs_snapshot *);
/* Caller must first validate its SoC's queue mode / DMA addressing policy. */
int lk_ufs_open_inherited(struct lk_ufs_host *, const struct lk_dma_io *);
/* Only TUR, INQUIRY, REQUEST SENSE, READ CAPACITY(10/16), READ(10/16).
 * No data-out, write, UNMAP, FORMAT, RPMB or vendor commands are implemented. */
int lk_ufs_scsi_read(struct lk_ufs_host *, unsigned char, const unsigned char *, unsigned,
                     void *, lk_u32);
int lk_ufs_device_open(struct lk_ufs_host *, unsigned char, struct lk_ufs_device *, struct lk_block *);
