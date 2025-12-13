#pragma once

typedef struct RenderState RenderState;

void game_tick(RenderState *state, double dt);
char game_difficulty_letter(int diff);
