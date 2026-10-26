#include <lk/xnu_power.h>
#include <pexpert/device_tree.h>
#include <libkern/libkern.h>
static struct lk_power_bus gauge,charger,pumps;
static int ready;
static int pumps_off(void)
{
    for(unsigned a=0x64;a<=0x65;++a){
        unsigned char id_reg=0x6e,id;
        if(pumps.transfer(pumps.context,a,&id_reg,1,&id,1) || id!=0x61)return -1;
        unsigned char reg=0xb,value,check;
        if(pumps.transfer(pumps.context,a,&reg,1,&value,1))return -1;
        if(value&0x80){
            unsigned char data[2]={reg,(unsigned char)(value&0x7f)};
            if(pumps.transfer(pumps.context,a,data,2,0,0) ||
               pumps.transfer(pumps.context,a,&reg,1,&check,1) || (check&0x80))return -1;
        }
    }
    return 0;
}
int yukino_power_open(void)
{
    DTEntry node;const void *p;unsigned n;lk_u32 resources[18];
    if(ready)return 0;
    if(SecureDTLookupEntry(NULL,"/yukino-power",&node)!=kSuccess)return 1;
    if(SecureDTGetProperty(node,"compatible",&p,&n)!=kSuccess ||
       n!=sizeof("xiaomi,corot-power") || memcmp(p,"xiaomi,corot-power",n))return -1;
    if(SecureDTGetProperty(node,"i2c-resources",&p,&n)!=kSuccess || n!=sizeof(resources))return -1;
    memcpy(resources,p,n);
    const lk_u32 expected[]={0x11f05000,0x11f06000,5,213,214,3,
        0x11280000,0x11281000,0,82,83,1,0x11f02000,0x11f06000,2,72,73,1};
    if(memcmp(resources,expected,n))return -1;
    struct lk_power_bus *buses[]={&gauge,&charger,&pumps};
    for(unsigned i=0;i<3;++i){lk_u32 *r=resources+6*i;
        if(yukino_i2c_open(i,r[0],r[1],r[2],r[3],r[4],r[5],buses[i])){
            printf("YukinoXNU: power I2C open failed bus=%u\n",i);return -1;
        }
    }
    if(lk_mt6375_identify(&charger,0x34))return -1;
    struct lk_battery_sample s;
    if(lk_bq28z610_sample(&gauge,0x55,&s)){
        (void)pumps_off();(void)lk_mt6375_stop(&charger,0x34);return -1;
    }
    ready=1;return 0;
}
int yukino_power_sample(struct lk_battery_sample *s)
{
    if(!ready || !s)return -1;
    if(lk_bq28z610_sample(&gauge,0x55,s)){
        (void)pumps_off();(void)lk_mt6375_stop(&charger,0x34);return -1;
    }
    if(lk_mt6375_poll(&charger,0x34,s,pumps_off()==0)){
        (void)lk_mt6375_stop(&charger,0x34);return -1;
    }
    return 0;
}
