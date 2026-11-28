/* Minimal gzip/deflate inflate, shared by the Android chainloader and the
 * XNU payload path.
 *
 * The streams are single gzip members produced offline. Deflate's Huffman
 * tables live in a handful of cache lines and one symbol costs a single table
 * probe plus a copy, so decoding tens of MiB stays viable even with the MMU
 * and D-cache off (unlike an LZMA range coder). The bit reader is LSB-first
 * and the code construction is the canonical zlib one (count[]/symbol[] with
 * the first/index walk), so a stream that verifies against zlib here decodes
 * identically on the device. */

#include <lk/gzip.h>
#include <lk/types.h>

struct lk_inflate_bits {
    const unsigned char *src;
    unsigned len, pos, buf, count;
};

struct lk_inflate_tree {
    unsigned short count[16];
    unsigned short symbol[320];
};

/* LSB-first bit reader over a 32-bit accumulator. Refilling four source bytes
 * at a time keeps the hot path down to one DRAM read per 32 bits, which is
 * what makes this viable with the D-cache off. */
static int lk_inflate_get(struct lk_inflate_bits *d)
{
    if (!d->count) {
        unsigned room = d->len - d->pos, take = room > 4 ? 4 : room;
        if (!take) return -1;
        unsigned value = 0;
        for (unsigned i = 0; i < take; i++)
            value |= (unsigned)d->src[d->pos + i] << (8 * i);
        d->pos += take;
        d->buf = value;
        d->count = take * 8;
    }
    int bit = (int)(d->buf & 1);
    d->buf >>= 1;
    d->count--;
    return bit;
}

static unsigned lk_inflate_take(struct lk_inflate_bits *d, unsigned n)
{
    unsigned value = 0;
    for (unsigned i = 0; i < n; i++) {
        int bit = lk_inflate_get(d);
        if (bit < 0) return 0xffffffffU;
        value |= (unsigned)bit << i;
    }
    return value;
}

/* Canonical Huffman table: counts per code length then symbols by code. */
static void lk_inflate_build(struct lk_inflate_tree *h,
                             const unsigned char *lengths, unsigned n)
{
    unsigned offsets[16], sum = 0;
    for (unsigned s = 0; s < 16; s++) h->count[s] = 0;
    for (unsigned s = 0; s < n; s++) h->count[lengths[s]]++;
    h->count[0] = 0;
    for (unsigned len = 1; len <= 15; len++) {
        offsets[len] = sum;
        sum += h->count[len];
    }
    for (unsigned s = 0; s < n; s++)
        if (lengths[s]) h->symbol[offsets[lengths[s]]++] = (unsigned short)s;
}

