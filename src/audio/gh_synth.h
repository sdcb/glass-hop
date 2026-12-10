#ifndef GH_SYNTH_H
#define GH_SYNTH_H

#include <stdbool.h>
#include <stdint.h>

#define GH_AUDIO_SAMPLE_RATE 48000

typedef enum GhSfxId {
    GH_SFX_SELECT = 0,
    GH_SFX_STEP_LAND = 1,
    GH_SFX_HOP_0 = 2,
    GH_SFX_HOP_1 = 3,
    GH_SFX_HOP_2 = 4,
    GH_SFX_HOP_3 = 5,
    GH_SFX_HOP_4 = 6,
    GH_SFX_HOP_5 = 7,
    GH_SFX_UI_CLICK = 8,
    GH_SFX_UNDO = 9,
    GH_SFX_HINT = 10,
    GH_SFX_WIN = 11,
    GH_SFX_LOSE = 12,
    GH_SFX_COUNT = 13
} GhSfxId;

typedef struct GhSfxClip {
    float *samples; /* Mono 48kHz PCM float in [-1, 1] */
    int frame_count;
} GhSfxClip;

typedef struct GhSfxBank {
    GhSfxClip clips[GH_SFX_COUNT];
} GhSfxBank;

#define GH_BGM_MAX_NOTES 8
#define GH_BGM_DELAY_LEN 24000 /* 0.50s stereo echo tap @ 48kHz */

typedef struct GhBgmNote {
    bool active;
    float freq;
    float phase1;
    float phase2;
    float amp;
    float decay;
    float pan;
    float age;
} GhBgmNote;

typedef struct GhBgmSynth {
    uint32_t rng;
    float pad_phase[4];
    float lfo_phase;
    float chord_timer;
    int chord_idx;
    float next_note_timer;
    GhBgmNote notes[GH_BGM_MAX_NOTES];
    float delay_l[GH_BGM_DELAY_LEN];
    float delay_r[GH_BGM_DELAY_LEN];
    int delay_pos;
} GhBgmSynth;

/* Synthesize all glass marble & wood board sound effects into memory. */
void gh_synth_init_bank(GhSfxBank *bank);
void gh_synth_free_bank(GhSfxBank *bank);

/* Real-time soothing pentatonic glass wind-chime + warm pad BGM generator. */
void gh_bgm_init(GhBgmSynth *bgm, uint32_t seed);
void gh_bgm_render_stereo(GhBgmSynth *bgm, float *out_interleaved, int frames, int sample_rate, float volume);

#endif /* GH_SYNTH_H */
