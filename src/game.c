#include "game.h"
#include "render.h"
#include "audio.h"
#include <math.h>
#include <SDL.h>
#include <stdlib.h>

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

void game_reset_ball_on_paddle(RenderState *state) {
    state->paddle_x = (float)state->play_x + ((float)state->play_width - state->paddle_w) * 0.5f;
    state->ball.x = state->paddle_x + state->paddle_w * 0.5f;
    state->ball.y = state->paddle_y - state->ball.radius - 1.0f;
    state->ball.angle_rad = normalize_angle((float)(M_PI / 4.0));
}

void game_reset_bricks(BrickGrid *bricks) {
    bricks->brick_count = bricks->rows * bricks->cols;
    for (int row = 0; row < bricks->rows; ++row) {
        for (int col = 0; col < bricks->cols; ++col) {
            bricks->bricks[row][col] = true;
        }
    }
}

static void spawn_particles(RenderState *state,
                            int count,
                            float cx,
                            float cy,
                            float speed_min,
                            float speed_range,
                            float life) {
    const int max_particles = (int)(sizeof(state->particles) / sizeof(state->particles[0]));
    for (int i = 0; i < count && state->particle_count < max_particles; ++i) {
        float angle = ((float)rand() / (float)RAND_MAX) * (float)(2.0 * M_PI);
        float speed = speed_min + speed_range * ((float)rand() / (float)RAND_MAX);
        int idx = state->particle_count++;
        state->particles[idx].x = cx;
        state->particles[idx].y = cy;
        state->particles[idx].vx = cosf(angle) * speed;
        state->particles[idx].vy = sinf(angle) * speed;
        state->particles[idx].life = life;
        state->particles[idx].life0 = state->particles[idx].life;
    }
}

static void spawn_brick_particles(RenderState *state, float cx, float cy) {
    spawn_particles(state, 6, cx, cy, 120.0f, 160.0f, 0.5f);
}

static void spawn_ball_explosion(RenderState *state, float cx, float cy) {
    spawn_particles(state, 20, cx, cy, 180.0f, 220.0f, 1.5f);
}

static void start_next_level(RenderState *state);
static void update_particles(RenderState *state, float fdt);

static float clamp_dt(double dt) {
    if (dt > 0.05) {
        dt = 0.05; // clamp to avoid giant steps when paused in debugger
    }
    return (float)dt;
}

static void update_timers(RenderState *state, float fdt) {
    if (state->congrats_timer > 0.0f) {
        state->congrats_timer -= fdt;
        if (state->congrats_timer < 0.0f) state->congrats_timer = 0.0f;
    }
    if (state->ball_respawn_timer > 0.0f) {
        state->ball_respawn_timer -= fdt;
        if (state->ball_respawn_timer < 0.0f) state->ball_respawn_timer = 0.0f;
    }
}

static GamePhase refresh_game_phase(RenderState *state) {
    GamePhase phase = (GamePhase)SDL_AtomicGet(&state->game_phase);
    if (phase == GAME_CONGRATS && state->congrats_timer <= 0.0f) {
        start_next_level(state);
        phase = (GamePhase)SDL_AtomicGet(&state->game_phase);
    }
    return phase;
}

static void update_particles_if_any(RenderState *state, float fdt) {
    if (state->particle_count > 0) {
        update_particles(state, fdt);
    }
}

static void update_paddle_position(RenderState *state, float fdt) {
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
}

static void tether_ball_to_paddle(RenderState *state) {
    state->ball.x = state->paddle_x + state->paddle_w * 0.5f;
    state->ball.y = state->paddle_y - state->ball.radius - 1.0f;
}

typedef struct BallBounds {
    float min_x;
    float max_x;
    float min_y;
    float max_y;
} BallBounds;

