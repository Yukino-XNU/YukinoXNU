#include <lk/ufs.h>
#include <lk/endian.h>
#include <lk/memory.h>

static int read_blocks(void *context,lk_u64 lba,lk_u32 count,void *out)
{
    struct lk_ufs_device *d=context;
    if(!out || !count || lba>d->blocks || count>d->blocks-lba)return LK_BLOCK_INVALID;
    unsigned char *p=out;
    while(count){
        lk_u32 n=count>0x100000U/d->block_size ? 0x100000U/d->block_size:count;
        unsigned char cdb[16]={0x88};
        for(unsigned i=0;i<8;++i)cdb[2+i]=(unsigned char)(lba>>(56-i*8));
        for(unsigned i=0;i<4;++i)cdb[10+i]=(unsigned char)(n>>(24-i*8));
        int error=lk_ufs_scsi_read(d->host,d->lun,cdb,16,p,n*d->block_size);
        if(error)return error;
        lba+=n;count-=n;p+=n*d->block_size;
    }
    return 0;
}
int lk_ufs_device_open(struct lk_ufs_host *host,unsigned char lun,struct lk_ufs_device *dev,struct lk_block *disk)
{
    if(!host || !dev || !disk || lun>7)return LK_BLOCK_INVALID;
    memset(dev,0,sizeof(*dev));memset(disk,0,sizeof(*disk));
    const unsigned char ready[6]={0};
    int error=LK_BLOCK_IO;
    for(unsigned retry=0;retry<3;++retry){
        error=lk_ufs_scsi_read(host,lun,ready,6,0,0);
        if(!error)break;
        if(!host->ready || host->sense_key!=6)return error; /* only retry unit attention */
    }
    if(error)return error;
    unsigned char capacity[32],cdb[16]={0x9e,0x10};cdb[13]=32;
    error=lk_ufs_scsi_read(host,lun,cdb,16,capacity,32);
    if(error)return error;
    lk_u64 last=(lk_u64)lk_read_be32(capacity)<<32 | lk_read_be32(capacity+4);
    lk_u32 size=lk_read_be32(capacity+8);
    if(last==~(lk_u64)0 || size<512 || size>4096 || (size&(size-1)) || last+1>~(lk_u64)0/size)
        return LK_BLOCK_UNSUPPORTED;
    *dev=(struct lk_ufs_device){host,last+1,size,lun};
    *disk=(struct lk_block){dev,last+1,size,read_blocks,0,0};
    return 0;
}
