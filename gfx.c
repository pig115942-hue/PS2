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

/* Gouraud-shaded axis-aligned 3D box (sunlit top, AO-darkened base) */
static void draw_box3(float x, float y, float z, float w, float h, float d,
                      int r, int g, int b, float amb, const GfxState *gs) {
    uint64_t c_top1 = shade_rgb(r, g, b, amb * 1.18f, 0x80);
    uint64_t c_top2 = shade_rgb(r, g, b, amb * 1.04f, 0x80);
    uint64_t c_fl_t = shade_rgb(r, g, b, amb * 0.86f, 0x80);
    uint64_t c_fl_b = shade_rgb(r, g, b, amb * 0.62f, 0x80);
    uint64_t c_fr_t = shade_rgb(r, g, b, amb * 0.66f, 0x80);
    uint64_t c_fr_b = shade_rgb(r, g, b, amb * 0.44f, 0x80);

    /* Left-front face (+Z) with vertical AO gradient */
    {
        V2 a = proj(x, y, z + d, gs), b2 = proj(x + w, y, z + d, gs);
        V2 c = proj(x + w, y + h, z + d, gs), e = proj(x, y + h, z + d, gs);
        quad_g(a.x, a.y, b2.x, b2.y, c.x, c.y, e.x, e.y, c_fl_b, c_fl_b, c_fl_t, c_fl_t);
    }
    /* Right-front face (+X) with vertical AO gradient */
    {
        V2 a = proj(x + w, y, z, gs), b2 = proj(x + w, y, z + d, gs);
        V2 c = proj(x + w, y + h, z + d, gs), e = proj(x + w, y + h, z, gs);
        quad_g(a.x, a.y, b2.x, b2.y, c.x, c.y, e.x, e.y, c_fr_b, c_fr_b, c_fr_t, c_fr_t);
    }
    /* Top face (+Y) with subtle directional gradient */
    {
        V2 a = proj(x, y + h, z, gs), b2 = proj(x + w, y + h, z, gs);
        V2 c = proj(x + w, y + h, z + d, gs), e = proj(x, y + h, z + d, gs);
        quad_g(a.x, a.y, b2.x, b2.y, c.x, c.y, e.x, e.y, c_top1, c_top2, c_top2, c_top1);
    }
}

