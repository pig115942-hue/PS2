#ifndef FARM_SYS_H
#define FARM_SYS_H

#include "types.h"

void farm_init(GameWorld *w);
void farm_use_tool(GameWorld *w, int x, int y);
void farm_daily_tick(GameWorld *w);

#endif
