#pragma once

#include <SDL.h>
#include "score_service.h"

// Starts a background fetch of remote scores. Fire-and-forget; silently ignores failures.
void score_sync_start(ScoreService *service);
