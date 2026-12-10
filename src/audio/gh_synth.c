#include "audio/gh_synth.h"
#include "core/gh_math.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static float synth_rand_signed(uint32_t *rng) {
    uint32_t x = *rng ? *rng : 0x52C31A9Bu;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *rng = x;
    return ((float)(x & 0xFFFFu) / 32767.5f) - 1.0f;
}

static void add_modal_hit(
    float *buf,
    int total_frames,
    int offset_frames,
    float gain,
    float glass_pitch,
    float wood_mix,
    float glass_mix,
    float decay_scale,
    uint32_t *rng)
{
    /* Glass sphere inharmonic modes (Hz) */
    static const float glass_freqs[6] = { 2680.0f, 3890.0f, 5140.0f, 6720.0f, 8340.0f, 10250.0f };
    static const float glass_amps[6]  = { 0.42f,   0.30f,   0.22f,   0.15f,   0.09f,   0.05f };
    static const float glass_taus[6]  = { 0.044f,  0.032f,  0.024f,  0.017f,  0.012f,  0.008f };

    /* Hardwood board cavity modes (Hz) */
    static const float wood_freqs[4]  = { 210.0f, 435.0f, 780.0f, 1340.0f };
    static const float wood_amps[4]   = { 0.55f,  0.40f,  0.22f,  0.11f };
    static const float wood_taus[4]   = { 0.032f, 0.022f, 0.014f, 0.009f };

    float g_phase[6], w_phase[4];
    for (int i = 0; i < 6; ++i) g_phase[i] = synth_rand_signed(rng) * 0.4f;
    for (int i = 0; i < 4; ++i) w_phase[i] = 0.0f;

    int dur = (int)(0.22f * GH_AUDIO_SAMPLE_RATE * decay_scale);
    if (offset_frames + dur > total_frames) dur = total_frames - offset_frames;
    if (dur <= 0) return;

    const float inv_sr = 1.0f / (float)GH_AUDIO_SAMPLE_RATE;

    for (int n = 0; n < dur; ++n) {
        float t = (float)n * inv_sr;
        /* Smooth 0.25ms impact attack */
        float env_atk = t < 0.00025f ? (t / 0.00025f) : 1.0f;

        /* Short crisp impact click */
        float click = 0.0f;
        if (t < 0.0022f) {
            float noise = synth_rand_signed(rng);
            click = noise * expf(-t / 0.00042f) * 0.36f;
        }

        float glass = 0.0f;
        for (int k = 0; k < 6; ++k) {
            float f = glass_freqs[k] * glass_pitch;
            if (f > 18000.0f) continue;
            float env = expf(-t / (glass_taus[k] * decay_scale));
            glass += sinf(GH_TAU * f * t + g_phase[k]) * glass_amps[k] * env;
        }

        float wood = 0.0f;
        for (int k = 0; k < 4; ++k) {
            /* Subtle pitch drop on wood body impact */
            float f = wood_freqs[k] * (1.0f + 0.08f * expf(-t / 0.004f));
            float env = expf(-t / (wood_taus[k] * decay_scale));
            wood += sinf(GH_TAU * f * t + w_phase[k]) * wood_amps[k] * env;
        }

        buf[offset_frames + n] += (glass * glass_mix + wood * wood_mix + click) * env_atk * gain;
    }
}

static void add_chime_note(
    float *buf,
    int total_frames,
    int offset_frames,
    float freq,
    float gain,
    float tau)
{
    int dur = (int)(tau * 5.2f * GH_AUDIO_SAMPLE_RATE);
    if (offset_frames + dur > total_frames) dur = total_frames - offset_frames;
    if (dur <= 0) return;

    const float inv_sr = 1.0f / (float)GH_AUDIO_SAMPLE_RATE;
    for (int n = 0; n < dur; ++n) {
        float t = (float)n * inv_sr;
        float atk = t < 0.004f ? (t / 0.004f) : 1.0f;
        float e1 = expf(-t / tau);
        float e2 = expf(-t / (tau * 0.45f));
        float e3 = expf(-t / (tau * 0.16f));

        /* Glass bell / celesta partials */
        float s = sinf(GH_TAU * freq * t) * 0.68f * e1
                + sinf(GH_TAU * freq * 2.0f * t) * 0.24f * e2
                + sinf(GH_TAU * freq * 3.004f * t) * 0.11f * e3
                + sinf(GH_TAU * freq * 4.98f * t) * 0.05f * expf(-t / 0.035f);
        buf[offset_frames + n] += s * atk * gain;
    }
}

