#include "gfx.h"
#include "economy.h"
#include <gsKit.h>
#include <dmaKit.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SCR_W 640.0f
#define SCR_H 448.0f

static GSGLOBAL *s_gs = NULL;
static GSFONTM  *s_font = NULL;

/* Lightweight color helpers */
static inline uint64_t rgba(int r, int g, int b, int a) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    if (a < 0) a = 0; else if (a > 128) a = 128;
    return GS_SETREG_RGBAQ((u8)r, (u8)g, (u8)b, (u8)a, 0x00);
}

static inline uint64_t shade_rgb(int r, int g, int b, float lum, int a) {
    return rgba((int)(r * lum), (int)(g * lum), (int)(b * lum), a);
}

/* Blend RGB toward fog color by factor t in [0..1] */
typedef struct { int r, g, b; } RGB;

static RGB get_sky_top(const GameWorld *w) {
    RGB c = { 52, 118, 198 };
    if (w->season == SEASON_AUTUMN) { c = (RGB){ 98, 108, 152 }; }
    else if (w->season == SEASON_WINTER) { c = (RGB){ 82, 116, 168 }; }
    if (w->hour < 8)       { c = (RGB){ 72, 92, 155 }; }
    else if (w->hour >= 18 && w->hour < 20) { c = (RGB){ 95, 62, 118 }; }
    else if (w->hour >= 20){ c = (RGB){ 14, 22, 48 }; }
    if (w->weather == WEATHER_STORM) { c.r /= 2; c.g /= 2; c.b /= 2; }
    else if (w->weather == WEATHER_FOG) { c = (RGB){ 122, 134, 142 }; }
    else if (w->weather == WEATHER_CLOUDY || w->weather == WEATHER_RAIN) {
        c.r = (c.r + 100) / 2; c.g = (c.g + 108) / 2; c.b = (c.b + 122) / 2;
    }
    return c;
}

static RGB get_sky_horizon(const GameWorld *w) {
    RGB c = { 166, 210, 238 };
    if (w->season == SEASON_AUTUMN) { c = (RGB){ 224, 178, 132 }; }
    else if (w->season == SEASON_WINTER) { c = (RGB){ 194, 212, 232 }; }
    if (w->hour < 8)       { c = (RGB){ 238, 168, 128 }; }
    else if (w->hour >= 18 && w->hour < 20) { c = (RGB){ 232, 126, 86 }; }
    else if (w->hour >= 20){ c = (RGB){ 28, 38, 72 }; }
    if (w->weather == WEATHER_STORM) { c = (RGB){ 52, 60, 74 }; }
    else if (w->weather == WEATHER_FOG) { c = (RGB){ 168, 178, 184 }; }
    else if (w->weather == WEATHER_DROUGHT) { c = (RGB){ 235, 198, 136 }; }
    return c;
}

static float get_ambient(const GameWorld *w) {
    float a = 1.0f;
    if (w->hour < 8) a = 0.85f;
    else if (w->hour >= 18 && w->hour < 20) a = 0.78f;
    else if (w->hour >= 20) a = 0.45f;
    if (w->weather == WEATHER_STORM) a *= 0.65f;
    else if (w->weather == WEATHER_RAIN || w->weather == WEATHER_CLOUDY) a *= 0.86f;
    return a;
}

/* Camera projection: isometric 3D -> 2D screen */
typedef struct { float x, y; } V2;

static V2 proj(float wx, float wy, float wz, const GfxState *gs) {
    /* Center around farm middle */
    float cx = wx - (FARM_W * 0.5f);
    float cz = wz - (FARM_H * 0.5f);

    float cs = cosf(gs->cam_yaw);
    float sn = sinf(gs->cam_yaw);
    float rx = cx * cs - cz * sn;
    float rz = cx * sn + cz * cs;

    float scale = 28.0f * gs->cam_zoom;
    V2 out;
    out.x = SCR_W * 0.5f + (rx - rz) * scale;
    out.y = SCR_H * 0.54f + (rx + rz) * (scale * 0.50f) - wy * (scale * 1.15f);
    return out;
}

/* Primitive wrappers using gsKit Gouraud quads/triangles */
static void tri_g(float x1, float y1, float x2, float y2, float x3, float y3,
                  uint64_t c1, uint64_t c2, uint64_t c3) {
    gsKit_prim_triangle_gouraud(s_gs, x1, y1, x2, y2, x3, y3, 1, c1, c2, c3);
}

static void quad_g(float x1, float y1, float x2, float y2,
                   float x3, float y3, float x4, float y4,
                   uint64_t c1, uint64_t c2, uint64_t c3, uint64_t c4) {
    gsKit_prim_quad_gouraud(s_gs, x1, y1, x2, y2, x3, y3, x4, y4, 1, c1, c2, c3, c4);
}

static void quad3(float x1, float y1, float z1,
                  float x2, float y2, float z2,
                  float x3, float y3, float z3,
                  float x4, float y4, float z4,
                  uint64_t c, const GfxState *gs) {
    V2 a = proj(x1, y1, z1, gs);
    V2 b = proj(x2, y2, z2, gs);
    V2 d = proj(x3, y3, z3, gs);
    V2 e = proj(x4, y4, z4, gs);
    quad_g(a.x, a.y, b.x, b.y, d.x, d.y, e.x, e.y, c, c, c, c);
}

static void tri3(float x1, float y1, float z1,
                 float x2, float y2, float z2,
                 float x3, float y3, float z3,
                 uint64_t c, const GfxState *gs) {
    V2 a = proj(x1, y1, z1, gs);
    V2 b = proj(x2, y2, z2, gs);
    V2 d = proj(x3, y3, z3, gs);
    tri_g(a.x, a.y, b.x, b.y, d.x, d.y, c, c, c);
}

/* Shaded axis-aligned 3D box (top + front-left + front-right visible faces) */
static void draw_box3(float x, float y, float z, float w, float h, float d,
                      int r, int g, int b, float amb, const GfxState *gs) {
    uint64_t c_top = shade_rgb(r, g, b, amb * 1.12f, 0x80);
    uint64_t c_fl  = shade_rgb(r, g, b, amb * 0.78f, 0x80);
    uint64_t c_fr  = shade_rgb(r, g, b, amb * 0.60f, 0x80);

    /* Left-front face (+Z) */
    quad3(x,     y,     z + d,  x + w, y,     z + d,
          x + w, y + h, z + d,  x,     y + h, z + d, c_fl, gs);
    /* Right-front face (+X) */
    quad3(x + w, y,     z,      x + w, y,     z + d,
          x + w, y + h, z + d,  x + w, y + h, z,     c_fr, gs);
    /* Top face (+Y) */
    quad3(x,     y + h, z,      x + w, y + h, z,
          x + w, y + h, z + d,  x,     y + h, z + d, c_top, gs);
}

/* Public API */
void gfx_init(void) {
    s_gs = gsKit_init_global();
    s_font = gsKit_init_fontm();

    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);

    s_gs->DoubleBuffering = GS_SETTING_ON;
    s_gs->ZBuffering = GS_SETTING_OFF;
    s_gs->PSM = GS_PSM_CT32;
    s_gs->PSMZ = GS_PSMZ_16S;
    s_gs->PrimAlphaEnable = GS_SETTING_ON;

    gsKit_init_screen(s_gs);
    gsKit_set_primalpha(s_gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
    gsKit_fontm_upload(s_gs, s_font);
    gsKit_mode_switch(s_gs, GS_ONESHOT);
}

void gfx_reset_state(GfxState *gs, const GameWorld *w) {
    memset(gs, 0, sizeof(*gs));
    gs->cam_yaw = 0.0f;
    gs->cam_zoom = 1.0f;
    gs->player_vx = (float)w->player.cursor_x;
    gs->player_vz = (float)w->player.cursor_y;
    gs->ticker_x = SCR_W;
}

void gfx_toast(GfxState *gs, const char *msg, uint8_t kind) {
    strncpy(gs->toast_msg, msg, sizeof(gs->toast_msg) - 1);
    gs->toast_msg[sizeof(gs->toast_msg) - 1] = '\0';
    gs->toast_kind = kind;
    gs->toast_timer = 2.6f;
}

