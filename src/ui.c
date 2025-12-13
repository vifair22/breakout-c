#include "ui.h"
#include "render.h"
#include "draw.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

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

static void draw_text_centered(SDL_Renderer *renderer,
                               int rect_x, int rect_y, int rect_w, int rect_h,
                               int scale, SDL_Color color, const char *text) {
    int tw = text_width_px(text, scale);
    int th = 7 * scale;
    int x = rect_x + (rect_w - tw) / 2;
    int y = rect_y + (rect_h - th) / 2;
    draw_text(renderer, x, y, scale, color, text);
}

void draw_menu_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    int menu_w = state->play_width - 140;
    if (menu_w < 320) menu_w = state->play_width - 60;
    int menu_h = 220;
    int menu_x = state->play_x + (state->play_width - menu_w) / 2;
    int menu_y = state->play_y + (state->play_height - menu_h) / 2;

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
    Uint32 ticks = SDL_GetTicks();
    bool start_blink_on = (selection == 1) ? (((ticks / 350) % 2) == 0) : true;
    int option_w = menu_w - 48;
    int option_x = menu_x + 24;
    int option_y = menu_y + 90;
    int option_h = 44;

    SDL_Color option_bg = {38, 42, 56, 255};
    SDL_Color option_bg_active = {62, 82, 122, 255};
    SDL_Color option_fg = {210, 220, 235, 255};

    char buffer[64];
    static const char *diff_names[] = {"EASY", "MEDIUM", "HARD"};

    SDL_SetRenderDrawColor(r,
                           (selection == 0 ? option_bg_active.r : option_bg.r),
                           (selection == 0 ? option_bg_active.g : option_bg.g),
                           (selection == 0 ? option_bg_active.b : option_bg.b),
                           (selection == 0 ? option_bg_active.a : option_bg.a));
    draw_filled_rect(r, option_x, option_y, option_w, option_h);
    int diff = state->menu_difficulty;
    snprintf(buffer, sizeof(buffer), "DIFFICULTY: %s", diff_names[diff]);
    draw_text_centered(r, option_x, option_y, option_w, option_h, 2, option_fg, buffer);

    option_y += option_h + 16;
    SDL_Color start_bg = {82, 120, 90, 255};
    SDL_Color start_bg_active = {96, 150, 110, 255};
    SDL_SetRenderDrawColor(r,
                           (selection == 1 ? start_bg_active.r : start_bg.r),
                           (selection == 1 ? start_bg_active.g : start_bg.g),
                           (selection == 1 ? start_bg_active.b : start_bg.b),
                           (selection == 1 ? start_bg_active.a : start_bg.a));
    draw_filled_rect(r, option_x, option_y, option_w, option_h);
    if (start_blink_on) {
        draw_text_centered(r, option_x, option_y, option_w, option_h, 2, title, "START");
    }

    SDL_Color hint = {180, 190, 205, 255};
    int hint_x = menu_x + (menu_w - 395) / 2;
    draw_text(r, hint_x, menu_y + menu_h + 22, 2, hint, "ARROWS TO ADJUST   ENTER TO START");
}

void draw_game_over_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    SDL_SetRenderDrawColor(r, 8, 8, 12, 170);
    draw_filled_rect(r, state->play_x, state->play_y, state->play_width, state->play_height);

    int box_w = state->play_width - 140;
    if (box_w < 320) box_w = state->play_width - 60;
    int box_h = 220;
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
    draw_text_centered(r, box_x, box_y + 16, box_w, 40, 3, title, "GAME OVER");
    SDL_Color info = {210, 230, 255, 255};
    char score_buf[64];
    snprintf(score_buf, sizeof(score_buf), "SCORE: %d", state->score);
    draw_text(r, box_x + 28, box_y + 74, 2, info, score_buf);

    char initials_buf[16] = {'\0'};
    Uint32 ticks = SDL_GetTicks();
    bool blink_on = ((ticks / 400) % 2) == 0;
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
    draw_text(r, box_x + 28, box_y + 108, 2, info, "ENTER INITIALS:");
    draw_text(r, box_x + 280, box_y + 108, 2, info, initials_buf);

    SDL_Color btn_bg = {70, 96, 140, 255};
    SDL_SetRenderDrawColor(r, btn_bg.r, btn_bg.g, btn_bg.b, btn_bg.a);
    draw_filled_rect(r, box_x + 24, box_y + box_h - 70, box_w - 48, 40);
    bool show_submit = true;
    if (state->initials_pos >= 3) {
        show_submit = ((ticks / 400) % 2) == 0;
    }
    if (show_submit) {
        draw_text_centered(r,
                           box_x + 24,
                           box_y + box_h - 70,
                           box_w - 48,
                           40,
                           2,
                           info,
                           "ENTER TO SUBMIT");
    }
}