static bool handle_brick_collisions(RenderState *state,
                                    BrickGrid *bricks,
                                    float bricks_left,
                                    float bricks_right,
                                    float bricks_top,
                                    float bricks_bottom,
                                    bool *angle_changed,
                                    bool *level_cleared) {
    bool brick_hit = false;
    float ball_left = state->ball.x - state->ball.radius;
    float ball_right = state->ball.x + state->ball.radius;
    float ball_top = state->ball.y - state->ball.radius;
    float ball_bottom = state->ball.y + state->ball.radius;
    if (ball_bottom >= bricks_top && ball_top <= bricks_bottom &&
        ball_right >= bricks_left && ball_left <= bricks_right) {
        int col_min = (int)floorf((ball_left - bricks_left) / bricks->cell_w);
        int col_max = (int)floorf((ball_right - bricks_left) / bricks->cell_w);
        int row_min = (int)floorf((ball_top - bricks_top) / bricks->cell_h);
        int row_max = (int)floorf((ball_bottom - bricks_top) / bricks->cell_h);
        if (col_min < 0) col_min = 0;
        if (row_min < 0) row_min = 0;
        if (col_max >= bricks->cols) col_max = bricks->cols - 1;
        if (row_max >= bricks->rows) row_max = bricks->rows - 1;

        for (int row = row_min; row <= row_max && !brick_hit; ++row) {
            for (int col = col_min; col <= col_max; ++col) {
                if (!bricks->bricks[row][col]) continue;
                SDL_Rect brick_r = brick_rect(bricks, col, row, state->play_x);
                float rx = (float)brick_r.x;
                float ry = (float)brick_r.y;
                float dx = 0.0f, dy = 0.0f;
                if (circle_rect_intersect(&state->ball, rx, ry, (float)brick_r.w, (float)brick_r.h, &dx, &dy)) {
                    bricks->bricks[row][col] = false;
                    if (bricks->brick_count > 0) bricks->brick_count--;
                    state->brick_chain++;
                    state->score += 10 * state->brick_chain;
                    float cx = rx + brick_r.w * 0.5f;
                    float cy = ry + brick_r.h * 0.5f;
                    spawn_brick_particles(state, cx, cy);
                    float abs_dx = fabsf(dx);
                    float abs_dy = fabsf(dy);
                    float pen_x = state->ball.radius - abs_dx;
                    float pen_y = state->ball.radius - abs_dy;
                    // Reflect on the axis with the shallower penetration; if tied, reflect both to avoid tunneling through corners.
                    if (pen_x < pen_y) {
                        state->ball.x += (dx > 0.0f ? 1.0f : -1.0f) * pen_x;
                        state->ball.angle_rad = M_PI - state->ball.angle_rad;
                    } else if (pen_y < pen_x) {
                        state->ball.y += (dy > 0.0f ? 1.0f : -1.0f) * pen_y;
                        state->ball.angle_rad = -state->ball.angle_rad;
                    } else {
                        state->ball.x += (dx > 0.0f ? 1.0f : -1.0f) * pen_x;
                        state->ball.y += (dy > 0.0f ? 1.0f : -1.0f) * pen_y;
                        state->ball.angle_rad = normalize_angle(state->ball.angle_rad + (float)M_PI);
                    }
                    state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
                    *angle_changed = true;
                    brick_hit = true;
                    if (bricks->brick_count <= 0) {
                        *level_cleared = true;
                    }
                    break;
                }
            }
        }
    }
    return brick_hit;
}