void gfx_spawn_burst(GfxState *gs, float x, float y, float z, uint8_t kind) {
    int spawned = 0;
    for (int i = 0; i < MAX_VFX_PARTICLES && spawned < 8; i++) {
        if (gs->vfx[i].life <= 0.0f) {
            float ang = (float)spawned * 0.785398f;
            gs->vfx[i].x = x;
            gs->vfx[i].y = y;
            gs->vfx[i].z = z;
            gs->vfx[i].vx = cosf(ang) * 1.4f;
            gs->vfx[i].vy = 2.2f + (float)(spawned % 3) * 0.6f;
            gs->vfx[i].vz = sinf(ang) * 1.4f;
            gs->vfx[i].life = 0.65f;
            gs->vfx[i].kind = kind;
            spawned++;
        }
    }
}

void gfx_update(GfxState *gs, const GameWorld *w, float dt) {
    gs->time += dt;
    /* Smoothly move farmer avatar toward cursor */
    float dx = (float)w->player.cursor_x - gs->player_vx;
    float dz = (float)w->player.cursor_y - gs->player_vz;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist > 0.02f) {
        float step = dt * 8.0f;
        if (step > 1.0f) step = 1.0f;
        gs->player_vx += dx * step;
        gs->player_vz += dz * step;
        gs->walk_phase += dt * 14.0f;
    } else {
        gs->walk_phase = 0.0f;
    }
    if (gs->swing_timer > 0.0f) {
        gs->swing_timer -= dt;
        if (gs->swing_timer < 0.0f) gs->swing_timer = 0.0f;
    }
    if (gs->toast_timer > 0.0f) {
        gs->toast_timer -= dt;
    }
    for (int i = 0; i < MAX_VFX_PARTICLES; i++) {
        if (gs->vfx[i].life > 0.0f) {
            gs->vfx[i].life -= dt;
            gs->vfx[i].x += gs->vfx[i].vx * dt;
            gs->vfx[i].y += gs->vfx[i].vy * dt;
            gs->vfx[i].z += gs->vfx[i].vz * dt;
            gs->vfx[i].vy -= 6.0f * dt;
        }
    }
    gs->ticker_x -= dt * 65.0f;
    if (gs->ticker_x < -900.0f) gs->ticker_x = SCR_W;
}

void gfx_draw_rect(float x, float y, float w, float h, uint64_t color) {
    gsKit_prim_sprite(s_gs, x, y, x + w, y + h, 1, color);
}

void gfx_draw_rect_border(float x, float y, float w, float h, uint64_t fill, uint64_t border) {
    gfx_draw_rect(x, y, w, h, fill);
    gfx_draw_line(x, y, x + w, y, border);
    gfx_draw_line(x, y + h, x + w, y + h, border);
    gfx_draw_line(x, y, x, y + h, border);
    gfx_draw_line(x + w, y, x + w, y + h, border);
}

void gfx_draw_line(float x1, float y1, float x2, float y2, uint64_t color) {
    gsKit_prim_line(s_gs, x1, y1, x2, y2, 1, color);
}

void gfx_draw_text(float x, float y, const char *str, uint64_t color) {
    gsKit_fontm_print_scaled(s_gs, s_font, x, y, 1, 0.50f, color, str);
}

void gfx_draw_text_scaled(float x, float y, float scale, const char *str, uint64_t color) {
    gsKit_fontm_print_scaled(s_gs, s_font, x, y, 1, scale, color, str);
}

/* Colored PlayStation DualShock 2 glyph pill */
static void draw_ps_btn(float x, float y, const char *glyph, uint64_t col) {
    gfx_draw_rect(x, y, 16, 16, col);
    gfx_draw_text_scaled(x + 3, y + 1, 0.42f, glyph, rgba(255, 255, 255, 0x80));
}

void gfx_begin_frame(const GameWorld *w, const GfxState *gs) {
    RGB top = get_sky_top(w);
    RGB hor = get_sky_horizon(w);

    gsKit_clear(s_gs, rgba(top.r, top.g, top.b, 0x80));

    /* Sky gradient quad */
    uint64_t ct = rgba(top.r, top.g, top.b, 0x80);
    uint64_t ch = rgba(hor.r, hor.g, hor.b, 0x80);
    quad_g(0, 0, SCR_W, 0, SCR_W, SCR_H * 0.62f, 0, SCR_H * 0.62f, ct, ct, ch, ch);

    /* Stars at night */
    if (w->hour >= 20 || w->hour < 6) {
        for (int i = 0; i < 28; i++) {
            float sx = (float)((i * 97 + 31) % 620) + 10.0f;
            float sy = (float)((i * 53 + 17) % 130) + 8.0f;
            float tw = 0.5f + 0.5f * sinf(gs->time * 2.5f + (float)i);
            int br = (int)(160 + 95 * tw);
            gfx_draw_rect(sx, sy, 2, 2, rgba(br, br, 255, 0x70));
        }
    }

    /* Sun / Moon disc */
    float sun_x = 120.0f + ((float)(w->hour - 6) / 16.0f) * 400.0f;
    float sun_y = 92.0f - sinf(((float)(w->hour - 6) / 16.0f) * 3.14159f) * 52.0f;
    if (w->hour >= 20 || w->hour < 6) {
        gfx_draw_rect(490, 48, 22, 22, rgba(235, 240, 255, 0x80));
        gfx_draw_rect(496, 46, 16, 18, rgba(top.r, top.g, top.b, 0x80));
    } else if (w->weather != WEATHER_STORM) {
        gfx_draw_rect(sun_x - 18, sun_y - 18, 36, 36, rgba(255, 232, 145, 0x26));
        gfx_draw_rect(sun_x - 11, sun_y - 11, 22, 22, rgba(255, 242, 175, 0x80));
    }

    /* Drifting low-poly clouds */
    int cloud_alpha = (w->weather == WEATHER_SUNNY) ? 0x38 : 0x55;
    int cloud_col = (w->weather == WEATHER_STORM) ? 95 : 235;
    for (int i = 0; i < 5; i++) {
        float cx = fmodf((float)(i * 155) + gs->time * (6.0f + i * 2.0f), SCR_W + 140.0f) - 70.0f;
        float cy = 34.0f + (float)((i * 23) % 52);
        uint64_t cc = rgba(cloud_col, cloud_col, cloud_col + 10, cloud_alpha);
        gfx_draw_rect(cx, cy, 62, 14, cc);
        gfx_draw_rect(cx + 12, cy - 10, 36, 12, cc);
    }

    /* Distant mountain range silhouettes (depth parallax) */
    float amb = get_ambient(w);
    uint64_t m_far  = shade_rgb(hor.r * 0.65f, hor.g * 0.72f, hor.b * 0.85f, amb + 0.15f, 0x80);
    uint64_t m_near = shade_rgb(76, 118, 86, amb * 0.85f, 0x80);
    if (w->season == SEASON_AUTUMN) m_near = shade_rgb(138, 96, 68, amb * 0.85f, 0x80);
    if (w->season == SEASON_WINTER) m_near = shade_rgb(168, 186, 206, amb * 0.90f, 0x80);

    tri_g(-20, 260, 120, 128, 280, 260, m_far, m_far, m_far);
    tri_g(160, 260, 330, 112, 510, 260, m_far, m_far, m_far);
    tri_g(380, 260, 560, 136, 680, 260, m_far, m_far, m_far);

    tri_g(-40, 280, 90, 178, 240, 280, m_near, m_near, m_near);
    tri_g(190, 280, 370, 168, 560, 280, m_near, m_near, m_near);
    tri_g(430, 280, 595, 182, 700, 280, m_near, m_near, m_near);
}

