/* Original iOS 16 Apple80211 ioctl adapter; no private kernel class ABI used. */
#pragma once
#include <lk/types.h>
#define LK_WIFI_IOS_GET 0xc02869c9UL
#define LK_WIFI_IOS_SET 0x802869c8UL
#define LK_WIFI_IOS_DATA_MAX 512U
struct lk_wifi_ios_request {
    char name[16];lk_u32 type,value,length,padding;lk_u64 data;
};
struct lk_wifi_ios_state {unsigned enabled;unsigned char country[2];};
/* Returns BSD errno values. No scan/association/key success is fabricated. */
int lk_wifi_ios_get(const struct lk_wifi_ios_state *,unsigned,void *,unsigned,unsigned *);
int lk_wifi_ios_power(const void *,unsigned,unsigned *);
