#include "render.h"
#include "draw.h"
#include "perf.h"
#include "game.h"
#include "ui.h"
#include "palette.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static void draw_particles(RenderState *state) {
    SDL_Color pc = kPalette.yellow_hi;
    Uint32 ticks = SDL_GetTicks();
    const float two_pi = 6.2831853f;
    const float flicker_hz = 2.25f; // slower shimmer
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
    SDL_Color hs_color = kPalette.white;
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

void render_draw(RenderState *state) {
    if (!state || !state->renderer) return;

    GamePhase phase = (GamePhase)SDL_AtomicGet(&state->game_phase);

    SDL_Color clear = kPalette.black;
    SDL_SetRenderDrawColor(state->renderer, clear.r, clear.g, clear.b, clear.a);
    SDL_RenderClear(state->renderer);

    SDL_Color play_color = kPalette.black;
    SDL_SetRenderDrawColor(state->renderer, play_color.r, play_color.g, play_color.b, play_color.a);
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

        SDL_Color paddle_color = kPalette.blue_hi;
        SDL_SetRenderDrawColor(state->renderer, paddle_color.r, paddle_color.g, paddle_color.b, paddle_color.a);
        draw_filled_rect(state->renderer, (int32_t)state->paddle_x, (int32_t)state->paddle_y, (int32_t)state->paddle_w, (int32_t)state->paddle_h);

        // Hide the ball once the game is over; draw for active/paused.
        if (phase != GAME_OVER && phase != GAME_CONGRATS) {
            SDL_SetRenderDrawColor(state->renderer, state->ball.color.r, state->ball.color.g, state->ball.color.b, state->ball.color.a);
            draw_filled_circle(state->renderer, (int32_t)state->ball.x, (int32_t)state->ball.y, (int32_t)state->ball.radius);
        }
        draw_particles(state);
    }

    int panel_x = state->play_x + state->play_width + state->play_margin;
    int panel_w = state->panel_width;
    SDL_Color panel_bg = kPalette.charcoal;
    SDL_SetRenderDrawColor(state->renderer, panel_bg.r, panel_bg.g, panel_bg.b, panel_bg.a);
    draw_filled_rect(state->renderer, panel_x, 0, panel_w, state->window_height);

    SDL_Color panel_line = kPalette.gray;
    SDL_SetRenderDrawColor(state->renderer, panel_line.r, panel_line.g, panel_line.b, panel_line.a);
    SDL_RenderDrawLine(state->renderer, panel_x, 0, panel_x, state->window_height);

    if (phase == GAME_MENU) {
        SDL_Color info = kPalette.gray;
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
        SDL_Color score_color = kPalette.white;
        int digit_size = 36;
        int score_x = panel_x + 32;
        int score_y = 40;
        draw_number(state->renderer, score_x, score_y, digit_size, score_color, state->score);

        SDL_Color life_color = kPalette.red_hi;
        int life_start_x = panel_x + 40;
        int life_y = score_y + digit_size * 2 + 32;
        int life_spacing = 32;
        int life_radius = 10;
        for (int i = 0; i < state->lives; ++i) {
            draw_filled_circle(state->renderer, life_start_x + i * life_spacing, life_y, life_radius);
        }
        SDL_Color level_color = kPalette.indigo_hi;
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
}
