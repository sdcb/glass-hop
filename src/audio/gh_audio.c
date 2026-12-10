#define COBJMACROS
#define CINTERFACE

#include "audio/gh_audio.h"
#include "core/gh_math.h"

#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GH_AUDIO_MAX_VOICES 24
#define GH_AUDIO_QUEUE_CAP 32

typedef struct GhAudioVoice {
    bool active;
    GhSfxId id;
    double pos;     /* Sample cursor in 48kHz source clip */
    float gain_l;
    float gain_r;
} GhAudioVoice;

typedef struct GhAudioCmd {
    GhSfxId id;
    float pan;
    float gain;
} GhAudioCmd;

struct GhAudioEngine {
    GhSfxBank bank;
    GhBgmSynth bgm;

    CRITICAL_SECTION lock;
    HANDLE thread;
    volatile LONG stop_flag;

    GhAudioCmd queue[GH_AUDIO_QUEUE_CAP];
    int q_head;
    int q_tail;

    bool sfx_enabled;
    float sfx_volume;
    bool bgm_enabled;
    float bgm_volume;

    GhAudioVoice voices[GH_AUDIO_MAX_VOICES];
};

static const CLSID GH_CLSID_MMDeviceEnumerator = {
    0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e }
};
static const IID GH_IID_IMMDeviceEnumerator = {
    0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 }
};
static const IID GH_IID_IAudioClient = {
    0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 }
};
static const IID GH_IID_IAudioRenderClient = {
    0xf294acfc, 0x3146, 0x4483, { 0xa7, 0xbf, 0xad, 0xdc, 0xa7, 0xc2, 0x60, 0xe2 }
};
static const GUID GH_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT = {
    0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 }
};

static bool is_ieee_float_format(const WAVEFORMATEX *wf) {
    if (wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
    if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22) {
        const WAVEFORMATEXTENSIBLE *ext = (const WAVEFORMATEXTENSIBLE *)wf;
        return memcmp(&ext->SubFormat, &GH_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT, sizeof(GUID)) == 0;
    }
    return false;
}

static void drain_commands(GhAudioEngine *a, bool *sfx_en, float *sfx_vol, bool *bgm_en, float *bgm_vol) {
    EnterCriticalSection(&a->lock);
    *sfx_en = a->sfx_enabled;
    *sfx_vol = a->sfx_volume;
    *bgm_en = a->bgm_enabled;
    *bgm_vol = a->bgm_volume;

    while (a->q_head != a->q_tail) {
        GhAudioCmd cmd = a->queue[a->q_head];
        a->q_head = (a->q_head + 1) % GH_AUDIO_QUEUE_CAP;

        if (*sfx_en && cmd.id >= 0 && cmd.id < GH_SFX_COUNT) {
            int slot = -1;
            double oldest_pos = -1.0;
            int oldest_slot = 0;
            for (int i = 0; i < GH_AUDIO_MAX_VOICES; ++i) {
                if (!a->voices[i].active) {
                    slot = i;
                    break;
                }
                if (a->voices[i].pos > oldest_pos) {
                    oldest_pos = a->voices[i].pos;
                    oldest_slot = i;
                }
            }
            if (slot < 0) slot = oldest_slot;

            float pan = gh_clampf(cmd.pan, -0.75f, 0.75f);
            float angle = (pan + 1.0f) * 0.25f * GH_PI;
            float g = cmd.gain * (*sfx_vol);

            a->voices[slot].active = true;
            a->voices[slot].id = cmd.id;
            a->voices[slot].pos = 0.0;
            a->voices[slot].gain_l = cosf(angle) * g;
            a->voices[slot].gain_r = sinf(angle) * g;
        }
    }
    LeaveCriticalSection(&a->lock);
}

static void mix_block(
    GhAudioEngine *a,
    float *stereo_buf,
    int frames,
    int device_sr,
    bool bgm_en,
    float bgm_vol)
{
    memset(stereo_buf, 0, (size_t)frames * 2 * sizeof(float));

    if (bgm_en && bgm_vol > 0.001f) {
        gh_bgm_render_stereo(&a->bgm, stereo_buf, frames, device_sr, bgm_vol * 0.52f);
    }

    const double step = (double)GH_AUDIO_SAMPLE_RATE / (double)device_sr;

    for (int v = 0; v < GH_AUDIO_MAX_VOICES; ++v) {
        GhAudioVoice *voice = &a->voices[v];
        if (!voice->active) continue;
        const GhSfxClip *clip = &a->bank.clips[voice->id];
        if (!clip->samples || clip->frame_count <= 1) {
            voice->active = false;
            continue;
        }

        for (int i = 0; i < frames; ++i) {
            int idx = (int)voice->pos;
            if (idx >= clip->frame_count - 1) {
                voice->active = false;
                break;
            }
            float frac = (float)(voice->pos - (double)idx);
            float s = clip->samples[idx] + (clip->samples[idx + 1] - clip->samples[idx]) * frac;
            stereo_buf[i * 2 + 0] += s * voice->gain_l;
            stereo_buf[i * 2 + 1] += s * voice->gain_r;
            voice->pos += step;
        }
    }

    /* Gentle soft limiter to keep overlapping glass hits clean */
    for (int i = 0; i < frames * 2; ++i) {
        float x = stereo_buf[i];
        if (x > 0.85f || x < -0.85f) {
            stereo_buf[i] = tanhf(x);
        }
    }
}