/* Tree model (seasonal foliage) */
static void draw_tree(float x, float z, int kind, const GameWorld *w, const GfxState *gs, float amb) {
    float sway = sinf(gs->time * 1.8f + x * 0.9f + z * 0.5f) * 0.06f;
    /* Shadow */
    quad3(x - 0.35f, 0.01f, z - 0.35f, x + 0.45f, 0.01f, z - 0.35f,
          x + 0.45f, 0.01f, z + 0.45f, x - 0.35f, 0.01f, z + 0.45f,
          rgba(12, 22, 12, 0x2A), gs);
    /* Trunk */
    draw_box3(x - 0.12f, 0.0f, z - 0.12f, 0.24f, 0.85f, 0.24f, 118, 82, 52, amb, gs);

    int fr = 58, fg = 138, fb = 62;
    if (kind == 1) {
        if (w->season == SEASON_SPRING) { fr = 236; fg = 152; fb = 178; } /* cherry blossom */
        else if (w->season == SEASON_SUMMER) { fr = 64; fg = 156; fb = 58; }
        else if (w->season == SEASON_AUTUMN) { fr = 218; fg = 114; fb = 42; }
        else { fr = 214; fg = 228; fb = 240; } /* snow cap */
        draw_box3(x - 0.48f + sway, 0.72f, z - 0.48f, 0.96f, 0.65f, 0.96f, fr, fg, fb, amb, gs);
        draw_box3(x - 0.32f + sway * 1.4f, 1.25f, z - 0.32f, 0.64f, 0.45f, 0.64f, fr + 14, fg + 14, fb + 10, amb, gs);
    } else {
        if (w->season == SEASON_WINTER) { fr = 198; fg = 216; fb = 228; }
        else { fr = 40; fg = 112; fb = 56; }
        V2 apex = proj(x + sway * 1.5f, 2.05f, z, gs);
        V2 b1 = proj(x - 0.50f, 0.75f, z + 0.50f, gs);
        V2 b2 = proj(x + 0.50f, 0.75f, z + 0.50f, gs);
        V2 b3 = proj(x + 0.50f, 0.75f, z - 0.50f, gs);
        tri_g(apex.x, apex.y, b1.x, b1.y, b2.x, b2.y,
              shade_rgb(fr + 20, fg + 24, fb + 12, amb, 0x80),
              shade_rgb(fr, fg, fb, amb * 0.85f, 0x80),
              shade_rgb(fr, fg, fb, amb * 0.70f, 0x80));
        tri_g(apex.x, apex.y, b2.x, b2.y, b3.x, b3.y,
              shade_rgb(fr + 10, fg + 12, fb + 8, amb, 0x80),
              shade_rgb(fr, fg, fb, amb * 0.70f, 0x80),
              shade_rgb(fr, fg, fb, amb * 0.52f, 0x80));
    }
}

/* Farmhouse + Barn + Silo + Windmill */
static void draw_buildings(const GameWorld *w, const GfxState *gs, float amb) {
    int night = (w->hour >= 18 || w->hour < 7);

    /* Farmhouse (back-left) */
    float hx = 0.2f, hz = -2.2f;
    draw_box3(hx, 0.0f, hz, 2.2f, 0.3f, 1.6f, 130, 126, 118, amb, gs);          /* stone foundation */
    draw_box3(hx + 0.05f, 0.3f, hz + 0.05f, 2.1f, 1.3f, 1.5f, 224, 206, 174, amb, gs); /* cream walls */
    /* Pitched terracotta roof */
    uint64_t roof_f = shade_rgb(176, 68, 48, amb * 1.05f, 0x80);
    uint64_t roof_s = shade_rgb(138, 48, 34, amb * 0.82f, 0x80);
    quad3(hx - 0.15f, 1.55f, hz + 1.68f, hx + 2.35f, 1.55f, hz + 1.68f,
          hx + 2.35f, 2.45f, hz + 0.80f, hx - 0.15f, 2.45f, hz + 0.80f, roof_f, gs);
    tri3(hx + 2.25f, 1.55f, hz + 0.0f, hx + 2.25f, 1.55f, hz + 1.6f,
         hx + 2.25f, 2.42f, hz + 0.8f, roof_s, gs);
    /* Glowing window & door */
    uint64_t win_col = night ? rgba(255, 224, 120, 0x80) : rgba(110, 168, 212, 0x80);
    quad3(hx + 0.35f, 0.72f, hz + 1.57f, hx + 0.75f, 0.72f, hz + 1.57f,
          hx + 0.75f, 1.15f, hz + 1.57f, hx + 0.35f, 1.15f, hz + 1.57f, win_col, gs);
    quad3(hx + 1.45f, 0.72f, hz + 1.57f, hx + 1.85f, 0.72f, hz + 1.57f,
          hx + 1.85f, 1.15f, hz + 1.57f, hx + 1.45f, 1.15f, hz + 1.57f, win_col, gs);
    quad3(hx + 0.96f, 0.30f, hz + 1.57f, hx + 1.32f, 0.30f, hz + 1.57f,
          hx + 1.32f, 1.10f, hz + 1.57f, hx + 0.96f, 1.10f, hz + 1.57f,
          shade_rgb(108, 66, 38, amb, 0x80), gs);
    /* Chimney + animated smoke puffs */
    draw_box3(hx + 0.3f, 2.0f, hz + 0.4f, 0.32f, 0.85f, 0.32f, 148, 86, 72, amb, gs);
    for (int i = 0; i < 4; i++) {
        float t = fmodf(gs->time * 0.55f + (float)i * 0.25f, 1.0f);
        V2 sp = proj(hx + 0.46f + t * 0.45f, 2.95f + t * 1.4f, hz + 0.56f, gs);
        float sz = 6.0f + t * 10.0f;
        gfx_draw_rect(sp.x - sz * 0.5f, sp.y - sz * 0.5f, sz, sz, rgba(225, 225, 232, (int)((1.0f - t) * 70)));
    }

    /* Red Barn (back-center) */
    float bx = 3.8f, bz = -2.4f;
    draw_box3(bx, 0.0f, bz, 2.4f, 1.6f, 1.8f, 168, 48, 42, amb, gs);
    quad3(bx - 0.12f, 1.55f, bz + 1.92f, bx + 2.52f, 1.55f, bz + 1.92f,
          bx + 2.52f, 2.55f, bz + 0.90f, bx - 0.12f, 2.55f, bz + 0.90f,
          shade_rgb(92, 62, 48, amb, 0x80), gs);
    /* Barn double door */
    quad3(bx + 0.72f, 0.05f, bz + 1.82f, bx + 1.68f, 0.05f, bz + 1.82f,
          bx + 1.68f, 1.15f, bz + 1.82f, bx + 0.72f, 1.15f, bz + 1.82f,
          shade_rgb(132, 34, 30, amb, 0x80), gs);
    V2 d1 = proj(bx + 0.72f, 0.05f, bz + 1.83f, gs);
    V2 d2 = proj(bx + 1.68f, 1.15f, bz + 1.83f, gs);
    V2 d3 = proj(bx + 1.68f, 0.05f, bz + 1.83f, gs);
    V2 d4 = proj(bx + 0.72f, 1.15f, bz + 1.83f, gs);
    uint64_t trim = shade_rgb(236, 228, 210, amb, 0x80);
    gfx_draw_line(d1.x, d1.y, d2.x, d2.y, trim);
    gfx_draw_line(d3.x, d3.y, d4.x, d4.y, trim);

    /* Grain Silo */
    draw_box3(6.6f, 0.0f, -2.1f, 0.95f, 2.8f, 0.95f, 186, 192, 198, amb, gs);
    draw_box3(6.55f, 2.8f, -2.15f, 1.05f, 0.35f, 1.05f, 128, 136, 148, amb, gs);

    /* Windmill (rotating sails) */
    float wx = 8.4f, wz = -1.6f;
    draw_box3(wx - 0.38f, 0.0f, wz - 0.38f, 0.76f, 2.5f, 0.76f, 214, 196, 166, amb, gs);
    draw_box3(wx - 0.44f, 2.5f, wz - 0.44f, 0.88f, 0.35f, 0.88f, 148, 62, 46, amb, gs);
    V2 hub = proj(wx, 2.25f, wz + 0.45f, gs);
    float spin = gs->time * (w->weather == WEATHER_STORM ? 3.4f : 1.0f);
    for (int i = 0; i < 4; i++) {
        float ang = spin + i * 1.570796f;
        float ca = cosf(ang), sa = sinf(ang);
        float tx = hub.x + ca * 42.0f * gs->cam_zoom;
        float ty = hub.y + sa * 42.0f * gs->cam_zoom;
        gfx_draw_line(hub.x, hub.y, tx, ty, shade_rgb(122, 82, 48, amb, 0x80));
        float px = -sa * 8.0f * gs->cam_zoom;
        float py =  ca * 8.0f * gs->cam_zoom;
        quad_g(hub.x + ca * 10.0f, hub.y + sa * 10.0f,
               tx, ty, tx + px, ty + py,
               hub.x + ca * 10.0f + px, hub.y + sa * 10.0f + py,
               shade_rgb(242, 232, 206, amb, 0x80), shade_rgb(225, 212, 182, amb, 0x80),
               shade_rgb(218, 205, 175, amb, 0x80), shade_rgb(235, 224, 196, amb, 0x80));
    }
    gfx_draw_rect(hub.x - 3, hub.y - 3, 6, 6, shade_rgb(80, 52, 32, amb, 0x80));
}

