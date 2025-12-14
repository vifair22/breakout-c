#include "render.h"
#include "draw.h"
#include "perf.h"
#include "game.h"
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const SDL_Color kPlayColor = {22, 22, 32, 255};
static const SDL_Color kPanelBg = {28, 28, 40, 255};
static const SDL_Color kPanelLine = {70, 70, 90, 255};
static const SDL_Color kPaddleColor = {160, 200, 255, 255};

static void dispatch_window_title(RenderState *state, const char *title) {
#if defined(__APPLE__)
    if (state->title_event_type != 0) {
        char *copy = SDL_strdup(title);
        if (copy) {
            SDL_Event ev;
            SDL_zero(ev);
            ev.type = state->title_event_type;
            ev.user.data1 = copy;
            SDL_PushEvent(&ev);
        }
    }
#else
    SDL_SetWindowTitle(state->window, title);
#endif
}

static void draw_particles(RenderState *state) {
    SDL_Color pc = {255, 235, 120, 255};
    Uint32 ticks = SDL_GetTicks();
    const float two_pi = 6.2831853f;
    const float flicker_hz = 2.5f; // slower shimmer
    const int base_size = 3;
    for (int i = 0; i < state->particle_count; ++i) {
        // Brightness flicker: phase each particle differently for a subtle fireworks shimmer.
        float phase = ((float)(ticks % 1000) / 1000.0f) * flicker_hz; // wrap faster
        phase += (float)(i * 37u) * 0.013f;                          // per-particle offset
        float glow = 0.2f + 0.8f * fabsf(sinf(phase * two_pi));      // wider swing 0.2..1.0
        float life_ratio = 1.0f;
        if (state->particles[i].life0 > 0.0f) {
            life_ratio = state->particles[i].life / state->particles[i].life0;
            if (life_ratio < 0.0f) life_ratio = 0.0f;
            if (life_ratio > 1.0f) life_ratio = 1.0f;
        }
        Uint8 cr = (Uint8)(pc.r * glow);
        Uint8 cg = (Uint8)(pc.g * glow);
        Uint8 cb = (Uint8)(pc.b * glow * 0.9f); // bias toward yellow by damping blue a touch
        SDL_SetRenderDrawColor(state->renderer, cr, cg, cb, pc.a);
        int px = (int)state->particles[i].x;
        int py = (int)state->particles[i].y;
        float size_scale = (0.75f + 0.5f * glow) * life_ratio; // +/- ~25% around base size, then shrink out
        int size = (int)(base_size * size_scale);
        if (size < 1) continue; // fully faded
        SDL_Rect rect = {px - size / 2, py - size / 2, size, size};
        SDL_RenderFillRect(state->renderer, &rect);
    }
}

static void draw_highscores_panel(RenderState *state, int panel_x, int start_y) {
    SDL_Color hs_color = {190, 205, 225, 255};
    int hs_y = start_y;
    draw_text(state->renderer, panel_x + 32, hs_y, 3, hs_color, "HIGH SCORES");
    hs_y += 34;
    for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
        char line[64];
        HighScore *hs = &state->highscores[i];
        if (hs->score > 0) {
            snprintf(line, sizeof(line), "%s  %c  %d", hs->initials, hs->difficulty, hs->score);
        } else {
            snprintf(line, sizeof(line), "---  -  0");
        }
        draw_text(state->renderer, panel_x + 32, hs_y, 3, hs_color, line);
        hs_y += 30;
    }
}

