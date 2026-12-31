#ifndef TYPES_H
#define TYPES_H

#include <stdint.h>

#define NUM_CROPS          20
#define NUM_EVENTS         32
#define NUM_NPCS           20
#define NUM_LOCATIONS      16
#define NUM_REGIONS        4
#define PRICE_HISTORY_LEN  30
#define FARM_W             10
#define FARM_H             8
#define MAX_ACTIVE_EVENTS  4
#define MAX_CONTRACTS      6
#define DAYS_PER_SEASON    30
#define SAVE_MAGIC         0x48415648 /* "HAVH" */
#define SAVE_VERSION       1

typedef enum {
    SEASON_SPRING = 0,
    SEASON_SUMMER = 1,
    SEASON_AUTUMN = 2,
    SEASON_WINTER = 3
} Season;

typedef enum {
    WEATHER_SUNNY = 0,
    WEATHER_CLOUDY,
    WEATHER_RAIN,
    WEATHER_STORM,
    WEATHER_DROUGHT,
    WEATHER_FOG,
    WEATHER_SNOW
} Weather;

typedef enum {
    TOOL_HOE = 0,
    TOOL_SEED,
    TOOL_WATER,
    TOOL_FERTILIZE,
    TOOL_WEED,
    TOOL_HARVEST,
    TOOL_COUNT
} ToolType;

typedef enum {
    STATE_BOOT = 0,
    STATE_TITLE,
    STATE_MAIN_MENU,
    STATE_PLAYING,
    STATE_MARKET,
    STATE_PAUSE,
    STATE_NPC_DIALOG,
    STATE_MAP,
    STATE_TOWN,
    STATE_BANK,
    STATE_HELP,
    STATE_GOALS
} GameState;

typedef enum {
    REGION_VALLEY = 0,   /* Local town */
    REGION_PORT,         /* River/train export hub */
    REGION_CAPITAL,      /* High demand urban market */
    REGION_HIGHLAND      /* Grain & livestock terrace */
} RegionId;

typedef struct {
    const char *name;
    uint8_t  growth_days;
    uint8_t  season_mask;      /* bit0=Spr, bit1=Sum, bit2=Aut, bit3=Win */
    float    water_need;       /* 0.2 - 1.0 */
    float    soil_need;        /* 0.2 - 1.0 */
    float    disease_resist;   /* 0.0 - 1.0 */
    float    base_seed_cost;
    float    base_price;
    float    base_demand;      /* units/day baseline */
    float    volatility;       /* 0.02 - 0.30 */
    float    spoil_rate;       /* daily spoilage in basic storage */
    uint8_t  is_rare;          /* connected to Harvest Index mystery */
} CropDef;

typedef struct {
    const char *name;
    const char *rumor;
    uint8_t  severity;         /* 1=minor, 2=moderate, 3=major, 4=catastrophic */
    uint8_t  duration_days;
    float    probability;      /* relative weight */
    uint8_t  forecastable;     /* 1 if rumors warn the player */
    int8_t   target_crop;      /* -1 for all crops */
    float    supply_mult;
    float    demand_mult;
    float    price_mult;
    float    harvest_idx_delta;
    uint8_t  forces_weather;   /* 0=none, else Weather+1 */
} WorldEventDef;

typedef struct {
    uint8_t  event_id;
    uint8_t  days_left;
    uint8_t  severity;
    uint8_t  announced;
} ActiveEvent;

typedef struct {
    float    price;
    float    prev_price;
    float    seed_price;
    float    history[PRICE_HISTORY_LEN];
    uint8_t  hist_idx;
    float    supply;
    float    demand;
    float    volatility;
    float    event_mod;
    float    region_mult[NUM_REGIONS];
} CropMarketState;

typedef struct {
    uint8_t  crop_id;
    uint8_t  region_id;
    uint16_t quantity;
    float    price_per_unit;
    uint8_t  days_left;
    uint8_t  active;
} TradeContract;

typedef struct {
    CropMarketState crops[NUM_CROPS];
    ActiveEvent     active_events[MAX_ACTIVE_EVENTS];
    TradeContract   contracts[MAX_CONTRACTS];
    float           harvest_index;      /* 0.0 - 1000.0 */
    float           harvest_index_prev;
    uint8_t         mystery_clues;      /* bitmask of discovered clues */
    uint8_t         corp_pressure;      /* 0 - 100 hidden corporate manipulation */
    uint8_t         next_forecast_event;
    uint8_t         forecast_days_away;
    RegionId        current_region;
} EconomyState;