/* Crop 3D visual by growth stage & crop family */
static void draw_crop3(const FarmPlot *p, int x, int z, const GfxState *gs, float amb) {
    float cx = (float)x + 0.5f;
    float cz = (float)z + 0.5f;
    float sway = sinf(gs->time * 2.6f + x * 0.7f + z * 0.9f) * 0.04f;
    int s = p->growth_stage;

    if (p->diseased) {
        draw_box3(cx - 0.16f, 0.08f, cz - 0.16f, 0.32f, 0.28f + s * 0.05f, 0.32f, 152, 74, 58, amb, gs);
        return;
    }

    if (s == 0) {
        /* Freshly planted seed mounds */
        for (int i = -1; i <= 1; i++) {
            draw_box3(cx + i * 0.20f - 0.05f, 0.06f, cz - 0.05f, 0.10f, 0.06f, 0.10f, 196, 166, 102, amb, gs);
        }
        return;
    }

    int cr = 88, cg = 186, cb = 68;
    int cid = p->crop_id;
    if (s >= 4) {
        if (cid == 0 || cid == 8 || cid == 4)      { cr = 238; cg = 196; cb = 62; }  /* Wheat/Barley/Sunflower */
        else if (cid == 1)                          { cr = 232; cg = 188; cb = 52; }  /* Corn */
        else if (cid == 2 || cid == 11 || cid == 14){ cr = 224; cg = 58;  cb = 52; }  /* Tomato/Berry/Pepper */
        else if (cid == 7)                          { cr = 234; cg = 128; cb = 36; }  /* Pumpkin */
        else if (cid == 12)                         { cr = 56;  cg = 158; cb = 74; }  /* Watermelon */
        else if (cid == 16)                         { cr = 132; cg = 62;  cb = 172; } /* Grapes */
        else if (cid == 18)                         { cr = 112; cg = 68;  cb = 46; }  /* Coffee */
        else                                        { cr = 136; cg = 212; cb = 82; }
    }

    float h = 0.14f + s * 0.14f;
    float w = 0.18f + s * 0.09f;
    draw_box3(cx - w * 0.5f + sway * 0.5f, 0.06f, cz - w * 0.5f, w, h, w,
              s >= 4 ? cr : 76, s >= 4 ? cg : 168, s >= 4 ? cb : 62, amb, gs);

    if (s >= 3) {
        /* Shimmering ripe top / fruit cluster */
        draw_box3(cx - 0.14f + sway, 0.06f + h, cz - 0.14f, 0.28f, 0.22f, 0.28f, cr, cg, cb, amb, gs);
        if (s >= 4) {
            float pulse = 0.5f + 0.5f * sinf(gs->time * 5.0f + x + z);
            V2 sp = proj(cx, 0.25f + h + pulse * 0.10f, cz, gs);
            gfx_draw_rect(sp.x - 2, sp.y - 2, 4, 4, rgba(255, 245, 160, (int)(45 + pulse * 60)));
        }
    }
}

/* Animated low-poly farmer character */
static void draw_farmer(const GfxState *gs, float amb) {
    float x = gs->player_vx + 0.5f;
    float z = gs->player_vz + 0.5f;
    float bob = fabsf(sinf(gs->walk_phase)) * 0.10f;
    float swing = gs->swing_timer > 0.0f ? sinf(gs->swing_timer * 18.0f) * 0.35f : 0.0f;

    /* Ground drop shadow */
    quad3(x - 0.28f, 0.07f, z - 0.28f, x + 0.28f, 0.07f, z - 0.28f,
          x + 0.28f, 0.07f, z + 0.28f, x - 0.28f, 0.07f, z + 0.28f,
          rgba(0, 0, 0, 0x36), gs);

    /* Boots */
    draw_box3(x - 0.16f, 0.06f, z - 0.10f, 0.13f, 0.18f, 0.20f, 78, 52, 34, amb, gs);
    draw_box3(x + 0.03f, 0.06f, z - 0.10f, 0.13f, 0.18f, 0.20f, 78, 52, 34, amb, gs);
    /* Blue overalls torso */
    draw_box3(x - 0.20f, 0.24f + bob, z - 0.16f, 0.40f, 0.48f, 0.32f, 52, 102, 186, amb, gs);
    /* Head */
    draw_box3(x - 0.16f, 0.72f + bob, z - 0.16f, 0.32f, 0.30f, 0.32f, 242, 198, 158, amb, gs);
    /* Wide-brim straw hat */
    draw_box3(x - 0.28f, 0.98f + bob, z - 0.28f, 0.56f, 0.08f, 0.56f, 232, 192, 86, amb, gs);
    draw_box3(x - 0.16f, 1.06f + bob, z - 0.16f, 0.32f, 0.16f, 0.32f, 212, 168, 62, amb, gs);
    /* Tool swing indicator */
    if (gs->swing_timer > 0.0f) {
        draw_box3(x + 0.22f, 0.38f + bob + swing * 0.4f, z + 0.12f, 0.10f, 0.45f, 0.10f, 190, 196, 205, amb, gs);
    }
}

