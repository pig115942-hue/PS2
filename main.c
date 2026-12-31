#include "types.h"
#include "economy.h"
#include "farm.h"
void farm_init(GameWorld *w);
void farm_use_tool(GameWorld *w, int x, int y);
void farm_daily_tick(GameWorld *w);

#include "npc.h"
#include "gfx.h"
#include "input.h"
#include "save.h"

#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <stdlib.h>
#include <string.h>

static GameWorld g_world;
static GameState g_state = STATE_TITLE;
static int g_menu_idx = 0;
static int g_market_crop = 0;
static const char *g_status_msg = "";

static void world_new_game(GameWorld *w) {
    memset(w, 0, sizeof(*w));
    w->magic = SAVE_MAGIC;
    w->version = SAVE_VERSION;
    w->year = 1;
    w->season = SEASON_SPRING;
    w->day = 1;
    w->weather = WEATHER_SUNNY;
    w->hour = 6;

    w->player.cash = 500.0f;
    w->player.debt = 0.0f;
    w->player.cursor_x = 3;
    w->player.cursor_y = 3;
    w->player.active_tool = TOOL_HOE;
    w->player.selected_seed = 0;
    w->player.seeds[0] = 6; /* Wheat */
    w->player.seeds[5] = 4; /* Potatoes */
    w->player.reputation = 20;
    w->player.energy = 100;

    farm_init(w);
    npc_init(w);
    economy_init(w);
}

static void advance_day(GameWorld *w) {
    w->day++;
    if (w->day > DAYS_PER_SEASON) {
        w->day = 1;
        w->season = (uint8_t)((w->season + 1) % 4);
        if (w->season == SEASON_SPRING) {
            w->year++;
        }
    }

    /* Simple seasonal weather roll */
    int r = rand() % 100;
    if (w->season == SEASON_WINTER && r < 40) w->weather = WEATHER_SNOW;
    else if (r < 22) w->weather = WEATHER_RAIN;
    else if (r < 32) w->weather = WEATHER_CLOUDY;
    else if (r < 38) w->weather = WEATHER_FOG;
    else if (r < 42 && w->season == SEASON_SUMMER) w->weather = WEATHER_DROUGHT;
    else w->weather = WEATHER_SUNNY;

    w->player.energy = 100;
    farm_daily_tick(w);
    npc_daily_tick(w);
    economy_daily_tick(w);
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

    load_iop_modules();
    input_init();
    save_init();
    gfx_init();
    srand(1337);

    world_new_game(&g_world);

    while (1) {
        input_poll(&pad);

        switch (g_state) {
            case STATE_TITLE:
                if (pad.pressed & BTN_UP)   g_menu_idx = (g_menu_idx + 1) % 2;
                if (pad.pressed & BTN_DOWN) g_menu_idx = (g_menu_idx + 1) % 2;
                if (pad.pressed & BTN_CROSS) {
                    if (g_menu_idx == 0) {
                        world_new_game(&g_world);
                        g_state = STATE_PLAYING;
                    } else if (save_read_mc(&g_world)) {
                        g_state = STATE_PLAYING;
                    }
                }
                break;

            case STATE_PLAYING:
                if (pad.pressed & BTN_LEFT  && g_world.player.cursor_x > 0) g_world.player.cursor_x--;
                if (pad.pressed & BTN_RIGHT && g_world.player.cursor_x < FARM_W - 1) g_world.player.cursor_x++;
                if (pad.pressed & BTN_UP    && g_world.player.cursor_y > 0) g_world.player.cursor_y--;
                if (pad.pressed & BTN_DOWN  && g_world.player.cursor_y < FARM_H - 1) g_world.player.cursor_y++;

                if (pad.pressed & BTN_SQUARE) {
                    g_world.player.active_tool = (ToolType)((g_world.player.active_tool + 1) % TOOL_COUNT);
                }
                if (pad.pressed & BTN_CIRCLE) {
                    g_world.player.selected_seed = (uint8_t)((g_world.player.selected_seed + 1) % NUM_CROPS);
                }
                if (pad.pressed & BTN_CROSS) {
                    farm_use_tool(&g_world, g_world.player.cursor_x, g_world.player.cursor_y);
                }
                if (pad.pressed & BTN_TRIANGLE) {
                    g_state = STATE_MARKET;
                }
                if (pad.pressed & BTN_SELECT) {
                    advance_day(&g_world);
                }
                if (pad.pressed & BTN_START) {
                    g_menu_idx = 0;
                    g_status_msg = "";
                    g_state = STATE_PAUSE;
                }
                break;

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
                    economy_buy_seed(&g_world, g_market_crop, 1);
                }
                if (pad.pressed & BTN_SQUARE) {
                    economy_sell_crop(&g_world, g_market_crop, 1, g_world.econ.current_region);
                }
                if (pad.pressed & BTN_TRIANGLE || pad.pressed & BTN_CIRCLE) {
                    g_state = STATE_PLAYING;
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

        gfx_begin_frame(&g_world);
        if (g_state == STATE_TITLE) {
            gfx_render_title(g_menu_idx);
        } else if (g_state == STATE_MARKET) {
            gfx_render_market(&g_world, g_market_crop);
        } else {
            gfx_render_farm(&g_world);
            if (g_state == STATE_PAUSE) {
                gfx_render_pause(g_menu_idx, g_status_msg);
            }
        }
        gfx_end_frame();
    }

    return 0;
}
