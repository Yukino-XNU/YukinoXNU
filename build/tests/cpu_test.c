#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lk/cpu.h>

static unsigned char blob[131072], strings[1024];
static lk_u32 at, strings_size;
static void be32(unsigned char *p, lk_u32 n)
{ p[0]=n>>24; p[1]=n>>16; p[2]=n>>8; p[3]=n; }
static void word(lk_u32 n) { be32(blob+at,n); at+=4; }
static void begin(const char *name)
{
    word(1); size_t n=strlen(name)+1;
    memcpy(blob+at,name,n); at=(at+n+3)&~3U;
}
static void prop(const char *name,const void *value,lk_u32 size)
{
    lk_u32 offset=0;
    while (offset<strings_size && strcmp((char *)strings+offset,name)) offset+=strlen((char *)strings+offset)+1;
    if (offset==strings_size) {
        size_t n=strlen(name)+1;
        assert(strings_size+n<=sizeof(strings));
        memcpy(strings+strings_size,name,n); strings_size+=n;
    }
    word(3); word(size); word(offset); memcpy(blob+at,value,size); at=(at+size+3)&~3U;
}
static void number(const char *name,lk_u32 n)
{ unsigned char p[4]; be32(p,n); prop(name,p,4); }
enum { DUP_ID=1, BAD_REG=2, NO_REG=4, BAD_CELLS=8, DUP_PROPERTY=16, RESERVED_ID=32, NO_CPUS=64 };
static lk_u32 fixture(lk_u32 cells,lk_u32 cores,lk_u32 flags)
{
    memset(blob,0,sizeof(blob)); at=56; strings_size=0;
    begin("");
    if (!(flags&NO_CPUS)) {
        begin("cpus"); number("#address-cells",cells); number("#size-cells",flags&BAD_CELLS ? 1 : 0);
        for (lk_u32 i=0;i<cores;++i) {
            char name[32]; snprintf(name,sizeof(name),"cpu@%u",i); begin(name);
            prop("device_type","cpu",4);
            unsigned char reg[8]={0};
            lk_u64 id=flags&DUP_ID ? 0 : i;
            if (cells==2) id|=1ULL<<32;
            if (flags&RESERVED_ID) id|=1ULL<<24;
            if (cells==2) { be32(reg,id>>32); be32(reg+4,id); } else be32(reg,id);
            if (!(flags&NO_REG)) prop("reg",reg,flags&BAD_REG ? 3 : cells*4);
            if (flags&DUP_PROPERTY) prop("reg",reg,cells*4);
            if (i==1) prop("status","disabled",9);
            word(2);
        }
        /* Nested references/other nodes must not count as processors. */
        begin("cpu-map"); begin("cpu@dead"); prop("device_type","cpu",4); number("reg",0xdead);
        word(2); word(2); word(2);
    }
    word(2); word(9);
    lk_u32 end=at;
    memcpy(blob+at,strings,strings_size); at+=strings_size;
    be32(blob,0xd00dfeed); be32(blob+4,at); be32(blob+8,56); be32(blob+12,end);
    be32(blob+16,40); be32(blob+20,17); be32(blob+24,16); be32(blob+32,strings_size); be32(blob+36,end-56);
    return at;
}
int main(int argc,char **argv)
{
    struct lk_fdt tree;
    struct lk_cpu_topology topology;
    if (argc==2) {
        FILE *f=fopen(argv[1],"rb"); assert(f);
        unsigned char *data=malloc(LK_FDT_MAX_SIZE); assert(data);
        size_t n=fread(data,1,LK_FDT_MAX_SIZE,f); assert(!ferror(f) && !fclose(f));
        assert(!lk_fdt_open(data,n,&tree));
        assert(!lk_cpu_topology_from_fdt(&tree,&topology));
        printf("Offline FDT CPU cores: described=%u enabled=%u; no CPUs started\n",topology.described,topology.enabled);
        free(data); return 0;
    }
    for (lk_u32 cells=1;cells<=2;++cells) {
        assert(!lk_fdt_open(blob,fixture(cells,8,0),&tree));
        assert(!lk_cpu_topology_from_fdt(&tree,&topology));
        assert(topology.described==8 && topology.enabled==7);
    }
    lk_u32 bad[]={DUP_ID,BAD_REG,NO_REG,BAD_CELLS,DUP_PROPERTY,RESERVED_ID};
    for (lk_u32 i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
        assert(!lk_fdt_open(blob,fixture(1,2,bad[i]),&tree));
        topology=(struct lk_cpu_topology){9,9};
        assert(lk_cpu_topology_from_fdt(&tree,&topology)==-1);
        assert(!topology.described && !topology.enabled);
    }
    assert(!lk_fdt_open(blob,fixture(1,0,NO_CPUS),&tree));
    assert(lk_cpu_topology_from_fdt(&tree,&topology)==-2);
    assert(!lk_fdt_open(blob,fixture(1,0,0),&tree));
    assert(lk_cpu_topology_from_fdt(&tree,&topology)==-1);
    assert(!lk_fdt_open(blob,fixture(2,LK_CPU_MAX_CORES,0),&tree));
    assert(!lk_cpu_topology_from_fdt(&tree,&topology) && topology.described==LK_CPU_MAX_CORES);
    assert(!lk_fdt_open(blob,fixture(2,LK_CPU_MAX_CORES+1,0),&tree));
    assert(lk_cpu_topology_from_fdt(&tree,&topology)==-1 && !topology.described);
    assert(lk_cpu_topology_from_fdt(0,&topology)==-1);
    assert(lk_cpu_topology_from_fdt(&tree,0)==-1);
    assert(lk_cpu_ticks_to_us(26000000,26000000)==1000000);
    assert(lk_cpu_ticks_to_us(26,26000000)==1);
    assert(lk_cpu_ticks_to_us(1,26000000)==0);
    assert(lk_cpu_ticks_to_us(123,0)==0);
    assert(lk_cpu_ticks_to_us(~(lk_u64)0,1)==~(lk_u64)0);
    puts("CPU inventory: affinity uniqueness, cells, disabled/nested nodes and counter conversion passed");
    return 0;
}
