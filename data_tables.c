#include "types.h"

const char *g_season_names[4] = { "Spring", "Summer", "Autumn", "Winter" };

const char *g_weather_names[7] = {
    "Sunny", "Cloudy", "Rain", "Storm", "Drought", "Fog", "Snow"
};

const char *g_region_names[NUM_REGIONS] = {
    "Valley Town", "River Port", "Capital", "Highlands"
};

const char *g_tool_names[TOOL_COUNT] = {
    "Hoe", "Seeds", "Water", "Fertilizer", "Weed", "Harvest"
};

/* 20 distinct crops with growth, season, water, soil, disease & market profiles */
const CropDef g_crops[NUM_CROPS] = {
    /* name              days smask water soil  dres  seed   price  dem   vol   spoil rare */
    { "Wheat",            5,  0x0D, 0.4f, 0.4f, 0.7f,  10.f,  28.f, 120.f, 0.08f, 0.01f, 0 },
    { "Corn",             6,  0x06, 0.6f, 0.5f, 0.6f,  15.f,  42.f, 100.f, 0.10f, 0.02f, 0 },
    { "Tomatoes",         4,  0x06, 0.7f, 0.6f, 0.4f,  18.f,  50.f,  85.f, 0.14f, 0.06f, 0 },
    { "Rice",             7,  0x03, 0.9f, 0.6f, 0.6f,  20.f,  60.f, 110.f, 0.09f, 0.01f, 0 },
    { "Sunflowers",       5,  0x02, 0.5f, 0.5f, 0.7f,  16.f,  48.f,  75.f, 0.12f, 0.02f, 0 },
    { "Potatoes",         6,  0x0D, 0.5f, 0.4f, 0.6f,  12.f,  34.f, 115.f, 0.07f, 0.02f, 0 },
    { "Carrots",          4,  0x05, 0.5f, 0.5f, 0.7f,  11.f,  30.f,  95.f, 0.08f, 0.03f, 0 },
    { "Pumpkins",         8,  0x04, 0.6f, 0.6f, 0.7f,  24.f,  82.f,  60.f, 0.16f, 0.01f, 0 },
    { "Barley",           5,  0x0D, 0.3f, 0.4f, 0.8f,   9.f,  26.f, 105.f, 0.07f, 0.01f, 0 },
    { "Soybeans",         6,  0x06, 0.5f, 0.5f, 0.6f,  17.f,  52.f,  90.f, 0.11f, 0.02f, 0 },
    { "Cotton",           8,  0x02, 0.6f, 0.6f, 0.5f,  28.f,  95.f,  70.f, 0.18f, 0.01f, 0 },
    { "Strawberries",     4,  0x01, 0.8f, 0.7f, 0.3f,  25.f,  78.f,  65.f, 0.20f, 0.08f, 0 },
    { "Watermelons",      7,  0x02, 0.8f, 0.6f, 0.5f,  30.f, 102.f,  55.f, 0.19f, 0.05f, 0 },
    { "Onions",           5,  0x05, 0.4f, 0.5f, 0.7f,  13.f,  36.f,  95.f, 0.09f, 0.02f, 0 },
    { "Peppers",          5,  0x06, 0.6f, 0.6f, 0.5f,  22.f,  68.f,  70.f, 0.15f, 0.05f, 0 },
    { "Lettuce",          3,  0x05, 0.7f, 0.5f, 0.4f,  10.f,  29.f,  90.f, 0.13f, 0.09f, 0 },
    { "Grapes",           9,  0x04, 0.5f, 0.7f, 0.5f,  40.f, 140.f,  50.f, 0.22f, 0.04f, 0 },
    { "Sugar Beet",       6,  0x04, 0.6f, 0.6f, 0.6f,  20.f,  62.f,  85.f, 0.12f, 0.02f, 0 },
    { "Coffee",          10,  0x0F, 0.7f, 0.8f, 0.4f,  55.f, 195.f,  45.f, 0.26f, 0.01f, 1 },
    { "Ind. Fibre",       7,  0x07, 0.4f, 0.5f, 0.8f,  32.f, 118.f,  60.f, 0.17f, 0.01f, 1 }
};

