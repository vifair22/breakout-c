#include "render.h"
#include "draw.h"
#include "perf.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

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

static void draw_menu_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    int menu_w = state->play_width - 120;
    if (menu_w < 260) menu_w = state->play_width - 60;
    if (menu_w < 240) menu_w = state->play_width - 20;
    int menu_h = 210;
    int menu_x = state->play_x + (state->play_width - menu_w) / 2;
    int menu_y = state->play_y + (state->play_height - menu_h) / 2 - 24;

    SDL_Color glass = {24, 26, 38, 220};
    SDL_SetRenderDrawColor(r, glass.r, glass.g, glass.b, glass.a);
    draw_filled_rect(r, menu_x, menu_y, menu_w, menu_h);

    SDL_Color border = {70, 90, 140, 255};
    SDL_Rect border_rect = {menu_x, menu_y, menu_w, menu_h};
    SDL_SetRenderDrawColor(r, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(r, &border_rect);

    SDL_Color title = {210, 230, 255, 255};
    draw_text(r, menu_x + 24, menu_y + 18, 3, title, "BREAK OUT");
    draw_text(r, menu_x + 24, menu_y + 60, 2, title, "SELECT DIFFICULTY");

    int selection = SDL_AtomicGet(&state->menu_selection);
    int option_w = menu_w - 48;
    int option_x = menu_x + 24;
    int option_y = menu_y + 90;
    int option_h = 44;

    SDL_Color option_bg = {38, 42, 56, 255};
    SDL_Color option_bg_active = {62, 82, 122, 255};
    SDL_Color option_fg = {210, 220, 235, 255};

    char buffer[64];
    static const char *diff_names[] = {"EASY", "MEDIUM", "HARD"};

    // Difficulty option (paddle width preset).
    SDL_SetRenderDrawColor(r,
                           (selection == 0 ? option_bg_active.r : option_bg.r),
                           (selection == 0 ? option_bg_active.g : option_bg.g),
                           (selection == 0 ? option_bg_active.b : option_bg.b),
                           (selection == 0 ? option_bg_active.a : option_bg.a));
    draw_filled_rect(r, option_x, option_y, option_w, option_h);
    int diff = state->menu_difficulty;
    snprintf(buffer, sizeof(buffer), "DIFFICULTY: %s", diff_names[diff]);
    draw_text(r, option_x + 14, option_y + 12, 2, option_fg, buffer);

    // Start button.
    option_y += option_h + 16;
    SDL_Color start_bg = {82, 120, 90, 255};
    SDL_Color start_bg_active = {96, 150, 110, 255};
    SDL_SetRenderDrawColor(r,
                           (selection == 1 ? start_bg_active.r : start_bg.r),
                           (selection == 1 ? start_bg_active.g : start_bg.g),
                           (selection == 1 ? start_bg_active.b : start_bg.b),
                           (selection == 1 ? start_bg_active.a : start_bg.a));
    draw_filled_rect(r, option_x, option_y, option_w, option_h);
    draw_text(r, option_x + 14, option_y + 12, 2, title, "START");

    SDL_Color hint = {180, 190, 205, 255};
    int hint_x = menu_x + (menu_w - 395) / 2;
    draw_text(r, hint_x, menu_y + menu_h + 22, 2, hint, "ARROWS TO ADJUST   ENTER TO START");
}

