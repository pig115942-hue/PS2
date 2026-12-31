#include "types.h"
#include "economy.h"
#include "farm.h"
#include "npc.h"
#include "gfx.h"
#include "input.h"
#include "save.h"

#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GameWorld g_world;
static GfxState  g_gfx;
static GameState g_state = STATE_TITLE;
static int g_menu_idx = 0;
static int g_market_crop = 0;
static int g_selected_loc = 0;
static int g_selected_npc = 0;
static int g_clock_frames = 0;
static const char *g_status_msg = "";

static void world_new_game(GameWorld *w) {
    memset(w, 0, sizeof(*w));
    w->magic = SAVE_MAGIC;
    w->version = SAVE_VERSION;
    w->year = 1;
    w->season = SEASON_SPRING;
    w->day = 1;
    w->weather = WEATHER_SUNNY;
    w->hour = 8;

    w->player.cash = 650.0f;
    w->player.debt = 0.0f;
    w->player.cursor_x = 4;
    w->player.cursor_y = 3;
    w->player.active_tool = TOOL_HOE;
    w->player.selected_seed = 0;
    w->player.seeds[0] = 8; /* Wheat */
    w->player.seeds[1] = 4; /* Corn */
    w->player.seeds[5] = 4; /* Potatoes */
    w->player.seeds[2] = 3; /* Tomatoes */
    w->player.reputation = 20;
    w->player.energy = 100;

    farm_init(w);
    npc_init(w);
    economy_init(w);

    /* Pre-plant a few picturesque starter crops so the farm looks alive immediately! */
    w->farm.plots[2][2].tilled = 1; w->farm.plots[2][2].watered = 1;
    w->farm.plots[2][2].crop_id = 0; w->farm.plots[2][2].growth_stage = 4;
    w->farm.plots[2][3].tilled = 1; w->farm.plots[2][3].watered = 1;
    w->farm.plots[2][3].crop_id = 0; w->farm.plots[2][3].growth_stage = 3;
    w->farm.plots[2][4].tilled = 1; w->farm.plots[2][4].watered = 1;
    w->farm.plots[2][4].crop_id = 2; w->farm.plots[2][4].growth_stage = 4;
    w->farm.plots[3][2].tilled = 1; w->farm.plots[3][2].watered = 1;
    w->farm.plots[3][2].crop_id = 7; w->farm.plots[3][2].growth_stage = 4;
    w->farm.plots[3][3].tilled = 1; w->farm.plots[3][3].watered = 1;
    w->farm.plots[3][3].crop_id = 1; w->farm.plots[3][3].growth_stage = 2;
    w->farm.plots[4][3].tilled = 1; w->farm.plots[4][3].watered = 1;
    w->farm.plots[4][3].crop_id = 16; w->farm.plots[4][3].growth_stage = 3;

    gfx_reset_state(&g_gfx, w);
}

static void advance_day(GameWorld *w) {
    w->day++;
    w->hour = 6;
    if (w->day > DAYS_PER_SEASON) {
        w->day = 1;
        w->season = (uint8_t)((w->season + 1) % 4);
        if (w->season == SEASON_SPRING) {
            w->year++;
        }
    }

    int r = rand() % 100;
    if (w->season == SEASON_WINTER && r < 42) w->weather = WEATHER_SNOW;
    else if (r < 22) w->weather = WEATHER_RAIN;
    else if (r < 32) w->weather = WEATHER_CLOUDY;
    else if (r < 38) w->weather = WEATHER_FOG;
    else if (r < 44 && w->season == SEASON_SUMMER) w->weather = WEATHER_DROUGHT;
    else if (r < 50) w->weather = WEATHER_STORM;
    else w->weather = WEATHER_SUNNY;

    w->player.energy = 100;
    farm_daily_tick(w);
    npc_daily_tick(w);
    economy_daily_tick(w);

    char msg[64];
    snprintf(msg, sizeof(msg), "Day %u - %s (%s)", w->day, g_season_names[w->season], g_weather_names[w->weather]);
    gfx_toast(&g_gfx, msg, 2);
}

static void load_iop_modules(void) {
    SifInitRpc(0);
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL);
    SifLoadModule("rom0:MCSERV", 0, NULL);
}