void draw_congrats_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    SDL_SetRenderDrawColor(r, 10, 16, 18, 200);
    draw_filled_rect(r, state->play_x, state->play_y, state->play_width, state->play_height);

    int box_w = state->play_width - 140;
    if (box_w < 320) box_w = state->play_width - 60;
    int box_h = 220;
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

    draw_text_centered(r, box_x, box_y + 20, box_w, 40, 3, title, "LEVEL CLEARED!");
    char buf[64];
    snprintf(buf, sizeof(buf), "Next: Level %d", state->level + 1);
    draw_text(r, box_x + 28, box_y + 84, 2, info, buf);
    Uint32 ticks = SDL_GetTicks();
    bool blink = ((ticks / 350) % 2) == 0;
    if (blink) {
        draw_text(r, box_x + 28, box_y + 116, 3, info, "GET READY!");
    }
}

void draw_pause_ui(RenderState *state) {
    SDL_Renderer *r = state->renderer;
    SDL_SetRenderDrawColor(r, 8, 8, 12, 190);
    draw_filled_rect(r, state->play_x, state->play_y, state->play_width, state->play_height);

    int box_w = state->play_width - 140;
    if (box_w < 320) box_w = state->play_width - 60;
    int box_h = 220;
    int box_x = state->play_x + (state->play_width - box_w) / 2;
    int box_y = state->play_y + (state->play_height - box_h) / 2;

    SDL_Color glass = {24, 26, 38, 230};     // menu glass tone
    SDL_Color border = {70, 90, 140, 255};
    SDL_Color title = {210, 230, 255, 255};
    SDL_Color info = {190, 205, 225, 255};
    SDL_Color option_bg = {38, 42, 56, 255};
    SDL_Color option_bg_active = {62, 82, 122, 255};

    SDL_SetRenderDrawColor(r, glass.r, glass.g, glass.b, glass.a);
    draw_filled_rect(r, box_x, box_y, box_w, box_h);
    SDL_Rect border_rect = {box_x, box_y, box_w, box_h};
    SDL_SetRenderDrawColor(r, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(r, &border_rect);

    draw_text(r, box_x + 24, box_y + 20, 3, title, "PAUSED");

    int selection = SDL_AtomicGet(&state->pause_selection);
    Uint32 ticks = SDL_GetTicks();
    bool blink_on = ((ticks / 350) % 2) == 0;
    int option_w = box_w - 48;
    int option_x = box_x + 24;
    int option_y = box_y + 64;
    int option_h = 44;

    SDL_SetRenderDrawColor(r,
                           (selection == 0 ? option_bg_active.r : option_bg.r),
                           (selection == 0 ? option_bg_active.g : option_bg.g),
                           (selection == 0 ? option_bg_active.b : option_bg.b),
                           (selection == 0 ? option_bg_active.a : option_bg.a));
    draw_filled_rect(r, option_x, option_y, option_w, option_h);
    if (selection != 0 || blink_on) {
        draw_text_centered(r, option_x, option_y, option_w, option_h, 2, info, "RESUME");
    }

    option_y += option_h + 16;
    SDL_Color quit_bg = {110, 70, 70, 255};
    SDL_Color quit_bg_active = {140, 90, 90, 255};
    SDL_SetRenderDrawColor(r,
                           (selection == 1 ? quit_bg_active.r : quit_bg.r),
                           (selection == 1 ? quit_bg_active.g : quit_bg.g),
                           (selection == 1 ? quit_bg_active.b : quit_bg.b),
                           (selection == 1 ? quit_bg_active.a : quit_bg.a));
    draw_filled_rect(r, option_x, option_y, option_w, option_h);
    if (selection != 1 || blink_on) {
        draw_text_centered(r, option_x, option_y, option_w, option_h, 2, title, "QUIT TO MENU");
    }
}
