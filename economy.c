#include "economy.h"
#include <stdlib.h>
#include <math.h>

static float frand_range(float lo, float hi) {
    return lo + ((float)rand() / (float)RAND_MAX) * (hi - lo);
}

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

void economy_init(GameWorld *w) {
    EconomyState *e = &w->econ;
    e->harvest_index = 500.0f;
    e->harvest_index_prev = 500.0f;
    e->mystery_clues = 0;
    e->corp_pressure = 12;
    e->next_forecast_event = 0;
    e->forecast_days_away = 4;
    e->current_region = REGION_VALLEY;

    for (int i = 0; i < MAX_ACTIVE_EVENTS; i++) {
        e->active_events[i].days_left = 0;
    }

    for (int i = 0; i < NUM_CROPS; i++) {
        CropMarketState *cm = &e->crops[i];
        const CropDef *cd = &g_crops[i];
        cm->price = cd->base_price;
        cm->prev_price = cd->base_price;
        cm->seed_price = cd->base_seed_cost;
        cm->supply = cd->base_demand * 1.0f;
        cm->demand = cd->base_demand * 1.0f;
        cm->volatility = cd->volatility;
        cm->event_mod = 1.0f;
        cm->hist_idx = 0;
        for (int h = 0; h < PRICE_HISTORY_LEN; h++) {
            cm->history[h] = cd->base_price * frand_range(0.92f, 1.08f);
        }
        cm->region_mult[REGION_VALLEY]   = 1.00f;
        cm->region_mult[REGION_PORT]     = 1.06f;
        cm->region_mult[REGION_CAPITAL]  = 1.15f;
        cm->region_mult[REGION_HIGHLAND] = 0.94f;
    }

    economy_generate_contracts(w);
}

static void economy_trigger_event(GameWorld *w, int event_id) {
    EconomyState *e = &w->econ;
    for (int i = 0; i < MAX_ACTIVE_EVENTS; i++) {
        if (e->active_events[i].days_left == 0) {
            e->active_events[i].event_id  = (uint8_t)event_id;
            e->active_events[i].days_left = g_events[event_id].duration_days;
            e->active_events[i].severity  = g_events[event_id].severity;
            e->active_events[i].announced = 1;
            e->harvest_index = clampf(e->harvest_index + g_events[event_id].harvest_idx_delta, 0.f, 1000.f);
            if (g_events[event_id].forces_weather > 0) {
                w->weather = (uint8_t)(g_events[event_id].forces_weather - 1);
            }
            /* Subtle mystery clue progression when rare/corp events occur */
            if (event_id == 26 || event_id == 27 || event_id == 16) {
                e->mystery_clues |= (uint8_t)(1u << (event_id % 8));
                if (e->corp_pressure < 100) e->corp_pressure += 4;
            }
            break;
        }
    }
}

