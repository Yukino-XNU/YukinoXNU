/* Register protocol from Xiaomi corot-t-oss bq28z610.c/.h.
 * Reads only: no unseal keys, calibration, flash or authentication commands.
 */
#include <lk/power.h>
static int word(const struct lk_power_bus *b,unsigned address,unsigned reg,unsigned *out)
{
    unsigned char command=(unsigned char)reg,data[2];
    if(b->transfer(b->context,address,&command,1,data,2))return -1;
    *out=data[0]|((unsigned)data[1]<<8);return 0;
}
int lk_bq28z610_sample(const struct lk_power_bus *b,unsigned address,struct lk_battery_sample *out)
{
    if(!b || !b->transfer || !out)return -1;
    struct lk_battery_sample s={0};unsigned temp,current,average,flags;
    if(word(b,address,0x2c,&s.soc) || word(b,address,6,&temp) ||
       word(b,address,8,&s.voltage_mv) || word(b,address,0xc,&current) ||
       word(b,address,0x14,&average) || word(b,address,0xa,&flags) ||
       word(b,address,0x10,&s.remaining_mah) || word(b,address,0x12,&s.full_mah) ||
       word(b,address,0x3c,&s.design_mah) || word(b,address,0x2a,&s.cycles))return -1;
    s.temperature_decic=(int)temp-2730;
    /* SBS signed current is positive into the battery; IOPMPowerSource uses
     * that same convention. Linux POWER_SUPPLY inverts it in its adapter. */
    s.current_ma=(int)(current&0x7fff)-(int)(current&0x8000);
    s.average_ma=(int)(average&0x7fff)-(int)(average&0x8000);
    s.full=(flags&(1U<<5))!=0;
    if(s.soc>100 || s.voltage_mv<2000 || s.voltage_mv>5000 ||
       s.temperature_decic < -400 || s.temperature_decic>850 ||
       !s.full_mah || s.full_mah>20000 || !s.design_mah || s.design_mah>20000 ||
       s.remaining_mah>s.full_mah+s.full_mah/5)return -1;
    *out=s;return 0;
}
