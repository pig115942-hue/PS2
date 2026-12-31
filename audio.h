#ifndef AUDIO_H
#define AUDIO_H

#include "types.h"

typedef enum {
    MUS_SPRING = 0,
    MUS_SUMMER,
    MUS_AUTUMN,
    MUS_WINTER,
    MUS_MARKET,
    MUS_COUNT
} MusicTrack;

typedef enum {
    AMB_FARM = 0,
    AMB_TOWN,
    AMB_RIVER,
    AMB_FOREST,
    AMB_STORM,
    AMB_COUNT
} AmbientTrack;

typedef enum {
    SFX_PLANT = 0,
    SFX_WATER,
    SFX_HARVEST,
    SFX_SELL,
    SFX_BUY,
    SFX_UI_MOVE,
    SFX_UI_OK,
    SFX_EVENT_WARN,
    SFX_COUNT
} SfxId;

void audio_init(void);
void audio_set_music(MusicTrack track);
void audio_set_ambient(AmbientTrack amb);
void audio_play_sfx(SfxId sfx);
const char *audio_current_music_name(void);

#endif
