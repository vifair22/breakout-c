#include "palette.h"

// Atari / CRT-inspired: high-contrast, saturated primaries with dark companions
const Palette kPalette = {
    // Neutrals
    .black    = {  0,   0,   0, 255}, // #000000 (playfield)
    .charcoal = { 16,  16,  16, 255}, // #101010 (panels/modal bg)
    .white    = {255, 255, 255, 255}, // #ffffff (score/text)
    .gray     = {160, 160, 160, 255}, // #a0a0a0 (secondary text/borders)

    // Red
    .red_hi    = {255,  64,  64, 255}, // #ff4040
    .red_lo    = {128,   0,   0, 255}, // #800000

    // Orange
    .orange_hi = {255, 160,   0, 255}, // #ffa000
    .orange_lo = {128,  64,   0, 255}, // #804000

    // Yellow
    .yellow_hi = {255, 240,   0, 255}, // #fff000
    .yellow_lo = {128, 112,   0, 255}, // #807000

    // Green
    .green_hi  = {  0, 224,  80, 255}, // #00e050
    .green_lo  = {  0,  96,  32, 255}, // #006020

    // Blue
    .blue_hi   = {  0, 128, 255, 255}, // #0080ff
    .blue_lo   = {  0,  48, 128, 255}, // #003080

    // Indigo (deep blue-purple)
    .indigo_hi = { 64,  96, 255, 255}, // #4060ff
    .indigo_lo = { 24,  32, 128, 255}, // #182080

    // Violet (purple / magenta-leaning)
    .violet_hi = {176,  64, 255, 255}, // #b040ff
    .violet_lo = { 80,  24, 128, 255}, // #501880
};