/* 32 world events affecting supply, demand, prices, weather and the Harvest Index */
const WorldEventDef g_events[NUM_EVENTS] = {
    /* name                     rumor                                    sev dur prob  fc  crop sup   dem   prc   hidx  wx */
    { "Drought",               "Dry winds sweep the highlands.",          3,  6, 0.08f, 1, -1, 0.65f, 1.25f, 1.35f, -35.f, WEATHER_DROUGHT + 1 },
    { "Valley Flood",          "River gauge rising fast upstream.",       3,  4, 0.06f, 1, -1, 0.60f, 1.15f, 1.30f, -40.f, WEATHER_STORM + 1 },
    { "Bumper Harvest",        "Record yields reported across farms.",    2,  5, 0.09f, 1, -1, 1.45f, 0.90f, 0.72f, +30.f, WEATHER_SUNNY + 1 },
    { "Wheat Rust",            "Orange spots seen on winter wheat.",      2,  5, 0.07f, 1,  0, 0.55f, 0.85f, 1.20f, -15.f, 0 },
    { "Corn Blight",           "Stalks turning brittle in the east.",     2,  5, 0.07f, 1,  1, 0.58f, 0.88f, 1.22f, -15.f, 0 },
    { "Transport Strike",      "Rail union threatens a weeklong halt.",   3,  6, 0.06f, 1, -1, 0.80f, 1.30f, 1.28f, -25.f, 0 },
    { "Seed Shortage",         "Suppliers whisper of empty vaults.",      3,  5, 0.05f, 1, -1, 0.85f, 1.10f, 1.40f, -20.f, 0 },
    { "Gov. Grain Subsidy",    "Capital debating farmer stipends.",       2,  7, 0.06f, 1,  0, 1.10f, 1.25f, 1.18f, +20.f, 0 },
    { "Fertilizer Boom",       "New mineral vein lowers feed cost.",      1,  6, 0.07f, 1, -1, 1.25f, 1.05f, 0.90f, +18.f, 0 },
    { "Locust Swarm",          "Dark clouds humming over the south.",     4,  4, 0.03f, 0, -1, 0.45f, 1.30f, 1.55f, -60.f, 0 },
    { "Early Frost",           "Sharp chill drifting down the pass.",     3,  3, 0.05f, 1, -1, 0.70f, 1.10f, 1.25f, -22.f, WEATHER_SNOW + 1 },
    { "Heatwave",              "Thermometers breaking seasonal highs.",   2,  4, 0.06f, 1, -1, 0.82f, 1.18f, 1.15f, -12.f, WEATHER_DROUGHT + 1 },
    { "Market Panic",          "Brokers dumping futures at dusk.",        4,  4, 0.04f, 0, -1, 1.20f, 0.65f, 0.62f, -55.f, 0 },
    { "Speculator Bubble",     "City traders bidding up every sack.",     3,  5, 0.05f, 1, -1, 0.95f, 1.45f, 1.48f, +25.f, 0 },
    { "Rail Expansion",        "New depot opens toward the port.",        2,  8, 0.05f, 1, -1, 1.05f, 1.22f, 1.15f, +28.f, 0 },
    { "Export Tariff",         "Port customs raising grain duties.",      2,  6, 0.06f, 1,  3, 1.15f, 0.78f, 0.82f, -14.f, 0 },
    { "River Pollution",       "Unusual foam near the old facility.",     3,  5, 0.04f, 0,  3, 0.60f, 0.95f, 1.28f, -32.f, WEATHER_FOG + 1 },
    { "Soil Miracle",          "Fields yield unexpectedly rich loam.",    2,  6, 0.05f, 0, -1, 1.35f, 1.08f, 0.92f, +38.f, 0 },
    { "Berry Festival",        "Town bakers stocking sweet fruit.",       1,  4, 0.08f, 1, 11, 1.00f, 1.60f, 1.42f, +12.f, 0 },
    { "Wine Boom",             "Taverns across the valley buy grapes.",   2,  6, 0.06f, 1, 16, 0.95f, 1.55f, 1.45f, +14.f, 0 },
    { "Coffee Craze",          "Capital cafes pay steep premiums.",       3,  5, 0.05f, 1, 18, 0.85f, 1.70f, 1.55f, +18.f, 0 },
    { "Textile Demand",        "Looms running double shifts.",            2,  6, 0.06f, 1, 10, 0.90f, 1.45f, 1.32f, +12.f, 0 },
    { "Fibre Contract",        "Industry seeks tough natural ropes.",     2,  6, 0.05f, 1, 19, 0.90f, 1.50f, 1.38f, +15.f, 0 },
    { "Tomato Surplus",        "Every porch stacked with red crates.",    1,  4, 0.07f, 1,  2, 1.55f, 0.90f, 0.68f,  -8.f, 0 },
    { "Potato Famine Rumor",   "Root cellars failing in the hills.",      3,  5, 0.04f, 1,  5, 0.50f, 1.35f, 1.50f, -28.f, 0 },
    { "Sugar Tax",             "Refineries pausing sweet imports.",       2,  5, 0.05f, 1, 17, 1.10f, 0.75f, 0.84f, -10.f, 0 },
    { "Syndicate Buyout",      "Quiet agents purchasing seed stock.",     3,  6, 0.04f, 0, -1, 0.75f, 1.35f, 1.35f, -30.f, WEATHER_FOG + 1 },
    { "Underground Swap",      "Lanterns seen in the forest at night.",   2,  4, 0.04f, 0, 18, 1.15f, 1.25f, 1.12f, +16.f, 0 },
    { "Weather Anomaly",       "Forecast maps refuse to agree.",          3,  4, 0.04f, 0, -1, 0.85f, 1.10f, 1.20f, -24.f, WEATHER_STORM + 1 },
    { "Credit Crunch",         "Banks calling in overdue farm loans.",    3,  6, 0.05f, 1, -1, 0.95f, 0.75f, 0.78f, -28.f, 0 },
    { "Autumn Fair",           "Prize pumpkins fetch triple gold.",       2,  4, 0.07f, 1,  7, 1.00f, 1.65f, 1.50f, +20.f, 0 },
    { "Index Surge",           "All boards flash green simultaneously.",  4,  3, 0.03f, 0, -1, 1.10f, 1.50f, 1.35f, +50.f, WEATHER_SUNNY + 1 }
};

