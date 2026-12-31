#include "audio.h"

/*
 * PS2 SPU2 / audsrv audio manager interface.
 * Tracks seasonal music, location ambience, and gameplay SFX cues.
 * When ADPCM/WAV assets + audsrv.irx are packed on disc, wire audsrv_*
 * calls into these hooks without touching game logic.
 */

static MusicTrack   s_music = MUS_SPRING;
static AmbientTrack s_ambient = AMB_FARM;
static const char  *s_music_names[MUS_COUNT] = {
    "Spring Breeze", "Golden Fields", "Harvest Drift", "Frost Lullaby", "Exchange Pulse"
};

void audio_init(void) {
    s_music = MUS_SPRING;
    s_ambient = AMB_FARM;
}

void audio_set_music(MusicTrack track) {
    if (track < MUS_COUNT) {
        s_music = track;
    }
}

void audio_set_ambient(AmbientTrack amb) {
    if (amb < AMB_COUNT) {
        s_ambient = amb;
    }
}

void audio_play_sfx(SfxId sfx) {
    (void)sfx;
    /* Hook for audsrv_play_adpcm() when soundbank assets are added */
}

const char *audio_current_music_name(void) {
    return s_music_names[s_music];
}
