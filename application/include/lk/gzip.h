#pragma once

#include <lk/types.h>

/* Minimal gzip (RFC 1952) inflate for payloads produced offline.
 *
 * Validates the wrapper (magic, method, optional header fields), inflates
 * the single member and checks ISIZE; returns 0 and the produced byte count,
 * or -1 on any inconsistency. Multi-member streams are refused. */
int lk_gzip_inflate(const void *src, lk_u64 src_len,
                    void *dst, lk_u64 dst_cap, lk_u64 *out_len);
