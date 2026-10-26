/* MT6375 PMU bank is SMBus address 0x34, with 8-bit register commands.
 * Register/field encodings: Xiaomi corot-t-oss mt6375-charger.c and mfd/mt6375.c.
 */
#include <lk/power.h>
static int get(const struct lk_power_bus *b,unsigned a,unsigned reg,unsigned *v)
{unsigned char c=(unsigned char)reg,r;if(b->transfer(b->context,a,&c,1,&r,1))return -1;*v=r;return 0;}
static int update(const struct lk_power_bus *b,unsigned a,unsigned reg,unsigned mask,unsigned value)
{
    unsigned old,verify;if(get(b,a,reg,&old))return -1;
    unsigned char data[2]={(unsigned char)reg,(unsigned char)((old&~mask)|(value&mask))};
    if(data[1]!=old && b->transfer(b->context,a,data,2,0,0))return -1;
    if(get(b,a,reg,&verify) || ((verify^data[1])&mask))return -1;
    return 0;
}
int lk_mt6375_identify(const struct lk_power_bus *b,unsigned a)
{unsigned id;return !b || !b->transfer || get(b,a,0,&id) || (id&0xf0)!=0x70 ? -1:0;}
int lk_mt6375_stop(const struct lk_power_bus *b,unsigned a)
{return !b || !b->transfer ? -1:update(b,a,0x20,1,0);}
int lk_mt6375_poll(const struct lk_power_bus *b,unsigned a,struct lk_battery_sample *s,int pumps_off)
{
    unsigned ready,state,port,top;
    if(!b || !b->transfer || !s || get(b,a,0xe0,&ready) || get(b,a,0x34,&state) ||
       get(b,a,0x51,&port) || get(b,a,0x20,&top))return -1;
    s->external=(ready&1)!=0;s->charger_state=state&15;
    /* Never turn an OTG source into a sink. Hardware fault and stale/invalid
     * gauge data must not be replaced with a fabricated temperature or SOC. */
    int allowed=pumps_off && s->external && s->temperature_decic>=0 &&
        s->temperature_decic<=450 && s->voltage_mv>=2500 && s->voltage_mv<=4350 &&
        s->charger_state!=8 && s->charger_state!=15 && !(top&(1U<<6));
    s->input_limit_ma=((port&15)==14 || (port&15)==15) ? 500:100;
    if(!allowed){s->charging=0;return lk_mt6375_stop(b,a);}
    /* Disable before programming limits. 4.20 V / 500 mA ordinary buck only;
     * SDP/unknown ports remain at 100 mA input until real USB/PD negotiation.
     * Leave OVP, JEITA, battery protection and termination hardware enabled. */
    unsigned input,cv,cc;
    unsigned desired=2+(s->input_limit_ma-100)/25;
    if(get(b,a,0x22,&input) || get(b,a,0x25,&cv) || get(b,a,0x26,&cc))return -1;
    if(((input&127)!=desired || (cv&127)!=30 || (cc&63)!=10) && lk_mt6375_stop(b,a))return -1;
    if(update(b,a,0x22,0x7f,desired) ||
       update(b,a,0x25,0x7f,30) || update(b,a,0x26,0x3f,10) ||
       update(b,a,0x27,0xb0,0x80) || update(b,a,0x28,0xf2,0x22) ||
       update(b,a,0x2a,0xb,8) || update(b,a,0x20,0xb,3)){
        (void)lk_mt6375_stop(b,a);return -1;
    }
    /* WDT_RST is a self-clearing command bit: write it, do not demand that
     * readback retains the bit. The eight-second watchdog bounds lost polls. */
    unsigned wdt;if(get(b,a,0x2a,&wdt))return -1;
    unsigned char kick[2]={0x2a,(unsigned char)(wdt|4)};
    if(b->transfer(b->context,a,kick,2,0,0) || get(b,a,0x34,&state))return -1;
    s->charger_state=state&15;
    s->charging=s->charger_state>=2 && s->charger_state<=6 && s->current_ma>0;
    return 0;
}
