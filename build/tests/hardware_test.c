#include <assert.h>
#include <stdio.h>
#include <lk/hardware.h>
#include <lk/probe.h>

static struct lk_hardware_layout layout;
static lk_u32 regs[5], reads;
static lk_u64 dsu;
static int fault, cpu_fault, unstable;
static void setup(void)
{
    layout=(struct lk_hardware_layout){.cpu_kind=LK_HW_CPU_DSU110,.dram_kind=LK_HW_DRAM_MTK_EMI_V2,
        .emi_central=0x10219000,.emi_channels={0x10235000,0x10245000,0x10255000,0x10265000}};
    regs[0]=0x200; /* Hardware channel encoding=2 -> four channels. */
    for (unsigned int i=1;i<5;++i) regs[i]=0x00880001; /* Each channel has 2x2GiB ranks. */
    reads=0; dsu=0x277; fault=cpu_fault=unstable=0;
}
static int read32(lk_u64 address,lk_u32 *value,void *context)
{
    assert(context==regs); ++reads;
    if (fault) return -1;
    unsigned int i;
    for (i=0;i<5;++i) {
        lk_u64 wanted=i ? layout.emi_channels[i-1] : layout.emi_central;
        if (wanted==address) break;
    }
    assert(i<5);
    *value=regs[i];
    if (unstable && reads>5) *value^=1;
    return 0;
}
static int read_dsu(lk_u64 *value,void *context)
{ assert(context==regs); if (cpu_fault) return -1; *value=dsu; return 0; }
void lk_platform_hardware_layout(struct lk_hardware_layout *out) { *out=layout; }
int lk_probe_read32(const volatile lk_u32 *address,lk_u32 *value)
{ return read32((lk_uptr)address,value,regs); }
int lk_probe_dsu110(lk_u64 *value) { return read_dsu(value,regs); }

int main(void)
{
    struct lk_hardware_info info;
    struct lk_hardware_io io={read32,read_dsu,regs};
    setup(); lk_hardware_detect(&layout,&io,&info);
    assert(!info.cpu_status && info.cores==8 && info.pes==8);
    assert(!info.dram_status && info.dram.bytes==16ULL*1024*1024*1024 && info.dram.channels==4 && info.dram.ranks==2 && reads==10);
    setup(); lk_hardware_probe(&info); assert(!info.cpu_status && !info.dram_status); /* Default wrappers, no FDT. */
    setup(); regs[0]=0x100; regs[1]=0x00040000; regs[2]=0x00080000;
    lk_hardware_detect(&layout,&io,&info);
    assert(!info.dram_status && info.dram.channels==2 && info.dram.ranks==1 && info.dram.bytes==3ULL*1024*1024*1024);
    setup(); regs[0]=0x1000; regs[1]=0x00000100; /* Size extension: 16x256MiB. */
    lk_hardware_detect(&layout,&io,&info); assert(!info.dram_status && info.dram.bytes==4ULL*1024*1024*1024);
    setup(); regs[0]=0x1000; regs[1]=2; /* Geometry fallback: 13 row,9 col,8 banks,32-bit. */
    lk_hardware_detect(&layout,&io,&info); assert(!info.dram_status && info.dram.bytes==128ULL*1024*1024);
    regs[1]|=1U<<10; lk_hardware_detect(&layout,&io,&info); assert(info.dram.bytes==256ULL*1024*1024);
    regs[1]=2|(1U<<24); lk_hardware_detect(&layout,&io,&info); assert(info.dram.bytes==64ULL*1024*1024);
    setup(); fault=1; lk_hardware_detect(&layout,&io,&info);
    assert(!info.cpu_status && info.dram_status && !info.dram.bytes);
    setup(); cpu_fault=1; lk_hardware_detect(&layout,&io,&info);
    assert(info.cpu_status && !info.cores && !info.dram_status);
    setup(); unstable=1; lk_hardware_detect(&layout,&io,&info); assert(info.dram_status && !info.dram.bytes);
    setup(); regs[0]=0x300; lk_hardware_detect(&layout,&io,&info); assert(info.dram_status);
    setup(); regs[3]=~(lk_u32)0; lk_hardware_detect(&layout,&io,&info); assert(info.dram_status);
    setup(); layout.emi_channels[1]=layout.emi_channels[0]; lk_hardware_detect(&layout,&io,&info); assert(info.dram_status);
    setup(); layout=(struct lk_hardware_layout){0}; lk_hardware_detect(&layout,&io,&info);
    assert(info.cpu_status && info.dram_status && !info.cores && !info.dram.bytes && !reads);
    puts("Hardware inventory: real-register decoders, stable/read-only sampling and independent unknown results passed");
    return 0;
}
