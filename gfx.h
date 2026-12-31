#ifndef GFX_H
#define GFX_H

#include "types.h"

#define MAX_VFX_PARTICLES 24

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float life;
    uint8_t kind; /* 0=soil, 1=water, 2=gold/harvest, 3=coin */
} VfxParticle;

typedef struct {
    float time;
    float cam_yaw;          /* subtle camera rotation angle (radians) */
    float cam_zoom;         /* 0.75 .. 1.35 */
    float player_vx;        /* smoothed visual player X in tile coords */
    float player_vz;        /* smoothed visual player Z in tile coords */
    float swing_timer;      /* >0 when swinging tool */
    float walk_phase;       /* bobbing walk cycle */
    float ticker_x;         /* scrolling market ticker offset */
    float toast_timer;
    char  toast_msg[64];
    uint8_t toast_kind;     /* 0=info, 1=good, 2=warn */
    VfxParticle vfx[MAX_VFX_PARTICLES];
} GfxState;

void gfx_init(void);
void gfx_reset_state(GfxState *gs, const GameWorld *w);
void gfx_toast(GfxState *gs, const char *msg, uint8_t kind);
void gfx_spawn_burst(GfxState *gs, float x, float y, float z, uint8_t kind);
void gfx_update(GfxState *gs, const GameWorld *w, float dt);

void gfx_begin_frame(const GameWorld *w, const GfxState *gs);
void gfx_draw_rect(float x, float y, float w, float h, uint64_t color);
void gfx_draw_rect_border(float x, float y, float w, float h, uint64_t fill, uint64_t border);
void gfx_draw_line(float x1, float y1, float x2, float y2, uint64_t color);
void gfx_draw_text(float x, float y, const char *str, uint64_t color);
void gfx_draw_text_scaled(float x, float y, float scale, const char *str, uint64_t color);

void gfx_render_world_3d(const GameWorld *w, const GfxState *gs, int show_cursor);
void gfx_render_title(const GameWorld *w, const GfxState *gs, int menu_idx, int difficulty);
void gfx_render_hud(const GameWorld *w, const GfxState *gs);
void gfx_render_market(const GameWorld *w, const GfxState *gs, int selected_crop);
void gfx_render_map(const GameWorld *w, const GfxState *gs, int selected_loc);
void gfx_render_npc_dialog(const GameWorld *w, const GfxState *gs, int npc_idx);
void gfx_render_bank(const GameWorld *w, int menu_idx);
void gfx_render_goals(const GameWorld *w);
void gfx_render_help(void);
void gfx_render_pause(int menu_idx, int save_slot, const char *status_msg);
void gfx_end_frame(void);

#endif
