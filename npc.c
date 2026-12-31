#include "npc.h"
#include "economy.h"
#include <stdlib.h>

void npc_init(GameWorld *w) {
    for (int i = 0; i < NUM_NPCS; i++) {
        w->npcs[i].cash = g_npc_defs[i].start_cash;
        w->npcs[i].debt = g_npc_defs[i].start_debt;
        w->npcs[i].relationship = 10;
        w->npcs[i].specialty_crop = g_npc_defs[i].specialty_crop;
        w->npcs[i].farm_size = (uint8_t)(g_npc_defs[i].is_farmer ? (2 + (i % 4)) : 1);
        w->npcs[i].generation = 1;
        w->npcs[i].status = 0;
        w->npcs[i].last_profit = 0.0f;
    }
}

void npc_daily_tick(GameWorld *w) {
    for (int i = 0; i < NUM_NPCS; i++) {
        NPCState *n = &w->npcs[i];
        if (!g_npc_defs[i].is_farmer) continue;

        float trend = economy_crop_trend(w, n->specialty_crop);
        float price = economy_get_price(w, n->specialty_crop, REGION_VALLEY);
        float base  = g_crops[n->specialty_crop].base_price;
        float yield = (float)n->farm_size * (w->weather == WEATHER_DROUGHT ? 0.6f : 1.0f);

        float profit = yield * (price - base * 0.45f) - n->debt * 0.015f;
        n->last_profit = profit;
        n->cash += profit;

        if (n->cash > 4000.0f && n->farm_size < 10) {
            n->farm_size++;
            n->cash -= 1500.0f;
            n->status = 1; /* expanding */
        } else if (n->cash < 0.0f) {
            n->debt += (-n->cash);
            n->cash = 100.0f;
            n->status = 2; /* struggling */
            /* Switch specialty when crashing */
            if (trend < -0.05f) {
                n->specialty_crop = (uint8_t)((n->specialty_crop + 1 + (rand() % 5)) % NUM_CROPS);
            }
        } else {
            n->status = 0;
        }

        /* Generational replacement for infinite gameplay */
        if (n->debt > 8000.0f) {
            n->status = 3; /* bankrupt / retired */
            n->generation++;
            n->cash = 1000.0f;
            n->debt = 200.0f;
            n->farm_size = 2;
            n->specialty_crop = (uint8_t)(rand() % NUM_CROPS);
        }
    }
}
