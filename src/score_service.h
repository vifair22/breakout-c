#pragma once

#include <SDL.h>
#include "highscores.h"
#include <stdbool.h>
#include <stddef.h>

typedef struct ScoreService ScoreService;

// Starts the dedicated score thread and loads existing data (if any).
bool score_service_start(ScoreService **out_service);
// Signals the score thread to flush and exit; blocks until finished.
void score_service_stop(ScoreService *service);

// Thread-safe snapshot of the display list (local+remote merge).
bool score_service_copy_display(ScoreService *service,
                                HighScore *out_display,
                                int *out_remote_count);

// Snapshot local scores for upload/diagnostics.
bool score_service_copy_local(ScoreService *service,
                              HighScore *out_local,
                              int *out_count);
bool score_service_get_install_id(ScoreService *service, char *out_install_id, size_t out_len);

// Acquire/release a transient reference used by async workers (e.g., sync threads).
// If acquire returns false, the service is stopping and the caller should abort.
bool score_service_sync_acquire(ScoreService *service);
void score_service_sync_release(ScoreService *service);

// Request to insert a new local score (blocks until persisted when wait=true).
bool score_service_submit_local(ScoreService *service,
                                int score,
                                char difficulty,
                                const char *initials,
                                bool wait);

// Push remote scores fetched from the network.
bool score_service_submit_remote(ScoreService *service,
                                 const HighScore *remote,
                                 int remote_count,
                                 bool wait);
