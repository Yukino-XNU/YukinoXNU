/* Native corot PCIe0/MT6639 diagnostic owner. No RF transmit or DMA enable. */
#include <lk/xnu_wifi.h>
#include <lk/wifi.h>
#include <platform/pcie.h>
#include <pexpert/device_tree.h>
#include <libkern/libkern.h>
extern unsigned long ml_io_map(unsigned long,unsigned long);
extern void IOSleep(unsigned int);
struct bank {lk_uptr base;unsigned size;};
static lk_u32 read32(void *ctx,unsigned off)
{
    struct bank *b=ctx;if(off>b->size-4 || (off&3))return 0xffffffffU;
    lk_u32 value=*(volatile lk_u32 *)(b->base+off);
    __asm__ volatile("dmb oshld":::"memory");return value;
}
static void write32(void *ctx,unsigned off,lk_u32 value)
{
    struct bank *b=ctx;if(off>b->size-4 || (off&3))return;
    __asm__ volatile("dmb oshst":::"memory");*(volatile lk_u32 *)(b->base+off)=value;
    __asm__ volatile("dsb osh":::"memory");
}
static lk_u64 usec(void *unused)
{
    (void)unused;lk_u64 t,h;__asm__ volatile("mrs %0,cntpct_el0":"=r"(t));
    __asm__ volatile("mrs %0,cntfrq_el0":"=r"(h));return h ? t/h*1000000+t%h*1000000/h:0;
}
static void delay(void *ctx,unsigned us)
{
    if(us>=1000){IOSleep((us+999)/1000);return;}
    lk_u64 start=usec(ctx);for(unsigned n=0;n<100000 && usec(ctx)-start<us;++n)__asm__ volatile("yield");
}
static void gpio(struct bank *b,unsigned pin,int high)
{
    unsigned group=(pin/32)*16,bit=pin%32;
    write32(b,0x100+group+(high ? 4:8),1U<<bit);
    write32(b,group+4,1U<<bit);
    unsigned reg=0x300+(pin/8)*16,shift=(pin%8)*4;
    write32(b,reg,read32(b,reg)&~(15U<<shift));
}
int yukino_wifi_board_probe(struct lk_wifi_probe *s)
{
    DTEntry node;const void *p;unsigned n;lk_u64 regs[16];lk_u32 pins[3];
    if(!s)return -1;s->stage=3;
    if(SecureDTLookupEntry(NULL,"/yukino-wifi",&node)!=kSuccess ||
       SecureDTGetProperty(node,"compatible",&p,&n)!=kSuccess || n!=sizeof("xiaomi,corot-mt6639") ||
       memcmp(p,"xiaomi,corot-mt6639",n))return -1;
    if(SecureDTGetProperty(node,"registers",&p,&n)!=kSuccess || n!=sizeof(regs))return -1;
    memcpy(regs,p,n);
    const lk_u64 expected[]={0x1c001000,0x1000,0x1c00c000,0x1000,0x112e0000,0x1000,
        0x1c00d000,0x1000,0x11100000,0x1000,0x11110000,0x1000,0x112f0000,0x4000,0x10005000,0x1000};
    if(memcmp(regs,expected,sizeof(regs)) || SecureDTGetProperty(node,"pins",&p,&n)!=kSuccess || n!=sizeof(pins))return -1;
    memcpy(pins,p,n);if(pins[0]!=239 || pins[1]!=241 || pins[2]!=159)return -1;
    struct bank banks[8];struct lk_pcie_io io[8];
    for(unsigned i=0;i<8;++i){
        banks[i]=(struct bank){ml_io_map(regs[i*2],regs[i*2+1]),(unsigned)regs[i*2+1]};
        if(!banks[i].base)return -2;
        io[i]=(struct lk_pcie_io){&banks[i],read32,write32,usec,delay};
    }
    if(!usec(0))return -2;
    /* Do not reset a shared PMIC already enabled by another radio owner. */
    unsigned pmic_bit=1U<<(241%32),pmic_reg=0x100+(241/32)*16;
    if(read32(&banks[7],pmic_reg)&pmic_bit)return -5;
    unsigned saved_mode[3],saved_dir[3],saved_out[3];
    for(unsigned i=0;i<3;++i){unsigned pin=pins[i];
        saved_mode[i]=read32(&banks[7],0x300+(pin/8)*16)&(15U<<((pin%8)*4));
        saved_dir[i]=read32(&banks[7],(pin/32)*16)&(1U<<(pin%32));
        saved_out[i]=read32(&banks[7],0x100+(pin/32)*16)&(1U<<(pin%32));
    }
    gpio(&banks[7],239,0);delay(0,30000);gpio(&banks[7],241,1);delay(0,20000);
    gpio(&banks[7],159,1);gpio(&banks[7],239,1);delay(0,10000);
    struct mt6985_pcie_banks all={io[0],io[1],io[2],io[3],io[4],io[5],io[6]};
    struct mt6985_pcie_state state={0};int error=mt6985_pcie_start(&all,&state);
    s->stage=10+state.stage;s->link=state.link;
    printf("YukinoXNU: WiFi PCIe stage=%u rc=%d PHY=%x MAC=%x protect=%x link=%x LTSSM=%x\n",
        state.stage,error,state.phy,state.mac,state.protect,state.link,state.ltssm);
    if(error)goto restore;
    struct lk_pcie_endpoint ep={0};error=lk_mtk_pcie_endpoint(&io[6],0x30000000,0x03c00000,&ep);
    s->stage=40+ep.stage;s->vendor=ep.vendor;s->device=ep.device;s->bar=ep.bar_address;s->size=ep.bar_size;
    if(error)goto restore;
    {struct bank bar={ml_io_map(ep.bar_address,ep.bar_size),ep.bar_size};s->stage=50;
        lk_u32 own_offset,sync_offset;
        if(!bar.base || lk_wifi_mt6639_bus_address(0x7c060010,4,&own_offset) ||
           lk_wifi_mt6639_bus_address(0x7c0600f0,4,&sync_offset) ||
           own_offset>bar.size-4 || sync_offset>bar.size-4){error=-4;goto restore;}
        s->own=read32(&bar,own_offset);if(s->own==0xffffffffU){error=-2;goto restore;}
        if(s->own&4){write32(&bar,own_offset,2);lk_u64 start=usec(0);
            do {s->own=read32(&bar,own_offset);if(s->own==0xffffffffU){error=-2;goto restore;}
                if(!(s->own&4))break;delay(0,1000);
            }while(usec(0)-start<1000000);
            if(s->own&4){error=-3;goto restore;}
        }
        s->stage=51;s->sync=read32(&bar,sync_offset);
        if(s->sync==0xffffffffU){error=-2;goto restore;}
        s->stage=60;
    }
restore:
    /* One-shot diagnostics: hard reset prevents stray card activity before
     * restoring the GPIOs we exclusively acquired. Bus mastering stayed OFF.
     * Host clock/domain references stay held; don't guess a power-off order. */
    gpio(&banks[7],239,0);delay(0,1000);
    for(unsigned i=0;i<3;++i){unsigned pin=pins[i],group=(pin/32)*16,bit=1U<<(pin%32);
        write32(&banks[7],0x100+group+(saved_out[i] ? 4:8),bit);
        write32(&banks[7],group+(saved_dir[i] ? 4:8),bit);
        unsigned r=0x300+(pin/8)*16,mask=15U<<((pin%8)*4);
        write32(&banks[7],r,(read32(&banks[7],r)&~mask)|saved_mode[i]);
    }
    return error;
}
