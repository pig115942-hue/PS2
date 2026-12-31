#include "gfx.h"
#include "economy.h"
#include <gsKit.h>
#include <dmaKit.h>
#include <stdio.h>
#include <string.h>

static GSGLOBAL *s_gs = NULL;
static GSFONTM  *s_font = NULL;

static uint64_t col_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return GS_SETREG_RGBAQ(r, g, b, a, 0x00);
}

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

    gsKit_init_screen(s_gs);
    gsKit_fontm_upload(s_gs, s_font);
    gsKit_mode_switch(s_gs, GS_ONESHOT);
}

void gfx_begin_frame(const GameWorld *w) {
    /* Seasonal & weather sky/fog tint */
    uint8_t r = 40, g = 75, b = 120;
    if (w->season == SEASON_AUTUMN) { r = 80; g = 65; b = 55; }
    else if (w->season == SEASON_WINTER) { r = 65; g = 80; b = 105; }
    else if (w->season == SEASON_SUMMER) { r = 45; g = 90; b = 135; }

    if (w->weather == WEATHER_STORM) { r /= 2; g /= 2; b /= 2; }
    else if (w->weather == WEATHER_FOG) { r = 90; g = 96; b = 100; }

    gsKit_clear(s_gs, col_rgba(r, g, b, 0x80));
}

void gfx_draw_rect(float x, float y, float w, float h, uint64_t color) {
    gsKit_prim_sprite(s_gs, x, y, x + w, y + h, 1, color);
}

void gfx_draw_line(float x1, float y1, float x2, float y2, uint64_t color) {
    gsKit_prim_line(s_gs, x1, y1, x2, y2, 1, color);
}

void gfx_draw_text(float x, float y, const char *str, uint64_t color) {
    gsKit_fontm_print_scaled(s_gs, s_font, x, y, 1, 0.55f, color, str);
}

void gfx_render_title(int menu_idx) {
    uint64_t white = col_rgba(240, 240, 230, 0x80);
    uint64_t gold  = col_rgba(245, 200, 70, 0x80);
    uint64_t dim   = col_rgba(150, 160, 170, 0x80);

    gfx_draw_rect(40, 40, 560, 360, col_rgba(18, 28, 22, 0x60));
    gfx_draw_text(170, 100, "HARVEST & HAVOC", gold);
    gfx_draw_text(165, 132, "PlayStation 2 Economic Farming Sim", white);

    gfx_draw_text(240, 210, menu_idx == 0 ? "> NEW GAME"  : "  NEW GAME",  menu_idx == 0 ? gold : dim);
    gfx_draw_text(240, 240, menu_idx == 1 ? "> CONTINUE"  : "  CONTINUE",  menu_idx == 1 ? gold : dim);
    gfx_draw_text(200, 320, "Cross: Select   D-Pad: Move", dim);
}

void gfx_render_farm(const GameWorld *w) {
    uint64_t white = col_rgba(245, 245, 240, 0x80);
    uint64_t gold  = col_rgba(245, 205, 80, 0x80);
    char buf[128];

    /* Top HUD bar */
    gfx_draw_rect(0, 0, 640, 44, col_rgba(16, 20, 24, 0x60));
    snprintf(buf, sizeof(buf), "Y%u %s D%u  [%s]  $%.0f  H-Index: %.0f  Energy: %u",
             w->year, g_season_names[w->season], w->day,
             g_weather_names[w->weather], w->player.cash,
             w->econ.harvest_index, w->player.energy);
    gfx_draw_text(16, 12, buf, white);

    /* Farm grid */
    float ox = 110.0f, oy = 76.0f;
    float tw = 42.0f, th = 36.0f;
    for (int y = 0; y < FARM_H; y++) {
        for (int x = 0; x < FARM_W; x++) {
            const FarmPlot *p = &w->farm.plots[y][x];
            uint64_t tile = col_rgba(70, 125, 62, 0x80); /* grass */
            if (p->tilled) tile = col_rgba(120, 82, 50, 0x80);
            if (p->watered) tile = col_rgba(82, 55, 34, 0x80);
            if (p->weeds) tile = col_rgba(45, 85, 42, 0x80);

            float px = ox + x * tw;
            float py = oy + y * th;
            gfx_draw_rect(px, py, tw - 2.0f, th - 2.0f, tile);

            if (p->crop_id >= 0) {
                uint8_t s = p->growth_stage;
                uint64_t crop_col = p->diseased
                    ? col_rgba(160, 70, 60, 0x80)
                    : (s >= 4 ? gold : col_rgba(95, 195, 75, 0x80));
                float sz = 6.0f + s * 4.5f;
                gfx_draw_rect(px + (tw - sz) * 0.5f, py + (th - sz) * 0.5f, sz, sz, crop_col);
            }

            if (x == w->player.cursor_x && y == w->player.cursor_y) {
                gfx_draw_rect(px, py, tw - 2.0f, 3.0f, gold);
                gfx_draw_rect(px, py + th - 5.0f, tw - 2.0f, 3.0f, gold);
            }
        }
    }

    /* Bottom bar */
    gfx_draw_rect(0, 384, 640, 64, col_rgba(16, 20, 24, 0x60));
    snprintf(buf, sizeof(buf), "Tool: %s [Sq]  Seed: %s (%u) [O]  X:Use  Tri:Market  Sel:Sleep",
             g_tool_names[w->player.active_tool],
             g_crops[w->player.selected_seed].name,
             w->player.seeds[w->player.selected_seed]);
    gfx_draw_text(16, 404, buf, gold);
}

