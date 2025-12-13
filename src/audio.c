#include "audio.h"
#include <SDL.h>
#include <math.h>
#include <string.h>

static SDL_AudioDeviceID g_audio_dev = 0;
static SDL_AudioSpec g_audio_spec = {0};
static Uint8 *g_beep_buf = NULL;
static Uint32 g_beep_len = 0;
static int g_audio_enabled = 0;
static int g_audio_logged = 0;

static void generate_beep(void) {
    if (!g_audio_dev) return;
    if (g_beep_buf) return;

    const float duration_sec = 0.075f;
    int sample_count = (int)(g_audio_spec.freq * duration_sec);
    if (sample_count < 1) sample_count = g_audio_spec.freq / 10;

    g_beep_len = (Uint32)(sample_count * sizeof(float) * g_audio_spec.channels);
    g_beep_buf = (Uint8 *)SDL_malloc(g_beep_len);
    if (!g_beep_buf) {
        g_beep_len = 0;
        return;
    }

    float *samples = (float *)g_beep_buf;
    float freq = 880.0f;
    float phase = 0.0f;
    float phase_inc = freq / (float)g_audio_spec.freq;
    float two_pi = 6.2831853f;
    for (int i = 0; i < sample_count; ++i) {
        float t = (float)i / (float)g_audio_spec.freq;
        float sine = sinf(two_pi * freq * t);
        float saw = 2.0f * (phase - floorf(phase)) - 1.0f;
        float s = sine * 0.15f + saw * 0.35f; // buzzy mix
        for (int ch = 0; ch < g_audio_spec.channels; ++ch) {
            samples[i * g_audio_spec.channels + ch] = s;
        }
        phase += phase_inc;
    }
}

bool audio_init(void) {
    if (g_audio_enabled) return true;

    SDL_AudioSpec desired = {0};
    desired.freq = 48000;
    desired.format = AUDIO_F32;
    desired.channels = 2;
    desired.samples = 1024;

    g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &desired, &g_audio_spec, 0);
    if (g_audio_dev == 0) {
        SDL_Log("audio_init: SDL_OpenAudioDevice failed: %s", SDL_GetError());
        return false;
    }

    generate_beep();
    SDL_PauseAudioDevice(g_audio_dev, 0);
    g_audio_enabled = 1;
    return true;
}

void audio_shutdown(void) {
    if (!g_audio_enabled) return;
    audio_stop_all();
    if (g_audio_dev) {
        SDL_CloseAudioDevice(g_audio_dev);
        g_audio_dev = 0;
    }
    if (g_beep_buf) {
        SDL_free(g_beep_buf);
        g_beep_buf = NULL;
        g_beep_len = 0;
    }
    g_audio_enabled = 0;
}

void audio_play_sound(const char *name) {
    if (!g_audio_enabled || !g_audio_dev) {
        if (!g_audio_logged) {
            SDL_Log("audio_play_sound: audio not initialized");
            g_audio_logged = 1;
        }
        return;
    }
    if (!name) name = "beep";
    if (g_beep_buf && g_beep_len > 0 && strncmp(name, "brick", 5) == 0) {
        SDL_QueueAudio(g_audio_dev, g_beep_buf, g_beep_len);
    } else if (g_beep_buf && g_beep_len > 0 && strncmp(name, "beep", 4) == 0) {
        SDL_QueueAudio(g_audio_dev, g_beep_buf, g_beep_len);
    }
}

void audio_stop_all(void) {
    if (!g_audio_enabled || !g_audio_dev) return;
    SDL_ClearQueuedAudio(g_audio_dev);
}
