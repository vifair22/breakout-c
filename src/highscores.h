#pragma once

#include <stdbool.h>

#define HIGH_SCORE_COUNT 15

typedef struct HighScore {
    char initials[4];
    int score;
    char difficulty;
} HighScore;

void highscores_set_defaults(HighScore *scores, const char *default_initials);
bool highscores_save(const HighScore *scores);
bool highscores_load(HighScore *scores);
void highscores_insert(HighScore *scores, int score, char difficulty, const char *initials);
