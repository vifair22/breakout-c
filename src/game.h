#pragma once

typedef struct RenderState RenderState;
typedef struct BrickGrid BrickGrid;

void game_tick(RenderState *state, double dt);
char game_difficulty_letter(int diff);
void game_reset_ball_on_paddle(RenderState *state);
void game_reset_bricks(BrickGrid *bricks);
