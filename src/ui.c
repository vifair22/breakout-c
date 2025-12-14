#include "ui.h"
#include "render.h"
#include "draw.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

static SDL_Rect modal_rect(RenderState *state, int box_h) {
    int box_w = state->play_width - 140;
    if (box_w < 320) box_w = state->play_width - 60;
    SDL_Rect rect = {
        state->play_x + (state->play_width - box_w) / 2,
        state->play_y + (state->play_height - box_h) / 2,
        box_w,
        box_h};
    return rect;
}

static int text_width_px(const char *text, int scale) {
    const int glyph_w = 5;
    const int advance = (glyph_w + 1) * scale;
    int width = 0;
    for (const char *p = text; *p; ++p) {
        if (*p == '\n') break;
        width += advance;
    }
    if (width > 0) width -= scale; // trim trailing spacing for closer centering
    return width;
}

static void draw_overlay(RenderState *state, SDL_Color color) {
    SDL_Renderer *r = state->renderer;
    SDL_SetRenderDrawColor(r, color.r, color.g, color.b, color.a);
    draw_filled_rect(r, state->play_x, state->play_y, state->play_width, state->play_height);
}

static void draw_text_centered(SDL_Renderer *renderer,
                               int rect_x, int rect_y, int rect_w, int rect_h,
                               int scale, SDL_Color color, const char *text) {
    int tw = text_width_px(text, scale);
    int th = 7 * scale;
    int x = rect_x + (rect_w - tw) / 2;
    int y = rect_y + (rect_h - th) / 2;
    draw_text(renderer, x, y, scale, color, text);
}

static void draw_modal(SDL_Renderer *renderer, SDL_Rect rect, SDL_Color bg, SDL_Color border) {
    SDL_SetRenderDrawColor(renderer, bg.r, bg.g, bg.b, bg.a);
    draw_filled_rect(renderer, rect.x, rect.y, rect.w, rect.h);
    SDL_SetRenderDrawColor(renderer, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(renderer, &rect);
}

static bool blink(Uint32 ticks, Uint32 period_ms) {
    return ((ticks / period_ms) % 2) == 0;
}

static void draw_option(SDL_Renderer *renderer,
                        SDL_Rect rect,
                        SDL_Color base,
                        SDL_Color active,
                        SDL_Color fg,
                        bool is_active,
                        int text_scale,
                        const char *label,
                        bool show_label) {
    SDL_Color fill = is_active ? active : base;
    SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, fill.a);
    draw_filled_rect(renderer, rect.x, rect.y, rect.w, rect.h);
    if (show_label) {
        draw_text_centered(renderer, rect.x, rect.y, rect.w, rect.h, text_scale, fg, label);
    }
}

void draw_menu_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    SDL_Rect menu_rect = modal_rect(state, 220);

    SDL_Color glass = {24, 26, 38, 220};
    SDL_Color border = {70, 90, 140, 255};
    draw_modal(r, menu_rect, glass, border);

    SDL_Color title = {210, 230, 255, 255};
    draw_text(r, menu_rect.x + 24, menu_rect.y + 18, 3, title, "BREAK OUT");
    draw_text(r, menu_rect.x + 24, menu_rect.y + 60, 2, title, "SELECT DIFFICULTY");

    int selection = SDL_AtomicGet(&state->menu_selection);
    Uint32 ticks = SDL_GetTicks();
    bool start_blink_on = (selection == 1) ? blink(ticks, 350) : true;
    int option_w = menu_rect.w - 48;
    SDL_Rect option_rect = {menu_rect.x + 24, menu_rect.y + 90, option_w, 44};

    SDL_Color option_bg = {38, 42, 56, 255};
    SDL_Color option_bg_active = {62, 82, 122, 255};
    SDL_Color option_fg = {210, 220, 235, 255};

    char buffer[64];
    static const char *diff_names[] = {"EASY", "MEDIUM", "HARD"};

    int diff = state->menu_difficulty;
    snprintf(buffer, sizeof(buffer), "DIFFICULTY: %s", diff_names[diff]);
    draw_option(r,
                option_rect,
                option_bg,
                option_bg_active,
                option_fg,
                selection == 0,
                2,
                buffer,
                true);

    option_rect.y += option_rect.h + 16;
    SDL_Color start_bg = {82, 120, 90, 255};
    SDL_Color start_bg_active = {96, 150, 110, 255};
    draw_option(r,
                option_rect,
                start_bg,
                start_bg_active,
                title,
                selection == 1,
                2,
                "START",
                start_blink_on);

    SDL_Color hint = {180, 190, 205, 255};
    int hint_x = menu_rect.x + (menu_rect.w - 395) / 2;
    draw_text(r, hint_x, menu_rect.y + menu_rect.h + 22, 2, hint, "ARROWS TO ADJUST   ENTER TO START");
}