static void normalize_clip(GhSfxClip *clip, float target_peak) {
    float peak = 0.0f;
    for (int i = 0; i < clip->frame_count; ++i) {
        float a = fabsf(clip->samples[i]);
        if (a > peak) peak = a;
    }
    if (peak > 1e-5f) {
        float scale = target_peak / peak;
        for (int i = 0; i < clip->frame_count; ++i) {
            clip->samples[i] = tanhf(clip->samples[i] * scale);
        }
    }
}

static void alloc_clip(GhSfxClip *clip, float seconds) {
    clip->frame_count = (int)(seconds * GH_AUDIO_SAMPLE_RATE);
    clip->samples = (float *)calloc((size_t)clip->frame_count, sizeof(float));
}

void gh_synth_init_bank(GhSfxBank *bank) {
    memset(bank, 0, sizeof(*bank));
    uint32_t rng = 0x7A41D935u;

    /* 1. Select / lift marble: delicate crisp glass fingertip tap */
    alloc_clip(&bank->clips[GH_SFX_SELECT], 0.14f);
    add_modal_hit(bank->clips[GH_SFX_SELECT].samples, bank->clips[GH_SFX_SELECT].frame_count,
                  0, 0.72f, 1.24f, 0.18f, 0.95f, 0.72f, &rng);
    add_chime_note(bank->clips[GH_SFX_SELECT].samples, bank->clips[GH_SFX_SELECT].frame_count,
                   0, 1174.66f, 0.14f, 0.045f);
    normalize_clip(&bank->clips[GH_SFX_SELECT], 0.42f);

    /* 2. Single-step roll into wooden hole: warm wood seat + gentle glass settle micro-bounce */
    alloc_clip(&bank->clips[GH_SFX_STEP_LAND], 0.24f);
    add_modal_hit(bank->clips[GH_SFX_STEP_LAND].samples, bank->clips[GH_SFX_STEP_LAND].frame_count,
                  0, 0.90f, 0.92f, 0.85f, 0.42f, 0.95f, &rng);
    add_modal_hit(bank->clips[GH_SFX_STEP_LAND].samples, bank->clips[GH_SFX_STEP_LAND].frame_count,
                  (int)(0.036f * GH_AUDIO_SAMPLE_RATE), 0.24f, 1.05f, 0.65f, 0.45f, 0.60f, &rng);
    normalize_clip(&bank->clips[GH_SFX_STEP_LAND], 0.62f);

    /* 3. Multi-hop landings: crystalline glass-on-wood rising pentatonic cascade! */
    static const float hop_ratios[6] = { 1.000f, 1.125f, 1.250f, 1.500f, 1.667f, 2.000f };
    static const float hop_bell_hz[6] = { 587.33f, 659.25f, 739.99f, 880.00f, 987.77f, 1174.66f };
    for (int h = 0; h < 6; ++h) {
        GhSfxClip *c = &bank->clips[GH_SFX_HOP_0 + h];
        alloc_clip(c, 0.34f);
        /* Crisp glass-wood strike */
        add_modal_hit(c->samples, c->frame_count, 0, 1.0f,
                      0.96f * (0.94f + 0.14f * (float)h), 0.58f, 0.92f, 1.05f, &rng);
        /* Subtle musical crystalline shimmer following pentatonic scale */
        add_chime_note(c->samples, c->frame_count, 0, hop_bell_hz[h] * 2.0f, 0.26f, 0.085f);
        /* Tiny realistic marble settle tick 30ms later */
        add_modal_hit(c->samples, c->frame_count,
                      (int)(0.030f * GH_AUDIO_SAMPLE_RATE), 0.20f,
                      1.10f * hop_ratios[h], 0.45f, 0.55f, 0.50f, &rng);
        normalize_clip(c, 0.72f + (float)h * 0.025f);
    }

    /* 4. UI click: soft wooden button tactile click */
    alloc_clip(&bank->clips[GH_SFX_UI_CLICK], 0.09f);
    add_modal_hit(bank->clips[GH_SFX_UI_CLICK].samples, bank->clips[GH_SFX_UI_CLICK].frame_count,
                  0, 0.65f, 1.35f, 0.72f, 0.25f, 0.48f, &rng);
    normalize_clip(&bank->clips[GH_SFX_UI_CLICK], 0.36f);

    /* 5. Undo: gentle descending two-chime */
    alloc_clip(&bank->clips[GH_SFX_UNDO], 0.42f);
    add_chime_note(bank->clips[GH_SFX_UNDO].samples, bank->clips[GH_SFX_UNDO].frame_count,
                   0, 739.99f, 0.45f, 0.10f);
    add_chime_note(bank->clips[GH_SFX_UNDO].samples, bank->clips[GH_SFX_UNDO].frame_count,
                   (int)(0.075f * GH_AUDIO_SAMPLE_RATE), 587.33f, 0.52f, 0.14f);
    normalize_clip(&bank->clips[GH_SFX_UNDO], 0.48f);

    /* 6. Hint: luminous ascending sparkle */
    alloc_clip(&bank->clips[GH_SFX_HINT], 0.52f);
    add_chime_note(bank->clips[GH_SFX_HINT].samples, bank->clips[GH_SFX_HINT].frame_count,
                   0, 739.99f, 0.40f, 0.12f);
    add_chime_note(bank->clips[GH_SFX_HINT].samples, bank->clips[GH_SFX_HINT].frame_count,
                   (int)(0.070f * GH_AUDIO_SAMPLE_RATE), 987.77f, 0.46f, 0.15f);
    add_chime_note(bank->clips[GH_SFX_HINT].samples, bank->clips[GH_SFX_HINT].frame_count,
                   (int)(0.140f * GH_AUDIO_SAMPLE_RATE), 1479.98f, 0.38f, 0.20f);
    normalize_clip(&bank->clips[GH_SFX_HINT], 0.52f);

    /* 7. Win: joyful warm pentatonic glass wind-chime arpeggio */
    alloc_clip(&bank->clips[GH_SFX_WIN], 2.20f);
    static const float win_notes[6] = { 587.33f, 739.99f, 880.00f, 1174.66f, 1479.98f, 1760.00f };
    for (int i = 0; i < 6; ++i) {
        int off = (int)((float)i * 0.115f * GH_AUDIO_SAMPLE_RATE);
        add_chime_note(bank->clips[GH_SFX_WIN].samples, bank->clips[GH_SFX_WIN].frame_count,
                       off, win_notes[i], 0.42f, 0.38f + (float)i * 0.06f);
        add_modal_hit(bank->clips[GH_SFX_WIN].samples, bank->clips[GH_SFX_WIN].frame_count,
                      off, 0.25f, 1.0f + (float)i * 0.1f, 0.20f, 0.85f, 0.85f, &rng);
    }
    normalize_clip(&bank->clips[GH_SFX_WIN], 0.72f);

    /* 8. Lose: gentle encouraging soft resolution (never harsh) */
    alloc_clip(&bank->clips[GH_SFX_LOSE], 1.25f);
    add_chime_note(bank->clips[GH_SFX_LOSE].samples, bank->clips[GH_SFX_LOSE].frame_count,
                   0, 659.25f, 0.42f, 0.24f);
    add_chime_note(bank->clips[GH_SFX_LOSE].samples, bank->clips[GH_SFX_LOSE].frame_count,
                   (int)(0.20f * GH_AUDIO_SAMPLE_RATE), 587.33f, 0.42f, 0.28f);
    add_chime_note(bank->clips[GH_SFX_LOSE].samples, bank->clips[GH_SFX_LOSE].frame_count,
                   (int)(0.42f * GH_AUDIO_SAMPLE_RATE), 440.00f, 0.48f, 0.42f);
    normalize_clip(&bank->clips[GH_SFX_LOSE], 0.56f);
}