static DWORD WINAPI audio_thread_proc(LPVOID param) {
    GhAudioEngine *a = (GhAudioEngine *)param;
    HRESULT hr_com = CoInitializeEx(NULL, COINIT_MULTITHREADED);

    DWORD task_idx = 0;
    HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task_idx);

    float *mix_scratch = NULL;
    int mix_scratch_frames = 0;

    while (!InterlockedCompareExchange(&a->stop_flag, 0, 0)) {
        IMMDeviceEnumerator *enumerator = NULL;
        IMMDevice *device = NULL;
        IAudioClient *client = NULL;
        IAudioRenderClient *render = NULL;
        WAVEFORMATEX *mix_fmt = NULL;
        HANDLE ready_evt = NULL;

        HRESULT hr = CoCreateInstance(
            &GH_CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL,
            &GH_IID_IMMDeviceEnumerator, (void **)&enumerator);
        if (FAILED(hr) || !enumerator) {
            Sleep(500);
            continue;
        }

        hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole, &device);
        if (FAILED(hr) || !device) {
            IMMDeviceEnumerator_Release(enumerator);
            Sleep(500);
            continue;
        }

        hr = IMMDevice_Activate(device, &GH_IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&client);
        if (FAILED(hr) || !client) {
            IMMDevice_Release(device);
            IMMDeviceEnumerator_Release(enumerator);
            Sleep(500);
            continue;
        }

        hr = IAudioClient_GetMixFormat(client, &mix_fmt);
        if (FAILED(hr) || !mix_fmt) {
            IAudioClient_Release(client);
            IMMDevice_Release(device);
            IMMDeviceEnumerator_Release(enumerator);
            Sleep(500);
            continue;
        }

        ready_evt = CreateEventW(NULL, FALSE, FALSE, NULL);
        REFERENCE_TIME buf_dur = 250000; /* 25 ms */
        DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        hr = IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, buf_dur, 0, mix_fmt, NULL);
        if (FAILED(hr)) {
            /* Fallback without event callback if driver rejects it */
            flags = 0;
            hr = IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, 400000, 0, mix_fmt, NULL);
        }

        UINT32 buf_frames = 0;
        if (SUCCEEDED(hr) && (flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK) && ready_evt) {
            hr = IAudioClient_SetEventHandle(client, ready_evt);
        }
        if (SUCCEEDED(hr)) {
            hr = IAudioClient_GetBufferSize(client, &buf_frames);
        }
        if (SUCCEEDED(hr)) {
            hr = IAudioClient_GetService(client, &GH_IID_IAudioRenderClient, (void **)&render);
        }
        if (SUCCEEDED(hr) && render && buf_frames > 0) {
            if ((int)buf_frames > mix_scratch_frames) {
                free(mix_scratch);
                mix_scratch = (float *)malloc((size_t)buf_frames * 2 * sizeof(float));
                mix_scratch_frames = mix_scratch ? (int)buf_frames : 0;
            }
            hr = IAudioClient_Start(client);
        }

        if (SUCCEEDED(hr) && render && mix_scratch) {
            bool is_float = is_ieee_float_format(mix_fmt);
            int channels = (int)mix_fmt->nChannels;
            int sr = (int)mix_fmt->nSamplesPerSec;

            while (!InterlockedCompareExchange(&a->stop_flag, 0, 0)) {
                if ((flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK) && ready_evt) {
                    WaitForSingleObject(ready_evt, 30);
                } else {
                    Sleep(8);
                }
                if (InterlockedCompareExchange(&a->stop_flag, 0, 0)) break;

                UINT32 padding = 0;
                hr = IAudioClient_GetCurrentPadding(client, &padding);
                if (FAILED(hr)) break;

                UINT32 avail = buf_frames - padding;
                if (avail == 0) continue;

                BYTE *dst = NULL;
                hr = IAudioRenderClient_GetBuffer(render, avail, &dst);
                if (FAILED(hr) || !dst) break;

                bool sfx_en = true, bgm_en = true;
                float sfx_vol = 0.8f, bgm_vol = 0.35f;
                drain_commands(a, &sfx_en, &sfx_vol, &bgm_en, &bgm_vol);
                mix_block(a, mix_scratch, (int)avail, sr, bgm_en, bgm_vol);

                if (is_float) {
                    float *f_out = (float *)dst;
                    for (UINT32 i = 0; i < avail; ++i) {
                        float l = mix_scratch[i * 2 + 0];
                        float r = mix_scratch[i * 2 + 1];
                        if (channels == 1) {
                            f_out[i] = (l + r) * 0.5f;
                        } else {
                            f_out[i * channels + 0] = l;
                            f_out[i * channels + 1] = r;
                            for (int ch = 2; ch < channels; ++ch) f_out[i * channels + ch] = 0.0f;
                        }
                    }
                } else if (mix_fmt->wBitsPerSample == 16) {
                    int16_t *i_out = (int16_t *)dst;
                    for (UINT32 i = 0; i < avail; ++i) {
                        float l = gh_clampf(mix_scratch[i * 2 + 0], -1.0f, 1.0f);
                        float r = gh_clampf(mix_scratch[i * 2 + 1], -1.0f, 1.0f);
                        if (channels == 1) {
                            i_out[i] = (int16_t)((l + r) * 0.5f * 32767.0f);
                        } else {
                            i_out[i * channels + 0] = (int16_t)(l * 32767.0f);
                            i_out[i * channels + 1] = (int16_t)(r * 32767.0f);
                            for (int ch = 2; ch < channels; ++ch) i_out[i * channels + ch] = 0;
                        }
                    }
                } else {
                    memset(dst, 0, (size_t)avail * mix_fmt->nBlockAlign);
                }

                hr = IAudioRenderClient_ReleaseBuffer(render, avail, 0);
                if (FAILED(hr)) break;
            }
            IAudioClient_Stop(client);
        } else {
            Sleep(400);
        }

        if (render) IAudioRenderClient_Release(render);
        if (ready_evt) CloseHandle(ready_evt);
        if (mix_fmt) CoTaskMemFree(mix_fmt);
        if (client) IAudioClient_Release(client);
        if (device) IMMDevice_Release(device);
        if (enumerator) IMMDeviceEnumerator_Release(enumerator);
    }

    free(mix_scratch);
    if (mmcss) AvRevertMmThreadCharacteristics(mmcss);
    if (SUCCEEDED(hr_com)) CoUninitialize();
    return 0;
}