/* 20 named NPCs */
const NPCDef g_npc_defs[NUM_NPCS] = {
    { "Arthur Hale",    "Wheat Farmer",     "Stubborn",     "06:00 Field",  1,  0, 1200.f,  300.f, "Wheat pays the bills, even when it shouldn't." },
    { "Clara Vance",    "Seed Merchant",    "Sharp",        "08:00 Shop",   0,  4, 2400.f,    0.f, "Buy seeds in winter. Sell fear in summer." },
    { "Owen Mercer",    "Corn Grower",      "Optimistic",   "06:30 Field",  1,  1,  900.f,  800.f, "Next season will clear my ledger. Always does." },
    { "Mina Sato",      "Rice Specialist",  "Methodical",   "07:00 River",  1,  3, 1800.f,  150.f, "Watch the river level before you plant rice." },
    { "Victor Kane",    "Corp Agent",       "Secretive",    "11:00 Market", 0, 18, 8000.f,    0.f, "The Harvest Index is... merely a courtesy metric." },
    { "Edda Brooks",    "Veg Farmer",       "Cheerful",     "06:00 Garden", 1,  2, 1100.f,  100.f, "Fresh tomatoes never last long in a boom." },
    { "Tomas Reed",     "Blacksmith",       "Gruff",        "09:00 Forge",  0,  8, 1600.f,  200.f, "Sharp tools save you more than lucky prices." },
    { "Nora Finch",     "Market Prophet",   "Enigmatic",    "13:00 Station",0, 16, 2200.f,    0.f, "Count the crows before the bell rings Tuesday." },
    { "Gideon Pike",    "Grain Hoarder",    "Paranoid",     "10:00 Silo",   1,  8, 2500.f,  600.f, "Never sell your last bushel to a smiling man." },
    { "Hana Mori",      "Botanist",         "Curious",      "08:30 Ghouse", 1, 19, 1700.f,  250.f, "The old facility kept seeds that ignore frost." },
    { "Felix Grant",    "Cotton Baron",     "Ambitious",    "07:30 Fields", 1, 10, 3200.f, 1200.f, "Scale beats caution when the looms wake up." },
    { "Lydia Shaw",     "Tavern Keeper",    "Warm",         "16:00 Tavern", 0, 16, 1500.f,  100.f, "Every rumor in town buys a drink here first." },
    { "Bram Cole",      "Potato Farmer",    "Tired",        "06:00 Hills",  1,  5,  700.f,  950.f, "The bank calls twice a week now." },
    { "Sora Kim",       "Berry Grower",     "Energetic",    "07:00 Slope",  1, 11, 1400.f,  200.f, "Quick crops mean quick cash in spring!" },
    { "Edgar Moss",     "Station Master",   "Punctual",     "08:00 Train",  0,  0, 1300.f,    0.f, "Freight delays double prices faster than rain." },
    { "Iris Bell",      "Soybean Farmer",   "Pragmatic",    "06:30 East",   1,  9, 1600.f,  300.f, "Rotate your crops or the soil stops listening." },
    { "Jonas Ward",     "Melon Grower",     "Bold",         "07:00 South",  1, 12, 1350.f,  400.f, "High risk, high sugar, high payout." },
    { "Tessa Dunn",     "General Store",    "Friendly",     "08:00 Store",  0,  6, 2000.f,    0.f, "People always buy onions when panic hits." },
    { "Silas Crow",     "Sugar Refiner",    "Calculating",  "10:00 Wareh.", 1, 17, 2900.f,  500.f, "Contracts lock profit before the storm hits." },
    { "Maren Vale",     "Coffee Trader",    "Mysterious",   "18:00 Forest", 1, 18, 4200.f,    0.f, "Ask no questions about the green ledger." }
};

