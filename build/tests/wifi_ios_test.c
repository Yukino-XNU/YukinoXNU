#include <lk/wifi_ios.h>
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
static unsigned get(const unsigned char *p){return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;}
int main(void)
{
    _Static_assert(sizeof(struct lk_wifi_ios_request)==40,"ioctl request");
    _Static_assert(offsetof(struct lk_wifi_ios_request,data)==32,"user pointer");
    unsigned char p[512];unsigned used=99;
    struct lk_wifi_ios_state state={.enabled=1,.country={'C','N'}};
    const unsigned types[]={12,13,15,19,51},lengths[]={13,8,8,24,8};
    for(unsigned i=0;i<5;++i){
        for(unsigned cap=0;cap<lengths[i];++cap){memset(p,0xa5,sizeof(p));used=99;
            assert(lk_wifi_ios_get(&state,types[i],p,cap,&used)==22 && used==99 && p[0]==0xa5);}
        memset(p,0xa5,sizeof(p));assert(!lk_wifi_ios_get(&state,types[i],p,sizeof(p),&used) && used==lengths[i]);
        assert(get(p)==1 && p[used]==0xa5);
    }
    assert(!lk_wifi_ios_get(&state,12,p,13,&used));for(unsigned i=4;i<13;++i)assert(!p[i]);
    assert(!lk_wifi_ios_get(&state,19,p,24,&used) && get(p+4)==1 && get(p+8)==1);
    unsigned enabled=99;assert(!lk_wifi_ios_power(p,24,&enabled) && enabled==1);
    for(unsigned size=0;size<24;++size)assert(lk_wifi_ios_power(p,size,&enabled)==22);
    p[4]=4;assert(lk_wifi_ios_power(p,24,&enabled)==22);p[4]=1;
    p[4]=4;p[12]=p[16]=p[20]=1;assert(!lk_wifi_ios_power(p,24,&enabled) && enabled==1);
    p[4]=1;p[12]=p[16]=p[20]=0;
    p[8]=2;assert(lk_wifi_ios_power(p,24,&enabled)==22);p[8]=0;
    assert(!lk_wifi_ios_power(p,24,&enabled) && !enabled);
    p[23]=1;assert(lk_wifi_ios_power(p,24,&enabled)==22);
    assert(lk_wifi_ios_get(&state,10,p,sizeof(p),&used)==45);
    assert(lk_wifi_ios_get(&state,20,p,sizeof(p),&used)==45);
    assert(lk_wifi_ios_get(&state,9,p,sizeof(p),&used)==6);
    puts("iOS16 ioctl layout, bounded responses, no invented capabilities/association, strict power requests passed");
}
