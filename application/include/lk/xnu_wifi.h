#pragma once
#include <lk/wifi_runtime.h>
#include <lk/wifi_nvram.h>
struct lk_wifi_probe {
    int error;unsigned stage,link,vendor,device,bar,size,sync,own,inherited,rom,power;
    unsigned dma_stage,download_stage,commands,transferred,tx,rx,boot_test;
    unsigned rx_done,rx_error,rx_bytes,rx_declared;
    lk_u32 rx_header,rx_event;
    unsigned runtime_ready,runtime_events,runtime_bytes;
    struct lk_wifi_capability capability;
    struct lk_wifi_nvram nvram;
    int nvram_error;unsigned nvram_stage,nvram_dirty,nvram_submitted;
    unsigned control_ready,device_active,control_sequence;
    lk_u32 command_status;
    void *cancel_context;
    int (*cancelled)(void *);
    lk_u64 dma_physical;
};
struct lk_wifi_bundle;struct lk_wifi_register_io;
int yukino_wifi_download_native(const struct lk_wifi_register_io *,int (*)(void *,int),void *,const struct lk_wifi_bundle *,const void *,unsigned,struct lk_wifi_probe *);
int yukino_wifi_board_probe(struct lk_wifi_probe *,const struct lk_wifi_bundle *);
void yukino_ui_wifi(const char *);

int yukino_wifi_runtime_poll(struct lk_wifi_probe *);
int yukino_wifi_runtime_enable(struct lk_wifi_probe *,unsigned);
/* BSD frontend never touches rings: its requests are serviced by the owner. */
int yukino_wifi_network_start(void *,const struct lk_wifi_probe *);
int yukino_wifi_network_request(unsigned *);
void yukino_wifi_network_complete(int,unsigned);
void yukino_wifi_network_stop(void);
struct lk_wifi_network_status {unsigned stage,gets,sets,last_type,media;int error,last_error;};
void yukino_wifi_network_status(struct lk_wifi_network_status *);
int yukino_wifi_network_selftest(void *);
int yukino_wifi_native_stop(void);
int yukino_wifi_board_stop(void);