/* 16 explorable world locations */
const WorldLocation g_locations[NUM_LOCATIONS] = {
    { "Player Farm",          "Your homestead and fields.",          0,    0, 0 },
    { "Central Town",         "The bustling rural square.",         40,   10, 0 },
    { "Seed Merchant",        "Clara's seed & sapling stall.",      48,   12, 0 },
    { "General Store",        "Tools, fertilizer & daily goods.",   44,   20, 0 },
    { "Agricultural Market",  "Live commodity trading floor.",      52,    5, 0 },
    { "Equipment Dealer",     "Irrigation & farm machinery.",       60,   14, 0 },
    { "Blacksmith",           "Tool upgrades and repairs.",         36,   24, 0 },
    { "Tavern",               "Rumors, forecasts & locals.",        30,   12, 0 },
    { "Train Station",        "Regional freight to Port/Capital.",  75,    0, 0 },
    { "River",                "Fresh water & rice paddies.",       -25,   30, 0 },
    { "Forest",               "Wild herbs and quiet lanterns.",    -40,  -30, 0 },
    { "East Fields",          "NPC-owned grain terraces.",          60,  -25, 0 },
    { "Warehouse",            "Bulk commodity storage.",            68,   18, 0 },
    { "Greenhouse Area",      "Climate-controlled plots.",         -15,  -20, 0 },
    { "Abandoned Facility",   "Locked labs & old Index charts.",   -55,  -50, 1 },
    { "Underground Vault",    "Hidden seed trading network.",      -48,  -38, 1 }
};