static void handle_paddle_bounce(RenderState *state, float vy) {
    if (vy <= 0.0f) return;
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

static void enter_congrats(RenderState *state) {
    state->ball_respawn_timer = state->ball_respawn_delay;
    state->congrats_timer = 3.0f;
    SDL_AtomicSet(&state->move_left, 0);
    SDL_AtomicSet(&state->move_right, 0);
    SDL_AtomicSet(&state->game_phase, GAME_CONGRATS);
}

static bool handle_wall_and_floor(RenderState *state, BallBounds bounds) {
    if (state->ball.x < bounds.min_x) {
        state->ball.x = bounds.min_x;
        state->ball.angle_rad = M_PI - state->ball.angle_rad;
        state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
    } else if (state->ball.x > bounds.max_x) {
        state->ball.x = bounds.max_x;
        state->ball.angle_rad = M_PI - state->ball.angle_rad;
        state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
    }
    if (state->ball.y < bounds.min_y) {
        state->ball.y = bounds.min_y;
        state->ball.angle_rad = -state->ball.angle_rad;
        state->ball.angle_rad = normalize_angle(state->ball.angle_rad);
    } else if (state->ball.y > bounds.max_y) {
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
            game_reset_ball_on_paddle(state);
            state->ball_respawn_timer = state->ball_respawn_delay;
            SDL_AtomicSet(&state->move_left, 0);
            SDL_AtomicSet(&state->move_right, 0);
        }
        spawn_ball_explosion(state, explode_x, explode_y);
        return true;
    }
    return false;
}

static void simulate_ball(RenderState *state, float fdt) {
    BrickGrid *bricks = &state->bricks;
    float min_x = (float)state->play_x + state->ball.radius;
    float max_x = (float)(state->play_x + state->play_width) - state->ball.radius;
    float min_y = (float)state->play_y + state->ball.radius;
    float max_y = (float)(state->play_y + state->play_height) - state->ball.radius;
    BallBounds bounds = { min_x, max_x, min_y, max_y };

    float vx_full = cosf(state->ball.angle_rad) * state->ball.speed;
    float vy_full = sinf(state->ball.angle_rad) * state->ball.speed;
    float move_len = hypotf(vx_full * fdt, vy_full * fdt);
    float step_limit = fminf(state->ball.radius, (float)bricks->cell_h * 0.5f);
    if (step_limit < 1.0f) step_limit = state->ball.radius;
    int steps = (int)ceilf(move_len / step_limit);
    if (steps < 1) steps = 1;
    float sub_dt = fdt / (float)steps;

    bool level_cleared = false;
    float bricks_left = (float)state->play_x;
    float bricks_right = bricks_left + bricks->cols * bricks->cell_w;
    float bricks_top = (float)bricks->top;
    float bricks_bottom = bricks_top + bricks->rows * bricks->cell_h;

    for (int step = 0; step < steps; ++step) {
        float vx = cosf(state->ball.angle_rad) * state->ball.speed;
        float vy = sinf(state->ball.angle_rad) * state->ball.speed;
        state->ball.x += vx * sub_dt;
        state->ball.y += vy * sub_dt;

        bool angle_changed = false;
        handle_brick_collisions(state,
                                bricks,
                                bricks_left,
                                bricks_right,
                                bricks_top,
                                bricks_bottom,
                                &angle_changed,
                                &level_cleared);

        if (level_cleared) {
            enter_congrats(state);
            break;
        }

        if (angle_changed) {
            vx = cosf(state->ball.angle_rad) * state->ball.speed;
            vy = sinf(state->ball.angle_rad) * state->ball.speed;
        }

        handle_paddle_bounce(state, vy);
        if (handle_wall_and_floor(state, bounds)) {
            break;
        }
    }
}

