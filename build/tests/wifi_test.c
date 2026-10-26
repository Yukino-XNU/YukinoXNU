#include <lk/wifi.h>
#include <assert.h>
#include <string.h>
static void le(unsigned char *p,lk_u32 v)
{for(unsigned i=0;i<4;++i)p[i]=(unsigned char)(v>>(8*i));}
static void be(unsigned char *p,lk_u32 v)
{for(unsigned i=0;i<4;++i)p[3-i]=(unsigned char)(v>>(8*i));}
int main(void)
{
    /* Two real-format Connac regions and an intentionally unaligned buffer. */
    unsigned char bytes[512]={0},*p=bytes+1;unsigned size=12+80+36;
    p[size-36]=0x39;p[size-35]=1;p[size-34]=2;p[size-33]=1;
    le(p+12+16,0x900000);le(p+12+20,4);
    le(p+52+16,0x400000);le(p+52+20,8);p[52+24]=0x21;
    struct lk_wifi_image image;
    assert(!lk_wifi_connac_image(p,size,&image) && image.count==2 && image.eco==1);
    assert(image.regions[1].offset==4 && image.regions[1].size==8 && image.regions[1].features==0x21);
    struct lk_wifi_image good=image;
    le(p+52+20,0xffffffffU);assert(lk_wifi_connac_image(p,size,&image) && !memcmp(&image,&good,sizeof(image)));
    le(p+52+20,8);le(p+52+16,0xfffffffcU);assert(lk_wifi_connac_image(p,size,&image));
    le(p+52+16,0x400000);p[size-34]=11;assert(lk_wifi_connac_image(p,size,&image));
    p[size-34]=2;p[size-33]=99;assert(lk_wifi_connac_image(p,size,&image));
    for(unsigned i=0;i<36;++i)assert(lk_wifi_connac_image(p,i,&image));
    memset(p,0,400);size=96+64+8;le(p+24,0xffffffffU);be(p+44,1);
    be(p+96,2);be(p+100,160);be(p+104,8);be(p+108,0x900000);be(p+112,8);be(p+116,0x01000000);
    assert(!lk_wifi_connac_patch(p,size,&image) && image.count==1 && image.regions[0].security==0x01000000);
    good=image;be(p+100,95);
    assert(lk_wifi_connac_patch(p,size,&image) && !memcmp(&image,&good,sizeof(image)));
    be(p+100,160);be(p+112,9);assert(lk_wifi_connac_patch(p,size,&image));
    be(p+112,8);be(p+44,0xffffffffU);assert(lk_wifi_connac_patch(p,size,&image));
    lk_u32 bus=0;
    assert(!lk_wifi_mt6639_bus_address(0x7c060000,4,&bus) && bus==0xe0000);
    assert(!lk_wifi_mt6639_bus_address(0x830c0120,4,&bus) && bus==0x120);
    assert(!lk_wifi_mt6639_bus_address(0x54000000,4,&bus) && bus==0x2000);
    bus=0xdeadbeef;
    assert(lk_wifi_mt6639_bus_address(0x54000ffc,8,&bus) && bus==0xdeadbeef);
    assert(lk_wifi_mt6639_bus_address(0x88000000,4,&bus)); /* requires dynamic remap */
    assert(lk_wifi_mt6639_bus_address(0xfffffffcU,8,&bus));
    assert(lk_wifi_mt6639_bus_address(0x54000001,4,&bus));
    assert(lk_wifi_mt6639_bus_address(0x54000000,0,&bus));
    return 0;
}
