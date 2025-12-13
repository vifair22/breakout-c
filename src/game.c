#include "game.h"
#include "render.h"
#include "audio.h"
#include <math.h>
#include <SDL.h>
#include <stdlib.h>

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

static void spawn_brick_particles(RenderState *state, float cx, float cy) {
    const int max_particles = (int)(sizeof(state->particles) / sizeof(state->particles[0]));
    int count = 6;
    for (int i = 0; i < count && state->particle_count < max_particles; ++i) {
        float angle = ((float)rand() / (float)RAND_MAX) * (float)(2.0 * M_PI);
        float speed = 120.0f + 160.0f * ((float)rand() / (float)RAND_MAX);
        int idx = state->particle_count++;
        state->particles[idx].x = cx;
        state->particles[idx].y = cy;
        state->particles[idx].vx = cosf(angle) * speed;
        state->particles[idx].vy = sinf(angle) * speed;
        state->particles[idx].life = 0.2f;
    }
}

static void spawn_ball_explosion(RenderState *state, float cx, float cy) {
    const int max_particles = (int)(sizeof(state->particles) / sizeof(state->particles[0]));
    int count = 20;
    for (int i = 0; i < count && state->particle_count < max_particles; ++i) {
        float angle = ((float)rand() / (float)RAND_MAX) * (float)(2.0 * M_PI);
        float speed = 180.0f + 220.0f * ((float)rand() / (float)RAND_MAX);
        int idx = state->particle_count++;
        state->particles[idx].x = cx;
        state->particles[idx].y = cy;
        state->particles[idx].vx = cosf(angle) * speed;
        state->particles[idx].vy = sinf(angle) * speed;
        state->particles[idx].life = 0.25f;
    }
}

static void start_next_level(RenderState *state) {
    state->level += 1;
    state->lives += 1;
    if (state->lives > 8) state->lives = 8;
    state->ball.speed *= 1.1f; // modest speed bump per level
    state->particle_count = 0;
    rebuild_bricks(&state->bricks);
    reset_ball_on_paddle(state);
    state->ball_respawn_timer = state->ball_respawn_delay;
    state->congrats_timer = 0.0f;
    SDL_AtomicSet(&state->move_left, 0);
    SDL_AtomicSet(&state->move_right, 0);
    SDL_AtomicSet(&state->game_phase, GAME_PLAYING);
}

char game_difficulty_letter(int diff) {
    switch (diff) {
        case 0: return 'E';
        case 2: return 'H';
        default: return 'M';
    }
}

void game_tick(RenderState *state, double dt) {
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
    if (phase != GAME_PLAYING) return;

    float fdt = (float)dt;
    float move_dir = 0.0f;
    if (state->ball_respawn_timer <= 0.0f) {
        if (SDL_AtomicGet(&state->move_left)) move_dir -= 1.0f;
        if (SDL_AtomicGet(&state->move_right)) move_dir += 1.0f;
    }
    state->paddle_x += move_dir * state->paddle_speed * fdt;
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
        state->ball.x = state->paddle_x + state->paddle_w * 0.5f;
        state->ball.y = state->paddle_y - state->ball.radius - 1.0f;
    } else {
        float vx_full = cosf(state->ball.angle_rad) * state->ball.speed;
        float vy_full = sinf(state->ball.angle_rad) * state->ball.speed;
        float move_len = hypotf(vx_full * fdt, vy_full * fdt);
        float step_limit = fminf(state->ball.radius, (float)bricks->cell_h * 0.5f);
        if (step_limit < 1.0f) step_limit = state->ball.radius;
        int steps = (int)ceilf(move_len / step_limit);
        if (steps < 1) steps = 1;
        float sub_dt = fdt / (float)steps;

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
                        state->brick_chain ++;
                        state->score += 10 * state->brick_chain;
                        float cx = rx + bricks->cell_w * 0.5f;
                        float cy = ry + bricks->cell_h * 0.5f;
                        spawn_brick_particles(state, cx, cy);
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
                state->brick_chain = 0;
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
                float explode_x = state->ball.x;
                float explode_y = state->ball.y;
                state->lives--;
                state->brick_chain = 0;
                if (state->lives <= 0) {
                    state->pending_score = state->score;
                    state->initials_pos = 0;
                    state->initials_input[0] = '?';
                    state->initials_input[1] = '?';
                    state->initials_input[2] = '?';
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
                spawn_ball_explosion(state, explode_x, explode_y);
                break;
            }
        }
    }

    // Particle update.
    float damp = 0.98f;
    int count = state->particle_count;
    for (int i = 0; i < count; ) {
        float life = state->particles[i].life - fdt;
        state->particles[i].life = life;
        state->particles[i].x += state->particles[i].vx * fdt;
        state->particles[i].y += state->particles[i].vy * fdt;
        state->particles[i].vy += 400.0f * fdt;
        state->particles[i].vx *= damp;
        state->particles[i].vy *= damp;
        if (life <= 0.0f) {
            state->particles[i] = state->particles[count - 1];
            count--;
            continue;
        }
        ++i;
    }
    state->particle_count = count;
}
