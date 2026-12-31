#ifndef SAVE_H
#define SAVE_H

#include "types.h"

void save_init(void);
int  save_write_mc(GameWorld *w);
int  save_read_mc(GameWorld *w);
int  save_write_mc_slot(GameWorld *w, int slot);
int  save_read_mc_slot(GameWorld *w, int slot);

#endif
