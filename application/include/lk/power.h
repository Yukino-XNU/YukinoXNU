#pragma once
#include <lk/types.h>

/* Chip protocols use short I2C transfers; platform code owns bus serialization. */
struct lk_power_bus {
    void *context;
    int (*transfer)(void *,unsigned,const unsigned char *,unsigned,unsigned char *,unsigned);
};
struct lk_battery_sample {
    unsigned soc, voltage_mv, remaining_mah, full_mah, design_mah, cycles;
    int current_ma, average_ma, temperature_decic;
    unsigned full, external, charging, charger_state, input_limit_ma;
};
int lk_bq28z610_sample(const struct lk_power_bus *,unsigned,struct lk_battery_sample *);
int lk_mt6375_identify(const struct lk_power_bus *,unsigned);
/* A caller must establish that external charge pumps are off first. */
int lk_mt6375_poll(const struct lk_power_bus *,unsigned,struct lk_battery_sample *,int);
int lk_mt6375_stop(const struct lk_power_bus *,unsigned);

struct lk_mtk_i2c {
    void *context;
    lk_u16 (*read16)(void *,unsigned);
    void (*write16)(void *,unsigned,lk_u16);
    unsigned char (*read8)(void *,unsigned);
    void (*write8)(void *,unsigned,unsigned char);
    lk_u64 (*time_us)(void *);
    unsigned stage,status;
    int failed;
};
int lk_mtk_i2c_transfer(struct lk_mtk_i2c *,unsigned,const unsigned char *,unsigned,unsigned char *,unsigned);