static void draw_game_over_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    SDL_SetRenderDrawColor(r, 8, 8, 12, 170);
    draw_filled_rect(r, state->play_x, state->play_y, state->play_width, state->play_height);

    int box_w = state->play_width - 140;
    if (box_w < 320) box_w = state->play_width - 60;
    int box_h = 200;
    int box_x = state->play_x + (state->play_width - box_w) / 2;
    int box_y = state->play_y + (state->play_height - box_h) / 2;

    SDL_Color bg = {30, 32, 44, 240};
    SDL_SetRenderDrawColor(r, bg.r, bg.g, bg.b, bg.a);
    draw_filled_rect(r, box_x, box_y, box_w, box_h);
    SDL_Color border = {110, 70, 70, 255};
    SDL_Rect border_rect = {box_x, box_y, box_w, box_h};
    SDL_SetRenderDrawColor(r, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(r, &border_rect);

    SDL_Color title = {230, 120, 120, 255};
    draw_text(r, box_x + 28, box_y + 26, 3, title, "GAME OVER");
    SDL_Color info = {210, 230, 255, 255};
    char score_buf[64];
    snprintf(score_buf, sizeof(score_buf), "SCORE: %d", state->score);
    draw_text(r, box_x + 28, box_y + 74, 2, info, score_buf);

    char initials_buf[16] = {'\0'};
    for (int i = 0; i < 3; ++i) {
        initials_buf[i] = (i < state->initials_pos) ? state->initials_input[i] : '_';
    }
    initials_buf[3] = '\0';
    draw_text(r, box_x + 28, box_y + 108, 2, info, "ENTER INITIALS:");
    draw_text(r, box_x + 280, box_y + 108, 2, info, initials_buf);

    SDL_Color btn_bg = {70, 96, 140, 255};
    SDL_SetRenderDrawColor(r, btn_bg.r, btn_bg.g, btn_bg.b, btn_bg.a);
    draw_filled_rect(r, box_x + 24, box_y + box_h - 70, box_w - 48, 40);
    draw_text(r, box_x + 40, box_y + box_h - 60, 2, info, "ENTER TO SUBMIT");
}

static void draw_congrats_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    SDL_SetRenderDrawColor(r, 10, 16, 18, 200);
    draw_filled_rect(r, state->play_x, state->play_y, state->play_width, state->play_height);

    int box_w = state->play_width - 120;
    if (box_w < 300) box_w = state->play_width - 60;
    int box_h = 180;
    int box_x = state->play_x + (state->play_width - box_w) / 2;
    int box_y = state->play_y + (state->play_height - box_h) / 2;

    SDL_Color bg = {30, 58, 64, 240};
    SDL_Color border = {60, 140, 150, 255};
    SDL_Color title = {200, 245, 255, 255};
    SDL_Color info = {180, 220, 225, 255};

    SDL_SetRenderDrawColor(r, bg.r, bg.g, bg.b, bg.a);
    draw_filled_rect(r, box_x, box_y, box_w, box_h);
    SDL_Rect border_rect = {box_x, box_y, box_w, box_h};
    SDL_SetRenderDrawColor(r, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(r, &border_rect);

    draw_text(r, box_x + 28, box_y + 30, 3, title, "LEVEL CLEARED!");
    char buf[64];
    snprintf(buf, sizeof(buf), "Next: Level %d", state->level + 1);
    draw_text(r, box_x + 28, box_y + 84, 2, info, buf);
    draw_text(r, box_x + 28, box_y + 116, 2, info, "Get ready...");
}

static char difficulty_letter(int diff) {
    switch (diff) {
        case 0: return 'E';
        case 2: return 'H';
        default: return 'M';
    }
}

static bool any_bricks_remaining(const BrickGrid *bricks) {
    for (int row = 0; row < bricks->rows; ++row) {
        for (int col = 0; col < bricks->cols; ++col) {
            if (bricks->bricks[row][col]) return true;
        }
    }
    return false;
}

static void reset_ball_on_paddle(RenderState *state) {
    state->paddle_x = (float)state->play_x + ((float)state->play_width - state->paddle_w) * 0.5f;
    state->ball.x = state->paddle_x + state->paddle_w * 0.5f;
    state->ball.y = state->paddle_y - state->ball.radius - 1.0f;
    state->ball.angle_rad = normalize_angle((float)(M_PI / 4.0));
}

static void rebuild_bricks(BrickGrid *bricks) {
    for (int row = 0; row < bricks->rows; ++row) {
        for (int col = 0; col < bricks->cols; ++col) {
            bricks->bricks[row][col] = true;
        }
    }
}

void insert_high_score(RenderState *state, int score, const char *initials) {
    HighScore entry = {0};
    strncpy(entry.initials, initials, sizeof(entry.initials) - 1);
    entry.initials[sizeof(entry.initials) - 1] = '\0';
    entry.score = score;
    entry.difficulty = difficulty_letter(state->current_difficulty);

    for (int i = 0; i < HIGH_SCORE_COUNT; ++i) {
        if (score > state->highscores[i].score) {
            for (int j = HIGH_SCORE_COUNT - 1; j > i; --j) {
                state->highscores[j] = state->highscores[j - 1];
            }
            state->highscores[i] = entry;
            highscores_save(state->highscores);
            return;
        }
    }
}