static void update_particles(RenderState *state, float fdt) {
    float damp = 0.98f;
    float wall_left = (float)state->play_x;
    float wall_right = (float)(state->play_x + state->play_width);
    float wall_top = (float)state->play_y;
    float wall_bottom = (float)(state->play_y + state->play_height);
    BrickGrid *bricks = &state->bricks;
    float brick_area_bottom = (float)bricks->top + bricks->rows * bricks->cell_h;
    float brick_area_right = (float)state->play_x + bricks->cols * bricks->cell_w;
    int count = state->particle_count;
    for (int i = 0; i < count; ) {
        float life = state->particles[i].life - fdt;
        state->particles[i].life = life;
        state->particles[i].x += state->particles[i].vx * fdt;
        state->particles[i].y += state->particles[i].vy * fdt;
        state->particles[i].vy += 400.0f * fdt;
        state->particles[i].vx *= damp;
        state->particles[i].vy *= damp;
        float px = state->particles[i].x;
        float py = state->particles[i].y;
        // Bounce off walls/roof; remove if touching bottom.
        if (px < wall_left) {
            state->particles[i].x = wall_left;
            state->particles[i].vx = -state->particles[i].vx * 0.75f;
        } else if (px > wall_right) {
            state->particles[i].x = wall_right;
            state->particles[i].vx = -state->particles[i].vx * 0.75f;
        }
        if (py < wall_top) {
            state->particles[i].y = wall_top;
            state->particles[i].vy = -state->particles[i].vy * 0.75f;
        } else if (py > wall_bottom) {
            life = -1.0f; // mark for removal at bottom
        }

        // Collide with bricks (only those still present).
        if (py >= bricks->top && py <= brick_area_bottom && px >= state->play_x && px <= brick_area_right) {
            int col = (int)((px - state->play_x) / bricks->cell_w);
            int row = (int)((py - bricks->top) / bricks->cell_h);
            if (row >= 0 && row < bricks->rows && col >= 0 && col < bricks->cols && bricks->bricks[row][col]) {
                float cell_x = (float)state->play_x + col * bricks->cell_w;
                float cell_y = (float)bricks->top + row * bricks->cell_h;
                float cell_r = cell_x + bricks->cell_w;
                float cell_b = cell_y + bricks->cell_h;
                float dx_left = px - cell_x;
                float dx_right = cell_r - px;
                float dy_top = py - cell_y;
                float dy_bottom = cell_b - py;
                float min_pen = dx_left;
                int axis = 0; // 0=x left,1=x right,2=y top,3=y bottom
                if (dx_right < min_pen) { min_pen = dx_right; axis = 1; }
                if (dy_top < min_pen) { min_pen = dy_top; axis = 2; }
                if (dy_bottom < min_pen) { min_pen = dy_bottom; axis = 3; }
                if (axis == 0) {
                    state->particles[i].x = cell_x;
                    state->particles[i].vx = -fabsf(state->particles[i].vx) * 0.7f;
                } else if (axis == 1) {
                    state->particles[i].x = cell_r;
                    state->particles[i].vx = fabsf(state->particles[i].vx) * 0.7f;
                } else if (axis == 2) {
                    state->particles[i].y = cell_y;
                    state->particles[i].vy = -fabsf(state->particles[i].vy) * 0.7f;
                } else {
                    state->particles[i].y = cell_b;
                    state->particles[i].vy = fabsf(state->particles[i].vy) * 0.7f;
                }
            }
        }

        // Collide with paddle.
        float paddle_left = state->paddle_x;
        float paddle_right = state->paddle_x + state->paddle_w;
        float paddle_top = state->paddle_y;
        float paddle_bottom = state->paddle_y + state->paddle_h;
        if (px >= paddle_left && px <= paddle_right && py >= paddle_top && py <= paddle_bottom) {
            state->particles[i].y = paddle_top;
            state->particles[i].vy = -fabsf(state->particles[i].vy) * 0.8f;
            state->particles[i].vx *= 0.9f;
        }

        if (life <= 0.0f) {
            state->particles[i] = state->particles[count - 1];
            count--;
            continue;
        }
        ++i;
    }
    state->particle_count = count;
}

static void start_next_level(RenderState *state) {
    state->level += 1;
    state->lives += 1;
    if (state->lives > 8) state->lives = 8;
    state->ball.speed *= 1.1f; // modest speed bump per level
    state->particle_count = 0;
    game_reset_bricks(&state->bricks);
    game_reset_ball_on_paddle(state);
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
    float fdt = clamp_dt(dt);
    update_timers(state, fdt);
    GamePhase phase = refresh_game_phase(state);
    if (phase != GAME_PLAYING) {
        update_particles_if_any(state, fdt);
        return;
    }

    update_paddle_position(state, fdt);

    if (state->ball_respawn_timer > 0.0f) {
        tether_ball_to_paddle(state);
    } else {
        simulate_ball(state, fdt);
    }

    update_particles(state, fdt);
}