void gfx_render_market(const GameWorld *w, int selected_crop) {
    uint64_t white = col_rgba(240, 240, 235, 0x80);
    uint64_t gold  = col_rgba(245, 205, 80, 0x80);
    uint64_t green = col_rgba(90, 220, 120, 0x80);
    uint64_t red   = col_rgba(235, 95, 90, 0x80);
    char buf[128];

    gfx_draw_rect(20, 20, 600, 408, col_rgba(14, 18, 22, 0x70));
    snprintf(buf, sizeof(buf), "COMMODITY MARKET  [%s]  H-INDEX: %.1f",
             g_region_names[w->econ.current_region], w->econ.harvest_index);
    gfx_draw_text(36, 32, buf, gold);

    const CropMarketState *cm = &w->econ.crops[selected_crop];
    const CropDef *cd = &g_crops[selected_crop];
    float price = economy_get_price(w, selected_crop, w->econ.current_region);
    float trend = economy_crop_trend(w, selected_crop);

    snprintf(buf, sizeof(buf), "Crop: %s   Price: $%.2f (%.1f%%)   Seed: $%.2f",
             cd->name, price, trend * 100.0f, cm->seed_price);
    gfx_draw_text(36, 70, buf, trend >= 0.0f ? green : red);

    snprintf(buf, sizeof(buf), "Supply: %.0f   Demand: %.0f   Owned: %u   Seeds: %u",
             cm->supply, cm->demand, w->player.crops[selected_crop], w->player.seeds[selected_crop]);
    gfx_draw_text(36, 98, buf, white);

    /* Price history line graph */
    float gx = 44.0f, gy = 140.0f, gw = 540.0f, gh = 140.0f;
    gfx_draw_rect(gx, gy, gw, gh, col_rgba(24, 30, 38, 0x80));

    float minp = 99999.0f, maxp = 0.0f;
    for (int i = 0; i < PRICE_HISTORY_LEN; i++) {
        float p = cm->history[i];
        if (p < minp) minp = p;
        if (p > maxp) maxp = p;
    }
    if (maxp - minp < 1.0f) maxp = minp + 1.0f;

    for (int i = 1; i < PRICE_HISTORY_LEN; i++) {
        int i0 = (cm->hist_idx + i) % PRICE_HISTORY_LEN;
        int i1 = (cm->hist_idx + i + 1) % PRICE_HISTORY_LEN;
        float x0 = gx + (float)(i - 1) * (gw / (PRICE_HISTORY_LEN - 1));
        float x1 = gx + (float)i * (gw / (PRICE_HISTORY_LEN - 1));
        float y0 = gy + gh - ((cm->history[i0] - minp) / (maxp - minp)) * (gh - 12.0f) - 6.0f;
        float y1 = gy + gh - ((cm->history[i1] - minp) / (maxp - minp)) * (gh - 12.0f) - 6.0f;
        gfx_draw_line(x0, y0, x1, y1, trend >= 0.0f ? green : red);
    }

    /* Forecast rumor */
    snprintf(buf, sizeof(buf), "Forecast (%ud): %s",
             w->econ.forecast_days_away, g_events[w->econ.next_forecast_event].rumor);
    gfx_draw_text(36, 302, buf, white);

    /* Controls hint */
    gfx_draw_text(36, 388, "L1/R1: Crop   Up/Dn: Region   X: Buy Seed   Sq: Sell Crop   Tri: Back", gold);
}

void gfx_render_pause(int menu_idx, const char *status_msg) {
    uint64_t white = col_rgba(240, 240, 235, 0x80);
    uint64_t gold  = col_rgba(245, 205, 80, 0x80);

    gfx_draw_rect(180, 110, 280, 220, col_rgba(16, 20, 24, 0x78));
    gfx_draw_text(275, 130, "PAUSED", gold);
    gfx_draw_text(220, 175, menu_idx == 0 ? "> RESUME" : "  RESUME", menu_idx == 0 ? gold : white);
    gfx_draw_text(220, 205, menu_idx == 1 ? "> SAVE (MC0)" : "  SAVE (MC0)", menu_idx == 1 ? gold : white);
    gfx_draw_text(220, 235, menu_idx == 2 ? "> LOAD (MC0)" : "  LOAD (MC0)", menu_idx == 2 ? gold : white);
    gfx_draw_text(220, 265, menu_idx == 3 ? "> TITLE" : "  TITLE", menu_idx == 3 ? gold : white);

    if (status_msg && status_msg[0]) {
        gfx_draw_text(200, 302, status_msg, gold);
    }
}

void gfx_end_frame(void) {
    gsKit_queue_exec(s_gs);
    gsKit_sync_flip(s_gs);
}
