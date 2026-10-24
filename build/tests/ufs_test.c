/* Emulate the wire protocol and inherited ownership, never touch MMIO hardware. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lk/ufs.h>
#include <lk/endian.h>
#include <lk/xnu_storage.h>

struct model {
    unsigned char *dma,*device_dma;
    lk_u64 physical,ticks;
    lk_u32 regs[64];
    unsigned writes,commands,unit_attention;
    int hang,bad_tag,short_read,ocs,missing_sync,missing_acquire,unpublished;
};
static void le32(unsigned char *p,lk_u32 n){for(unsigned i=0;i<4;++i)p[i]=n>>(i*8);}
static void be32(unsigned char *p,lk_u32 n){for(unsigned i=0;i<4;++i)p[i]=n>>(24-i*8);}
static unsigned char *pointer(struct model *m,lk_u64 address,unsigned bytes)
{
    assert(address>=m->physical && address-m->physical<=LK_UFS_DMA_BYTES &&
           bytes<=LK_UFS_DMA_BYTES-(address-m->physical));
    return m->device_dma+(address-m->physical);
}
static lk_u32 rd(void *context,lk_u32 reg)
{
    struct model *m=context; assert(!(reg&3) && reg<sizeof(m->regs));return m->regs[reg/4];
}
static void wr(void *context,lk_u32 reg,lk_u32 n)
{
    struct model *m=context;assert(!(reg&3) && reg<sizeof(m->regs));++m->writes;
    if(reg==0x20){m->regs[reg/4]&=~n;return;}
    m->regs[reg/4]=n;
    if(reg!=0x58)return;
    assert(n==1 && m->regs[0x60/4]==1 && !m->regs[0x24/4]);++m->commands;
    if(m->hang)return;
    lk_u64 list=(lk_u64)m->regs[0x54/4]<<32|m->regs[0x50/4];
    unsigned char *tr=pointer(m,list,32);
    if (!(lk_read_le32(tr)&(1U<<28))) {
        /* CPU cache contains a request, but RAM/device still sees zeros. */
        ++m->unpublished;m->regs[0x58/4]=0;m->regs[0x20/4]|=1;return;
    }
    assert(lk_read_le32(tr+8)==15);
    unsigned char *cmd=pointer(m,lk_read_le64(tr+16),512);
    lk_u32 expected=lk_read_be32(cmd+12),dw=lk_read_le32(tr);
    assert(dw==((1U<<28)|(1U<<24)|(expected ? 2U<<25:0)));
    assert(cmd[0]==1 && cmd[1]==(expected ? 0x40:0) && cmd[3]==0);
    unsigned char *rsp=cmd+((lk_read_le32(tr+24)>>16)*4);
    assert((lk_read_le32(tr+24)&0xffff)*4==512);
    rsp[0]=0x21;rsp[2]=cmd[2];rsp[3]=m->bad_tag ? 1:cmd[3];
    le32(tr+8,m->ocs);
    if(cmd[2]!=2 || m->unit_attention){
        rsp[7]=2;rsp[11]=20;rsp[33]=18;rsp[34]=0x70;
        rsp[36]=m->unit_attention ? 6:5;
        if(m->unit_attention)--m->unit_attention;
    }else if(expected){
        unsigned entries=lk_read_le32(tr+28)&0xffff;
        unsigned char *prdt=cmd+(lk_read_le32(tr+28)>>16)*4;
        assert(entries && entries<=4);
        unsigned total=0;
        for(unsigned i=0;i<entries;++i){
            unsigned char *e=prdt+i*16;unsigned count=lk_read_le32(e+12)+1;
            assert(count && count<=0x40000);
            unsigned char *data=pointer(m,lk_read_le64(e),count);
            assert(cmd[16]==0x9e || cmd[16]==0x88);
            if(cmd[16]==0x9e){
                assert(cmd[17]==0x10 && expected==32 && cmd[29]==32);
                /* >4 GiB LUN, physical sector 4096. */
                memset(data,0,count);be32(data+4,0x1fffff);be32(data+8,4096);
            }else{
                lk_u64 lba=(lk_u64)lk_read_be32(cmd+18)<<32|lk_read_be32(cmd+22);
                assert(expected==lk_read_be32(cmd+26)*4096);
                for(unsigned j=0;j<count;++j)data[j]=(unsigned char)(lba+total+j);
            }
            total+=count;
        }
        assert(total==expected);
    }else assert(cmd[16]==0);
    if(m->short_read)rsp[1]|=0x20;
    m->regs[0x58/4]=0;m->regs[0x20/4]|=1;
}
static lk_u64 tick(void *context){struct model *m=context;return m->ticks+=1000;}
static void sync_dma(void *context,lk_u32 off,lk_u32 n,int cpu)
{
    struct model *m=context;
    assert(off<=LK_UFS_DMA_BYTES && n<=LK_UFS_DMA_BYTES-off && m->dma);
    if(m->missing_sync || (cpu && m->missing_acquire) || !n)return;
    /* Separate CPU-cache and device/RAM views, at actual cache-line granularity. */
    unsigned first=off&~63U,last=(off+n+63)&~63U;assert(last<=LK_UFS_DMA_BYTES);
    if(cpu)memcpy(m->dma+first,m->device_dma+first,last-first);
    else memcpy(m->device_dma+first,m->dma+first,last-first);
}
static struct lk_dma_io fixture(struct model *m)
{
    unsigned char *dma=m->dma,*device_dma=m->device_dma;memset(m,0,sizeof(*m));
    m->dma=dma;m->device_dma=device_dma;memset(device_dma,0,LK_UFS_DMA_BYTES);m->physical=0x140000000ULL;
    m->regs[0]=1U<<24;m->regs[8/4]=0x400;m->regs[0x34/4]=1;m->regs[0x30/4]=3;m->regs[0x60/4]=1;
    return (struct lk_dma_io){m,rd,wr,tick,sync_dma,dma,m->physical,LK_UFS_DMA_BYTES};
}
int main(void)
{
    struct model m={.dma=aligned_alloc(4096,LK_UFS_DMA_BYTES),
        .device_dma=aligned_alloc(4096,LK_UFS_DMA_BYTES)};assert(m.dma && m.device_dma);
    struct lk_dma_io io=fixture(&m);struct lk_ufs_host host;struct lk_ufs_device device;struct lk_block disk;
    struct lk_ufs_snapshot snapshot;assert(!lk_ufs_snapshot(&io,&snapshot) && !m.writes);
    assert(!lk_ufs_open_inherited(&host,&io));
    m.unit_attention=1;assert(!lk_ufs_device_open(&host,2,&device,&disk));
    assert(disk.size==4096 && disk.count==0x200000 && !disk.write && !disk.flush && m.commands==3);
    unsigned char *data=malloc(0x101000);assert(data);
    assert(!disk.read(disk.context,0x123,257,data));
    for(unsigned i=0;i<0x100000;++i)assert(data[i]==(unsigned char)(0x123+i));
    for(unsigned i=0;i<4096;++i)assert(data[0x100000+i]==(unsigned char)(0x223+i));
    assert(disk.read(disk.context,disk.count,1,data)==LK_BLOCK_INVALID);
    unsigned before=m.commands;unsigned char forbidden[16]={0x8a};
    assert(lk_ufs_scsi_read(&host,2,forbidden,16,data,4096)==LK_BLOCK_READ_ONLY && before==m.commands);
    /* A nonexistent LUN is a SCSI failure, not a fatal host error. */
    assert(lk_ufs_device_open(&host,1,&device,&disk)==LK_BLOCK_IO && host.ready && host.sense_key==5);
    m.bad_tag=1;unsigned char tur[6]={0};assert(lk_ufs_scsi_read(&host,2,tur,6,NULL,0)==LK_BLOCK_IO && !host.ready);
    io=fixture(&m);m.regs[0x58/4]=1;assert(lk_ufs_open_inherited(&host,&io)==LK_BLOCK_BUSY && !m.writes);
    io=fixture(&m);m.regs[0x78/4]=1;assert(lk_ufs_open_inherited(&host,&io)==LK_BLOCK_BUSY && !m.writes);
    io=fixture(&m);m.regs[0]=0;assert(lk_ufs_open_inherited(&host,&io)==LK_BLOCK_UNSUPPORTED && !m.writes);
    io=fixture(&m);m.regs[0x20/4]=0x800;assert(lk_ufs_open_inherited(&host,&io)==LK_BLOCK_IO && !m.writes);
    io=fixture(&m);assert(!lk_ufs_open_inherited(&host,&io));m.hang=1;host.timeout_us=2000;
    assert(lk_ufs_scsi_read(&host,2,tur,6,NULL,0)==LK_BLOCK_TIMEOUT && !host.ready);
    before=m.commands;assert(lk_ufs_scsi_read(&host,2,tur,6,NULL,0) && before==m.commands && m.regs[0x58/4]==1);
    io=fixture(&m);assert(!lk_ufs_open_inherited(&host,&io));m.ocs=1;
    assert(lk_ufs_scsi_read(&host,2,tur,6,NULL,0)==LK_BLOCK_IO && !host.ready);
    io=fixture(&m);assert(!lk_ufs_open_inherited(&host,&io));m.short_read=1;
    memset(data,0xa5,4096);unsigned char read[16]={0x88};read[13]=1;
    assert(lk_ufs_scsi_read(&host,2,read,16,data,4096)==LK_BLOCK_IO && data[0]==0xa5);
    io=fixture(&m);m.missing_sync=1;assert(!lk_ufs_open_inherited(&host,&io));
    assert(lk_ufs_scsi_read(&host,2,tur,6,NULL,0)==LK_BLOCK_IO && !host.ready &&
           host.ocs==15 && host.stage==6 && !host.response && m.unpublished==1);
    io=fixture(&m);m.missing_acquire=1;assert(!lk_ufs_open_inherited(&host,&io));
    assert(lk_ufs_scsi_read(&host,2,tur,6,NULL,0)==LK_BLOCK_IO && !host.ready &&
           host.ocs==15 && !host.response && !m.unpublished);
    lk_u32 mode;io=fixture(&m);
    assert(!lk_xnu_platform_ufs("mediatek,mt6985-ufshci",0x112b0000,0x2300,&io,&mode));
    m.regs[0x28/4]=1;
    assert(lk_xnu_platform_ufs("mediatek,mt6985-ufshci",0x112b0000,0x2300,&io,&mode)==LK_BLOCK_UNSUPPORTED && !m.writes);
    assert(lk_xnu_platform_ufs_resource("qcom,ufs",0x112b0000,0x2300)==LK_BLOCK_UNSUPPORTED);
    free(data);free(m.dma);free(m.device_dma);
    puts("UFS noncoherent DMA visibility, inherited ownership, 64-bit DMA, UPIU/PRDT, capacity, LUNs, read-only and timeout tests passed");
}
