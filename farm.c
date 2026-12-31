#include "farm.h"
#include <stdlib.h>

void farm_init(GameWorld *w) {
    FarmState *f = &w->farm;
    f->storage_level = 1;
    f->greenhouse_unlocked = 0;
    f->irrigation_level = 0;
    f->tractor_level = 0;
    f->hired_workers = 0;

    for (int y = 0; y < FARM_H; y++) {
        for (int x = 0; x < FARM_W; x++) {
            FarmPlot *p = &f->plots[y][x];
            p->tilled = (x >= 2 && x <= 5 && y >= 2 && y <= 4) ? 1 : 0;
            p->watered = 0;
            p->fertilized = 0;
            p->weeds = ((x + y * 3) % 11 == 0) ? 1 : 0;
            p->irrigated = 0;
            p->greenhouse = 0;
            p->diseased = 0;
            p->crop_id = -1;
            p->last_crop_id = -1;
            p->growth_stage = 0;
            p->days_grown = 0;
            p->fertility = 1.0f;
            p->quality = 1.0f;
        }
    }
}

static void apply_single_plot(GameWorld *w, int x, int y) {
    if (x < 0 || x >= FARM_W || y < 0 || y >= FARM_H) return;
    if (w->player.energy < 2) return;

    FarmPlot *p = &w->farm.plots[y][x];
    ToolType tool = w->player.active_tool;

    switch (tool) {
        case TOOL_HOE:
            if (!p->tilled && !p->weeds) {
                p->tilled = 1;
                w->player.energy -= 3;
            }
            break;
        case TOOL_SEED: {
            int sid = w->player.selected_seed;
            if (p->tilled && p->crop_id < 0 && w->player.seeds[sid] > 0) {
                p->crop_id = (int8_t)sid;
                p->growth_stage = 0;
                p->days_grown = 0;
                p->diseased = 0;
                p->quality = (p->last_crop_id != sid && p->last_crop_id >= 0) ? 1.15f : 1.0f;
                w->player.seeds[sid]--;
                w->player.energy -= 2;
            }
            break;
        }
        case TOOL_WATER:
            if (p->tilled) {
                p->watered = 1;
                w->player.energy -= 2;
            }
            break;
        case TOOL_FERTILIZE:
            if (p->tilled && !p->fertilized && w->player.cash >= 5.0f) {
                w->player.cash -= 5.0f;
                p->fertilized = 1;
                p->fertility += 0.2f;
                if (p->fertility > 1.5f) p->fertility = 1.5f;
                w->player.energy -= 2;
            }
            break;
        case TOOL_WEED:
            if (p->weeds) {
                p->weeds = 0;
                w->player.energy -= 2;
            }
            break;
        case TOOL_HARVEST:
            if (p->crop_id >= 0 && p->growth_stage >= 4) {
                int cid = p->crop_id;
                int yield = (p->quality >= 1.25f) ? 2 : 1;
                w->player.crops[cid] = (uint16_t)(w->player.crops[cid] + yield);
                w->player.total_harvested += (uint32_t)yield;
                w->player.achievements |= ACH_FIRST_HARVEST;
                if (w->player.total_harvested >= 50) w->player.achievements |= ACH_HARVEST_50;
                if (g_crops[cid].is_rare) w->player.achievements |= ACH_RARE_GROWER;
                if (cid == w->player.obj_crop_id && w->player.obj_progress < w->player.obj_target) {
                    w->player.obj_progress++;
                    if (w->player.obj_progress >= w->player.obj_target) {
                        w->player.cash += 120.0f;
                        if (w->player.reputation < 100) w->player.reputation += 3;
                    }
                }
                p->last_crop_id = (int8_t)cid;
                p->crop_id = -1;
                p->growth_stage = 0;
                p->days_grown = 0;
                p->diseased = 0;
                p->fertility -= 0.08f;
                if (p->fertility < 0.2f) p->fertility = 0.2f;
                w->player.energy -= 2;
            }
            break;
        default:
            break;
    }
}

void farm_use_tool(GameWorld *w, int x, int y) {
    int reach = w->farm.tractor_level; /* 0 -> 1 tile, 1 -> 3 tiles, 2 -> 5 tiles */
    for (int dx = -reach; dx <= reach; dx++) {
        apply_single_plot(w, x + dx, y);
    }
}

void farm_daily_tick(GameWorld *w) {
    int rainy = (w->weather == WEATHER_RAIN || w->weather == WEATHER_STORM);

    for (int y = 0; y < FARM_H; y++) {
        for (int x = 0; x < FARM_W; x++) {
            FarmPlot *p = &w->farm.plots[y][x];

            /* Natural soil recovery when fallow */
            if (p->crop_id < 0 && p->fertility < 1.0f) {
                p->fertility += 0.02f;
                if (p->fertility > 1.0f) p->fertility = 1.0f;
            }

            /* Random weed growth on untended plots */
            if (!p->tilled && !p->weeds && (rand() % 45) == 0) {
                p->weeds = 1;
            }

            /* Auto-water from rain or irrigation */
            if (rainy || p->irrigated || p->greenhouse) {
                p->watered = 1;
            }

            if (p->crop_id >= 0 && p->growth_stage < 4) {
                const CropDef *cd = &g_crops[p->crop_id];
                int in_season = (cd->season_mask & (1u << w->season)) != 0 || p->greenhouse;

                if (in_season && p->watered && !p->diseased) {
                    p->days_grown++;
                    if (p->fertilized) p->quality += 0.06f;
                    if (p->fertility > 0.9f) p->quality += 0.02f;
                    if (p->quality > 2.0f) p->quality = 2.0f;

                    int stage = (p->days_grown * 4) / cd->growth_days;
                    if (stage > 4) stage = 4;
                    p->growth_stage = (uint8_t)stage;
                }

                /* Disease chance */
                if (!p->diseased && !p->greenhouse) {
                    float dchance = (1.0f - cd->disease_resist) * 0.03f;
                    if (((float)rand() / (float)RAND_MAX) < dchance) {
                        p->diseased = 1;
                    }
                }
            }

            if (!p->irrigated && !p->greenhouse) {
                p->watered = 0;
            }
            p->fertilized = 0;
        }
    }
}
