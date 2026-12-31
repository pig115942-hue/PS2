#ifndef ECONOMY_H
#define ECONOMY_H

#include "types.h"

void  economy_init(GameWorld *w);
void  economy_daily_tick(GameWorld *w);
float economy_get_price(const GameWorld *w, int crop_id, RegionId region);
int   economy_buy_seed(GameWorld *w, int crop_id, int qty);
int   economy_sell_crop(GameWorld *w, int crop_id, int qty, RegionId region);
void  economy_generate_contracts(GameWorld *w);
int   economy_fulfill_contract(GameWorld *w, int contract_idx);
float economy_crop_trend(const GameWorld *w, int crop_id);

#endif