void economy_daily_tick(GameWorld *w) {
    EconomyState *e = &w->econ;
    e->harvest_index_prev = e->harvest_index;

    /* Tick active events */
    for (int i = 0; i < MAX_ACTIVE_EVENTS; i++) {
        if (e->active_events[i].days_left > 0) {
            e->active_events[i].days_left--;
        }
    }

    /* Forecast countdown */
    if (e->forecast_days_away > 0) {
        e->forecast_days_away--;
        if (e->forecast_days_away == 0) {
            economy_trigger_event(w, e->next_forecast_event);
            e->next_forecast_event = (uint8_t)(rand() % NUM_EVENTS);
            e->forecast_days_away = (uint8_t)(5 + (rand() % 8));
        }
    }

    /* Random unforecasted shock */
    if ((rand() % 100) < 9) {
        economy_trigger_event(w, rand() % NUM_EVENTS);
    }

    /* Aggregate event modifiers & NPC supply */
    float total_health = 0.0f;
    for (int c = 0; c < NUM_CROPS; c++) {
        CropMarketState *cm = &e->crops[c];
        const CropDef *cd = &g_crops[c];

        cm->prev_price = cm->price;

        float sup_mod = 1.0f;
        float dem_mod = 1.0f;
        float prc_mod = 1.0f;

        /* Season modifier */
        int in_season = (cd->season_mask & (1u << w->season)) != 0;
        if (in_season) {
            sup_mod *= 1.15f;
        } else {
            sup_mod *= 0.80f;
            dem_mod *= 1.10f;
        }

        /* Active world events */
        for (int a = 0; a < MAX_ACTIVE_EVENTS; a++) {
            if (e->active_events[a].days_left > 0) {
                const WorldEventDef *ev = &g_events[e->active_events[a].event_id];
                if (ev->target_crop == -1 || ev->target_crop == c) {
                    sup_mod *= ev->supply_mult;
                    dem_mod *= ev->demand_mult;
                    prc_mod *= ev->price_mult;
                }
            }
        }

        /* Weather modifier */
        if (w->weather == WEATHER_DROUGHT) { sup_mod *= 0.88f; dem_mod *= 1.08f; }
        else if (w->weather == WEATHER_STORM) { sup_mod *= 0.90f; }
        else if (w->weather == WEATHER_RAIN && cd->water_need >= 0.7f) { sup_mod *= 1.08f; }

        /* Mean-revert supply/demand with noise and NPC production */
        float npc_prod = 0.0f;
        for (int n = 0; n < NUM_NPCS; n++) {
            if (g_npc_defs[n].is_farmer && w->npcs[n].specialty_crop == c) {
                npc_prod += (float)w->npcs[n].farm_size * 2.5f;
            }
        }

        cm->supply = clampf(cm->supply * 0.75f + (cd->base_demand * 0.25f + npc_prod * 0.2f) * sup_mod, 10.f, 500.f);
        cm->demand = clampf(cm->demand * 0.78f + cd->base_demand * 0.22f * dem_mod, 10.f, 500.f);

        /* Price responds to supply/demand ratio + volatility + event modifier */
        float ratio = cm->demand / (cm->supply + 1.0f);
        float noise = frand_range(1.0f - cm->volatility, 1.0f + cm->volatility);
        float target = cd->base_price * clampf(ratio, 0.45f, 2.60f) * prc_mod * noise;

        /* Corporate pressure nudges rare seeds & staple crops */
        if (cd->is_rare && e->corp_pressure > 30) {
            target *= 1.0f + ((float)(e->corp_pressure - 30) * 0.004f);
        }

        cm->price = clampf(cm->price * 0.45f + target * 0.55f, cd->base_price * 0.35f, cd->base_price * 3.50f);
        cm->seed_price = clampf(cd->base_seed_cost * (0.6f + 0.4f * (cm->price / cd->base_price)),
                                cd->base_seed_cost * 0.5f, cd->base_seed_cost * 2.5f);
        cm->event_mod = prc_mod;

        /* History ring buffer */
        cm->hist_idx = (uint8_t)((cm->hist_idx + 1) % PRICE_HISTORY_LEN);
        cm->history[cm->hist_idx] = cm->price;

        /* Regional price divergence */
        for (int r = 0; r < NUM_REGIONS; r++) {
            float base_r = (r == 0) ? 1.0f : (r == 1 ? 1.06f : (r == 2 ? 1.15f : 0.94f));
            cm->region_mult[r] = clampf(base_r * frand_range(0.95f, 1.05f), 0.75f, 1.45f);
        }

        total_health += (cm->price / cd->base_price);
    }

    /* Update Harvest Index */
    float avg_ratio = total_health / (float)NUM_CROPS;
    float idx_target = clampf(avg_ratio * 500.0f, 50.0f, 950.0f);
    e->harvest_index = clampf(e->harvest_index * 0.85f + idx_target * 0.15f, 0.0f, 1000.0f);

    /* Storage spoilage */
    float spoil_resist = 1.0f - (float)(w->farm.storage_level - 1) * 0.18f;
    for (int c = 0; c < NUM_CROPS; c++) {
        if (w->player.crops[c] > 0) {
            float chance = g_crops[c].spoil_rate * spoil_resist;
            if (frand_range(0.f, 1.f) < chance) {
                w->player.crops[c]--;
            }
        }
    }

    /* Daily bank interest & debt consequences */
    if (w->player.debt > 0.0f) {
        float rate = (w->player.bank_interest_rate > 0.0f) ? w->player.bank_interest_rate : 0.02f;
        float interest = w->player.debt * rate;
        if (w->player.cash >= interest) {
            w->player.cash -= interest;
        } else {
            w->player.debt += interest;
            if (w->player.reputation > 0) w->player.reputation--;
        }
    } else {
        w->player.achievements |= ACH_DEBT_FREE;
    }
    if (w->player.cash >= 1000.0f)  w->player.achievements |= ACH_THOUSAND_CLUB;
    if (w->player.cash >= 10000.0f) w->player.achievements |= ACH_TEN_K_BARON;
    if (w->farm.greenhouse_unlocked && w->farm.irrigation_level > 0 && w->farm.tractor_level > 0) {
        w->player.achievements |= ACH_FULL_UPGRADE;
    }

    /* Tick contracts */
    for (int i = 0; i < MAX_CONTRACTS; i++) {
        if (e->contracts[i].active) {
            if (e->contracts[i].days_left > 0) e->contracts[i].days_left--;
            else e->contracts[i].active = 0;
        }
    }
    if ((w->day % 5) == 0) {
        economy_generate_contracts(w);
    }
}