typedef struct {
    uint8_t  tilled;
    uint8_t  watered;
    uint8_t  fertilized;
    uint8_t  weeds;
    uint8_t  irrigated;
    uint8_t  greenhouse;
    uint8_t  diseased;
    int8_t   crop_id;          /* -1 if empty */
    int8_t   last_crop_id;     /* for crop rotation bonus */
    uint8_t  growth_stage;     /* 0..4 (4 = harvestable) */
    uint8_t  days_grown;
    float    fertility;        /* 0.1 - 1.5 */
    float    quality;          /* 0.5 - 2.0 */
} FarmPlot;

typedef struct {
    FarmPlot plots[FARM_H][FARM_W];
    uint8_t  storage_level;    /* 1..5 reduces spoilage & adds capacity */
    uint8_t  greenhouse_unlocked;
    uint8_t  irrigation_level;
    uint8_t  tractor_level;    /* 0=hand, 1=row(3), 2=wide(5) */
    uint8_t  hired_workers;
} FarmState;

typedef struct {
    const char *name;
    const char *occupation;
    const char *personality;
    const char *schedule;
    uint8_t  is_farmer;
    uint8_t  specialty_crop;
    float    start_cash;
    float    start_debt;
    const char *dialog_line;
} NPCDef;

typedef struct {
    float    cash;
    float    debt;
    int8_t   relationship;     /* -100 .. 100 */
    uint8_t  specialty_crop;
    uint8_t  farm_size;        /* 1..10 */
    uint8_t  generation;       /* increments when NPC retires & is replaced */
    uint8_t  status;           /* 0=stable, 1=expanding, 2=struggling, 3=bankrupt */
    float    last_profit;
} NPCState;

typedef struct {
    const char *name;
    const char *desc;
    int16_t  x, z;
    uint8_t  is_hidden;
} WorldLocation;

typedef struct {
    float    cash;
    float    debt;
    int16_t  px, pz;           /* player position on farm/world */
    uint8_t  cursor_x, cursor_y;
    uint8_t  facing;           /* 0=S, 1=E, 2=N, 3=W */
    ToolType active_tool;
    uint8_t  selected_seed;
    uint16_t seeds[NUM_CROPS];
    uint16_t crops[NUM_CROPS];
    uint8_t  current_location;
    uint8_t  reputation;       /* 0..100 */
    uint8_t  energy;           /* 0..100 */
    uint8_t  difficulty;       /* 0=Easy, 1=Normal, 2=Tycoon */
    uint32_t total_harvested;
    uint32_t total_sold;
    uint32_t achievements;     /* bitmask of unlocked milestones */
    uint8_t  obj_crop_id;      /* active daily objective target crop */
    uint8_t  obj_target;
    uint8_t  obj_progress;
    uint8_t  tutorial_shown;
    float    bank_interest_rate;
} PlayerState;

typedef struct {
    uint32_t     magic;
    uint16_t     version;
    uint16_t     year;
    uint8_t      season;
    uint8_t      day;
    uint8_t      weather;
    uint8_t      hour;         /* 6..23 */
    PlayerState  player;
    FarmState    farm;
    EconomyState econ;
    NPCState     npcs[NUM_NPCS];
    uint32_t     checksum;
} GameWorld;

extern const CropDef       g_crops[NUM_CROPS];
extern const WorldEventDef g_events[NUM_EVENTS];
extern const NPCDef        g_npc_defs[NUM_NPCS];
extern const WorldLocation g_locations[NUM_LOCATIONS];
extern const char         *g_season_names[4];
extern const char         *g_weather_names[7];
extern const char         *g_region_names[NUM_REGIONS];
extern const char         *g_tool_names[TOOL_COUNT];

/* Achievement bits */
#define ACH_FIRST_HARVEST  (1u << 0)
#define ACH_THOUSAND_CLUB  (1u << 1)
#define ACH_TEN_K_BARON    (1u << 2)
#define ACH_HARVEST_50     (1u << 3)
#define ACH_DEBT_FREE      (1u << 4)
#define ACH_MARKET_SHARK   (1u << 5)
#define ACH_RARE_GROWER    (1u << 6)
#define ACH_FULL_UPGRADE   (1u << 7)

#endif /* TYPES_H */
