#include <lk/block.h>
#include <lk/endian.h>
#include <lk/memory.h>

static lk_u32 crc(lk_u32 value, const unsigned char *p, lk_u32 size)
{
    while (size--) {
        value ^= *p++;
        for (unsigned bit=0; bit<8; ++bit) value = (value>>1) ^ (0xedb88320U & (0U-(value&1)));
    }
    return value;
}
int lk_gpt_find(const struct lk_block *d, const char *name, void *scratch, lk_u32 bytes,
                struct lk_gpt_partition *out)
{
    if (!out) return LK_BLOCK_INVALID;
    memset(out, 0, sizeof(*out));
    if (!d || !d->read || d->size < 512 || d->size > 4096 ||
        (d->size & (d->size-1)) || bytes < d->size*2 || !scratch || !name || !name[0] || d->count < 4)
        return LK_BLOCK_INVALID;
    lk_u32 name_len=0;
    while (name[name_len]) { if (name_len==36 || (unsigned char)name[name_len]>127) return LK_BLOCK_INVALID; ++name_len; }
    unsigned char *header=scratch, *block=header+d->size;
    int error=d->read(d->context, 1, 1, header);
    if (error) return error;
    const unsigned char magic[8]={'E','F','I',' ','P','A','R','T'};
    for (unsigned i=0;i<8;++i) if (header[i]!=magic[i]) return LK_BLOCK_NOT_FOUND;
    lk_u32 length=lk_read_le32(header+12), checksum=lk_read_le32(header+16);
    if (lk_read_le32(header+8)!=0x10000 || length<92 || length>d->size || lk_read_le32(header+20))
        return LK_BLOCK_INVALID;
    memset(header+16,0,4);
    if (~crc(~0U,header,length)!=checksum) return LK_BLOCK_INVALID;
    lk_u64 backup=lk_read_le64(header+32), first=lk_read_le64(header+40), last=lk_read_le64(header+48);
    lk_u64 table=lk_read_le64(header+72);
    lk_u32 count=lk_read_le32(header+80), size=lk_read_le32(header+84), table_crc=lk_read_le32(header+88);
    if (lk_read_le64(header+24)!=1 || backup!=d->count-1 || first<2 || last<first || last>=backup ||
        !count || count>4096 || size<128 || size>1024 || (size & (size-1)) || table<2)
        return LK_BLOCK_INVALID;
    lk_u64 table_bytes=(lk_u64)count*size, table_blocks=(table_bytes+d->size-1)/d->size;
    if (table>=first || table_blocks>first-table) return LK_BLOCK_INVALID;
    lk_u32 sum=~0U, found=0;
    struct lk_gpt_partition candidate={0};
    /* Entries divide all supported device sectors; no unaligned host casts. */
    if (size>d->size) return LK_BLOCK_UNSUPPORTED;
    for (lk_u64 b=0;b<table_blocks;++b) {
        error=d->read(d->context,table+b,1,block);
        if (error) return error;
        lk_u32 n=(table_bytes-b*d->size<d->size) ? (lk_u32)(table_bytes-b*d->size) : d->size;
        sum=crc(sum,block,n);
        for (lk_u32 at=0;at<n;at+=size) {
            const unsigned char *e=block+at;
            unsigned used=0; for (unsigned j=0;j<16;++j) used|=e[j];
            if (!used) continue;
            lk_u64 begin=lk_read_le64(e+32), end=lk_read_le64(e+40);
            if (begin<first || end<begin || end>last) return LK_BLOCK_INVALID;
            int match=1;
            for (unsigned j=0;j<36;++j) {
                unsigned ch=e[56+2*j] | (unsigned)e[57+2*j]<<8;
                if (j<name_len ? ch!=(unsigned char)name[j] : ch!=0) match=0;
            }
            if (!match) continue;
            if (found++) return LK_BLOCK_INVALID;
            candidate.first=begin; candidate.count=end-begin+1; memcpy(candidate.guid,e+16,16);
        }
    }
    if (~sum!=table_crc) return LK_BLOCK_INVALID;
    if (!found) return LK_BLOCK_NOT_FOUND;
    *out=candidate;
    return 0;
}