void gfx_render_world_3d(const GameWorld *w, const GfxState *gs, int show_cursor) {
    float amb = get_ambient(w);

    /* Terrain island base & soil strata */
    int gr = 74, gg = 138, gb = 62;
    if (w->season == SEASON_AUTUMN) { gr = 138; gg = 114; gb = 58; }
    else if (w->season == SEASON_WINTER) { gr = 204; gg = 216; gb = 228; }
    else if (w->season == SEASON_SUMMER) { gr = 68; gg = 148; gb = 58; }

    /* Soil cliff edges under the island */
    quad3(-2.6f, -0.7f, FARM_H + 1.0f, FARM_W + 1.2f, -0.7f, FARM_H + 1.0f,
          FARM_W + 1.2f, 0.0f, FARM_H + 1.0f, -2.6f, 0.0f, FARM_H + 1.0f,
          shade_rgb(104, 72, 46, amb * 0.78f, 0x80), gs);
    quad3(FARM_W + 1.2f, -0.7f, -3.2f, FARM_W + 1.2f, -0.7f, FARM_H + 1.0f,
          FARM_W + 1.2f, 0.0f, FARM_H + 1.0f, FARM_W + 1.2f, 0.0f, -3.2f,
          shade_rgb(82, 56, 36, amb * 0.62f, 0x80), gs);

    /* Grass platform */
    quad3(-2.6f, 0.0f, -3.2f, FARM_W + 1.2f, 0.0f, -3.2f,
          FARM_W + 1.2f, 0.0f, FARM_H + 1.0f, -2.6f, 0.0f, FARM_H + 1.0f,
          shade_rgb(gr, gg, gb, amb, 0x80), gs);

    /* Flowing River along left bank */
    float wave = sinf(gs->time * 3.0f) * 0.05f;
    quad3(-2.6f, 0.02f, -3.2f, -1.0f, 0.02f, -3.2f,
          -1.0f, 0.02f, FARM_H + 1.0f, -2.6f, 0.02f, FARM_H + 1.0f,
          shade_rgb(56, 132, 206, amb * 0.95f, 0x72), gs);
    for (int i = 0; i < 6; i++) {
        float rz = -2.4f + fmodf((float)i * 2.0f + gs->time * 1.1f, 11.0f);
        quad3(-2.2f + wave, 0.03f, rz, -1.4f + wave, 0.03f, rz,
              -1.4f + wave, 0.03f, rz + 0.16f, -2.2f + wave, 0.03f, rz + 0.16f,
              rgba(195, 232, 255, 0x40), gs);
    }

    /* Background buildings & trees (painter order: back first) */
    draw_tree(-0.4f, -2.4f, 0, w, gs, amb);
    draw_tree(2.9f, -2.5f, 1, w, gs, amb);
    draw_buildings(w, gs, amb);
    draw_tree(9.6f, -2.3f, 0, w, gs, amb);
    draw_tree(10.1f, 1.5f, 1, w, gs, amb);

    /* Split-rail fence behind farm plots */
    for (int x = 0; x <= FARM_W; x += 2) {
        draw_box3((float)x - 0.06f, 0.0f, -0.35f, 0.12f, 0.45f, 0.12f, 126, 86, 52, amb, gs);
    }
    draw_box3(0.0f, 0.28f, -0.32f, (float)FARM_W, 0.07f, 0.07f, 146, 102, 64, amb, gs);

    /* Farm plots (painter order back-to-front) */
    for (int z = 0; z < FARM_H; z++) {
        for (int x = 0; x < FARM_W; x++) {
            const FarmPlot *p = &w->farm.plots[z][x];
            int tr = gr + ((x + z) % 2) * 5;
            int tg = gg + ((x + z) % 2) * 5;
            int tb = gb + ((x + z) % 2) * 3;
            float h = 0.04f;

            if (p->tilled)  { tr = 136; tg = 92;  tb = 56;  h = 0.07f; }
            if (p->watered) { tr = 88;  tg = 58;  tb = 36;  h = 0.07f; }
            if (p->weeds)   { tr = 48;  tg = 96;  tb = 44;  h = 0.06f; }

            draw_box3((float)x + 0.04f, 0.0f, (float)z + 0.04f, 0.92f, h, 0.92f, tr, tg, tb, amb, gs);

            if (p->tilled && !p->weeds) {
                /* Subtle furrow ridges */
                uint64_t fur = shade_rgb(tr - 22, tg - 16, tb - 10, amb, 0x80);
                quad3((float)x + 0.12f, h + 0.01f, (float)z + 0.28f,
                      (float)x + 0.88f, h + 0.01f, (float)z + 0.28f,
                      (float)x + 0.88f, h + 0.01f, (float)z + 0.36f,
                      (float)x + 0.12f, h + 0.01f, (float)z + 0.36f, fur, gs);
                quad3((float)x + 0.12f, h + 0.01f, (float)z + 0.64f,
                      (float)x + 0.88f, h + 0.01f, (float)z + 0.64f,
                      (float)x + 0.88f, h + 0.01f, (float)z + 0.72f,
                      (float)x + 0.12f, h + 0.01f, (float)z + 0.72f, fur, gs);
            }

            if (p->crop_id >= 0) {
                draw_crop3(p, x, z, gs, amb);
            }

            /* Selection cursor highlight */
            if (show_cursor && x == w->player.cursor_x && z == w->player.cursor_y) {
                float pulse = 0.55f + 0.45f * sinf(gs->time * 6.0f);
                uint64_t hc = rgba(255, 224, 78, (int)(55 + pulse * 55));
                quad3((float)x, h + 0.02f, (float)z,
                      (float)x + 1.0f, h + 0.02f, (float)z,
                      (float)x + 1.0f, h + 0.02f, (float)z + 1.0f,
                      (float)x, h + 0.02f, (float)z + 1.0f, hc, gs);
            }

            /* Draw farmer on matching depth row */
            if ((int)(gs->player_vz + 0.5f) == z && (int)(gs->player_vx + 0.5f) == x) {
                draw_farmer(gs, amb);
            }
        }
    }

    /* Foreground trees */
    draw_tree(-0.6f, FARM_H + 0.3f, 1, w, gs, amb);
    draw_tree(FARM_W + 0.4f, FARM_H + 0.2f, 0, w, gs, amb);

    /* Wooden bridge across the river */
    draw_box3(-2.75f, 0.14f, 3.2f, 1.95f, 0.12f, 1.2f, 146, 104, 62, amb, gs);
    draw_box3(-2.75f, 0.26f, 3.2f, 1.95f, 0.18f, 0.08f, 122, 82, 46, amb, gs);
    draw_box3(-2.75f, 0.26f, 4.32f, 1.95f, 0.18f, 0.08f, 122, 82, 46, amb, gs);

    /* Hay bales beside the barn */
    draw_box3(3.1f, 0.0f, -0.9f, 0.65f, 0.42f, 0.45f, 224, 192, 92, amb, gs);
    draw_box3(3.25f, 0.42f, -0.85f, 0.55f, 0.36f, 0.40f, 212, 178, 76, amb, gs);

    /* Glowing lantern post by the path */
    draw_box3(-0.35f, 0.0f, 3.55f, 0.12f, 1.45f, 0.12f, 92, 68, 46, amb, gs);
    draw_box3(-0.42f, 1.38f, 3.48f, 0.26f, 0.24f, 0.26f, 255, 224, 118, 1.0f, gs);
    if (w->hour >= 18 || w->hour < 7) {
        V2 lp = proj(-0.29f, 1.48f, 3.61f, gs);
        gfx_draw_rect(lp.x - 18, lp.y - 18, 36, 36, rgba(255, 218, 110, 0x24));
    }

    /* Wildlife: roaming farm sheep near barn */
    {
        float sx = 5.4f + sinf(gs->time * 0.45f) * 1.1f;
        float sz = -0.85f + cosf(gs->time * 0.32f) * 0.25f;
        float sbob = fabsf(sinf(gs->time * 3.2f)) * 0.04f;
        draw_box3(sx, 0.18f + sbob, sz, 0.52f, 0.34f, 0.34f, 240, 238, 228, amb, gs);
        draw_box3(sx + 0.42f, 0.28f + sbob, sz + 0.06f, 0.22f, 0.22f, 0.22f, 68, 62, 58, amb, gs);
    }

    /* Wildlife: gliding birds in the sky */
    for (int i = 0; i < 3; i++) {
        float bx = fmodf((float)(i * 210) + gs->time * (28.0f + i * 6.0f), SCR_W + 60.0f) - 30.0f;
        float by = 68.0f + (float)(i * 22) + sinf(gs->time * 3.0f + i) * 6.0f;
        float flap = sinf(gs->time * 10.0f + i) * 4.0f;
        uint64_t bc = rgba(48, 52, 62, 0x78);
        gfx_draw_line(bx - 6, by + flap, bx, by, bc);
        gfx_draw_line(bx, by, bx + 6, by + flap, bc);
    }

    /* Burst VFX particles (soil, water, harvest sparkles, gold coins) */
    for (int i = 0; i < MAX_VFX_PARTICLES; i++) {
        const VfxParticle *pt = &gs->vfx[i];
        if (pt->life > 0.0f) {
            V2 sp = proj(pt->x, pt->y, pt->z, gs);
            uint64_t pc = rgba(255, 224, 90, 0x78);
            if (pt->kind == 0) pc = rgba(146, 98, 58, 0x78);
            else if (pt->kind == 1) pc = rgba(92, 188, 255, 0x78);
            else if (pt->kind == 3) pc = rgba(255, 212, 48, 0x80);
            gfx_draw_rect(sp.x - 2.5f, sp.y - 2.5f, 5, 5, pc);
        }
    }

    /* Dynamic Weather Particles */
    if (w->weather == WEATHER_RAIN || w->weather == WEATHER_STORM) {
        uint64_t rc = rgba(185, 218, 255, 0x48);
        for (int i = 0; i < 42; i++) {
            float rx = fmodf((float)(i * 73) - gs->time * 180.0f, SCR_W + 80.0f);
            if (rx < 0) rx += SCR_W + 80.0f;
            float ry = fmodf((float)(i * 41) + gs->time * 360.0f, SCR_H);
            gfx_draw_line(rx, ry, rx - 8.0f, ry + 18.0f, rc);
        }
        /* Occasional storm lightning flash */
        if (w->weather == WEATHER_STORM && fmodf(gs->time, 6.5f) < 0.09f) {
            gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(240, 248, 255, 0x3A));
        }
    } else if (w->weather == WEATHER_SNOW || w->season == SEASON_WINTER) {
        uint64_t sc = rgba(245, 250, 255, 0x62);
        for (int i = 0; i < 36; i++) {
            float sx = fmodf((float)(i * 67) + sinf(gs->time + i) * 18.0f, SCR_W);
            float sy = fmodf((float)(i * 37) + gs->time * (28.0f + (i % 5) * 6.0f), SCR_H);
            gfx_draw_rect(sx, sy, 3, 3, sc);
        }
    } else if (w->hour >= 20) {
        /* Night fireflies */
        for (int i = 0; i < 12; i++) {
            float fx = 90.0f + (float)((i * 59) % 460) + sinf(gs->time * 1.6f + i) * 14.0f;
            float fy = 180.0f + (float)((i * 37) % 190) + cosf(gs->time * 1.9f + i) * 10.0f;
            gfx_draw_rect(fx, fy, 3, 3, rgba(255, 242, 120, 0x55));
        }
    }
}

