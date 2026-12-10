#ifndef GH_AUDIO_H
#define GH_AUDIO_H

#include "audio/gh_synth.h"

#include <stdbool.h>

typedef struct GhAudioEngine GhAudioEngine;

GhAudioEngine *gh_audio_create(void);
void gh_audio_destroy(GhAudioEngine *audio);

void gh_audio_set_sfx(GhAudioEngine *audio, bool enabled, float volume);
void gh_audio_set_bgm(GhAudioEngine *audio, bool enabled, float volume);

/* Fire-and-forget low-latency playback. pan in [-1, 1] (left to right), gain in [0, 1.5]. */
void gh_audio_play_sfx(GhAudioEngine *audio, GhSfxId id, float pan, float gain);

#endif /* GH_AUDIO_H */