void gh_synth_free_bank(GhSfxBank *bank) {
    for (int i = 0; i < GH_SFX_COUNT; ++i) {
        free(bank->clips[i].samples);
        bank->clips[i].samples = NULL;
        bank->clips[i].frame_count = 0;
    }
}

void gh_bgm_init(GhBgmSynth *bgm, uint32_t seed) {
    memset(bgm, 0, sizeof(*bgm));
    bgm->rng = seed ? seed : 0x2468ACE1u;
    bgm->next_note_timer = 0.6f;
    bgm->chord_idx = 0;
}

void gh_bgm_render_stereo(GhBgmSynth *bgm, float *out_interleaved, int frames, int sample_rate, float volume) {
    if (volume <= 0.0005f || frames <= 0 || sample_rate <= 0) return;

    /* D-major pentatonic chords (warm sunlit wooden room mood) */
    static const float pad_chords[4][4] = {
        { 146.83f, 220.00f, 293.66f, 369.99f }, /* Dmaj */
        { 123.47f, 185.00f, 293.66f, 329.63f }, /* Bm7 */
        { 196.00f, 246.94f, 293.66f, 369.99f }, /* Gmaj7 */
        { 164.81f, 220.00f, 293.66f, 329.63f }  /* Asus4/A */
    };
    static const float chime_scale[9] = {
        293.66f, 329.63f, 369.99f, 440.00f, 493.88f,
        587.33f, 659.25f, 739.99f, 880.00f
    };

    const float inv_sr = 1.0f / (float)sample_rate;

    for (int i = 0; i < frames; ++i) {
        bgm->chord_timer += inv_sr;
        if (bgm->chord_timer >= 8.5f) {
            bgm->chord_timer -= 8.5f;
            bgm->chord_idx = (bgm->chord_idx + 1) & 3;
        }

        /* Spawn delicate pentatonic glass harp / wind-chime note every 1.1 - 2.6 seconds */
        bgm->next_note_timer -= inv_sr;
        if (bgm->next_note_timer <= 0.0f) {
            float r01 = (synth_rand_signed(&bgm->rng) + 1.0f) * 0.5f;
            bgm->next_note_timer = 1.05f + r01 * 1.55f;
            for (int slot = 0; slot < GH_BGM_MAX_NOTES; ++slot) {
                if (!bgm->notes[slot].active) {
                    int idx = (int)(((synth_rand_signed(&bgm->rng) + 1.0f) * 0.5f) * 8.999f);
                    if (idx < 0) idx = 0;
                    if (idx > 8) idx = 8;
                    GhBgmNote *n = &bgm->notes[slot];
                    n->active = true;
                    n->freq = chime_scale[idx];
                    n->phase1 = 0.0f;
                    n->phase2 = 0.0f;
                    n->amp = 0.10f + 0.05f * ((synth_rand_signed(&bgm->rng) + 1.0f) * 0.5f);
                    n->decay = 0.85f + 0.55f * ((synth_rand_signed(&bgm->rng) + 1.0f) * 0.5f);
                    n->pan = synth_rand_signed(&bgm->rng) * 0.55f;
                    n->age = 0.0f;
                    break;
                }
            }
        }

        /* Soft breathing warm pad */
        bgm->lfo_phase += GH_TAU * 0.08f * inv_sr;
        if (bgm->lfo_phase > GH_TAU) bgm->lfo_phase -= GH_TAU;
        float breath = 0.65f + 0.35f * sinf(bgm->lfo_phase);

        float pad_l = 0.0f, pad_r = 0.0f;
        const float *ch = pad_chords[bgm->chord_idx];
        for (int v = 0; v < 4; ++v) {
            bgm->pad_phase[v] += GH_TAU * ch[v] * inv_sr;
            if (bgm->pad_phase[v] > GH_TAU) bgm->pad_phase[v] -= GH_TAU;
            float s = sinf(bgm->pad_phase[v]) * 0.042f * breath;
            if ((v & 1) == 0) {
                pad_l += s * 0.85f;
                pad_r += s * 0.55f;
            } else {
                pad_l += s * 0.55f;
                pad_r += s * 0.85f;
            }
        }

        /* Delicate chimes */
        float dry_l = 0.0f, dry_r = 0.0f;
        for (int slot = 0; slot < GH_BGM_MAX_NOTES; ++slot) {
            GhBgmNote *n = &bgm->notes[slot];
            if (!n->active) continue;
            n->age += inv_sr;
            if (n->age > n->decay * 4.5f) {
                n->active = false;
                continue;
            }
            n->phase1 += GH_TAU * n->freq * inv_sr;
            n->phase2 += GH_TAU * (n->freq * 2.0f) * inv_sr;
            if (n->phase1 > GH_TAU) n->phase1 -= GH_TAU;
            if (n->phase2 > GH_TAU) n->phase2 -= GH_TAU;

            float atk = n->age < 0.012f ? (n->age / 0.012f) : 1.0f;
            float env = expf(-n->age / n->decay) * atk * n->amp;
            float sig = (sinf(n->phase1) * 0.78f + sinf(n->phase2) * 0.22f * expf(-n->age / (n->decay * 0.4f))) * env;

            float p = (n->pan + 1.0f) * 0.5f;
            dry_l += sig * (1.0f - p * 0.65f);
            dry_r += sig * (0.35f + p * 0.65f);
        }

        /* Gentle ping-pong stereo echo for airy glass room depth */
        int tap_l = (bgm->delay_pos + GH_BGM_DELAY_LEN - 15600) % GH_BGM_DELAY_LEN;
        int tap_r = (bgm->delay_pos + GH_BGM_DELAY_LEN - 21400) % GH_BGM_DELAY_LEN;
        float echo_l = bgm->delay_r[tap_l] * 0.34f;
        float echo_r = bgm->delay_l[tap_r] * 0.34f;

        bgm->delay_l[bgm->delay_pos] = dry_l + echo_l * 0.55f;
        bgm->delay_r[bgm->delay_pos] = dry_r + echo_r * 0.55f;
        bgm->delay_pos = (bgm->delay_pos + 1) % GH_BGM_DELAY_LEN;

        float out_l = (pad_l + dry_l + echo_l) * volume;
        float out_r = (pad_r + dry_r + echo_r) * volume;

        out_interleaved[i * 2 + 0] += out_l;
        out_interleaved[i * 2 + 1] += out_r;
    }
}