void gfx_render_title(const GameWorld *w, const GfxState *gs, int menu_idx, int difficulty) {
    static const char *diff_names[3] = { "EASY ($1200)", "NORMAL ($650)", "TYCOON ($350 + DEBT)" };
    /* Live animated 3D farm runs behind the title! */
    gfx_render_world_3d(w, gs, 0);
    gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(10, 16, 22, 0x2C));

    uint64_t gold   = rgba(255, 214, 86, 0x80);
    uint64_t shadow = rgba(20, 14, 8, 0x80);
    uint64_t white  = rgba(245, 245, 240, 0x80);
    uint64_t dim    = rgba(175, 185, 195, 0x80);

    /* Title emblem with drop shadow */
    gfx_draw_text_scaled(132, 66, 1.15f, "HARVEST & HAVOC", shadow);
    gfx_draw_text_scaled(128, 62, 1.15f, "HARVEST & HAVOC", gold);
    gfx_draw_text_scaled(168, 114, 0.48f, "PLAYSTATION 2  •  ECONOMIC FARMING SIM", white);

    /* Sleek PS2 glass menu box */
    gfx_draw_rect_border(184, 200, 272, 164, rgba(14, 20, 28, 0x62), rgba(245, 208, 92, 0x64));
    gfx_draw_text_scaled(218, 218, 0.56f, menu_idx == 0 ? ">  NEW GAME" : "   NEW GAME",
                         menu_idx == 0 ? gold : dim);
    gfx_draw_text_scaled(218, 250, 0.56f, menu_idx == 1 ? ">  CONTINUE" : "   CONTINUE",
                         menu_idx == 1 ? gold : dim);
    gfx_draw_text_scaled(218, 282, 0.56f, menu_idx == 2 ? ">  MARKET DEMO" : "   MARKET DEMO",
                         menu_idx == 2 ? gold : dim);
    gfx_draw_text_scaled(204, 324, 0.43f, diff_names[difficulty % 3], rgba(110, 232, 148, 0x80));

    /* Footer */
    gfx_draw_rect(0, 410, SCR_W, 38, rgba(12, 16, 22, 0x58));
    draw_ps_btn(160, 421, "X", rgba(58, 118, 224, 0x80));
    gfx_draw_text(182, 421, "Start", white);
    gfx_draw_text(256, 421, "L/R: Difficulty   U/D: Select", dim);
}

void gfx_render_hud(const GameWorld *w, const GfxState *gs) {
    uint64_t white  = rgba(245, 245, 242, 0x80);
    uint64_t gold   = rgba(255, 216, 88, 0x80);
    uint64_t green  = rgba(96, 232, 132, 0x80);
    uint64_t red    = rgba(242, 102, 92, 0x80);
    char buf[128];

    /* Top-left date/season/weather glass pill */
    gfx_draw_rect_border(12, 10, 264, 52, rgba(14, 20, 28, 0x58), rgba(255, 216, 88, 0x48));
    snprintf(buf, sizeof(buf), "Y%u  %s  Day %u   %02u:00",
             w->year, g_season_names[w->season], w->day, w->hour);
    gfx_draw_text_scaled(22, 16, 0.48f, buf, gold);
    snprintf(buf, sizeof(buf), "Weather: %s   Energy: %u%%", g_weather_names[w->weather], w->player.energy);
    gfx_draw_text_scaled(22, 36, 0.44f, buf, white);

    /* Top-right cash & Harvest Index pill */
    float hdelta = w->econ.harvest_index - w->econ.harvest_index_prev;
    gfx_draw_rect_border(396, 10, 232, 52, rgba(14, 20, 28, 0x58), rgba(110, 224, 150, 0x48));
    snprintf(buf, sizeof(buf), "$%.0f", w->player.cash);
    gfx_draw_text_scaled(408, 15, 0.56f, buf, green);
    snprintf(buf, sizeof(buf), "H-IDX %.0f (%s%.1f)",
             w->econ.harvest_index, hdelta >= 0.0f ? "+" : "", hdelta);
    gfx_draw_text_scaled(408, 38, 0.43f, buf, hdelta >= 0.0f ? green : red);

    /* Bottom-left active tool & seed card */
    gfx_draw_rect_border(12, 376, 284, 60, rgba(14, 20, 28, 0x5C), rgba(220, 228, 240, 0x40));
    snprintf(buf, sizeof(buf), "TOOL: %s", g_tool_names[w->player.active_tool]);
    gfx_draw_text_scaled(22, 384, 0.50f, buf, gold);
    snprintf(buf, sizeof(buf), "SEED: %s  (x%u)   Crop: x%u",
             g_crops[w->player.selected_seed].name,
             w->player.seeds[w->player.selected_seed],
             w->player.crops[w->player.selected_seed]);
    gfx_draw_text_scaled(22, 408, 0.44f, buf, white);

    /* Bottom-right DualShock 2 button legend */
    gfx_draw_rect_border(308, 376, 320, 60, rgba(14, 20, 28, 0x5C), rgba(220, 228, 240, 0x40));
    draw_ps_btn(320, 384, "X", rgba(58, 118, 224, 0x80)); gfx_draw_text_scaled(340, 385, 0.42f, "Use", white);
    draw_ps_btn(386, 384, "O", rgba(220, 68, 68, 0x80));  gfx_draw_text_scaled(406, 385, 0.42f, "Seed", white);
    draw_ps_btn(462, 384, "S", rgba(208, 86, 178, 0x80)); gfx_draw_text_scaled(482, 385, 0.42f, "Tool", white);
    draw_ps_btn(542, 384, "T", rgba(62, 186, 112, 0x80)); gfx_draw_text_scaled(562, 385, 0.42f, "Mkt", white);

    gfx_draw_text_scaled(320, 410, 0.41f, "L1/R1:Cam   L2:Map   Sel:Sleep   Start:Menu", rgba(190, 200, 212, 0x80));

    /* Floating toast notification */
    if (gs->toast_timer > 0.0f) {
        uint64_t tc = gs->toast_kind == 1 ? green : (gs->toast_kind == 2 ? gold : white);
        gfx_draw_rect_border(200, 74, 240, 28, rgba(12, 18, 26, 0x6A), tc);
        gfx_draw_text_scaled(214, 79, 0.46f, gs->toast_msg, tc);
    }
}

