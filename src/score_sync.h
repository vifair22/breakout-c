#pragma once

#include "render.h"

// Starts a background fetch of remote scores. Non-blocking; silently ignores failures.
void score_sync_start(RenderState *state);
