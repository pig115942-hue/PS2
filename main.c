#include "types.h"
#include "economy.h"
#include "farm.h"
#include "npc.h"
#include "gfx.h"
#include "input.h"
#include "save.h"
#include "audio.h"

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
static int g_bank_idx = 0;
static int g_difficulty = 1; /* 0=Easy, 1=Normal, 2=Tycoon */
static int g_save_slot = 0;
static int g_market_crop = 0;
static int g_selected_loc = 0;
static int g_selected_npc = 0;
static int g_clock_frames = 0;
static const char *g_status_msg = "";

static void world_new_game(GameWorld *w, int diff) {
    memset(w, 0, sizeof(*w));
    w->magic = SAVE_MAGIC;
    w->version = SAVE_VERSION;
    w->year = 1;
    w->season = SEASON_SPRING;
    w->day = 1;
    w->weather = WEATHER_SUNNY;
    w->hour = 8;

    w->player.difficulty = (uint8_t)diff;
    if (diff == 0) {
        w->player.cash = 1200.0f;
        w->player.debt = 0.0f;
        w->player.bank_interest_rate = 0.01f;
    } else if (diff == 2) {
        w->player.cash = 350.0f;
        w->player.debt = 400.0f;
        w->player.bank_interest_rate = 0.035f;
    } else {
        w->player.cash = 650.0f;
        w->player.debt = 0.0f;
        w->player.bank_interest_rate = 0.02f;
    }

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
    w->player.obj_crop_id = 0;
    w->player.obj_target = 3;
    w->player.obj_progress = 0;
    w->player.tutorial_shown = 0;

    farm_init(w);
    npc_init(w);
    economy_init(w);

    /* Starter planted crops so the farm looks alive immediately */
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

    audio_set_music((MusicTrack)w->season);
    audio_set_ambient(AMB_FARM);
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
        audio_set_music((MusicTrack)w->season);
    }

    int r = rand() % 100;
    if (w->season == SEASON_WINTER && r < 42) w->weather = WEATHER_SNOW;
    else if (r < 22) w->weather = WEATHER_RAIN;
    else if (r < 32) w->weather = WEATHER_CLOUDY;
    else if (r < 38) w->weather = WEATHER_FOG;
    else if (r < 44 && w->season == SEASON_SUMMER) w->weather = WEATHER_DROUGHT;
    else if (r < 50) w->weather = WEATHER_STORM;
    else w->weather = WEATHER_SUNNY;

    audio_set_ambient(w->weather == WEATHER_STORM ? AMB_STORM : AMB_FARM);

    w->player.energy = 100;
    farm_daily_tick(w);
    npc_daily_tick(w);
    economy_daily_tick(w);

    if (w->player.obj_progress >= w->player.obj_target) {
        w->player.obj_crop_id = (uint8_t)(rand() % 12);
        w->player.obj_target = (uint8_t)(2 + (rand() % 4));
        w->player.obj_progress = 0;
    }

    char msg[64];
    snprintf(msg, sizeof(msg), "Day %u - %s (%s)", w->day, g_season_names[w->season], g_weather_names[w->weather]);
    gfx_toast(&g_gfx, msg, 2);
}