void gfx_render_market(const GameWorld *w, const GfxState *gs, int selected_crop) {
    uint64_t white  = rgba(240, 242, 246, 0x80);
    uint64_t gold   = rgba(255, 216, 88, 0x80);
    uint64_t green  = rgba(88, 232, 128, 0x80);
    uint64_t red    = rgba(242, 96, 88, 0x80);
    uint64_t grid   = rgba(52, 68, 86, 0x55);
    char buf[160];

    /* Full dark trading floor backdrop */
    gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(10, 14, 22, 0x7A));
    gfx_draw_rect_border(14, 12, 612, 46, rgba(18, 26, 38, 0x80), rgba(255, 216, 88, 0x60));
    snprintf(buf, sizeof(buf), "HARVEST EXCHANGE   [%s]   CASH: $%.0f",
             g_region_names[w->econ.current_region], w->player.cash);
    gfx_draw_text_scaled(26, 22, 0.56f, buf, gold);

    /* Left crop summary panel */
    const CropMarketState *cm = &w->econ.crops[selected_crop];
    const CropDef *cd = &g_crops[selected_crop];
    float price = economy_get_price(w, selected_crop, w->econ.current_region);
    float trend = economy_crop_trend(w, selected_crop);

    gfx_draw_rect_border(14, 68, 612, 56, rgba(16, 22, 32, 0x7A), rgba(90, 110, 138, 0x55));
    snprintf(buf, sizeof(buf), "%s  %s", cd->name, cd->is_rare ? "[RARE]" : "");
    gfx_draw_text_scaled(26, 76, 0.60f, buf, white);
    snprintf(buf, sizeof(buf), "$%.2f  (%s%.1f%%)", price, trend >= 0.0f ? "+" : "", trend * 100.0f);
    gfx_draw_text_scaled(240, 76, 0.58f, buf, trend >= 0.0f ? green : red);
    snprintf(buf, sizeof(buf), "Seed: $%.2f   Owned: %u   Seeds: %u   Vol: %.0f%%",
             cm->seed_price, w->player.crops[selected_crop], w->player.seeds[selected_crop],
             cm->volatility * 100.0f);
    gfx_draw_text_scaled(26, 102, 0.44f, buf, rgba(196, 208, 222, 0x80));

    /* Price history chart with grid & shaded area */
    float gx = 20.0f, gy = 136.0f, gw = 410.0f, gh = 160.0f;
    gfx_draw_rect_border(gx, gy, gw, gh, rgba(14, 20, 30, 0x80), rgba(90, 112, 140, 0x60));
    for (int i = 1; i < 4; i++) {
        gfx_draw_line(gx, gy + i * (gh / 4.0f), gx + gw, gy + i * (gh / 4.0f), grid);
    }
    for (int i = 1; i < 6; i++) {
        gfx_draw_line(gx + i * (gw / 6.0f), gy, gx + i * (gw / 6.0f), gy + gh, grid);
    }

    float minp = 99999.0f, maxp = 0.0f;
    for (int i = 0; i < PRICE_HISTORY_LEN; i++) {
        float p = cm->history[i];
        if (p < minp) minp = p;
        if (p > maxp) maxp = p;
    }
    if (maxp - minp < 1.0f) maxp = minp + 1.0f;

    uint64_t line_col = trend >= 0.0f ? green : red;
    uint64_t fill_col = trend >= 0.0f ? rgba(62, 196, 104, 0x26) : rgba(212, 68, 62, 0x26);
    for (int i = 1; i < PRICE_HISTORY_LEN; i++) {
        int i0 = (cm->hist_idx + i) % PRICE_HISTORY_LEN;
        int i1 = (cm->hist_idx + i + 1) % PRICE_HISTORY_LEN;
        float x0 = gx + (float)(i - 1) * (gw / (PRICE_HISTORY_LEN - 1));
        float x1 = gx + (float)i * (gw / (PRICE_HISTORY_LEN - 1));
        float y0 = gy + gh - ((cm->history[i0] - minp) / (maxp - minp)) * (gh - 20.0f) - 10.0f;
        float y1 = gy + gh - ((cm->history[i1] - minp) / (maxp - minp)) * (gh - 20.0f) - 10.0f;
        quad_g(x0, y0, x1, y1, x1, gy + gh, x0, gy + gh, fill_col, fill_col, rgba(14, 20, 30, 0x05), rgba(14, 20, 30, 0x05));
        gfx_draw_line(x0, y0, x1, y1, line_col);
    }

    /* Right panel: Supply/Demand + Regional bars */
    gfx_draw_rect_border(442, 136, 184, 160, rgba(16, 22, 32, 0x80), rgba(90, 112, 140, 0x55));
    gfx_draw_text_scaled(454, 144, 0.44f, "SUPPLY / DEMAND", gold);
    float sw = (cm->supply / 250.0f) * 150.0f; if (sw > 156.0f) sw = 156.0f;
    float dw = (cm->demand / 250.0f) * 150.0f; if (dw > 156.0f) dw = 156.0f;
    gfx_draw_rect(454, 166, 156, 12, rgba(32, 40, 52, 0x80));
    gfx_draw_rect(454, 166, sw, 12, rgba(84, 168, 240, 0x80));
    gfx_draw_rect(454, 184, 156, 12, rgba(32, 40, 52, 0x80));
    gfx_draw_rect(454, 184, dw, 12, rgba(240, 178, 72, 0x80));

    gfx_draw_text_scaled(454, 208, 0.44f, "REGIONAL PRICES", gold);
    for (int r = 0; r < NUM_REGIONS; r++) {
        float rp = economy_get_price(w, selected_crop, (RegionId)r);
        snprintf(buf, sizeof(buf), "%-10s $%.0f", g_region_names[r], rp);
        gfx_draw_text_scaled(454, 228 + r * 16, 0.39f, buf, r == (int)w->econ.current_region ? green : white);
    }

    /* Harvest Index gauge */
    gfx_draw_rect_border(20, 308, 606, 44, rgba(16, 22, 32, 0x80), rgba(110, 224, 150, 0x55));
    snprintf(buf, sizeof(buf), "HARVEST INDEX: %.1f / 1000   Forecast (%ud): %s",
             w->econ.harvest_index, w->econ.forecast_days_away,
             g_events[w->econ.next_forecast_event].rumor);
    gfx_draw_text_scaled(32, 314, 0.43f, buf, gold);
    float hw = (w->econ.harvest_index / 1000.0f) * 580.0f;
    gfx_draw_rect(32, 334, 580, 10, rgba(32, 40, 52, 0x80));
    gfx_draw_rect(32, 334, hw, 10, w->econ.harvest_index >= 500.0f ? green : red);

    /* Scrolling Event Ticker */
    gfx_draw_rect(0, 368, SCR_W, 28, rgba(28, 36, 52, 0x80));
    snprintf(buf, sizeof(buf),
             "LIVE TICKER:  H-IDX %.0f  •  %s: $%.1f  •  NEXT EVENT IN %u DAYS: %s  •  CORP PRESSURE: %u%%  •  ",
             w->econ.harvest_index, cd->name, price,
             w->econ.forecast_days_away, g_events[w->econ.next_forecast_event].name,
             w->econ.corp_pressure);
    gfx_draw_text_scaled(gs->ticker_x, 374, 0.44f, buf, gold);

    /* Bottom controls bar */
    gfx_draw_rect(0, 404, SCR_W, 44, rgba(12, 16, 24, 0x80));
    gfx_draw_text_scaled(22, 416, 0.45f,
                         "L1/R1: Crop   Up/Dn: Region   X: Buy Seed   Sq: Sell Crop   Tri: Return",
                         white);
}

void gfx_render_map(const GameWorld *w, const GfxState *gs, int selected_loc) {
    uint64_t white = rgba(242, 242, 240, 0x80);
    uint64_t gold  = rgba(255, 216, 88, 0x80);
    uint64_t green = rgba(96, 232, 132, 0x80);
    char buf[128];

    gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(12, 20, 18, 0x7A));
    gfx_draw_rect_border(20, 18, 600, 412, rgba(16, 24, 28, 0x80), rgba(255, 216, 88, 0x60));
    gfx_draw_text_scaled(36, 28, 0.56f, "VALLEY MAP & NPC DIRECTORY", gold);

    /* Illustrated top-down minimap (right side) */
    gfx_draw_rect_border(312, 62, 290, 224, rgba(44, 86, 52, 0x80), rgba(140, 180, 148, 0x55));
    /* River curve */
    gfx_draw_rect(352, 64, 26, 220, rgba(54, 132, 204, 0x80));
    /* Forest patch */
    gfx_draw_rect(318, 68, 32, 92, rgba(28, 64, 36, 0x80));
    /* Train track */
    gfx_draw_line(314, 198, 600, 198, rgba(152, 132, 108, 0x80));
    /* Location pins */
    for (int i = 0; i < NUM_LOCATIONS; i++) {
        float px = 448.0f + (float)g_locations[i].x * 1.9f;
        float py = 182.0f + (float)g_locations[i].z * 1.6f;
        if (px < 322) px = 322; if (px > 590) px = 590;
        if (py < 74)  py = 74;  if (py > 274) py = 274;
        uint64_t pc = (i == selected_loc) ? gold : (g_locations[i].is_hidden ? rgba(210, 96, 228, 0x80) : white);
        float sz = (i == selected_loc) ? 9.0f : 5.0f;
        gfx_draw_rect(px - sz * 0.5f, py - sz * 0.5f, sz, sz, pc);
    }

    /* Location list (left side) */
    int start = (selected_loc >= 8) ? 8 : 0;
    for (int i = 0; i < 8; i++) {
        int idx = start + i;
        snprintf(buf, sizeof(buf), "%s %s%s",
                 idx == selected_loc ? ">" : " ",
                 g_locations[idx].name,
                 g_locations[idx].is_hidden ? " [?]" : "");
        gfx_draw_text_scaled(36, 68 + i * 26, 0.45f, buf, idx == selected_loc ? gold : white);
    }

    gfx_draw_rect_border(36, 300, 566, 76, rgba(22, 32, 38, 0x80), rgba(110, 224, 150, 0x55));
    gfx_draw_text_scaled(50, 310, 0.52f, g_locations[selected_loc].name, green);
    gfx_draw_text_scaled(50, 338, 0.45f, g_locations[selected_loc].desc, white);
    gfx_draw_text_scaled(36, 396, 0.43f, "U/D: Select   X: Talk to NPC   R1: Bank/Upgrades   O/L2: Close", gold);
}

