#include "draw.h"
#include <math.h>
#include <stdio.h>

static void draw_filled_rect_internal(SDL_Renderer *renderer, int32_t x, int32_t y, int32_t w, int32_t h) {
    SDL_Rect r = {x, y, w, h};
    SDL_RenderFillRect(renderer, &r);
}

void draw_filled_circle(SDL_Renderer *renderer, int32_t cx, int32_t cy, int32_t radius) {
    // Draw horizontal spans across the circle for a simple fill.
    for (int32_t y = -radius; y <= radius; ++y) {
        int32_t dx = (int32_t)sqrtf((float)(radius * radius - y * y));
        SDL_RenderDrawLine(renderer, cx - dx, cy + y, cx + dx, cy + y);
    }
}

void draw_filled_rect(SDL_Renderer *renderer, int32_t x, int32_t y, int32_t w, int32_t h) {
    draw_filled_rect_internal(renderer, x, y, w, h);
}

// Basic 7-seg digit drawing for scoreboard numbers.
void draw_digit(SDL_Renderer *renderer, int x, int y, int size, SDL_Color color, int digit) {
    static const int segments[10][7] = {
        {1,1,1,0,1,1,1}, // 0
        {0,0,1,0,0,1,0}, // 1
        {1,0,1,1,1,0,1}, // 2
        {1,0,1,1,0,1,1}, // 3
        {0,1,1,1,0,1,0}, // 4
        {1,1,0,1,0,1,1}, // 5
        {1,1,0,1,1,1,1}, // 6
        {1,0,1,0,0,1,0}, // 7
        {1,1,1,1,1,1,1}, // 8
        {1,1,1,1,0,1,1}, // 9
    };
    if (digit < 0 || digit > 9) return;

    int t = size / 5;
    if (t < 2) t = 2;
    int len = size;
    int vert_h = len - t;

    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    // Horizontal: top, middle, bottom
    if (segments[digit][0]) draw_filled_rect_internal(renderer, x + t, y, len, t);
    if (segments[digit][3]) draw_filled_rect_internal(renderer, x + t, y + len, len, t);
    if (segments[digit][6]) draw_filled_rect_internal(renderer, x + t, y + 2 * len, len, t);

    // Vertical: upper left, upper right, lower left, lower right
    if (segments[digit][1]) draw_filled_rect_internal(renderer, x, y + t, t, vert_h);
    if (segments[digit][2]) draw_filled_rect_internal(renderer, x + len + t, y + t, t, vert_h);
    if (segments[digit][4]) draw_filled_rect_internal(renderer, x, y + len + t, t, vert_h);
    if (segments[digit][5]) draw_filled_rect_internal(renderer, x + len + t, y + len + t, t, vert_h);
}

void draw_number(SDL_Renderer *renderer, int x, int y, int size, SDL_Color color, int value) {
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%d", value);
    int t = size / 5;
    if (t < 2) t = 2;
    int digit_advance = size + 3 * t + 6; // width of a digit plus spacing
    for (int i = 0; buffer[i] != '\0'; ++i) {
        int digit = buffer[i] - '0';
        if (digit >= 0 && digit <= 9) {
            draw_digit(renderer, x + i * digit_advance, y, size, color, digit);
        }
    }
}
