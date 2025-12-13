#include "ui.h"
#include "render.h"
#include "draw.h"
#include <SDL.h>
#include <stdio.h>

void draw_menu_ui(RenderState *state) {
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

    SDL_SetRenderDrawColor(r,
                           (selection == 0 ? option_bg_active.r : option_bg.r),
                           (selection == 0 ? option_bg_active.g : option_bg.g),
                           (selection == 0 ? option_bg_active.b : option_bg.b),
                           (selection == 0 ? option_bg_active.a : option_bg.a));
    draw_filled_rect(r, option_x, option_y, option_w, option_h);
    int diff = state->menu_difficulty;
    snprintf(buffer, sizeof(buffer), "DIFFICULTY: %s", diff_names[diff]);
    draw_text(r, option_x + 14, option_y + 12, 2, option_fg, buffer);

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

void draw_game_over_ui(RenderState *state) {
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

void draw_congrats_ui(RenderState *state) {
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
