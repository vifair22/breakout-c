#pragma once

#include <SDL.h>

// Shared color palette for the game UI
// Atari / CRT-inspired: saturated primaries with dark counterparts
typedef struct Palette {
    // Neutrals
    SDL_Color black;      // playfield / clear
    SDL_Color charcoal;   // panels / modal backgrounds
    SDL_Color white;      // text, score, paddle, ball
    SDL_Color gray;       // secondary text, borders

    // Red
    SDL_Color red_hi;
    SDL_Color red_lo;

    // Orange
    SDL_Color orange_hi;
    SDL_Color orange_lo;

    // Yellow
    SDL_Color yellow_hi;
    SDL_Color yellow_lo;

    // Green
    SDL_Color green_hi;
    SDL_Color green_lo;

    // Blue
    SDL_Color blue_hi;
    SDL_Color blue_lo;

    // Indigo (deep blue-violet)
    SDL_Color indigo_hi;
    SDL_Color indigo_lo;

    // Violet (purple / magenta)
    SDL_Color violet_hi;
    SDL_Color violet_lo;
} Palette;

extern const Palette kPalette;
