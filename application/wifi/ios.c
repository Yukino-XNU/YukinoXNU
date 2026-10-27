/* Original bounded wire encoding. 20H392 IO80211 ioctl disassembly is the
 * authoritative request ABI; public Airport headers cross-check field IDs.
 * This control frontend reports INIT until real station association exists. */
#include <lk/wifi_ios.h>
static void put(unsigned char *p,unsigned n){for(unsigned i=0;i<4;++i)p[i]=(unsigned char)(n>>(8*i));}
static unsigned get(const unsigned char *p){return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;}
int lk_wifi_ios_get(const struct lk_wifi_ios_state *s,unsigned type,void *output,unsigned capacity,unsigned *used)
{
    if(!s || !output || !used || capacity>LK_WIFI_IOS_DATA_MAX)return 22;
    unsigned n;
    switch(type){
    case 12:n=13;break; /* Actual iOS16 bind request: version + nine capability bytes. */
    case 13:case 15:n=8;break;
    case 19:n=24;break; /* version, num_radios, four power states */
    case 51:n=8;break;
    case 1:case 4:case 8:case 9:case 16:case 17:return 6; /* no associated station */
    default:return 45;
    }
    if(capacity<n)return 22;
    unsigned char *p=output;for(unsigned i=0;i<n;++i)p[i]=0;put(p,1);
    if(type==15)put(p+4,1); /* station only */
    if(type==19){put(p+4,1);put(p+8,s->enabled!=0);}
    if(type==51){p[4]=s->country[0];p[5]=s->country[1];}
    /* All advertised feature bits stay clear while station TX/RX is absent. */
    *used=n;return 0;
}
int lk_wifi_ios_power(const void *input,unsigned size,unsigned *enabled)
{
    if(!input || !enabled || size!=24)return 22;
    const unsigned char *p=input;
    unsigned radios=get(p+4),power=get(p+8);
    if(get(p)!=1 || !radios || radios>4 || power>1)return 22;
    for(unsigned i=1;i<4;++i)if(get(p+8+i*4)!=(i<radios ? power:0))return 22;
    *enabled=get(p+8);return 0;
}