static void handle_bank_action(GameWorld *w, int idx) {
    switch (idx) {
        case 0: /* Loan */
            if (w->player.debt < 3000.0f) {
                w->player.cash += 500.0f;
                w->player.debt += 500.0f;
                audio_play_sfx(SFX_BUY);
                gfx_toast(&g_gfx, "Borrowed $500", 2);
            }
            break;
        case 1: /* Repay */
            if (w->player.debt >= 500.0f && w->player.cash >= 500.0f) {
                w->player.cash -= 500.0f;
                w->player.debt -= 500.0f;
                audio_play_sfx(SFX_SELL);
                gfx_toast(&g_gfx, "Repaid $500!", 1);
            } else if (w->player.debt > 0.0f && w->player.cash >= w->player.debt) {
                w->player.cash -= w->player.debt;
                w->player.debt = 0.0f;
                w->player.achievements |= ACH_DEBT_FREE;
                gfx_toast(&g_gfx, "Debt cleared!", 1);
            }
            break;
        case 2: /* Storage */
            if (w->farm.storage_level < 5 && w->player.cash >= 400.0f) {
                w->player.cash -= 400.0f;
                w->farm.storage_level++;
                audio_play_sfx(SFX_BUY);
                gfx_toast(&g_gfx, "Storage upgraded!", 1);
            }
            break;
        case 3: /* Irrigation */
            if (w->farm.irrigation_level < 3 && w->player.cash >= 750.0f) {
                w->player.cash -= 750.0f;
                w->farm.irrigation_level++;
                for (int y = 0; y < FARM_H; y++) {
                    for (int x = 0; x < w->farm.irrigation_level * 3 && x < FARM_W; x++) {
                        w->farm.plots[y][x].irrigated = 1;
                    }
                }
                audio_play_sfx(SFX_BUY);
                gfx_toast(&g_gfx, "Irrigation installed!", 1);
            }
            break;
        case 4: /* Greenhouse */
            if (!w->farm.greenhouse_unlocked && w->player.cash >= 1200.0f) {
                w->player.cash -= 1200.0f;
                w->farm.greenhouse_unlocked = 1;
                for (int y = 0; y < 3; y++) {
                    for (int x = 0; x < 3; x++) {
                        w->farm.plots[y][x].greenhouse = 1;
                    }
                }
                audio_play_sfx(SFX_BUY);
                gfx_toast(&g_gfx, "Greenhouse unlocked!", 1);
            }
            break;
        case 5: /* Tractor */
            if (w->farm.tractor_level < 2 && w->player.cash >= 900.0f) {
                w->player.cash -= 900.0f;
                w->farm.tractor_level++;
                audio_play_sfx(SFX_BUY);
                gfx_toast(&g_gfx, "Tractor upgraded!", 1);
            }
            break;
        default:
            break;
    }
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
    audio_init();
    gfx_init();
    srand(1337);

    world_new_game(&g_world, g_difficulty);

    while (1) {
        input_poll(&pad);
        gfx_update(&g_gfx, &g_world, dt);

        switch (g_state) {
            case STATE_TITLE:
                g_gfx.cam_yaw += dt * 0.08f;
                if (g_gfx.cam_yaw > 0.35f) g_gfx.cam_yaw = -0.35f;

                if (pad.pressed & BTN_UP)    g_menu_idx = (g_menu_idx + 2) % 3;
                if (pad.pressed & BTN_DOWN)  g_menu_idx = (g_menu_idx + 1) % 3;
                if (pad.pressed & BTN_LEFT)  g_difficulty = (g_difficulty + 2) % 3;
                if (pad.pressed & BTN_RIGHT) g_difficulty = (g_difficulty + 1) % 3;
                if (pad.pressed & BTN_CROSS) {
                    audio_play_sfx(SFX_UI_OK);
                    if (g_menu_idx == 0) {
                        world_new_game(&g_world, g_difficulty);
                        g_state = STATE_HELP; /* Show tutorial on New Game */
                    } else if (g_menu_idx == 1) {
                        if (save_read_mc_slot(&g_world, g_save_slot)) {
                            gfx_reset_state(&g_gfx, &g_world);
                            gfx_toast(&g_gfx, "Loaded from MC0!", 1);
                            g_state = STATE_PLAYING;
                        } else {
                            world_new_game(&g_world, g_difficulty);
                            gfx_toast(&g_gfx, "No save found - New Game!", 2);
                            g_state = STATE_HELP;
                        }
                    } else {
                        world_new_game(&g_world, g_difficulty);
                        audio_set_music(MUS_MARKET);
                        g_state = STATE_MARKET;
                    }
                }
                break;

            case STATE_HELP:
                if (pad.pressed & BTN_CROSS || pad.pressed & BTN_CIRCLE) {
                    g_world.player.tutorial_shown = 1;
                    g_state = STATE_PLAYING;
                    gfx_toast(&g_gfx, "Good luck, farmer!", 1);
                }
                break;

            case STATE_PLAYING: {
                g_clock_frames++;
                if (g_clock_frames >= 480) {
                    g_clock_frames = 0;
                    g_world.hour++;
                    if (g_world.hour >= 24) {
                        advance_day(&g_world);
                    }
                }

                if (pad.held & BTN_L1) g_gfx.cam_yaw -= dt * 1.1f;
                if (pad.held & BTN_R1) g_gfx.cam_yaw += dt * 1.1f;
                if (g_gfx.cam_yaw < -0.55f) g_gfx.cam_yaw = -0.55f;
                if (g_gfx.cam_yaw >  0.55f) g_gfx.cam_yaw =  0.55f;
                if (pad.pressed & BTN_R2) g_state = STATE_GOALS;

                if (pad.pressed & BTN_LEFT  && g_world.player.cursor_x > 0) g_world.player.cursor_x--;
                if (pad.pressed & BTN_RIGHT && g_world.player.cursor_x < FARM_W - 1) g_world.player.cursor_x++;
                if (pad.pressed & BTN_UP    && g_world.player.cursor_y > 0) g_world.player.cursor_y--;
                if (pad.pressed & BTN_DOWN  && g_world.player.cursor_y < FARM_H - 1) g_world.player.cursor_y++;

                if (pad.pressed & BTN_SQUARE) {
                    g_world.player.active_tool = (ToolType)((g_world.player.active_tool + 1) % TOOL_COUNT);
                    audio_play_sfx(SFX_UI_MOVE);
                    gfx_toast(&g_gfx, g_tool_names[g_world.player.active_tool], 0);
                }
                if (pad.pressed & BTN_CIRCLE) {
                    g_world.player.selected_seed = (uint8_t)((g_world.player.selected_seed + 1) % NUM_CROPS);
                    audio_play_sfx(SFX_UI_MOVE);
                    gfx_toast(&g_gfx, g_crops[g_world.player.selected_seed].name, 0);
                }
                if (pad.pressed & BTN_CROSS) {
                    uint8_t before_energy = g_world.player.energy;
                    int cx = g_world.player.cursor_x;
                    int cy = g_world.player.cursor_y;
                    farm_use_tool(&g_world, cx, cy);
                    g_gfx.swing_timer = 0.28f;
                    if (g_world.player.energy < before_energy) {
                        uint8_t pkind = 0;
                        if (g_world.player.active_tool == TOOL_WATER) { pkind = 1; audio_play_sfx(SFX_WATER); }
                        else if (g_world.player.active_tool == TOOL_HARVEST) { pkind = 2; audio_play_sfx(SFX_HARVEST); }
                        else { audio_play_sfx(SFX_PLANT); }
                        gfx_spawn_burst(&g_gfx, (float)cx + 0.5f, 0.35f, (float)cy + 0.5f, pkind);
                        gfx_toast(&g_gfx, "Done!", 1);
                    }
                }
                if (pad.pressed & BTN_TRIANGLE) { audio_set_music(MUS_MARKET); g_state = STATE_MARKET; }
                if (pad.pressed & BTN_L2)       { audio_set_ambient(AMB_TOWN); g_state = STATE_MAP; }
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
                        audio_play_sfx(SFX_BUY);
                        gfx_toast(&g_gfx, "Seed purchased!", 1);
                    }
                }
                if (pad.pressed & BTN_SQUARE) {
                    if (economy_sell_crop(&g_world, g_market_crop, 1, g_world.econ.current_region)) {
                        audio_play_sfx(SFX_SELL);
                        gfx_toast(&g_gfx, "Crop sold!", 1);
                    }
                }
                if (pad.pressed & BTN_TRIANGLE || pad.pressed & BTN_CIRCLE) {
                    audio_set_music((MusicTrack)g_world.season);
                    g_state = STATE_PLAYING;
                }
                break;

            case STATE_MAP:
                if (pad.pressed & BTN_UP)    g_selected_loc = (g_selected_loc + NUM_LOCATIONS - 1) % NUM_LOCATIONS;
                if (pad.pressed & BTN_DOWN)  g_selected_loc = (g_selected_loc + 1) % NUM_LOCATIONS;
                if (pad.pressed & BTN_LEFT)  g_selected_loc = (g_selected_loc + NUM_LOCATIONS - 8) % NUM_LOCATIONS;
                if (pad.pressed & BTN_RIGHT) g_selected_loc = (g_selected_loc + 8) % NUM_LOCATIONS;
                if (pad.pressed & BTN_R1)    { g_bank_idx = 0; g_state = STATE_BANK; }
                if (pad.pressed & BTN_CROSS) {
                    g_selected_npc = g_selected_loc % NUM_NPCS;
                    g_state = STATE_NPC_DIALOG;
                }
                if (pad.pressed & BTN_CIRCLE || pad.pressed & BTN_L2) {
                    audio_set_ambient(AMB_FARM);
                    g_state = STATE_PLAYING;
                }
                break;

            case STATE_BANK:
                if (pad.pressed & BTN_UP)   g_bank_idx = (g_bank_idx + 5) % 6;
                if (pad.pressed & BTN_DOWN) g_bank_idx = (g_bank_idx + 1) % 6;
                if (pad.pressed & BTN_CROSS) handle_bank_action(&g_world, g_bank_idx);
                if (pad.pressed & BTN_CIRCLE) g_state = STATE_MAP;
                break;

            case STATE_GOALS:
                if (pad.pressed & BTN_CIRCLE || pad.pressed & BTN_R2 || pad.pressed & BTN_CROSS) {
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
                if (pad.pressed & BTN_UP)    g_menu_idx = (g_menu_idx + 4) % 5;
                if (pad.pressed & BTN_DOWN)  g_menu_idx = (g_menu_idx + 1) % 5;
                if (pad.pressed & BTN_LEFT)  g_save_slot = (g_save_slot + 2) % 3;
                if (pad.pressed & BTN_RIGHT) g_save_slot = (g_save_slot + 1) % 3;
                if (pad.pressed & BTN_CROSS) {
                    if (g_menu_idx == 0) g_state = STATE_PLAYING;
                    else if (g_menu_idx == 1) g_status_msg = save_write_mc_slot(&g_world, g_save_slot) ? "Saved!" : "Save failed.";
                    else if (g_menu_idx == 2) g_status_msg = save_read_mc_slot(&g_world, g_save_slot)  ? "Loaded!" : "No save found.";
                    else if (g_menu_idx == 3) g_state = STATE_GOALS;
                    else if (g_menu_idx == 4) g_state = STATE_TITLE;
                }
                if (pad.pressed & BTN_START) g_state = STATE_PLAYING;
                break;

            default:
                g_state = STATE_PLAYING;
                break;
        }

        gfx_begin_frame(&g_world, &g_gfx);
        if (g_state == STATE_TITLE) {
            gfx_render_title(&g_world, &g_gfx, g_menu_idx, g_difficulty);
        } else if (g_state == STATE_MARKET) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_market(&g_world, &g_gfx, g_market_crop);
        } else if (g_state == STATE_MAP) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_map(&g_world, &g_gfx, g_selected_loc);
        } else if (g_state == STATE_BANK) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_bank(&g_world, g_bank_idx);
        } else if (g_state == STATE_GOALS) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_goals(&g_world);
        } else if (g_state == STATE_HELP) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_help();
        } else if (g_state == STATE_NPC_DIALOG) {
            gfx_render_world_3d(&g_world, &g_gfx, 0);
            gfx_render_map(&g_world, &g_gfx, g_selected_loc);
            gfx_render_npc_dialog(&g_world, &g_gfx, g_selected_npc);
        } else {
            gfx_render_world_3d(&g_world, &g_gfx, 1);
            gfx_render_hud(&g_world, &g_gfx);
            if (g_state == STATE_PAUSE) {
                gfx_render_pause(g_menu_idx, g_save_slot, g_status_msg);
            }
        }
        gfx_end_frame();
    }

    return 0;
}
