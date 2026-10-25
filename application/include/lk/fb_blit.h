#pragma once
#include <lk/simplefb.h>
/* Distinct mapped, owned 32-bit buffers. Rectangles clip at both boundaries.
 * Returns 1 when pixels changed, 0 when wholly clipped, -1 for bad metadata.
 * ARGB/ABGR sources use premultiplied alpha when blend is nonzero. */
int lk_fb_blit(const struct lk_framebuffer *dst,const struct lk_framebuffer *src,
               int sx,int sy,int dx,int dy,int width,int height,int blend);