float economy_get_price(const GameWorld *w, int crop_id, RegionId region) {
    if (crop_id < 0 || crop_id >= NUM_CROPS) return 0.f;
    if (region < 0 || region >= NUM_REGIONS) region = REGION_VALLEY;
    return w->econ.crops[crop_id].price * w->econ.crops[crop_id].region_mult[region];
}

int economy_buy_seed(GameWorld *w, int crop_id, int qty) {
    if (crop_id < 0 || crop_id >= NUM_CROPS || qty <= 0) return 0;
    float cost = w->econ.crops[crop_id].seed_price * (float)qty;
    if (w->player.cash < cost) return 0;
    w->player.cash -= cost;
    w->player.seeds[crop_id] = (uint16_t)(w->player.seeds[crop_id] + qty);
    w->econ.crops[crop_id].demand += (float)qty * 0.15f;
    return 1;
}

int economy_sell_crop(GameWorld *w, int crop_id, int qty, RegionId region) {
    if (crop_id < 0 || crop_id >= NUM_CROPS || qty <= 0) return 0;
    if (w->player.crops[crop_id] < qty) return 0;
    float payout = economy_get_price(w, crop_id, region) * (float)qty;
    w->player.crops[crop_id] = (uint16_t)(w->player.crops[crop_id] - qty);
    w->player.cash += payout;
    w->player.total_sold += (uint32_t)qty;
    if (w->player.total_sold >= 25) w->player.achievements |= ACH_MARKET_SHARK;
    if (w->player.cash >= 1000.0f) w->player.achievements |= ACH_THOUSAND_CLUB;
    if (w->player.cash >= 10000.0f) w->player.achievements |= ACH_TEN_K_BARON;
    w->econ.crops[crop_id].supply += (float)qty * 0.35f;
    w->econ.crops[crop_id].price *= 0.992f; /* Player selling pressure */
    return 1;
}

void economy_generate_contracts(GameWorld *w) {
    for (int i = 0; i < MAX_CONTRACTS; i++) {
        if (!w->econ.contracts[i].active) {
            int c = rand() % NUM_CROPS;
            int r = 1 + (rand() % (NUM_REGIONS - 1));
            w->econ.contracts[i].crop_id = (uint8_t)c;
            w->econ.contracts[i].region_id = (uint8_t)r;
            w->econ.contracts[i].quantity = (uint16_t)(3 + (rand() % 8));
            w->econ.contracts[i].price_per_unit = economy_get_price(w, c, (RegionId)r) * 1.18f;
            w->econ.contracts[i].days_left = (uint8_t)(6 + (rand() % 8));
            w->econ.contracts[i].active = 1;
        }
    }
}

int economy_fulfill_contract(GameWorld *w, int idx) {
    if (idx < 0 || idx >= MAX_CONTRACTS) return 0;
    TradeContract *tc = &w->econ.contracts[idx];
    if (!tc->active) return 0;
    if (w->player.crops[tc->crop_id] < tc->quantity) return 0;
    w->player.crops[tc->crop_id] = (uint16_t)(w->player.crops[tc->crop_id] - tc->quantity);
    w->player.cash += tc->price_per_unit * (float)tc->quantity;
    if (w->player.reputation < 100) w->player.reputation += 2;
    tc->active = 0;
    return 1;
}

float economy_crop_trend(const GameWorld *w, int crop_id) {
    const CropMarketState *cm = &w->econ.crops[crop_id];
    if (cm->prev_price <= 0.01f) return 0.0f;
    return (cm->price - cm->prev_price) / cm->prev_price;
}