static int lk_inflate_decode(struct lk_inflate_bits *d,
                             const struct lk_inflate_tree *h)
{
    int code = 0, first = 0, index = 0;
    for (unsigned len = 1; len <= 15; len++) {
        int bit = lk_inflate_get(d);
        if (bit < 0) return -1;
        code |= bit;
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static const unsigned short lk_inflate_lbase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51,
    59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const unsigned char lk_inflate_lbits[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4,
    4, 5, 5, 5, 5, 0};
static const unsigned short lk_inflate_dbase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
    513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const unsigned char lk_inflate_dbits[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10,
    10, 11, 11, 12, 12, 13, 13};

static int lk_inflate_trees(struct lk_inflate_bits *d,
                            struct lk_inflate_tree *lit,
                            struct lk_inflate_tree *dist)
{
    static const unsigned char order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    unsigned char lengths[288 + 32];
    struct lk_inflate_tree code_tree;
    unsigned hlit, hdist, hclen, a, b, c;
    a = lk_inflate_take(d, 5);
    b = lk_inflate_take(d, 5);
    c = lk_inflate_take(d, 4);
    if (a == 0xffffffffU || b == 0xffffffffU || c == 0xffffffffU) return -1;
    hlit = a + 257;
    hdist = b + 1;
    hclen = c + 4;
    if (hlit > 286 || hdist > 30) return -1;
    for (unsigned i = 0; i < 19; i++) lengths[i] = 0;
    for (unsigned i = 0; i < hclen; i++) {
        unsigned v = lk_inflate_take(d, 3);
        if (v == 0xffffffffU) return -1;
        lengths[order[i]] = (unsigned char)v;
    }
    lk_inflate_build(&code_tree, lengths, 19);
    unsigned num = 0;
    while (num < hlit + hdist) {
        int sym = lk_inflate_decode(d, &code_tree);
        if (sym < 0) return -1;
        if (sym < 16) {
            lengths[num++] = (unsigned char)sym;
        } else if (sym == 16) {
            if (!num) return -1;
            unsigned repeat = lk_inflate_take(d, 2);
            if (repeat == 0xffffffffU) return -1;
            unsigned char value = lengths[num - 1];
            for (repeat += 3; repeat-- && num < hlit + hdist; )
                lengths[num++] = value;
        } else if (sym == 17) {
            unsigned repeat = lk_inflate_take(d, 3);
            if (repeat == 0xffffffffU) return -1;
            for (repeat += 3; repeat-- && num < hlit + hdist; )
                lengths[num++] = 0;
        } else {
            unsigned repeat = lk_inflate_take(d, 7);
            if (repeat == 0xffffffffU) return -1;
            for (repeat += 11; repeat-- && num < hlit + hdist; )
                lengths[num++] = 0;
        }
    }
    lk_inflate_build(lit, lengths, hlit);
    lk_inflate_build(dist, lengths + hlit, hdist);
    return 0;
}

/* Inflate a raw deflate stream; returns 0 and the byte count, or -1. */
static int lk_inflate_raw(const unsigned char *src, unsigned src_len,
                          unsigned char *dst, unsigned dst_len,
                          unsigned *out_len)
{
    struct lk_inflate_bits d;
    unsigned char *out = dst, *end = dst + dst_len;
    int final = 0;
    d.src = src;
    d.len = src_len;
    d.pos = 0;
    d.buf = 0;
    d.count = 0;
    while (!final) {
        int bit = lk_inflate_get(&d);
        if (bit < 0) return -1;
        final = bit;
        unsigned type = lk_inflate_take(&d, 2);
        if (type == 0xffffffffU) return -1;
        if (type == 0) {
            unsigned bit = d.pos * 8 - d.count;
            d.pos = ((bit + 7) & ~7U) >> 3;
            d.buf = 0;
            d.count = 0;
            unsigned p = d.pos;
            if (p + 4 > src_len) return -1;
            unsigned len = src[p] | (unsigned)src[p + 1] << 8;
            unsigned nlen = src[p + 2] | (unsigned)src[p + 3] << 8;
            p += 4;
            if ((len ^ 0xffffU) != nlen) return -1;
            if (p + len > src_len) return -1;
            if ((unsigned)(end - out) < len) return -1;
            for (unsigned i = 0; i < len; i++) out[i] = src[p + i];
            out += len;
            d.pos = p + len;
            continue;
        }
        if (type != 1 && type != 2) return -1;
        struct lk_inflate_tree lit, dist;
        if (type == 1) {
            unsigned char ll[288], dl[32];
            unsigned i = 0;
            for (; i < 144; i++) ll[i] = 8;
            for (; i < 256; i++) ll[i] = 9;
            for (; i < 280; i++) ll[i] = 7;
            for (; i < 288; i++) ll[i] = 8;
            for (i = 0; i < 32; i++) dl[i] = 5;
            lk_inflate_build(&lit, ll, 288);
            lk_inflate_build(&dist, dl, 32);
        } else if (lk_inflate_trees(&d, &lit, &dist)) {
            return -1;
        }
        for (;;) {
            int sym = lk_inflate_decode(&d, &lit);
            if (sym < 0) return -1;
            if (sym < 256) {
                if (out >= end) return -1;
                *out++ = (unsigned char)sym;
            } else if (sym == 256) {
                break;
            } else {
                sym -= 257;
                if (sym >= 29) return -1;
                unsigned length = lk_inflate_lbase[sym] +
                                  lk_inflate_take(&d, lk_inflate_lbits[sym]);
                if (length == 0xffffffffU) return -1;
                int dsym = lk_inflate_decode(&d, &dist);
                if (dsym < 0 || dsym >= 30) return -1;
                unsigned distance = lk_inflate_dbase[dsym] +
                                    lk_inflate_take(&d, lk_inflate_dbits[dsym]);
                if (distance == 0xffffffffU) return -1;
                if ((unsigned)(out - dst) < distance) return -1;
                if ((unsigned)(end - out) < length) return -1;
                const unsigned char *from = out - distance;
                for (unsigned i = 0; i < length; i++) out[i] = from[i];
                out += length;
            }
        }
    }
    *out_len = (unsigned)(out - dst);
    return 0;
}

/* Validate the gzip wrapper (magic, method, optional header fields, CRC-sized
 * trailer and ISIZE) and inflate the single member. */
int lk_gzip_inflate(const void *source, lk_u64 src_len,
                    void *dst, lk_u64 dst_cap, lk_u64 *out_len)
{
    if (!source || !out_len) return -1;
    const unsigned char *src = source;
    if (src_len < 18 || src[0] != 0x1f || src[1] != 0x8b || src[2] != 8)
        return -1;
    unsigned len = (unsigned)src_len, p = 10, flg = src[3];
    if (flg & 4) {
        if (p + 2 > len) return -1;
        p += 2 + ((unsigned)src[p] | (unsigned)src[p + 1] << 8);
    }
    if (flg & 8) {
        while (p < len && src[p]) p++;
        p++;
    }
    if (flg & 16) {
        while (p < len && src[p]) p++;
        p++;
    }
    if (flg & 2) p += 2;
    if (p + 8 > len) return -1;
    if (dst_cap > 0xffffffffU) return -1;
    unsigned produced = 0;
    int error = lk_inflate_raw(src + p, len - p - 8, dst, (unsigned)dst_cap,
                               &produced);
    if (error) return error;
    unsigned isize = (unsigned)src[len - 4] | (unsigned)src[len - 3] << 8 |
                     (unsigned)src[len - 2] << 16 | (unsigned)src[len - 1] << 24;
    if (isize != produced) return -1;
    *out_len = produced;
    return 0;
}
