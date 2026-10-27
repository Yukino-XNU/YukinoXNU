/* SPDX-License-Identifier: GPL-2.0-only
 * MT6639 unified CHIP_CONFIG/NIC_CAPABILITY wire protocol from pinned gen4m.
 * Query only: no guessed MAC, calibration, channel or association state.
 */
#include <lk/wifi_runtime.h>
static unsigned u16(const unsigned char *p){return p[0]|(unsigned)p[1]<<8;}
static void put(unsigned char *p,lk_u32 v){for(unsigned i=0;i<4;++i)p[i]=(unsigned char)(v>>(8*i));}
int lk_wifi_capability_packet(void *bytes,unsigned capacity,unsigned seq,unsigned *used)
{
    if(!bytes || !used || capacity<56 || seq>255)return -1;
    unsigned char *p=bytes;for(unsigned i=0;i<56;++i)p[i]=0;
    put(p,56U|(2U<<23));put(p+4,1U<<14);
    p[32]=24;p[34]=0x0e;p[37]=0xa0;p[39]=(unsigned char)seq;p[43]=2;
    /* Four fixed reserved bytes, then NIC_CAPABILITY tag3 of total length4. */
    p[52]=3;p[54]=4;*used=56;return 0;
}
int lk_wifi_capability_result(const void *bytes,unsigned size,struct lk_wifi_capability *out)
{
    if(!bytes || !out || size<16 || size>LK_WIFI_RUNTIME_EVENT_MAX)return -1;
    const unsigned char *p=bytes;
    if(u16(p)!=size || !lk_wifi_runtime_event_type(u16(p+2)) || p[4]!=0x43 || !(p[6]&2))return -4;
    unsigned count=u16(p+12),at=16;if(!count || count>256 || count>(size-at)/4)return -5;
    struct lk_wifi_capability c={.tags=count,.sequence=p[5],.unsolicited=!!(p[6]&4)};
    for(unsigned i=0;i<count;++i){
        if(size-at<4)return -5;
        unsigned tag=u16(p+at),n=u16(p+at+2);if(n<4 || n>size-at)return -5;
        const unsigned char *b=p+at+4;unsigned bytes=n-4,bit=0;
        if(tag>=5 && tag<=8){bit=1U<<tag;if(c.known&bit)return -5;c.known|=bit;}
        if(tag==5){if(bytes<4)return -5;c.product=u16(b);c.eco=b[2];}
        else if(tag==6){if(bytes<24)return -5;c.fw_version=u16(b);c.fw_build=u16(b+2);}
        else if(tag==7){
            if(bytes<6)return -5;
            unsigned any=0;
            for(unsigned j=0;j<6;++j){c.mac[j]=b[j];any|=b[j];}
            c.mac_valid=any && !(b[0]&1);
        }else if(tag==8){
            if(bytes<12)return -5;
            c.ht=b[0];c.vht=b[1];c.band5=b[2];c.bandwidth=b[3];c.nss=b[4];c.he=b[11];
            if(bytes>=13)c.eht=b[12];
            if(!c.nss || c.nss>4 || c.bandwidth>5)return -5;
        }
        at+=n;
    }
    if(size-at>3)return -5;
    while(at<size)if(p[at++])return -5;
    *out=c;return 0;
}
