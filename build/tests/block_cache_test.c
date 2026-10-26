#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lk/block_cache.h>

struct disk { unsigned char *data; unsigned size,reads,writes,flushes; int fail_read,fail_write,fail_flush; };
static int read_blocks(void *context,lk_u64 lba,lk_u32 count,void *out)
{
    struct disk *d=context;++d->reads;assert(lba<515 && count<=515-lba);
    memcpy(out,d->data+lba*d->size,(lk_u64)count*d->size);
    if(d->fail_read>0){--d->fail_read;return LK_BLOCK_IO;}return 0;
}
static int write_blocks(void *context,lk_u64 lba,lk_u32 count,const void *in)
{
    struct disk *d=context;++d->writes;
    memcpy(d->data+lba*d->size,in,(lk_u64)count*d->size);
    return d->fail_write ? LK_BLOCK_IO:0; /* ambiguous completion really changed media */
}
static int flush(void *context){struct disk *d=context;++d->flushes;return d->fail_flush ? LK_BLOCK_IO:0;}
static void run(unsigned size)
{
    struct disk m={.data=malloc(515*size),.size=size};
    unsigned char *memory=malloc(LK_BLOCK_CACHE_BYTES+16),*out=malloc(32*size);
    assert(m.data && memory && out);memset(memory,0xa5,LK_BLOCK_CACHE_BYTES+16);
    for(unsigned i=0;i<515*size;++i)m.data[i]=(unsigned char)(i/size*13+i);
    struct lk_block disk={&m,515,size,read_blocks,write_blocks,flush};struct lk_block_cache c;
    assert(!lk_block_cache_open(&c,&disk,memory,LK_BLOCK_CACHE_BYTES));
    for(unsigned i=0;i<16;++i){assert(!disk.read(disk.context,i,1,out));assert(!memcmp(out,m.data+i*size,size));}
    assert(m.reads==2 && c.hits==14 && c.prefetched==14);
    unsigned commands=m.reads;
    assert(!disk.read(disk.context,3,1,out) && m.reads==commands);
    assert(!disk.read(disk.context,256+3,1,out) && !memcmp(out,m.data+(256+3)*size,size));
    assert(!disk.read(disk.context,3,1,out) && !memcmp(out,m.data+3*size,size));
    memset(out,0x55,size);assert(!disk.write(disk.context,3,1,out));commands=m.reads;
    assert(!disk.read(disk.context,3,1,out) && m.reads==commands && out[0]==0x55);
    m.fail_write=1;memset(out,0x33,size);assert(disk.write(disk.context,3,1,out)==LK_BLOCK_IO);
    m.fail_write=0;assert(!disk.read(disk.context,3,1,out) && out[0]==0x33);
    assert(!disk.flush(disk.context) && m.flushes==1);
    assert(!disk.flush(disk.context) && m.flushes==1); /* No intervening write, same durable state. */
    assert(!disk.read(disk.context,3,1,out) && !disk.flush(disk.context) && m.flushes==1);
    m.fail_write=1;assert(disk.write(disk.context,3,1,out)==LK_BLOCK_IO);m.fail_write=0;
    m.fail_flush=1;assert(disk.flush(disk.context)==LK_BLOCK_IO && m.flushes==2);
    m.fail_flush=0;assert(!disk.flush(disk.context) && m.flushes==3);
    assert(!disk.flush(disk.context) && m.flushes==3);
    assert(!disk.read(disk.context,512,1,out));m.fail_read=1;
    assert(!disk.read(disk.context,513,1,out) && !memcmp(out,m.data+513*size,size));
    assert(!disk.read(disk.context,514,1,out) && !memcmp(out,m.data+514*size,size));
    assert(disk.read(disk.context,515,1,out)==LK_BLOCK_INVALID);
    commands=m.reads;assert(!disk.read(disk.context,32,32,out) && m.reads==commands+1);
    assert(!memcmp(out,m.data+32*size,32*size));
    m.fail_read=1;assert(disk.read(disk.context,500,1,out)==LK_BLOCK_IO);
    assert(!disk.read(disk.context,500,1,out) && !memcmp(out,m.data+500*size,size));
    for(unsigned i=0;i<16;++i)assert(memory[LK_BLOCK_CACHE_BYTES+i]==0xa5);
    if(size==4096){
        unsigned char scratch[4096],piece[512];unsigned reads=m.reads,writes=m.writes;
        for(unsigned i=0;i<8;++i){
            memset(piece,(int)(i+1),sizeof(piece));
            assert(!lk_block_write_bytes(&disk,100ULL*4096+i*512,512,piece,scratch,sizeof(scratch)));
        }
        assert(m.reads==reads+1 && m.writes==writes+8);
        for(unsigned i=0;i<4096;++i)assert(m.data[100*4096+i]==i/512+1);
        assert(!disk.read(disk.context,100,1,out) && m.reads==reads+1);
        puts("Write-through cache: eight 512-byte updates -> one physical read and eight synchronous writes");
    }
    disk=(struct lk_block){.read=read_blocks,.count=515};
    assert(lk_block_cache_open(&c,&disk,memory,LK_BLOCK_CACHE_BYTES)==LK_BLOCK_INVALID);
    disk=(struct lk_block){&m,515,size,read_blocks,0,0};
    assert(!lk_block_cache_open(&c,&disk,memory,LK_BLOCK_CACHE_BYTES) && !disk.write && !disk.flush);
    free(m.data);free(memory);free(out);
}
int main(void)
{
    run(512);run(4096);
    puts("Adaptive block cache: 16 sequential reads -> 2 commands; eviction, EOF, failures, write invalidation and persistence passed");
}
