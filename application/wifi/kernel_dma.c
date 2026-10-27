/* Native XNU pinned DMA/cache adapter for the portable MT6639 firmware queues. */
#include <lk/wifi_dma.h>
#include <lk/xnu_wifi.h>
#include <mach/mach_types.h>
#include <vm/pmap.h>
#include <vm/vm_kern.h>
#include <libkern/libkern.h>
extern ppnum_t pmap_find_phys(pmap_t,addr64_t);
struct native {
    struct lk_wifi_dma dma;
    struct lk_wifi_download dl;
    struct lk_wifi_probe *probe;
    const struct lk_wifi_register_io *regs;
    int (*master)(void *,int);void *master_context;
    vm_offset_t memory;unsigned last_stage;
};
static void cache(void *ctx,unsigned off,unsigned bytes,int cpu)
{
    struct native *n=ctx;
    if(off>LK_WIFI_DMA_BYTES || bytes>LK_WIFI_DMA_BYTES-off)panic("WiFi DMA range outside owned allocation");
    lk_u64 ctr=__builtin_arm_rsr64("CTR_EL0");lk_uptr line=4ULL<<((ctr>>16)&15);
    lk_uptr begin=(n->memory+off)&~(line-1),end=n->memory+off+bytes;
    for(lk_uptr at=begin;bytes && at<end;at+=line){
        if(cpu)__asm__ volatile("dc ivac,%0"::"r"(at):"memory");
        else __asm__ volatile("dc cvac,%0"::"r"(at):"memory");
    }
    __asm__ volatile("dsb sy":::"memory");
}
static int bus_master(void *ctx,int enable){struct native *n=ctx;return n->master(n->master_context,enable);}
static void pause_us(void *ctx,unsigned us){struct native *n=ctx;n->regs->delay_us(n->regs->context,us);}
static int exchange(void *ctx,const void *packet,unsigned bytes,void *reply,unsigned capacity,unsigned *received)
{
    struct native *n=ctx;n->probe->stage=100+n->dl.stage;
    if(n->last_stage!=n->dl.stage || !(n->dl.commands%128)){
        char line[112];snprintf(line,sizeof(line),"WIFI firmware stage=%u commands=%u bytes=%u TX=%u RX=%u",n->dl.stage,n->dl.commands,n->dl.bytes,n->dma.tx,n->dma.rx);
        printf("YukinoXNU: %s\n",line);yukino_ui_wifi(line);n->last_stage=n->dl.stage;
    }
    if(n->dl.stage==7 && bytes==72){
        const unsigned char *p=packet;
        lk_u32 flags=p[64]|(lk_u32)p[65]<<8|(lk_u32)p[66]<<16|(lk_u32)p[67]<<24;
        lk_u32 entry=p[68]|(lk_u32)p[69]<<8|(lk_u32)p[70]<<16|(lk_u32)p[71]<<24;
        printf("YukinoXNU: WiFi START flags=%x entry=%x seq=%u ACK_budget_us=%u\n",flags,entry,p[39],LK_WIFI_START_ACK_US);
    }
    return lk_wifi_dma_exchange(&n->dma,packet,bytes,reply,capacity,received);
}
static int ready(void *ctx)
{
    struct native *n=ctx;lk_u64 start=n->regs->time_us(n->regs->context);
    for(unsigned i=0;i<3000;++i){lk_u32 value;
        if(n->regs->read32(n->regs->context,0x7c0600f0,&value))return -2;
        n->probe->sync=value;if(value==~0U)return -2;if((value&3)==3)return 0;
        if(n->regs->time_us(n->regs->context)-start>=3000000)break;
        pause_us(ctx,1000);
    }return -3;
}
int yukino_wifi_download_native(const struct lk_wifi_register_io *regs,int (*master)(void *,int),void *ctx,const struct lk_wifi_bundle *bundle,struct lk_wifi_probe *probe)
{
    if(!regs || !master || !bundle || !probe)return -1;
    struct native n={.regs=regs,.master=master,.master_context=ctx,.probe=probe};
    probe->stage=70;
    /* Permanent and below4GiB: the firmware-test owner runs once. Even a dead
     * controller cannot DMA into freed/reassigned memory after an error. */
    if(kmem_alloc_contig(kernel_map,&n.memory,LK_WIFI_DMA_BYTES,PAGE_MASK,
        (ppnum_t)(0xffffffffULL>>PAGE_SHIFT),0,KMA_DATA|KMA_ZERO|KMA_PERMANENT,VM_KERN_MEMORY_IOKIT)!=KERN_SUCCESS)return -12;
    ppnum_t first=pmap_find_phys(kernel_pmap,n.memory);
    lk_u64 physical=ptoa_64(first);probe->dma_physical=physical;
    if(!first || physical>0x100000000ULL-LK_WIFI_DMA_BYTES)return -12;
    for(unsigned off=0;off<LK_WIFI_DMA_BYTES;off+=PAGE_SIZE)
        if(ptoa_64(pmap_find_phys(kernel_pmap,n.memory+off))!=physical+off)return -12;
    struct lk_wifi_dma_io io={.regs=*regs,.context=&n,.memory=(void *)n.memory,.physical=physical,
        .bytes=LK_WIFI_DMA_BYTES,.cache_line=4U<<((__builtin_arm_rsr64("CTR_EL0")>>16)&15),.sync=cache,.bus_master=bus_master};
    printf("YukinoXNU: WiFi DMA pinned PA=%llx bytes=%u cacheline=%u\n",physical,LK_WIFI_DMA_BYTES,io.cache_line);
    int error=lk_wifi_dma_start(&io,&n.dma);probe->stage=70+n.dma.stage;
    if(!error){const struct lk_wifi_download_io download={&n,exchange,ready,pause_us,LK_WIFI_START_DELAY_CALIBRATION};
        error=lk_wifi_download(&download,bundle,(void *)(n.memory+0xf0000),LK_WIFI_COMMAND_SIZE,&n.dl);
        probe->stage=100+n.dl.stage;probe->boot_test=!error;
    }
    /* Read the actual post-command state even when START never returned ACK.
     * Keep its error: a ready bit cannot substitute for a validated reply. */
    lk_u32 live_sync;
    int sync_error=regs->read32(regs->context,0x7c0600f0,&live_sync);
    probe->sync=sync_error ? ~0U:live_sync;
    printf("YukinoXNU: WiFi post-download sync=%x read_rc=%d\n",probe->sync,sync_error);
    probe->dma_stage=n.dma.stage;probe->download_stage=n.dl.stage;probe->commands=n.dl.commands;
    probe->transferred=n.dl.bytes;probe->tx=n.dma.tx;probe->rx=n.dma.rx;
    probe->rx_done=n.dma.rx_done;probe->rx_error=n.dma.rx_error;
    probe->rx_bytes=n.dma.rx_bytes;probe->rx_declared=n.dma.rx_declared;
    probe->rx_header=n.dma.rx_words[8];probe->rx_event=n.dma.rx_words[9]&0xffff;
    printf("YukinoXNU: WiFi firmware rc=%d stage=%u cmd=%u status=%x bytes=%u TX=%u RX=%u discard=%u sync=%x\n",
        error,n.dl.stage,n.dl.commands,n.dl.status,n.dl.bytes,n.dma.tx,n.dma.rx,n.dma.discarded,probe->sync);
    printf("YukinoXNU: WiFi DMA stage=%u ring=%u descriptor=%x GLO=%x IS=%x\n",
        n.dma.stage,n.dma.last_tx_ring,n.dma.last_descriptor,n.dma.glo,n.dma.interrupts);
    if(error && n.dma.rx_done){
        printf("YukinoXNU: WiFi last RX validation=%u done=%u DMAbytes=%u declared=%u DMAD=%08x %08x %08x %08x\n",
            n.dma.rx_error,n.dma.rx_done,n.dma.rx_bytes,n.dma.rx_declared,
            n.dma.rx_descriptor[0],n.dma.rx_descriptor[1],n.dma.rx_descriptor[2],n.dma.rx_descriptor[3]);
        for(unsigned i=0;i<16;i+=4)printf("YukinoXNU: WiFi RX +%02x: %08x %08x %08x %08x\n",i*4,
            n.dma.rx_words[i],n.dma.rx_words[i+1],n.dma.rx_words[i+2],n.dma.rx_words[i+3]);
    }
    /* No networking owner yet: quiesce and revoke DMA before board GPIO reset.
     * Keep the owned allocation pinned for the entire boot, including failure. */
    if(n.dma.io.bus_master){int stop=lk_wifi_dma_stop(&n.dma);if(stop && !error)error=stop;}
    else (void)master(ctx,0);
    return error;
}
