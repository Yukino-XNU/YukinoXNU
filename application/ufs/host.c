/* Inherited UFSHCI single-doorbell queue. No reset/PHY/power assumptions. */
#include <lk/ufs.h>
#include <lk/endian.h>
#include <lk/memory.h>

#define UCD 0x1000U
#define RESPONSE (UCD+512U)
#define PRDT (UCD+1024U)
#define DATA 0x4000U
#define MAX_IO 0x100000U
#define FATAL_IS 0x70884U
static lk_u32 rd(struct lk_ufs_host *h,lk_u32 r){return h->io.read32(h->io.context,r);}
static void wr(struct lk_ufs_host *h,lk_u32 r,lk_u32 v){h->io.write32(h->io.context,r,v);}
static void le32(unsigned char *p,lk_u32 v){for(unsigned i=0;i<4;++i)p[i]=(unsigned char)(v>>(i*8));}
static void sync(struct lk_ufs_host *h,lk_u32 off,lk_u32 n,int cpu){h->io.sync(h->io.context,off,n,cpu);}
int lk_ufs_snapshot(const struct lk_dma_io *io,struct lk_ufs_snapshot *s)
{
    if(!s)return LK_BLOCK_INVALID;
    memset(s,0,sizeof(*s));
    if(!io || !io->read32)return LK_BLOCK_INVALID;
    *s=(struct lk_ufs_snapshot){io->read32(io->context,0),io->read32(io->context,8),
        io->read32(io->context,0x34),io->read32(io->context,0x30),
        io->read32(io->context,0x58),io->read32(io->context,0x78),
        io->read32(io->context,0x60),io->read32(io->context,0x20),
        io->read32(io->context,0x18),io->read32(io->context,0x50),io->read32(io->context,0x54),
        {io->read32(io->context,0x38),io->read32(io->context,0x3c),io->read32(io->context,0x40),
         io->read32(io->context,0x44),io->read32(io->context,0x48)}};
    return 0;
}
int lk_ufs_open_inherited(struct lk_ufs_host *h,const struct lk_dma_io *io)
{
    if(!h)return LK_BLOCK_INVALID;
    memset(h,0,sizeof(*h));h->stage=1;
    if(!io || !io->memory || !io->read32 || !io->write32 || !io->sync || !io->time_us ||
       io->bytes<LK_UFS_DMA_BYTES || (io->physical & 4095) ||
       io->physical>~(lk_u64)0-io->bytes)return LK_BLOCK_INVALID;
    h->io=*io;h->timeout_us=5000000;
    lk_ufs_snapshot(io,&h->snapshot);h->stage=2;
    if(h->snapshot.cap==0xffffffffU || h->snapshot.enable==0xffffffffU ||
       !(h->snapshot.enable&1) || (h->snapshot.status&3)!=3 || (h->snapshot.status&0x30))
        return LK_BLOCK_UNSUPPORTED;
    if(h->snapshot.doorbell || h->snapshot.task_doorbell)return LK_BLOCK_BUSY;
    if(!(h->snapshot.cap & (1U<<24)) && io->physical+io->bytes-1>0xffffffffULL)
        return LK_BLOCK_UNSUPPORTED;
    if(h->snapshot.interrupts&FATAL_IS)return LK_BLOCK_IO;
    h->stage=3;
    wr(h,0x24,0); /* IRQ-free, single owner after both queues were checked idle. */
    wr(h,0x60,0);
    lk_u64 start=io->time_us(io->context);
    while(rd(h,0x60)&1)if(io->time_us(io->context)-start>=h->timeout_us)return LK_BLOCK_TIMEOUT;
    if(rd(h,0x58) || rd(h,0x78))return LK_BLOCK_BUSY;
    memset(io->memory,0,LK_UFS_DMA_BYTES);
    sync(h,0,LK_UFS_DMA_BYTES,0);
    wr(h,0x50,(lk_u32)io->physical);wr(h,0x54,io->physical>>32);
    wr(h,0x60,1);h->stage=4;
    if(rd(h,0x50)!=(lk_u32)io->physical || rd(h,0x54)!=io->physical>>32 || !(rd(h,0x60)&1))
        return LK_BLOCK_IO;
    h->ready=1;return 0;
}
static int allowed(const unsigned char *c,unsigned n,lk_u32 size)
{
    if(!c || !n)return 0;
    switch(c[0]){
    case 0x00: return n==6 && !size;
    case 0x03: case 0x12: return n==6 && size==c[4] && c[1]==0;
    case 0x25: return n==10 && size==8;
    case 0x9e: return n==16 && c[1]==0x10 && size==32;
    case 0x28: return n==10 && size && c[1]==0;
    case 0x88: return n==16 && size && c[1]==0;
    default: return 0;
    }
}
static int transfer(struct lk_ufs_host *h,unsigned char lun,const unsigned char *cdb,unsigned cdb_len,
                     void *out,lk_u32 count,int management)
{
    if(!h || !h->ready || lun>7 || count>MAX_IO || (count && !out))return LK_BLOCK_INVALID;
    if(!management && !allowed(cdb,cdb_len,count))return LK_BLOCK_READ_ONLY;
    h->ocs=15;h->scsi_status=0;h->sense_key=0;h->asc=0;h->ascq=0;h->response=0;
    unsigned char *mem=h->io.memory,*req=mem+UCD,*rsp=mem+RESPONSE;
    if(rd(h,0x58) || rd(h,0x78)){h->ready=0;return LK_BLOCK_BUSY;}
    memset(mem,0,32);memset(req,0,1024+4*16);
    req[0]=management==1 ? 0:management ? 0x16:1;req[1]=count ? 0x40:0;req[2]=lun;req[3]=0; /* task tag equals the owned transfer slot (slot 0). */
    for(unsigned i=0;i<4;++i)req[12+i]=(unsigned char)(count>>(24-i*8));
    if(cdb_len)memcpy(req+16,cdb,cdb_len);
    if(management>=2){
        /* Only fDeviceInit SET/READ_FLAG, never an arbitrary query API. */
        req[5]=management==2 ? 0x81:1;
        req[12]=management==2 ? 6:5;req[13]=1;
    }
    le32(mem,(1U<<28)|(1U<<24)|(count ? 2U<<25:0));le32(mem+8,0xf);
    le32(mem+16,(lk_u32)(h->io.physical+UCD));le32(mem+20,(h->io.physical+UCD)>>32);
    le32(mem+24,(512U/4U)<<16 | (512U/4U));
    lk_u32 entries=(count+0x3ffffU)/0x40000U;
    le32(mem+28,(1024U/4U)<<16 | entries);
    for(lk_u32 i=0;i<entries;++i){
        lk_u64 address=h->io.physical+DATA+i*0x40000U;
        unsigned char *entry=mem+PRDT+i*16;
        lk_u32 len=count-i*0x40000U;if(len>0x40000U)len=0x40000U;
        le32(entry,(lk_u32)address);le32(entry+4,address>>32);le32(entry+12,len-1);
    }
    sync(h,0,32,0);
    sync(h,UCD,1024+entries*16,0);
    if(count)sync(h,DATA,count,0);
    h->stage=5;wr(h,0x58,1);
    lk_u64 start=h->io.time_us(h->io.context);
    while(rd(h,0x58)&1){
        if(h->io.time_us(h->io.context)-start>=h->timeout_us){h->ready=0;return LK_BLOCK_TIMEOUT;}
        if(rd(h,0x20)&FATAL_IS){h->ready=0;return LK_BLOCK_IO;}
    }
    sync(h,0,32,1);sync(h,RESPONSE,512,1);
    if(count)sync(h,DATA,count,1);
    h->stage=6;
    h->ocs=lk_read_le32(mem+8)&0xff;h->scsi_status=rsp[7];h->response=lk_read_le32(rsp);
    h->sense_key=0;h->asc=0;h->ascq=0;
    lk_u32 interrupts=rd(h,0x20);
    if(interrupts&1)wr(h,0x20,1);
    if(h->ocs || (interrupts&FATAL_IS) || rsp[0]!=(management==1 ? 0x20:management ? 0x36:0x21) || rsp[2]!=lun || rsp[3]!=req[3] || rsp[6]){
        h->ready=0;return LK_BLOCK_IO;
    }
    if(management>=2){
        if(rsp[12]!=req[12] || rsp[13]!=1 || rsp[14] || rsp[15]){
            h->ready=0;return LK_BLOCK_IO;
        }
        h->response=lk_read_be32(rsp+20);
        h->stage=7;return 0;
    }
    if(h->scsi_status){
        unsigned length=(unsigned)rsp[32]<<8 | rsp[33];
        if(length>=14 && length<=18){h->sense_key=rsp[36]&15;h->asc=rsp[46];h->ascq=rsp[47];}
        return LK_BLOCK_IO;
    }
    /* A successful short read is not a full block read. */
    if((rsp[1]&0x60) || lk_read_be32(rsp+12))return LK_BLOCK_IO;
    if(count)memcpy(out,mem+DATA,count);
    h->stage=7;return 0;
}

int lk_ufs_scsi_read(struct lk_ufs_host *h,unsigned char lun,const unsigned char *cdb,unsigned cdb_len,
                     void *out,lk_u32 count)
{
    return transfer(h,lun,cdb,cdb_len,out,count,0);
}
int lk_ufs_nop(struct lk_ufs_host *h)
{
    return transfer(h,0,0,0,0,0,1);
}

int lk_ufs_device_init(struct lk_ufs_host *h)
{
    int error=transfer(h,0,0,0,0,0,2);if(error)return error;
    lk_u64 start=h->io.time_us(h->io.context);
    do {
        error=transfer(h,0,0,0,0,0,3);
        if(error || !h->response)return error;
        lk_u64 pause=h->io.time_us(h->io.context);
        while(h->io.time_us(h->io.context)-pause<500){}
    }while(h->io.time_us(h->io.context)-start<5000000U);
    return LK_BLOCK_TIMEOUT;
}