void draw_game_over_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    Uint32 ticks = SDL_GetTicks();
    draw_overlay(state, (SDL_Color){8, 8, 12, 170});
    SDL_Rect box = modal_rect(state, 220);

    SDL_Color bg = {30, 32, 44, 240};
    SDL_Color border = {110, 70, 70, 255};
    draw_modal(r, box, bg, border);

    SDL_Color title = {230, 120, 120, 255};
    draw_text_centered(r, box.x, box.y + 16, box.w, 40, 3, title, "GAME OVER");
    SDL_Color info = {210, 230, 255, 255};
    char score_buf[64];
    snprintf(score_buf, sizeof(score_buf), "SCORE: %d", state->score);
    draw_text(r, box.x + 28, box.y + 74, 2, info, score_buf);

    char initials_buf[16] = {'\0'};
    bool blink_on = blink(ticks, 400);
    for (int i = 0; i < 3; ++i) {
        if (i < state->initials_pos) {
            initials_buf[i] = state->initials_input[i];
        } else if (i == state->initials_pos) {
            initials_buf[i] = blink_on ? '_' : ' ';
        } else {
            initials_buf[i] = '_';
        }
    }
    initials_buf[3] = '\0';
    draw_text(r, box.x + 28, box.y + 108, 2, info, "ENTER INITIALS:");
    draw_text(r, box.x + 280, box.y + 108, 2, info, initials_buf);

    SDL_Color btn_bg = {70, 96, 140, 255};
    bool show_submit = true;
    if (state->initials_pos >= 3) {
        show_submit = blink_on;
    }
    SDL_Rect submit_rect = {box.x + 24, box.y + box.h - 70, box.w - 48, 40};
    draw_option(r, submit_rect, btn_bg, btn_bg, info, false, 2, "ENTER TO SUBMIT", show_submit);
}

void draw_congrats_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    Uint32 ticks = SDL_GetTicks();
    draw_overlay(state, (SDL_Color){10, 16, 18, 200});
    SDL_Rect box = modal_rect(state, 220);

    SDL_Color bg = {30, 58, 64, 240};
    SDL_Color border = {60, 140, 150, 255};
    SDL_Color title = {200, 245, 255, 255};
    SDL_Color info = {180, 220, 225, 255};

    draw_modal(r, box, bg, border);

    draw_text_centered(r, box.x, box.y + 20, box.w, 40, 3, title, "LEVEL CLEARED!");
    char buf[64];
    snprintf(buf, sizeof(buf), "Next: Level %d", state->level + 1);
    draw_text(r, box.x + 28, box.y + 84, 2, info, buf);
    if (blink(ticks, 350)) {
        draw_text(r, box.x + 28, box.y + 116, 3, info, "GET READY!");
    }
}

void draw_pause_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    Uint32 ticks = SDL_GetTicks();
    draw_overlay(state, (SDL_Color){8, 8, 12, 190});
    SDL_Rect box = modal_rect(state, 220);

    SDL_Color glass = {24, 26, 38, 230};     // menu glass tone
    SDL_Color border = {70, 90, 140, 255};
    SDL_Color title = {210, 230, 255, 255};
    SDL_Color info = {190, 205, 225, 255};
    SDL_Color option_bg = {38, 42, 56, 255};
    SDL_Color option_bg_active = {62, 82, 122, 255};

    draw_modal(r, box, glass, border);

    draw_text(r, box.x + 24, box.y + 20, 3, title, "PAUSED");

    int selection = SDL_AtomicGet(&state->pause_selection);
    bool blink_on = blink(ticks, 350);
    SDL_Rect option_rect = {box.x + 24, box.y + 64, box.w - 48, 44};

    draw_option(r,
                option_rect,
                option_bg,
                option_bg_active,
                info,
                selection == 0,
                2,
                "RESUME",
                (selection != 0) || blink_on);

    option_rect.y += option_rect.h + 16;
    SDL_Color quit_bg = {110, 70, 70, 255};
    SDL_Color quit_bg_active = {140, 90, 90, 255};
    draw_option(r,
                option_rect,
                quit_bg,
                quit_bg_active,
                title,
                selection == 1,
                2,
                "QUIT TO MENU",
                (selection != 1) || blink_on);
}
