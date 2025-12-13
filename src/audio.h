#pragma once

#include <stdbool.h>

// Simple audio subsystem scaffold. Currently non-functional; wire up real audio later.
bool audio_init(void);
void audio_shutdown(void);

// Future hooks for sound effects/music.
void audio_play_sound(const char *name);
void audio_stop_all(void);
