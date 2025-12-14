#include <SDL.h>
#include <math.h>
#include <stdbool.h>
#include "render.h"
#include "game.h"
#include "audio.h"
#include "score_service.h"
#include "score_sync.h"

#ifdef _WIN32
#ifndef SDL_HINT_WINDOWS_TIMER_RESOLUTION
#define SDL_HINT_WINDOWS_TIMER_RESOLUTION "SDL_WINDOWS_TIMER_RESOLUTION"
#endif
#endif

static void start_new_game(RenderState *state, int starting_lives) {
    state->paddle_w = state->menu_paddle_w;
    state->ball.speed = state->menu_ball_speed;
    state->score = 0;
    state->lives = starting_lives;
    if (state->lives > 8) state->lives = 8;
    state->level = 1;
    state->congrats_timer = 0.0f;
    state->ball_respawn_timer = state->ball_respawn_delay;
    state->current_difficulty = state->menu_difficulty;
    state->pending_score = 0;
    state->initials_pos = 0;
    state->initials_input[0] = 'A';
    state->initials_input[1] = 'A';
    state->initials_input[2] = 'A';
    state->initials_input[3] = '\0';
    state->particle_count = 0;
    game_reset_bricks(&state->bricks);
    state->paddle_y = state->play_y + state->play_height - state->paddle_h - 12.0f;
    game_reset_ball_on_paddle(state);
    SDL_AtomicSet(&state->move_left, 0);
    SDL_AtomicSet(&state->move_right, 0);
    SDL_AtomicSet(&state->game_phase, GAME_PLAYING);
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    const int play_margin = 16;
    const int play_width = 448;          // playfield width
    const int play_height_target = 800;  // overall window height target
    const int panel_width = 300;         // scoreboard width (adjust independently)

    const int window_height = play_height_target;
    const int play_x = play_margin;
    const int play_y = play_margin;
    const int play_height = window_height - 2 * play_margin;
    const int window_width = play_margin + play_width + play_margin + panel_width;
    const char *window_title = "Break Out";

#ifdef _WIN32
    // Improve SDL_Delay/WaitEvent resolution on Windows to reduce frame pacing jitter.
    SDL_SetHint(SDL_HINT_WINDOWS_TIMER_RESOLUTION, "1");
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        SDL_Log("Failed to initialize SDL: %s", SDL_GetError());
        return 1;
    }

    // Ask the renderer to sync to the display refresh; we will also fall back to a manual cap.
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");

    SDL_Window *window = SDL_CreateWindow(
        window_title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        window_width, window_height, SDL_WINDOW_SHOWN);
    if (!window) {
        SDL_Log("Failed to create window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    audio_init();

    Uint32 renderer_flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC;
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, renderer_flags);
    if (!renderer) {
        renderer_flags = SDL_RENDERER_ACCELERATED;
        renderer = SDL_CreateRenderer(window, -1, renderer_flags);
    }
    if (!renderer) {
        SDL_Log("Failed to create renderer: %s", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool vsync_enabled = false;
    bool vsync_supported = false; // whether the driver lets us change vsync at runtime
#if SDL_VERSION_ATLEAST(2, 0, 18)
    if (SDL_RenderSetVSync(renderer, 1) == 0) {
        vsync_enabled = true;
        vsync_supported = true;
    }
#endif
    if (!vsync_enabled) {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(renderer, &info) == 0 && (info.flags & SDL_RENDERER_PRESENTVSYNC)) {
            vsync_enabled = true;
            vsync_supported = true;
        }
    }

    float target_frame_seconds = 1.0f / 60.0f;
    int display_index = SDL_GetWindowDisplayIndex(window);
    SDL_DisplayMode display_mode;
    if (display_index >= 0 && SDL_GetCurrentDisplayMode(display_index, &display_mode) == 0 &&
        display_mode.refresh_rate > 0) {
        target_frame_seconds = 1.0f / (float)display_mode.refresh_rate;
    }

    const int starting_lives = 3;

    const float default_paddle_w = 120.0f;
    const float paddle_h = 16.0f;
    const float paddle_speed = 512.0f;

    const float ball_radius = 6.0f;
    const float default_ball_speed = 512.0f;

    Ball ball = {
        .x = 0.0f,
        .y = 0.0f,
        .radius = ball_radius,
        .speed = default_ball_speed,
        .angle_rad = (float)(M_PI / 4.0), // 45 degrees
        .color = {255, 80, 64, 255},
    };

    const int brick_cols = 14;
    const int brick_rows = 8;
    const int brick_cell_w = play_width / brick_cols;
    const int brick_cell_h = 12;
    const int brick_top = play_y + 32;

    BrickGrid bricks = {0};
    bricks.cols = brick_cols;
    bricks.rows = brick_rows;
    bricks.cell_w = brick_cell_w;
    bricks.cell_h = brick_cell_h;
    bricks.top = brick_top;

    SDL_Color yellow = {255, 220, 70, 255};
    SDL_Color green = {120, 210, 120, 255};
    SDL_Color orange = {255, 170, 92, 255};
    SDL_Color red = {230, 80, 80, 255};

    for (int row = 0; row < brick_rows; ++row) {
        SDL_Color row_color = yellow;
        if (row >= 2 && row < 4) {
            row_color = green;
        } else if (row >= 4 && row < 6) {
            row_color = orange;
        } else if (row >= 6) {
            row_color = red;
        }
        bricks.row_colors[row] = row_color;
    }
    game_reset_bricks(&bricks);

    const float difficulty_paddle_w[3] = {180.0f, 120.0f, 90.0f};

    ScoreService *score_service = NULL;
    if (!score_service_start(&score_service)) {
        SDL_Log("Failed to start score service");
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    RenderState render_state = {
        .window = window,
        .renderer = renderer,
        .scores = score_service,
        .ball = ball,
        .window_title = window_title,
        .window_width = window_width,
        .window_height = window_height,
        .play_margin = play_margin,
        .play_x = play_x,
        .play_y = play_y,
        .play_width = play_width,
        .play_height = play_height,
        .panel_width = panel_width,
        .score = 0,
        .lives = starting_lives,
        .level = 1,
        .ball_respawn_timer = 0.0f,
        .ball_respawn_delay = 0.75f,
        .congrats_timer = 0.0f,
        .pending_score = 0,
        .target_frame_seconds = target_frame_seconds,
        .vsync_supported = vsync_supported,
        .vsync_enabled = vsync_enabled,
        .paddle_w = difficulty_paddle_w[1],
        .paddle_h = paddle_h,
        .paddle_speed = paddle_speed,
        .menu_ball_speed = default_ball_speed,
        .menu_paddle_w = difficulty_paddle_w[1],
        .menu_difficulty = 1,
        .current_difficulty = 1,
        .default_ball_speed = default_ball_speed,
        .default_paddle_w = default_paddle_w,
        .bricks = bricks,
        .brick_chain = 0,
        .remote_highscore_count = 0,
    };
    render_state.state_mutex = SDL_CreateMutex();
    if (!render_state.state_mutex) {
        SDL_Log("Failed to create render state mutex: %s", SDL_GetError());
        score_service_stop(score_service);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    render_state.initials_pos = 0;
    render_state.initials_input[0] = '?';
    render_state.initials_input[1] = '?';
    render_state.initials_input[2] = '?';
    render_state.initials_input[3] = '\0';
    render_state.particle_count = 0;
    score_service_copy_display(score_service, render_state.highscores, &render_state.remote_highscore_count);
    score_sync_start(score_service);
    render_state.paddle_y = render_state.play_y + render_state.play_height - render_state.paddle_h - 12.0f;
    game_reset_ball_on_paddle(&render_state);

    render_state.title_event_type = SDL_RegisterEvents(1);
    if (render_state.title_event_type == (Uint32)-1) {
        render_state.title_event_type = 0;
        SDL_Log("Failed to register title event");
    }

    SDL_Thread *thread = start_render_thread(&render_state);
    if (!thread) {
        SDL_Log("Failed to create render thread: %s", SDL_GetError());
        SDL_DestroyMutex(render_state.state_mutex);
        score_service_stop(score_service);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    SDL_Event event;
    while (running && SDL_AtomicGet(&render_state.running)) {
        if (SDL_WaitEventTimeout(&event, 1)) {
            do {
                SDL_LockMutex(render_state.state_mutex);
                GamePhase phase = (GamePhase)SDL_AtomicGet(&render_state.game_phase);
                if (render_state.title_event_type != 0 && event.type == render_state.title_event_type) {
                    const char *title = (const char *)event.user.data1;
                    if (title) {
                        SDL_SetWindowTitle(render_state.window, title);
                        SDL_free((void *)title);
                    }
                } else if (event.type == SDL_QUIT) {
                    running = false;
                    SDL_AtomicSet(&render_state.running, 0);
                } else if (event.type == SDL_KEYDOWN) {
                    SDL_Keycode key = event.key.keysym.sym;
                    if (key == SDLK_ESCAPE) {
                        if (phase == GAME_PLAYING) {
                            SDL_AtomicSet(&render_state.game_phase, GAME_PAUSED);
                            SDL_AtomicSet(&render_state.move_left, 0);
                            SDL_AtomicSet(&render_state.move_right, 0);
                            SDL_AtomicSet(&render_state.pause_selection, 0);
                        } else if (phase == GAME_PAUSED) {
                            SDL_AtomicSet(&render_state.game_phase, GAME_PLAYING);
                        } else if (phase == GAME_OVER) {
                            SDL_AtomicSet(&render_state.game_phase, GAME_MENU);
                            SDL_AtomicSet(&render_state.move_left, 0);
                            SDL_AtomicSet(&render_state.move_right, 0);
                            SDL_AtomicSet(&render_state.menu_selection, 1);
                            render_state.pending_score = 0;
                            render_state.initials_pos = 0;
                            render_state.initials_input[0] = '?';
                            render_state.initials_input[1] = '?';
                            render_state.initials_input[2] = '?';
                            render_state.initials_input[3] = '\0';
                        } else if (phase == GAME_CONGRATS) {
                            // Do nothing; wait for level transition.
                        } else {
                            running = false;
                            SDL_AtomicSet(&render_state.running, 0);
                        }
                    } else if (key == SDLK_F3) {
                        int current = SDL_AtomicGet(&render_state.show_overlay);
                        SDL_AtomicSet(&render_state.show_overlay, current ? 0 : 1);
                    } else if (key == SDLK_F7) {
                        audio_play_sound("brick");
                    } else if (phase == GAME_MENU) {
                        int selection = SDL_AtomicGet(&render_state.menu_selection);
                        if (key == SDLK_UP) {
                            if (selection > 0) selection--;
                        } else if (key == SDLK_DOWN) {
                            if (selection < 1) selection++;
                        } else if (key == SDLK_LEFT || key == SDLK_a) {
                            if (selection == 0) {
                                int diff = render_state.menu_difficulty;
                                if (diff > 0) diff--;
                                render_state.menu_difficulty = diff;
                                render_state.menu_paddle_w = difficulty_paddle_w[diff];
                            }
                        } else if (key == SDLK_RIGHT || key == SDLK_d) {
                            if (selection == 0) {
                                int diff = render_state.menu_difficulty;
                                if (diff < 2) diff++;
                                render_state.menu_difficulty = diff;
                                render_state.menu_paddle_w = difficulty_paddle_w[diff];
                            }
                        } else if (key == SDLK_RETURN || key == SDLK_SPACE) {
                            selection = 1;
                            SDL_AtomicSet(&render_state.menu_selection, selection);
                            start_new_game(&render_state, starting_lives);
                        }
                        SDL_AtomicSet(&render_state.menu_selection, selection);
                    } else if (phase == GAME_PLAYING) {
                        if (key == SDLK_F6) {
                            // Debug: skip to next level.
                            game_reset_ball_on_paddle(&render_state);
                            render_state.ball_respawn_timer = render_state.ball_respawn_delay;
                            render_state.congrats_timer = 3.0f;
                            SDL_AtomicSet(&render_state.move_left, 0);
                            SDL_AtomicSet(&render_state.move_right, 0);
                            SDL_AtomicSet(&render_state.game_phase, GAME_CONGRATS);
                        }
                        if (key == SDLK_a || key == SDLK_LEFT) {
                            SDL_AtomicSet(&render_state.move_left, 1);
                        }
                        if (key == SDLK_d || key == SDLK_RIGHT) {
                            SDL_AtomicSet(&render_state.move_right, 1);
                        }
                    } else if (phase == GAME_PAUSED) {
                        int selection = SDL_AtomicGet(&render_state.pause_selection);
                        if (key == SDLK_UP || key == SDLK_w) {
                            selection = 0;
                        } else if (key == SDLK_DOWN || key == SDLK_s) {
                            selection = 1;
                        } else if (key == SDLK_RETURN || key == SDLK_SPACE) {
                            if (selection == 0) {
                                SDL_AtomicSet(&render_state.game_phase, GAME_PLAYING);
                            } else {
                                SDL_AtomicSet(&render_state.game_phase, GAME_MENU);
                                SDL_AtomicSet(&render_state.move_left, 0);
                                SDL_AtomicSet(&render_state.move_right, 0);
                                SDL_AtomicSet(&render_state.menu_selection, 1);
                                render_state.pending_score = 0;
                            }
                        }
                        SDL_AtomicSet(&render_state.pause_selection, selection);
                    } else if (phase == GAME_OVER) {
                        if ((key >= SDLK_a && key <= SDLK_z) || (key >= SDLK_0 && key <= SDLK_9)) {
                            if (render_state.initials_pos < 3) {
                                char c = (char)key;
                                if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
                                render_state.initials_input[render_state.initials_pos] = c;
                                render_state.initials_pos++;
                            }
                        } else if (key == SDLK_BACKSPACE) {
                            if (render_state.initials_pos > 0) {
                                render_state.initials_pos--;
                                render_state.initials_input[render_state.initials_pos] = '?';
                            }
                        } else if (key == SDLK_RETURN || key == SDLK_SPACE) {
                            int final_score = (render_state.pending_score > 0) ? render_state.pending_score : render_state.score;
                            char diff = game_difficulty_letter(render_state.current_difficulty);
                            score_service_submit_local(score_service,
                                                       final_score,
                                                       diff,
                                                       render_state.initials_input,
                                                       true);
                            score_service_copy_display(score_service,
                                                       render_state.highscores,
                                                       &render_state.remote_highscore_count);
                            score_sync_start(score_service);
                            render_state.pending_score = 0;
                            SDL_AtomicSet(&render_state.game_phase, GAME_MENU);
                            SDL_AtomicSet(&render_state.menu_selection, 1);
                            SDL_AtomicSet(&render_state.move_left, 0);
                            SDL_AtomicSet(&render_state.move_right, 0);
                        }
                    }
                } else if (event.type == SDL_KEYUP) {
                    SDL_Keycode key = event.key.keysym.sym;
                    if (phase == GAME_PLAYING) {
                        if (key == SDLK_a || key == SDLK_LEFT) {
                            SDL_AtomicSet(&render_state.move_left, 0);
                        }
                        if (key == SDLK_d || key == SDLK_RIGHT) {
                            SDL_AtomicSet(&render_state.move_right, 0);
                        }
                    }
                }
                SDL_UnlockMutex(render_state.state_mutex);
            } while (SDL_PollEvent(&event));
        }
    }

    SDL_WaitThread(thread, NULL);
    SDL_DestroyMutex(render_state.state_mutex);

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    score_service_stop(score_service);
    audio_shutdown();
    SDL_Quit();
    return 0;
}
