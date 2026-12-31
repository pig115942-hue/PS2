#ifndef GFX_H
#define GFX_H

#include "types.h"

void gfx_init(void);
void gfx_begin_frame(const GameWorld *w);
void gfx_draw_rect(float x, float y, float w, float h, uint64_t color);
void gfx_draw_line(float x1, float y1, float x2, float y2, uint64_t color);
void gfx_draw_text(float x, float y, const char *str, uint64_t color);
void gfx_render_farm(const GameWorld *w);
void gfx_render_market(const GameWorld *w, int selected_crop);
void gfx_render_title(int menu_idx);
void gfx_render_pause(int menu_idx, const char *status_msg);
void gfx_end_frame(void);

#endif