void gfx_render_bank(const GameWorld *w, int menu_idx) {
    uint64_t white = rgba(242, 242, 240, 0x80);
    uint64_t gold  = rgba(255, 216, 88, 0x80);
    uint64_t green = rgba(96, 232, 132, 0x80);
    uint64_t red   = rgba(242, 98, 88, 0x80);
    char buf[160];

    gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(10, 14, 22, 0x7A));
    gfx_draw_rect_border(56, 38, 528, 372, rgba(16, 22, 34, 0x80), rgba(255, 216, 88, 0x64));
    gfx_draw_text_scaled(80, 54, 0.60f, "VALLEY BANK & EQUIPMENT", gold);

    snprintf(buf, sizeof(buf), "Cash: $%.0f    Debt: $%.0f    Rate: %.1f%%/day",
             w->player.cash, w->player.debt, w->player.bank_interest_rate * 100.0f);
    gfx_draw_text_scaled(80, 92, 0.47f, buf, w->player.debt > 0.0f ? red : green);

    const char *items[6] = {
        "Take $500 Bank Loan",
        "Repay $500 Loan",
        "Upgrade Storage (+1)        - $400",
        "Install Irrigation (+1)     - $750",
        "Unlock Greenhouse           - $1200",
        "Upgrade Tractor (3x/5x Row) - $900"
    };
    for (int i = 0; i < 6; i++) {
        gfx_draw_text_scaled(84, 138 + i * 34, 0.48f, items[i], i == menu_idx ? gold : white);
        if (i == menu_idx) gfx_draw_text_scaled(66, 138 + i * 34, 0.48f, ">", gold);
    }

    snprintf(buf, sizeof(buf), "Owned: Storage Lv.%u   Irrigation Lv.%u   Greenhouse: %s   Tractor Lv.%u",
             w->farm.storage_level, w->farm.irrigation_level,
             w->farm.greenhouse_unlocked ? "YES" : "NO", w->farm.tractor_level);
    gfx_draw_text_scaled(80, 356, 0.40f, buf, green);
    gfx_draw_text_scaled(80, 382, 0.42f, "U/D: Select   X: Confirm   O: Close", gold);
}

void gfx_render_goals(const GameWorld *w) {
    uint64_t white = rgba(242, 242, 240, 0x80);
    uint64_t gold  = rgba(255, 216, 88, 0x80);
    uint64_t green = rgba(96, 232, 132, 0x80);
    char buf[160];

    gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(10, 14, 22, 0x7A));
    gfx_draw_rect_border(56, 38, 528, 372, rgba(16, 24, 28, 0x80), rgba(110, 224, 150, 0x60));
    gfx_draw_text_scaled(80, 54, 0.58f, "GOALS & ACHIEVEMENTS", gold);

    snprintf(buf, sizeof(buf), "Active Objective: Harvest %u %s  (%u/%u)  [+$120]",
             w->player.obj_target, g_crops[w->player.obj_crop_id].name,
             w->player.obj_progress, w->player.obj_target);
    gfx_draw_text_scaled(80, 96, 0.46f, buf, green);

    const char *names[8] = {
        "First Harvest", "$1,000 Club", "$10,000 Baron", "50 Crops Harvested",
        "Debt-Free", "Market Shark (25 Sold)", "Rare Crop Grower", "Full Farm Upgrades"
    };
    for (int i = 0; i < 8; i++) {
        int done = (w->player.achievements & (1u << i)) != 0;
        snprintf(buf, sizeof(buf), "[%c] %s", done ? 'X' : ' ', names[i]);
        gfx_draw_text_scaled(84, 138 + i * 28, 0.47f, buf, done ? green : white);
    }
    gfx_draw_text_scaled(80, 382, 0.42f, "O/R2: Close", gold);
}

void gfx_render_help(void) {
    uint64_t white = rgba(242, 242, 240, 0x80);
    uint64_t gold  = rgba(255, 216, 88, 0x80);

    gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(10, 14, 22, 0x7A));
    gfx_draw_rect_border(56, 38, 528, 372, rgba(16, 22, 32, 0x80), rgba(255, 216, 88, 0x60));
    gfx_draw_text_scaled(80, 54, 0.58f, "FARMER'S GUIDE (TUTORIAL)", gold);
    gfx_draw_text_scaled(80, 102, 0.46f, "1. Hoe soil -> Plant Seed -> Water -> Harvest when golden.", white);
    gfx_draw_text_scaled(80, 134, 0.46f, "2. Rotate crops to keep soil fertile and earn double yield.", white);
    gfx_draw_text_scaled(80, 166, 0.46f, "3. Press Triangle for Harvest Exchange: watch supply/demand!", white);
    gfx_draw_text_scaled(80, 198, 0.46f, "4. Press L2 for Valley Map, NPCs, Bank Loans & Upgrades.", white);
    gfx_draw_text_scaled(80, 230, 0.46f, "5. Press Select to Sleep (advance day & refresh energy).", white);
    gfx_draw_text_scaled(80, 262, 0.46f, "6. Watch the Harvest Index & rumors for market crashes.", white);
    gfx_draw_text_scaled(80, 304, 0.46f, "L1/R1: Orbit Cam   Square: Tool   Circle: Seed   Start: Save", gold);
    gfx_draw_text_scaled(80, 374, 0.44f, "Press X or O to close this guide.", gold);
}

void gfx_render_npc_dialog(const GameWorld *w, const GfxState *gs, int npc_idx) {
    const NPCDef *nd = &g_npc_defs[npc_idx];
    const NPCState *ns = &w->npcs[npc_idx];
    char buf[160];

    gfx_draw_rect_border(36, 290, 568, 134, rgba(14, 20, 28, 0x7A), rgba(255, 216, 88, 0x70));
    snprintf(buf, sizeof(buf), "%s  (%s)  •  Gen %u  •  $%.0f",
             nd->name, nd->occupation, ns->generation, ns->cash);
    gfx_draw_text_scaled(54, 304, 0.50f, buf, rgba(255, 216, 88, 0x80));
    gfx_draw_text_scaled(54, 340, 0.48f, nd->dialog_line, rgba(245, 245, 240, 0x80));
    gfx_draw_text_scaled(54, 392, 0.42f, "L1/R1: Next NPC   X/O: Close", rgba(180, 195, 210, 0x80));
}

void gfx_render_pause(int menu_idx, int save_slot, const char *status_msg) {
    uint64_t white = rgba(242, 242, 238, 0x80);
    uint64_t gold  = rgba(255, 216, 88, 0x80);
    char buf[64];

    gfx_draw_rect(0, 0, SCR_W, SCR_H, rgba(8, 12, 18, 0x46));
    gfx_draw_rect_border(172, 92, 296, 266, rgba(14, 20, 28, 0x7C), rgba(255, 216, 88, 0x68));
    gfx_draw_text_scaled(266, 108, 0.62f, "PAUSED", gold);

    gfx_draw_text_scaled(204, 152, 0.50f, menu_idx == 0 ? ">  RESUME" : "   RESUME", menu_idx == 0 ? gold : white);
    snprintf(buf, sizeof(buf), "%s  SAVE (MC0 Slot %d)", menu_idx == 1 ? ">" : " ", save_slot + 1);
    gfx_draw_text_scaled(204, 182, 0.50f, buf, menu_idx == 1 ? gold : white);
    snprintf(buf, sizeof(buf), "%s  LOAD (MC0 Slot %d)", menu_idx == 2 ? ">" : " ", save_slot + 1);
    gfx_draw_text_scaled(204, 212, 0.50f, buf, menu_idx == 2 ? gold : white);
    gfx_draw_text_scaled(204, 242, 0.50f, menu_idx == 3 ? ">  GOALS / GUIDE" : "   GOALS / GUIDE", menu_idx == 3 ? gold : white);
    gfx_draw_text_scaled(204, 272, 0.50f, menu_idx == 4 ? ">  TITLE" : "   TITLE", menu_idx == 4 ? gold : white);

    gfx_draw_text_scaled(198, 304, 0.40f, "L/R: Switch Save Slot (1-3)", rgba(190, 205, 220, 0x80));
    if (status_msg && status_msg[0]) {
        gfx_draw_text_scaled(204, 328, 0.46f, status_msg, rgba(96, 232, 132, 0x80));
    }
}

void gfx_end_frame(void) {
    gsKit_queue_exec(s_gs);
    gsKit_sync_flip(s_gs);
}