int main(int argc, char *argv[]) {
    PadInput pad;
    const float dt = 1.0f / 60.0f;

    load_iop_modules();
    input_init();
    save_init();
    gfx_init();
    srand(1337);

    world_new_game(&g_world);

    while (1) {
        input_poll(&pad);
        gfx_update(&g_gfx, &g_world, dt);

        switch (g_state) {
            case STATE_TITLE:
                /* Gentle living camera pan on title screen */
                g_gfx.cam_yaw += dt * 0.08f;
                if (g_gfx.cam_yaw > 0.35f) g_gfx.cam_yaw = -0.35f;

                if (pad.pressed & BTN_UP)   g_menu_idx = (g_menu_idx + 2) % 3;
                if (pad.pressed & BTN_DOWN) g_menu_idx = (g_menu_idx + 1) % 3;
                if (pad.pressed & BTN_CROSS) {
                    if (g_menu_idx == 0) {
                        world_new_game(&g_world);
                        gfx_toast(&g_gfx, "Welcome to Harvest & Havoc!", 1);
                        g_state = STATE_PLAYING;
                    } else if (g_menu_idx == 1) {
                        if (save_read_mc(&g_world)) {
                            gfx_reset_state(&g_gfx, &g_world);
                            gfx_toast(&g_gfx, "Loaded from MC0!", 1);
                            g_state = STATE_PLAYING;
                        } else {
                            world_new_game(&g_world);
                            gfx_toast(&g_gfx, "No save found - New Game!", 2);
                            g_state = STATE_PLAYING;
                        }
                    } else {
                        world_new_game(&g_world);
                        g_state = STATE_MARKET;
                    }
                }
                break;

            case STATE_PLAYING: {
                /* Live time-of-day clock (~1 game hour every 8 real seconds) */
                g_clock_frames++;
                if (g_clock_frames >= 480) {
                    g_clock_frames = 0;
                    g_world.hour++;
                    if (g_world.hour >= 24) {
                        advance_day(&g_world);
                    }
                }

                /* Camera orbit & zoom */
                if (pad.held & BTN_L1) g_gfx.cam_yaw -= dt * 1.1f;
                if (pad.held & BTN_R1) g_gfx.cam_yaw += dt * 1.1f;
                if (g_gfx.cam_yaw < -0.55f) g_gfx.cam_yaw = -0.55f;
                if (g_gfx.cam_yaw >  0.55f) g_gfx.cam_yaw =  0.55f;
                if (pad.pressed & BTN_R2) {
                    g_gfx.cam_zoom = (g_gfx.cam_zoom >= 1.25f) ? 0.85f : (g_gfx.cam_zoom + 0.15f);
                }

                /* Cursor / Farmer movement */
                if (pad.pressed & BTN_LEFT  && g_world.player.cursor_x > 0) g_world.player.cursor_x--;
                if (pad.pressed & BTN_RIGHT && g_world.player.cursor_x < FARM_W - 1) g_world.player.cursor_x++;
                if (pad.pressed & BTN_UP    && g_world.player.cursor_y > 0) g_world.player.cursor_y--;
                if (pad.pressed & BTN_DOWN  && g_world.player.cursor_y < FARM_H - 1) g_world.player.cursor_y++;

                if (pad.pressed & BTN_SQUARE) {
                    g_world.player.active_tool = (ToolType)((g_world.player.active_tool + 1) % TOOL_COUNT);
                    gfx_toast(&g_gfx, g_tool_names[g_world.player.active_tool], 0);
                }
                if (pad.pressed & BTN_CIRCLE) {
                    g_world.player.selected_seed = (uint8_t)((g_world.player.selected_seed + 1) % NUM_CROPS);
                    gfx_toast(&g_gfx, g_crops[g_world.player.selected_seed].name, 0);
                }
                if (pad.pressed & BTN_CROSS) {
                    uint8_t before_energy = g_world.player.energy;
                    farm_use_tool(&g_world, g_world.player.cursor_x, g_world.player.cursor_y);
                    g_gfx.swing_timer = 0.28f;
                    if (g_world.player.energy < before_energy) {
                        gfx_toast(&g_gfx, "Done!", 1);
                    }
                }
                if (pad.pressed & BTN_TRIANGLE) g_state = STATE_MARKET;
                if (pad.pressed & BTN_L2)       g_state = STATE_MAP;
                if (pad.pressed & BTN_SELECT)   advance_day(&g_world);
                if (pad.pressed & BTN_START) {
                    g_menu_idx = 0;
                    g_status_msg = "";
                    g_state = STATE_PAUSE;
                }
                break;
            }

            case STATE_MARKET:
                if (pad.pressed & BTN_L1) g_market_crop = (g_market_crop + NUM_CROPS - 1) % NUM_CROPS;
                if (pad.pressed & BTN_R1) g_market_crop = (g_market_crop + 1) % NUM_CROPS;
                if (pad.pressed & BTN_UP) {
                    g_world.econ.current_region = (RegionId)((g_world.econ.current_region + 1) % NUM_REGIONS);
                }
                if (pad.pressed & BTN_DOWN) {
                    g_world.econ.current_region = (RegionId)((g_world.econ.current_region + NUM_REGIONS - 1) % NUM_REGIONS);
                }
                if (pad.pressed & BTN_CROSS) {
                    if (economy_buy_seed(&g_world, g_market_crop, 1)) {
                        gfx_toast(&g_gfx, "Seed purchased!", 1);
                    }
                }
                if (pad.pressed & BTN_SQUARE) {
                    if (economy_sell_crop(&g_world, g_market_crop, 1, g_world.econ.current_region)) {
                        gfx_toast(&g_gfx, "Crop sold!", 1);
                    }
                }
                if (pad.pressed & BTN_TRIANGLE || pad.pressed & BTN_CIRCLE) {
                    g_state = STATE_PLAYING;
                }
                break;

            case STATE_MAP:
                if (pad.pressed & BTN_UP)    g_selected_loc = (g_selected_loc + NUM_LOCATIONS - 1) % NUM_LOCATIONS;
                if (pad.pressed & BTN_DOWN)  g_selected_loc = (g_selected_loc + 1) % NUM_LOCATIONS;
                if (pad.pressed & BTN_LEFT)  g_selected_loc = (g_selected_loc + NUM_LOCATIONS - 8) % NUM_LOCATIONS;
                if (pad.pressed & BTN_RIGHT) g_selected_loc = (g_selected_loc + 8) % NUM_LOCATIONS;
                if (pad.pressed & BTN_CROSS) {
                    g_selected_npc = g_selected_loc % NUM_NPCS;
                    g_state = STATE_NPC_DIALOG;
                }
                if (pad.pressed & BTN_CIRCLE || pad.pressed & BTN_L2) {
                    g_state = STATE_PLAYING;
                }
                break;

            case STATE_NPC_DIALOG:
                if (pad.pressed & BTN_L1) g_selected_npc = (g_selected_npc + NUM_NPCS - 1) % NUM_NPCS;
                if (pad.pressed & BTN_R1) g_selected_npc = (g_selected_npc + 1) % NUM_NPCS;
                if (pad.pressed & BTN_CROSS || pad.pressed & BTN_CIRCLE) {
                    g_state = STATE_MAP;
                }
                break;

            case STATE_PAUSE:
                if (pad.pressed & BTN_UP)   g_menu_idx = (g_menu_idx + 3) % 4;
                if (pad.pressed & BTN_DOWN) g_menu_idx = (g_menu_idx + 1) % 4;
                if (pad.pressed & BTN_CROSS) {
                    if (g_menu_idx == 0) g_state = STATE_PLAYING;
                    else if (g_menu_idx == 1) g_status_msg = save_write_mc(&g_world) ? "Saved!" : "Save failed.";
                    else if (g_menu_idx == 2) g_status_msg = save_read_mc(&g_world)  ? "Loaded!" : "No save found.";
                    else if (g_menu_idx == 3) g_state = STATE_TITLE;
                }
                if (pad.pressed & BTN_START) g_state = STATE_PLAYING;
                break;

            default:
                g_state = STATE_PLAYING;
                break;
        }

        gfx_begin_frame(&g_world, &g_gfx);
        if (g_state == STATE_TITLE) {
            gfx_render_title(&g_world, &g_gfx, g_menu_idx);
        } else if (g_state == STATE_MARKET) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_market(&g_world, &g_gfx, g_market_crop);
        } else if (g_state == STATE_MAP) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_map(&g_world, &g_gfx, g_selected_loc);
        } else if (g_state == STATE_NPC_DIALOG) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_map(&g_world, &g_gfx, g_selected_loc);
            gfx_render_npc_dialog(&g_world, &g_gfx, g_selected_npc);
        } else {
            gfx_render_world_3d(&g_world, &g_gfx, 1);
            gfx_render_hud(&g_world, &g_gfx);
            if (g_state == STATE_PAUSE) {
                gfx_render_pause(g_menu_idx, g_status_msg);
            }
        }
        gfx_end_frame();
    }

    return 0;
}
