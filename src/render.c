#include "render.h"
#include "draw.h"
#include "perf.h"
#include <math.h>
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float normalize_angle(float angle_rad) {
    const float two_pi = (float)(2.0 * M_PI);
    while (angle_rad < 0.0f) angle_rad += two_pi;
    while (angle_rad >= two_pi) angle_rad -= two_pi;
    return angle_rad;
}

static int circle_rect_intersect(const Ball *ball, float rx, float ry, float rw, float rh, float *out_dx, float *out_dy) {
    float nearest_x = fmaxf(rx, fminf(ball->x, rx + rw));
    float nearest_y = fmaxf(ry, fminf(ball->y, ry + rh));
    float dx = ball->x - nearest_x;
    float dy = ball->y - nearest_y;
    float dist_sq = dx * dx + dy * dy;
    if (dist_sq <= ball->radius * ball->radius) {
        if (out_dx) *out_dx = dx;
        if (out_dy) *out_dy = dy;
        return 1;
    }
    return 0;
}

static int render_thread(void *userdata) {
    RenderState *state = (RenderState *)userdata;

    const float target_frame_seconds = (state->target_frame_seconds > 0.0f)
                                           ? state->target_frame_seconds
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

    while (SDL_AtomicGet(&state->running)) {
        Uint64 now_counter = SDL_GetPerformanceCounter();
        double dt = (double)(now_counter - last_counter) / (double)perf_freq;
        last_counter = now_counter;
        if (dt > 0.05) {
            dt = 0.05; // clamp to avoid giant steps when paused in debugger
        }

        // Paddle input from main thread.
        float move_dir = 0.0f;
        if (SDL_AtomicGet(&state->move_left)) move_dir -= 1.0f;
        if (SDL_AtomicGet(&state->move_right)) move_dir += 1.0f;
        state->paddle_x += move_dir * state->paddle_speed * (float)dt;
        float paddle_min_x = (float)state->play_x;
        float paddle_max_x = (float)(state->play_x + state->play_width) - state->paddle_w;
        if (state->paddle_x < paddle_min_x) state->paddle_x = paddle_min_x;
        if (state->paddle_x > paddle_max_x) state->paddle_x = paddle_max_x;

        // Compute velocity components from angle and speed.
        float vx = cosf(state->ball.angle_rad) * state->ball.speed;
        float vy = sinf(state->ball.angle_rad) * state->ball.speed;

        state->ball.x += vx * (float)dt;
        state->ball.y += vy * (float)dt;

        float min_x = (float)state->play_x + state->ball.radius;
        float max_x = (float)(state->play_x + state->play_width) - state->ball.radius;
        float min_y = (float)state->play_y + state->ball.radius;
        float max_y = (float)(state->play_y + state->play_height) - state->ball.radius;

        // Brick collisions.
        BrickGrid *bricks = &state->bricks;
        bool brick_hit = false;
        for (int row = 0; row < bricks->rows && !brick_hit; ++row) {
            for (int col = 0; col < bricks->cols; ++col) {
                if (!bricks->bricks[row][col]) continue;
                float rx = (float)state->play_x + col * bricks->cell_w;
                float ry = (float)bricks->top + row * bricks->cell_h;
                float dx = 0.0f, dy = 0.0f;
                if (circle_rect_intersect(&state->ball, rx, ry, (float)bricks->cell_w, (float)bricks->cell_h, &dx, &dy)) {
                    bricks->bricks[row][col] = false;
                    state->score += 10;
                    float abs_dx = fabsf(dx);
                    float abs_dy = fabsf(dy);
                    if (abs_dx > abs_dy) {
                        float penetration = state->ball.radius - abs_dx;
                        state->ball.x += (dx > 0.0f ? 1.0f : -1.0f) * penetration;
                        state->ball.angle_rad = M_PI - state->ball.angle_rad;
                    } else {
                        float penetration = state->ball.radius - abs_dy;
                        state->ball.y += (dy > 0.0f ? 1.0f : -1.0f) * penetration;
                        state->ball.angle_rad = -state->ball.angle_rad;
                    }
                    state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
                    brick_hit = true;
                    break;
                }
            }
        }

        // Paddle bounce (only when moving downward).
        if (vy > 0.0f) {
            float paddle_left = state->paddle_x;
            float paddle_right = state->paddle_x + state->paddle_w;
            float paddle_top = state->paddle_y;
            float paddle_bottom = state->paddle_y + state->paddle_h;

            float nearest_x = fmaxf(paddle_left, fminf(state->ball.x, paddle_right));
            float nearest_y = fmaxf(paddle_top, fminf(state->ball.y, paddle_bottom));
            float dx = state->ball.x - nearest_x;
            float dy = state->ball.y - nearest_y;
            float dist_sq = dx * dx + dy * dy;
            if (dist_sq <= state->ball.radius * state->ball.radius) {
                state->ball.y = paddle_top - state->ball.radius;
                float center = state->paddle_x + state->paddle_w * 0.5f;
                float offset = (state->ball.x - center) / (state->paddle_w * 0.5f);
                if (offset < -1.0f) offset = -1.0f;
                if (offset > 1.0f) offset = 1.0f;
                float max_deflect = (float)(70.0 * M_PI / 180.0);
                state->ball.angle_rad = (-M_PI * 0.5f) + offset * max_deflect;
                state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
                // Recompute velocity for remaining frame time not simulated; rely on next frame.
            }
        }

        if (state->ball.x < min_x) {
            state->ball.x = min_x;
            state->ball.angle_rad = M_PI - state->ball.angle_rad;
            state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
        } else if (state->ball.x > max_x) {
            state->ball.x = max_x;
            state->ball.angle_rad = M_PI - state->ball.angle_rad;
            state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
        }
        if (state->ball.y < min_y) {
            state->ball.y = min_y;
            state->ball.angle_rad = -state->ball.angle_rad;
            state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
        } else if (state->ball.y > max_y) {
            if (state->lives > 0) state->lives--;
            state->ball.y = max_y;
            state->ball.angle_rad = -state->ball.angle_rad;
            state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
        }

        SDL_SetRenderDrawColor(state->renderer, 16, 16, 26, 255);
        SDL_RenderClear(state->renderer);

        // Playfield background inset to leave a border on all sides.
        SDL_Color play_color = {22, 22, 32, 255};
        SDL_SetRenderDrawColor(state->renderer, play_color.r, play_color.g, play_color.b, play_color.a);
        draw_filled_rect(state->renderer, state->play_x, state->play_y, state->play_width, state->play_height);

        // Bricks.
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
                int x = state->play_x + col * draw_grid->cell_w + brick_inset;
                int y = draw_grid->top + row * draw_grid->cell_h + brick_inset;
                draw_filled_rect(state->renderer, x, y, brick_draw_w, brick_draw_h);
            }
        }

        // Paddle.
        SDL_Color paddle_color = {160, 200, 255, 255};
        SDL_SetRenderDrawColor(state->renderer, paddle_color.r, paddle_color.g, paddle_color.b, paddle_color.a);
        draw_filled_rect(state->renderer, (int32_t)state->paddle_x, (int32_t)state->paddle_y, (int32_t)state->paddle_w, (int32_t)state->paddle_h);

        SDL_SetRenderDrawColor(state->renderer, state->ball.color.r, state->ball.color.g, state->ball.color.b, state->ball.color.a);
        draw_filled_circle(state->renderer, (int32_t)state->ball.x, (int32_t)state->ball.y, (int32_t)state->ball.radius);

        // Scoreboard panel on the right side, width configurable.
        int panel_x = state->play_x + state->play_width + state->play_margin;
        int panel_w = state->panel_width;
        SDL_SetRenderDrawColor(state->renderer, 28, 28, 40, 255);
        draw_filled_rect(state->renderer, panel_x, 0, panel_w, state->window_height);

        // Divider line.
        SDL_SetRenderDrawColor(state->renderer, 70, 70, 90, 255);
        SDL_RenderDrawLine(state->renderer, panel_x, 0, panel_x, state->window_height);

        // Score digits.
        SDL_Color score_color = {220, 220, 235, 255};
        int digit_size = 28;
        int score_x = panel_x + 32;
        int score_y = 40;
        draw_number(state->renderer, score_x, score_y, digit_size, score_color, state->score);

        // Lives as small circles.
        SDL_Color life_color = {255, 120, 120, 255};
        int life_start_x = panel_x + 40;
        int life_y = score_y + digit_size * 2 + 32;
        int life_spacing = 32;
        int life_radius = 10;
        for (int i = 0; i < state->lives; ++i) {
            draw_filled_circle(state->renderer, life_start_x + i * life_spacing, life_y, life_radius);
        }

        SDL_RenderPresent(state->renderer);

        bool vsync_on = state->vsync_enabled;

        if (!vsync_on && target_frame_seconds > 0.0f) {
            // Manual frame cap with a coarse sleep + short spin to avoid 15.6ms timer jitter on Windows.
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
                    // Spin for the final couple of milliseconds to stay near the target.
                    while (remaining > 0.0) {
                        cap_counter = SDL_GetPerformanceCounter();
                        remaining = (double)target_frame_seconds -
                                    (double)(cap_counter - now_counter) / (double)perf_freq;
                    }
                    break;
                }
            }
        }

        // Perf overlay sampling (once per second) including frame counting.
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

            if (SDL_AtomicGet(&state->show_overlay)) {
                char cpu_buf[16] = "cpu:?";
                char mem_buf[24] = "mem:?";
                char target_buf[24];

                if (perf_sample.cpu_percent >= 0.0f) {
                    snprintf(cpu_buf, sizeof(cpu_buf), "CPU: %.1f%%", perf_sample.cpu_percent);
                }
                if (perf_sample.mem_mb >= 0.0f) {
                    snprintf(mem_buf, sizeof(mem_buf), "Mem: %.1f MB", perf_sample.mem_mb);
                }
                int cap_hz = 0;
                if (state->vsync_enabled) {
                    cap_hz = target_hz;
                } else {
                    cap_hz = target_hz;
                }

                if (cap_hz > 0) {
                    snprintf(target_buf, sizeof(target_buf), "Target: %d", cap_hz);
                } else {
                    snprintf(target_buf, sizeof(target_buf), "Target: uncapped");
                }

                char present_buf[32];
                int vsync_on_now = state->vsync_enabled ? 1 : 0;
                if (vsync_on_now && !state->vsync_supported) {
                    snprintf(present_buf, sizeof(present_buf), "VSync (locked)");
                } else if (vsync_on_now) {
                    snprintf(present_buf, sizeof(present_buf), "VSync");
                } else {
                    snprintf(present_buf, sizeof(present_buf), "Cap ~%dHz", target_hz > 0 ? target_hz : 60);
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
                SDL_SetWindowTitle(state->window, title_buffer);
            } else {
                snprintf(title_buffer, sizeof(title_buffer), "%s - FPS: %.1f", state->window_title, last_fps);
                SDL_SetWindowTitle(state->window, title_buffer);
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
    return SDL_CreateThread(render_thread, "render_thread", state);
}
