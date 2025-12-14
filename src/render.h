#pragma once

#include <SDL.h>
#include "perf.h"
#include <stdbool.h>
#include "highscores.h"
#include "score_service.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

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
    int brick_count;
    bool bricks[8][14];
    SDL_Color row_colors[8];
} BrickGrid;

static inline SDL_Rect brick_rect(const BrickGrid *grid, int col, int row, int play_x) {
    SDL_Rect r = {
        play_x + col * grid->cell_w,
        grid->top + row * grid->cell_h,
        grid->cell_w,
        grid->cell_h};
    return r;
}

typedef enum GamePhase {
    GAME_MENU = 0,
    GAME_PLAYING,
    GAME_OVER,
    GAME_CONGRATS,
    GAME_PAUSED,
} GamePhase;

typedef struct RenderState {
    SDL_Window *window;
    SDL_Renderer *renderer;
    ScoreService *scores;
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
    int brick_chain;
    int lives;
    int level;
    float ball_respawn_timer;
    float ball_respawn_delay;
    float congrats_timer;
    int pending_score;
    char initials_input[4];
    int initials_pos;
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
    SDL_atomic_t game_phase;
    SDL_atomic_t menu_selection;
    Uint32 title_event_type; // custom SDL event for main-thread window title updates
    int menu_difficulty; // 0=easy,1=medium,2=hard
    int current_difficulty;
    float menu_ball_speed;
    float menu_paddle_w;
    float default_ball_speed;
    float default_paddle_w;
    HighScore highscores[HIGH_SCORE_COUNT];
    HighScore local_highscores[HIGH_SCORE_COUNT];
    HighScore remote_highscores[HIGH_SCORE_COUNT];
    int remote_highscore_count;
    SDL_atomic_t pause_selection; // 0=resume,1=quit
    // Simple particle system for effects.
    struct {
        float x, y;
        float vx, vy;
        float life;
        float life0;
    } particles[256];
    int particle_count;
    BrickGrid bricks;
    SDL_mutex *state_mutex;
} RenderState;

SDL_Thread *start_render_thread(RenderState *state);
