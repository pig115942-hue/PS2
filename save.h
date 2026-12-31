#ifndef SAVE_H
#define SAVE_H

#include "types.h"

void save_init(void);
int  save_write_mc(GameWorld *w);
int  save_read_mc(GameWorld *w);

#endif
