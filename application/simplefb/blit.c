#include <lk/fb_blit.h>
#include <lk/memory.h>

static int valid(const struct lk_framebuffer *f)
{
    return f && f->base && f->size && f->size<=~(lk_u64)0-f->base &&
        f->width && f->height && f->width<=16384 && f->height<=16384 &&
        f->stride>=f->width*4 && (lk_u64)f->stride*f->height<=f->size &&
        f->format>=LK_PIXEL_XRGB8888 && f->format<=LK_PIXEL_ABGR8888;
}
int lk_fb_blit(const struct lk_framebuffer *d,const struct lk_framebuffer *s,
               int sx,int sy,int dx,int dy,int width,int height,int blend)
{
    if(!valid(d) || !valid(s))return -1;
    if(d->base<s->base+s->size && s->base<d->base+d->size)return -1;
    long long x=sx,y=sy,u=dx,v=dy,w=width,h=height;
    if(w<=0 || h<=0)return 0;
    if(x<0){u-=x;w+=x;x=0;}if(y<0){v-=y;h+=y;y=0;}
    if(u<0){x-=u;w+=u;u=0;}if(v<0){y-=v;h+=v;v=0;}
    if(w>(long long)s->width-x)w=(long long)s->width-x;
    if(h>(long long)s->height-y)h=(long long)s->height-y;
    if(w>(long long)d->width-u)w=(long long)d->width-u;
    if(h>(long long)d->height-v)h=(long long)d->height-v;
    if(w<=0 || h<=0)return 0;
    int reverse=(s->format==LK_PIXEL_XBGR8888 || s->format==LK_PIXEL_ABGR8888) !=
                (d->format==LK_PIXEL_XBGR8888 || d->format==LK_PIXEL_ABGR8888);
    int alpha=blend && (s->format==LK_PIXEL_ARGB8888 || s->format==LK_PIXEL_ABGR8888);
    for(long long row=0;row<h;++row){
        const unsigned char *in=(const void *)(lk_uptr)(s->base+(lk_u64)(y+row)*s->stride+(lk_u64)x*4);
        unsigned char *out=(void *)(lk_uptr)(d->base+(lk_u64)(v+row)*d->stride+(lk_u64)u*4);
        if(!reverse && !alpha){memcpy(out,in,(lk_u64)w*4);continue;}
        for(long long col=0;col<w;++col,in+=4,out+=4){
            unsigned a=alpha ? in[3]:255;
            for(unsigned c=0;c<3;++c){
                unsigned value=in[reverse ? 2-c:c]+((unsigned)out[c]*(255-a)+127)/255;
                out[c]=(unsigned char)(value>255 ? 255:value);
            }
            out[3]=255;
        }
    }
    return 1;
}