static int render_thread(void *userdata) {
    RenderState *shared = (RenderState *)userdata;

    SDL_mutex *state_mutex = shared->state_mutex;
    if (!state_mutex) {
        SDL_Log("render_thread: missing state mutex");
        return 1;
    }

    const float target_frame_seconds = (shared->target_frame_seconds > 0.0f)
                                           ? shared->target_frame_seconds
                                           : (1.0f / 60.0f);
    const int target_hz = (target_frame_seconds > 0.0f) ? (int)lroundf(1.0f / target_frame_seconds) : 0;

    Uint64 perf_freq = SDL_GetPerformanceFrequency();
    Uint64 fps_timer_counter = SDL_GetPerformanceCounter();
    Uint64 frame_counter = 0;
    float last_fps = 0.0f;
    char title_buffer[128];
    Uint64 last_counter = fps_timer_counter;

    PerfSample perf_sample = {0};
    PerfContext perf_ctx;
    perf_init(&perf_ctx, SDL_GetCPUCount());

    SDL_SetRenderDrawBlendMode(shared->renderer, SDL_BLENDMODE_BLEND);

    while (SDL_AtomicGet(&shared->running)) {
        Uint64 now_counter = SDL_GetPerformanceCounter();
        double dt = (double)(now_counter - last_counter) / (double)perf_freq;
        last_counter = now_counter;

        SDL_LockMutex(state_mutex);
        game_tick(shared, dt);
        GamePhase phase = (GamePhase)SDL_AtomicGet(&shared->game_phase);
        int show_overlay = SDL_AtomicGet(&shared->show_overlay);

        if (shared->scores) {
            score_service_copy_display(shared->scores,
                                       shared->highscores,
                                       &shared->remote_highscore_count);
        }

        RenderState snapshot = *shared;
        SDL_UnlockMutex(state_mutex);

        RenderState *state = &snapshot;

        SDL_SetRenderDrawColor(state->renderer, 16, 16, 26, 255);
        SDL_RenderClear(state->renderer);

        SDL_SetRenderDrawColor(state->renderer, kPlayColor.r, kPlayColor.g, kPlayColor.b, kPlayColor.a);
        draw_filled_rect(state->renderer, state->play_x, state->play_y, state->play_width, state->play_height);

        if (phase != GAME_MENU) {
            const BrickGrid *draw_grid = &state->bricks;
            int brick_inset = 2;
            int brick_draw_w = draw_grid->cell_w - brick_inset * 2;
            int brick_draw_h = draw_grid->cell_h - brick_inset * 2;
            if (brick_draw_w <= 0) brick_draw_w = draw_grid->cell_w;
            if (brick_draw_h <= 0) brick_draw_h = draw_grid->cell_h;
            for (int row = 0; row < draw_grid->rows; ++row) {
                SDL_Color c = draw_grid->row_colors[row];
                SDL_SetRenderDrawColor(state->renderer, c.r, c.g, c.b, c.a);
                for (int col = 0; col < draw_grid->cols; ++col) {
                    if (!draw_grid->bricks[row][col]) continue;
                    SDL_Rect r = brick_rect(draw_grid, col, row, state->play_x);
                    draw_filled_rect(state->renderer, r.x + brick_inset, r.y + brick_inset, brick_draw_w, brick_draw_h);
                }
            }

            SDL_SetRenderDrawColor(state->renderer, kPaddleColor.r, kPaddleColor.g, kPaddleColor.b, kPaddleColor.a);
            draw_filled_rect(state->renderer, (int32_t)state->paddle_x, (int32_t)state->paddle_y, (int32_t)state->paddle_w, (int32_t)state->paddle_h);

            // Hide the ball once the game is over; draw for active/paused/congrats states.
            if (phase != GAME_OVER) {
                SDL_SetRenderDrawColor(state->renderer, state->ball.color.r, state->ball.color.g, state->ball.color.b, state->ball.color.a);
                draw_filled_circle(state->renderer, (int32_t)state->ball.x, (int32_t)state->ball.y, (int32_t)state->ball.radius);
            }
            draw_particles(state);
        }

        int panel_x = state->play_x + state->play_width + state->play_margin;
        int panel_w = state->panel_width;
        SDL_SetRenderDrawColor(state->renderer, kPanelBg.r, kPanelBg.g, kPanelBg.b, kPanelBg.a);
        draw_filled_rect(state->renderer, panel_x, 0, panel_w, state->window_height);

        SDL_SetRenderDrawColor(state->renderer, kPanelLine.r, kPanelLine.g, kPanelLine.b, kPanelLine.a);
        SDL_RenderDrawLine(state->renderer, panel_x, 0, panel_x, state->window_height);

        if (phase == GAME_MENU) {
            SDL_Color info = {200, 210, 225, 255};
            int base_y = 40;
            draw_text(state->renderer, panel_x + 32, base_y, 2, info, "DIFFICULTY");
            char buffer[64];
            base_y += 36;
            const char *diff_name = "MEDIUM";
            if (state->menu_difficulty == 0) diff_name = "EASY";
            else if (state->menu_difficulty == 2) diff_name = "HARD";
            snprintf(buffer, sizeof(buffer), "%s", diff_name);
            draw_text(state->renderer, panel_x + 32, base_y, 2, info, buffer);
            base_y += 32;
            draw_text(state->renderer, panel_x + 32, base_y, 2, info, "ENTER TO START");

            int hs_start_y = base_y + 60;
            draw_highscores_panel(state, panel_x, hs_start_y);
        } else {
            SDL_Color score_color = {220, 220, 235, 255};
            int digit_size = 36;
            int score_x = panel_x + 32;
            int score_y = 40;
            draw_number(state->renderer, score_x, score_y, digit_size, score_color, state->score);

            SDL_Color life_color = {255, 120, 120, 255};
            int life_start_x = panel_x + 40;
            int life_y = score_y + digit_size * 2 + 32;
            int life_spacing = 32;
            int life_radius = 10;
            for (int i = 0; i < state->lives; ++i) {
                draw_filled_circle(state->renderer, life_start_x + i * life_spacing, life_y, life_radius);
            }
            SDL_Color level_color = {180, 210, 255, 255};
            draw_text(state->renderer, panel_x + 32, life_y + 32, 4, level_color, "LEVEL");
            draw_number(state->renderer, panel_x + 180, life_y + 24, 26, level_color, state->level);

            int hs_start_y = life_y + 120;
            draw_highscores_panel(state, panel_x, hs_start_y);
        }

        if (phase == GAME_MENU) {
            draw_menu_ui(state);
        } else if (phase == GAME_OVER) {
            draw_game_over_ui(state);
        } else if (phase == GAME_CONGRATS) {
            draw_congrats_ui(state);
        } else if (phase == GAME_PAUSED) {
            draw_pause_ui(state);
        }

        SDL_RenderPresent(state->renderer);

        bool vsync_on = state->vsync_enabled;

        if (!vsync_on && target_frame_seconds > 0.0f) {
            for (;;) {
                Uint64 cap_counter = SDL_GetPerformanceCounter();
                double elapsed = (double)(cap_counter - now_counter) / (double)perf_freq;
                double remaining = (double)target_frame_seconds - elapsed;
                if (remaining <= 0.0) {
                    break;
                }
                if (remaining > 0.0025) {
                    SDL_Delay(1);
                } else {
                    while (remaining > 0.0) {
                        cap_counter = SDL_GetPerformanceCounter();
                        remaining = (double)target_frame_seconds -
                                    (double)(cap_counter - now_counter) / (double)perf_freq;
                    }
                    break;
                }
            }
        }

        ++frame_counter;
        double elapsed_sec = (double)(now_counter - fps_timer_counter) / (double)perf_freq;
        if (elapsed_sec >= 1.0) {
            last_fps = (float)((double)frame_counter / elapsed_sec);
            frame_counter = 0;
            fps_timer_counter = now_counter;
            perf_sample.fps = last_fps;
            float avg_frame_ms = (last_fps > 0.0f) ? (1000.0f / last_fps) : 0.0f;
            perf_sample.frame_ms = avg_frame_ms;
            perf_sample_cpu_mem(&perf_ctx, &perf_sample);

            if (show_overlay) {
                char cpu_buf[16] = "cpu:?";
                char mem_buf[24] = "mem:?";
                char target_buf[24];

                if (perf_sample.cpu_percent >= 0.0f) {
                    snprintf(cpu_buf, sizeof(cpu_buf), "CPU: %.1f%%", perf_sample.cpu_percent);
                }
                if (perf_sample.mem_mb >= 0.0f) {
                    snprintf(mem_buf, sizeof(mem_buf), "Mem: %.1f MB", perf_sample.mem_mb);
                }
                int vsync_on_now = state->vsync_enabled ? 1 : 0;
                bool manual_cap = (!vsync_on_now) && (state->target_frame_seconds > 0.0f);
                int cap_hz = vsync_on_now ? target_hz : (manual_cap ? target_hz : 0);
                if (cap_hz > 0) {
                    snprintf(target_buf, sizeof(target_buf), "Target: %d", cap_hz);
                } else {
                    snprintf(target_buf, sizeof(target_buf), "Target: uncapped");
                }

                char present_buf[32];
                if (vsync_on_now && !state->vsync_supported) {
                    snprintf(present_buf, sizeof(present_buf), "VSync (locked)");
                } else if (vsync_on_now) {
                    snprintf(present_buf, sizeof(present_buf), "VSync");
                } else {
                    if (manual_cap && cap_hz > 0) {
                        snprintf(present_buf, sizeof(present_buf), "Cap ~%dHz", cap_hz);
                    } else {
                        snprintf(present_buf, sizeof(present_buf), "Uncapped");
                    }
                }
                snprintf(title_buffer, sizeof(title_buffer),
                         "%s | FPS: %.1f | Frame(avg): %.2f ms | %s | %s | %s | GPU: %s",
                         state->window_title,
                         perf_sample.fps,
                         perf_sample.frame_ms,
                         cpu_buf,
                         mem_buf,
                         target_buf,
                         present_buf);
                dispatch_window_title(state, title_buffer);
            } else {
                snprintf(title_buffer, sizeof(title_buffer), "%s - FPS: %.1f", state->window_title, last_fps);
                dispatch_window_title(state, title_buffer);
            }
        }
    }

    return 0;
}

SDL_Thread *start_render_thread(RenderState *state) {
    SDL_AtomicSet(&state->running, 1);
    SDL_AtomicSet(&state->show_overlay, 0);
    SDL_AtomicSet(&state->move_left, 0);
    SDL_AtomicSet(&state->move_right, 0);
    SDL_AtomicSet(&state->game_phase, GAME_MENU);
    SDL_AtomicSet(&state->menu_selection, 1);
    SDL_AtomicSet(&state->pause_selection, 0);
    return SDL_CreateThread(render_thread, "render_thread", state);
}