static void start_next_level(RenderState *state) {
    state->level += 1;
    state->lives += 1;
    if (state->lives > 8) state->lives = 8;
    state->ball.speed *= 1.1f; // modest speed bump per level
    rebuild_bricks(&state->bricks);
    reset_ball_on_paddle(state);
    state->ball_respawn_timer = state->ball_respawn_delay;
    state->congrats_timer = 0.0f;
    SDL_AtomicSet(&state->move_left, 0);
    SDL_AtomicSet(&state->move_right, 0);
    SDL_AtomicSet(&state->game_phase, GAME_PLAYING);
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

    SDL_SetRenderDrawBlendMode(state->renderer, SDL_BLENDMODE_BLEND);

    while (SDL_AtomicGet(&state->running)) {
        Uint64 now_counter = SDL_GetPerformanceCounter();
        double dt = (double)(now_counter - last_counter) / (double)perf_freq;
        last_counter = now_counter;
        if (dt > 0.05) {
            dt = 0.05; // clamp to avoid giant steps when paused in debugger
        }
        if (state->congrats_timer > 0.0f) {
            state->congrats_timer -= (float)dt;
            if (state->congrats_timer < 0.0f) state->congrats_timer = 0.0f;
        }
        if (state->ball_respawn_timer > 0.0f) {
            state->ball_respawn_timer -= (float)dt;
            if (state->ball_respawn_timer < 0.0f) state->ball_respawn_timer = 0.0f;
        }

        GamePhase phase = (GamePhase)SDL_AtomicGet(&state->game_phase);
        if (phase == GAME_CONGRATS && state->congrats_timer <= 0.0f) {
            start_next_level(state);
            phase = (GamePhase)SDL_AtomicGet(&state->game_phase);
        }

        if (phase == GAME_PLAYING) {
            // Paddle input from main thread.
            float move_dir = 0.0f;
            if (state->ball_respawn_timer <= 0.0f) {
                if (SDL_AtomicGet(&state->move_left)) move_dir -= 1.0f;
                if (SDL_AtomicGet(&state->move_right)) move_dir += 1.0f;
            }
            state->paddle_x += move_dir * state->paddle_speed * (float)dt;
            float paddle_min_x = (float)state->play_x;
            float paddle_max_x = (float)(state->play_x + state->play_width) - state->paddle_w;
            if (state->paddle_x < paddle_min_x) state->paddle_x = paddle_min_x;
            if (state->paddle_x > paddle_max_x) state->paddle_x = paddle_max_x;

            float min_x = (float)state->play_x + state->ball.radius;
            float max_x = (float)(state->play_x + state->play_width) - state->ball.radius;
            float min_y = (float)state->play_y + state->ball.radius;
            float max_y = (float)(state->play_y + state->play_height) - state->ball.radius;

            BrickGrid *bricks = &state->bricks;

            if (state->ball_respawn_timer > 0.0f) {
                // Keep the ball stuck to the paddle while respawning.
                state->ball.x = state->paddle_x + state->paddle_w * 0.5f;
                state->ball.y = state->paddle_y - state->ball.radius - 1.0f;
            } else {
                // Break long movements into substeps to avoid tunneling through bricks at high speeds.
                float vx_full = cosf(state->ball.angle_rad) * state->ball.speed;
                float vy_full = sinf(state->ball.angle_rad) * state->ball.speed;
                float move_len = hypotf(vx_full * (float)dt, vy_full * (float)dt);
                float step_limit = fminf(state->ball.radius, (float)bricks->cell_h * 0.5f);
                if (step_limit < 1.0f) step_limit = state->ball.radius;
                int steps = (int)ceilf(move_len / step_limit);
                if (steps < 1) steps = 1;
                float sub_dt = (float)dt / (float)steps;

                bool level_cleared = false;
                for (int step = 0; step < steps; ++step) {
                    float vx = cosf(state->ball.angle_rad) * state->ball.speed;
                    float vy = sinf(state->ball.angle_rad) * state->ball.speed;
                    state->ball.x += vx * sub_dt;
                    state->ball.y += vy * sub_dt;

                    // Brick collisions.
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
                                if (!any_bricks_remaining(bricks)) {
                                    level_cleared = true;
                                }
                                break;
                            }
                        }
                    }

                    if (level_cleared) {
                        reset_ball_on_paddle(state);
                        state->ball_respawn_timer = state->ball_respawn_delay;
                        state->congrats_timer = 3.0f;
                        SDL_AtomicSet(&state->move_left, 0);
                        SDL_AtomicSet(&state->move_right, 0);
                        SDL_AtomicSet(&state->game_phase, GAME_CONGRATS);
                        break;
                    }

                    // Paddle bounce (only when moving downward).
                    vx = cosf(state->ball.angle_rad) * state->ball.speed;
                    vy = sinf(state->ball.angle_rad) * state->ball.speed;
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
                    state->lives--;
                    if (state->lives <= 0) {
                        state->pending_score = state->score;
                        state->initials_pos = 0;
                        state->initials_input[0] = 'A';
                        state->initials_input[1] = 'A';
                        state->initials_input[2] = 'A';
                        state->initials_input[3] = '\0';
                        SDL_AtomicSet(&state->game_phase, GAME_OVER);
                        SDL_AtomicSet(&state->move_left, 0);
                        SDL_AtomicSet(&state->move_right, 0);
                    } else {
                        state->paddle_x = (float)state->play_x + ((float)state->play_width - state->paddle_w) * 0.5f;
                            state->ball.x = state->paddle_x + state->paddle_w * 0.5f;
                            state->ball.y = state->paddle_y - state->ball.radius - 1.0f;
                            state->ball.angle_rad = normalize_angle((float)(M_PI / 4.0));
                            state->ball_respawn_timer = state->ball_respawn_delay;
                            SDL_AtomicSet(&state->move_left, 0);
                            SDL_AtomicSet(&state->move_right, 0);
                        }
                        break;
                    }
                }
            }
        }

        SDL_SetRenderDrawColor(state->renderer, 16, 16, 26, 255);
        SDL_RenderClear(state->renderer);

        // Playfield background inset to leave a border on all sides.
        SDL_Color play_color = {22, 22, 32, 255};
        SDL_SetRenderDrawColor(state->renderer, play_color.r, play_color.g, play_color.b, play_color.a);
        draw_filled_rect(state->renderer, state->play_x, state->play_y, state->play_width, state->play_height);

        if (phase != GAME_MENU) {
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
        }

        // Scoreboard panel on the right side, width configurable.
        int panel_x = state->play_x + state->play_width + state->play_margin;
        int panel_w = state->panel_width;
        SDL_SetRenderDrawColor(state->renderer, 28, 28, 40, 255);
        draw_filled_rect(state->renderer, panel_x, 0, panel_w, state->window_height);

        // Divider line.
        SDL_SetRenderDrawColor(state->renderer, 70, 70, 90, 255);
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
        } else {
            // Score digits.
            SDL_Color score_color = {220, 220, 235, 255};
            int digit_size = 36;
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
            SDL_Color level_color = {180, 210, 255, 255};
            draw_text(state->renderer, panel_x + 32, life_y + 32, 4, level_color, "LEVEL");
            draw_number(state->renderer, panel_x + 180, life_y + 24, 26, level_color, state->level);

            // High score table.
            SDL_Color hs_color = {190, 205, 225, 255};
            int hs_y = life_y + 120; // adjust positioning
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

        if (phase == GAME_MENU) {
            draw_menu_ui(state);
        } else if (phase == GAME_OVER) {
            draw_game_over_ui(state);
        } else if (phase == GAME_CONGRATS) {
            draw_congrats_ui(state);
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
    SDL_AtomicSet(&state->game_phase, GAME_MENU);
    SDL_AtomicSet(&state->menu_selection, 0);
    return SDL_CreateThread(render_thread, "render_thread", state);
}
