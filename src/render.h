#pragma once

#include <SDL.h>
#include "perf.h"
#include <stdbool.h>

typedef struct Ball {
    float x;
    float y;
    float radius;
    float speed;     // pixels per second (magnitude)
    float angle_rad; // direction of travel
    SDL_Color color;
} Ball;

typedef struct BrickGrid {
    int cols;
    int rows;
    int cell_w;
    int cell_h;
    int top;
    bool bricks[8][14];
    SDL_Color row_colors[8];
} BrickGrid;

typedef struct RenderState {
    SDL_Window *window;
    SDL_Renderer *renderer;
    Ball ball;
    const char *window_title;
    int window_width;
    int window_height;
    int play_margin;
    int play_x;
    int play_y;
    int play_width;
    int play_height;
    int panel_width;
    int score;
    int lives;
    float target_frame_seconds;
    bool vsync_supported;
    bool vsync_enabled;
    float paddle_x;
    float paddle_y;
    float paddle_w;
    float paddle_h;
    float paddle_speed;
    SDL_atomic_t move_left;
    SDL_atomic_t move_right;
    SDL_atomic_t running;
    SDL_atomic_t show_overlay;
    BrickGrid bricks;
} RenderState;

SDL_Thread *start_render_thread(RenderState *state);