/* Faceted tapered cylinder / cone segment for silos, windmills, trees */
static void draw_cyl3(float cx, float y, float cz, float r_bot, float r_top, float h,
                      int segs, int r, int g, int b, float amb, const GfxState *gs) {
    const float two_pi = 6.2831853f;
    for (int i = 0; i < segs; i++) {
        float a0 = ((float)i / (float)segs) * two_pi;
        float a1 = ((float)(i + 1) / (float)segs) * two_pi;
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        /* Draw front-facing half */
        if (c0 + s0 + c1 + s1 > -0.35f) {
            float mid = (a0 + a1) * 0.5f;
            float nl = 0.72f + 0.34f * (-cosf(mid - 0.65f) * 0.5f + 0.5f);
            uint64_t ct = shade_rgb(r, g, b, amb * nl * 1.08f, 0x80);
            uint64_t cb = shade_rgb(r, g, b, amb * nl * 0.76f, 0x80);
            V2 p0 = proj(cx + c0 * r_bot, y, cz + s0 * r_bot, gs);
            V2 p1 = proj(cx + c1 * r_bot, y, cz + s1 * r_bot, gs);
            V2 p2 = proj(cx + c1 * r_top, y + h, cz + s1 * r_top, gs);
            V2 p3 = proj(cx + c0 * r_top, y + h, cz + s0 * r_top, gs);
            quad_g(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, cb, cb, ct, ct);
        }
    }
    if (r_top > 0.02f) {
        V2 ctr = proj(cx, y + h, cz, gs);
        uint64_t ccap = shade_rgb(r, g, b, amb * 1.15f, 0x80);
        for (int i = 0; i < segs; i++) {
            float a0 = ((float)i / (float)segs) * two_pi;
            float a1 = ((float)(i + 1) / (float)segs) * two_pi;
            V2 p0 = proj(cx + cosf(a0) * r_top, y + h, cz + sinf(a0) * r_top, gs);
            V2 p1 = proj(cx + cosf(a1) * r_top, y + h, cz + sinf(a1) * r_top, gs);
            tri_g(ctr.x, ctr.y, p0.x, p0.y, p1.x, p1.y, ccap, ccap, ccap);
        }
    }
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

/* Rich low-poly tree model (multi-tier pine / organic broadleaf) */
static void draw_tree(float x, float z, int kind, const GameWorld *w, const GfxState *gs, float amb) {
    float sway = sinf(gs->time * 1.8f + x * 0.9f + z * 0.5f) * 0.06f;
    /* Soft ground shadow */
    quad3(x - 0.52f, 0.01f, z - 0.42f, x + 0.58f, 0.01f, z - 0.42f,
          x + 0.58f, 0.01f, z + 0.52f, x - 0.52f, 0.01f, z + 0.52f,
          rgba(10, 20, 12, 0x2C), gs);
    /* Tapered faceted trunk with root flare */
    draw_cyl3(x, 0.0f, z, 0.22f, 0.13f, 0.88f, 6, 114, 78, 48, amb, gs);

    int fr = 58, fg = 138, fb = 62;
    if (kind == 1) {
        if (w->season == SEASON_SPRING)      { fr = 240; fg = 158; fb = 186; } /* cherry blossom */
        else if (w->season == SEASON_SUMMER) { fr = 64;  fg = 158; fb = 58;  }
        else if (w->season == SEASON_AUTUMN) { fr = 224; fg = 114; fb = 42;  }
        else                                 { fr = 216; fg = 230; fb = 244; }
        /* Organic 3-cluster canopy */
        draw_cyl3(x - 0.26f + sway * 0.8f, 0.72f, z + 0.12f, 0.42f, 0.26f, 0.52f, 6, fr - 10, fg - 10, fb - 6, amb, gs);
        draw_cyl3(x + 0.26f + sway * 0.9f, 0.78f, z - 0.10f, 0.40f, 0.24f, 0.50f, 6, fr, fg, fb, amb, gs);
        draw_cyl3(x + sway * 1.4f, 1.08f, z, 0.48f, 0.18f, 0.58f, 6, fr + 14, fg + 14, fb + 10, amb, gs);
    } else {
        if (w->season == SEASON_WINTER) { fr = 198; fg = 218; fb = 232; }
        else                            { fr = 38;  fg = 114; fb = 56;  }
        /* 3 stacked tapered pine tiers */
        draw_cyl3(x + sway * 0.5f, 0.62f, z, 0.64f, 0.12f, 0.68f, 6, fr - 6, fg - 6, fb - 4, amb, gs);
        draw_cyl3(x + sway * 1.0f, 1.08f, z, 0.52f, 0.10f, 0.64f, 6, fr + 6, fg + 10, fb + 4, amb, gs);
        draw_cyl3(x + sway * 1.5f, 1.50f, z, 0.36f, 0.02f, 0.60f, 6, fr + 18, fg + 22, fb + 12, amb, gs);
    }
}

/* Detailed Farmhouse + Gambrel Barn + Octagonal Silo + Tapered Windmill */
static void draw_buildings(const GameWorld *w, const GfxState *gs, float amb) {
    int night = (w->hour >= 18 || w->hour < 7);

    /* Farmhouse (back-left) with porch, shutters & chimney */
    float hx = 0.1f, hz = -2.3f;
    draw_box3(hx, 0.0f, hz, 2.3f, 0.28f, 1.7f, 134, 128, 120, amb, gs);                 /* stone base */
    draw_box3(hx + 0.08f, 0.28f, hz + 0.08f, 2.14f, 1.32f, 1.54f, 232, 214, 182, amb, gs); /* cream walls */
    /* Timber front porch + posts */
    draw_box3(hx + 0.18f, 0.0f, hz + 1.68f, 1.94f, 0.18f, 0.52f, 136, 94, 58, amb, gs);
    draw_box3(hx + 0.22f, 0.18f, hz + 2.08f, 0.10f, 0.96f, 0.10f, 118, 80, 48, amb, gs);
    draw_box3(hx + 1.98f, 0.18f, hz + 2.08f, 0.10f, 0.96f, 0.10f, 118, 80, 48, amb, gs);
    quad3(hx + 0.05f, 1.12f, hz + 2.22f, hx + 2.25f, 1.12f, hz + 2.22f,
          hx + 2.25f, 1.48f, hz + 1.62f, hx + 0.05f, 1.48f, hz + 1.62f,
          shade_rgb(164, 62, 44, amb * 1.02f, 0x80), gs);
    /* Pitched terracotta roof + white eave trim */
    uint64_t roof_f = shade_rgb(186, 72, 48, amb * 1.08f, 0x80);
    uint64_t roof_s = shade_rgb(142, 48, 34, amb * 0.80f, 0x80);
    quad3(hx - 0.16f, 1.54f, hz + 1.76f, hx + 2.46f, 1.54f, hz + 1.76f,
          hx + 2.46f, 2.52f, hz + 0.84f, hx - 0.16f, 2.52f, hz + 0.84f, roof_f, gs);
    tri3(hx + 2.28f, 1.54f, hz + 0.0f, hx + 2.28f, 1.54f, hz + 1.68f,
         hx + 2.28f, 2.48f, hz + 0.84f, roof_s, gs);
    /* Glowing windows with shutters & mullions */
    uint64_t win_col = night ? rgba(255, 226, 122, 0x80) : rgba(112, 174, 218, 0x80);
    uint64_t shut_col = shade_rgb(68, 118, 86, amb, 0x80);
    for (int wi = 0; wi < 2; wi++) {
        float wx0 = hx + (wi == 0 ? 0.36f : 1.48f);
        quad3(wx0 - 0.08f, 0.72f, hz + 1.63f, wx0 + 0.48f, 0.72f, hz + 1.63f,
              wx0 + 0.48f, 1.18f, hz + 1.63f, wx0 - 0.08f, 1.18f, hz + 1.63f, shut_col, gs);
        quad3(wx0, 0.74f, hz + 1.64f, wx0 + 0.40f, 0.74f, hz + 1.64f,
              wx0 + 0.40f, 1.16f, hz + 1.64f, wx0, 1.16f, hz + 1.64f, win_col, gs);
        V2 m1 = proj(wx0 + 0.20f, 0.74f, hz + 1.65f, gs), m2 = proj(wx0 + 0.20f, 1.16f, hz + 1.65f, gs);
        V2 m3 = proj(wx0, 0.95f, hz + 1.65f, gs), m4 = proj(wx0 + 0.40f, 0.95f, hz + 1.65f, gs);
        gfx_draw_line(m1.x, m1.y, m2.x, m2.y, shade_rgb(92, 62, 42, amb, 0x80));
        gfx_draw_line(m3.x, m3.y, m4.x, m4.y, shade_rgb(92, 62, 42, amb, 0x80));
    }
    /* Front door + lantern glow */
    quad3(hx + 0.96f, 0.28f, hz + 1.63f, hx + 1.34f, 0.28f, hz + 1.63f,
          hx + 1.34f, 1.08f, hz + 1.63f, hx + 0.96f, 1.08f, hz + 1.63f,
          shade_rgb(108, 66, 38, amb, 0x80), gs);
    if (night) {
        V2 gl = proj(hx + 1.15f, 0.85f, hz + 1.95f, gs);
        gfx_draw_rect(gl.x - 24, gl.y - 18, 48, 36, rgba(255, 210, 110, 0x22));
    }
    /* Stone chimney + cap + rising smoke puffs */
    draw_box3(hx + 0.30f, 2.0f, hz + 0.38f, 0.34f, 0.88f, 0.34f, 152, 92, 76, amb, gs);
    draw_box3(hx + 0.24f, 2.86f, hz + 0.32f, 0.46f, 0.12f, 0.46f, 128, 124, 118, amb, gs);
    for (int i = 0; i < 5; i++) {
        float t = fmodf(gs->time * 0.52f + (float)i * 0.20f, 1.0f);
        V2 sp = proj(hx + 0.47f + t * 0.52f, 3.05f + t * 1.5f, hz + 0.55f, gs);
        float sz = 5.0f + t * 12.0f;
        gfx_draw_rect(sp.x - sz * 0.5f, sp.y - sz * 0.5f, sz, sz, rgba(232, 232, 238, (int)((1.0f - t) * 72)));
    }

    /* Classic Red Barn with gambrel (two-slope) roof & loft door */
    float bx = 3.7f, bz = -2.45f;
    draw_box3(bx, 0.0f, bz, 2.5f, 1.55f, 1.85f, 174, 48, 40, amb, gs);
    /* Lower steep gambrel slope */
    quad3(bx - 0.12f, 1.52f, bz + 1.98f, bx + 2.62f, 1.52f, bz + 1.98f,
          bx + 2.62f, 2.26f, bz + 1.44f, bx - 0.12f, 2.26f, bz + 1.44f,
          shade_rgb(104, 68, 52, amb, 0x80), gs);
    /* Upper shallow gambrel slope */
    quad3(bx - 0.12f, 2.26f, bz + 1.44f, bx + 2.62f, 2.26f, bz + 1.44f,
          bx + 2.62f, 2.66f, bz + 0.92f, bx - 0.12f, 2.66f, bz + 0.92f,
          shade_rgb(126, 84, 62, amb, 0x80), gs);
    /* Barn double door + white X-trim + loft window */
    uint64_t trim = shade_rgb(242, 234, 218, amb, 0x80);
    quad3(bx + 0.72f, 0.04f, bz + 1.87f, bx + 1.78f, 0.04f, bz + 1.87f,
          bx + 1.78f, 1.12f, bz + 1.87f, bx + 0.72f, 1.12f, bz + 1.87f,
          shade_rgb(138, 34, 28, amb, 0x80), gs);
    V2 d1 = proj(bx + 0.72f, 0.04f, bz + 1.88f, gs), d2 = proj(bx + 1.78f, 1.12f, bz + 1.88f, gs);
    V2 d3 = proj(bx + 1.78f, 0.04f, bz + 1.88f, gs), d4 = proj(bx + 0.72f, 1.12f, bz + 1.88f, gs);
    gfx_draw_line(d1.x, d1.y, d2.x, d2.y, trim);
    gfx_draw_line(d3.x, d3.y, d4.x, d4.y, trim);
    quad3(bx + 1.05f, 1.24f, bz + 1.87f, bx + 1.45f, 1.24f, bz + 1.87f,
          bx + 1.45f, 1.50f, bz + 1.87f, bx + 1.05f, 1.50f, bz + 1.87f,
          night ? rgba(255, 210, 108, 0x80) : shade_rgb(56, 40, 32, amb, 0x80), gs);

    /* Octagonal Grain Silo with dome roof & steel rings */
    float scx = 7.05f, scz = -1.68f;
    draw_cyl3(scx, 0.0f, scz, 0.56f, 0.54f, 2.75f, 8, 192, 198, 206, amb, gs);
    draw_cyl3(scx, 0.85f, scz, 0.58f, 0.58f, 0.08f, 8, 118, 126, 138, amb, gs);
    draw_cyl3(scx, 1.75f, scz, 0.57f, 0.57f, 0.08f, 8, 118, 126, 138, amb, gs);
    draw_cyl3(scx, 2.75f, scz, 0.58f, 0.36f, 0.36f, 8, 146, 156, 168, amb, gs);
    draw_cyl3(scx, 3.11f, scz, 0.36f, 0.04f, 0.24f, 8, 162, 172, 184, amb, gs);

    /* Tapered Windmill with conical roof & timber-framed sails */
    float wx = 8.6f, wz = -1.55f;
    draw_cyl3(wx, 0.0f, wz, 0.52f, 0.34f, 2.48f, 8, 218, 200, 170, amb, gs);
    draw_cyl3(wx, 2.48f, wz, 0.44f, 0.04f, 0.58f, 8, 158, 62, 46, amb, gs);
    V2 hub = proj(wx, 2.22f, wz + 0.42f, gs);
    float spin = gs->time * (w->weather == WEATHER_STORM ? 3.4f : 1.0f);
    for (int i = 0; i < 4; i++) {
        float ang = spin + i * 1.570796f;
        float ca = cosf(ang), sa = sinf(ang);
        float tx = hub.x + ca * 44.0f * gs->cam_zoom;
        float ty = hub.y + sa * 44.0f * gs->cam_zoom;
        float px = -sa * 9.0f * gs->cam_zoom;
        float py =  ca * 9.0f * gs->cam_zoom;
        quad_g(hub.x + ca * 9.0f, hub.y + sa * 9.0f,
               tx, ty, tx + px, ty + py,
               hub.x + ca * 9.0f + px, hub.y + sa * 9.0f + py,
               shade_rgb(246, 236, 212, amb, 0x80), shade_rgb(228, 214, 182, amb, 0x80),
               shade_rgb(212, 198, 166, amb, 0x80), shade_rgb(232, 220, 190, amb, 0x80));
        gfx_draw_line(hub.x, hub.y, tx, ty, shade_rgb(108, 70, 40, amb, 0x80));
        gfx_draw_line(hub.x + ca * 26.0f * gs->cam_zoom, hub.y + sa * 26.0f * gs->cam_zoom,
                      hub.x + ca * 26.0f * gs->cam_zoom + px, hub.y + sa * 26.0f * gs->cam_zoom + py,
                      shade_rgb(142, 98, 58, amb, 0x80));
    }
    gfx_draw_rect(hub.x - 4, hub.y - 4, 8, 8, shade_rgb(76, 48, 28, amb, 0x80));
}

/* Detailed per-crop 3D visuals with harvest indicator */
static void draw_crop3(const FarmPlot *p, int x, int z, const GfxState *gs, float amb) {
    float cx = (float)x + 0.5f;
    float cz = (float)z + 0.5f;
    float sway = sinf(gs->time * 2.6f + x * 0.7f + z * 0.9f) * 0.045f;
    int s = p->growth_stage;

    if (p->diseased) {
        draw_cyl3(cx, 0.07f, cz, 0.18f, 0.08f, 0.28f + s * 0.05f, 5, 148, 72, 54, amb, gs);
        return;
    }

    if (s == 0) {
        for (int i = -1; i <= 1; i++) {
            draw_box3(cx + i * 0.22f - 0.05f, 0.06f, cz - 0.05f, 0.10f, 0.06f, 0.10f, 202, 170, 102, amb, gs);
        }
        return;
    }

    int cid = p->crop_id;
    float h = 0.15f + s * 0.15f;

    if (s < 4) {
        /* Multi-leaf sprout / growing stalk */
        draw_cyl3(cx + sway * 0.4f, 0.06f, cz, 0.08f + s * 0.04f, 0.14f + s * 0.04f, h, 5, 74, 172, 62, amb, gs);
        if (s >= 2) {
            draw_box3(cx - 0.18f + sway, 0.12f + h * 0.5f, cz - 0.05f, 0.36f, 0.07f, 0.10f, 88, 192, 68, amb, gs);
        }
        return;
    }

    /* Stage 4: distinct ripe crop models! */
    if (cid == 7) {
        /* Ribbed plump pumpkin + green curl stem */
        draw_cyl3(cx, 0.06f, cz, 0.28f, 0.26f, 0.30f, 6, 236, 126, 32, amb, gs);
        draw_box3(cx - 0.05f, 0.35f, cz - 0.05f, 0.10f, 0.14f, 0.10f, 58, 134, 48, amb, gs);
    } else if (cid == 0 || cid == 8) {
        /* Clustered golden wheat/barley sheaves */
        for (int i = -1; i <= 1; i++) {
            float ox = cx + i * 0.18f;
            draw_cyl3(ox + sway, 0.06f, cz, 0.07f, 0.10f, 0.58f, 5, 240, 198, 62, amb, gs);
        }
    } else if (cid == 1 || cid == 4) {
        /* Tall Corn / Sunflower */
        draw_box3(cx - 0.05f, 0.06f, cz - 0.05f, 0.10f, 0.72f, 0.10f, 76, 154, 52, amb, gs);
        draw_cyl3(cx + sway, 0.72f, cz, 0.22f, 0.18f, 0.14f, 6, 244, 206, 48, amb, gs);
        if (cid == 4) draw_cyl3(cx + sway, 0.76f, cz, 0.11f, 0.08f, 0.12f, 6, 92, 58, 32, amb, gs);
    } else if (cid == 2 || cid == 11 || cid == 14) {
        /* Bushy vine with red ripe tomatoes / berries / peppers */
        draw_cyl3(cx, 0.06f, cz, 0.24f, 0.20f, 0.42f, 6, 62, 148, 56, amb, gs);
        draw_box3(cx - 0.18f, 0.22f, cz + 0.10f, 0.14f, 0.14f, 0.14f, 228, 52, 48, amb, gs);
        draw_box3(cx + 0.08f, 0.34f, cz - 0.08f, 0.14f, 0.14f, 0.14f, 236, 66, 56, amb, gs);
    } else if (cid == 16) {
        /* Grape trellis + purple clusters */
        draw_box3(cx - 0.24f, 0.06f, cz - 0.04f, 0.06f, 0.74f, 0.08f, 118, 82, 48, amb, gs);
        draw_box3(cx + 0.18f, 0.06f, cz - 0.04f, 0.06f, 0.74f, 0.08f, 118, 82, 48, amb, gs);
        draw_box3(cx - 0.24f, 0.62f, cz - 0.06f, 0.48f, 0.16f, 0.12f, 66, 148, 54, amb, gs);
        draw_box3(cx - 0.12f, 0.36f, cz + 0.04f, 0.16f, 0.24f, 0.14f, 136, 58, 178, amb, gs);
    } else {
        draw_cyl3(cx + sway, 0.06f, cz, 0.24f, 0.16f, 0.46f, 6, 138, 214, 82, amb, gs);
    }

    /* Bobbing golden harvest-ready arrow */
    float pulse = 0.5f + 0.5f * sinf(gs->time * 5.2f + x + z);
    V2 sp = proj(cx, 0.92f + pulse * 0.16f, cz, gs);
    tri_g(sp.x, sp.y + 6.0f, sp.x - 5.0f, sp.y - 2.0f, sp.x + 5.0f, sp.y - 2.0f,
          rgba(255, 224, 68, 0x7E), rgba(255, 246, 150, 0x78), rgba(255, 246, 150, 0x78));
}

/* Detailed animated low-poly farmer character */
static void draw_farmer(const GfxState *gs, float amb) {
    float x = gs->player_vx + 0.5f;
    float z = gs->player_vz + 0.5f;
    float bob = fabsf(sinf(gs->walk_phase)) * 0.09f;
    float stride = sinf(gs->walk_phase) * 0.12f;
    float swing = gs->swing_timer > 0.0f ? sinf(gs->swing_timer * 18.0f) * 0.38f : 0.0f;

    /* Ground drop shadow */
    quad3(x - 0.32f, 0.07f, z - 0.28f, x + 0.32f, 0.07f, z - 0.28f,
          x + 0.32f, 0.07f, z + 0.32f, x - 0.32f, 0.07f, z + 0.32f,
          rgba(0, 0, 0, 0x38), gs);

    /* Alternating boots & legs */
    draw_box3(x - 0.16f, 0.06f, z - 0.10f + stride, 0.13f, 0.22f, 0.20f, 78, 50, 32, amb, gs);
    draw_box3(x + 0.03f, 0.06f, z - 0.10f - stride, 0.13f, 0.22f, 0.20f, 78, 50, 32, amb, gs);
    /* Red shirt + blue denim overalls + gold buckle */
    draw_box3(x - 0.20f, 0.26f + bob, z - 0.15f, 0.40f, 0.44f, 0.30f, 52, 102, 188, amb, gs);
    draw_box3(x - 0.14f, 0.56f + bob, z - 0.16f, 0.28f, 0.14f, 0.32f, 198, 62, 54, amb, gs); /* neckerchief */
    /* Arms */
    draw_box3(x - 0.30f, 0.38f + bob, z - 0.08f, 0.11f, 0.30f, 0.14f, 232, 188, 148, amb, gs);
    draw_box3(x + 0.19f, 0.38f + bob + swing * 0.25f, z - 0.06f, 0.11f, 0.30f, 0.14f, 232, 188, 148, amb, gs);
    /* Head + subtle eyes */
    draw_box3(x - 0.16f, 0.70f + bob, z - 0.16f, 0.32f, 0.30f, 0.32f, 244, 202, 162, amb, gs);
    quad3(x - 0.08f, 0.82f + bob, z + 0.17f, x - 0.04f, 0.82f + bob, z + 0.17f,
          x - 0.04f, 0.87f + bob, z + 0.17f, x - 0.08f, 0.87f + bob, z + 0.17f, rgba(32, 26, 22, 0x80), gs);
    quad3(x + 0.04f, 0.82f + bob, z + 0.17f, x + 0.08f, 0.82f + bob, z + 0.17f,
          x + 0.08f, 0.87f + bob, z + 0.17f, x + 0.04f, 0.87f + bob, z + 0.17f, rgba(32, 26, 22, 0x80), gs);
    /* Wide-brim straw hat + red ribbon band */
    draw_cyl3(x, 0.98f + bob, z, 0.36f, 0.30f, 0.06f, 8, 234, 194, 88, amb, gs);
    draw_cyl3(x, 1.03f + bob, z, 0.20f, 0.20f, 0.05f, 8, 198, 56, 48, amb, gs);
    draw_cyl3(x, 1.08f + bob, z, 0.19f, 0.15f, 0.16f, 8, 218, 174, 68, amb, gs);
    /* Held tool swing */
    if (gs->swing_timer > 0.0f) {
        draw_box3(x + 0.24f, 0.42f + bob + swing * 0.45f, z + 0.10f, 0.07f, 0.52f, 0.07f, 132, 92, 54, amb, gs);
        draw_box3(x + 0.18f, 0.88f + bob + swing * 0.45f, z + 0.06f, 0.20f, 0.09f, 0.14f, 200, 208, 218, amb, gs);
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

    /* Wildlife: detailed fluffy roaming farm sheep near barn */
    {
        float sx = 5.4f + sinf(gs->time * 0.45f) * 1.1f;
        float sz = -0.85f + cosf(gs->time * 0.32f) * 0.25f;
        float sbob = fabsf(sinf(gs->time * 3.2f)) * 0.04f;
        /* 4 legs */
        draw_box3(sx + 0.06f, 0.0f, sz + 0.04f, 0.08f, 0.20f, 0.08f, 58, 52, 48, amb, gs);
        draw_box3(sx + 0.38f, 0.0f, sz + 0.04f, 0.08f, 0.20f, 0.08f, 58, 52, 48, amb, gs);
        draw_box3(sx + 0.06f, 0.0f, sz + 0.22f, 0.08f, 0.20f, 0.08f, 58, 52, 48, amb, gs);
        draw_box3(sx + 0.38f, 0.0f, sz + 0.22f, 0.08f, 0.20f, 0.08f, 58, 52, 48, amb, gs);
        /* Fluffy layered wool body + head + tail */
        draw_cyl3(sx + 0.26f, 0.18f + sbob, sz + 0.17f, 0.26f, 0.24f, 0.30f, 6, 244, 242, 232, amb, gs);
        draw_box3(sx + 0.44f, 0.28f + sbob, sz + 0.08f, 0.22f, 0.20f, 0.18f, 66, 60, 56, amb, gs);
        draw_box3(sx - 0.02f, 0.30f + sbob, sz + 0.13f, 0.10f, 0.10f, 0.10f, 244, 242, 232, amb, gs);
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
