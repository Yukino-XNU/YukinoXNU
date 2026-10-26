#pragma once
#include <lk/types.h>
struct lk_wifi_probe {int error;unsigned stage,link,vendor,device,bar,size,sync,own,inherited,rom,power;};
int yukino_wifi_board_probe(struct lk_wifi_probe *);
void yukino_ui_wifi(const char *);
