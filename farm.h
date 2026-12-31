#ifndef FARM_H
#define FARM_H

#include "types.h"

void farm_init(GameWorld *w);
void farm_use_tool(GameWorld *w, int x, int y);
void farm_daily_tick(GameWorld *w);

#endif
