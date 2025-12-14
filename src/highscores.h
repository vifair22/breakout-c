#pragma once

#include <stdbool.h>

#define HIGH_SCORE_COUNT 15
#define HIGH_SCORE_LOCAL_COUNT HIGH_SCORE_COUNT
#define HIGH_SCORE_REMOTE_COUNT 15
#define HIGH_SCORE_STORAGE_COUNT (HIGH_SCORE_LOCAL_COUNT + HIGH_SCORE_REMOTE_COUNT)
#define HIGH_SCORE_ORIGIN_LOCAL 'L'
#define HIGH_SCORE_ORIGIN_REMOTE 'R'
#define HIGH_SCORE_MIN_LOCAL_DISPLAY 5

typedef struct HighScore {
    char initials[4];
    int score;
    char difficulty;
    char origin; // 'L' for local, 'R' for remote
} HighScore;

void highscores_set_defaults(HighScore *scores, const char *default_initials);
bool highscores_save(const HighScore *scores);
bool highscores_load(HighScore *scores);
bool highscores_save_all(const HighScore *local_scores,
                         const HighScore *remote_scores,
                         int remote_count);
bool highscores_load_all(HighScore *local_scores,
                         HighScore *remote_scores,
                         int *out_remote_count);
void highscores_insert(HighScore *scores, int score, char difficulty, const char *initials);
void highscores_build_display(const HighScore *local_scores,
                              const HighScore *remote_scores,
                              int remote_count,
                              HighScore *out_display);
bool highscores_equal(const HighScore *a, const HighScore *b);
bool highscores_contains(const HighScore *scores, int count, const HighScore *entry);