GhAudioEngine *gh_audio_create(void) {
    GhAudioEngine *a = (GhAudioEngine *)calloc(1, sizeof(GhAudioEngine));
    if (!a) return NULL;

    gh_synth_init_bank(&a->bank);
    gh_bgm_init(&a->bgm, (uint32_t)GetTickCount());
    InitializeCriticalSection(&a->lock);

    a->sfx_enabled = true;
    a->sfx_volume = 0.85f;
    a->bgm_enabled = true;
    a->bgm_volume = 0.36f;

    a->thread = CreateThread(NULL, 0, audio_thread_proc, a, 0, NULL);
    return a;
}

void gh_audio_destroy(GhAudioEngine *audio) {
    if (!audio) return;
    InterlockedExchange(&audio->stop_flag, 1);
    if (audio->thread) {
        WaitForSingleObject(audio->thread, 1500);
        CloseHandle(audio->thread);
    }
    DeleteCriticalSection(&audio->lock);
    gh_synth_free_bank(&audio->bank);
    free(audio);
}

void gh_audio_set_sfx(GhAudioEngine *audio, bool enabled, float volume) {
    if (!audio) return;
    EnterCriticalSection(&audio->lock);
    audio->sfx_enabled = enabled;
    audio->sfx_volume = gh_clampf(volume, 0.0f, 1.0f);
    LeaveCriticalSection(&audio->lock);
}

void gh_audio_set_bgm(GhAudioEngine *audio, bool enabled, float volume) {
    if (!audio) return;
    EnterCriticalSection(&audio->lock);
    audio->bgm_enabled = enabled;
    audio->bgm_volume = gh_clampf(volume, 0.0f, 1.0f);
    LeaveCriticalSection(&audio->lock);
}

void gh_audio_play_sfx(GhAudioEngine *audio, GhSfxId id, float pan, float gain) {
    if (!audio) return;
    EnterCriticalSection(&audio->lock);
    int next_tail = (audio->q_tail + 1) % GH_AUDIO_QUEUE_CAP;
    if (next_tail != audio->q_head) {
        audio->queue[audio->q_tail].id = id;
        audio->queue[audio->q_tail].pan = pan;
        audio->queue[audio->q_tail].gain = gain;
        audio->q_tail = next_tail;
    }
    LeaveCriticalSection(&audio->lock);
}
