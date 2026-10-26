#include <lk/fb_blit.h>
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    unsigned char source[4*4*4],guarded[16+6*4*4+16];
    memset(guarded,0xee,sizeof(guarded));memset(source,0,sizeof(source));
    for(unsigned i=0;i<16;++i){source[i*4]=(unsigned char)(i+1);source[i*4+3]=255;}
    struct lk_framebuffer src={(lk_uptr)source,sizeof(source),4,4,16,LK_PIXEL_ARGB8888};
    struct lk_framebuffer dst={(lk_uptr)(guarded+16),6*4*4,4,4,24,LK_PIXEL_XRGB8888};
    assert(lk_fb_blit(&dst,&src,0,0,-1,-1,4,4,0)==1);
    assert(guarded[16]==6 && guarded[16+2*24+2*4]==16);
    for(unsigned row=0;row<4;++row)
        for(unsigned col=16;col<24;++col)assert(guarded[16+row*24+col]==0xee);
    for(unsigned i=0;i<16;++i)assert(guarded[i]==0xee && guarded[sizeof(guarded)-16+i]==0xee);
    unsigned char before[sizeof(guarded)];memcpy(before,guarded,sizeof(guarded));
    assert(lk_fb_blit(&dst,&src,INT_MIN,INT_MIN,INT_MAX,INT_MAX,INT_MAX,INT_MAX,0)==0);
    assert(!memcmp(before,guarded,sizeof(guarded)));
    struct lk_framebuffer bad=src;bad.stride=3;
    assert(lk_fb_blit(&dst,&bad,0,0,0,0,4,4,0)==-1);
    assert(!memcmp(before,guarded,sizeof(guarded)));
    assert(lk_fb_blit(&src,&src,0,0,0,0,4,4,0)==-1);
    unsigned char *pixel=guarded+16;pixel[0]=100;pixel[1]=80;pixel[2]=60;
    source[0]=10;source[1]=20;source[2]=30;source[3]=128;
    assert(lk_fb_blit(&dst,&src,0,0,0,0,1,1,1)==1);
    assert(pixel[0]==60 && pixel[1]==60 && pixel[2]==60 && pixel[3]==255);
    src.format=LK_PIXEL_ABGR8888;source[0]=1;source[1]=2;source[2]=3;
    assert(lk_fb_blit(&dst,&src,0,0,0,0,1,1,0)==1);
    assert(pixel[0]==3 && pixel[1]==2 && pixel[2]==1);
    src.format=LK_PIXEL_ARGB8888;
    for(unsigned i=0;i<16;++i){source[i*4]=(unsigned char)(i+1);source[i*4+3]=255;}
    memset(guarded+16,0,6*4*4);
    assert(lk_fb_blit_scaled(&dst,&src,0,0,4,4,0,0,2,2,0)==1);
    assert(guarded[16]==1 && guarded[20]==3 && guarded[40]==9 && guarded[44]==11);
    assert(lk_fb_blit_scaled(&dst,&src,1,1,2,2,0,0,4,4,0)==1);
    assert(guarded[16]==6 && guarded[20]==6 && guarded[24]==7 && guarded[16+3*24+3*4]==11);
    // Cropping a scaled negative destination must keep the original origin.
    assert(lk_fb_blit_scaled(&dst,&src,0,0,4,4,-1,-1,2,2,0)==1);
    assert(guarded[16]==11);
    memcpy(before,guarded,sizeof(before));
    assert(lk_fb_blit_scaled(&dst,&src,INT_MIN,INT_MIN,INT_MAX,INT_MAX,INT_MAX,INT_MAX,1,1,0)==0);
    assert(!memcmp(before,guarded,sizeof(before)));
    assert(lk_fb_blit_scaled(&dst,&bad,0,0,4,4,0,0,2,2,0)==-1);
    assert(lk_fb_blit_scaled(&src,&src,0,0,4,4,0,0,2,2,0)==-1);
    // Padding and both allocation guards survive scaled copies as well.
    for(unsigned row=0;row<4;++row)
        for(unsigned col=16;col<24;++col)assert(guarded[16+row*24+col]==0);
    for(unsigned i=0;i<16;++i)assert(guarded[i]==0xee && guarded[sizeof(guarded)-16+i]==0xee);
    puts("Framebuffer: clipped/padded copies, extreme rectangles, overlap refusal, premultiplied alpha and channel conversion passed");
}
